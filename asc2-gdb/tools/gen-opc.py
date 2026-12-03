#!/usr/bin/env python3
"""
Writes the instruction table of the Alm port of opcodes from the one in the
emulator: include/opcode/alm.h and opcodes/alm-opc.c from the opcodes, the
conditions, the formats, INST_ENC_TABLE and the register tables of
../asc2-emulated/asc.h.

    gen-opc.py [--check] [asc.h]

With --check, the script writes nothing and fails when either file differs
from what it would write, so a change to asc.h that the table has not taken
stops the check. Run from anywhere; the paths are taken from the script's.
"""

import re
import sys
from pathlib import Path

GDB = Path(__file__).resolve().parent.parent
ASC_H = GDB.parent / "asc2-emulated" / "asc.h"
HEADER = GDB / "include" / "opcode" / "alm.h"
TABLE = GDB / "opcodes" / "alm-opc.c"

LICENSE = """\
   This file is part of the Alm port of opcodes.  It is free software
   under the GNU General Public License, version 3 or later, as opcodes
   is; see COPYING3.  SPDX-License-Identifier: GPL-3.0-or-later

   tools/gen-opc.py writes this file from asc2-emulated/asc.h; change
   asc.h and run the script instead of editing it."""


def fail(message):
    print(f"gen-opc.py: {message}", file=sys.stderr)
    sys.exit(1)


def block(text, start):
    """Returns the text from the line that starts with `start` to the next
    line that closes a brace."""
    begin = text.find(start)
    if begin < 0:
        fail(f"Failed to find '{start}' in asc.h")
    end = text.find("};", begin)
    return text[begin:end]


def uncomment(text):
    return re.sub(r"/\*.*?\*/|//[^\n]*", "", text, flags=re.S)


def enum(text, name, prefix):
    """Returns the constants of `typedef enum NAME` without PREFIX, with
    their values as C counts them: each one more than the one before it,
    from 0, unless it is given."""
    start = f"typedef enum {name}\n{{"
    begin = text.find(start)
    if begin < 0:
        fail(f"Failed to find 'enum {name}' in asc.h")
    body = uncomment(text[begin + len(start):])
    body = body[:body.find("}")]
    found = []
    value = 0
    for item in body.split(","):
        if not item.strip():
            continue
        m = re.fullmatch(rf"\s*{prefix}(\w+)\s*(?:=\s*(0x[0-9A-Fa-f]+|\d+)\s*)?", item)
        if not m:
            fail(f"Invalid constant '{item.strip()}' in enum {name}")
        if m.group(2):
            value = int(m.group(2), 0)
        found.append((m.group(1), value))
        value += 1
    if not found:
        fail(f"Failed to find the constants of enum {name} in asc.h")
    return found


def rows(text, table, row):
    """Returns the fields of each row of the initializer of TABLE. Every
    row must match ROW, and nothing but rows may stand between the braces,
    so a row that the pattern does not read stops the script."""
    body = uncomment(block(text, f"static const {table}"))
    body = body[body.index("{") + 1:]
    found = []
    for item in re.findall(r"\{[^{}]*\}", body):
        m = re.fullmatch(row, item)
        if not m:
            fail(f"Invalid row in {table.split()[1]}: '{' '.join(item.split())}'")
        found.append(m.groups())
    rest = re.sub(r"\{[^{}]*\}", "", body)
    if rest.strip(" \t\n,"):
        fail(f"Invalid text in {table.split()[1]}: '{' '.join(rest.split())}'")
    return found


