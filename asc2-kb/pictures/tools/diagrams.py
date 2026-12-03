#!/usr/bin/env python3
"""
Draws the diagrams of the Readme as SVG files, each in two versions: one for
GitHub's light theme and one for its dark theme.

    diagrams.py output_directory

Every diagram is 680 units wide with no text smaller than 20 units (16 in the
screen of the emulator), so that it still reads on a phone. The system diagram,
1056 units, and the chart of the gain, 900, are drawn wide and low as on the
page of the chip, fill the width of the page, and have no text smaller than 21. The width of every
text is fixed from the widths of Arial's letters below, so the text takes the
same room with any font, and the script stops if a text crosses the edge of a
box, a line, or the drawing.

The numbers of the charts are the times that the board measured
(../../array-design.md, "The Time in Clocks and on the Board") and the
cells that the build of the chip counted, and the screen of the emulator is the
text of ../emulator.txt.
"""

import math
import sys
from pathlib import Path

SANS = "Arial, Helvetica, sans-serif"
MONO = "Menlo, Consolas, 'Liberation Mono', 'Courier New', monospace"
MONO_ADVANCE = 0.6

# How far the stroke of an arrow stops short of its tip, inside the 12-unit head
HEAD = 6
NAME, NOTE = 24, 21 # the bold names and the other texts of the wide system diagram and gain chart

# The widths of Arial's letters, in thousandths of the font size.
LETTERS = " !\"#$%&'()*+,-./0123456789:;<=>?@ABCDEFGHIJKLMNOPQRSTUVWXYZ[\\]^_`abcdefghijklmnopqrstuvwxyz{|}~\u00d7\u00b7\u00b5\u2192\u2013\u00b0"
REGULAR = dict(zip(LETTERS, (
    278, 278, 355, 556, 556, 889, 667, 191, 333, 333, 389, 584, 278, 333, 278, 278, 556, 556, 556, 556, 556, 556, 556,
    556, 556, 556, 278, 278, 584, 584, 584, 556, 1015, 667, 667, 722, 722, 667, 611, 778, 722, 278, 500, 667, 556, 833,
    722, 778, 667, 778, 722, 667, 611, 722, 667, 944, 667, 667, 611, 278, 278, 278, 469, 556, 333, 556, 556, 500, 556,
    556, 278, 556, 556, 222, 222, 500, 222, 833, 556, 556, 556, 556, 333, 500, 278, 556, 500, 722, 500, 500, 500, 334,
    260, 334, 584, 584, 333, 576, 1000, 556, 400,
)))
BOLD = dict(zip(LETTERS, (
    278, 333, 474, 556, 556, 889, 722, 238, 333, 333, 389, 584, 278, 333, 278, 278, 556, 556, 556, 556, 556, 556, 556,
    556, 556, 556, 333, 333, 584, 584, 584, 611, 975, 722, 722, 722, 722, 667, 611, 778, 722, 278, 556, 722, 611, 833,
    722, 778, 667, 778, 722, 667, 611, 722, 667, 944, 667, 667, 611, 333, 278, 333, 584, 556, 333, 556, 611, 556, 611,
    556, 333, 611, 611, 278, 278, 556, 278, 889, 611, 611, 611, 611, 389, 556, 333, 611, 556, 778, 556, 556, 500, 389,
    280, 389, 584, 584, 333, 576, 1000, 556, 400,
)))

THEMES = {
    "light": {
        "page": "#ffffff", "ink": "#1f2328", "muted": "#59636e",
        "blue": "#0969da", "red": "#b31b1b", "on_color": "#ffffff",
        "bar": "#8c959f", "red_soft": "#e07070",
    },
    "dark": {
        "page": "#0d1117", "ink": "#f0f6fc", "muted": "#9198a1",
        "blue": "#1f6feb", "red": "#c62828", "on_color": "#ffffff",
        "bar": "#6e7681", "red_soft": "#e07070",
    },
}

# The text on a filled box: white on a color, and the color of the page on a box filled with ink
ON_FILL = {"blue": "on_color", "red": "on_color", "ink": "page"}


