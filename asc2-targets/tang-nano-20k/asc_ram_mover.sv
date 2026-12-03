// The mover of the FPGA: port 1 of the SDRAM arbiter, for the copier and
// the pictures. It reads a run of words for one requester at a time into
// the requester's half of its buffer, from where the frames send them to
// the Pico, and between the runs it drains the copier's write queue into
// the SDRAM.
//
// A run: the requester holds go, with addr and n, until has rises; it then
// drops go for a clock at least, while the words stay in its half of the
// buffer until its next run. A run whose go falls before has ends after the
// read under way, even if go rises again meanwhile.
//
// The queue holds the words of one order of the copier, to consecutive
// addresses: wq_start gives the first word's address while the queue is
// empty, and the address goes up by a word with each word written. The
// copier puts a block's words past the tail as they come from the Pico, and
// commits them, so that they join the queue, only when the whole block is
// in; a block whose transaction fails is never written.
module asc_ram_mover (
    input  logic        clk,
    input  logic        rst_n,

    // The runs of reads
    input  logic        job_go,
    input  logic [20:0] job_addr,       // a word's address
    input  logic [6:0]  job_n,          // 1 to BLOCK words
    output logic        job_has,
    input  logic        cp_go,
    input  logic [20:0] cp_addr,
    input  logic [6:0]  cp_n,
    output logic        cp_has,

    // The buffer's read port, a clock after buf_cp and buf_i
    input  logic        buf_cp,         // the copier's half
    input  logic [5:0]  buf_i,
    output logic [31:0] buf_word,

    // The write queue
    input  logic        wq_start,       // one clock, with the queue empty
    input  logic [20:0] wq_addr,
    input  logic        wq_put,         // one clock: wq_word is word wq_i past the tail
    input  logic [5:0]  wq_i,
    input  logic [31:0] wq_word,
    input  logic        wq_commit,      // one clock: the wq_n words past the tail join
    input  logic [6:0]  wq_n,
    output logic [7:0]  wq_used,        // the words in the queue

    // Port 1 of the arbiter
    output logic        ram_req,
    output logic        ram_we,
    output logic [20:0] ram_addr,
    output logic [31:0] ram_wdata,
    output logic [3:0]  ram_wmask,
    input  logic        ram_done,
    input  logic [31:0] ram_rdata,

    output logic        wrote           // one clock: a word of the queue is in the SDRAM
);
    localparam int BLOCK    = 64;
    localparam int WQ_WORDS = 128;

    typedef enum logic [1:0] {
        MV_NONE,
        MV_JOB,
        MV_COPIER
    } owner_t;

    owner_t      owner_q;       // the run's requester
    logic [20:0] addr_q;
    logic [6:0]  n_q;
    logic [6:0]  i_q;           // the words read
    logic        req_q;         // an access is under way
    logic        we_q;          // and it writes the queue's head
    logic        drop_q;        // the run's go has fallen
    logic [7:0]  head_q;        // the queue's ends, modulo 256
    logic [7:0]  tail_q;
    logic [20:0] head_addr_q;   // the address of the word at the head

    // The buffer and the queue, in block RAM. The option -nobram of
    // apio-8m.ini keeps Yosys from putting a memory there on its own, for
    // the chip's sake; ram_style asks for it by name. In registers the two
    // would take 8192 flip-flops and their multiplexers, more than the
    // FPGA has room for. The head's word is read a clock after the head
    // moves or its word is put, and the arbiter takes a write a clock after
    // req rises at the soonest.
    (* ram_style = "block" *) logic [31:0] buf_q [0:2*BLOCK-1];
    (* ram_style = "block" *) logic [31:0] wq_q [0:WQ_WORDS-1];
    logic [31:0] buf_word_q;
    logic [31:0] head_word_q;

    always_ff @(posedge clk) begin
        if (ram_done && !we_q) begin
            buf_q[{owner_q == MV_COPIER, i_q[5:0]}] <= ram_rdata;
        end
        buf_word_q <= buf_q[{buf_cp, buf_i}];
    end

    always_ff @(posedge clk) begin
        if (wq_put) begin
            wq_q[7'(tail_q[6:0] + 7'(wq_i))] <= wq_word;
        end
        head_word_q <= wq_q[head_q[6:0]];
    end

    always_comb begin
        job_has   = owner_q == MV_JOB && i_q == n_q && !drop_q;
        cp_has    = owner_q == MV_COPIER && i_q == n_q && !drop_q;
        buf_word  = buf_word_q;
        wq_used   = tail_q - head_q;
        ram_req   = req_q;
        ram_we    = we_q;
        ram_addr  = we_q ? head_addr_q : addr_q + 21'(i_q);
        ram_wdata = head_word_q;
        ram_wmask = 4'hF;
    end

    logic gone;     // the run's requester has let go

    always_comb begin
        gone = drop_q || (owner_q == MV_JOB && !job_go) || (owner_q == MV_COPIER && !cp_go);
    end

    always_ff @(posedge clk) begin
        wrote <= 1'b0;
        if (gone) begin
            drop_q <= 1'b1;
        end
        if (!rst_n) begin
            owner_q     <= MV_NONE;
            drop_q      <= 1'b0;
            addr_q      <= '0;
            n_q         <= '0;
            i_q         <= '0;
            req_q       <= 1'b0;
            we_q        <= 1'b0;
            head_q      <= '0;
            tail_q      <= '0;
            head_addr_q <= '0;
        end else begin
            if (wq_start) begin
                head_addr_q <= wq_addr;
            end
            if (wq_commit) begin
                tail_q <= tail_q + 8'(wq_n);
            end
            if (ram_done) begin
                req_q <= 1'b0;
                if (we_q) begin
                    head_q      <= head_q + 1'b1;
                    head_addr_q <= head_addr_q + 1'b1;
                    wrote       <= 1'b1;
                end else begin
                    i_q <= i_q + 1'b1;
                end
            end else if (!req_q) begin
                if (gone) begin
                    owner_q <= MV_NONE;
                    drop_q  <= 1'b0;
                end else if (owner_q == MV_NONE && job_go) begin
                    owner_q <= MV_JOB;
                    addr_q  <= job_addr;
                    n_q     <= job_n;
                    i_q     <= '0;
                end else if (owner_q == MV_NONE && cp_go) begin
                    owner_q <= MV_COPIER;
                    addr_q  <= cp_addr;
                    n_q     <= cp_n;
                    i_q     <= '0;
                end else if (owner_q != MV_NONE && i_q != n_q) begin
                    req_q <= 1'b1;
                    we_q  <= 1'b0;
                end else if (tail_q != head_q) begin
                    req_q <= 1'b1;
                    we_q  <= 1'b1;
                end
            end
        end
    end
endmodule
