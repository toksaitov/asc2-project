// A model of the SDRAM in the package of the GW2AR-18, for the benches: 4
// banks of 2048 rows of 256 words of 32 bits. It keeps the words, answers
// READ with CAS latency 2, and checks the rules of the part on each
// command: the set-up after power, a refresh at least every 15.6 us, and
// the delays between commands (tRCD, tRP, tRAS, tRC, tRFC, tWR, tMRD) of a
// part of speed grade -6, 18, 18, 42, 60, 60 and 12 ns and 2 clocks. Each
// broken rule prints a line and counts in `errors`.
//
// The model takes a command at the rising edge after the controller set it,
// where the real part takes it half a clock earlier, and puts the read data
// on `dq_in` for the one clock in which the controller must take them, so a
// controller that takes them a clock early or late reads `IDLE_DQ`.
module sdram_model #(
    parameter int CLK_KHZ = 27_000
) (
    input  logic        clk,
    input  logic        cke,
    input  logic        cs_n,
    input  logic        ras_n,
    input  logic        cas_n,
    input  logic        we_n,
    input  logic [1:0]  ba,
    input  logic [10:0] addr,
    input  logic [3:0]  dqm,
    input  logic [31:0] dq_out,
    input  logic        dq_oe,
    output logic [31:0] dq_in,
    output int          errors,
    output int          refreshes
);
    localparam int T_RCD = 18;
    localparam int T_RP  = 18;
    localparam int T_RAS = 42;
    localparam int T_RC  = 60;
    localparam int T_RFC = 60;
    localparam int T_WR  = 12;
    localparam longint T_MRD = 2; // clocks

    localparam longint REST_CYCLES = 200 * CLK_KHZ / 1_000;
    localparam longint REFI_CYCLES = 15_625 * CLK_KHZ / 1_000_000;

    localparam logic [10:0] MODE    = 11'b000_0010_0000;
    localparam logic [31:0] IDLE_DQ = 32'hdead_beef;
    localparam longint      NEVER   = -1_000_000;

    // The words, by bank, row and column; a bench may read and write them
    logic [31:0] mem [0:(1 << 21) - 1];

    // The registers start at time zero, as the part does at power
    /* verilator lint_off PROCASSINIT */
    longint      cycle_q = 0;
    logic        ready_q = 1'b0; // the set-up is done
    int          init_refs_q = 0;
    logic        pre_all_q = 1'b0;
    longint      mode_at_q = NEVER;
    longint      ref_at_q = NEVER;
    logic        late_q = 1'b0;
    logic [3:0]  open_q = '0;
    logic [10:0] row_q [4];
    longint      act_at_q [4] = '{NEVER, NEVER, NEVER, NEVER};
    longint      pre_at_q [4] = '{NEVER, NEVER, NEVER, NEVER};
    longint      wr_at_q  [4] = '{NEVER, NEVER, NEVER, NEVER};
    logic        rd_q = 1'b0;
    /* verilator lint_on PROCASSINIT */
    logic [31:0] rd_data_q;

    // At least `ns` nanoseconds since the clock `at`
    function automatic logic since(longint at, int ns);
        return cycle_q - at >= (longint'(ns) * CLK_KHZ + 999_999) / 1_000_000;
    endfunction

    function automatic logic [20:0] word(logic [1:0] b, logic [10:0] r, logic [7:0] c);
        return {b, r, c};
    endfunction

    initial begin
        errors    = 0;
        refreshes = 0;
        dq_in     = IDLE_DQ;
    end

    task automatic fail(string what);
        $display("sdram_model: clock %0d: %s", cycle_q, what);
        errors++;
    endtask

    always @(posedge clk) begin
        cycle_q <= cycle_q + 1;

        // The read data, CAS latency 2 after READ
        dq_in <= rd_q ? rd_data_q : IDLE_DQ;
        rd_q  <= 1'b0;
        if (rd_q && dq_oe) begin
            fail("the controller drives DQ while the part does");
        end

        if (ready_q && !late_q && cycle_q - ref_at_q > REFI_CYCLES) begin
            fail("refresh late");
            late_q <= 1'b1;
        end
        if (!cke) begin
            fail("CKE low");
        end

        if (!cs_n && {ras_n, cas_n, we_n} != 3'b111) begin
            if (cycle_q < REST_CYCLES) begin
                fail("a command before 200 us of rest");
            end
            if (mode_at_q != NEVER && cycle_q - mode_at_q < T_MRD) begin
                fail("tMRD");
            end
            case ({ras_n, cas_n, we_n})
                3'b011: begin // ACTIVE
                    if (!ready_q) fail("ACTIVE before the set-up");
                    if (open_q[ba]) fail("ACTIVE to an open bank");
                    if (!since(pre_at_q[ba], T_RP)) fail("tRP before ACTIVE");
                    if (!since(act_at_q[ba], T_RC)) fail("tRC");
                    if (!since(ref_at_q, T_RFC)) fail("tRFC before ACTIVE");
                    open_q[ba]   <= 1'b1;
                    row_q[ba]    <= addr;
                    act_at_q[ba] <= cycle_q;
                end
                3'b101, 3'b100: begin // READ, WRITE
                    if (!open_q[ba]) fail("READ or WRITE to a closed bank");
                    if (!since(act_at_q[ba], T_RCD)) fail("tRCD");
                    if (addr[10]) fail("auto precharge, which the model does not have");
                    if (we_n) begin
                        rd_q      <= 1'b1;
                        rd_data_q <= mem[word(ba, row_q[ba], addr[7:0])];
                    end else begin
                        if (!dq_oe) fail("WRITE without data");
                        for (int i = 0; i < 4; i++) begin
                            if (!dqm[i]) begin
                                mem[word(ba, row_q[ba], addr[7:0])][8 * i +: 8] <= dq_out[8 * i +: 8];
                            end
                        end
                        wr_at_q[ba] <= cycle_q;
                    end
                end
                3'b010: begin // PRECHARGE
                    for (int b = 0; b < 4; b++) begin
                        if (addr[10] || ba == 2'(b)) begin
                            if (open_q[b] && !since(act_at_q[b], T_RAS)) fail("tRAS");
                            if (open_q[b] && !since(wr_at_q[b], T_WR)) fail("tWR");
                            open_q[b]   <= 1'b0;
                            pre_at_q[b] <= cycle_q;
                        end
                    end
                    if (addr[10] && !ready_q) begin
                        pre_all_q <= 1'b1;
                    end
                end
                3'b001: begin // REFRESH
                    if (open_q != 0) fail("REFRESH with a bank open");
                    if (!pre_all_q) fail("REFRESH before PRECHARGE all");
                    for (int b = 0; b < 4; b++) begin
                        if (!since(pre_at_q[b], T_RP)) fail("tRP before REFRESH");
                    end
                    if (!since(ref_at_q, T_RFC)) fail("tRFC");
                    ref_at_q    <= cycle_q;
                    late_q      <= 1'b0;
                    init_refs_q <= init_refs_q + 1;
                    refreshes <= refreshes + 1;
                end
                3'b000: begin // LOAD MODE REGISTER
                    if (open_q != 0) fail("mode with a bank open");
                    if (init_refs_q < 2) fail("mode before two refreshes");
                    if (addr != MODE || ba != 2'b00) fail("a mode other than CAS latency 2, bursts of one");
                    if (!since(ref_at_q, T_RFC)) fail("tRFC before the mode");
                    mode_at_q <= cycle_q;
                    ready_q   <= 1'b1;
                end
                default: begin
                    fail("a command the controller has no use for");
                end
            endcase
        end
    end
endmodule
