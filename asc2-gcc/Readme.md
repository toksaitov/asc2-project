Alm in GCC
==========

This directory contains the Alm target of GCC: the files that add Alm to the GNU C compiler as the cross compiler `alm-elf-gcc`. Alm is the instruction set of the Almurut II SoC, the chip of ASC2, the AUCA Simple Computer 2. With this target GCC 16.2.0 compiles C for Alm with the calling convention of clang, so the objects of the two compilers call each other and `ld.lld` links them together. It builds Rach2, xv6 and Linux, and passes 1781 of the 1820 programs of GCC's torture suite at `-O2` and fails none; the other 39 need a hosted C library, the math library, trampolines for nested functions, 128-bit integers, decimal floating point or an x86 computer. The overview of the whole platform is in [../Readme.md](../Readme.md).

GCC is 110 MB of compressed sources, so the directory holds only what is ours, and the build takes the rest from the release of GCC. The two directories [gcc/](gcc/) and [libgcc/](libgcc/) repeat the layout of GCC's own tree: a file there has the path that it has in GCC.

* [Makefile](Makefile): downloads GCC 16.2.0, checks it, unpacks it, adds the files below and builds the compiler into `build/`.
* [alm-gcc.patch](alm-gcc.patch): the changes to the files of GCC that all of its targets share: `config.sub`, `gcc/config.gcc` and `libgcc/config.host`; in `gcc/configure` and `gcc/configure.ac` the addition of Alm to the targets whose assembler is checked for `.debug_line`; in `gcc/function.cc` the copy of a parameter that asks for more alignment than its slot has, described under What Works; and in `gcc/lra.cc` a fix to the register allocator, which removed a move of several words as useless and left behind the clobber that begins it.
* [gcc/config/alm/](gcc/config/alm/): the target: its registers, its frame and its calls in [alm.h](gcc/config/alm/alm.h) and [alm.cc](gcc/config/alm/alm.cc), its instructions in [alm.md](gcc/config/alm/alm.md), and the driver of `alm-elf` in [alm-elf.h](gcc/config/alm/alm-elf.h).
* [libgcc/config/alm/](libgcc/config/alm/): the part of GCC's runtime library that is Alm's own.
* [alm-elf-tool.c](alm-elf-tool.c): the assembler, the linker, the archiver and the object dumper that GCC calls, one program under the names of the GNU tools.
* [test/](test/): the tests of the target, each a script that prints a line for each check.

## Building

```bash
make -C ../asc2-llvm
make
```

The build needs Make, a C and C++ compiler, `curl`, `tar` with xz, `patch`, and `shasum` or `sha256sum`. It uses ccache when the computer has it.

* GCC writes assembly, and the assembler, the linker and the archiver of Alm are those of [../asc2-llvm/](../asc2-llvm/), which is built first. [alm-elf-tool.c](alm-elf-tool.c) gives its programs the names that GCC calls. The build compiles it into `build/install/alm-elf/bin/`, where an installed GCC looks for its tools, as `as`, with links to it named `ld`, `ar`, `ranlib`, `nm` and `objdump`. Started as `as`, it runs the assembler of `clang` with the options of GNU `as` that GCC passes and refuses any other; as `ld` it runs `ld.lld`; as `ar`, `ranlib` and `nm` it runs `llvm-ar`, `llvm-ranlib` and `llvm-nm`; as `objdump` it runs `llvm-objdump`, with `-Wf` as `--dwarf=frames`, for the checks of the assembler in `configure`. It finds `../asc2-llvm/build/bin/` from the place of its own file, so the two directories stay side by side, and GCC finds it from its own place, so `build/install/` keeps no path of the build.
* The archive `gcc-16.2.0.tar.xz` comes from `ftp.gnu.org`, or through `ftpmirror.gnu.org` when that gives nothing, 110 MB, into `build/dist/`. It is downloaded under a name of its own and takes the name of the archive only when its SHA-256 is right.
* The archive is checked again, unpacked beside `build/gcc-16.2.0/` and patched with [alm-gcc.patch](alm-gcc.patch), and only then replaces the old tree, so a bad archive or patch leaves the old tree as it was.
* [gcc/config/alm/](gcc/config/alm/) and [libgcc/config/alm/](libgcc/config/alm/) are copied into the unpacked tree. This step runs on every `make` that a changed file of the target makes necessary, so the change reaches the build. A file of the target is changed here, never in `build/`.
* `configure` runs in an empty `build/obj/` and is given each of the six tools by its path, again whenever the tree, the [Makefile](Makefile) or [alm-elf-tool.c](alm-elf-tool.c) changes, for the target `alm-elf` and the language C alone, with no C library and no headers of one: a program brings its own, as the tests in [../asc2-tests/](../asc2-tests/) do. Make compiles it with 4 jobs; `make JOBS=8` changes the number.
* Make then builds libgcc with the new compiler, all of it each time, since its objects do not depend on the compiler that made them.
* `make install` puts the compiler and libgcc into `build/install/`; `make` does both.

