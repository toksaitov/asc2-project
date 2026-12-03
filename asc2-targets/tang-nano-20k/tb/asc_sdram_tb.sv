// A test of the SDRAM controller against the model of the part. The model
// starts with a pattern in every word; the test then makes reads and writes
// of one, two and four bytes, in runs along a row, at random and with long
// pauses between them, and checks each read against its own copy of the
// memory. At the end it compares every word it wrote with the model's, so
// that a controller that puts words in the wrong place, even the same wrong
// place each time, fails. It prints PASS, or FAIL and exits with an error.
module asc_sdram_tb;
    localparam int WORDS = 1 << 21;
    localparam int OPS   = 30_000;

    logic        clk;
    logic        req = 1'b0;
    logic        we = 1'b0;
    logic [20:0] addr = '0;
    logic [31:0] wdata = '0;
    logic [3:0]  wmask = '0;
    logic        ready, done;
    logic [31:0] rdata;

    logic        cke, cs_n, ras_n, cas_n, we_n, dq_oe;
    logic [1:0]  ba;
    logic [10:0] sdram_addr;
    logic [3:0]  dqm;
    logic [31:0] dq_out, dq_in;
    int          errors, refreshes;

    initial clk = 1'b0;
    always #18.519 clk = ~clk; // 27 MHz

    asc_sdram dut (
        .clk, .req, .we, .addr, .wdata, .wmask, .ready, .done, .rdata,
        .sdram_cke(cke), .sdram_cs_n(cs_n), .sdram_ras_n(ras_n),
        .sdram_cas_n(cas_n), .sdram_we_n(we_n), .sdram_ba(ba),
        .sdram_addr(sdram_addr), .sdram_dqm(dqm), .sdram_dq_out(dq_out),
        .sdram_dq_oe(dq_oe), .sdram_dq_in(dq_in)
    );

    sdram_model model (
        .clk, .cke, .cs_n, .ras_n, .cas_n, .we_n, .ba, .addr(sdram_addr),
        .dqm, .dq_out, .dq_oe, .dq_in, .errors, .refreshes
    );

    logic [31:0] copy [0:WORDS - 1];
    logic        written [0:WORDS - 1];
    int          mismatches = 0;
    int          reads = 0;
    int          writes = 0;

    function automatic logic [31:0] pattern(int i);
        return 32'(i) * 32'h9e37_79b1 ^ 32'h5a5a_0f0f;
    endfunction

    // One access, as the RAM server makes it
    task automatic access(logic w, logic [20:0] a, logic [31:0] d, logic [3:0] m);
        @(negedge clk);
        while (!ready) @(negedge clk);
        req = 1'b1; we = w; addr = a; wdata = d; wmask = m;
        @(negedge clk);
        req = 1'b0;
        while (!done) @(negedge clk);
        if (w) begin
            for (int i = 0; i < 4; i++) begin
                if (m[i]) copy[a][8 * i +: 8] = d[8 * i +: 8];
            end
            written[a] = 1'b1;
            writes++;
        end else begin
            if (rdata !== copy[a]) begin
                if (mismatches < 5) begin
                    $display("asc_sdram_tb: read of word 0x%06x gave 0x%08x, not 0x%08x", a, rdata, copy[a]);
                end
                mismatches++;
            end
            reads++;
        end
    endtask

    function automatic logic [3:0] random_mask();
        case ($urandom_range(2))
            0: return 4'b0001 << $urandom_range(3);
            1: return $urandom_range(1) == 1 ? 4'b1100 : 4'b0011;
            default: return 4'b1111;
        endcase
    endfunction

    initial begin
        logic [20:0] a;
        for (int i = 0; i < WORDS; i++) begin
            model.mem[i] = pattern(i);
            copy[i]      = pattern(i);
            written[i]   = 1'b0;
        end

        a = '0;
        for (int n = 0; n < OPS; n++) begin
            case ($urandom_range(9))
                0, 1, 2, 3: a = a + 1'b1;            // along a row
                4: a = {a[20:8], 8'(a[7:0] - 1'b1)}; // the column before
                5: a = {2'($urandom), a[18:0]};      // the same row of another bank
                default: a = 21'($urandom);
            endcase
            access($urandom_range(1) == 1, a, $urandom, random_mask());
            if ($urandom_range(999) == 0) begin
                repeat ($urandom_range(2_000, 500)) @(negedge clk);
            end
        end

        for (int i = 0; i < WORDS; i++) begin
            if (written[i] && model.mem[i] !== copy[i]) begin
                if (mismatches < 10) begin
                    $display("asc_sdram_tb: the part holds 0x%08x in word 0x%06x, not 0x%08x", model.mem[i], i, copy[i]);
                end
                mismatches++;
            end
        end

        repeat (4) @(negedge clk);
        if (mismatches != 0 || errors != 0 || refreshes == 0) begin
            $display("asc_sdram_tb: %0d reads, %0d writes, %0d refreshes, %0d wrong words, %0d broken rules: FAIL",
                     reads, writes, refreshes, mismatches, errors);
            $fatal(1);
        end
        $display("asc_sdram_tb: %0d reads, %0d writes, %0d refreshes, 0 wrong words, 0 broken rules: PASS",
                 reads, writes, refreshes);
        $finish;
    end

    // A controller that stops answering fails too
    initial begin
        #500ms;
        $display("asc_sdram_tb: no end after 500 ms: FAIL");
        $fatal(1);
    end
endmodule