def measure(string, size, bold=False, mono=False):
    """The width of a text in the units of the drawing."""
    if mono:
        return len(string) * size * MONO_ADVANCE
    table = BOLD if bold else REGULAR
    return sum(table[letter] for letter in string) * size / 1000


class Drawing:
    def __init__(self, width, height, theme):
        self.width, self.height = width, height
        self.colors = THEMES[theme]
        self.parts = []
        self.boxes, self.texts, self.lines = [], [], []

    def color(self, name):
        return self.colors.get(name, name)

    def rect(self, x, y, w, h, fill="page", line="ink", width=3, dash=None):
        dashes = f' stroke-dasharray="{dash}"' if dash else ""
        stroke = f' stroke="{self.color(line)}" stroke-width="{width}"{dashes}' if line else ""
        self.parts.append(f'<rect x="{x:g}" y="{y:g}" width="{w:g}" height="{h:g}" fill="{self.color(fill)}"{stroke}/>')
        if line:
            self.boxes.append((x, y, x + w, y + h))

    def text(self, x, y, string, size=22, anchor="middle", bold=False, color="ink", mono=False):
        width = measure(string, size, bold, mono)
        left = {"start": x, "middle": x - width / 2, "end": x - width}[anchor]
        self.texts.append((left, y - size * 0.76, left + width, y + size * 0.22, string))
        weight = ' font-weight="bold"' if bold else ""
        family = f' font-family="{MONO}"' if mono else ""
        escaped = string.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")
        escaped = escaped.encode("ascii", "xmlcharrefreplace").decode() # the files stay ASCII: x as &#215;
        self.parts.append(
            f'<text x="{left:.1f}" y="{y:g}" font-size="{size}"{weight}{family} textLength="{width:.1f}" '
            f'lengthAdjust="spacingAndGlyphs" fill="{self.color(color)}">{escaped}</text>'
        )

    def line(self, x1, y1, x2, y2, end=True, start=False, width=2.5, color="ink", dash=None):
        """A line from x1, y1 to x2, y2, with a head at its end, or a start, whose tip is that point.

        The stroke stops HEAD units short of a tip, inside the head, so that
        its blunt end never shows past the head's point.
        """
        length = math.hypot(x2 - x1, y2 - y1)
        dx, dy = (x2 - x1) / length, (y2 - y1) / length
        sx, sy = (x1 + HEAD * dx, y1 + HEAD * dy) if start else (x1, y1)
        ex, ey = (x2 - HEAD * dx, y2 - HEAD * dy) if end else (x2, y2)
        markers = (' marker-end="url(#head)"' if end else "") + (' marker-start="url(#tail)"' if start else "")
        dashes = f' stroke-dasharray="{dash}"' if dash else ""
        self.parts.append(
            f'<line x1="{sx:g}" y1="{sy:g}" x2="{ex:g}" y2="{ey:g}" stroke="{self.color(color)}" '
            f'stroke-width="{width}"{dashes}{markers}/>'
        )
        self.lines.append((min(x1, x2), min(y1, y2), max(x1, x2), max(y1, y2)))

    def cell(self, x, y, w, h, title, note=None, fill="page", size=22, note_size=20, bold=True, mono=False,
             color=None, line="ink", dash=None):
        """A box with a title and, under it, a note; both centered."""
        color = color or ON_FILL.get(fill, "ink")
        self.rect(x, y, w, h, fill, line, 3 if not dash else 2.5, dash)
        if note is None:
            self.text(x + w / 2, y + h / 2 + size * 0.35, title, size, bold=bold, mono=mono, color=color)
            return
        gap = 5
        top = y + (h - size - gap - note_size) / 2
        self.text(x + w / 2, top + size * 0.8, title, size, bold=bold, mono=mono, color=color)
        self.text(x + w / 2, top + size + gap + note_size * 0.8, note, note_size, color=color)

    def check(self, name):
        """Stops if a text leaves the drawing or crosses the edge of a box or a line."""
        for left, top, right, bottom, string in self.texts:
            where = f"{name}: the text {string!r}"
            if left < 6 or top < 2 or right > self.width - 6 or bottom > self.height - 2:
                sys.exit(f"{where} leaves the drawing")
            for x1, y1, x2, y2 in self.boxes:
                apart = right <= x1 or left >= x2 or bottom <= y1 or top >= y2
                inside = left >= x1 + 7 and right <= x2 - 7 and top >= y1 + 3 and bottom <= y2 - 3
                if not apart and not inside:
                    sys.exit(f"{where} crosses the box at {x1:g}, {y1:g}")
            for x1, y1, x2, y2 in self.lines:
                if not (right <= x1 - 3 or left >= x2 + 3 or bottom <= y1 - 3 or top >= y2 + 3):
                    sys.exit(f"{where} crosses the line at {x1:g}, {y1:g}")

    def svg(self):
        ink = self.color("ink")
        head = (
            f'<marker id="head" viewBox="0 0 12 12" refX="{12 - HEAD}" refY="6" markerWidth="12" markerHeight="12" '
            f'markerUnits="userSpaceOnUse" orient="auto"><path d="M0 0 L12 6 L0 12 z" fill="{ink}"/></marker>'
            f'<marker id="tail" viewBox="0 0 12 12" refX="{HEAD}" refY="6" markerWidth="12" markerHeight="12" '
            f'markerUnits="userSpaceOnUse" orient="auto"><path d="M12 0 L0 6 L12 12 z" fill="{ink}"/></marker>'
        )
        return (
            f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {self.width:g} {self.height:g}" '
            f'width="{self.width:g}" height="{self.height:g}" font-family="{SANS}">\n'
            f"<defs>{head}</defs>\n"
            f'<rect width="{self.width:g}" height="{self.height:g}" fill="{self.color("page")}"/>\n'
            + "\n".join(self.parts)
            + "\n</svg>\n"
        )


