// The chip of Almurut II with the wires to its bridge and the FPGA's way
// into RAM between them: ../fpga-common/bridge_wires.sv with
// asc_ram_bridge.sv and asc_sdram.sv put in at the bus, for the 8 MB build
// of the Tang Nano 20K (asc2_8m.sv).
//
// The chip, the delays of its pins, STOP, IRQ, the keyboard and the debug
// port are as in bridge_wires.sv. The bus of the chip ends at the RAM
// server in asc_ram_bridge.sv: its REQ, FRAME and bytes go there after
// their delays, and the server's ACK and bytes come back to the chip
// through the delays of the inputs. The server answers the FPGA's window
// of RAM from the SDRAM and forwards every other request to the bridge.
// On the board's wires the FPGA is the only master: it sends REQ, the
// bytes and CHIP DRIVES, the bridge answers with ACK, its bytes and BRIDGE
// DRIVES (asc_link_frames.sv), and the FPGA drives uio only while BRIDGE
// DRIVES is low.
module bridge_wires_8m (
    input  logic        clk,            // the clock of the chip
    input  logic        delay_clk,      // 200 MHz for the delays of the pins
    input  logic        ram_clk,        // 27 MHz for the way into RAM and the SDRAM
    input  logic        ram_rst_n,      // the chip's reset as ram_clk sees it
    input  logic        is_late,        // the delays are on
    input  logic        rst_n,          // the reset, low to reset
    inout  wire  [7:0]  uio,            // the bytes of the bus
    output logic        req,            // REQ toward the bridge
    input  logic        ack,            // ACK, the strobe of the bridge
    input  logic        irq,            // IRQ, high while a device of the bridge asks
    input  logic        stop,           // STOP: the CPU waits between two instructions
    input  logic        bridge_drives,  // high while the bridge drives uio
    output logic        chip_drives,    // high while the FPGA drives uio
    input  logic        kbd_clk,        // the clock line of the keyboard
    input  logic        kbd_data,       // the data line of the keyboard
    input  logic        dbg_ck,         // the clock of the debug port
    input  logic        dbg_di,         // the data input of the debug port
    output logic        dbg_do,         // the data output of the debug port
    output logic        frame,          // FRAME of the chip
    output logic        chip_req,       // REQ of the chip, toward the server
    output logic        chip_ack,       // ACK of the server, toward the chip

    // The SDRAM in the package of the FPGA (asc_sdram.sv)
    output logic        sdram_cke,
    output logic        sdram_cs_n,
    output logic        sdram_ras_n,
    output logic        sdram_cas_n,
    output logic        sdram_we_n,
    output logic [1:0]  sdram_ba,
    output logic [10:0] sdram_addr,
    output logic [3:0]  sdram_dqm,
    output logic [31:0] sdram_dq_out,
    output logic        sdram_dq_oe,
    input  logic [31:0] sdram_dq_in
);
    logic [7:0] ui_in;
    logic [7:0] uo_out;
    logic [7:0] uio_out;
    logic [7:0] uio_oe;

    // The same signals at the pins of the chip, before or after their delays
    logic [7:0] ui_pins;
    logic [7:0] uio_late;
    logic       rst_n_late;
    logic [3:0] uo_pins;
    logic [7:0] uio_pins;
    logic       uio_oe_pins;

    // The bus between the chip and the server
    logic [7:0] srv_out;
    logic       srv_oe;
    logic [7:0] chip_uio_in;

    // The SDRAM controller's port
    logic        ram_req, ram_we, ram_ready, ram_done;
    logic [20:0] ram_addr;
    logic [31:0] ram_wdata, ram_rdata;
    logic [3:0]  ram_wmask;

    // The FPGA's side of the board's wires
    logic [7:0] pi_out;
    logic       pi_oe;

    // What the bridge shows for the bench and the LEDs
    logic        paired, stat, answer, fwd_go, late, wrote;
    logic [22:0] low;
    logic [3:0]  what;
    logic [23:0] place;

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
        .d      ({rst_n, ui_pins, chip_uio_in}),
        .q      ({rst_n_late, ui_in, uio_late})
    );

    // The chip drives all eight wires of the bus or none
    pin_delay #(
        .W (13)
    ) delay_out (
        .clk    (delay_clk),
        .enable (is_late),
        .d      ({uo_out[3:0], uio_oe[0], uio_out}),
        .q      ({uo_pins, uio_oe_pins, uio_pins})
    );

    asc_ram_bridge bridge (
        .clk            (ram_clk),
        .rst_n          (ram_rst_n),
        .chip_req       (uo_pins[0]),
        .chip_frame     (uo_pins[3]),
        .chip_uio_out   (uio_pins),
        .chip_ack       (chip_ack),
        .chip_uio_in    (srv_out),
        .chip_uio_in_oe (srv_oe),
        .link_req       (req),
        .link_oe        (pi_oe),
        .link_dout      (pi_out),
        .link_ack       (ack),
        .link_drives    (bridge_drives),
        .link_din       (uio),
        .ram_req        (ram_req),
        .ram_we         (ram_we),
        .ram_addr       (ram_addr),
        .ram_wdata      (ram_wdata),
        .ram_wmask      (ram_wmask),
        .ram_ready      (ram_ready),
        .ram_done       (ram_done),
        .ram_rdata      (ram_rdata),
        .paired         (paired),
        .low            (low),
        .what           (what),
        .place          (place),
        .stat           (stat),
        .answer         (answer),
        .fwd_go         (fwd_go),
        .late           (late),
        .wrote          (wrote)
    );

    asc_sdram sdram (
        .clk          (ram_clk),
        .req          (ram_req),
        .we           (ram_we),
        .addr         (ram_addr),
        .wdata        (ram_wdata),
        .wmask        (ram_wmask),
        .ready        (ram_ready),
        .done         (ram_done),
        .rdata        (ram_rdata),
        .sdram_cke    (sdram_cke),
        .sdram_cs_n   (sdram_cs_n),
        .sdram_ras_n  (sdram_ras_n),
        .sdram_cas_n  (sdram_cas_n),
        .sdram_we_n   (sdram_we_n),
        .sdram_ba     (sdram_ba),
        .sdram_addr   (sdram_addr),
        .sdram_dqm    (sdram_dqm),
        .sdram_dq_out (sdram_dq_out),
        .sdram_dq_oe  (sdram_dq_oe),
        .sdram_dq_in  (sdram_dq_in)
    );

    assign uio = (pi_oe && !bridge_drives) ? pi_out : 8'bzzzz_zzzz;

    always_comb begin
        // The server's bytes while it drives; the chip's own otherwise
        chip_uio_in = srv_oe ? srv_out : uio_pins;
        ui_pins     = {stop, kbd_data, kbd_clk, dbg_di, 1'b1, dbg_ck, irq, chip_ack};

        chip_req    = uo_pins[0];
        dbg_do      = uo_pins[1];
        chip_drives = pi_oe;
        frame       = uo_pins[3];

        unused_pins = &{uo_out[7:4], uo_pins[2], uio_oe[7:1], uio_oe_pins,
                        paired, low, what, place, stat, answer, fwd_go, late, wrote, 1'b0};
    end
endmodule
