// Almurut II on the Tang Nano 20K with 8 MB of RAM: the top module of
// asc2.sv, with the FPGA's way into RAM and the SDRAM of its package
// between the chip and the bridge (bridge_wires_8m.sv). The chip sees 8 MB
// of RAM: the bytes from 0x2C000 up are in the SDRAM, the 176 KB below
// stay in the bridge (from 0x30000 and 192 KB with a bridge of v1), and
// the register of the amount of RAM reads 8 MB. The wires, the keys and
// the LEDs are those of asc2.sv, whose comment follows; the LEDs of ACK
// and REQ show the wires to the bridge.
//
// The SDRAM is reached through the ten groups of pins that Sipeed's
// examples name and that the synthesis ties to the die by name. Its clock
// is the inverse of the board's 27 MHz, on which the way into RAM and the
// controller run.
//
// Almurut II on the Tang Nano 20K: the chip in the FPGA, wired to a
// Raspberry Pi Pico or another RP2040 or RP2350 board that does the work
// of the microcontroller of a Tiny Tapeout board.
//
// The module gives the pins of the board to the chip, which is in
// ../fpga-common/bridge_wires.sv with the Tiny Tapeout top module unchanged, the
// delays of its pins, and the guard of the bus. The wires to the bridge
// are on the two rows of pins of the board, which Sipeed's schematic names
// J5 and J6. J5 is the row whose pin next to the USB socket is the 5 V of
// the board. The place of a pin in its row is counted from the USB socket:
//
//   port        FPGA pin row, place Pico job
//   clk27       4                        the 27 MHz clock of the board
//   pi_rst_n    26       J6 11      GP0  the reset, low to reset
//   pi_clk      77       J6 5       GP1  the clock from the bridge
//   uio[0]      73       J6 1       GP2  the bytes of the bus
//   uio[1]      74       J6 2       GP3
//   uio[2]      27       J6 8       GP4
//   uio[3]      28       J6 9       GP5
//   uio[4]      29       J6 12      GP6
//   uio[5]      30       J6 13      GP7
//   uio[6]      31       J6 14      GP8
//   uio[7]      42       J5 5       GP9
//   req         41       J5 6       GP10 REQ, the strobe of the chip
//   pi_ack      48       J5 10      GP11 ACK, the strobe of the bridge
//   pi_irq      56       J5 7       GP12 IRQ, high while a device of the bridge asks
//   pi_stop     54       J5 8       GP13 STOP from the bridge
//   pi_drives   72       J5 17      GP14 high while the bridge drives uio
//   chip_drives 71       J5 18      GP15 high while the chip drives uio
//   kbd_clk     85       J6 4       GP16 the clock line of the keyboard
//   kbd_data    80       J5 4       GP17 the data line of the keyboard
//   pi_dbg_ck   25       J6 10      GP18 the clock of the debug port
//   pi_dbg_di   53       J5 19      GP19 the data input of the debug port
//   dbg_do      52       J5 20      GP20 the data output of the debug port
//
// Readme.md says why each wire has its pin, and which pins of the two rows
// take no wire.
//
// The key S1 chooses the clock of the chip. After the FPGA has taken the
// design it is the clock from the bridge, as on a Tiny Tapeout board. A
// press of S1 changes it to the clock of the board divided by 2, 13.5 MHz,
// and the next press changes it back.
//
// The key S2 turns off the delays of a Tiny Tapeout board between the pins
// and the chip, and the next press turns them on again. With them every
// input of the chip but its clock, and every output, comes 10 to 15 ns
// later (../fpga-common/pin_delay.sv), as through the pads and the multiplexer of
// a Tiny Tapeout chip. After the FPGA has taken the design they are on.
//
// A press of either key counts only while the bridge holds the chip in
// reset.
//
// The two keyboard lines and the two inputs of the debug port have
// pull-ups (asc2.cst). Without their wires they read high: a keyboard that
// sends nothing, and a debug port whose clock never rises. The reset has a
// pull-down on the board: without its wire the chip stays in reset.
//
// The LEDs show the wires: LED0 the clock is the bridge's, LED1 the delays
// are on, LED2 the reset, LED3 STOP, LED4 ACK, LED5 REQ. A low level on
// the pin of an LED lights it.
//
// Three wires are on pins that also go to the audio amplifier of the
// board. The amplifier stays off: its pin of the FPGA is low.
module asc2_8m #(
    parameter int KEY_BITS = 18 // a key counts after 2^18 clocks of 27 MHz, about 10 ms
) (
    input  logic       clk27,
    input  logic       pi_rst_n,
    input  logic       pi_clk,
    inout  wire  [7:0] uio,
    output logic       req,
    input  logic       pi_ack,
    input  logic       pi_irq,
    input  logic       pi_stop,
    input  logic       pi_drives,
    output logic       chip_drives,
    input  logic       kbd_clk,
    input  logic       kbd_data,
    input  logic       pi_dbg_ck,
    input  logic       pi_dbg_di,
    output logic       dbg_do,
    input  logic       key_s1,
    input  logic       key_s2,
    output logic [5:0] led_n,
    output logic       amp_on,

    // The SDRAM in the package
    output logic        O_sdram_clk,
    output logic        O_sdram_cke,
    output logic        O_sdram_cs_n,
    output logic        O_sdram_ras_n,
    output logic        O_sdram_cas_n,
    output logic        O_sdram_wen_n,
    output logic [1:0]  O_sdram_ba,
    output logic [10:0] O_sdram_addr,
    output logic [3:0]  O_sdram_dqm,
    inout  wire  [31:0] IO_sdram_dq
);
    logic [31:0] sdram_dq_out;
    logic        sdram_dq_oe;
    logic        chip_req;
    logic        chip_ack;
    logic       pll_clk;
    logic       is_late;

    logic       div_q;
    logic       board_clk;
    logic       is_pi_clk;
    logic       chosen_clk;
    logic       clk;

    logic [1:0] reset_q; // the reset, as the clock of the board sees it
    logic       in_reset;

    logic       stop;

    // FRAME has no LED here, and the PLL has outputs that nobody needs
    logic       frame;
    logic       pll_lock;
    logic       pll_clkp;
    logic       pll_clkd;
    logic       pll_clkd3;
    logic       unused_pins;

    always_ff @(posedge clk27) begin
        div_q   <= ~div_q;
        reset_q <= {reset_q[0], !pi_rst_n};
    end

    // 199.8 MHz for the delays of the pins: 27 MHz times 37, divided by 5
    rPLL #(
        .FCLKIN    ("27"),
        .IDIV_SEL  (4),
        .FBDIV_SEL (36),
        .ODIV_SEL  (4)
    ) pll (
        .CLKIN    (clk27),
        .CLKFB    (1'b0),
        .RESET    (1'b0),
        .RESET_P  (1'b0),
        .FBDSEL   (6'b000000),
        .IDSEL    (6'b000000),
        .ODSEL    (6'b000000),
        .PSDA     (4'b0000),
        .DUTYDA   (4'b0000),
        .FDLY     (4'b0000),
        .CLKOUT   (pll_clk),
        .CLKOUTP  (pll_clkp),
        .CLKOUTD  (pll_clkd),
        .CLKOUTD3 (pll_clkd3),
        .LOCK     (pll_lock)
    );

    key_toggle #(
        .BITS  (KEY_BITS),
        .START (1'b1)
    ) clock_key (
        .clk    (clk27),
        .key    (key_s1),
        .enable (in_reset),
        .q      (is_pi_clk)
    );

    key_toggle #(
        .BITS  (KEY_BITS),
        .START (1'b1)
    ) delay_key (
        .clk    (clk27),
        .key    (key_s2),
        .enable (in_reset),
        .q      (is_late)
    );

    // The clock that the key has chosen goes onto the clock network of the
    // FPGA, which brings it to every register of the chip at one time
    BUFG clock_buffer (
        .I (chosen_clk),
        .O (clk)
    );

    // The chip, the delays of its pins, the way into RAM, and the guard
    // of the bus
    bridge_wires_8m wires (
        .clk           (clk),
        .delay_clk     (pll_clk),
        .ram_clk       (clk27),
        .ram_rst_n     (!reset_q[1]),
        .is_late       (is_late),
        .rst_n         (pi_rst_n),
        .uio           (uio),
        .req           (req),
        .ack           (pi_ack),
        .irq           (pi_irq),
        .stop          (stop),
        .bridge_drives (pi_drives),
        .chip_drives   (chip_drives),
        .kbd_clk       (kbd_clk),
        .kbd_data      (kbd_data),
        .dbg_ck        (pi_dbg_ck),
        .dbg_di        (pi_dbg_di),
        .dbg_do        (dbg_do),
        .frame         (frame),
        .chip_req      (chip_req),
        .chip_ack      (chip_ack),
        .sdram_cke     (O_sdram_cke),
        .sdram_cs_n    (O_sdram_cs_n),
        .sdram_ras_n   (O_sdram_ras_n),
        .sdram_cas_n   (O_sdram_cas_n),
        .sdram_we_n    (O_sdram_wen_n),
        .sdram_ba      (O_sdram_ba),
        .sdram_addr    (O_sdram_addr),
        .sdram_dqm     (O_sdram_dqm),
        .sdram_dq_out  (sdram_dq_out),
        .sdram_dq_oe   (sdram_dq_oe),
        .sdram_dq_in   (IO_sdram_dq)
    );

    assign IO_sdram_dq = sdram_dq_oe ? sdram_dq_out : 32'bz;
    assign O_sdram_clk = ~clk27;

    always_comb begin
        board_clk   = div_q;
        chosen_clk  = is_pi_clk ? pi_clk : board_clk;
        in_reset    = reset_q[1];

        stop        = pi_stop;

        led_n       = ~{req, pi_ack, stop, !pi_rst_n, is_late, is_pi_clk};
        amp_on      = 1'b0;

        unused_pins = &{frame, chip_req, chip_ack, pll_lock, pll_clkp, pll_clkd, pll_clkd3, 1'b0};
    end
endmodule
