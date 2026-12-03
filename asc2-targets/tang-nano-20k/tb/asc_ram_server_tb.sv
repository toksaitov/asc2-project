// A test of the RAM server's side toward the chip: the chip's own bus unit
// (asc_bus.sv of the chip) on a 20 MHz clock makes requests, the server on
// the 27 MHz clock of the board answers RAM from the SDRAM controller,
// through the arbiter, and the model of the part, and a stand-in for the
// job (asc_ram_job.sv) answers the other addresses after a random delay.
// The test makes reads and writes of one, two and four bytes in RAM,
// fetches with NEXT across the end of RAM, and requests for the bridge,
// and checks each answer. Pairing ends a while after the reset: the first
// request must wait for it. A few answers of the bridge come later than
// the chip waits: the chip gives up and tries again, and the retry must
// get the bridge's answer with no second forward. A request that the
// bridge never answers must end, after the chip's four attempts and one
// forward, in LINK_ERROR. It prints PASS, or FAIL and exits with an error.
//
// With LOW_BYTES (-GLOW_BYTES=N) the RAM below N is the bridge's: the
// stand-in keeps it in the same copy of RAM, and a third of the accesses
// and some fetch runs across N go there. The read of the size of RAM must
// give the whole amount in kernel mode and PROTECTION in user mode, without
// a forward, in every case.
module asc_ram_server_tb #(
    parameter int LOW_BYTES = 0
);
    localparam int          RAM_BYTES = 8 << 20;
    localparam logic [31:0] ROM_BASE  = 32'h00f0_0000;
    localparam logic [31:0] SILENT    = 32'h00f1_0000; // the bridge never answers
    localparam int          OPS       = 6_000;
    localparam int          PAIRING   = 2_000;         // board clocks after the reset

    localparam logic [7:0] H_WRITE = 8'h80;
    localparam logic [7:0] H_NEXT  = 8'h40;
    localparam logic [7:0] H_FETCH = 8'h08;
    localparam logic [7:0] H_KERN  = 8'h04;

    logic clk, cclk, rst;
    initial begin
        clk  = 1'b0;
        cclk = 1'b0;
    end
    always #18.519 clk = ~clk; // 27 MHz, the board
    always #25.0 cclk = ~cclk; // 20 MHz, the chip

    // The chip's bus unit
    logic        start, idle, req, frame, bus_oe, fault;
    logic [7:0]  hdr, status, bus_out, bus_in;
    logic [31:0] addr, wdata, rdata;
    /* verilator lint_off UNUSEDSIGNAL */
    logic        done, ack_glitch;
    logic        bus_off; // BUS_OFF of the second revision: the chip gives the bus up until a reset
    logic [1:0]  fault_why;
    logic [15:0] dbg;
    /* verilator lint_on UNUSEDSIGNAL */

    asc_bus bus (
        .clk(cclk), .rst, .start, .idle, .hdr, .addr, .wdata, .done, .status,
        .rdata, .uio_in(bus_in), .uio_out(bus_out), .uio_oe(bus_oe), .req,
        .frame, .off(bus_off), .ack_async(ack), .ack_glitch, .fault, .fault_why, .dbg
    );

    // The server, the arbiter, the controller and the part
    logic        ack, srv_oe, paired_done;
    logic [7:0]  srv_out;
    logic        job_cancel, job_new, job_done;
    logic [7:2]  job_hdr;
    logic [31:0] job_addr, job_wdata, job_rdata;
    logic [2:0]  job_status;
    logic        a_req, a_we, a_done;
    logic [20:0] a_addr;
    logic [31:0] a_wdata;
    logic [3:0]  a_wmask;
    /* verilator lint_off UNUSEDSIGNAL */
    logic        b_done;      // port 1, the mover's, is idle here
    /* verilator lint_on UNUSEDSIGNAL */
    logic        ram_req, ram_we, ram_ready, ram_done;
    logic [20:0] ram_addr;
    logic [31:0] ram_wdata, ram_rdata;
    logic [3:0]  ram_wmask;
    logic        cke, cs_n, ras_n, cas_n, we_n, dq_oe;
    logic [1:0]  ba;
    logic [10:0] sdram_addr;
    logic [3:0]  dqm;
    logic [31:0] dq_out, dq_in;
    int          errors, refreshes;

    // The pull-downs of the bridge: nobody drives, the chip reads zero
    always_comb begin
        bus_in = srv_oe ? srv_out : 8'h00;
    end

    asc_ram_server server (
        .clk, .rst_n(!rst), .paired_done, .low(23'(LOW_BYTES)),
        .chip_req(req), .chip_frame(frame),
        .chip_uio_out(bus_oe ? bus_out : 8'h00), .chip_ack(ack),
        .chip_uio_in(srv_out), .chip_uio_in_oe(srv_oe),
        .job_cancel, .job_new, .job_hdr, .job_addr, .job_wdata, .job_done,
        .job_status, .job_rdata, .ram_req(a_req), .ram_we(a_we),
        .ram_addr(a_addr), .ram_wdata(a_wdata), .ram_wmask(a_wmask),
        .ram_done(a_done), .ram_rdata
    );

    asc_sdram_arbiter arbiter (
        .clk, .rst_n(!rst), .a_req, .a_we, .a_addr, .a_wdata, .a_wmask,
        .a_done, .b_req(1'b0), .b_we(1'b0), .b_addr('0), .b_wdata('0),
        .b_wmask('0), .b_done, .ram_req, .ram_we, .ram_addr, .ram_wdata,
        .ram_wmask, .ram_ready, .ram_done
    );

    asc_sdram sdram (
        .clk, .req(ram_req), .we(ram_we), .addr(ram_addr), .wdata(ram_wdata),
        .wmask(ram_wmask), .ready(ram_ready), .done(ram_done),
        .rdata(ram_rdata), .sdram_cke(cke), .sdram_cs_n(cs_n),
        .sdram_ras_n(ras_n), .sdram_cas_n(cas_n), .sdram_we_n(we_n),
        .sdram_ba(ba), .sdram_addr(sdram_addr), .sdram_dqm(dqm),
        .sdram_dq_out(dq_out), .sdram_dq_oe(dq_oe), .sdram_dq_in(dq_in)
    );

    sdram_model model (
        .clk, .cke, .cs_n, .ras_n, .cas_n, .we_n, .ba, .addr(sdram_addr),
        .dqm, .dq_out, .dq_oe, .dq_in, .errors, .refreshes
    );

    logic [31:0] copy [0:(RAM_BYTES / 4) - 1];

    function automatic logic [31:0] pattern(logic [31:0] a);
        return a * 32'h9e37_79b1 ^ 32'h5a5a_0f0f;
    endfunction

    /* verilator lint_off UNUSEDSIGNAL */
    function automatic logic [31:0] ram_value(logic [31:0] a, int n);
        logic [31:0] w;
        w = copy[a[22:2]] >> (8 * a[1:0]);
        return n == 4 ? w : w & ((32'd1 << (8 * n)) - 1);
    endfunction
    /* verilator lint_on UNUSEDSIGNAL */

    // Pairing ends PAIRING board clocks after the reset
    initial begin
        paired_done = 1'b0;
        @(negedge rst);
        repeat (PAIRING) @(posedge clk);
        paired_done <= 1'b1;
    end

    // The stand-in for the job: it answers a forward after a random delay
    // and drops it when the server cancels it first. The high addresses
    // read a pattern, SILENT never answers, and the others give ERROR.
    logic [7:2]  last_fwd_hdr;
    logic [31:0] last_fwd_addr;
    logic [31:0] last_fwd_wdata;
    int          forwards = 0;
    int          low_fwds = 0;
    logic        slow = 1'b0; // the next answer comes after the chip's timeout
    initial begin
        logic running;
        int   left;
        job_done = 1'b0;
        running  = 1'b0;
        left     = 0;
        forever begin
            @(posedge clk);
            job_done <= 1'b0;
            if (job_cancel) begin
                running = job_new;
                if (job_new) begin
                    last_fwd_hdr   = job_hdr;
                    last_fwd_addr  = job_addr;
                    last_fwd_wdata = job_wdata;
                    forwards++;
                    left = slow ? 100_000 : $urandom_range(300, 2);
                end
            end else if (running && last_fwd_addr != SILENT && --left == 0) begin
                running = 1'b0;
                /* verilator lint_off UNSIGNED */
                if (last_fwd_addr < 32'(LOW_BYTES)) begin
                /* verilator lint_on UNSIGNED */
                    // The bridge's RAM, in the same copy as the server's
                    int nb;
                    nb = last_fwd_hdr[5:4] == 2'b00 ? 1 : last_fwd_hdr[5:4] == 2'b01 ? 2 : 4;
                    if ((last_fwd_addr & 32'(nb - 1)) != 0) begin
                        job_status <= 3'd3;
                    end else if (last_fwd_hdr[7]) begin
                        for (int i = 0; i < nb; i++) begin
                            copy[last_fwd_addr[22:2]][8 * (32'(last_fwd_addr[1:0]) + i) +: 8] = last_fwd_wdata[8 * i +: 8];
                        end
                        job_status <= 3'd0;
                    end else begin
                        job_status <= 3'd0;
                    end
                    job_rdata <= ram_value(last_fwd_addr, nb);
                    low_fwds++;
                end else begin
                    job_status <= last_fwd_addr >= ROM_BASE && !last_fwd_hdr[7] ? 3'd0 : 3'd1;
                    job_rdata  <= pattern(last_fwd_addr);
                end
                job_done <= 1'b1;
            end
        end
    end

    int          wrong = 0;
    int          reqs = 0;
    int          faults;

    initial begin
        faults = 0;
        forever begin
            @(posedge cclk);
            if (fault) faults++;
        end
    end

    // One request of the chip, as the CPU makes it
    task automatic request(logic [7:0] h, logic [31:0] a, logic [31:0] d,
                           output logic [7:0] s, output logic [31:0] r);
        @(negedge cclk);
        while (!idle) @(negedge cclk);
        start = 1'b1; hdr = h; addr = a; wdata = d;
        while (idle) @(negedge cclk);
        start = 1'b0;
        while (!idle) @(negedge cclk);
        s = status;
        r = rdata;
        reqs++;
    endtask

    task automatic expect_answer(string what, logic [7:0] s, logic [31:0] r, logic [7:0] es, logic [31:0] er);
        if (s !== es || r !== er) begin
            if (wrong < 8) begin
                $display("asc_ram_server_tb: %s: status %0d data 0x%08x, not %0d 0x%08x", what, s, r, es, er);
            end
            wrong++;
        end
    endtask


    initial begin
        logic [7:0]  s;
        logic [31:0] r, a, d;
        int          n, size;

        for (int i = 0; i < RAM_BYTES / 4; i++) begin
            // The part's words under the bridge's RAM differ from it, so
            // that a read there that the server answers itself is wrong
            model.mem[i] = (i < LOW_BYTES / 4) ? ~pattern(32'(i)) : pattern(32'(i));
            copy[i]      = pattern(32'(i));
        end
        start = 1'b0; hdr = '0; addr = '0; wdata = '0;
        rst = 1'b1;
        repeat (40) @(negedge cclk);
        rst = 1'b0;

        // NEXT with no fetch before it, answered once pairing has ended
        request(H_NEXT | H_FETCH | 8'h20, '0, '0, s, r);
        expect_answer("NEXT after reset", s, r, 8'd4, '0);
        if (!paired_done) begin
            $display("asc_ram_server_tb: a request was answered before pairing ended");
            wrong++;
        end

        for (int k = 0; k < OPS; k++) begin
            if (k == 100) begin
                int f0, n0;
                f0 = forwards;
                n0 = faults;
                request(H_KERN | 8'h20, SILENT, '0, s, r);
                expect_answer("silence of the bridge", s, r, 8'd5, '0);
                if (forwards != f0 + 1 || faults != n0 + 4) begin
                    $display("asc_ram_server_tb: the silence took %0d forwards and %0d timeouts of the chip", forwards - f0, faults - n0);
                    wrong++;
                end
            end
            if (k % 1_500 == 700) begin
                // A late answer of the bridge, for a read and for a write
                for (int w = 0; w < 2; w++) begin
                    int f0, n0;
                    a = ROM_BASE + (32'($urandom_range(16383)) << 2);
                    f0 = forwards;
                    n0 = faults;
                    slow = 1'b1;
                    request((w == 1 ? H_WRITE : 8'h00) | H_KERN | 8'h20, a, 32'h1234_5678, s, r);
                    slow = 1'b0;
                    expect_answer("late answer of the bridge", s, r, w == 1 ? 8'd1 : 8'd0, w == 1 ? '0 : pattern(a));
                    if (forwards != f0 + 1 || faults == n0) begin
                        $display("asc_ram_server_tb: a late answer took %0d forwards and %0d timeouts of the chip", forwards - f0, faults - n0);
                        wrong++;
                    end
                end
            end
            if (k % 500 == 250) begin
                // The size of RAM, answered by the server in kernel mode;
                // in user mode it gets PROTECTION, as from the bridge
                int f0;
                f0 = forwards;
                request(H_KERN | 8'h20, 32'h00ff_0008, '0, s, r);
                expect_answer("size of RAM", s, r, 8'd0, 32'(RAM_BYTES));
                request(8'h20, 32'h00ff_0008, '0, s, r);
                expect_answer("size of RAM in user mode", s, r, 8'd2, '0);
                if (forwards != f0) begin
                    $display("asc_ram_server_tb: a read of the size of RAM was forwarded");
                    wrong++;
                end
            end
            if (LOW_BYTES != 0 && k % 300 == 150) begin
                // A run of fetches out of the bridge's RAM into the server's
                a = 32'(LOW_BYTES) - 8;
                request(H_FETCH | 8'h20, a, '0, s, r);
                expect_answer("fetch below the bridge's end", s, r, 8'd0, ram_value(a, 4));
                for (int i = 1; i <= 4; i++) begin
                    request(H_NEXT | H_FETCH | 8'h20, '0, '0, s, r);
                    expect_answer("NEXT across the bridge's end", s, r, 8'd0, ram_value(a + 32'(4 * i), 4));
                end
            end
            size = $urandom_range(2);
            n = 1 << size;
            a = 32'($urandom_range(RAM_BYTES - 1)) & ~32'(n - 1);
            if (LOW_BYTES != 0 && $urandom_range(2) == 0) begin
                a = 32'($urandom_range(LOW_BYTES - 1)) & ~32'(n - 1);
            end
            d = $urandom;
            case ($urandom_range(9))
                0, 1, 2, 3: begin
                    request(H_WRITE | H_KERN | 8'(size << 4), a, d, s, r);
                    expect_answer("write", s, r, 8'd0, '0);
                    for (int i = 0; i < n; i++) begin
                        copy[a[22:2]][8 * (32'(a[1:0]) + i) +: 8] = d[8 * i +: 8];
                    end
                end
                4, 5, 6: begin
                    request(H_KERN | 8'(size << 4), a, '0, s, r);
                    expect_answer("read", s, r, 8'd0, ram_value(a, n));
                end
                7: begin
                    // A fetch and four NEXT fetches after it
                    a = (a & ~32'd3) % (RAM_BYTES - 32);
                    request(H_FETCH | 8'h20, a, '0, s, r);
                    expect_answer("fetch", s, r, 8'd0, ram_value(a, 4));
                    for (int i = 1; i <= 4; i++) begin
                        request(H_NEXT | H_FETCH | 8'h20, '0, '0, s, r);
                        expect_answer("NEXT", s, r, 8'd0, ram_value(a + 32'(4 * i), 4));
                    end
                end
                8: begin
                    // A read for the bridge
                    a = ROM_BASE + (32'($urandom_range(16383)) << 2);
                    request(H_KERN | 8'h20, a, '0, s, r);
                    expect_answer("read of the bridge", s, r, 8'd0, pattern(a));
                    if (last_fwd_addr !== a || last_fwd_hdr !== 6'b0010_01) begin
                        $display("asc_ram_server_tb: the bridge got 0x%02x 0x%08x for 0x%08x", last_fwd_hdr, last_fwd_addr, a);
                        wrong++;
                    end
                end
                default: begin
                    // NEXT fetches across the end of RAM: the one past it goes
                    // to the bridge with its address
                    a = RAM_BYTES - 8;
                    request(H_FETCH | 8'h20, a, '0, s, r);
                    expect_answer("fetch at the end", s, r, 8'd0, ram_value(a, 4));
                    request(H_NEXT | H_FETCH | 8'h20, '0, '0, s, r);
                    expect_answer("NEXT at the end", s, r, 8'd0, ram_value(a + 4, 4));
                    request(H_NEXT | H_FETCH | 8'h20, '0, '0, s, r);
                    expect_answer("NEXT past the end", s, r, 8'd1, '0);
                    if (last_fwd_addr !== RAM_BYTES || last_fwd_hdr[6]) begin
                        $display("asc_ram_server_tb: the bridge got 0x%02x 0x%08x for the end of RAM", last_fwd_hdr, last_fwd_addr);
                        wrong++;
                    end
                    request(H_NEXT | H_FETCH | 8'h20, '0, '0, s, r);
                    expect_answer("NEXT after an error", s, r, 8'd4, '0);
                end
            endcase
        end

        if (wrong != 0 || errors != 0) begin
            $display("asc_ram_server_tb: %0d requests, %0d forwarded (%0d to the bridge's RAM), %0d retries, %0d refreshes, %0d wrong answers, %0d broken rules: FAIL",
                     reqs, forwards, low_fwds, faults, refreshes, wrong, errors);
            $fatal(1);
        end
        $display("asc_ram_server_tb: %0d requests, %0d forwarded (%0d to the bridge's RAM), %0d retries, %0d refreshes, 0 wrong answers, 0 broken rules: PASS",
                 reqs, forwards, low_fwds, faults, refreshes);
        $finish;
    end

    initial begin
        #2s;
        $display("asc_ram_server_tb: no end after 2 s: FAIL");
        $fatal(1);
    end
endmodule
