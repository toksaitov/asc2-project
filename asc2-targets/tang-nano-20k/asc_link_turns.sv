// The turns on the board's link: which transaction the frames
// (asc_link_frames.sv) carry next, and the bytes they send.
//
// After a reset the FPGA pairs with the Pico first: it writes PAIR_WORD at
// OWN_PAIR until an answer comes. An OK says that the Pico has the 8 MB
// mode; any other answer, a Pico of v1. Until pairing ends the FPGA's
// window of RAM is empty; then it begins at LOW_PAIRED, or at LOW_UNPAIRED
// for a Pico of v1, which keeps the RAM below that for itself. From then
// on the job and the copier take turns, one transaction each, when both
// have one.
//
// A transaction's bytes, by their index:
//
//   0          the header
//   1 to 4     the address word, but for a forward of a NEXT
//   then       the count of words, for an own block
//   then       the data of a write: an own block's words from the mover's
//              buffer, or one word
module asc_link_turns (
    input  logic        clk,
    input  logic        rst_n,
    output logic        paired,        // the Pico has the 8 MB mode
    output logic        pair_done,     // pairing has ended
    output logic [22:0] low,           // the FPGA's window of RAM begins here

    // The job's next transaction
    input  logic        job_want,
    input  logic [3:0]  job_what,
    input  logic        job_own,
    input  logic        job_write,
    input  logic        job_block,
    input  logic [7:0]  job_hdr,       // a forward's header
    input  logic [31:0] job_aw,
    input  logic [6:0]  job_words,
    input  logic [31:0] job_word,
    output logic        job_go,

    // The copier's, always its own
    input  logic        cp_want,
    input  logic [3:0]  cp_what,
    input  logic        cp_write,
    input  logic        cp_block,
    input  logic [31:0] cp_aw,
    input  logic [6:0]  cp_words,
    input  logic [31:0] cp_word,
    output logic        cp_go,

    // The results, to the transaction's requester
    output logic        job_rx,
    output logic        job_answer,
    output logic        job_ended,
    output logic        cp_rx,
    output logic        cp_answer,
    output logic        cp_ended,

    // The frames
    output logic        start,
    output logic        own,
    output logic        write,
    output logic        seq,
    output logic [8:0]  tx_n,
    output logic [8:0]  rx_n,
    input  logic [8:0]  tx_i,
    output logic [7:0]  tx_byte,
    input  logic        busy,
    input  logic [2:0]  code,
    input  logic        rx,
    input  logic        answer,
    input  logic        done,
    input  logic        answered,

    // The mover's buffer
    output logic        buf_cp,
    output logic [5:0]  buf_i,
    input  logic [31:0] buf_word,

    output logic [3:0]  what,          // the transaction on the link
    output logic [31:0] aw             // and its address word
);
    localparam logic [3:0]  T_PAIR       = 4'd0;
    localparam logic [23:0] OWN_PAIR     = 24'hFE0000;
    localparam logic [31:0] PAIR_WORD    = 32'hA501_0080;
    localparam logic [22:0] LOW_PAIRED   = 23'h02_C000;
    localparam logic [22:0] LOW_UNPAIRED = 23'h03_0000;
    localparam logic [2:0]  CODE_OK      = 3'd0;

    localparam logic [1:0] WHO_PAIR   = 2'd0;
    localparam logic [1:0] WHO_JOB    = 2'd1;
    localparam logic [1:0] WHO_COPIER = 2'd2;

    logic        pair_done_q;
    logic        paired_q;
    logic        job_turn_q;    // the job goes first when both have one
    logic        start_q;

    // The transaction on the link
    logic [1:0]  who_q;
    logic [3:0]  what_q;
    logic        own_q;
    logic        write_q;
    logic        block_q;       // an own block
    logic [7:0]  hdr_q;
    logic [31:0] aw_q;
    logic [6:0]  words_q;
    logic [31:0] word_q;
    logic [8:0]  data_at_q;     // the index of the first data byte
    logic [8:0]  tx_n_q;
    logic [8:0]  rx_n_q;

    function automatic logic [2:0] size_bytes(input logic [1:0] size);
        case (size)
            2'd0:    size_bytes = 3'd1;
            2'd1:    size_bytes = 3'd2;
            2'd2:    size_bytes = 3'd4;
            default: size_bytes = 3'd0;
        endcase
    endfunction

    logic        free;          // the link takes a transaction now
    logic        pick_job;
    logic        pick_cp;
    logic        n_own;         // the transaction that goes next
    logic        n_write;
    logic        n_block;
    logic [7:0]  n_hdr;
    logic        n_addr;        // it sends the address word
    logic [6:0]  n_words;
    logic [8:0]  n_data_at;
    logic [8:0]  n_data;        // its data bytes
    logic [7:0]  j;             // the data byte that tx_i is
    logic [1:0]  k;             // the address byte that tx_i is

    always_comb begin
        free     = pair_done_q && !busy && !start_q && !done;
        pick_job = free && job_want && (job_turn_q || !cp_want);
        pick_cp  = free && cp_want && !pick_job;

        n_own   = !pick_job || job_own;
        n_write = pick_job ? job_write : pick_cp ? cp_write : 1'b1;
        n_block = pick_job ? job_block : pick_cp && cp_block;
        n_words = pick_job ? job_words : pick_cp ? cp_words : 7'd1;
        if (n_own) begin
            n_hdr = {n_write, 1'b0, n_block ? 2'b11 : 2'b10, 4'b0110};
        end else begin
            n_hdr = job_hdr;
        end
        n_addr    = n_own || !n_hdr[6];
        n_data_at = (n_addr ? 9'd5 : 9'd1) + (n_own && n_block ? 9'd1 : 9'd0);
        if (!n_write) begin
            n_data = 9'd0;
        end else if (!n_own) begin
            n_data = {6'd0, size_bytes(n_hdr[5:4])};
        end else if (n_block) begin
            n_data = {n_words, 2'b00};
        end else begin
            n_data = 9'd4;
        end

        job_go = pick_job;
        cp_go  = pick_cp;

        paired    = paired_q;
        pair_done = pair_done_q;
        low       = !pair_done_q ? 23'd0 : paired_q ? LOW_PAIRED : LOW_UNPAIRED;

        job_rx     = rx && who_q == WHO_JOB;
        job_answer = answer && who_q == WHO_JOB;
        job_ended  = done && who_q == WHO_JOB;
        cp_rx      = rx && who_q == WHO_COPIER;
        cp_answer  = answer && who_q == WHO_COPIER;
        cp_ended   = done && who_q == WHO_COPIER;

        start = start_q;
        own   = own_q;
        write = write_q;
        seq   = hdr_q[0];
        tx_n  = tx_n_q;
        rx_n  = rx_n_q;
        what  = what_q;
        aw    = aw_q;

        // The byte tx_i: an own block's data word is read from the buffer
        // a clock after buf_i changes
        j      = 8'(tx_i - data_at_q);
        k      = tx_i[1:0] - 2'd1;
        buf_cp = who_q == WHO_COPIER;
        buf_i  = j[7:2];
        if (tx_i == 9'd0) begin
            tx_byte = hdr_q;
        end else if (tx_i < data_at_q && tx_i == 9'd5) begin
            tx_byte = {1'b0, words_q};
        end else if (tx_i < data_at_q) begin
            tx_byte = aw_q[8 * k +: 8];
        end else if (own_q && block_q && write_q) begin
            tx_byte = buf_word[8 * j[1:0] +: 8];
        end else begin
            tx_byte = word_q[8 * j[1:0] +: 8];
        end
    end

    always_ff @(posedge clk) begin
        if (!rst_n) begin
            pair_done_q <= 1'b0;
            paired_q    <= 1'b0;
            job_turn_q  <= 1'b1;
            start_q     <= 1'b0;
            who_q       <= WHO_PAIR;
            what_q      <= T_PAIR;
            own_q       <= 1'b1;
            write_q     <= 1'b1;
            block_q     <= 1'b0;
            hdr_q       <= 8'h00;
            aw_q        <= '0;
            words_q     <= '0;
            word_q      <= '0;
            data_at_q   <= '0;
            tx_n_q      <= '0;
            rx_n_q      <= '0;
        end else begin
            start_q <= 1'b0;
            if (done && who_q == WHO_PAIR && answered) begin
                pair_done_q <= 1'b1;
                paired_q    <= code == CODE_OK;
            end
            if (!pair_done_q && !busy && !start_q && !done) begin
                start_q   <= 1'b1;
                who_q     <= WHO_PAIR;
                what_q    <= T_PAIR;
                own_q     <= 1'b1;
                write_q   <= 1'b1;
                block_q   <= 1'b0;
                hdr_q     <= {1'b1, 1'b0, 2'b10, 4'b0110};
                aw_q      <= {8'd0, OWN_PAIR};
                words_q   <= 7'd1;
                word_q    <= PAIR_WORD;
                data_at_q <= 9'd5;
                tx_n_q    <= 9'd9;
                rx_n_q    <= 9'd4;
            end
            if (pick_job || pick_cp) begin
                start_q    <= 1'b1;
                job_turn_q <= pick_cp;
                who_q      <= pick_job ? WHO_JOB : WHO_COPIER;
                what_q     <= pick_job ? job_what : cp_what;
                own_q      <= n_own;
                write_q    <= n_write;
                block_q    <= n_block;
                hdr_q      <= n_hdr;
                aw_q       <= pick_job ? job_aw : cp_aw;
                words_q    <= n_words;
                word_q     <= pick_job ? job_word : cp_word;
                data_at_q  <= n_data_at;
                tx_n_q     <= n_data_at + n_data;
                rx_n_q     <= n_own ? {n_words, 2'b00} : n_hdr[6] ? 9'd4 : {6'd0, size_bytes(n_hdr[5:4])};
            end
        end
    end
endmodule