def arrow(d, x1, y1, x2, y2, both=False, head=15, half=6, width=2.5):
    """An arrow from the first point to the second, with a head at the first one too if both is set.

    A head is a plain triangle whose tip is the end point. The line stops inside the wide part of the head,
    so no end of the line shows at the tip.
    """
    length = math.hypot(x2 - x1, y2 - y1)
    ux, uy = (x2 - x1) / length, (y2 - y1) / length
    ink = d.color("ink")
    inset = head * 0.8
    sx, sy = (x1 + ux * inset, y1 + uy * inset) if both else (x1, y1)
    d.parts.append(f'<line x1="{sx:g}" y1="{sy:g}" x2="{x2 - ux * inset:g}" y2="{y2 - uy * inset:g}" '
                   f'stroke="{ink}" stroke-width="{width}"/>')
    for tx, ty, sign in ((x2, y2, 1),) + (((x1, y1, -1),) if both else ()):
        bx, by = tx - sign * ux * head, ty - sign * uy * head
        d.parts.append(f'<path d="M{tx:g} {ty:g} L{bx - uy * half:g} {by + ux * half:g} '
                       f'L{bx + uy * half:g} {by - ux * half:g} z" fill="{ink}"/>')
    d.lines.append((min(x1, x2) - half * abs(uy), min(y1, y2) - half * abs(ux),
                    max(x1, x2) + half * abs(uy), max(y1, y2) + half * abs(ux)))