def parse(text):
    # The whole definition, with its comment gone, must be one literal: a
    # count written as an expression would be read wrong.
    defines = dict(re.findall(r"^#define (CPU_\w+)[ \t]+(.*)$", uncomment(text), re.M))
    counts = {}
    for name in ("CPU_OPC_IMM", "CPU_REGS", "CPU_CTRL_REGS", "CPU_DOT_ROWS", "CPU_DOT_REGS"):
        if name not in defines:
            fail(f"Failed to find '{name}' in asc.h")
        value = defines[name].strip()
        if not re.fullmatch(r"0x[0-9A-Fa-f]+|[1-9]\d*|0", value):
            fail(f"Invalid definition of '{name}' in asc.h: '{value}'")
        counts[name] = int(value, 0)

    mnems = enum(text, "cpu_mnem_code", "CPU_MNEM_")
    conds = enum(text, "cpu_cond_code", "CPU_COND_")
    fmts = enum(text, "cpu_inst_fmt", "CPU_FMT_")
    for kind, consts in (("cpu_cond_code", conds), ("cpu_inst_fmt", fmts)):
        if [v for _, v in consts] != list(range(len(consts))):
            fail(f"Invalid values in enum {kind}: the table counts them from 0")

    values = {"CPU_OPC_IMM": counts["CPU_OPC_IMM"]}
    values.update({f"CPU_MNEM_{n}": v for n, v in mnems})
    values.update({f"CPU_COND_{n}": v for n, v in conds})
    fmt_names = [n for n, _ in fmts]

    insns = []
    row = r'\{\s*"(\w+)",\s*([\w\s|]+?),\s*CPU_FMT_(\w+),\s*(true|false)\s*\}'
    for name, expr, fmt, _ in rows(text, "inst_enc_t INST_ENC_TABLE[]", row):
        code = 0
        for term in expr.split("|"):
            term = term.strip()
            if term not in values:
                fail(f"Invalid term '{term}' in the row of '{name}'")
            code |= values[term]
        if fmt not in fmt_names:
            fail(f"Invalid format '{fmt}' in the row of '{name}'")
        insns.append((name, code, fmt))
    if not insns:
        fail("Failed to find the rows of INST_ENC_TABLE in asc.h")

    # The names of each register table go by the encodings that its rows
    # give, which may be written as a constant plus a number.
    regs = []
    row = r'\{\s*"(\w+)",\s*(\w+)\s*(?:\+\s*(\d+)\s*)?\}'
    for table, count, kind, prefix in (("REG_ENC_TABLE", "CPU_REGS", "cpu_reg_code", "CPU_REG_"),
                                       ("CTRL_REG_ENC_TABLE", "CPU_CTRL_REGS", "cpu_ctrl_reg_code", "CPU_CTRL_REG_"),
                                       ("DOT_REG_ENC_TABLE", "CPU_DOT_REGS", "cpu_dot_reg_code", "CPU_DOT_REG_")):
        codes = {prefix + n: v for n, v in enum(text, kind, prefix)}
        names = [None] * counts[count]
        found = rows(text, f"reg_enc_t {table}[", row)
        if len(found) != counts[count]:
            fail(f"Invalid number of registers in {table}: {len(found)}, not {counts[count]}")
        for name, const, offset in found:
            if const not in codes:
                fail(f"Invalid encoding '{const}' of '{name}' in {table}")
            code = codes[const] + int(offset or 0)
            if code >= counts[count] or names[code] is not None:
                fail(f"Invalid encoding {code} of '{name}' in {table}")
            names[code] = name
        regs.append(names)

    return counts, mnems, [n for n, _ in conds], fmt_names, insns, regs