To build the six helpers alone, use `make helpers`. A different `PREFIX` changes their directory and the relative path to LLVM. The installed SDK supplies their public names, including `alm-elf-as` and `alm-elf-ld`, in its `bin` directory.

The compiler is `build/install/bin/alm-elf-gcc`, and its compiler proper is `cc1` under `build/install/libexec/gcc/alm-elf/16.2.0/`. libgcc is `libgcc.a` under `build/install/lib/gcc/alm-elf/16.2.0/`, which `alm-elf-gcc -print-libgcc-file-name` names.

In a source build, `alm-elf-gcc` links through `ld.lld` and adds libgcc after the objects of the program. It adds no start file: a program names its own on the command line, with its linker script, as the C suite does with its `start.o` and [firmware.ld](../asc2-llvm/test/link/firmware.ld). A link with `-nostdlib` names the archive itself, as `make gcc-suite` in [../asc2-tests/](../asc2-tests/) does.

libgcc has division, the 64-bit helpers, `float` and `double` through soft-fp, the functions that count bits, and `memcpy`, `memmove`, `memset` and `memcmp`, which GCC calls for the copy of a structure. Division, the 64-bit helpers and the four functions of memory are the files of the runtime library of clang, from [../asc2-llvm/lib/](../asc2-llvm/lib/), so that the two compilers give the same results where C leaves them open; [libgcc/config/alm/t-alm](libgcc/config/alm/t-alm) tells which. libgcc is compiled with `-mlong-calls`, so that its members call each other wherever a link places them, and without exceptions, so that the call frame information of each member is in `.debug_frame`. The compiler has no exceptions, so libgcc has no unwinder and the build makes no `crtbegin.o` and `crtend.o`. libgcc has no atomics either: a program that needs them links its own, or Clang's runtime.

The first build compiles about 1500 files: 5 minutes with 4 jobs on a computer with 32 threads that shared them with other work. With the object files in ccache, the same build takes 40 seconds. `make DIST=directory`, or `DIST` in the environment, takes the archive from a directory that holds it already, and ccache keeps its cache where `CCACHE_DIR` says, so several clones on one computer can share both. `make clean` removes `build/` but the archive in `build/dist/`.

## Testing

```bash
make
make -C test
```

`make -C test` runs [test/Makefile](test/Makefile): the check of the notices of license, then [test/tool.sh](test/tool.sh), [test/smoke.sh](test/smoke.sh), [test/as.sh](test/as.sh), [test/md/run.sh](test/md/run.sh), [test/abi/run.sh](test/abi/run.sh), [test/libgcc.sh](test/libgcc.sh), [test/joint/run.sh](test/joint/run.sh) and [test/cfi.sh](test/cfi.sh); `make -C test md` runs one. `make -C test finish` runs [test/finish/run.sh](test/finish/run.sh), which needs the debuggers, and `make -C test os` [test/os/run.sh](test/os/run.sh); `make -C test` runs neither. Each script keeps its scratch in a directory of its own under `build/tmp/`, which it removes when it exits, so two runs at a time do not meet. The check of the notices passes when each file of the target, of its build and of its tests names its license in its first lines, those of [libgcc/](libgcc/) with the runtime exception:

```text
passed: notices
```

[test/tool.sh](test/tool.sh) checks [alm-elf-tool.c](alm-elf-tool.c) with stand-ins for the programs of LLVM that print their arguments. It compiles the program as an installed GCC has it, and checks what each of the six names starts and with which arguments: the options of GNU `as` as clang takes them, an option that is refused, the standard input when no file is named, `-Wf` of `objdump`, an argument with a space, and the exit status of the program of LLVM. It then starts a tool through a link with the prefix `alm-elf-` and by its bare name from the `PATH`. The test needs a C compiler and nothing built.

