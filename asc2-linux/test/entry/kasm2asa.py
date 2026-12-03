# kasm2asa.py: turn an assembly file of the kernel, after the C preprocessor,
# into the syntax of `asa`.
#
# Usage: python3 -I kasm2asa.py < preprocessed.s > asa.s
#
# The kernel's files are written in the syntax of `asa` with four things on
# top that clang's assembler has and `asa` does not: `.macro` with arguments,
# several statements in one line with semicolons between them, tabs, and a
# number written as an expression in parentheses, such as `(0x10 | 0x01)`.
# The script expands the macros, puts every statement on its own line,
# writes the value of every such expression in its place and indents the
# statement as `asa` files are.

import re
import sys


def statements(text):
    for line in text.splitlines():
        for part in line.split(';'):
            part = ' '.join(part.split())
            if part:
                yield part


NUMBER = r'(?:0x[0-9a-fA-F]+|[0-9]+)'
EXPRESSION = re.compile(r'\(\s*%s(?:\s*[|&+-]\s*%s)*\s*\)' % (NUMBER, NUMBER))


def evaluate(line):
    return EXPRESSION.sub(lambda found: hex(eval(found.group(0))), line)


def expand(lines, macros, out):
    lines = iter(lines)
    for line in lines:
        words = line.split()
        if words[0] == '.macro':
            body = []
            for inner in lines:
                if inner == '.endm':
                    break
                body.append(inner)
            macros[words[1]] = (words[2:], body)
        elif words[0] in macros:
            params, body = macros[words[0]]
            args = words[1:]
            if len(args) != len(params):
                sys.exit("Invalid use of the macro '%s': '%s'" % (words[0], line))
            called = []
            for inner in body:
                for param, arg in zip(params, args):
                    inner = re.sub(r'\\' + param + r'\b', arg, inner)
                called.append(inner)
            expand(called, macros, out)
        else:
            out.append(line)


def main():
    out = []
    expand(list(statements(sys.stdin.read())), {}, out)
    for line in out:
        line = evaluate(line)
        if line.endswith(':') or line.startswith('.global') or line.startswith('.section'):
            print(line)
        else:
            print('    ' + line)


main()
