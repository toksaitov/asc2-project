// The job of the 8 MB build: the chip's request that the RAM server gives
// the Pico, and the picture that may come with its answer.
//
// The job forwards the request on the board's link until a final answer
// comes. The answer goes to the server if the request is still the
// server's; the server cancels the job when a new request comes, and the
// answer of a cancelled forward is dropped when it comes. A cancelled
// forward that has gone out may still be served by the Pico: before the
// next forward, the job retires it (OWN_RETIRE), so that the Pico drops its
// own copy of the request. SEQ on the link is the job's own, one bit that
// changes with each final answer of a forward.
//
// An answer STAGE says that the Pico has to update the FPGA's RAM before it
// can answer (a load of the kernel: rach2's picture of the screen, or a
// block of the disk under the chip's request). Its word holds the
// picture's number and the address of word 0, or 0xFFFFFF if the Pico
// needs no word 0. The job then:
//
//   reads word 0 from the SDRAM and writes it to PICTURE_STAGE (WORD0),
//   reads the picture's description at OWN_PICTURE (PICTURE): one or two
//   runs of words, each an address in the FPGA's RAM, a count and the
//   place of its first word in the stage,
//   reads each run's words from the SDRAM a block at a time and writes them
//   to the stage (PICMOVE),
//
// and forwards the request again. A transaction of a picture that fails is
// tried again; one whose answer is not OK, or a description that names a
// run out of place, sends the job back to the forward.
module asc_ram_job (
    input  logic        clk,
    input  logic        rst_n,
    input  logic [22:0] low,           // the FPGA's window of RAM begins here

    // The server
    input  logic        cancel,        // the last request is done with
    input  logic        start,         // with cancel: forward this one
    input  logic [7:2]  hdr,           // NEXT resolved by the server
    input  logic [31:0] addr,
    input  logic [31:0] wdata,
    output logic        done,          // one clock: the answer is in
    output logic [2:0]  status,
    output logic [31:0] rdata,
    output logic        late,          // one clock: an answer is dropped

    // The link's turns: the job's next transaction
    output logic        want,
    output logic [3:0]  what,
    output logic        own,
    output logic        write,
    output logic        block,
    output logic [7:0]  fwd_hdr,       // a forward's header
    output logic [31:0] aw,            // the address word
    output logic [6:0]  words,         // an own transaction's words
    output logic [31:0] word,          // the data of a word write
    input  logic        go,            // one clock: it starts
    input  logic [2:0]  code,
    input  logic        rx,
    input  logic [4:0]  rx_i,
    input  logic [7:0]  rx_byte,
    input  logic        answer,
    input  logic        ended,         // one clock: it has ended
    input  logic        answered,

    // The mover's runs
    output logic        mv_go,
    output logic [20:0] mv_addr,
    output logic [6:0]  mv_n,
    input  logic        mv_has
);
    localparam int BLOCK     = 64;
    localparam int PIC_WORDS = 257;

    localparam logic [3:0] T_FORWARD = 4'd1;
    localparam logic [3:0] T_RETIRE  = 4'd2;
    localparam logic [3:0] T_WORD0   = 4'd3;
    localparam logic [3:0] T_PICTURE = 4'd4;
    localparam logic [3:0] T_PICMOVE = 4'd5;

    localparam logic [2:0]  CODE_OK    = 3'd0;
    localparam logic [2:0]  CODE_STAGE = 3'd6;
    localparam logic [23:0] OWN_RETIRE    = 24'hFE000C;
    localparam logic [23:0] OWN_PICTURE   = 24'hFE001C;
    localparam logic [23:0] PICTURE_STAGE = 24'hFE2000;
    localparam logic [31:0] RAM_BYTES     = 32'h0080_0000;

    typedef enum logic [2:0] {
        J_FORWARD,
        J_WORD0_READ,
        J_WORD0_WRITE,
        J_PICTURE,
        J_MOVE_READ,
        J_MOVE_WRITE
    } step_t;

    logic        valid_q;       // the job has a request
    step_t       step_q;
    logic [7:2]  hdr_q;
    logic [31:0] addr_q;
    logic [31:0] wdata_q;
    logic        started_q;     // a forward of it has gone out
    logic        retire_q;      // a cancelled forward has gone out
    logic        fseq_q;
    logic [3:0]  txn_q;         // the job's transaction on the link
    logic        mine_q;        // and it is for the job's request

    // The answer of a forward, and its picture
    logic [31:0] rd_q;
    logic        done_q;
    logic [2:0]  status_q;
    logic [7:0]  number_q;
    logic [20:0] word0_q;       // the word 0's word in the SDRAM
    logic [7:0]  runs_q;
    logic [31:0] run_addr_q [0:1];
    logic [31:0] run_cf_q [0:1];    // count << 16 | from
    logic        run_q;
    logic [15:0] moved_q;
    logic [6:0]  n_q;

    // A run of a picture: words of the FPGA's RAM that fit in the stage
    function automatic logic guard_run(input logic [31:0] a, input logic [31:0] cf, input logic [22:0] lo);
        logic [15:0] count;
        logic [15:0] from;
        count = cf[31:16];
        from  = cf[15:0];
        guard_run = count != 0 && a[1:0] == 2'b00 && from[1:0] == 2'b00 && a >= {9'd0, lo} && a < RAM_BYTES
                    && {6'd0, count} <= 22'h20_0000 - {1'b0, a[22:2]}
                    && {3'd0, from} + {1'b0, count, 2'b00} <= 19'(4 * PIC_WORDS);
    endfunction

    logic [31:0] word_in;   // the word that the byte in completes
    logic        runs_ok;
    logic [15:0] left;

    always_comb begin
        word_in = {rx_byte, rd_q[23:0]};
        runs_ok = (runs_q == 8'd1 && guard_run(run_addr_q[0], run_cf_q[0], low))
                  || (runs_q == 8'd2 && guard_run(run_addr_q[0], run_cf_q[0], low)
                      && guard_run(run_addr_q[1], run_cf_q[1], low));
        left    = run_cf_q[run_q][31:16] - moved_q;

        done   = done_q;
        late   = answer && txn_q == T_FORWARD && code != CODE_STAGE && !(mine_q && !cancel);
        status = status_q;
        rdata  = rd_q;

        want    = valid_q && (retire_q || step_q == J_FORWARD || step_q == J_WORD0_WRITE
                              || step_q == J_PICTURE || step_q == J_MOVE_WRITE);
        own     = retire_q || step_q != J_FORWARD;
        block   = !retire_q;
        fwd_hdr = {hdr_q, 1'b0, fseq_q};
        word    = retire_q ? 32'd0 : wdata_q;
        if (retire_q) begin
            what  = T_RETIRE;
            write = 1'b1;
            aw    = {8'd0, OWN_RETIRE};
            words = 7'd1;
        end else begin
            case (step_q)
                J_WORD0_WRITE: begin
                    what  = T_WORD0;
                    write = 1'b1;
                    aw    = {number_q, PICTURE_STAGE};
                    words = 7'd1;
                end
                J_PICTURE: begin
                    what  = T_PICTURE;
                    write = 1'b0;
                    aw    = {number_q, OWN_PICTURE};
                    words = 7'd5;
                end
                J_MOVE_WRITE: begin
                    what  = T_PICMOVE;
                    write = 1'b1;
                    aw    = {number_q, PICTURE_STAGE + {8'd0, run_cf_q[run_q][15:0]} + {6'd0, moved_q, 2'b00}};
                    words = n_q;
                end
                default: begin
                    what  = T_FORWARD;
                    write = hdr_q[7];
                    aw    = addr_q;
                    words = 7'd0;
                end
            endcase
        end

        mv_go   = valid_q && (step_q == J_WORD0_READ || step_q == J_MOVE_READ);
        mv_addr = step_q == J_WORD0_READ ? word0_q : run_addr_q[run_q][22:2] + 21'(moved_q);
        mv_n    = step_q == J_WORD0_READ ? 7'd1 : (left > 16'(BLOCK) ? 7'(BLOCK) : left[6:0]);
    end

    always_ff @(posedge clk) begin
        if (rx) begin
            rd_q[8 * rx_i[1:0] +: 8] <= rx_byte;
        end
        if (rx && rx_i[1:0] == 2'd3 && mine_q && txn_q == T_PICTURE) begin
            case (rx_i[4:2])
                3'd0:    runs_q        <= word_in[15:8];
                3'd1:    run_addr_q[0] <= word_in;
                3'd2:    run_cf_q[0]   <= word_in;
                3'd3:    run_addr_q[1] <= word_in;
                default: run_cf_q[1]   <= word_in;
            endcase
        end
        if (go) begin
            rd_q <= '0;
        end
    end

    always_ff @(posedge clk) begin
        if (!rst_n) begin
            valid_q   <= 1'b0;
            step_q    <= J_FORWARD;
            hdr_q     <= '0;
            addr_q    <= '0;
            wdata_q   <= '0;
            started_q <= 1'b0;
            retire_q  <= 1'b0;
            fseq_q    <= 1'b0;
            txn_q     <= T_FORWARD;
            mine_q    <= 1'b0;
            done_q    <= 1'b0;
            status_q  <= CODE_OK;
            number_q  <= 8'h00;
            word0_q   <= '0;
            run_q     <= 1'b0;
            moved_q   <= '0;
            n_q       <= '0;
        end else begin
            // A final answer of a forward that is not STAGE: SEQ changes,
            // and the answer is the server's if the job is still its
            done_q <= 1'b0;
            if (answer && txn_q == T_FORWARD && code != CODE_STAGE) begin
                fseq_q <= !fseq_q;
                if (mine_q && !cancel) begin
                    done_q   <= 1'b1;
                    status_q <= code;
                    valid_q  <= 1'b0;
                    mine_q   <= 1'b0;
                end
            end

            // The job's transaction has ended
            if (ended && txn_q == T_RETIRE && answered && code == CODE_OK) begin
                retire_q <= 1'b0;
            end
            if (ended && mine_q && answered) begin
                case (txn_q)
                    T_FORWARD: begin
                        if (code == CODE_STAGE) begin
                            number_q <= rd_q[31:24];
                            word0_q  <= rd_q[22:2];
                            step_q   <= rd_q[23:0] == 24'hFFFFFF ? J_PICTURE : J_WORD0_READ;
                        end
                    end
                    T_WORD0: begin
                        step_q <= code == CODE_OK ? J_PICTURE : J_FORWARD;
                    end
                    T_PICTURE: begin
                        run_q   <= 1'b0;
                        moved_q <= '0;
                        step_q  <= code == CODE_OK && runs_ok ? J_MOVE_READ : J_FORWARD;
                    end
                    T_PICMOVE: begin
                        if (code != CODE_OK) begin
                            step_q <= J_FORWARD;
                        end else if (moved_q + 16'(n_q) >= run_cf_q[run_q][31:16]) begin
                            run_q   <= 1'b1;
                            moved_q <= '0;
                            step_q  <= !run_q && runs_q == 8'd2 ? J_MOVE_READ : J_FORWARD;
                        end else begin
                            moved_q <= moved_q + 16'(n_q);
                            step_q  <= J_MOVE_READ;
                        end
                    end
                    default: begin
                    end
                endcase
            end

            // The mover has the words
            if (mv_go && mv_has) begin
                step_q <= step_q == J_WORD0_READ ? J_WORD0_WRITE : J_MOVE_WRITE;
                n_q    <= mv_n;
            end

            // The turns start the job's transaction
            if (go) begin
                txn_q  <= what;
                mine_q <= !retire_q;
                if (!retire_q && step_q == J_FORWARD) begin
                    started_q <= 1'b1;
                end
            end

            // A new request: a forward of the last one that has gone out
            // unanswered, or goes out now, is retired first
            if (cancel) begin
                if (valid_q && (started_q || (go && what == T_FORWARD))) begin
                    retire_q <= 1'b1;
                end
                valid_q   <= start;
                step_q    <= J_FORWARD;
                hdr_q     <= hdr;
                addr_q    <= addr;
                wdata_q   <= wdata;
                started_q <= 1'b0;
                mine_q    <= 1'b0;
            end
        end
    end
endmodule