def system(theme):
    """The chip, the bridge beside it, and every wire between them.

    What the picture says by its form:
    * The CPU is the largest box. Its instruction cache is a compartment of it, under its name: a part the
      CPU cannot be told from. The MMU and the AI accelerator are boxes inside it: subsystems of their own.
    * The right column of the chip holds everything that is not the CPU. A unit with wires to the bridge
      stands level with its wires, and the arrow of the wires ends at the unit itself.
    * An arrow is a connection and shows its direction. Each one meets the CPU where it belongs: the debug
      port shows the CPU, so it stands at its name; the bus unit fetches for the instruction cache, so it
      stands at the cache; the interrupt controller interrupts the CPU, not one subsystem, so its arrow
      ends between the two. The keyboard controller and the timer ask the interrupt controller.
    * Everything stands on one grid of 80 units: the rows of the CPU, the units beside it, and the wires.
    * The clock and the reset are for the whole chip: their arrow ends at its outline, level with its name.
    * Nothing is colored: no part needs a color to be told from another.
    """
    width = 1056
    edge, pad, inner, head, gap, link = 12, 15, 30, 60, 10, 56
    box_h, side_w, device_w, bus = 44, 230, 112, 132
    pitch = 80
    sides = tuple((name, i * pitch) for i, name in enumerate(("Debug port", "Bus unit", "Keyboard controller",
                                                              "Interrupt controller", "Timer")))

    cpu_h = sides[-1][1] + box_h
    top = edge + head
    bottom = top + cpu_h + pad
    d = Drawing(width, bottom + edge, theme)

    bridge_w = 2 * device_w + gap + 2 * pad
    left = width - edge - bridge_w
    chip_right = left - bus
    d.rect(edge, edge, chip_right - edge, bottom - edge)
    d.text(edge + pad, edge + 34, "Almurut II chip", NAME, "start", bold=True)

    # The CPU: its name, the instruction cache as a compartment of it, then its two subsystems as boxes
    cpu_x = edge + pad
    side_x = chip_right - inner - side_w
    cpu_w = side_x - link - cpu_x
    center = cpu_x + cpu_w / 2
    name_h, cache_h = pitch, pitch
    d.rect(cpu_x, top, cpu_w, cpu_h)
    d.text(center, top + 35, "CPU", NAME, bold=True)
    d.text(center, top + 61, "32 bits, own instruction set", NOTE)
    for y in (top + name_h, top + name_h + cache_h):
        d.line(cpu_x, y, cpu_x + cpu_w, y, end=False, width=3)
    d.text(center, top + name_h + 35, "Instruction cache", NAME, bold=True)
    d.text(center, top + name_h + 61, "32 words", NOTE)
    units = (("MMU", "paging, 4 GB of addresses"), ("AI accelerator", "systolic array, 12 weights"))
    between_units = 16 # the arrow of the interrupt controller ends level with this gap
    units_top = top + name_h + cache_h + pad
    unit_h = (top + cpu_h - pad - units_top - between_units) / 2
    for i, (name, note) in enumerate(units):
        d.cell(cpu_x + pad, units_top + i * (unit_h + between_units), cpu_w - 2 * pad, unit_h, name, note, "page",
               NAME, NOTE)

    # Everything else of the chip, in one column on the side of the bridge
    rows = [top + y for _, y in sides]
    for y, (name, _) in zip(rows, sides):
        d.cell(side_x, y, side_w, box_h, name, size=NOTE)
    debug_y, bus_y, kbd_y, pic_y, timer_y = (y + box_h / 2 for y in rows)
    middle_x = side_x + side_w / 2
    cpu_edge = cpu_x + cpu_w
    arrow(d, cpu_edge + 2, bus_y, side_x - 2, bus_y, both=True)
    arrow(d, cpu_edge + 2, debug_y, side_x - 2, debug_y)
    arrow(d, side_x - 2, pic_y, cpu_edge + 2, pic_y)
    arrow(d, middle_x, rows[2] + box_h + 2, middle_x, rows[3] - 2)
    arrow(d, middle_x, rows[4] - 2, middle_x, rows[3] + box_h + 2)

    # The bridge: the keyboard that it plays stands level with the keyboard controller
    devices = (("RAM", "ROM"), ("Disk", "Console"), ("Keyboard", "Screen"), ("Button", "Clock"), (None,))
    device_h = (cpu_h - (len(devices) - 1) * gap) / len(devices)
    d.rect(left, edge, bridge_w, bottom - edge)
    d.text(left + pad, edge + 34, "Bridge", NAME, "start", bold=True)
    d.text(width - edge - pad, edge + 34, "microcontroller", NOTE, "end", color="muted")
    for i, row in enumerate(devices):
        y = top + i * (device_h + gap)
        for k, name in enumerate(row):
            x = left + pad + k * (device_w + gap)
            if name:
                d.cell(x, y, device_w, device_h, name, size=NOTE)
            else:
                d.cell(x, y, 2 * device_w + gap, device_h, "yours", None, "page", NOTE, bold=False,
                       color="muted", line="muted", dash="8 6")

    # The wires. Each runs from the bridge through the outline of the chip to its unit.
    between = (chip_right + left) / 2
    unit_edge = side_x + side_w + 2
    for y, name, note, both in ((debug_y, "debug", "3 wires", True), (bus_y, "bus", "10 wires", True),
                                (kbd_y, "keyboard", "2 wires", False), (pic_y, "interrupt", "1 wire", False)):
        d.text(between, y - 14, name, NOTE, bold=True)
        arrow(d, left - 2, y, unit_edge, y, both=both)
        d.text(between, y + 26, note, NOTE, color="muted")
    # The clock and the reset are for the whole chip: to its outline, level with its name, beside no unit
    d.text(between, edge + 16, "clock, reset", NOTE, bold=True)
    arrow(d, left - 2, edge + 31, chip_right + 2, edge + 31)
    return d


