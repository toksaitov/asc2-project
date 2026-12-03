// Bounded proofs of the bus unit of the chip (asc_bus.sv), for
// SymbiYosys. The bus unit is taken as it is, with a time limit of 2**3
// clocks, so that four tries of the longest transaction fit into the
// depth of the proof. Every input is free in every clock: the request of
// the core, the bytes on the bus, the line ACK, and the reset after its
// first clock. The proofs watch the pins and the 16 bits that the bus
// unit shows on the debug port; nothing inside it is changed.
//
// Proven for every run of DEPTH clocks from a reset:
//
//   1. Every request ends: idle is high again at most BOUND clocks after
//      it went low.
//   2. No state without a way out: the bus unit stays in no state but
//      idle for more than 2**TO_BITS clocks, and the state code that it
//      does not use leads to the quiet state in one clock.
//   3. The chip never drives the bus while the bridge may: the drivers
//      are off from the clock of the handoff until the bridge has handed
//      the bus back or a whole quiet time has passed, and REQ changes
//      only while FRAME is high.
//   4. The bus is given up only by the stated rule and until a reset: a
//      model beside the bus unit counts the tries that ended by the time
//      limit of their first byte and says when the bus must be given up.
//      While it says so, REQ does not change and the drivers and FRAME
//      stay off; while it does not, an accepted request raises FRAME, so
//      the bus is not given up for any other reason.
module asc_bus_formal #(
    parameter int TO_BITS = 3,
    parameter int BOUND   = 600
) (
    input logic        clk,
    input logic        rst_in,
    input logic        start,
    input logic [7:0]  hdr,
    input logic [31:0] addr,
    input logic [31:0] wdata,
    input logic [7:0]  uio_in,
    input logic        ack_async
);
    localparam logic [2:0] S_IDLE        = 3'd0;
    localparam logic [2:0] S_SEND_TOGGLE = 3'd1;
    localparam logic [2:0] S_SEND_WAIT   = 3'd2;
    localparam logic [2:0] S_HANDOFF     = 3'd3;
    localparam logic [2:0] S_RECV_WAIT   = 3'd4;
    localparam logic [2:0] S_RECV_TOGGLE = 3'd5;
    localparam logic [2:0] S_QUIET       = 3'd6;

    logic        rst;
    logic        idle;
    logic        done;
    logic [7:0]  status;
    logic [31:0] rdata;
    logic [7:0]  uio_out;
    logic        uio_oe;
    logic        req;
    logic        frame;
    logic        off;
    logic        ack_glitch;
    logic        fault;
    logic [1:0]  fault_why;
    logic [15:0] dbg;

    logic [2:0]  state;
    logic [3:0]  tx_i;

    // The reset holds in the first clock and is free after it
    logic        first = 1'b1;

    always_comb begin
        rst   = first || rst_in;
        state = dbg[15:13];
        tx_i  = dbg[7:4];
    end

    asc_bus #(
        .TO_BITS (TO_BITS)
    ) dut (
        .clk        (clk),
        .rst        (rst),
        .start      (start),
        .idle       (idle),
        .hdr        (hdr),
        .addr       (addr),
        .wdata      (wdata),
        .done       (done),
        .status     (status),
        .rdata      (rdata),
        .uio_in     (uio_in),
        .uio_out    (uio_out),
        .uio_oe     (uio_oe),
        .req        (req),
        .frame      (frame),
        .off        (off),
        .ack_async  (ack_async),
        .ack_glitch (ack_glitch),
        .fault      (fault),
        .fault_why  (fault_why),
        .dbg        (dbg)
    );

    /* What the proofs remember */

    logic        past_valid = 1'b0; // the last clock had no reset
    logic        past_req = 1'b0;
    logic        past_frame = 1'b0;
    logic [2:0]  past_state = S_IDLE;
    logic [15:0] busy = 16'd0;      // clocks since idle went low
    logic [15:0] in_state = 16'd0;  // clocks in the same state
    logic        rp_owns = 1'b0;    // the bridge may drive the bus
    logic [1:0]  streak = 2'd0;     // tries in a row that ended by the time limit of their first byte
    logic [2:0]  faults = 3'd0;     // tries of this request that have ended with a fault
    logic        given_up = 1'b0;   // the model: the bus must be given up
    logic        accepted = 1'b0;   // a request was accepted in the last clock
    logic [2:0]  fault_from = S_IDLE;
    logic [3:0]  fault_tx_i = 4'd0;

    always_ff @(posedge clk) begin
        first      <= 1'b0;
        past_valid <= !rst;
        past_req   <= req;
        past_frame <= frame;
        past_state <= state;

        if (rst || idle) begin
            busy <= 16'd0;
        end else begin
            busy <= busy + 16'd1;
        end

        if (rst || state == S_IDLE || state != past_state) begin
            in_state <= 16'd0;
        end else begin
            in_state <= in_state + 16'd1;
        end

        // The bridge owns the bus from the change of REQ that hands it
        // over. It has let go when the request has ended, or when a quiet
        // time has passed whole.
        if (rst || idle) begin
            rp_owns <= 1'b0;
        end else if (state == S_HANDOFF) begin
            rp_owns <= 1'b1;
        end else if (state == S_QUIET && in_state == 16'((1 << TO_BITS) - 2)) begin
            rp_owns <= 1'b0;
        end

        // The model of giving the bus up. The bus unit reports a fault one
        // clock after the state in which it happened; it is in the quiet
        // state by then, and `fault_from` keeps the state before.
        accepted <= !rst && idle && start;
        if (state != S_QUIET) begin
            fault_from <= state;
            fault_tx_i <= tx_i;
        end
        if (rst) begin
            streak   <= 2'd0;
            faults   <= 3'd0;
            given_up <= 1'b0;
        end else begin
            if (idle && start) begin
                streak <= 2'd0;
                faults <= 3'd0;
            end else if (fault) begin
                faults <= faults + 3'd1;
                if (fault_why == 2'd1 && fault_from == S_SEND_WAIT && fault_tx_i == 4'd1) begin
                    if (streak != 2'd3) begin
                        streak <= streak + 2'd1;
                    end
                end else begin
                    streak <= 2'd0;
                end
            end
            if (done && status == 8'd5 && streak == 2'd3 && faults == 3'd4) begin
                given_up <= 1'b1;
            end
        end
    end

    /* The proofs */

    always_ff @(posedge clk) begin
        if (!rst) begin
            // 1. Every request ends
            // BUS_OFF says what the model says
            // (the model learns it one clock later)
            if (given_up) begin
                assert (off);
            end
            if (off && $past(off) && !$past(rst)) begin
                assert (given_up);
            end
            assert (busy <= 16'(BOUND));

            // 2. No state without a way out
            assert (in_state <= 16'(1 << TO_BITS));
            if (past_valid && past_state == 3'd7) begin
                assert (state == S_QUIET);
            end

            // 3. The chip never drives the bus while the bridge may
            assert (!(uio_oe && rp_owns));
            if (past_valid && req != past_req) begin
                assert (past_frame);
            end
            if (uio_oe) begin
                assert (frame);
            end

            // 4. The bus is given up by the stated rule only, and until a reset
            if (given_up) begin
                assert (!uio_oe && !frame);
                if (past_valid) begin
                    assert (req == past_req);
                end
            end else if (accepted) begin
                assert (frame);
            end

            // The runs that the proofs are about exist
            cover (done && status == 8'd0);
            cover (done && status == 8'd5 && !given_up);
            cover (given_up && done);
        end
    end

    // Unused outputs of the bus unit
    logic unused;
    always_comb begin
        unused = &{rdata, uio_out, ack_glitch, 1'b0};
    end
endmodule