def header(counts, mnems, conds, fmts):
    out = []
    out.append("/* The instructions of Alm, the instruction set of the Almurut II SoC.\n")
    out.append(LICENSE + "  */\n")
    out.append("#ifndef OPCODE_ALM_H")
    out.append("#define OPCODE_ALM_H\n")
    out.append("/* Every instruction is one little-endian 32-bit word: the opcode in")
    out.append("   bits 7:0, register B in bits 11:8, register A in bits 15:12 and an")
    out.append("   immediate value in bits 31:16.  ALM_OPC_IMM in the opcode selects")
    out.append("   the immediate form.  */")
    out.append("#define ALM_INSN_SIZE 4")
    out.append(f"#define ALM_OPC_IMM 0x{counts['CPU_OPC_IMM']:02x}\n")
    out.append("/* The registers that an instruction can name: the core registers, the")
    out.append("   control registers and the registers of the array of the dot-product")
    out.append("   unit, of which ALM_DOT_ROWS rows of four exist.  */")
    for name in ("REGS", "CTRL_REGS", "DOT_ROWS", "DOT_REGS"):
        out.append(f"#define ALM_{name} {counts['CPU_' + name]}")
    out.append("")
    out.append("/* The opcodes without ALM_OPC_IMM.  A jump or `set` on a condition adds")
    out.append("   the number of the condition to ALM_MNEM_JCC or ALM_MNEM_SETCC.  */")
    for name, value in mnems:
        out.append(f"#define ALM_MNEM_{name} 0x{value:02x}")
    out.append("")
    out.append("enum alm_cond\n{")
    out.extend(f"  ALM_COND_{name}," for name in conds)
    out[-1] = out[-1].rstrip(",")
    out.append("};\n")
    out.append("/* The operands of an instruction, in the order that they are written:")
    out.append("   A, B and C are registers, I the immediate value, REL a target in")
    out.append("   words from the instruction, LOAD `disp(rA) rB` and STORE `rA")
    out.append("   disp(rB)`.  C in CB and AC is a control register, D in DB and AD a")
    out.append("   register of the array; C in ABC is in the low bits of the immediate")
    out.append("   value.  */")
    out.append("enum alm_fmt\n{")
    out.extend(f"  ALM_FMT_{name}," for name in fmts)
    out[-1] = out[-1].rstrip(",")
    out.append("};\n")
    out.append("struct alm_opcode\n{")
    out.append("  const char *name;")
    out.append("  unsigned char code;")
    out.append("  enum alm_fmt fmt;")
    out.append("};\n")
    out.append("extern const struct alm_opcode alm_opcodes[];")
    out.append("extern const int alm_num_opcodes;\n")
    out.append("extern const char *const alm_reg_names[ALM_REGS];")
    out.append("extern const char *const alm_ctrl_reg_names[ALM_CTRL_REGS];")
    out.append("extern const char *const alm_dot_reg_names[ALM_DOT_REGS];\n")
    out.append("#endif /* OPCODE_ALM_H */")
    return "\n".join(out) + "\n"


def names(kind, names):
    out = [f"const char *const alm_{kind}_names[] =\n{{"]
    line = " "
    for n in names:
        if len(line) + len(n) + 4 > 72:
            out.append(line.rstrip())
            line = " "
        line += f' "{n}",'
    out.append(line.rstrip(","))
    out.append("};\n")
    return out


def table(rows, regs):
    out = []
    out.append("/* The instruction table of Alm, the instruction set of the Almurut II SoC.\n")
    out.append(LICENSE + "  */\n")
    out.append('#include "sysdep.h"')
    out.append('#include "opcode/alm.h"\n')
    out.append("/* The rows of INST_ENC_TABLE in asc.h, in its order, one for each")
    out.append("   opcode.  */")
    out.append("const struct alm_opcode alm_opcodes[] =\n{")
    width = max(len(name) for name, _, _ in rows) + 3
    for name, code, fmt in rows:
        out.append(f'  {{ {(chr(34) + name + chr(34) + ",").ljust(width)} 0x{code:02x}, ALM_FMT_{fmt} }},')
    out[-1] = out[-1].rstrip(",")
    out.append("};\n")
    out.append("const int alm_num_opcodes = sizeof alm_opcodes / sizeof alm_opcodes[0];\n")
    out.append("/* The names of the registers, by their numbers.  */")
    out.extend(names("reg", regs[0]))
    out.extend(names("ctrl_reg", regs[1]))
    out.extend(names("dot_reg", regs[2]))
    return "\n".join(out).rstrip("\n") + "\n"


def main(argv):
    check = "--check" in argv
    args = [a for a in argv if a != "--check"]
    if len(args) > 1:
        fail("usage: gen-opc.py [--check] [asc.h]")
    source = Path(args[0]) if args else ASC_H

    try:
        text = source.read_text()
    except OSError as error:
        fail(f"Failed to read '{source}': {error.strerror}")

    counts, mnems, conds, fmts, rows, regs = parse(text)
    outputs = {HEADER: header(counts, mnems, conds, fmts), TABLE: table(rows, regs)}

    stale = 0
    for path, content in outputs.items():
        if check:
            if not path.exists() or path.read_text() != content:
                print(f"gen-opc.py: {path.relative_to(GDB)} differs from asc.h; run tools/gen-opc.py", file=sys.stderr)
                stale += 1
        else:
            path.write_text(content)
    if check and stale == 0:
        print(f"gen-opc.py: {len(rows)} instructions match asc.h")
    return 1 if stale else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