def accelerator(theme):
    """The rows of weights and inputs, and the four cells they pass through.

    Every arrow is at least 40 units long, more than three times its head, so that each one reads as a
    flow from one part to the next and not as a mark beside a box.
    """
    d = Drawing(680, 360, theme)
    first, wide, gap, high = 128, 64, 44, 26
    weights, cells_top, cell_h, inputs = 24, 152, 54, 256
    columns = [first + k * (wide + gap) for k in range(4)]
    right = columns[-1] + wide
    middle = cells_top + cell_h / 2

    def rows(top, fill):
        for i in range(3):
            for x in columns:
                d.rect(x, top + i * high, wide, high, fill)

    rows(weights, "blue")
    d.text(20, 60, "Weights", 22, "start", bold=True)
    d.text(20, 86, "3 rows of 4", 20, "start", color="muted")

    for k, x in enumerate(columns):
        d.line(x + wide / 2, weights + 3 * high, x + wide / 2, cells_top - 3)
        d.line(x + wide / 2, inputs, x + wide / 2, cells_top + cell_h + 3)
        d.cell(x, cells_top, wide, cell_h, "w \u00d7 x", None, "red", 20)
        if k:
            d.line(x - gap, middle, x - 3, middle)
    d.text(20, middle + 8, "Cells", 22, "start", bold=True)
    d.line(right, middle, 559, middle)
    d.cell(562, cells_top, 70, cell_h, "sum", None, "ink")

    rows(inputs, "page")
    d.text(20, inputs + 36, "Inputs", 22, "start", bold=True)
    d.text(20, inputs + 62, "3 rows of 4", 20, "start", color="muted")

    for top, name, note in ((weights, "learn", "a step of training"), (inputs, "xsh", "a new byte")):
        y = top + 1.5 * high
        d.line(674, y, right + 4, y)
        d.text(674, y - 13, name, 22, "end", bold=True, mono=True)
        d.text(674, y + 31, note, 20, "end", color="muted")
    return d


def instruction(theme):
    """The one format of every instruction, with two examples."""
    d = Drawing(680, 236, theme)
    left = 150
    fields = (("immediate", "16 bits", 250, "page", "16"), ("A", "4", 60, "page", "12"),
              ("B", "4", 60, "page", "8"), ("opcode", "8 bits", 150, "blue", "0"))
    examples = (("add r1 r2", ("0x0000", "1", "2", "0x20")), ("add 0x4 r2", ("0x0004", "0", "2", "0xA0")))

    d.text(left + 4, 30, "31", 20, "start", color="muted", mono=True)
    x = left
    for name, size, width, fill, last in fields:
        d.cell(x, 40, width, 64, name, size, fill)
        d.text(x + width - 4, 30, last, 20, "end", color="muted", mono=True)
        x += width
    d.text(left - 14, 80, "one word", 22, "end", bold=True)

    for row, (source, values) in enumerate(examples):
        y = 126 + row * 50
        d.text(left - 14, y + 27, source, 20, "end", mono=True)
        x = left
        for (_, _, width, _, _), value in zip(fields, values):
            d.cell(x, y, width, 40, value, None, "page", 20, bold=False, mono=True)
            x += width
    return d


