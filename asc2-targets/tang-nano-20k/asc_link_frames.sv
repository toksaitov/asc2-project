// The frames of the board's link, the FPGA's side: one transaction at a
// time with the Pico, the FPGA in the chip's place on the bus of
// asc2-kb/bus-protocol-v1.md. The FPGA is the only master on the link: the
// Pico answers and never asks. A transaction is the FPGA's own (pairing, a
// picture, the copier's orders and blocks) or a forward of a chip request.
//
//   FPGA:  HDR REQ  A0 REQ ..  [N REQ]  [D0 REQ ..]  handoff  REQ  ..  REQ
//   Pico:      ACK     ACK ..      ACK        ACK ..  STAT ACK  D0 ACK  release, ACK
//
// The Pico's ACK, BRIDGE DRIVES and bytes come from another clock and pass
// two flip-flops first. Each change of REQ has a wait for its ACK: W_B for
// a byte, W_O for the STAT of an own transaction and W_S for a forward's,
// which the Pico may serve slowly; before pairing, every wait is W_V1, as
// long as a bridge of v1 may take. When a wait runs out, a STAT is bad, or
// a data byte comes with BRIDGE DRIVES low, the transaction has failed: the
// FPGA lets go of the bytes and waits Z after the last change of REQ, and
// again Z after each check, until ACK equals REQ and BRIDGE DRIVES is low.
// Z is past the Pico's own give-up of the transaction, G = W + 2 D_SYNC,
// so after a failure the Pico waits for a header and the link is clean.
//
// The answer is in when STAT and every data byte are; `answer` says so at
// once, before the handback, since a forward's answer is the chip's from
// then on and a failure of the handback does not take it back.
module asc_link_frames (
    input  logic        clk,
    input  logic        rst_n,
    input  logic        paired,       // the Pico has the 8 MB mode

    // The transaction
    input  logic        start,        // one clock, while busy is low
    input  logic        own,          // an own transaction, not a forward
    input  logic        write,        // the header's WRITE
    input  logic        seq,          // and its SEQ
    input  logic [8:0]  tx_n,         // the bytes to send, the header included
    input  logic [8:0]  rx_n,         // the data bytes of an OK answer to a read
    output logic [8:0]  tx_i,         // the byte to send next
    input  logic [7:0]  tx_byte,      // byte tx_i, from the second clock after tx_i changes
    output logic        busy,
    output logic        stat,         // one clock: a good STAT is in
    output logic [2:0]  code,         // its code, from then on
    output logic        rx,           // one clock: rx_byte is data byte rx_i
    output logic [8:0]  rx_i,
    output logic [7:0]  rx_byte,
    output logic        answer,       // one clock: STAT and every data byte are in
    output logic        done,         // one clock: the transaction has ended
    output logic        answered,     // at done: the answer came

    // The link
    output logic        link_req,
    output logic        link_oe,      // CHIP DRIVES
    output logic [7:0]  link_dout,
    input  logic        link_ack,
    input  logic        link_drives,  // BRIDGE DRIVES
    input  logic [7:0]  link_din
);
    // The waits in board clocks: W for an ACK, Z between the checks after
    // a failure. D_SYNC covers both ends' synchronizers and the Pico's
    // loop; S_OWN and A_S are the Pico's longest service of an own
    // transaction and of a forward.
    localparam int D_SYNC = 128;
    localparam int S_OWN  = 128;
    localparam int A_S    = 4352;
    localparam int W_B    = 64;
    localparam int W_O    = S_OWN + D_SYNC;
    localparam int W_S    = A_S + D_SYNC;
    localparam int Z_B    = W_B + 4 * D_SYNC;
    localparam int Z_O    = W_O + 4 * D_SYNC;
    localparam int Z_S    = W_S + 4 * D_SYNC;
    localparam int W_V1   = 16384;
    localparam int Z_V1   = 16384;

    localparam logic [2:0] CODE_STAGE = 3'd6;

    typedef enum logic [3:0] {
        FE_IDLE,
        FE_START,       // wait for BRIDGE DRIVES low, then drive the header
        FE_TOGGLE,      // change REQ for the byte on the wires
        FE_WAIT_TX,     // wait for its ACK
        FE_HANDOFF,     // change REQ with the bytes released
        FE_WAIT_STAT,
        FE_RX_TOGGLE,   // change REQ: the byte on the wires is taken
        FE_WAIT_RX,     // wait for the next byte, or the handback's ACK
        FE_WAIT_BD,     // after the handback: BRIDGE DRIVES falls
        FE_RECOVER      // after a failure: check the link every Z
    } state_t;

    state_t      state_q;
    logic        req_q;
    logic        oe_q;
    logic [7:0]  dout_q;
    logic [8:0]  tx_i_q;
    logic [8:0]  rx_i_q;    // the data bytes in
    logic [8:0]  rx_need_q;
    logic [8:0]  rx_at_q;   // the byte that rx gives
    logic [7:0]  rx_byte_q;
    logic [2:0]  code_q;
    logic        answered_q;
    logic [15:0] since_q;   // clocks since REQ changed, up to 65535
    logic [14:0] left_q;    // clocks left of the wait, or until the next check
    logic [14:0] z_q;       // the wait between checks after this failure

    // The Pico's wires through two flip-flops
    logic       ack_m, ack_s, bd_m, bd_s;
    logic [7:0] din_m, din_s;

    logic [14:0] wait_b, wait_stat, z_b, z_stat;
    logic        good;

    always_comb begin
        wait_b    = paired ? 15'(W_B) : 15'(W_V1);
        z_b       = paired ? 15'(Z_B) : 15'(Z_V1);
        wait_stat = !paired ? 15'(W_V1) : own ? 15'(W_O) : 15'(W_S);
        z_stat    = !paired ? 15'(Z_V1) : own ? 15'(Z_O) : 15'(Z_S);
        // STAT: the SEQ of the request in bit 7, its inverse in bit 6, then
        // zeros and a code; STAGE only for a forward
        good      = bd_s && din_s[7] == seq && din_s[6] != seq && din_s[5:3] == 3'b000
                    && (din_s[2:0] <= 3'd4 || (din_s[2:0] == CODE_STAGE && !own));
    end

    always_comb begin
        tx_i      = tx_i_q;
        busy      = state_q != FE_IDLE;
        code      = code_q;
        rx_i      = rx_at_q;
        rx_byte   = rx_byte_q;
        answered  = answered_q;
        link_req  = req_q;
        link_oe   = oe_q;
        link_dout = dout_q;
    end

    // The transaction has failed: let go and check the link Z after the
    // last change of REQ
    task automatic fail(input logic [14:0] z);
        oe_q    <= 1'b0;
        z_q     <= z;
        left_q  <= ({1'b0, since_q} >= 17'(z)) ? 15'd0 : z - since_q[14:0];
        state_q <= FE_RECOVER;
    endtask

    task automatic change_req(input logic [14:0] w);
        req_q   <= ~req_q;
        since_q <= '0;
        left_q  <= w;
    endtask

    always_ff @(posedge clk) begin
        ack_m <= link_ack;
        ack_s <= ack_m;
        bd_m  <= link_drives;
        bd_s  <= bd_m;
        din_m <= link_din;
        din_s <= din_m;
    end

    always_ff @(posedge clk) begin
        stat   <= 1'b0;
        rx     <= 1'b0;
        answer <= 1'b0;
        done   <= 1'b0;
        if (!rst_n) begin
            state_q    <= FE_IDLE;
            req_q      <= 1'b0;
            oe_q       <= 1'b0;
            dout_q     <= 8'h00;
            tx_i_q     <= '0;
            rx_i_q     <= '0;
            rx_need_q  <= '0;
            rx_at_q    <= '0;
            rx_byte_q  <= 8'h00;
            code_q     <= 3'd0;
            answered_q <= 1'b0;
            since_q    <= 16'hFFFF;
            left_q     <= '0;
            z_q        <= '0;
        end else begin
            if (since_q != 16'hFFFF) begin
                since_q <= since_q + 1'b1;
            end
            if (left_q != 0) begin
                left_q <= left_q - 1'b1;
            end
            case (state_q)
                FE_IDLE: begin
                    if (start) begin
                        answered_q <= 1'b0;
                        tx_i_q     <= '0;
                        left_q     <= wait_b;
                        state_q    <= FE_START;
                    end
                end
                FE_START: begin
                    if (!bd_s) begin
                        dout_q  <= tx_byte;
                        oe_q    <= 1'b1;
                        tx_i_q  <= 9'd1;
                        state_q <= FE_TOGGLE;
                    end else if (left_q == 0) begin
                        fail(z_b);
                    end
                end
                FE_TOGGLE: begin
                    change_req(wait_b);
                    state_q <= FE_WAIT_TX;
                end
                FE_WAIT_TX: begin
                    if (ack_s == req_q) begin
                        if (tx_i_q < tx_n) begin
                            dout_q  <= tx_byte;
                            tx_i_q  <= tx_i_q + 1'b1;
                            state_q <= FE_TOGGLE;
                        end else begin
                            oe_q    <= 1'b0;
                            state_q <= FE_HANDOFF;
                        end
                    end else if (left_q == 0) begin
                        fail(z_b);
                    end
                end
                FE_HANDOFF: begin
                    change_req(wait_stat);
                    state_q <= FE_WAIT_STAT;
                end
                FE_WAIT_STAT: begin
                    if (ack_s == req_q) begin
                        if (!good) begin
                            fail(z_stat);
                        end else begin
                            stat   <= 1'b1;
                            code_q <= din_s[2:0];
                            rx_i_q <= '0;
                            if (din_s[2:0] == CODE_STAGE) begin
                                rx_need_q <= 9'd4;
                            end else if (din_s[2:0] == 3'd0 && !write) begin
                                rx_need_q <= rx_n;
                            end else begin
                                rx_need_q  <= '0;
                                answer     <= 1'b1;
                                answered_q <= 1'b1;
                            end
                            state_q <= FE_RX_TOGGLE;
                        end
                    end else if (left_q == 0) begin
                        fail(z_stat);
                    end
                end
                FE_RX_TOGGLE: begin
                    change_req(wait_b);
                    state_q <= FE_WAIT_RX;
                end
                FE_WAIT_RX: begin
                    if (ack_s == req_q) begin
                        if (rx_i_q < rx_need_q) begin
                            if (!bd_s) begin
                                fail(z_b);
                            end else begin
                                rx        <= 1'b1;
                                rx_at_q   <= rx_i_q;
                                rx_byte_q <= din_s;
                                rx_i_q    <= rx_i_q + 1'b1;
                                if (rx_i_q + 1'b1 == rx_need_q) begin
                                    answer     <= 1'b1;
                                    answered_q <= 1'b1;
                                end
                                state_q <= FE_RX_TOGGLE;
                            end
                        end else begin
                            left_q  <= wait_b;
                            state_q <= FE_WAIT_BD;
                        end
                    end else if (left_q == 0) begin
                        fail(z_b);
                    end
                end
                FE_WAIT_BD: begin
                    if (!bd_s) begin
                        done    <= 1'b1;
                        state_q <= FE_IDLE;
                    end else if (left_q == 0) begin
                        fail(z_b);
                    end
                end
                FE_RECOVER: begin
                    if (left_q == 0) begin
                        if (ack_s == req_q && !bd_s) begin
                            done    <= 1'b1;
                            state_q <= FE_IDLE;
                        end else begin
                            left_q <= z_q;
                        end
                    end
                end
                default: begin
                    state_q <= FE_IDLE;
                end
            endcase
        end
    end
endmodule
