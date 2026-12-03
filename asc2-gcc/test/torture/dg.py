#!/usr/bin/env python3
# Under the GNU General Public License v3 or later, as GCC is; see
# COPYING3.  SPDX-License-Identifier: GPL-3.0-or-later
"""
Reads what each program of gcc.c-torture/execute asks of its compiler and
its target, and prints the plan of the torture runner: for each program and
each level, the sources and flags of its run, or the reason it is skipped.

    dg.py COMPILER DIR

COMPILER is clang or gcc. DIR holds the programs. Its own programs carry
`dg-` lines, which are read as execute.exp of GCC reads them. Its
subdirectories ieee/ and builtins/, when they are there, hold programs that
may have a `.x` file each, a script of Tcl that ieee.exp and builtins.exp
run; this script runs the few commands those files use. A program of
builtins/ is linked with its `-lib.c` and with `lib/main.c`.

Each line of the plan is one of

    NAME LEVEL run FACTOR SOURCE... -- FLAG...
    NAME LEVEL skip REASON

where FACTOR multiplies the instruction limit of the run (`dg-timeout-factor`)
and REASON begins with one of the reasons of SKIPS. A directive, a target or
a command of Tcl that the script does not know stops it with an error, so
that no program is left out unseen.
"""

import fnmatch
import os
import re
import sys

LEVELS = ("-O0", "-O2")

# The name of Alm that GCC's config.sub gives, against which the tests
# match their target patterns
TRIPLET = "alm-unknown-elf"

# The reasons a program is skipped
HOSTED = "a hosted C library"
MATH = "the math library"
TARGET = "a target requirement the platform lacks"
EXTENSION = "a GNU extension clang lacks"
SKIPS = (HOSTED, MATH, TARGET, EXTENSION)

# The flags of each directory, as its .exp file gives them, which a .x
# file may change; -w comes before them, as execute.exp and c-torture.exp
# give it. ieee.exp adds -DSIGNAL_SUPPRESS where the target has no signals,
# as on Alm. builtins.exp also links with --allow-multiple-definition on an
# ELF target, as the runner always does.
FLAGS = {
    "": [],
    "ieee": ["-fno-inline", "-DSIGNAL_SUPPRESS"],
    "builtins": ["-fno-tree-dse", "-fno-tree-loop-distribute-patterns",
                 "-fno-tracer", "-fno-ipa-ra", "-fno-inline-functions"],
}

# Each effective target of GCC's testsuite that the programs name: whether
# Alm has it with clang and with GCC, and the reason to skip a program that
# needs it when it is missing. The C library of the runner has no files, no
# memory map, no signals and no C99 functions of `math.h`; there are no
# 128-bit integers, no decimal floating point and no code independent of
# its position. Clang has no nested functions, so no trampolines and no
# goto out of one, and no `__builtin_apply`; GCC's port of Alm has no
# trampolines yet. GCC's testers run the expensive tests on request only;
# the runner runs them all.
TARGETS = {
    "alias": (True, True, TARGET),
    "c99_runtime": (False, False, HOSTED),
    "coldfire_fpu": (False, False, TARGET),
    "dfp": (False, False, TARGET),
    "dfprt": (False, False, TARGET),
    "double64": (True, True, TARGET),
    "double64plus": (True, True, TARGET),
    "fileio": (False, False, HOSTED),
    "fpic": (False, False, TARGET),
    "freestanding": (False, False, HOSTED),
    "hard_float": (False, False, TARGET),
    "ia32": (False, False, TARGET),
    "indirect_calls": (True, True, TARGET),
    "indirect_jumps": (True, True, TARGET),
    "int128": (False, False, TARGET),
    "int32": (True, True, TARGET),
    "int32plus": (True, True, TARGET),
    "label_values": (True, True, TARGET),
    "longlong64": (True, True, TARGET),
    "mmap": (False, False, HOSTED),
    "newlib_nano_io": (False, False, HOSTED),
    "nonlocal_goto": (False, True, TARGET),
    "nvptx_softstack": (False, False, TARGET),
    "return_address": (True, True, TARGET),
    "run_expensive_tests": (True, True, TARGET),
    "signal": (False, False, HOSTED),
    "size20plus": (True, True, TARGET),
    "stdint_types": (True, True, TARGET),
    "ti_c67x": (False, False, TARGET),
    "trampolines": (False, False, TARGET),
    "untyped_assembly": (False, True, TARGET),
    "unwrapped": (True, True, TARGET),
    "vxworks_kernel": (False, False, TARGET),
    "weak": (True, True, TARGET),
}

# Of the targets above, the extensions of GNU C that clang has none of
GNU = ("nonlocal_goto", "trampolines", "untyped_assembly")

