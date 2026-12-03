// The pin SAFE_N of the chip (ui_in[3]) against the reset: the level that
// counts is the one that the pin had while the reset pin was low, and no
// later one.
//
// The chip takes SAFE_N only in clocks in which each of the last eight
// samples of the reset pin is a reset, and the level it takes is two
// clocks older than those samples (tt_um_toksaitov_almurut2.sv). Each case
// below holds SAFE_N at one level through a reset, changes it around the
// release of the reset pin, and then reads the flop of the choice inside
// the chip. Every case runs with both levels.
//
//   1. SAFE_N changes right after RST_N rises, with the clock running.
//   2. The same without a clock: the clock stops in the reset, RST_N
//      rises, SAFE_N changes, the clock starts again.
//   3. A sample of RST_N that settles late. The two-flop synchroniser of
//      RST_N may take the new level one clock later than the one of
//      SAFE_N takes its new level. The pins model it: SAFE_N changes one
//      or two clocks before RST_N rises.
//   4. A reset that bounces: after the release, with SAFE_N changed, RST_N
//      goes low again for one to seven clocks, 1 to 16 clocks after the
//      release. Fewer than eight samples are no reset. (A release that
//      no clock has seen is no release: the reset simply goes on.)
//   5. A new reset of eight clocks or more takes the level that SAFE_N has
//      then.
`timescale 1ns/1ps

module tt_um_strap_tb;
    localparam realtime PERIOD = 20.0;

    logic       clk;
    logic       clk_on;
    logic       rst_n;
    logic       safe_n;
    logic [7:0] ui_in;
    logic [7:0] uo_out;
    logic [7:0] uio_out;
    logic [7:0] uio_oe;
    logic       unused;
    int         errors;

    tt_um_toksaitov_almurut2 dut (
        .ui_in   (ui_in),
        .uo_out  (uo_out),
        .uio_in  (8'hff),
        .uio_out (uio_out),
        .uio_oe  (uio_oe),
        .ena     (1'b1),
        .clk     (clk),
        .rst_n   (rst_n)
    );

    always_comb begin
        // STOP is high: the CPU starts nothing
        ui_in  = {1'b1, 2'b11, 1'b0, safe_n, 1'b0, 1'b0, 1'b0};
        unused = &{uo_out, uio_out, uio_oe, 1'b0};
    end

    initial begin
        clk    = 1'b0;
        clk_on = 1'b1;
        forever begin
            #(PERIOD / 2);
            if (clk_on) begin
                clk = ~clk;
            end else begin
                clk = 1'b0;
            end
        end
    end

    task automatic clocks(input int unsigned count);
        repeat (count) begin
            @(posedge clk);
        end
        #1;
    endtask

    // A reset with SAFE_N at `level`, held for 20 clocks
    task automatic reset_with(input logic level);
        clk_on = 1'b1;
        safe_n = level;
        rst_n  = 1'b0;
        clocks(20);
    endtask

    // The chip has taken the safe start if SAFE_N was low
    task automatic expect_level(input logic level, input string what);
        clocks(30);
        if (dut.safe_q !== !level) begin
            errors++;
            $display("FAILED: %s (SAFE_N was %0d during the reset)", what, level);
        end
    endtask

    initial begin
        errors = 0;
        for (int unsigned s = 0; s < 2; s++) begin
            // 1
            reset_with(1'(s));
            rst_n = 1'b1;
            #1 safe_n = ~safe_n;
            expect_level(1'(s), "1: a change of SAFE_N right after RST_N rose was taken");

            // 2
            reset_with(1'(s));
            clk_on = 1'b0;
            #(3 * PERIOD) rst_n = 1'b1;
            #1 safe_n = ~safe_n;
            #(3 * PERIOD) clk_on = 1'b1;
            expect_level(1'(s), "2: a change of SAFE_N after RST_N rose without a clock was taken");

            // 3
            for (int unsigned late = 1; late <= 2; late++) begin
                reset_with(1'(s));
                safe_n = ~safe_n;
                clocks(late);
                rst_n = 1'b1;
                expect_level(1'(s), $sformatf("3: a sample of RST_N that settles %0d clocks late let the new level of SAFE_N in", late));
            end

            // 4
            for (int unsigned at = 1; at <= 16; at++) begin
                for (int unsigned width = 1; width <= 7; width++) begin
                    reset_with(1'(s));
                    rst_n = 1'b1;
                    #1 safe_n = ~safe_n;
                    clocks(at);
                    rst_n = 1'b0;
                    clocks(width);
                    rst_n = 1'b1;
                    expect_level(1'(s), $sformatf("4: a pulse of %0d clocks on RST_N, %0d clocks after its release, let the new level of SAFE_N in", width, at));
                end
            end

            // 5
            reset_with(1'(s));
            rst_n = 1'b1;
            clocks(30);
            safe_n = ~safe_n;
            clocks(8);
            rst_n = 1'b0;
            clocks(12);
            rst_n = 1'b1;
            expect_level(s == 0, "5: a new reset did not take the level that SAFE_N had then");
        end

        if (errors == 0) begin
            $display("passed: tt_um_strap_tb");
            $finish;
        end else begin
            $display("FAILED: tt_um_strap_tb, %0d checks", errors);
            $fatal(1);
        end
    end
endmodule