def gain(theme):
    """How much faster five small jobs run, as the board measured them."""
    jobs = (
        ("Learning step", 3.4, 38.8),
        ("One-bit neuron", 7.2, 10.0),
        ("Small network", 2.0, 9.9),
        ("Filter output", 6.2, 9.3),
        ("Layer neuron", 4.5, 4.6),
    )
    edge, zero, unit = 16, 236, 15.0
    plain, thick, between, step = 84, 18, 2, 50 # both bars of a job are equally thick
    pair = 2 * thick + between
    first = plain + thick + 16
    base = first + (len(jobs) - 1) * step + pair + 10
    d = Drawing(900, base + 46, theme)

    def name(y, height, words):
        d.text(zero - 14, y + height / 2 + 22 * 0.35, words, 22, "end")

    def bar(y, value, fill, bold):
        d.rect(zero, y, value * unit, thick, fill, None)
        d.text(zero + value * unit + 10, y + thick / 2 + 22 * 0.35, f"{value:g}\u00d7" if value == 1 else
               f"{value:.1f}\u00d7", 22, "start", bold=bold)

    # Both bars are red, the color of the accelerator: the cache alone in a soft shade, the accelerator in the full one
    d.text(edge, 34, "Times faster than plain code with the cache off. Longer is better.", NAME, "start", bold=True)
    x = edge
    for fill, words in (("red_soft", "with the cache"), ("red", "with the cache and the AI accelerator")):
        d.rect(x, 48, 18, 18, fill, None)
        d.text(x + 28, 64, words, NOTE, "start")
        x += 28 + measure(words, NOTE) + 28

    # What every figure is measured against, as a row of its own: the same job as plain code, the cache off
    name(plain, thick, "Plain code, cache off")
    bar(plain, 1, "bar", False)
    for i, (job, with_cache, with_both) in enumerate(jobs):
        y = first + i * step
        name(y, pair, job)
        bar(y, with_cache, "red_soft", False)
        bar(y + thick + between, with_both, "red", True)

    d.line(zero, plain - 8, zero, base, end=False, width=2, color="muted")
    d.line(zero, base, zero + 41 * unit, base, end=False, width=2, color="muted")
    for mark in (10, 20, 30, 40):
        x = zero + mark * unit
        d.line(x, base, x, base + 8, end=False, width=2, color="muted")
        d.text(x, base + 32, f"{mark}\u00d7", NOTE, color="muted")
    return d


def cells(theme):
    """What the chip is made of: the cells of the layout, as its build counted them."""
    d = Drawing(680, 266, theme)
    kinds = (
        ("Logic gates", 8518), ("Buffers", 4651), ("Flip-flops", 2799), ("Diodes", 650), ("Clock tree", 466),
    )
    zero, unit = 160, 0.05
    for i, (name, count) in enumerate(kinds):
        y = 20 + i * 46
        d.text(zero - 14, y + 26, name, 22, "end")
        d.rect(zero, y + 4, count * unit, 30, "bar", None)
        d.text(zero + count * unit + 10, y + 26, f"{count}", 22, "start", bold=True)
    d.line(zero, 14, zero, 20 + len(kinds) * 46, end=False, width=2, color="muted")
    return d