```text
passed: tool
```

[test/smoke.sh](test/smoke.sh) compiles [test/smoke/f.c](test/smoke/f.c), a function that adds its two arguments, and [test/smoke/main.c](test/smoke/main.c), which calls it with 2 and 3, apart from each other with `alm-elf-gcc -O2`. `ld.lld` links them after the `start.o` of the C suite, assembled by `asa` from [../asc2-tests/c/start.s](../asc2-tests/c/start.s), with [../asc2-llvm/test/link/firmware.ld](../asc2-llvm/test/link/firmware.ld), and [../asc2-tools/elf2fw/](../asc2-tools/elf2fw/) makes the image. `asc_reftrace` runs it and must stop with `0x600d` in `r0`, which `start.o` puts there when `main` returns 0. The driver links the same objects again, with `-nostdlib`, and that image runs too. Then [test/smoke/divide.c](test/smoke/divide.c), whose division calls `__divsi3`, must fail to link under `-nostdlib` with that symbol undefined, so the driver adds no libgcc there, and must link with `-lgcc` named and run. Last, `-p` and `-pg` must each end the compiler with the error `profiling is not supported on Alm` and status 1, not with an internal error, since the platform has no profiler. The test needs `asa`, `asc_elf2fw` and `asc_reftrace`, which `make -C ../asc2-tests c-suite` builds.

```text
passed: smoke
```

[test/as.sh](test/as.sh) checks what GCC hands to the assembler of LLVM. It compiles [test/as/data.c](test/as/data.c) and checks that `alm-elf-gcc -v` calls the `as` of `build/install/alm-elf/bin/`, that the object has `.text`, `.data`, `.bss` and `.rodata`, that `.data` is aligned to 8 and the `long long` in it lies at 8 after an `int`, that globals named `sp`, `cr8`, `w2` and `x0`, one of each family of registers, are quoted, defined and referred to, that the address of a global is an `R_ALM_LO16` and an `R_ALM_HI16`, that the `nop` of inline assembly is in the code, and that the clobber `"cc"` of an `asm` statement is a clobber of `flags` in RTL. It assembles [test/as/plain.s](test/as/plain.s), through the preprocessor [test/as/macro.S](test/as/macro.S), and [test/as/include.s](test/as/include.s) as a file named `two words.s` that includes [test/as/body.s](test/as/body.s) from a directory named `inc dir`, given to `-I` apart and joined. With `-g` it checks `.loc` and `.cfi_startproc` in the assembly, and at `-O0` and `-O2` that `llvm-dwarfdump --verify` passes and that `.debug_line` and `.debug_info` name the file and the function `sum`, and that the rows of `.debug_frame` unwind the prologue: `lr` saved below the CFA, then the CFA kept by `fp`.

```text
passed: as
```

[test/md/run.sh](test/md/run.sh) checks each pattern of the machine description on the emulator. [test/md/f.c](test/md/f.c) has one small function for each pattern: constants, loads and stores of 8, 16 and 32 bits with their extensions, arithmetic, 64-bit arithmetic through `adc` and `sbb`, logic, shifts by a register and by a constant, zero included, multiplication, division through the helpers of clang's runtime, `popcnt`, signed and unsigned branches and `setcc` on every condition, a compare after arithmetic that clobbers the flags and one of values spilled across calls, a jump table, an indirect jump, direct and indirect calls, and a loop whose branches cross 132096 bytes. [test/md/main.c](test/md/main.c) calls them as [test/md/cases.h](test/md/cases.h) says and returns the number of the first call whose value differs from the one that [test/md/expect.c](test/md/expect.c) computes on the host. The test runs at `-O0` and at `-O2` and finds the instruction each pattern should give in the assembly of [f.c](test/md/f.c), scoped to the function. Where two patterns give the same instruction, it finds the pattern in the final RTL, from `-fdump-rtl-final`: the extending loads, the carry of `add` and the borrow of `sub`, the clobbers of the flags by the arithmetic before a compare, and each compare right before its jump or set. It checks that the compare of the spilled values follows a load from the frame, that the far branches take their long form, and that a run with one planted wrong value, at check 160, ends with status 1 and 160 in `r0`. The links take a helper such as `__divsi3` from `libclang_rt.builtins.a` of [../asc2-llvm](../asc2-llvm).

