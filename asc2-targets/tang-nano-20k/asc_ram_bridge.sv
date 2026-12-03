// The FPGA's side of the 8 MB build, between the chip, the Pico and the
// SDRAM controller (asc_sdram.sv), on one clock:
//
//   chip --- asc_ram_server ---- asc_ram_job ----+
//                 |                              asc_link_turns --- asc_link_frames --- Pico
//                 |              asc_ram_copier -+       |
//                 |                    |                 |
//               port 0           asc_ram_mover ----------+ (the buffer)
//                 |                 port 1
//                 +--- asc_sdram_arbiter --- asc_sdram
//
// The server answers the chip; what the FPGA's RAM does not hold, the job
// forwards to the Pico. The FPGA is the only master on the board's link:
// the job and the copier take turns on it, and the Pico answers. The
// mover reads the SDRAM for the pictures and the copier, and writes the
// copier's blocks into it.
module asc_ram_bridge (
    input  logic        clk,
    input  logic        rst_n,

    // The chip's side of the bus
    input  logic        chip_req,
    input  logic        chip_frame,
    input  logic [7:0]  chip_uio_out,
    output logic        chip_ack,
    output logic [7:0]  chip_uio_in,
    output logic        chip_uio_in_oe,

    // The board's link to the Pico
    output logic        link_req,
    output logic        link_oe,
    output logic [7:0]  link_dout,
    input  logic        link_ack,
    input  logic        link_drives,
    input  logic [7:0]  link_din,

    // The SDRAM controller
    output logic        ram_req,
    output logic        ram_we,
    output logic [20:0] ram_addr,
    output logic [31:0] ram_wdata,
    output logic [3:0]  ram_wmask,
    input  logic        ram_ready,
    input  logic        ram_done,
    input  logic [31:0] ram_rdata,

    // For the bench and the LEDs
    output logic        paired,
    output logic [22:0] low,
    output logic [3:0]  what,           // the transaction on the link
    output logic [23:0] place,          // and its place
    output logic        stat,           // one clock: its STAT is in
    output logic        answer,         // one clock: its last byte is in
    output logic        fwd_go,         // one clock: a forward starts
    output logic        late,           // one clock: an answer is dropped
    output logic        wrote           // one clock: a word of a block is in the SDRAM
);
    localparam logic [3:0] T_FORWARD = 4'd1;

    logic        pair_done;

    // The server and the job
    logic        job_cancel, job_start, job_done;
    logic [7:2]  job_hdr;
    logic [31:0] job_addr, job_wdata, job_rdata;
    logic [2:0]  job_status;

    // The SDRAM's ports
    logic        a_req, a_we, a_done;
    logic [20:0] a_addr;
    logic [31:0] a_wdata;
    logic [3:0]  a_wmask;
    logic        b_req, b_we, b_done;
    logic [20:0] b_addr;
    logic [31:0] b_wdata;
    logic [3:0]  b_wmask;

    // The requesters' transactions
    logic        job_want, job_own, job_write, job_block, job_go;
    logic [3:0]  job_what;
    logic [7:0]  job_fwd_hdr;
    logic [31:0] job_aw, job_word;
    logic [6:0]  job_words;
    logic        cp_want, cp_write, cp_block, cp_go;
    logic [3:0]  cp_what;
    logic [31:0] cp_aw, cp_word;
    logic [6:0]  cp_words;
    logic        job_rx, job_answer, job_ended, cp_rx, cp_answer, cp_ended;

    // The frames
    logic        fr_start, fr_own, fr_write, fr_seq, fr_busy, fr_rx, fr_done, fr_answered;
    logic [8:0]  fr_tx_n, fr_rx_n, fr_tx_i, fr_rx_i;
    logic [7:0]  fr_tx_byte, fr_rx_byte;
    logic [2:0]  fr_code;

    // The mover
    logic        job_mv_go, job_mv_has, cp_mv_go, cp_mv_has;
    logic [20:0] job_mv_addr, cp_mv_addr;
    logic [6:0]  job_mv_n, cp_mv_n;
    logic        buf_cp;
    logic [5:0]  buf_i;
    logic [31:0] buf_word;
    logic        wq_start, wq_put, wq_commit;
    logic [20:0] wq_addr;
    logic [5:0]  wq_i;
    logic [31:0] wq_word;
    logic [6:0]  wq_n;
    logic [7:0]  wq_used;

    logic [31:0] aw;
    logic        unused;

    asc_ram_server server (
        .clk            (clk),
        .rst_n          (rst_n),
        .paired_done    (pair_done),
        .low            (low),
        .chip_req       (chip_req),
        .chip_frame     (chip_frame),
        .chip_uio_out   (chip_uio_out),
        .chip_ack       (chip_ack),
        .chip_uio_in    (chip_uio_in),
        .chip_uio_in_oe (chip_uio_in_oe),
        .job_cancel     (job_cancel),
        .job_new        (job_start),
        .job_hdr        (job_hdr),
        .job_addr       (job_addr),
        .job_wdata      (job_wdata),
        .job_done       (job_done),
        .job_status     (job_status),
        .job_rdata      (job_rdata),
        .ram_req        (a_req),
        .ram_we         (a_we),
        .ram_addr       (a_addr),
        .ram_wdata      (a_wdata),
        .ram_wmask      (a_wmask),
        .ram_done       (a_done),
        .ram_rdata      (ram_rdata)
    );

    asc_ram_job job (
        .clk      (clk),
        .rst_n    (rst_n),
        .low      (low),
        .cancel   (job_cancel),
        .start    (job_start),
        .hdr      (job_hdr),
        .addr     (job_addr),
        .wdata    (job_wdata),
        .done     (job_done),
        .status   (job_status),
        .rdata    (job_rdata),
        .late     (late),
        .want     (job_want),
        .what     (job_what),
        .own      (job_own),
        .write    (job_write),
        .block    (job_block),
        .fwd_hdr  (job_fwd_hdr),
        .aw       (job_aw),
        .words    (job_words),
        .word     (job_word),
        .go       (job_go),
        .code     (fr_code),
        .rx       (job_rx),
        .rx_i     (fr_rx_i[4:0]),
        .rx_byte  (fr_rx_byte),
        .answer   (job_answer),
        .ended    (job_ended),
        .answered (fr_answered),
        .mv_go    (job_mv_go),
        .mv_addr  (job_mv_addr),
        .mv_n     (job_mv_n),
        .mv_has   (job_mv_has)
    );

    asc_ram_copier copier (
        .clk       (clk),
        .rst_n     (rst_n),
        .paired    (paired),
        .low       (low),
        .want      (cp_want),
        .what      (cp_what),
        .write     (cp_write),
        .block     (cp_block),
        .aw        (cp_aw),
        .words     (cp_words),
        .word      (cp_word),
        .go        (cp_go),
        .code      (fr_code),
        .rx        (cp_rx),
        .rx_i      (fr_rx_i[7:0]),
        .rx_byte   (fr_rx_byte),
        .answer    (cp_answer),
        .ended     (cp_ended),
        .answered  (fr_answered),
        .mv_go     (cp_mv_go),
        .mv_addr   (cp_mv_addr),
        .mv_n      (cp_mv_n),
        .mv_has    (cp_mv_has),
        .wq_start  (wq_start),
        .wq_addr   (wq_addr),
        .wq_put    (wq_put),
        .wq_i      (wq_i),
        .wq_word   (wq_word),
        .wq_commit (wq_commit),
        .wq_n      (wq_n),
        .wq_used   (wq_used)
    );

    asc_link_turns turns (
        .clk        (clk),
        .rst_n      (rst_n),
        .paired     (paired),
        .pair_done  (pair_done),
        .low        (low),
        .job_want   (job_want),
        .job_what   (job_what),
        .job_own    (job_own),
        .job_write  (job_write),
        .job_block  (job_block),
        .job_hdr    (job_fwd_hdr),
        .job_aw     (job_aw),
        .job_words  (job_words),
        .job_word   (job_word),
        .job_go     (job_go),
        .cp_want    (cp_want),
        .cp_what    (cp_what),
        .cp_write   (cp_write),
        .cp_block   (cp_block),
        .cp_aw      (cp_aw),
        .cp_words   (cp_words),
        .cp_word    (cp_word),
        .cp_go      (cp_go),
        .job_rx     (job_rx),
        .job_answer (job_answer),
        .job_ended  (job_ended),
        .cp_rx      (cp_rx),
        .cp_answer  (cp_answer),
        .cp_ended   (cp_ended),
        .start      (fr_start),
        .own        (fr_own),
        .write      (fr_write),
        .seq        (fr_seq),
        .tx_n       (fr_tx_n),
        .rx_n       (fr_rx_n),
        .tx_i       (fr_tx_i),
        .tx_byte    (fr_tx_byte),
        .busy       (fr_busy),
        .code       (fr_code),
        .rx         (fr_rx),
        .answer     (answer),
        .done       (fr_done),
        .answered   (fr_answered),
        .buf_cp     (buf_cp),
        .buf_i      (buf_i),
        .buf_word   (buf_word),
        .what       (what),
        .aw         (aw)
    );

    asc_link_frames frames (
        .clk         (clk),
        .rst_n       (rst_n),
        .paired      (paired),
        .start       (fr_start),
        .own         (fr_own),
        .write       (fr_write),
        .seq         (fr_seq),
        .tx_n        (fr_tx_n),
        .rx_n        (fr_rx_n),
        .tx_i        (fr_tx_i),
        .tx_byte     (fr_tx_byte),
        .busy        (fr_busy),
        .stat        (stat),
        .code        (fr_code),
        .rx          (fr_rx),
        .rx_i        (fr_rx_i),
        .rx_byte     (fr_rx_byte),
        .answer      (answer),
        .done        (fr_done),
        .answered    (fr_answered),
        .link_req    (link_req),
        .link_oe     (link_oe),
        .link_dout   (link_dout),
        .link_ack    (link_ack),
        .link_drives (link_drives),
        .link_din    (link_din)
    );

    asc_ram_mover mover (
        .clk       (clk),
        .rst_n     (rst_n),
        .job_go    (job_mv_go),
        .job_addr  (job_mv_addr),
        .job_n     (job_mv_n),
        .job_has   (job_mv_has),
        .cp_go     (cp_mv_go),
        .cp_addr   (cp_mv_addr),
        .cp_n      (cp_mv_n),
        .cp_has    (cp_mv_has),
        .buf_cp    (buf_cp),
        .buf_i     (buf_i),
        .buf_word  (buf_word),
        .wq_start  (wq_start),
        .wq_addr   (wq_addr),
        .wq_put    (wq_put),
        .wq_i      (wq_i),
        .wq_word   (wq_word),
        .wq_commit (wq_commit),
        .wq_n      (wq_n),
        .wq_used   (wq_used),
        .ram_req   (b_req),
        .ram_we    (b_we),
        .ram_addr  (b_addr),
        .ram_wdata (b_wdata),
        .ram_wmask (b_wmask),
        .ram_done  (b_done),
        .ram_rdata (ram_rdata),
        .wrote     (wrote)
    );

    asc_sdram_arbiter arbiter (
        .clk       (clk),
        .rst_n     (rst_n),
        .a_req     (a_req),
        .a_we      (a_we),
        .a_addr    (a_addr),
        .a_wdata   (a_wdata),
        .a_wmask   (a_wmask),
        .a_done    (a_done),
        .b_req     (b_req),
        .b_we      (b_we),
        .b_addr    (b_addr),
        .b_wdata   (b_wdata),
        .b_wmask   (b_wmask),
        .b_done    (b_done),
        .ram_req   (ram_req),
        .ram_we    (ram_we),
        .ram_addr  (ram_addr),
        .ram_wdata (ram_wdata),
        .ram_wmask (ram_wmask),
        .ram_ready (ram_ready),
        .ram_done  (ram_done)
    );

    always_comb begin
        place  = aw[23:0];
        fwd_go = job_go && job_what == T_FORWARD;
        unused = &{aw[31:24], fr_rx_i[8], 1'b0};
    end
endmodule