# The programs that check what printf makes of floating point, which
# printf of libc.c of the hunt does not format
PRINTF_FLOAT = ("920501-8", "930513-1", "ieee/920810-1")

# The stack that a program has at least: hunt.ld of asc2-llvm puts the
# program at the bottom of the 8 MB of RAM and the stack at its top.
STACK = 0x400000

# Options of GCC's own passes that clang does not take; they only steer
# GCC's optimizer, so the plan for clang leaves them out.
GCC_ONLY = (
    "-fno-dce", "-fno-early-inlining", "-fno-ipa-ra", "-fno-ira-share-spill-slots",
    "-fno-tree-bit-ccp", "-fno-tree-ccp", "-fno-tree-coalesce-vars",
    "-fno-tree-dominator-opts", "-fno-tree-dse",
    "-fno-tree-loop-distribute-patterns", "-foptimize-strlen",
    "-ftree-loop-distribution",
)

# GCC takes every program of the suite with the program's options. Clang
# makes errors of some diagnostics that GCC gives as warnings, or as errors
# that -fpermissive takes back: it checks a call against a function defined
# in the old way, refuses a `return` without a value in a function of a
# value in every dialect, and refuses a chained comparison. Clang has no
# -fpermissive; every program it builds gets these instead.
LENIENT = (
    "-Wno-error=implicit-int", "-Wno-error=implicit-function-declaration",
    "-Wno-error=int-conversion", "-Wno-error=incompatible-pointer-types",
    "-Wno-error=return-mismatch", "-Wno-error=parentheses",
)


class Invalid(Exception):
    pass


class Skip(Exception):
    pass


# Effective Targets and Selectors

class Target:
    """The answers for one compiler; `missing` is the last target found missing."""

    def __init__(self, compiler):
        self.compiler = compiler
        self.missing = None

    def has(self, name):
        if name not in TARGETS:
            raise Invalid(f"Invalid effective target '{name}'")
        clang, gcc, _ = TARGETS[name]
        found = clang if self.compiler == "clang" else gcc
        if not found:
            self.missing = name
        return found

    def reason(self, name):
        if self.compiler == "clang" and name in GNU:
            return f"{EXTENSION}: {name}"
        return f"{TARGETS[name][2]}: {name}"

    def matches(self, word):
        """A target pattern such as `avr-*-*`, or an effective target."""
        if "-" in word:
            return fnmatch.fnmatchcase(TRIPLET, word.replace("\\", ""))
        return self.has(word)

    def selector(self, text):
        """Whether a selector of dg-, such as `{ target { ! int16 } }`, holds."""
        items = words(text)
        if items and items[0] == "target":
            items = items[1:]
        found, rest = self.either(items)
        if rest:
            raise Invalid(f"Invalid selector '{text}'")
        return found

    # A selector is a list of terms joined by `&&` and `||`; terms side by
    # side mean any of them.
    def either(self, items):
        found, items = self.both(items)
        while items:
            if items[0] == "||":
                items = items[1:]
            other, items = self.both(items)
            found = found or other
        return found, items

    def both(self, items):
        found, items = self.term(items)
        while items and items[0] == "&&":
            other, items = self.term(items[1:])
            found = found and other
        return found, items

    def term(self, items):
        if not items:
            raise Invalid("Invalid selector: a term is missing")
        if items[0] == "!":
            found, rest = self.term(items[1:])
            return not found, rest
        if " " in items[0].strip():
            return self.selector(items[0]), items[1:]
        return self.matches(items[0].strip()), items[1:]


# Tcl

def tokens(text):
    """The words of Tcl text, with None at the end of each command."""
    found = []
    i = 0
    start = True
    while i < len(text):
        c = text[i]
        if c in "\n;":
            found.append(None)
            start = True
            i += 1
        elif c.isspace():
            i += 1
        elif c == "#" and start:
            while i < len(text) and text[i] != "\n":
                i += 1
        elif c == "{":
            j = close(text, i, "{", "}")
            found.append(text[i + 1:j])
            i = j + 1
            start = False
        elif c == '"':
            j = i + 1
            while j < len(text) and text[j] != '"':
                j += 2 if text[j] == "\\" else 1
            if j >= len(text):
                raise Invalid("Invalid Tcl: an open quote")
            found.append(text[i + 1:j])
            i = j + 1
            start = False
        else:
            j = i
            while j < len(text) and not text[j].isspace() and text[j] != ";":
                j = close(text, j, "[", "]") + 1 if text[j] == "[" else j + 1
            found.append(text[i:j])
            i = j
            start = False
    found.append(None)
    return found