```text
passed: md
```

[test/abi/run.sh](test/abi/run.sh) checks that GCC calls as clang, TinyCC and `asa` do. [test/abi/gcc.c](test/abi/gcc.c), [test/abi/clang.c](test/abi/clang.c) and [test/abi/tcc.c](test/abi/tcc.c) each define the functions of [test/abi/callee.h](test/abi/callee.h) under a prefix of their own and call the others' with [test/abi/caller.h](test/abi/caller.h): many arguments, varargs, structures by value and as results, `long long` passed and returned, a `char` or a `short` returned extended to 32 bits, which each caller uses whole, and a structure of a `char` and an `int` of `__attribute__((aligned))` with no number, which each compiler aligns to 4, the alignment of the stack, as [../asc2-tcc/Readme.md](../asc2-tcc/Readme.md) says, so that the structure takes 8 bytes with the `int` at 4. [gcc.c](test/abi/gcc.c) and [clang.c](test/abi/clang.c) also define the functions of [test/abi/complex_callee.h](test/abi/complex_callee.h), which TinyCC lacks, and call each other's with [test/abi/complex_caller.h](test/abi/complex_caller.h): a `_Complex float` and a `_Complex double` between two `int` arguments, each returned through the hidden argument. [gcc.c](test/abi/gcc.c) adds a frame of 64 KB, `__builtin_return_address (0)` and globals named `fp`, `sp`, `lr` and `r0`, and [test/abi/asm.s](test/abi/asm.s) calls GCC's code and is called by it. `a_skewed` of [asm.s](test/abi/asm.s) calls a function of GCC and one of clang with `sp` at 4 and at 0 modulo 8, and each must find its locals of `_Alignas(8)` and `_Alignas(16)` at a multiple of 8 and of 16; it also calls `a_params_g` and `a_params_c` of [asm.s](test/abi/asm.s), which pass a `struct` that holds a `long long`, and a `long long`, in slots of 4 bytes to a function of GCC and one of clang, and each must find both at a multiple of 8, and their words whole. [asm.s](test/abi/asm.s) reads the low bits of the addresses, which a compiler would take from the alignment it believes. `ld.lld` links the objects with the runtime library of clang, at `-O0`, at `-O2` and at `-O2 -mlong-calls`, and `asc_reftrace` runs the image, in which `main` returns the number of the check that failed. `llvm-dwarfdump --verify` must find no error in GCC's object but one: LLVM wants a call site in its subprogram, where GCC on every target puts the call site of an inlined function in the inlined subroutine, as DWARF 5 allows. `.debug_frame` must hold an entry that starts at each function of [gcc.c](test/abi/gcc.c). The test needs, besides the tools of the smoke test, `make` in [../asc2-llvm/](../asc2-llvm/) and [../asc2-tcc/](../asc2-tcc/).

```text
passed: abi/-O0
passed: abi/-O2
passed: abi/-O2-mlong-calls
```

[test/libgcc.sh](test/libgcc.sh) checks libgcc against the runtime library of clang and against the computer that runs the tests, with three programs. [test/libgcc/integer.c](test/libgcc/integer.c) divides, multiplies, shifts and counts bits on 32-bit and 64-bit numbers with the operators and builtins of C, leaving out division by zero and the smallest number divided by -1, which C leaves undefined, and [../asc2-llvm/test/lib/float.c](../asc2-llvm/test/lib/float.c) computes on `float` and `double`; for these, clang and its runtime give the expected output. [../asc2-llvm/test/lib/integer.c](../asc2-llvm/test/lib/integer.c) calls the integer helpers and the functions of memory by their names, division by zero and the smallest number divided by -1 included. Both runtimes compile the same files for them, so its expected output is that of the program built for this computer with [../asc2-llvm/test/lib/integer_host.c](../asc2-llvm/test/lib/integer_host.c), which computes each result with the operators of C, and the run of clang must equal it too. GCC compiles each program at `-O0` and `-O2`, and each object is linked once by the driver, which adds libgcc by itself, and once by `ld.lld` with the archive named. Every output must equal the expected one. [test/libgcc/integer.c](test/libgcc/integer.c) is also built for the computer that runs the tests with `-fsanitize=undefined`, and must run to its end, so that it does nothing that C leaves undefined. This test and the two below need `make` in [../asc2-llvm/](../asc2-llvm/).