def platform(theme):
    """What runs on what: the programs, the three kernels, the instruction set, and the five machines.

    The three C compilers stand beside the programs and the kernels, which they build, and on the
    instruction set, for which they build them. The instruction set is the one blue box: the single
    definition that every tool and machine follows. The box of the simulation is wider than the
    other machines' so that its name fits.
    """
    d = Drawing(680, 316, theme)
    left, column, gap = 468, 160, 12
    d.cell(20, 20, left, 62, "Programs", "the showcase, BusyBox, your own")
    kernels = (("Rach2", "own kernel"), ("xv6", "from MIT"), ("Linux 6.18", "with the MMU"))
    width = (left - 2 * 10) / 3
    for i, (name, note) in enumerate(kernels):
        d.cell(20 + i * (width + 10), 92, width, 62, name, note)
    x = 20 + left + gap
    d.rect(x, 20, column, 134)
    d.text(x + column / 2, 51, "C compilers", 22, bold=True)
    d.text(x + column / 2, 83, "TinyCC", 20)
    d.text(x + column / 2, 109, "Clang of LLVM", 20)
    d.text(x + column / 2, 135, "GCC", 20)
    d.cell(20, 164, 640, 62, "Alm instruction set", "one definition for every tool and machine", "blue")
    machines = (
        ("Emulator", "in C", 118), ("QEMU", "with a JIT", 118), ("Simulation", "of the gates", 128),
        ("FPGA", "two boards", 118), ("Chip", "TTSKY26e", 118),
    )
    x = 20
    for name, note, width in machines:
        d.cell(x, 236, width, 62, name, note)
        x += width + 10
    return d


def bus(theme):
    """The bytes of two requests on the bus."""
    d = Drawing(680, 204, theme)
    first, high, one, four = 112, 52, 84, 168
    answer = first + one + four + 40

    d.text(first + (one + four) / 2, 30, "the chip sends", 20, bold=True)
    d.text(answer + (one + four) / 2, 30, "the bridge answers", 20, bold=True)
    for y, name, size, address in ((44, "Read", "10 bytes", True), (132, "Fetch", "6 bytes", False)):
        d.text(first - 14, y + 22, name, 22, "end", bold=True)
        d.text(first - 14, y + 46, size, 20, "end", color="muted")
        d.cell(first, y, one, high, "header", None, "blue", 20, bold=False)
        if address:
            d.cell(first + one, y, four, high, "address, 4 bytes", None, "blue", 20, bold=False)
        else:
            d.cell(first + one + 8, y, four - 8, high, "no address", None, "page", 20, bold=False, color="muted",
                   line="muted", dash="8 6")
        d.line(first + one + four + 4, y + high / 2, answer - 4, y + high / 2)
        d.cell(answer, y, one, high, "status", None, "page", 20, bold=False)
        d.cell(answer + one, y, four, high, "data, 4 bytes", None, "page", 20, bold=False)
    return d


def emulator(theme):
    """The top left part of the emulator's screen, from the text in emulator.txt."""
    rows, columns, size, leading, pad = 13, 67, 16, 22, 16
    advance = size * MONO_ADVANCE
    lines = (Path(__file__).resolve().parent.parent / "emulator.txt").read_text().split("\n")[:rows]
    d = Drawing(columns * advance + 2 * pad, rows * leading + 2 * pad, theme)
    d.rect(1.5, 1.5, d.width - 3, d.height - 3, "page", "ink", 2)
    for row, line in enumerate(lines):
        line = line[:columns]
        column = 0
        while column < len(line):
            if line[column] == " ":
                column += 1
                continue
            end = line.find("  ", column)
            end = len(line) if end < 0 else end
            d.text(pad + column * advance, pad + row * leading + 16, line[column:end], size, "start", mono=True)
            column = end
    return d


DIAGRAMS = {
    "system": system, "accelerator": accelerator, "instruction": instruction, "gain": gain,
    "cells": cells, "platform": platform, "bus": bus, "emulator": emulator,
}


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    directory = Path(sys.argv[1])
    directory.mkdir(parents=True, exist_ok=True)
    for name, draw in DIAGRAMS.items():
        for theme in THEMES:
            drawing = draw(theme)
            drawing.check(name)
            path = directory / f"{name}-{theme}.svg"
            path.write_text(drawing.svg())
            print(path)


if __name__ == "__main__":
    main()
