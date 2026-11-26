// Test of the board's top module: the chip in the DE10-Lite, seen from the
// wires of the Pico.
//
// asc2-targets/tiny-tapeout/tb/tt_um_tb.sv tests the pins of the chip. This
// test checks what an FPGA board adds around them: the eight wires of the
// bus that the two sides share, the guard that keeps the FPGA's drivers off
// while the Pico drives, the choice of the clock, the delays, the sources
// of STOP, the wires of the keyboard and of the debug port, and the LEDs.
// ../fpga-common/tb/bridge_tb.svh has the model of the Pico and the seven steps
// of the test, which every FPGA board shares. This file adds the DE10-Lite's
// own part: its 50 MHz clock, its slide switches, and its LEDs.
//
// The seven steps run twice: with SW8 up, when the clock of the chip is the
// Pico's and the clock of the board stands still, and with SW8 down, when
// it is the other way round. Then they run twice more with SW7 up: the
// delays need the clock of the board, which runs in both. SW9, the switch
// of STOP, holds the CPU before its first instruction in every run.
module asc2_tb;
    localparam realtime CLK50_HALF      = 10ns;  // the 50 MHz clock of the board
    localparam bit      HAS_STOP_SWITCH = 1'b1;  // SW9

    `include "bridge_tb.svh"

    logic       clk50_on;
    logic       clk50;
    logic [9:0] SW;
    logic [9:0] LEDR;

    asc2 board (
        .clk50       (clk50),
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
        .SW          (SW),
        .LEDR        (LEDR)
    );

    // The clock of the board runs only while the test lets it
    initial begin
        clk50 = 1'b0;
        forever begin
            #CLK50_HALF clk50 = clk50_on && !clk50;
        end
    end

    task automatic board_start();
        SW = '0;
    endtask

    // SW8 chooses the clock. The other clock stands still, but the delays
    // need the clock of the board.
    task automatic board_choose_clock(input logic is_pi_clk, input logic is_late);
        SW[8]    = is_pi_clk;
        clk50_on = !is_pi_clk || is_late;
    endtask

    // SW7 moves inside the reset, when the clocks run
    task automatic board_choose_delays(input logic is_late);
        SW[7] = is_late;
    endtask

    task automatic board_hold(input logic on);
        SW[9] = on;
    endtask

    // The LEDs, from LEDR0 up: REQ, ACK, the chip drives, the Pico drives,
    // FRAME, IRQ, STOP, the clock is the Pico's, the delays are on, and the
    // reset. FRAME has no wire to the Pico, so the test names its level.
    task automatic check_leds(input logic frame, input string what);
        check(LEDR == {!pi_rst_n, SW[7], SW[8], SW[9] || pi_stop, pi_irq, frame, pi_drives, chip_drives, pi_ack, req}, what);
    endtask
endmodule