```text
passed: libgcc/integer (380 lines, 5 runs)
passed: libgcc/helpers (547 lines, 5 runs)
passed: libgcc/float (390 lines, 5 runs)
```

[test/joint/run.sh](test/joint/run.sh) links code of GCC and of clang into one image at `-O2` under `-mlong-calls`, with 144 KB of [test/joint/pad.s](test/joint/pad.s) between them, so that no call between the two, and none from GCC's code to libgcc, reaches by name. The member `_fixdfdi.o` of libgcc is taken out of the archive and placed before the padding, and the driver adds the rest of libgcc after it, so that `__fixdfdi` calls `__fixunsdfdi` and `__ltdf2` across the padding as well. The image must hold no thunk of `ld.lld`, and its `main` must return 0.

```text
passed: joint
```

[test/cfi.sh](test/cfi.sh) checks the call frame information. Every member of libgcc with code must hold it in `.debug_frame`, and none in `.eh_frame`. Then the script compiles the programs of the C suite of [../asc2-tests/](../asc2-tests/), and [large.c](../asc2-llvm/test/cfi/large.c) and [alloca.c](../asc2-llvm/test/cfi/alloca.c) of [../asc2-llvm/test/cfi/](../asc2-llvm/test/cfi/), at `-O0` and `-O2` with `-g`, links them with libgcc and runs them on the emulator. The image must equal the one built without `-g`, and [unwind.py](../asc2-llvm/test/cfi/unwind.py) of [../asc2-llvm/test/cfi/](../asc2-llvm/test/cfi/) must find, at every traced instruction of a function with call frame information, the frame and the saved registers where the information says. A traced instruction of a function of libgcc, whose names `llvm-nm` gives to `unwind.py --runtime`, must have call frame information, and the programs together must run some. The test also needs `ninja -C build llvm-dwarfdump` in [../asc2-llvm/](../asc2-llvm/), and runs `make gcc-c-suite` in [../asc2-tests/](../asc2-tests/). It prints a line for libgcc and one for each of the 20 programs and levels, then:

```text
cfi: 21 checks passed
```

[test/finish/run.sh](test/finish/run.sh) checks that the debuggers find a complex result where GCC puts it. [test/finish/finish.c](test/finish/finish.c) returns a `_Complex float` and a `_Complex double`; GCC and clang each build it with `-g` at `-O0` and at `-O2`, and each image runs under `asc_gdb`, the debug server of the emulator, once with `alm-elf-gdb` of [../asc2-gdb/](../asc2-gdb/) and [test/finish/finish.gdb](test/finish/finish.gdb), and once with `lldb` of [../asc2-llvm/](../asc2-llvm/) and [test/finish/finish.lldb](test/finish/finish.lldb); it needs `make` in [../asc2-gdb/](../asc2-gdb/) and `make lldb` in [../asc2-llvm/](../asc2-llvm/), besides the tools of the smoke test. The lines in which `finish` prints the two results, `-2.5 + 1.5i` and `-4.75 + 3.25i`, and `0x600d` in `r0` at the end must be those the script expects:

```text
passed: finish/gcc-O0 with gdb
passed: finish/gcc-O0 with lldb
passed: finish/gcc-O2 with gdb
passed: finish/gcc-O2 with lldb
passed: finish/clang-O0 with gdb
passed: finish/clang-O0 with lldb
passed: finish/clang-O2 with gdb
passed: finish/clang-O2 with lldb
```

The torture tests of GCC and the random programs of csmith run with a compiler that `CC` names: `clang` is `clang --target=alm` of [../asc2-llvm/](../asc2-llvm/) with the runtime library of clang, `gcc` is `alm-elf-gcc` with libgcc. A runner whose compiler or runtime library is not built says so and stops; it takes no other in its place.

```bash
CC=gcc sh test/torture/run.sh
CC=gcc sh test/csmith/run.sh
CC=clang sh test/csmith/run.sh
```

