// The copier of the 8 MB build: it moves the disk's blocks between the
// Pico's copy stage and the FPGA's RAM, on the Pico's orders.
//
// While it has no order, the copier reads OWN_ORDER every POLL clocks. An
// order is three words: its number, with the direction in bit 31; the
// first address in the FPGA's RAM; and the count of words in the top half
// with the place of the first word in the stage in the bottom half. An
// order of number 0, or of the number of the last one taken, is no order.
// An order out of place is refused (OWN_REFUSE). Otherwise the copier
// moves the words a block at a time:
//
//   stage to RAM: it reads a block of the stage (STAGE_READ) into the
//   mover's write queue, once the queue has room for it all, and the mover
//   writes the queue into the SDRAM between its other accesses;
//
//   RAM to stage: the mover reads a block from the SDRAM, and the copier
//   writes it to the stage (STAGE_WRITE).
//
// When every word is moved and the queue is empty, the copier says so at
// OWN_DONE. An answer that is not OK, or DROP_AT failed transactions,
// drops the order; the Pico then gives it again.
module asc_ram_copier (
    input  logic        clk,
    input  logic        rst_n,
    input  logic        paired,        // the Pico has the 8 MB mode
    input  logic [22:0] low,           // the FPGA's window of RAM begins here

    // The link's turns: the copier's next transaction
    output logic        want,
    output logic [3:0]  what,
    output logic        write,
    output logic        block,
    output logic [31:0] aw,            // the address word
    output logic [6:0]  words,
    output logic [31:0] word,          // the data of a word write
    input  logic        go,            // one clock: it starts
    input  logic [2:0]  code,
    input  logic        rx,
    input  logic [7:0]  rx_i,
    input  logic [7:0]  rx_byte,
    input  logic        answer,
    input  logic        ended,         // one clock: it has ended
    input  logic        answered,

    // The mover: runs from the SDRAM, and the write queue
    output logic        mv_go,
    output logic [20:0] mv_addr,
    output logic [6:0]  mv_n,
    input  logic        mv_has,
    output logic        wq_start,
    output logic [20:0] wq_addr,
    output logic        wq_put,
    output logic [5:0]  wq_i,
    output logic [31:0] wq_word,
    output logic        wq_commit,
    output logic [6:0]  wq_n,
    input  logic [7:0]  wq_used
);
    localparam int BLOCK    = 64;
    localparam int WQ_WORDS = 128;
    localparam int POLL     = 8192;
    localparam int DROP_AT  = 16;
    localparam int SEC_SIZE = 4096;

    localparam logic [3:0] T_ORDER       = 4'd6;
    localparam logic [3:0] T_STAGE_READ  = 4'd7;
    localparam logic [3:0] T_STAGE_WRITE = 4'd8;
    localparam logic [3:0] T_DONE        = 4'd9;
    localparam logic [3:0] T_REFUSE      = 4'd10;

    localparam logic [2:0]  CODE_OK    = 3'd0;
    localparam logic [23:0] OWN_ORDER  = 24'hFE0010;
    localparam logic [23:0] OWN_DONE   = 24'hFE0014;
    localparam logic [23:0] OWN_REFUSE = 24'hFE0018;
    localparam logic [23:0] COPY_STAGE = 24'hFE1000;
    localparam logic [31:0] RAM_BYTES  = 32'h0080_0000;

    typedef enum logic [2:0] {
        CP_IDLE,
        CP_MOVE,
        CP_DRAIN,       // every word is moved; the queue is not yet empty
        CP_DONE,
        CP_REFUSE
    } state_t;

    state_t      state_q;
    logic [13:0] poll_q;        // clocks to the next poll
    logic [30:0] last_q;        // the number of the last order taken
    logic [31:0] w0_q;          // the order: number and direction,
    logic [31:0] addr_q;        // address,
    logic [31:0] cf_q;          // count << 16 | from
    logic [15:0] moved_q;
    logic [4:0]  fails_q;
    logic        have_q;        // the mover has the block for STAGE_WRITE
    logic [3:0]  txn_q;
    logic [23:0] rd_q;          // the bytes of the word coming in

    logic [30:0] number;
    logic        to_stage;      // the direction: RAM to stage
    logic [15:0] count;
    logic [15:0] from;
    logic [15:0] left;
    logic [6:0]  n;
    logic [31:0] word_in;
    logic        guard;
    logic        take;          // the order that came is a new one

    always_comb begin
        number   = w0_q[30:0];
        to_stage = w0_q[31];
        count    = cf_q[31:16];
        from     = cf_q[15:0];
        left     = count - moved_q;
        n        = left > 16'(BLOCK) ? 7'(BLOCK) : left[6:0];
        word_in  = {rx_byte, rd_q};
        guard    = count != 0 && addr_q[1:0] == 2'b00 && from[1:0] == 2'b00 && addr_q >= {9'd0, low}
                   && addr_q < RAM_BYTES && {6'd0, count} <= 22'h20_0000 - {1'b0, addr_q[22:2]}
                   && {3'd0, from} + {1'b0, count, 2'b00} <= 19'(SEC_SIZE);
        take     = ended && txn_q == T_ORDER && answered && code == CODE_OK && number != 0 && number != last_q;

        case (state_q)
            CP_IDLE: begin
                want = paired && poll_q == 0 && wq_used == 0;
                what = T_ORDER;
            end
            CP_MOVE: begin
                want = to_stage ? have_q : {1'b0, wq_used} + {2'b00, n} <= 9'(WQ_WORDS);
                what = to_stage ? T_STAGE_WRITE : T_STAGE_READ;
            end
            CP_DONE: begin
                want = 1'b1;
                what = T_DONE;
            end
            CP_REFUSE: begin
                want = 1'b1;
                what = T_REFUSE;
            end
            default: begin
                want = 1'b0;
                what = T_DONE;
            end
        endcase
        write = what != T_ORDER && what != T_STAGE_READ;
        block = what != T_DONE && what != T_REFUSE;
        words = what == T_ORDER ? 7'd3 : block ? n : 7'd1;
        word  = {1'b0, number};
        case (what)
            T_ORDER:  aw = {8'd0, OWN_ORDER};
            T_DONE:   aw = {8'd0, OWN_DONE};
            T_REFUSE: aw = {8'd0, OWN_REFUSE};
            default:  aw = {number[7:0], COPY_STAGE + {8'd0, from} + {6'd0, moved_q, 2'b00}};
        endcase

        mv_go     = state_q == CP_MOVE && to_stage && !have_q;
        mv_addr   = addr_q[22:2] + 21'(moved_q);
        mv_n      = n;
        wq_start  = take && !to_stage && guard;
        wq_addr   = addr_q[22:2];
        wq_put    = rx && txn_q == T_STAGE_READ && rx_i[1:0] == 2'd3;
        wq_i      = rx_i[7:2];
        wq_word   = word_in;
        wq_commit = answer && txn_q == T_STAGE_READ && code == CODE_OK;
        wq_n      = n;
    end

    always_ff @(posedge clk) begin
        if (rx && rx_i[1:0] != 2'd3) begin
            rd_q[8 * rx_i[1:0] +: 8] <= rx_byte;
        end
        if (rx && rx_i[1:0] == 2'd3 && txn_q == T_ORDER) begin
            case (rx_i[3:2])
                2'd0:    w0_q   <= word_in;
                2'd1:    addr_q <= word_in;
                default: cf_q   <= word_in;
            endcase
        end
    end

    // The order ends, or is dropped: poll again POLL clocks on
    task automatic stop();
        state_q <= CP_IDLE;
        poll_q  <= 14'(POLL);
    endtask

    always_ff @(posedge clk) begin
        if (!rst_n) begin
            state_q <= CP_IDLE;
            poll_q  <= '0;
            last_q  <= '0;
            moved_q <= '0;
            fails_q <= '0;
            have_q  <= 1'b0;
            txn_q   <= T_ORDER;
        end else begin
            if (poll_q != 0) begin
                poll_q <= poll_q - 1'b1;
            end
            if (go) begin
                txn_q <= what;
            end
            if (mv_go && mv_has) begin
                have_q <= 1'b1;
            end
            if (state_q == CP_DRAIN && wq_used == 0) begin
                state_q <= CP_DONE;
            end

            if (ended && !answered) begin
                // A failed transaction: an order is polled again later, the
                // rest is tried again until DROP_AT fails
                if (txn_q == T_ORDER || fails_q == 5'(DROP_AT - 1)) begin
                    stop();
                end
                if (txn_q != T_ORDER) begin
                    fails_q <= fails_q + 1'b1;
                end
            end else if (ended) begin
                case (txn_q)
                    T_ORDER: begin
                        stop();
                        if (take) begin
                            last_q  <= number;
                            moved_q <= '0;
                            fails_q <= '0;
                            have_q  <= 1'b0;
                            state_q <= guard ? CP_MOVE : CP_REFUSE;
                        end
                    end
                    T_STAGE_READ, T_STAGE_WRITE: begin
                        if (code != CODE_OK) begin
                            stop();
                        end else begin
                            have_q  <= 1'b0;
                            moved_q <= moved_q + 16'(n);
                            if (moved_q + 16'(n) >= count) begin
                                state_q <= CP_DRAIN;
                            end
                        end
                    end
                    default: begin
                        stop();
                    end
                endcase
            end
        end
    end
endmodule
