// Simulation of two devices of the chip at their ports: the timer
// (asc_pit) and the receiver of the keyboard (asc_ps2). Each test is a
// corner that the programs of the suites do not reach, because it hangs on
// the very clock in which something happens.
//
// The timer:
//   1 a divisor is written low byte first, and the counter runs down to 1;
//     the high byte is then written in the very clock of the tick that
//     loads the divisor again. The counter must start from the new high
//     byte, as in the emulator, where a write and a step of the timer never
//     share a moment: the next request comes after 0x203 ticks, not after 3
//   2 the period after that one is 0x203 ticks too
//
// The keyboard, with the clock of the chip taken as 50 MHz:
//   3 a whole byte, a bit in 80 microseconds, as the RP2040 sends it
//   4 a frame that breaks off after its start bit and three more bits, a
//     rest of 25000 clocks (the 2 ms that the RP2040 leaves between two
//     bytes, at a chip clock of 12.5 MHz), then a whole byte: the receiver
//     must have dropped the broken frame, and the byte must arrive as it
//     was sent, once
//   5 a slow keyboard, 6600 clocks to a bit (100 microseconds at 66 MHz,
//     the fastest clock of a Tiny Tapeout board): the byte must still
//     arrive, so the time limit inside a byte is not too short
//
// The last line of a run is PASS, or FAILED with the number of checks.
module asc_devices_tb;
    logic clk = 1'b0;
    always #10 clk = ~clk;

    int unsigned errors = 0;

    task automatic check(input bit ok, input string what);
        if (!ok) begin
            errors++;
            $display("FAIL: %s", what);
        end
    endtask

    /* The timer */

    logic       pit_rst = 1'b1;
    logic       pit_tick = 1'b0;
    logic       pit_write = 1'b0;
    logic [7:0] pit_port = 8'h00;
    logic [7:0] pit_wdata = 8'h00;
    logic [7:0] pit_cnt_low;
    logic       pit_req;

    asc_pit pit (
        .clk      (clk),
        .rst      (pit_rst),
        .tick     (pit_tick),
        .io_write (pit_write),
        .io_port  (pit_port),
        .io_wdata (pit_wdata),
        .cnt_low  (pit_cnt_low),
        .req      (pit_req)
    );

    // One clock with a write, a tick, or both. Returns the request of
    // that clock.
    task automatic pit_clock(input bit write, input logic [7:0] port, input logic [7:0] wdata, input bit tick,
                             output bit req);
        @(negedge clk);
        pit_write = write;
        pit_port  = port;
        pit_wdata = wdata;
        pit_tick  = tick;
        @(posedge clk);
        req = pit_req;
        @(negedge clk);
        pit_write = 1'b0;
        pit_tick  = 1'b0;
    endtask

    // Ticks until the timer asks for an interrupt; the tick of the
    // request counts
    task automatic pit_ticks_to_req(output int unsigned count);
        bit req;
        count = 0;
        do begin
            pit_clock(1'b0, 8'h00, 8'h00, 1'b1, req);
            count++;
        end while (!req && count < 100000);
    endtask

    /* The keyboard */

    logic        kbd_rst = 1'b1;
    logic        kbd_clk = 1'b1;
    logic        kbd_data = 1'b1;
    logic        kbd_valid;
    logic [7:0]  kbd_byte;
    logic [7:0]  prescaler = 8'd0;
    logic        kbd_tick;
    int unsigned kbd_count = 0;
    logic [7:0]  kbd_last = 8'h00;

    // The tick of the chip: one clock in every 256
    always_ff @(posedge clk) begin
        prescaler <= prescaler + 8'd1;
    end
    assign kbd_tick = (prescaler == 8'hff);

    asc_ps2 ps2 (
        .clk            (clk),
        .rst            (kbd_rst),
        .kbd_clk_async  (kbd_clk),
        .kbd_data_async (kbd_data),
        .tick           (kbd_tick),
        .valid          (kbd_valid),
        .data           (kbd_byte)
    );

    always_ff @(posedge clk) begin
        if (kbd_valid) begin
            kbd_count <= kbd_count + 1;
            kbd_last  <= kbd_byte;
        end
    end

    // The first `bits` bits of the frame of a byte, as a keyboard sends
    // them: a start bit of 0, the eight bits from the lowest one up, a
    // parity bit that makes the number of ones odd, and a stop bit of 1.
    // The data line changes while the clock line is high; a bit takes
    // `bit_clocks` clocks of the chip.
    task automatic kbd_send(input logic [7:0] value, input int unsigned bits, input int unsigned bit_clocks);
        logic [10:0] frame;
        frame = {1'b1, ~(^value), value, 1'b0};
        for (int unsigned i = 0; i < bits; i++) begin
            kbd_data = frame[i];
            repeat (bit_clocks / 2) @(negedge clk);
            kbd_clk = 1'b0;
            repeat (bit_clocks - bit_clocks / 2) @(negedge clk);
            kbd_clk = 1'b1;
        end
        kbd_data = 1'b1;
    endtask

    task automatic kbd_reset();
        @(negedge clk);
        kbd_rst  = 1'b1;
        kbd_clk  = 1'b1;
        kbd_data = 1'b1;
        repeat (8) @(negedge clk);
        kbd_rst  = 1'b0;
        repeat (8) @(negedge clk);
    endtask

    initial begin
        bit          req;
        int unsigned count;
        int unsigned base;

        /* The timer */

        repeat (3) @(negedge clk);
        pit_rst = 1'b0;
        pit_clock(1'b1, 8'h43, 8'h01, 1'b0, req); // the low byte comes next
        pit_clock(1'b1, 8'h40, 8'h03, 1'b0, req); // the divisor is 3, and so is the counter
        pit_clock(1'b1, 8'h43, 8'h00, 1'b0, req); // the high byte comes next
        pit_clock(1'b0, 8'h00, 8'h00, 1'b1, req);
        pit_clock(1'b0, 8'h00, 8'h00, 1'b1, req);
        check(pit_cnt_low == 8'h01, "1: the counter stands at 1 after two ticks");
        pit_clock(1'b1, 8'h40, 8'h02, 1'b1, req); // the high byte, in the clock of the tick
        check(req, "1: the tick with the counter at 1 asks for the interrupt");
        pit_ticks_to_req(count);
        $display("1 high byte in the clock of the tick: the next request after %0d ticks", count);
        check(count == 32'h203, "1: the counter started from the new high byte (0x203 ticks to the next request)");
        pit_ticks_to_req(count);
        $display("2 the period after it: %0d ticks", count);
        check(count == 32'h203, "2: the period after it is 0x203 ticks");

        /* The keyboard */

        kbd_reset();
        base = kbd_count;
        kbd_send(8'h1c, 11, 4000);
        repeat (64) @(negedge clk);
        $display("3 a whole byte: %0d received, the last 0x%02x", kbd_count - base, kbd_last);
        check(kbd_count - base == 1 && kbd_last == 8'h1c, "3: a whole byte arrives");

        kbd_reset();
        base = kbd_count;
        kbd_send(8'h55, 4, 4000);
        repeat (25000) @(negedge clk);
        kbd_send(8'hf0, 11, 4000);
        repeat (64) @(negedge clk);
        $display("4 a broken frame, 25000 clocks, a whole byte: %0d received, the last 0x%02x", kbd_count - base, kbd_last);
        check(kbd_count - base == 1 && kbd_last == 8'hf0, "4: the byte after a broken frame arrives as it was sent");

        kbd_reset();
        base = kbd_count;
        kbd_send(8'he0, 11, 6600);
        repeat (64) @(negedge clk);
        $display("5 a slow keyboard, 6600 clocks a bit: %0d received, the last 0x%02x", kbd_count - base, kbd_last);
        check(kbd_count - base == 1 && kbd_last == 8'he0, "5: a byte of a slow keyboard arrives");

        /* The timer again */

        // 6. The low byte written in the clock of the tick that would ask
        //    for the interrupt: the write takes the place of the tick, no
        //    request in that clock, and the count starts from the divisor
        pit_clock(1'b1, 8'h43, 8'h01, 1'b0, req); // the low byte comes next
        pit_clock(1'b1, 8'h40, 8'h02, 1'b0, req); // the divisor is 0x202, and so is the counter
        pit_clock(1'b0, 8'h00, 8'h00, 1'b1, req);
        for (int unsigned i = 0; i < 32'h200; i++) begin
            pit_clock(1'b0, 8'h00, 8'h00, 1'b1, req);
        end
        check(pit_cnt_low == 8'h01, "6: the counter stands at 1");
        pit_clock(1'b1, 8'h40, 8'h05, 1'b1, req); // the low byte, in the clock of the tick
        check(!req, "6: a write of the low byte in the clock of the tick takes the place of the tick");
        pit_ticks_to_req(count);
        $display("6 low byte in the clock of the tick: the next request after %0d ticks", count);
        check(count == 32'h205, "6: the count starts from the new divisor (0x205 ticks to the next request)");

        // 7. A divisor of 0 stands for 65536
        pit_clock(1'b1, 8'h43, 8'h00, 1'b0, req);
        pit_clock(1'b1, 8'h40, 8'h00, 1'b0, req);
        pit_clock(1'b1, 8'h43, 8'h01, 1'b0, req);
        pit_clock(1'b1, 8'h40, 8'h00, 1'b0, req);
        pit_ticks_to_req(count);
        $display("7 a divisor of 0: the next request after %0d ticks", count);
        check(count == 32'd65536, "7: a divisor of 0 gives 65536 ticks to the request");
        pit_ticks_to_req(count);
        check(count == 32'd65536, "7: and 65536 ticks again");

        /* The keyboard again */

        // 8. Four bits of a frame, then the fall of the fifth bit one
        //    clock before the time limit, in its clock, and one clock
        //    after it. Before and in the clock of the limit the fall
        //    counts as the fifth bit, and the byte arrives whole. After
        //    the limit the four bits are gone and the fall starts a byte.
        //    A measuring run finds the clock of the limit and the delay
        //    from the pin to the receiver's edge.
        begin
            int unsigned delay; // clocks from the pin to the receiver's edge
            logic [10:0] frame;

            kbd_reset();
            @(negedge clk);
            kbd_data = 1'b0;
            kbd_clk  = 1'b0;
            delay = 0;
            while (!ps2.fall && delay < 100) begin
                @(negedge clk);
                delay++;
            end
            repeat (2000) @(negedge clk);
            kbd_clk  = 1'b1;
            kbd_data = 1'b1;

            for (int unsigned place = 0; place < 3; place++) begin
                bit          met;
                logic [7:0]  value;

                kbd_reset();
                base  = kbd_count;
                value = (place == 2) ? 8'hf0 : 8'h55;
                kbd_send(8'h55, 4, 4000);
                // The last tick of the limit is the one with the count full
                while (!(ps2.quiet_q == '1 && prescaler == 8'(8'hff - 8'(delay) + 8'(place) - 8'd1))) begin
                    @(negedge clk);
                end
                frame    = {1'b1, ~(^value), value, 1'b0};
                kbd_data = (place == 2) ? frame[0] : frame[4];
                kbd_clk  = 1'b0;
                met = 1'b0;
                repeat (delay + 4) begin
                    @(negedge clk);
                    if (ps2.fall) begin
                        met = (place == 0) ? (prescaler == 8'hfe && ps2.quiet_q == '1)
                            : (place == 1) ? (prescaler == 8'hff && ps2.quiet_q == '1)
                            :                (prescaler == 8'h00 && ps2.bit_q == '0);
                    end
                end
                check(met, $sformatf("8: the test put the fall %0s the clock of the limit",
                                     place == 0 ? "one clock before" : place == 1 ? "into" : "one clock after"));
                repeat (2000) @(negedge clk);
                kbd_clk = 1'b1;
                for (int unsigned i = (place == 2) ? 1 : 5; i < 11; i++) begin
                    kbd_data = frame[i];
                    repeat (2000) @(negedge clk);
                    kbd_clk = 1'b0;
                    repeat (2000) @(negedge clk);
                    kbd_clk = 1'b1;
                end
                kbd_data = 1'b1;
                repeat (64) @(negedge clk);
                $display("8 the fall %0s the clock of the limit: %0d received, the last 0x%02x",
                         place == 0 ? "one clock before" : place == 1 ? "in" : "one clock after", kbd_count - base, kbd_last);
                check(kbd_count - base == 1 && kbd_last == value,
                      place == 2 ? "8: after the limit the fall starts a new byte" : "8: up to the clock of the limit the fall is the next bit of the byte");
            end
        end

        if (errors == 0) begin
            $display("PASS");
            $finish;
        end else begin
            $display("FAILED: %0d checks", errors);
            $fatal(1, "asc_devices_tb failed");
        end
    end
endmodule