[test/torture/run.sh](test/torture/run.sh) runs every program of `gcc.c-torture/execute` of GCC 16.2.0, with its subdirectories `ieee/` and `builtins/`, from the tree that `make` unpacks into `build/gcc-16.2.0/`. [test/torture/dg.py](test/torture/dg.py) reads the `dg-` lines and the `.x` file of each program as the `.exp` files of GCC do, with a table of the effective targets that Alm has with each compiler, and plans each run at `-O0` and at `-O2`: its flags, or the reason it is skipped. A directive, an effective target or a command of Tcl that it does not know stops the runner. Each program is linked by `ld.lld` with [hunt.ld](../asc2-llvm/test/hunt/hunt.ld) of [../asc2-llvm/test/hunt/](../asc2-llvm/test/hunt/): [test/torture/start.s](test/torture/start.s), which passes the result of `main` to `exit`; the program; [test/torture/lib.c](test/torture/lib.c), a small `abort` and `exit`; [libc.c](../asc2-llvm/test/hunt/libc.c) of the hunt for the rest of the C library; the console of the C suite; and the runtime library. `asc_reftrace_8m` runs it for at most 10^9 instructions, times the program's `dg-timeout-factor`. `exit(0)` and a return of 0 from `main` pass; a failure of the compiler or the link, `abort`, any other status, a fault and no end fail. A link that fails for undefined symbols alone names them, each whole. A run that ends in `abort` names the check that failed, since most programs call `abort` from several: `abort after FILE:LINE` gives the line of the last conditional jump before `abort`, and `abort at FILE:LINE`, when no check ran since `main` began, the line the run came to it from. The runner reads them from the last 4096 instructions of the run, which `asc_reftrace_8m -l` writes into the file `last`, and from a build of the program with `-g` whose image must be the run's own.

A run is skipped for a reason of a named list: a hosted C library, the math library, a target requirement the platform lacks, or a GNU extension that clang lacks. The first two cover the requirements of `dg-` such as `fileio`, the programs that check printf of floating point, and the headers and functions of [test/torture/hosted.list](test/torture/hosted.list) when a run fails for them alone. The last covers nested functions, `__builtin_apply`, the builtins of GCC that clang does not know, and the messages of `EXTENSIONS` in the runner. Clang compiles a program as C17, and as C23 when that fails, since GCC 16 takes both the old definitions of functions and C23 by default. Before the torture tests the runner checks itself with the programs of [test/torture/planted/](test/torture/planted/): a compiler failure, a link that misses `link_error` and `link_error.1`, a link that misses a builtin and a function, an `abort` from the second of two checks, an `abort` on the second return from `__builtin_setjmp` and one on the first return from a second after a longjmp to the first, and a wrong result must fail as the runner expects, and `exit(0)` must pass. Then the programs of [test/torture/fixed/](test/torture/fixed/), each reduced from a failure of GCC that the runs found, must pass at both levels. It prints every run that does not pass, from its log, then the counts:

```text
torture/gcc fixed/: 4 passed of 4 runs
torture/gcc at -O0: 1780 passed, 0 FAILED, 40 skipped, of 1820 programs
torture/gcc at -O2: 1781 passed, 0 FAILED, 39 skipped, of 1820 programs
```

With clang, 38 runs fail as clang fails them on every target, for behaviour of clang and not of its port to Alm: [test/torture/clang.list](test/torture/clang.list) names each with its outcome, an `abort` with its check, and the cause. The runner prints such a run as `expected:` and counts it apart, and a run of the list that ends otherwise fails the runner:

```text
torture/clang at -O0: 1701 passed, 0 FAILED, 12 failed as expected, 107 skipped, of 1820 programs
torture/clang at -O2: 1690 passed, 0 FAILED, 26 failed as expected, 104 skipped, of 1820 programs
```

Each start of the runner has a scratch directory of its own, `build/tmp/torture/CC.XXXXXX`, which it gives to its runs, so two runners at once never remove each other's files. The directory is removed when the runner passes; when a run fails, it stays with the logs and the files of the runs that did not pass, and the runner names it. `JOBS` (2) runs go at once; the whole set takes about three minutes with 4.

