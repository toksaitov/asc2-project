// The RAM server of the Tang Nano 20K: it plays the bridge to the chip on
// the bus of asc2-kb/bus-protocol-v1.md. It answers every request whose
// address is in the FPGA's window of RAM, from `low` to RAM_BYTES, from the
// SDRAM (port 0 of asc_sdram_arbiter.sv), the bridge's register of the
// amount of RAM and its two test registers itself, and gives every other
// request to the job (asc_ram_job.sv), which forwards it to the Pico.
//
// The chip's strobes and FRAME come from another clock and pass two
// flip-flops first; a byte on uio is read only after its strobe has changed,
// since the sender sets it a clock before. Between transactions ACK equals
// REQ; REQ different from ACK means the server has to act:
//
//   chip:    HDR [A0  A1  A2  A3] [D0  ..] handoff  [taken  ..] taken
//   server:  ACK  ACK ACK ACK ACK  ACK ..  STAT ACK [D0 ACK ..] release, ACK
//
// The server keeps the last new request and, once it has one, its answer.
// A request equal to it, its SEQ included, is the chip's retry: it waits at
// the handoff while the access or the forward runs, and gets the kept
// answer. A request that differs is new: the chip has taken the last answer
// or given the request up, so the forward of the last one, if it still
// runs, is cancelled, and its answer, if it comes, is dropped. When FRAME
// falls, the chip has ended its try: the server lets go of uio, makes ACK
// equal to REQ and waits for a header, and the access runs on for the
// retry. Until pairing has ended, a new request waits at the handoff.
//
// The server resolves an address as the bridge does (`bus_access` of
// asc2-emulated/asc.h): a NEXT fetch takes the address after the last
// fetch, and gets BAD_NEXT when there is none. It is forwarded as a NEXT
// only when the last fetch was forwarded too, since the Pico's NEXT follows
// the Pico's last fetch. The test registers LOSE and FLIP count new
// requests down: the one that brings LOSE to zero gets no answer, four
// times, so that the chip's bus unit gives it up, and the one that brings
// FLIP to zero has bit 0 of its data flipped on the way.
module asc_ram_server (
    input  logic        clk,
    input  logic        rst_n,
    input  logic        paired_done,   // pairing has ended
    input  logic [22:0] low,           // the window's first address

    // The chip's side of the bus
    input  logic        chip_req,
    input  logic        chip_frame,
    input  logic [7:0]  chip_uio_out,
    output logic        chip_ack,
    output logic [7:0]  chip_uio_in,
    output logic        chip_uio_in_oe, // the server drives chip_uio_in

    // The job: a new request to forward, and the forward's answer
    output logic        job_cancel,    // the last request is done with
    output logic        job_new,       // with job_cancel: forward this one
    output logic [7:2]  job_hdr,       // the job adds its SEQ
    output logic [31:0] job_addr,
    output logic [31:0] job_wdata,
    input  logic        job_done,      // one clock, never with job_cancel
    input  logic [2:0]  job_status,
    input  logic [31:0] job_rdata,

    // Port 0 of the arbiter
    output logic        ram_req,
    output logic        ram_we,
    output logic [20:0] ram_addr,
    output logic [31:0] ram_wdata,
    output logic [3:0]  ram_wmask,
    input  logic        ram_done,
    input  logic [31:0] ram_rdata
);
    // The header
    localparam int HDR_SEQ    = 0;
    localparam int HDR_KERNEL = 2;
    localparam int HDR_FETCH  = 3;
    localparam int HDR_NEXT   = 6;
    localparam int HDR_WRITE  = 7;

    localparam logic [2:0] STAT_OK         = 3'd0;
    localparam logic [2:0] STAT_ERROR      = 3'd1;
    localparam logic [2:0] STAT_PROTECTION = 3'd2;
    localparam logic [2:0] STAT_MISALIGNED = 3'd3;
    localparam logic [2:0] STAT_BAD_NEXT   = 3'd4;

    localparam logic [31:0] RAM_BYTES = 32'h0080_0000;
    localparam logic [31:0] SIZE_ADDR = 32'h00ff_0008;   // the amount of RAM
    localparam logic [31:0] LOSE_ADDR = 32'h00ff_0030;
    localparam logic [31:0] FLIP_ADDR = 32'h00ff_0084;

    typedef enum logic [2:0] {
        SV_HDR,         // waiting for a header
        SV_BYTES,       // taking the request's bytes
        SV_RESOLVE,     // at the handoff, without an answer yet
        SV_ACK,         // a byte is driven; ACK at the next clock
        SV_NEXT,        // waiting for the chip to take it
        SV_RELEASED,    // the bus is released; ACK at the next clock
        SV_SILENT       // a lost answer: wait for the try's end
    } state_t;

    state_t      state_q;
    logic        ack_q;
    logic        oe_q;
    logic [7:0]  dout_q;

    // The chip's wires through two flip-flops
    logic       req_m, req_s, frame_m, frame_s;
    logic [7:0] din_m, din_s;

    // The request on the bus
    logic [7:0]  rq_hdr_q;
    logic [31:0] rq_addr_q;
    logic [31:0] rq_wdata_q;
    logic [3:0]  got_q;         // its bytes so far
    logic [3:0]  need_q;

    // The last new request, what runs for it, and its answer
    logic [7:0]  cur_hdr_q;
    logic [31:0] cur_addr_q;
    logic [31:0] cur_wdata_q;
    logic [31:0] cur_eaddr_q;   // the address it reaches
    logic        cur_lost_q;
    logic        cur_flip_q;
    logic [2:0]  cur_bytes_q;   // its size; a NEXT reads a word
    logic        job_q;         // the job forwards it
    logic        local_q;       // the SDRAM serves it
    logic        kept_q;        // its answer is in
    logic [2:0]  kept_status_q;
    logic [31:0] kept_rdata_q;
    logic [2:0]  kept_lost_q;   // silent answers left

    // The answer on the bus
    logic [2:0]  out_i_q;
    logic [2:0]  out_n_q;
    logic [31:0] out_data_q;

    // The fetch that NEXT continues, and the test registers
    logic        fetch_ok_q;
    logic        fetch_fwd_q;
    logic [31:0] fetch_next_q;
    logic [31:0] lose_q;
    logic [31:0] flip_q;

    function automatic logic [2:0] size_bytes(input logic [1:0] size);
        case (size)
            2'd0:    size_bytes = 3'd1;
            2'd1:    size_bytes = 3'd2;
            2'd2:    size_bytes = 3'd4;
            default: size_bytes = 3'd0;
        endcase
    endfunction

    function automatic logic [3:0] request_bytes(input logic [7:0] hdr);
        request_bytes = 4'd1 + (hdr[HDR_NEXT] ? 4'd0 : 4'd4) + (hdr[HDR_WRITE] ? {1'b0, size_bytes(hdr[5:4])} : 4'd0);
    endfunction

    // A new request, resolved
    logic        same;
    logic        classify;
    logic        next;
    logic        write;
    logic [2:0]  bytes;
    logic [31:0] eaddr;
    logic        lost;
    logic        flip;
    logic [31:0] lose_left;
    logic [31:0] flip_left;
    logic [31:0] wdata;
    logic        is_reg;
    logic        in_ram;
    logic        aligned;
    logic [2:0]  reg_status;
    logic [31:0] reg_rdata;
    logic [3:0]  mask;
    logic [31:0] local_rdata;
    logic [31:0] job_answer;

    always_comb begin
        same = rq_hdr_q == cur_hdr_q && rq_addr_q == cur_addr_q && rq_wdata_q == cur_wdata_q;
        // A new request is taken at the handoff when nothing runs for the
        // last one and no answer comes in this clock
        classify = state_q == SV_RESOLVE && frame_s && !(same && (kept_q || job_q)) && !local_q
                   && !job_done && paired_done;

        next      = rq_hdr_q[HDR_NEXT];
        write     = rq_hdr_q[HDR_WRITE];
        bytes     = next ? 3'd4 : size_bytes(rq_hdr_q[5:4]);
        eaddr     = next ? fetch_next_q : rq_addr_q;
        lost      = lose_q == 32'd1;
        flip      = flip_q == 32'd1;
        lose_left = lose_q != 0 ? lose_q - 1'b1 : 32'd0;
        flip_left = flip_q != 0 ? flip_q - 1'b1 : 32'd0;
        wdata     = flip ? rq_wdata_q ^ 32'd1 : rq_wdata_q;
        is_reg    = eaddr == SIZE_ADDR || eaddr == LOSE_ADDR || eaddr == FLIP_ADDR;
        in_ram    = eaddr >= {9'd0, low} && eaddr < RAM_BYTES;
        aligned   = bytes != 0 && (eaddr[1:0] & 2'(bytes - 1'b1)) == 2'b00;

        // The registers: words in kernel mode, never a fetch
        reg_rdata = 32'd0;
        if (rq_hdr_q[HDR_FETCH] || !rq_hdr_q[HDR_KERNEL]) begin
            reg_status = STAT_PROTECTION;
        end else if (bytes != 3'd4 || (write && eaddr == SIZE_ADDR)) begin
            reg_status = STAT_ERROR;
        end else begin
            reg_status = STAT_OK;
            if (eaddr == SIZE_ADDR) begin
                reg_rdata = RAM_BYTES;
            end else if (eaddr == LOSE_ADDR && !write) begin
                reg_rdata = lose_left;
            end else if (eaddr == FLIP_ADDR && !write) begin
                reg_rdata = flip_left;
            end
        end
        if (flip) begin
            reg_rdata = reg_rdata ^ 32'd1;
        end

        case (bytes)
            3'd1:    mask = 4'b0001 << eaddr[1:0];
            3'd2:    mask = 4'b0011 << eaddr[1:0];
            default: mask = 4'b1111;
        endcase

        // A local read's bytes, at the bottom
        local_rdata = ram_rdata >> {cur_eaddr_q[1:0], 3'b000};
        case (cur_bytes_q)
            3'd1:    local_rdata = local_rdata & 32'h0000_00ff;
            3'd2:    local_rdata = local_rdata & 32'h0000_ffff;
            default: ;
        endcase
        if (cur_flip_q) begin
            local_rdata = local_rdata ^ 32'd1;
        end
        job_answer = (cur_flip_q && !cur_hdr_q[HDR_WRITE]) ? job_rdata ^ 32'd1 : job_rdata;

        // A forward goes as a NEXT only after a forwarded fetch
        job_cancel = classify;
        job_new    = classify && !(next && !fetch_ok_q) && !is_reg && !in_ram;
        job_hdr    = {rq_hdr_q[7], next && fetch_fwd_q, rq_hdr_q[5:2]};
        job_addr   = eaddr;
        job_wdata  = wdata;

        chip_ack       = ack_q;
        chip_uio_in    = dout_q;
        chip_uio_in_oe = oe_q;
    end

    // An answer is in for the last new request; a fetch's sets what NEXT
    // continues
    task automatic keep(input logic [2:0] status, input logic [31:0] rdata, input logic fwd);
        kept_q        <= 1'b1;
        kept_status_q <= status;
        kept_rdata_q  <= rdata;
        kept_lost_q   <= cur_lost_q ? 3'd4 : 3'd0;
        if (cur_hdr_q[HDR_FETCH] && !cur_hdr_q[HDR_WRITE]) begin
            fetch_ok_q   <= status == STAT_OK;
            fetch_fwd_q  <= fwd;
            fetch_next_q <= cur_eaddr_q + 32'd4;
        end
    endtask

    // The SDRAM's port
    logic        ram_req_q;
    logic        ram_we_q;
    logic [20:0] ram_addr_q;
    logic [31:0] ram_wdata_q;
    logic [3:0]  ram_wmask_q;

    always_comb begin
        ram_req   = ram_req_q;
        ram_we    = ram_we_q;
        ram_addr  = ram_addr_q;
        ram_wdata = ram_wdata_q;
        ram_wmask = ram_wmask_q;
    end

    always_ff @(posedge clk) begin
        req_m   <= chip_req;
        req_s   <= req_m;
        frame_m <= chip_frame;
        frame_s <= frame_m;
        din_m   <= chip_uio_out;
        din_s   <= din_m;
    end

    always_ff @(posedge clk) begin
        if (!rst_n) begin
            state_q       <= SV_HDR;
            ack_q         <= 1'b0;
            oe_q          <= 1'b0;
            dout_q        <= 8'h00;
            rq_hdr_q      <= 8'h00;
            rq_addr_q     <= '0;
            rq_wdata_q    <= '0;
            got_q         <= '0;
            need_q        <= '0;
            cur_hdr_q     <= 8'h00;
            cur_addr_q    <= '0;
            cur_wdata_q   <= '0;
            cur_eaddr_q   <= '0;
            cur_lost_q    <= 1'b0;
            cur_flip_q    <= 1'b0;
            cur_bytes_q   <= '0;
            job_q         <= 1'b0;
            local_q       <= 1'b0;
            kept_q        <= 1'b0;
            kept_status_q <= STAT_OK;
            kept_rdata_q  <= '0;
            kept_lost_q   <= '0;
            out_i_q       <= '0;
            out_n_q       <= '0;
            out_data_q    <= '0;
            fetch_ok_q    <= 1'b0;
            fetch_fwd_q   <= 1'b0;
            fetch_next_q  <= '0;
            lose_q        <= '0;
            flip_q        <= '0;
            ram_req_q     <= 1'b0;
            ram_we_q      <= 1'b0;
            ram_addr_q    <= '0;
            ram_wdata_q   <= '0;
            ram_wmask_q   <= '0;
        end else begin
            // The answers of the SDRAM and of the job
            if (local_q && ram_done) begin
                ram_req_q <= 1'b0;
                local_q   <= 1'b0;
                keep(STAT_OK, cur_hdr_q[HDR_WRITE] ? 32'd0 : local_rdata, 1'b0);
            end
            if (job_q && job_done) begin
                job_q <= 1'b0;
                keep(job_status, job_answer, 1'b1);
            end

            if (!frame_s) begin
                // No try runs, or the chip has ended its try
                oe_q    <= 1'b0;
                ack_q   <= req_s;
                state_q <= SV_HDR;
            end else begin
                case (state_q)
                    SV_HDR: begin
                        if (req_s != ack_q) begin
                            rq_hdr_q   <= din_s;
                            rq_addr_q  <= '0;
                            rq_wdata_q <= '0;
                            need_q     <= request_bytes(din_s);
                            got_q      <= 4'd1;
                            ack_q      <= req_s;
                            state_q    <= SV_BYTES;
                        end
                    end
                    SV_BYTES: begin
                        if (req_s != ack_q) begin
                            if (got_q < need_q) begin
                                if (!rq_hdr_q[HDR_NEXT] && got_q <= 4'd4) begin
                                    rq_addr_q[8 * (got_q - 4'd1) +: 8] <= din_s;
                                end else if (rq_hdr_q[HDR_NEXT]) begin
                                    rq_wdata_q[8 * (got_q - 4'd1) +: 8] <= din_s;
                                end else begin
                                    rq_wdata_q[8 * (got_q - 4'd5) +: 8] <= din_s;
                                end
                                got_q <= got_q + 1'b1;
                                ack_q <= req_s;
                            end else begin
                                state_q <= SV_RESOLVE;
                            end
                        end
                    end
                    SV_RESOLVE: begin
                        if (same && kept_q) begin
                            if (kept_lost_q != 0) begin
                                kept_lost_q <= kept_lost_q - 1'b1;
                                if (kept_lost_q == 3'd1) begin
                                    kept_q <= 1'b0;
                                end
                                state_q <= SV_SILENT;
                            end else begin
                                dout_q     <= {cur_hdr_q[HDR_SEQ], !cur_hdr_q[HDR_SEQ], 3'b000, kept_status_q};
                                oe_q       <= 1'b1;
                                out_data_q <= kept_rdata_q;
                                out_i_q    <= 3'd1;
                                if (kept_status_q == STAT_OK && !cur_hdr_q[HDR_WRITE]) begin
                                    out_n_q <= 3'd1 + cur_bytes_q;
                                end else begin
                                    out_n_q <= 3'd1;
                                end
                                state_q <= SV_ACK;
                            end
                        end else if (classify) begin
                            cur_hdr_q   <= rq_hdr_q;
                            cur_addr_q  <= rq_addr_q;
                            cur_wdata_q <= rq_wdata_q;
                            cur_eaddr_q <= eaddr;
                            cur_lost_q  <= lost;
                            cur_flip_q  <= flip;
                            cur_bytes_q <= bytes;
                            job_q       <= 1'b0;
                            kept_q      <= 1'b0;
                            lose_q      <= lose_left;
                            flip_q      <= flip_left;
                            // The answers that need no access are kept at
                            // once, and sent at the next clock
                            kept_status_q <= STAT_OK;
                            kept_rdata_q  <= '0;
                            kept_lost_q   <= lost ? 3'd4 : 3'd0;
                            if (next && !fetch_ok_q) begin
                                kept_q        <= 1'b1;
                                kept_status_q <= STAT_BAD_NEXT;
                            end else if (is_reg) begin
                                kept_q        <= 1'b1;
                                kept_status_q <= reg_status;
                                kept_rdata_q  <= reg_rdata;
                                if (reg_status == STAT_OK && write && eaddr == LOSE_ADDR) begin
                                    lose_q <= rq_wdata_q;
                                end
                                if (reg_status == STAT_OK && write && eaddr == FLIP_ADDR) begin
                                    flip_q <= rq_wdata_q;
                                end
                            end else if (in_ram && !aligned) begin
                                kept_q        <= 1'b1;
                                kept_status_q <= STAT_MISALIGNED;
                            end else if (in_ram) begin
                                local_q     <= 1'b1;
                                ram_req_q   <= 1'b1;
                                ram_we_q    <= write;
                                ram_addr_q  <= eaddr[22:2];
                                ram_wdata_q <= wdata << {eaddr[1:0], 3'b000};
                                ram_wmask_q <= write ? mask : 4'b0000;
                            end else begin
                                job_q <= 1'b1;
                            end
                            // What NEXT continues follows a fetch answered here
                            if (rq_hdr_q[HDR_FETCH] && !write && ((next && !fetch_ok_q) || is_reg || (in_ram && !aligned))) begin
                                fetch_ok_q   <= 1'b0;
                                fetch_fwd_q  <= 1'b0;
                                fetch_next_q <= (next && !fetch_ok_q ? 32'd0 : eaddr) + 32'd4;
                            end
                        end
                    end
                    SV_ACK: begin
                        ack_q   <= req_s;
                        state_q <= SV_NEXT;
                    end
                    SV_NEXT: begin
                        if (req_s != ack_q) begin
                            if (out_i_q < out_n_q) begin
                                dout_q     <= out_data_q[7:0];
                                out_data_q <= out_data_q >> 8;
                                out_i_q    <= out_i_q + 1'b1;
                                state_q    <= SV_ACK;
                            end else begin
                                oe_q    <= 1'b0;
                                state_q <= SV_RELEASED;
                            end
                        end
                    end
                    SV_RELEASED: begin
                        ack_q   <= req_s;
                        state_q <= SV_HDR;
                    end
                    SV_SILENT: begin
                    end
                    default: begin
                        state_q <= SV_HDR;
                    end
                endcase
            end
        end
    end
endmodule