def close(text, i, opening, closing):
    """The index of the bracket that closes the one at i."""
    depth = 0
    while i < len(text):
        if text[i] == "\\":
            i += 2
            continue
        if text[i] == opening:
            depth += 1
        elif text[i] == closing:
            depth -= 1
            if depth == 0:
                return i
        i += 1
    raise Invalid(f"Invalid Tcl: an open '{opening}'")


def words(text):
    return [word for word in tokens(text) if word is not None]


def commands(text):
    """The commands of a Tcl script, each a list of its words."""
    found = []
    command = []
    for word in tokens(text):
        if word is None:
            if command:
                found.append(command)
            command = []
        else:
            command.append(word)
    return found


EXPR = re.compile(r"\s*(\[(?:\\.|[^\]\\])*\]|&&|\|\||!|\(|\))")


def condition(text, target):
    """Evaluates the condition of an `if` of a .x file, lazily."""
    items = []
    text = text.strip()
    while text:
        match = EXPR.match(text)
        if not match:
            raise Invalid(f"Invalid condition '{text}'")
        items.append(match.group(1))
        text = text[match.end():].strip()
    found, rest = expr_or(items, target, True)
    if rest:
        raise Invalid(f"Invalid condition: '{' '.join(rest)}'")
    return found


# Each step returns the value and the items left; with `run` false it only
# skips a part that the value is already known without.
def expr_or(items, target, run):
    found, items = expr_and(items, target, run)
    while items and items[0] == "||":
        other, items = expr_and(items[1:], target, run and not found)
        found = found or other
    return found, items


def expr_and(items, target, run):
    found, items = expr_not(items, target, run)
    while items and items[0] == "&&":
        other, items = expr_not(items[1:], target, run and found)
        found = found and other
    return found, items


def expr_not(items, target, run):
    if not items:
        raise Invalid("Invalid condition: a term is missing")
    if items[0] == "!":
        found, rest = expr_not(items[1:], target, run)
        return not found, rest
    if items[0] == "(":
        found, rest = expr_or(items[1:], target, run)
        if not rest or rest[0] != ")":
            raise Invalid("Invalid condition: an open '('")
        return found, rest[1:]
    if not items[0].startswith("["):
        raise Invalid(f"Invalid condition: '{items[0]}'")
    return call(items[0][1:-1], target) if run else False, items[1:]


def call(text, target):
    command = words(text)
    if command[0] == "istarget" and len(command) == 2:
        return target.matches(command[1])
    if command[0].startswith("check_effective_target_") and len(command) == 1:
        return target.has(command[0][len("check_effective_target_"):])
    raise Invalid(f"Invalid command '{text}'")


def script(text, target, flags):
    """Runs a .x file, or the body of one of its `if`s; returns its result."""
    for command in commands(text):
        name = command[0]
        if name in ("load_lib", "global"):
            continue
        if name == "return":
            return int(command[1]) if len(command) > 1 else 0
        if name == "lappend" and command[1] == "additional_flags":
            for word in command[2:]:
                flags.extend(word.split())
        elif name == "set" and command[1] == "additional_flags":
            flags[:] = command[2].split()
        elif name == "set" and command[1] in ("torture_eval_before_compile",
                                               "torture_eval_before_execute"):
            # these look at options of -flto and -Og, which the runner
            # does not give, or are only set for other targets
            continue
        elif name == "if":
            if len(command) not in (3, 5) or (len(command) == 5 and command[3] != "else"):
                raise Invalid(f"Invalid if '{' '.join(command)}'")
            if condition(command[1], target):
                result = script(command[2], target, flags)
            elif len(command) == 5:
                result = script(command[4], target, flags)
            else:
                result = None
            if result is not None:
                return result
        else:
            raise Invalid(f"Invalid command '{' '.join(command)}'")
    return None


# The Directives of dg-

def directives(path):
    """The dg- directives of a program, each a list of its words."""
    found = []
    with open(path, encoding="latin-1") as file:
        text = file.read()
    for match in re.finditer(r"\{\s*dg-", text):
        end = close(text, match.start(), "{", "}")
        found.append(words(text[match.start() + 1:end]))
    return found


def options(item, target):
    """The options of a dg-options; the second item is its selector."""
    if len(item) > 2 and not target.selector(item[2]):
        return []
    return " ".join(words(item[1])).split()


def matched(patterns, flags, default):
    """Whether one of the options patterns of dg-skip-if matches the flags."""
    patterns = words(patterns) if patterns is not None else [default]
    joined = " " + " ".join(flags) + " "
    for pattern in patterns:
        if pattern == "*" or (pattern and fnmatch.fnmatchcase(joined, f"*{pattern}*")):
            return True
    return False


