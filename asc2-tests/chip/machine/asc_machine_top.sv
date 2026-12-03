// The whole machine of the Tang Nano 20K with 8 MB, as the test program
// ../asc_trace.cpp sees it: the chip, the FPGA's way into RAM between the
// chip and the bridge (asc_ram_bridge.sv: the RAM server, the job, the
// turns and the frames of the board's link, the copier, the mover and the
// arbiter), the controller of the SDRAM and a model of the SDRAM. The
// ports are the ones of ../asc_trace_top.sv and BRIDGE DRIVES, so the
// program that plays the RP2040 at the chip's pins there plays the bridge
// at the board's wires here.
//
// The parts are wired as in bridge_wires_8m.sv of
// ../../../asc2-targets/tang-nano-20k, with these differences:
// * One clock runs the chip, the way into RAM and the SDRAM. The pins have
//   no delays.
// * The bridge is asc_trace.cpp's model of the RP2040 with 8 MB of RAM,
//   built with RP_BEHIND_FPGA. It is a bridge of v1: it answers the FPGA's
//   pairing with ERROR, and the FPGA stays unpaired, its window of RAM
//   from 0x30000 (LOW_UNPAIRED of asc_link_turns.sv) to 8 MB. The bridge
//   answers what the job forwards from its own RAM and devices, and its
//   disk reaches RAM only below 0x30000 (RP_DMA_SIZE). The paired paths,
//   the copier's orders and the job's pictures, wait for a bridge with the
//   8 MB mode, and do not run here.
// * The SDRAM starts with every byte 0xff, as the RAM of the emulator with
//   `-r` (trace_dirty_ram of trace_common.h).
//
// The module is for simulation only. It reads the registers of the CPU
// through their paths inside the chip, as ../asc_trace_top.sv does, and
// writes the chip's bus log from the state of the server: asc_trace.cpp
// logs only what reaches the bridge. Two variables of the environment set
// it up, since asc_trace.cpp has no options for them:
// * ASC_MACHINE_BUS names the file of the chip's bus log, in the form of
//   trace_print_bus_rows of trace_common.h. Without it there is no log.
// * ASC_PLANT is a number of clocks. At the first read of the SDRAM from
//   that clock on, every bit of the word to be read is turned over in the
//   model of the SDRAM, for the test that a changed word is noticed.
module asc_machine_top #(
    parameter int RAM_BYTES = 8 << 20
) (
    input  logic         clk,
    input  logic         rst_n,
    input  logic [7:0]   ui_in,
    output logic [7:0]   uo_out,
    input  logic [7:0]   uio_in,
    output logic [7:0]   uio_out,
    output logic [7:0]   uio_oe,
    input  logic         rp_drives,     // BRIDGE DRIVES
    // The test steps the timer, and one step of the timer
    input  logic         test_tick_on,
    input  logic         test_tick,
    // The CPU is between two instructions, starts a fetch, has finished
    // an instruction
    output logic         cpu_boundary,
    output logic         cpu_fetch,
    output logic         cpu_retired,
    output logic         cpu_halted,
    output logic         cpu_double_fault,
    output logic [31:0]  cpu_ip,
    output logic [31:0]  cpu_inst,
    // r0 to r7, fp, the stack pointer of kernel mode, lr, and the stack
    // pointer of user mode, 32 bits each, r0 in the lowest bits
    output logic [383:0] cpu_regs,
    output logic [5:0]   cpu_flags,
    output logic [5:0]   cpu_cr0,
    output logic [31:0]  cpu_cr1,
    output logic [31:0]  cpu_cr2,
    output logic [31:0]  cpu_cr3,
    output logic [5:0]   cpu_cr4,
    output logic [31:0]  cpu_cr5,
    // The kernel has locked the debug port
    output logic         cpu_dbg_locked
);
    import "DPI-C" function string asc_machine_getenv(input string name);

    localparam int STDERR = 32'h8000_0002;

    // The chip's pins
    logic [7:0] chip_ui_in;
    logic [7:0] chip_uo_out;
    logic [7:0] chip_uio_in;
    logic [7:0] chip_uio_out;
    logic [7:0] chip_uio_oe;

    // The bus between the chip and the server
    logic       chip_ack;
    logic [7:0] srv_out;
    logic       srv_oe;

    // The SDRAM controller's port
    logic        ram_req, ram_we, ram_ready, ram_done;
    logic [20:0] ram_addr;
    logic [31:0] ram_wdata, ram_rdata;
    logic [3:0]  ram_wmask;

    // The FPGA's side of the board's wires
    logic       pi_req;
    logic [7:0] pi_out;
    logic       pi_oe;

    // What the way into RAM shows for the bench and the LEDs
    logic        paired, stat, answer, fwd_go, late, wrote;
    logic [22:0] low;
    logic [3:0]  what;
    logic [23:0] place;

    // The pins of the SDRAM
    logic        sdram_cke, sdram_cs_n, sdram_ras_n, sdram_cas_n, sdram_we_n;
    logic [1:0]  sdram_ba;
    logic [10:0] sdram_addr;
    logic [3:0]  sdram_dqm;
    logic [31:0] sdram_dq_out, sdram_dq_in;
    logic        sdram_dq_oe;
    int          sdram_errors, sdram_refreshes;

    // The free outputs of the chip have no wire on the board
    logic unused;

    tt_um_toksaitov_almurut2 chip (
        .ui_in        (chip_ui_in),
        .uo_out       (chip_uo_out),
        .uio_in       (chip_uio_in),
        .uio_out      (chip_uio_out),
        .uio_oe       (chip_uio_oe),
        .test_tick_on (test_tick_on),
        .test_tick    (test_tick),
        .ena          (1'b1),
        .clk          (clk),
        .rst_n        (rst_n)
    );

    asc_ram_bridge bridge (
        .clk            (clk),
        .rst_n          (rst_n),
        .chip_req       (chip_uo_out[0]),
        .chip_frame     (chip_uo_out[3]),
        .chip_uio_out   (chip_uio_out),
        .chip_ack       (chip_ack),
        .chip_uio_in    (srv_out),
        .chip_uio_in_oe (srv_oe),
        .link_req       (pi_req),
        .link_oe        (pi_oe),
        .link_dout      (pi_out),
        .link_ack       (ui_in[0]),
        .link_drives    (rp_drives),
        .link_din       (uio_in),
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
        .clk          (clk),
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

    sdram_model ram (
        .clk       (clk),
        .cke       (sdram_cke),
        .cs_n      (sdram_cs_n),
        .ras_n     (sdram_ras_n),
        .cas_n     (sdram_cas_n),
        .we_n      (sdram_we_n),
        .ba        (sdram_ba),
        .addr      (sdram_addr),
        .dqm       (sdram_dqm),
        .dq_out    (sdram_dq_out),
        .dq_oe     (sdram_dq_oe),
        .dq_in     (sdram_dq_in),
        .errors    (sdram_errors),
        .refreshes (sdram_refreshes)
    );

    always_comb begin
        // The server's bytes while it drives; the chip's own otherwise
        chip_uio_in = srv_oe ? srv_out : chip_uio_out;
        chip_ui_in  = {ui_in[7:4], 1'b1, ui_in[2:1], chip_ack};

        // The board's wires to the bridge: the FPGA's REQ, CHIP DRIVES and
        // bytes, and the chip's debug output. The board has no wire for
        // FRAME, and the FPGA's own transactions come while the chip's
        // FRAME is low, so the bridge reads FRAME high
        uo_out  = {4'b0000, 1'b1, pi_oe, chip_uo_out[1], pi_req};
        uio_out = pi_out;
        uio_oe  = {8{pi_oe}};

        unused = &{chip_uo_out[7:4], chip_uo_out[2], chip_uio_oe, ui_in[3], sdram_refreshes,
                   paired, low, what, place, stat, answer, fwd_go, late, wrote, row_hdr[1:0], 1'b0};
    end

    always_comb begin
        cpu_boundary     = (chip.soc.cpu.state_q == chip.soc.cpu.S_BOUNDARY);
        cpu_fetch        = (chip.soc.cpu.state_q == chip.soc.cpu.S_FETCH);
        cpu_retired      = (chip.soc.cpu.state_q == chip.soc.cpu.S_RETIRE);
        cpu_halted       = chip.soc.cpu.halted_q;
        cpu_double_fault = chip.soc.cpu.double_fault_q;
        cpu_ip           = chip.soc.cpu.ip_q;
        cpu_inst         = chip.soc.cpu.ir_q;
        for (int i = 0; i < 12; i++) begin
            cpu_regs[32 * i +: 32] = chip.soc.cpu.regs.words_q[i];
        end
        cpu_flags        = chip.soc.cpu.flags_q;
        cpu_cr0          = chip.soc.cpu.cr0_q;
        cpu_cr1          = chip.soc.cpu.cr1_q;
        cpu_cr2          = chip.soc.cpu.cr2_q;
        cpu_cr3          = {chip.soc.cpu.cr3_q, 12'd0};
        cpu_cr4          = chip.soc.cpu.cr4_q;
        cpu_cr5          = {5'd0, chip.soc.cpu.cr5_q};
        cpu_dbg_locked   = chip.soc.cpu.dbg_lock_q;
    end

    /* The Bus Log, the Planted Word and the Rules of the SDRAM */

    int          bus_fd;
    logic        plant_on;
    longint      plant_at;
    // These start at time zero, as the counters of a bench
    /* verilator lint_off PROCASSINIT */
    longint      clocks_q = 0;
    logic        logged_q = 1'b0;   // the last new request is in the log
    logic        planted_q = 1'b0;
    logic        sdram_bad_q = 1'b0;
    /* verilator lint_on PROCASSINIT */

    logic        row_now;
    logic [7:0]  row_hdr;
    int          row_size;
    logic [31:0] row_mask;
    logic [31:0] row_data;
    string       row_kind;

    initial begin
        string name;
        string plant;

        name = asc_machine_getenv("ASC_MACHINE_BUS");
        bus_fd = 0;
        if (name != "") begin
            bus_fd = $fopen(name, "w");
            if (bus_fd == 0) begin
                $fwrite(STDERR, "Failed to create the bus log file %s\n", name);
            end else begin
                $fwrite(bus_fd, "kind,mode,size,addr,data,stat\n");
            end
        end

        plant = asc_machine_getenv("ASC_PLANT");
        plant_on = 1'b0;
        plant_at = 0;
        if (plant != "") begin
            plant_on = $sscanf(plant, "%d", plant_at) == 1;
        end

        /* verilator lint_off MULTIDRIVEN */
        for (int i = 0; i < RAM_BYTES / 4; i++) begin
            ram.mem[i] = '1;
        end
        /* verilator lint_on MULTIDRIVEN */
    end

    // A row of the log is the server's last new request, when the server
    // starts to send its answer for the first time: a retry of the chip
    // gets the same answer again, and the bridge logs a request once
    always_comb begin
        row_now  = rst_n && bridge.server.frame_s && bridge.server.state_q == bridge.server.SV_RESOLVE &&
                   bridge.server.same && bridge.server.kept_q && bridge.server.kept_lost_q == 3'd0;
        row_hdr  = bridge.server.cur_hdr_q;
        row_size = 1 << row_hdr[5:4];
        row_mask = row_size == 4 ? 32'hffff_ffff : (32'd1 << (8 * row_size)) - 32'd1;
        if (row_hdr[7]) begin
            row_data = bridge.server.cur_wdata_q & row_mask;
        end else if (bridge.server.kept_status_q == 3'd0) begin
            row_data = bridge.server.kept_rdata_q & row_mask;
        end else begin
            row_data = '0;
        end
        if (row_hdr[6]) begin
            row_kind = "next";
        end else if (row_hdr[3]) begin
            row_kind = "fetch";
        end else if (row_hdr[7]) begin
            row_kind = "write";
        end else begin
            row_kind = "read";
        end
    end

    always_ff @(posedge clk) begin
        clocks_q <= clocks_q + 1;

        if (bridge.server.classify) begin
            logged_q <= 1'b0;
        end else if (row_now && !logged_q) begin
            logged_q <= 1'b1;
            if (bus_fd != 0) begin
                $fwrite(bus_fd, "%s,%s,%0d,%08x,%08x,%0d\n", row_kind, row_hdr[2] ? "k" : "u", row_size,
                        bridge.server.cur_eaddr_q, row_data, bridge.server.kept_status_q);
            end
        end

        /* verilator lint_off MULTIDRIVEN */
        if (plant_on && !planted_q && clocks_q >= plant_at && ram_req && !ram_we) begin
            ram.mem[ram_addr] <= ~ram.mem[ram_addr];
            planted_q <= 1'b1;
            $fwrite(STDERR, "The word at %08x of the SDRAM was turned over at clock %0d\n", {9'd0, ram_addr, 2'b00}, clocks_q);
        end
        /* verilator lint_on MULTIDRIVEN */

        if (sdram_errors != 0 && !sdram_bad_q) begin
            sdram_bad_q <= 1'b1;
            $fwrite(STDERR, "The model of the SDRAM saw a rule of the part broken at clock %0d\n", clocks_q);
        end
    end
endmodule
