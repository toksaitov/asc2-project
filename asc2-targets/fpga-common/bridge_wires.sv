// The chip of Almurut II with the wires to its bridge, as every FPGA board
// here has them. The top module of a board gives this module the pins of
// the board, a clock for the chip, and a clock for the delays.
//
// The module holds the Tiny Tapeout top module unchanged and adds two
// things around it.
//
// The delays of a Tiny Tapeout board. While `is_late` is high, every input
// of the chip but its clock, and every output, comes 10 to 15 ns later
// (pin_delay.sv), as through the pads and the multiplexer of a Tiny Tapeout
// chip. While it is low, the pins are the chip's. `is_late` changes only
// while the bridge holds the chip in reset.
//
// A guard on the bus. The FPGA and the bridge both drive the eight wires of
// the bus, and a mistake in either one would set two outputs against each
// other. The bridge raises `bridge_drives` while it drives, and this module
// keeps its own drivers off during that time. The bridge does the same
// with `chip_drives`.
//
// The input SAFE_N of the chip (ui_in[3]) has no wire to the bridge: this
// module holds it high, for the chip as it is. A build with the macro
// ASC_SAFE_START holds it low, and the chip takes the safe start at every
// reset (asc_cpu.sv of the chip).
//
// A build with the macro ASC_PLANT_WIRE holds the wire D3 of the bus
// (uio[3]) low, as a short to ground would, for the bridge's test of the
// wires: the bridge must name D3 and keep the chip in reset. It holds it
// only while the bridge does not drive the bus (`bridge_drives` low). The
// pin goes straight to the enable of D3, with no clock between, and the
// bridge raises it in the same step that turns its outputs on, so its bus
// traffic drives against D3 only while the change passes through the FPGA.
// The bridge's test of the wires finds D3 low with the pull-up and stops
// there, so it does not drive D3 against this wire.
module bridge_wires (
    input  logic       clk,           // the clock of the chip
    input  logic       delay_clk,     // 200 MHz for the delays of the pins
    input  logic       is_late,       // the delays are on
    input  logic       rst_n,         // the reset, low to reset
    inout  wire  [7:0] uio,           // the bytes of the bus
    output logic       req,           // REQ, the strobe of the chip
    input  logic       ack,           // ACK, the strobe of the bridge
    input  logic       irq,           // IRQ, high while a device of the bridge asks
    input  logic       stop,          // STOP: the CPU waits between two instructions
    input  logic       bridge_drives, // high while the bridge drives uio
    output logic       chip_drives,   // high while the chip drives uio
    input  logic       kbd_clk,       // the clock line of the keyboard
    input  logic       kbd_data,      // the data line of the keyboard
    input  logic       dbg_ck,        // the clock of the debug port
    input  logic       dbg_di,        // the data input of the debug port
    output logic       dbg_do,        // the data output of the debug port
    output logic       frame,         // FRAME, which has no wire to the bridge
    output logic       bus_off        // BUS_OFF: the chip has given the bus up; no wire to the bridge on the bench
);
    logic [7:0] ui_in;
    logic [7:0] uo_out;
    logic [7:0] uio_out;
    logic [7:0] uio_oe;

    // The same signals at the pins, before or after their delays
    logic [7:0] ui_pins;
    logic [7:0] uio_late;
    logic       rst_n_late;
    logic [4:0] uo_pins;
    logic [7:0] uio_pins;
    logic       uio_oe_pins;

    // The free outputs of the chip have no wire
    logic       unused_pins;

    tt_um_toksaitov_almurut2 chip (
        .ui_in   (ui_in),
        .uo_out  (uo_out),
        .uio_in  (uio_late),
        .uio_out (uio_out),
        .uio_oe  (uio_oe),
        .ena     (1'b1),
        .clk     (clk),
        .rst_n   (rst_n_late)
    );

    pin_delay #(
        .W (17)
    ) delay_in (
        .clk    (delay_clk),
        .enable (is_late),
        .d      ({rst_n, ui_pins, uio}),
        .q      ({rst_n_late, ui_in, uio_late})
    );

    // The chip drives all eight wires of the bus or none
    pin_delay #(
        .W (14)
    ) delay_out (
        .clk    (delay_clk),
        .enable (is_late),
        .d      ({uo_out[5], uo_out[3:0], uio_oe[0], uio_out}),
        .q      ({uo_pins, uio_oe_pins, uio_pins})
    );

`ifdef ASC_PLANT_WIRE
    logic unused_planted; // the chip's own level of D3, which the plant replaces

    assign unused_planted = uio_pins[3];
    assign uio[7:4] = (uio_oe_pins && !bridge_drives) ? uio_pins[7:4] : 4'bzzzz;
    assign uio[3]   = bridge_drives ? 1'bz : 1'b0;
    assign uio[2:0] = (uio_oe_pins && !bridge_drives) ? uio_pins[2:0] : 3'bzzz;
`else
    assign uio = (uio_oe_pins && !bridge_drives) ? uio_pins : 8'bzzzz_zzzz;
`endif

`ifdef ASC_SAFE_START
    localparam logic SAFE_N = 1'b0;
`else
    localparam logic SAFE_N = 1'b1;
`endif

    always_comb begin
        ui_pins     = {stop, kbd_data, kbd_clk, dbg_di, SAFE_N, dbg_ck, irq, ack};

        req         = uo_pins[0];
        dbg_do      = uo_pins[1];
        chip_drives = uo_pins[2];
        frame       = uo_pins[3];
        bus_off     = uo_pins[4];

        unused_pins = &{uo_out[7:6], uo_out[4], uio_oe[7:1], 1'b0};
    end
endmodule
