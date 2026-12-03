// The controller of the SDRAM in the package of the GW2AR-18, the FPGA of
// the Tang Nano 20K: 64 Mbit as 4 banks of 2048 rows of 256 columns of 32
// bits, 8 MB. It sets the part up once, after the FPGA has taken its
// design, refreshes it, and reads or writes one word at a time, with a
// byte mask for writes of one, two or four bytes.
//
// The pins are the names of the embedded SDRAM in Sipeed's examples of the
// board, which the synthesis tool ties to the die by name: O_sdram_clk, O_sdram_cke, O_sdram_cs_n, O_sdram_ras_n,
// O_sdram_cas_n, O_sdram_wen_n, O_sdram_ba[1:0], O_sdram_addr[10:0],
// O_sdram_dqm[3:0] and IO_sdram_dq[31:0]. The top module makes the data
// pins from `sdram_dq_out`, `sdram_dq_oe` and `sdram_dq_in`, and gives the
// part the inverse of `clk` as O_sdram_clk, so that the part takes each
// command half a clock after this module sets it, and the read data are
// steady half a clock before this module takes them.
//
// The timing is that of a 64 Mbit SDR SDRAM of speed grade -7 (PC133),
// which a faster part meets as well: tRCD and tRP 20 ns, tRAS 42 ns, tRC and tRFC 70 ns,
// tWR two clocks, tMRD two clocks, 4096 refreshes in 64 ms, and 200 us of
// rest after power before the first command. At the 27 MHz of the board
// each delay but the rest is one or two clocks. The mode is CAS latency 2
// and bursts of one word. Every row is closed after its access, so each
// access is ACTIVE, READ or WRITE, PRECHARGE, and takes 4 clocks for a
// write and 6 for a read.
//
// A request is taken at a clock edge where `req` and `ready` are both
// high; `addr` is the word's address, its bank, row and column. `done` is
// high for one clock when the read data are in `rdata`, or when a write
// has gone to the part.
module asc_sdram #(
    parameter int CLK_KHZ = 27_000
) (
    input  logic        clk,

    input  logic        req,
    input  logic        we,
    input  logic [20:0] addr,  // bank [20:19], row [18:8], column [7:0]
    input  logic [31:0] wdata,
    input  logic [3:0]  wmask, // the bytes to write
    output logic        ready,
    output logic        done,
    output logic [31:0] rdata,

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
    // Clocks that last at least `ns` nanoseconds, at least one
    localparam int T_RCD = (20 * CLK_KHZ + 999_999) / 1_000_000;
    localparam int T_RP  = (20 * CLK_KHZ + 999_999) / 1_000_000;
    localparam int T_RAS = (42 * CLK_KHZ + 999_999) / 1_000_000;
    localparam int T_RFC = (70 * CLK_KHZ + 999_999) / 1_000_000;
    localparam int T_WR  = 2;
    localparam int T_MRD = 2;
    localparam int CL    = 2;

    // 200 us of rest, and a refresh every 15.6 us less a margin for an
    // access that is under way when the refresh falls due
    localparam int REST_CYCLES    = 200 * CLK_KHZ / 1_000 + 1;
    localparam int REFRESH_CYCLES = 15_625 * CLK_KHZ / 1_000_000 - 16;
    localparam int INIT_REFRESHES = 8;

    // The clocks from READ to PRECHARGE beyond the one that takes the
    // data, and from WRITE to PRECHARGE, so that a row is open for tRAS
    localparam int READ_HOLD  = (T_RAS > T_RCD + CL + 1) ? T_RAS - T_RCD - CL - 1 : 0;
    localparam int WRITE_HOLD = (T_RAS - T_RCD > T_WR) ? T_RAS - T_RCD : T_WR;

    // CS#, RAS#, CAS#, WE#
    localparam logic [3:0] CMD_NOP       = 4'b0111;
    localparam logic [3:0] CMD_ACTIVE    = 4'b0011;
    localparam logic [3:0] CMD_READ      = 4'b0101;
    localparam logic [3:0] CMD_WRITE     = 4'b0100;
    localparam logic [3:0] CMD_PRECHARGE = 4'b0010;
    localparam logic [3:0] CMD_REFRESH   = 4'b0001;
    localparam logic [3:0] CMD_MODE      = 4'b0000;

    // Mode register: CAS latency 2 (A6:A4), sequential bursts of one (A3:A0)
    localparam logic [10:0] MODE = 11'b000_0010_0000;

    typedef enum logic [2:0] {
        S_REST,     // power up, then PRECHARGE all
        S_INIT,     // the refreshes of the set-up, then the mode
        S_IDLE,     // every bank closed
        S_ACCESS,   // the row is open: READ or WRITE
        S_CAPTURE,  // the read data are on the pins
        S_PRECHARGE // close the row
    } state_t;

    // The registers start when the FPGA has taken its design
    /* verilator lint_off PROCASSINIT */
    state_t      state_q   = S_REST;
    logic [15:0] delay_q   = 16'(REST_CYCLES); // NOP clocks before the next command
    logic [11:0] refresh_q = '0;               // clocks left until a refresh is due
    logic [3:0]  refs_q    = '0;
    logic [3:0]  cmd_q     = CMD_NOP;
    /* verilator lint_on PROCASSINIT */

    logic        we_q;
    logic [7:0]  col_q;
    logic [31:0] wdata_q;
    logic [3:0]  wmask_q;
    logic        done_q;
    logic [31:0] rdata_q;
    logic [1:0]  ba_q;
    logic [10:0] addr_q;
    logic [3:0]  dqm_q;
    logic        dq_oe_q;

    always_ff @(posedge clk) begin
        cmd_q   <= CMD_NOP;
        dq_oe_q <= 1'b0;
        dqm_q   <= 4'b0000;
        done_q  <= 1'b0;
        if (refresh_q != 0) begin
            refresh_q <= refresh_q - 1'b1;
        end
        if (delay_q != 0) begin
            delay_q <= delay_q - 1'b1;
        end else begin
            case (state_q)
                S_REST: begin
                    cmd_q   <= CMD_PRECHARGE;
                    addr_q  <= 11'b100_0000_0000; // A10: all banks
                    delay_q <= 16'(T_RP - 1);
                    refs_q  <= 4'(INIT_REFRESHES);
                    state_q <= S_INIT;
                end
                S_INIT: begin
                    if (refs_q != 0) begin
                        cmd_q   <= CMD_REFRESH;
                        refs_q  <= refs_q - 1'b1;
                        delay_q <= 16'(T_RFC - 1);
                    end else begin
                        cmd_q     <= CMD_MODE;
                        ba_q      <= 2'b00;
                        addr_q    <= MODE;
                        delay_q   <= 16'(T_MRD - 1);
                        refresh_q <= 12'(REFRESH_CYCLES);
                        state_q   <= S_IDLE;
                    end
                end
                S_IDLE: begin
                    if (refresh_q == 0) begin
                        cmd_q     <= CMD_REFRESH;
                        delay_q   <= 16'(T_RFC - 1);
                        refresh_q <= 12'(REFRESH_CYCLES);
                    end else if (req) begin
                        cmd_q   <= CMD_ACTIVE;
                        ba_q    <= addr[20:19];
                        addr_q  <= addr[18:8];
                        col_q   <= addr[7:0];
                        we_q    <= we;
                        wdata_q <= wdata;
                        wmask_q <= wmask;
                        delay_q <= 16'(T_RCD - 1);
                        state_q <= S_ACCESS;
                    end
                end
                S_ACCESS: begin
                    addr_q <= {3'b000, col_q};
                    if (we_q) begin
                        cmd_q   <= CMD_WRITE;
                        dq_oe_q <= 1'b1;
                        dqm_q   <= ~wmask_q;
                        done_q  <= 1'b1;
                        delay_q <= 16'(WRITE_HOLD - 1);
                        state_q <= S_PRECHARGE;
                    end else begin
                        cmd_q   <= CMD_READ;
                        delay_q <= 16'(CL);
                        state_q <= S_CAPTURE;
                    end
                end
                S_CAPTURE: begin
                    rdata_q <= sdram_dq_in;
                    done_q  <= 1'b1;
                    delay_q <= 16'(READ_HOLD);
                    state_q <= S_PRECHARGE;
                end
                S_PRECHARGE: begin
                    cmd_q   <= CMD_PRECHARGE;
                    addr_q  <= 11'b000_0000_0000; // the bank in ba_q
                    delay_q <= 16'(T_RP - 1);
                    state_q <= S_IDLE;
                end
                default: begin
                    state_q <= S_IDLE;
                end
            endcase
        end
    end

    always_ff @(posedge clk) begin
        if (state_q == S_ACCESS && delay_q == 0 && we_q) begin
            sdram_dq_out <= wdata_q;
        end
    end

    always_comb begin
        ready       = state_q == S_IDLE && delay_q == 0 && refresh_q != 0;
        done        = done_q;
        rdata       = rdata_q;
        sdram_cke   = 1'b1;
        sdram_cs_n  = cmd_q[3];
        sdram_ras_n = cmd_q[2];
        sdram_cas_n = cmd_q[1];
        sdram_we_n  = cmd_q[0];
        sdram_ba    = ba_q;
        sdram_addr  = addr_q;
        sdram_dqm   = dqm_q;
        sdram_dq_oe = dq_oe_q;
    end
endmodule