[test/csmith/run.sh](test/csmith/run.sh) runs csmith's seeds FIRST to LAST, 1 to 1200 by default, through [test/hunt/hunt.sh](../asc2-llvm/test/hunt/hunt.sh) of [../asc2-llvm/](../asc2-llvm/), which builds each program for Alm at `-O0` and at `-O2` and compares its output with that of the host's build. The script gives the hunt the toolchain as `HUNT_CC` and `HUNT_RT` and its scratch folder `build/tmp/csmith/CC/` as `HUNT_OUT`; the flags of the hunt stay as they are. First it plants a fault in the compiler with [test/csmith/plant.sh](test/csmith/plant.sh) for seed 1: a compiler failure, an `abort` and a wrong checksum must each fail at both levels. Every seed has an outcome; a host skip, a build failure or a run without an end is named and counted, and is no comparison. A different output or a build failure fails, as do fewer than 1000 comparisons at either level. About one seed in eight runs longer than 10 s on the host and is skipped, so the seeds run to 1200; a run of a few seeds fails for its count.

```text
csmith: 2115 passed, 0 FAILED, 0 build failures, 1 without an end, 142 skipped
csmith/gcc at -O0: 1057 compared of 1200 seeds
csmith/gcc at -O2: 1058 compared of 1200 seeds
```

The 142 seeds skipped run longer than 10 s on the host. Seed 811 has no end within the bound of the hunt at `-O0` alone; on the host too, built at `-O0`, it runs for more than a minute. `JOBS` (2) programs run at once; the 1200 seeds take about 13 minutes with 4.

[test/os/run.sh](test/os/run.sh), which `make -C test os` runs and `make -C test` does not, for it takes most of an hour, builds the operating systems with GCC and runs them on the emulator. The compiler must be GCC of the version that the [Makefile](Makefile) pins. xv6 is built anew by `make TOOLCHAIN=gcc` of [../asc2-xv6/](../asc2-xv6/), its kernel and programs linked by `ld.lld` with the layouts of [../asc2-llvm/test/link/](../asc2-llvm/test/link/), and runs its probe, whose image must hold the `init` of that build, and `xv6-suite` with usertests. The script copies the suites `linux` and `linux-mmu` of [../asc2-tests/](../asc2-tests/) into `build/os/`, with the kernel's tools those that `make ktools TOOLCHAIN=gcc` of [../asc2-linux/](../asc2-linux/) prints: `CROSS_COMPILE` this GCC, `ld.lld` and the binary tools of LLVM. The kernels without the MMU and with it are built there and type the suites' sessions. For each image the script prints and checks one compile command of its kernel, from xv6's log of the build or from the `.cmd` file of Kbuild, which must run this GCC; the `.comment` of objects that this GCC must have compiled, xv6's `main.o`, `user/usertests.o` and `probe/probe.o` and Linux's `init/main.o`, which must name this GCC and nothing else, since the `.comment` of a linked ELF names the compilers of all its objects; the `.comment` of the ELF, which must name this GCC and `ld.lld`; and the SHA-256 of the image and of the ELF. It needs `make` in [../asc2-llvm/](../asc2-llvm/) and the tools that the suites of [../asc2-tests/](../asc2-tests/) need; a kernel builds with 6 jobs, or with `JOBS=N`. Then it prints:

```text
passed: os (GCC 16.2.0)
```

## What Works

