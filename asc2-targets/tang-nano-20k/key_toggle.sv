// A push button that flips a choice, in the place of a slide switch.
//
// The key must stay down for 2^BITS clocks before it counts, so the bounces
// of its contacts flip nothing twice. A press counts only while `enable` is
// high. `q` is START after the FPGA has taken its design, and each press
// that counts turns it over.
module key_toggle #(
    parameter int   BITS  = 18,
    parameter logic START = 1'b0
) (
    input  logic clk,
    input  logic key,     // high while the key is down
    input  logic enable,
    output logic q
);
    // The registers start at zero when the FPGA has taken its design
    /* verilator lint_off PROCASSINIT */
    logic [1:0]      sync_q  = 2'b00;
    logic            down_q  = 1'b0;   // the key, without its bounces
    logic [BITS-1:0] count_q = '0;     // clocks for which the key has differed from down_q
    logic            flip_q  = 1'b0;
    /* verilator lint_on PROCASSINIT */

    always_ff @(posedge clk) begin
        sync_q <= {sync_q[0], key};
        if (sync_q[1] == down_q) begin
            count_q <= '0;
        end else begin
            count_q <= count_q + 1'b1;
            if (&count_q) begin
                down_q <= sync_q[1];
                if (sync_q[1] && enable) begin
                    flip_q <= ~flip_q;
                end
            end
        end
    end

    always_comb begin
        q = START ^ flip_q;
    end
endmodule
