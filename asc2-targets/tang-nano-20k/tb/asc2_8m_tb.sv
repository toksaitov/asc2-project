// Test of the board's 8 MB top module (asc2_8m.sv): the same steps as
// asc2_tb.sv, with the way into RAM between the chip and the wires and a
// model of the SDRAM on its pins. The program of the steps writes its word
// into the RAM that stays in the bridge, so every request of the chip goes
// through the server to the model of the bridge, and the steps check the
// wires as they do without the server.
//
// Test of the board's top module: the chip in the Tang Nano 20K, seen from
// the wires of the bridge.
//
// ../fpga-common/tb/bridge_tb.svh has the model of the bridge and the seven steps
// of the test, which every FPGA board shares. This file adds the Tang Nano
// 20K's own part: its 27 MHz clock, its two keys, and its LEDs.
//
// The seven steps run twice: with the clock of the bridge, and with the
// clock of the board, which a press of S1 chooses. Then they run twice
// more with the delays, which a press of S2 turns on. The clock of the
// board runs in all four, as the keys and the delays need it. The board
// has no switch of STOP: the bridge alone holds the CPU.
//
// After the reset of every run the test presses both keys once more: a
// press outside the reset must change nothing.
module asc2_8m_tb;
    localparam realtime     CLK27_HALF      = 18.519ns; // the 27 MHz clock of the board
    localparam int unsigned KEY_BITS        = 3;        // a key counts after 8 clocks here
    localparam int unsigned KEY_CLOCKS      = 16;       // clocks for a key to count
    localparam bit          HAS_STOP_SWITCH = 1'b0;

    `include "bridge_8m_tb.svh"

    logic       clk27;
    logic       key_s1;
    logic       key_s2;
    logic [5:0] led_n;
    logic       amp_on;

    logic        sdram_clk, sdram_cke, sdram_cs_n, sdram_ras_n, sdram_cas_n, sdram_we_n;
    logic [1:0]  sdram_ba;
    logic [10:0] sdram_addr;
    logic [3:0]  sdram_dqm;
    wire  [31:0] sdram_dq;
    logic [31:0] model_dq;
    int          sdram_errors, sdram_refreshes;

    sdram_model model (
        .clk       (clk27),
        .cke       (sdram_cke),
        .cs_n      (sdram_cs_n),
        .ras_n     (sdram_ras_n),
        .cas_n     (sdram_cas_n),
        .we_n      (sdram_we_n),
        .ba        (sdram_ba),
        .addr      (sdram_addr),
        .dqm       (sdram_dqm),
        .dq_out    (board.sdram_dq_out),
        .dq_oe     (board.sdram_dq_oe),
        .dq_in     (model_dq),
        .errors    (sdram_errors),
        .refreshes (sdram_refreshes)
    );

    assign sdram_dq = board.sdram_dq_oe ? 32'bz : model_dq;

    // The part's rules hold through every step; its clock is the inverse
    // of the board's, which the model takes as it is
    initial begin
        wait (sdram_errors != 0);
        $display("FAILED: asc2_8m_tb, the controller broke a rule of the SDRAM");
        $fatal(1);
    end
    /* verilator lint_off UNUSEDSIGNAL */
    logic unused_8m;
    assign unused_8m = &{sdram_clk, 1'b0} | (sdram_refreshes == 0);
    /* verilator lint_on UNUSEDSIGNAL */

    asc2_8m #(
        .KEY_BITS (KEY_BITS)
    ) board (
        .clk27       (clk27),
        .pi_rst_n    (pi_rst_n),
        .pi_clk      (pi_clk),
        .uio         (uio),
        .req         (req),
        .pi_ack      (pi_ack),
        .pi_irq      (pi_irq),
        .pi_stop     (pi_stop),
        .pi_drives   (pi_drives),
        .chip_drives (chip_drives),
        .kbd_clk     (kbd_clk),
        .kbd_data    (kbd_data),
        .pi_dbg_ck   (pi_dbg_ck),
        .pi_dbg_di   (pi_dbg_di),
        .dbg_do      (dbg_do),
        .key_s1      (key_s1),
        .key_s2      (key_s2),
        .led_n       (led_n),
        .amp_on      (amp_on),
        .O_sdram_clk   (sdram_clk),
        .O_sdram_cke   (sdram_cke),
        .O_sdram_cs_n  (sdram_cs_n),
        .O_sdram_ras_n (sdram_ras_n),
        .O_sdram_cas_n (sdram_cas_n),
        .O_sdram_wen_n (sdram_we_n),
        .O_sdram_ba    (sdram_ba),
        .O_sdram_addr  (sdram_addr),
        .O_sdram_dqm   (sdram_dqm),
        .IO_sdram_dq   (sdram_dq)
    );

    initial begin
        clk27 = 1'b0;
        forever begin
            #CLK27_HALF clk27 = ~clk27;
        end
    end

    // Holds S1 or S2 down for long enough to count, and lets it go
    task automatic press(input logic is_s2);
        if (is_s2) begin
            key_s2 = 1'b1;
        end else begin
            key_s1 = 1'b1;
        end
        repeat (KEY_CLOCKS) begin
            @(posedge clk27);
        end
        key_s1 = 1'b0;
        key_s2 = 1'b0;
        repeat (KEY_CLOCKS) begin
            @(posedge clk27);
        end
    endtask

    // After the FPGA has taken the design, the clock is the bridge's and
    // the delays are on
    task automatic board_start();
        key_s1 = 1'b0;
        key_s2 = 1'b0;
        repeat (KEY_CLOCKS) begin
            @(posedge clk27);
        end
        check(board.is_pi_clk && board.is_late, "the board does not start with the clock of the bridge and with the delays");
        check(!amp_on, "the amplifier of the board is on");
    endtask

    // S1 changes the clock
    /* verilator lint_off UNUSEDSIGNAL */
    task automatic board_choose_clock(input logic is_pi_clk, input logic is_late);
    /* verilator lint_on UNUSEDSIGNAL */
        if (board.is_pi_clk != is_pi_clk) begin
            press(1'b0);
        end
        check(board.is_pi_clk == is_pi_clk, "S1 does not change the clock of the chip");
    endtask

    // S2 changes the delays
    task automatic board_choose_delays(input logic is_late);
        if (board.is_late != is_late) begin
            press(1'b1);
        end
        check(board.is_late == is_late, "S2 does not change the delays");
    endtask

    // The board has no switch of STOP. This runs once the reset is over:
    // the two keys must change nothing now.
    task automatic board_hold(input logic on);
        logic was_pi_clk = board.is_pi_clk;
        logic was_late   = board.is_late;

        if (!on) begin
            press(1'b0);
            press(1'b1);
            check(board.is_pi_clk == was_pi_clk && board.is_late == was_late, "a key has changed its choice outside the reset");
        end
    endtask

    // The LEDs, from LED0 up: the clock is the bridge's, the delays are on,
    // the reset, STOP, ACK, and REQ. A low level lights an LED. FRAME has
    // no LED on this board.
    /* verilator lint_off UNUSEDSIGNAL */
    task automatic check_leds(input logic frame, input string what);
    /* verilator lint_on UNUSEDSIGNAL */
        check(led_n == ~{req, pi_ack, pi_stop, !pi_rst_n, board.is_late, board.is_pi_clk}, what);
    endtask
endmodule
