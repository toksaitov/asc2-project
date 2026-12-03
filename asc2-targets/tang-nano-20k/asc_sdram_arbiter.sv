// The arbiter in front of asc_sdram.sv: two ports share the SDRAM, port 0
// the RAM server's (the chip's accesses) and port 1 the mover's (the
// copier's queue and the pictures' reads). It gives the SDRAM to one access
// at a time; when both ports ask at once they take turns, so that neither
// waits for more than one access of the other.
//
// A port raises its req with we, addr, wdata and wmask, and holds them
// until its done, which is high for one clock when the access has ended;
// the read data are then in rdata. A done that comes while the arbiter is
// reset belongs to an access of before the reset and goes to no port.
module asc_sdram_arbiter (
    input  logic        clk,
    input  logic        rst_n,

    // Port 0, the server
    input  logic        a_req,
    input  logic        a_we,
    input  logic [20:0] a_addr,
    input  logic [31:0] a_wdata,
    input  logic [3:0]  a_wmask,
    output logic        a_done,

    // Port 1, the mover
    input  logic        b_req,
    input  logic        b_we,
    input  logic [20:0] b_addr,
    input  logic [31:0] b_wdata,
    input  logic [3:0]  b_wmask,
    output logic        b_done,

    // The SDRAM controller
    output logic        ram_req,
    output logic        ram_we,
    output logic [20:0] ram_addr,
    output logic [31:0] ram_wdata,
    output logic [3:0]  ram_wmask,
    input  logic        ram_ready,
    input  logic        ram_done
);
    logic busy_q;   // an access of a port is under way
    logic who_q;    // its port
    logic last_q;   // the port served last
    logic pick;     // the port that goes next

    always_comb begin
        if (a_req && b_req) begin
            pick = ~last_q;
        end else begin
            pick = b_req;
        end
        ram_req   = !busy_q && (a_req || b_req);
        ram_we    = pick ? b_we    : a_we;
        ram_addr  = pick ? b_addr  : a_addr;
        ram_wdata = pick ? b_wdata : a_wdata;
        ram_wmask = pick ? b_wmask : a_wmask;
        a_done    = ram_done && busy_q && !who_q;
        b_done    = ram_done && busy_q && who_q;
    end

    always_ff @(posedge clk) begin
        if (!rst_n) begin
            busy_q <= 1'b0;
            who_q  <= 1'b0;
            last_q <= 1'b0;
        end else if (ram_req && ram_ready) begin
            busy_q <= 1'b1;
            who_q  <= pick;
            last_q <= pick;
        end else if (ram_done) begin
            busy_q <= 1'b0;
        end
    end
endmodule
