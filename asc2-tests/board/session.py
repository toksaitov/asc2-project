"""
Runs a session on the board through the bridge, as `asc_reftrace` runs it
with `-i`, `-p` and `-u`, keeps what the console shows, and times it.

`bridge.py check` of `../../asc2-bridge/host/` types the whole input at
once and compares the whole output with a file. A session of Linux needs
each line at its prompt, and the programs of the showcase print speeds,
which the board has its own. So this script only runs the session and
keeps its console; the Makefile compares what it must.

* The image is loaded and started, and every byte of the console goes to
  OUT as it comes, up to the last byte of the text of `--until`, where the
  runner of the emulator ends its output too.
* With `--prompt`, each time the console completes the text, the next line
  of the input is typed, as `asc_reftrace -p` lets it through. Without it
  the whole input is typed at once, and the bridge keeps it until the
  program reads.
* The session ends when the console completes the text of `--until`, and
  fails when it has not done so in `--for` seconds.
* After each line of the console that ends with a text of `--press-on`,
  the bridge presses the button at the times of `--presses`, in seconds
  after the line, each with the length of the press in milliseconds when
  it is not the usual one: `1.6 3.2 11.6:3000`.
* Each text of `--mark` is timed: the script prints the seconds from the
  start to the byte that first completes it.

The last line gives the seconds of the session and the counts of the
bridge: its requests, those broken off and repeated, the resets of its
watchdog and the typed bytes that it lost, and the chip's clock. The
session passes when the text of `--until` has come, the watchdog has not
reset the chip and no typed byte was lost.

Usage: python3 -I session.py IMAGE OUT [--input FILE] [--prompt TEXT]
           [--until TEXT] [--for S] [--mark TEXT]... [--press-on TEXT]...
           [--presses TIMES] [--port PORT]
"""

import argparse
import os
import sys
import time

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "asc2-bridge", "host"))
import bridge


def lines_of(path):
    """Returns the lines of the file at `path`, each with its newline, or no line for None."""
    if path is None:
        return []
    with open(path, "rb") as typed_file:
        return typed_file.read().splitlines(keepends=True)


def run(board, args, out):
    """Runs the session; returns whether the text of `--until` has come, and the seconds it took."""
    typed = lines_of(args.input)
    prompt = args.prompt.encode() if args.prompt else None
    until = args.until.encode() if args.until else None
    marks = {text: None for text in args.mark}
    press_on = [text.encode() for text in args.press_on]
    times = [bridge.parse_press(at) for at in args.presses.split()] if args.presses else []

    board.must("halt")
    board.load(args.image)
    board.must("run")
    board.forget()
    start = time.time()
    if prompt is None:
        board.write(b"".join(typed))
        typed = []

    got = bytearray()  # the console from the start
    line = bytearray() # the console's line that has not ended yet
    presses = []       # the presses to come: their time and their length
    while time.time() - start < args.seconds:
        while presses and time.time() >= presses[0][0]:
            length_ms = presses.pop(0)[1]
            board.must("press" if length_ms is None else f"press {length_ms}")
        data = board.read(0.05)
        for at, byte in enumerate(data):
            got.append(byte)
            if prompt is not None and typed and got.endswith(prompt):
                board.write(typed.pop(0))
            for text in marks:
                if marks[text] is None and got.endswith(text.encode()):
                    marks[text] = time.time() - start
                    print(f"{args.name}: '{text}' after {marks[text]:.1f} s")
            if byte == 0x0a:
                if any(line.rstrip(b"\r").endswith(text) for text in press_on):
                    presses += [(time.time() + at, length_ms) for at, length_ms in times]
                    presses.sort(key=lambda press: press[0])
                line.clear()
            else:
                line.append(byte)
            if until is not None and got.endswith(until):
                out.write(data[:at + 1])
                return True, time.time() - start
        out.write(data)
        out.flush()
    return until is None, time.time() - start


def main():
    parser = argparse.ArgumentParser(description="Runs a session on the board and keeps its console.")
    parser.add_argument("image")
    parser.add_argument("out")
    parser.add_argument("--input", metavar="FILE", help="type the lines of FILE")
    parser.add_argument("--prompt", metavar="TEXT", help="type a line each time the console has printed TEXT")
    parser.add_argument("--until", metavar="TEXT", help="the session ends when the console has printed TEXT")
    parser.add_argument("--for", dest="seconds", type=float, default=300.0, metavar="S",
                        help="longest session in seconds (300)")
    parser.add_argument("--mark", action="append", default=[], metavar="TEXT",
                        help="print the seconds to the first TEXT on the console")
    parser.add_argument("--press-on", action="append", default=[], metavar="TEXT",
                        help="press the button after each line that ends with TEXT")
    parser.add_argument("--presses", metavar="TIMES", help="the presses after such a line, in seconds after it")
    parser.add_argument("--port", help="serial port of the bridge (found by itself if there is one)")
    parser.add_argument("--board-file", metavar="FILE",
                        help="refuse a board whose number is not the one in FILE, before anything is loaded")
    args = parser.parse_args()
    args.name = os.path.splitext(os.path.basename(args.out))[0]

    board = None
    try:
        board = bridge.Bridge(args.port)
        # On the connection that then runs the session, before the halt and the load
        if args.board_file is not None:
            with open(args.board_file) as file:
                expected = file.read().strip()
            if not expected:
                raise bridge.BridgeError(f"{args.board_file} holds no board's number: nothing was done")
            bridge.check_board(board.must("stat")[1], expected, args.board_file)
        with open(args.out, "wb") as out:
            is_ended, seconds = run(board, args, out)
        numbers = bridge.numbers_of(board.must("stat")[1])
        board.must("halt")
    except (bridge.BridgeError, OSError) as error:
        print(f"FAILED: {args.name} on the board: {error}")
        return 1
    finally:
        if board is not None:
            board.close()

    counts = (f"{numbers['requests']} requests, {numbers['recoveries']} broken off, {numbers['repeats']} repeated, "
              f"{numbers['watchdog_resets']} watchdog resets, {numbers['typed_lost']} typed bytes lost, "
              f"the chip's clock {numbers['clock_hz']} Hz")
    if not is_ended:
        print(f"FAILED: {args.name} on the board (no '{args.until}' in {args.seconds:g} seconds; {counts})")
        return 1
    if numbers["watchdog_resets"] != "0" or numbers["typed_lost"] != "0":
        print(f"FAILED: {args.name} on the board ({counts})")
        return 1
    print(f"{args.name}: {seconds:.1f} s on the board, {counts}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