* `movsi`, `movhi` and `movqi` between registers, from constants with `li` and `lih`, and to and from memory at a register and an offset; the loads with sign and zero extension, `lrb`, `lrbu`, `lrh` and `lrhu`, which leave the flags alone, and the extensions of a register by shifts and `and`, which change them.
* `addsi3`, `subsi3`, `negsi2` and `mulsi3`; `adddi3` and `subdi3` through `adc` and `sbb`; `andsi3`, `iorsi3`, `xorsi3` and `one_cmplsi2`; the shifts `ashlsi3`, `ashrsi3` and `lshrsi3` by a register or a constant, of which a constant 0 is a move; `popcountsi2`. Division and remainder are calls to the helpers of the runtime.
* The compare and branch `cbranchsi4` and the compare and set `cstoresi4` on every signed and unsigned condition; `jump`, `indirect_jump` and `tablejump`, whose table is a `.long` for each case; `call` and `call_value`, direct or through a register; the prologue, the epilogue, `return` and `nop`.
* A jump reaches 128 KB. GCC counts the bytes of each instruction, and a farther jump loads the address of its label into `lr` and jumps through `lr`, which holds nothing between the prologue and the epilogue; a conditional one jumps over that on the opposite condition. The count takes one instruction for each line of inline assembly, so assembly that makes more, such as `.space`, can put a label out of reach, and the assembler then says so.
* The registers `r0` to `r7` are general, and `fp`, `sp` and `lr` are kept for the frame. Every argument is passed on the stack and the result comes back in `r0`, a `char` or a `short` extended to 32 bits and a 64-bit number with its upper half in `r1`, as clang's are, so the objects of the two compilers call each other. A structure, a union and a complex number of any size go to the place whose address the caller passes as a hidden first argument, where clang puts them and GDB and LLDB look for them. A frame keeps the chain of `fp`.
* `flags` is a register of its own in `CCmode`, which the clobber `"cc"` of inline assembly names too. A compare sets it and arithmetic clobbers it, and a compare and its branch stay one instruction of GCC until after the registers are allocated, as in the ports of GCC to AVR and H8.
* `sp` is aligned to 4 bytes at a call, as clang and TinyCC keep it. A local whose declaration asks for more, with `_Alignas` or `aligned`, lies in a block among the locals whose address the function rounds up at run time with `add` and `and`, so it is aligned whatever the caller's `sp`; clang rounds `sp` itself down in such a function. A local of a 64-bit type, which its type alone aligns to 8, takes 4, since the machine reads it a word at a time. A parameter lies in a slot of 4 bytes among the arguments; one whose type asks for 8 and whose address is taken is copied on entry to such a block, as clang copies it to a place of its rounded frame, so its address is a multiple of 8. Without the copy GCC would take the address of the slot as a multiple of 8, which it is only for half the values of `sp`; the copy is made in `gcc/function.cc`, which no hook of a target reaches, so [alm-gcc.patch](alm-gcc.patch) changes that file. A block of `alloca` is aligned to 8 in the same way, and `sp` moves for it by a multiple of 8.
* `-p` and `-pg` end the compiler with an error, since the platform has no profiler.
* `-mlong-calls` loads the address of a function into a register and calls through it, as in clang; a call by name reaches 128 KB. The calls that GCC makes to libgcc are far as well.
* Each function is a section of its own, `.text.NAME`, as with `-ffunction-sections` and as in clang, so that `ld.lld` can place a thunk between any two functions of an object for a call by name that does not reach ([test/torture/fixed/sections.c](test/torture/fixed/sections.c)); `-fno-function-sections` puts them all in `.text`. A thunk lies only between sections, so a call more than 128 KB from both ends of its function, which needs a function longer than 256 KB, reaches none, and so does one in an object built with `-fno-function-sections` whose `.text` is longer than about 240 KB; both need `-mlong-calls`. Unlike clang, GCC does not make the calls of a long function far by itself.
* GCC writes the syntax that `asa` and the assembler of LLVM read: the source first and the destination last, `.long` for a word, `.p2align` for alignment, and a symbol named like a register, a control register or a register of the dot-product unit in quotes.
* With `-g`, GCC writes `.file` and the `.cfi_*` directives, and the assembler of LLVM makes `.debug_frame` from them. Without optimization GCC also writes `.loc`, from which the assembler makes `.debug_line`. With optimization GCC writes `.debug_line` itself, because it then marks views of each location, `.loc ... view`, which the assembler of LLVM does not take. The call frame information follows the prologue and the epilogue instruction by instruction, so a debugger finds the frame at every instruction of a function.

## License

Everything in this directory, the patch to GCC, the files of the Alm target, the program of the tools and the tests, is under the license of GCC itself, the GNU General Public License, version 3 or later, `GPL-3.0-or-later`. Its text is [COPYING3](COPYING3), a copy of the file of the release. The files under [libgcc/](libgcc/) are also under the GCC Runtime Library Exception, version 3.1, in [COPYING.RUNTIME](COPYING.RUNTIME), so that a program linked with the runtime library may be under any license: `GPL-3.0-or-later WITH GCC-exception-3.1`. Each source file names its license in its first lines, as `make -C test notices` checks. The rest of the platform is under the GNU General Public License, version 2.
