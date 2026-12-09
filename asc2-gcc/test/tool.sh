#!/bin/sh
# Under the GNU General Public License v3 or later, as GCC is; see
# COPYING3.  SPDX-License-Identifier: GPL-3.0-or-later
#
# Checks `alm-elf-tool.c`, the program behind the six tools that GCC calls,
# with stand-ins for the programs of LLVM that print their arguments: the
# options of GNU as that become clang's, the option that is refused, `-Wf`
# of objdump, the tools that pass their arguments as they are, an argument
# with a space, the exit status of the program of LLVM, and the folder of
# LLVM found when the tool is started through a link and by its bare name.
#
#     sh test/tool.sh
#
# The script needs a C compiler and nothing built.

cd "$(dirname "$0")/.." || exit 1

fail()
{
    echo "FAILED: tool ($1)"
    exit 1
}

# The scratch of this run, a directory of its own under build/tmp, which
# the script removes on every exit. A signal while mktemp runs is held
# until the shell has the path to remove.
mkdir -p build/tmp || exit 1
TMP=
held=
trap '[ -z "$TMP" ] || rm -rf "$TMP"' EXIT
trap 'held=1' HUP INT TERM
TMP=$(trap '' HUP INT TERM; mktemp -d "$(pwd)/build/tmp/tool.XXXXXX") || exit 1
trap 'exit 1' HUP INT TERM
[ -z "$held" ] || exit 1

# The tools as an installed GCC has them, and LLVM's folder beside GCC's
TOOLS=$TMP/gcc/alm-elf/bin
mkdir -p $TOOLS $TMP/llvm $TMP/work || exit 1
${CC:-gcc} -std=c11 -Wall -Wextra -Werror -DLLVM_BIN='"../../../llvm"' -o $TOOLS/as alm-elf-tool.c || fail compile
for name in ld ar ranlib nm objdump; do
    ln -s as $TOOLS/$name || fail "link $name"
done

# Each stand-in prints its name and its arguments, one in brackets on a
# line, and ends with a status of its own
for name in clang ld.lld llvm-ar llvm-ranlib llvm-nm llvm-objdump; do
    printf '#!/bin/sh\necho %s\nfor a in "$@"; do echo "[$a]"; done\nexit 7\n' $name > $TMP/llvm/$name
    chmod +x $TMP/llvm/$name
done

# expect WHAT STATUS LINES COMMAND...: the command must end with STATUS and
# print LINES, which are given with a space for each end of line
expect()
{
    what=$1
    status=$2
    lines=$3
    shift 3
    got=$("$@" 2>&1)
    [ $? -eq "$status" ] || fail "$what: status"
    [ "$(echo "$got" | tr '\n' ' ')" = "$lines " ] || fail "$what: $got"
}

cd $TMP/work || exit 1
expect "as" 7 "clang [--target=alm] [-c] [-x] [assembler] [-o] [out.o] [-I] [a dir] [-Idir] [-g] [-gdwarf-5] [-w] [-w] [two words.s]" \
    $TOOLS/as -o out.o -I "a dir" -Idir -g --gdwarf-5 -W --no-warn -v -Qy -Qn "two words.s"
expect "as of the standard input" 7 "clang [--target=alm] [-c] [-x] [assembler] [-o] [a.out] [-]" $TOOLS/as
expect "as --version" 7 "clang [--version]" $TOOLS/as --version
expect "as with an option that is not GNU's" 1 "alm-elf-as: Invalid option '--bad'" $TOOLS/as --bad in.s
expect "as with -o and no name" 1 "alm-elf-as: Invalid option '-o'" $TOOLS/as -o
expect "objdump" 7 "llvm-objdump [--dwarf=frames] [-d] [a b.o]" $TOOLS/objdump -Wf -d "a b.o"
expect "ld" 7 "ld.lld [-T] [a script.ld] [-o] [a.elf]" $TOOLS/ld -T "a script.ld" -o a.elf
expect "ar" 7 "llvm-ar [rcs] [lib.a] [a.o]" $TOOLS/ar rcs lib.a a.o
expect "ranlib" 7 "llvm-ranlib [lib.a]" $TOOLS/ranlib lib.a
expect "nm" 7 "llvm-nm [-n] [a.o]" $TOOLS/nm -n a.o

# Through a link with the prefix of the target, and by the bare name
ln -s $TOOLS/as alm-elf-as || fail "link alm-elf-as"
expect "a link" 7 "clang [--target=alm] [-c] [-x] [assembler] [-o] [a.out] [in.s]" ./alm-elf-as in.s
expect "the bare name" 7 "llvm-nm [a.o]" env PATH="$TOOLS:$PATH" nm a.o

echo "passed: tool"
