// Models of the two parts of Gowin's FPGA that `asc2.sv` names, for lint
// and the test.

// The PLL: its first output has the frequency that the dividers make of a
// 27 MHz input, which is all that `asc2.sv` uses.
/* verilator lint_off UNUSEDPARAM */
/* verilator lint_off UNUSEDSIGNAL */
/* verilator lint_off DECLFILENAME */
module rPLL #(
    parameter     FCLKIN    = "",
    parameter int IDIV_SEL  = 0,
    parameter int FBDIV_SEL = 0,
    parameter int ODIV_SEL  = 0
) (
    input  logic       CLKIN,
    input  logic       CLKFB,
    input  logic       RESET,
    input  logic       RESET_P,
    input  logic [5:0] FBDSEL,
    input  logic [5:0] IDSEL,
    input  logic [5:0] ODSEL,
    input  logic [3:0] PSDA,
    input  logic [3:0] DUTYDA,
    input  logic [3:0] FDLY,
    output logic       CLKOUT,
    output logic       CLKOUTP,
    output logic       CLKOUTD,
    output logic       CLKOUTD3,
    output logic       LOCK
);
    localparam real     PERIOD_IN = 1000.0 / 27.0;
    localparam realtime HALF      = PERIOD_IN * (IDIV_SEL + 1) / (FBDIV_SEL + 1) / 2.0;

    initial begin
        CLKOUT = 1'b0;
        forever begin
            #HALF CLKOUT = ~CLKOUT;
        end
    end

    assign CLKOUTP  = 1'b0;
    assign CLKOUTD  = 1'b0;
    assign CLKOUTD3 = 1'b0;
    assign LOCK     = 1'b1;
endmodule

// The buffer that puts a signal on the clock network of the FPGA
module BUFG (
    input  logic I,
    output logic O
);
    assign O = I;
endmodule