def dg(path, target, level, flags):
    """Applies the directives of a program at a level; returns its factor."""
    factor = 1
    found = list(flags)
    for item in directives(path):
        name = item[0]
        target.missing = None
        if name == "dg-do":
            if item[1] != "run":
                raise Invalid(f"Invalid dg-do '{item[1]}'")
            if len(item) > 2 and not target.selector(item[2]):
                raise Skip(target.reason(target.missing) if target.missing else TARGET)
        elif name in ("dg-options", "dg-additional-options"):
            found += options(item, target)
        elif name == "dg-add-options":
            # ieee and stack_size add no option on a target with neither
            # floating point hardware nor a limit of the stack
            if item[1] not in ("ieee", "stack_size"):
                raise Invalid(f"Invalid dg-add-options '{item[1]}'")
        elif name == "dg-require-effective-target":
            if not target.has(item[1]):
                raise Skip(target.reason(item[1]))
        elif name == "dg-require-alias":
            if not target.has("alias"):
                raise Skip(target.reason("alias"))
        elif name == "dg-require-weak":
            if not target.has("weak"):
                raise Skip(target.reason("weak"))
        elif name == "dg-require-stack-size":
            size = item[1]
            if not re.fullmatch(r"[0-9a-fx*+ ]+", size):
                raise Invalid(f"Invalid stack size '{size}'")
            if eval(size, {"__builtins__": {}}) > STACK:
                raise Skip(f"{TARGET}: a stack of {size} bytes")
        elif name == "dg-skip-if":
            selected = target.selector(item[2])
            includes = item[3] if len(item) > 3 else None
            excludes = item[4] if len(item) > 4 else None
            if selected and matched(includes, found + [level], "*") and \
                    not matched(excludes, found + [level], ""):
                message = item[1].replace("'", "")
                raise Skip(f"{TARGET}: dg-skip-if {message}" if message else
                           f"{TARGET}: dg-skip-if")
        elif name in ("dg-xfail-if", "dg-xfail-run-if"):
            if target.selector(item[2]):
                raise Invalid(f"Invalid {name}: a failure expected on Alm")
        elif name == "dg-timeout-factor":
            factor = int(item[1])
        elif name == "dg-prune-output":
            continue
        else:
            raise Invalid(f"Invalid directive '{name}'")
    flags[:] = found
    return factor


# The Plan

def programs(top):
    """The programs of the directory and of ieee/ and builtins/ in it."""
    found = []
    for sub in ("", "ieee", "builtins"):
        directory = os.path.join(top, sub)
        if not os.path.isdir(directory):
            continue
        for name in sorted(os.listdir(directory)):
            if name.endswith(".c") and not name.endswith("-lib.c"):
                found.append((sub, name[:-2]))
    return found


def plan(compiler, top, sub, name):
    """The lines of the plan of one program."""
    target = Target(compiler)
    path = os.path.join(top, sub, name + ".c")
    sources = [path]
    if sub == "builtins":
        sources += [os.path.join(top, sub, name + "-lib.c"),
                    os.path.join(top, sub, "lib", "main.c")]
    shown = os.path.join(sub, name)
    lines = []
    for level in LEVELS:
        flags = list(FLAGS[sub])
        target.missing = None
        try:
            if shown in PRINTF_FLOAT:
                raise Skip(f"{HOSTED}: printf of floating point")
            if sub:
                x = os.path.join(top, sub, name + ".x")
                if os.path.exists(x):
                    with open(x, encoding="latin-1") as file:
                        if script(file.read(), target, flags) == 1:
                            missing = target.missing
                            raise Skip(target.reason(missing) if missing else
                                       f"{TARGET}: the .x file")
                factor = 1
            else:
                factor = dg(path, target, level, flags)
        except Skip as skip:
            lines.append(f"{shown} {level} skip {skip}")
            continue
        flags = ["-w"] + flags
        if compiler == "clang":
            flags = list(LENIENT) + [flag for flag in flags
                                     if flag not in GCC_ONLY and flag != "-fpermissive"]
        for flag in flags:
            if re.search(r"[\"'\\]", flag):
                raise Invalid(f"Invalid flag '{flag}'")
        lines.append(f"{shown} {level} run {factor} {' '.join(sources)} -- {' '.join(flags)}")
    return lines


def main():
    if len(sys.argv) != 3 or sys.argv[1] not in ("clang", "gcc"):
        sys.exit("Usage: dg.py clang|gcc DIR")
    compiler, top = sys.argv[1], sys.argv[2]
    for sub, name in programs(top):
        try:
            lines = plan(compiler, top, sub, name)
        except Invalid as error:
            sys.exit(f"dg.py: {error} in {os.path.join(top, sub, name)}")
        for line in lines:
            print(line)


if __name__ == "__main__":
    main()
