The C Library of Linux on ASC2
==============================

This directory holds the port of musl, the C library of the programs that run under Linux on ASC2, the AUCA Simple Computer 2, a 32-bit teaching computer built around the Almurut II SoC with the instruction set Alm. The overview of the whole platform is in [../Readme.md](../Readme.md), and the kernel is in [../asc2-linux/](../asc2-linux/).

The library is musl 1.2.6 with a port to Alm. Programs link it statically. Its archive stays outside the repository, and the directory holds what the port adds:

* [musl/](musl/): the new files, under the paths that they have in musl's tree. [musl/arch/alm/](musl/arch/alm/) holds the headers of the architecture, and the assembly is in the `alm/` directories of [musl/src/](musl/src/).
* [musl.pub](musl.pub): the key that signs musl's releases, as musl.libc.org publishes it.
* [test/](test/): programs that check the library, each with the output that it must print in `test/NAME.expect`.
* [Makefile](Makefile): checks the archive, unpacks it, builds the library and runs the checks.

## Building

```bash
make
```

The build downloads `musl-1.2.6.tar.gz` and its signature from musl.libc.org into `build/dist`, or uses the directory that `DIST` names, checks the archive's SHA-256 and, with GnuPG's `gpg` and `gpgv`, that the signature is good and made by the key of `musl.pub`, with the fingerprint `836489290BB6B70F99FFDA0556BCDB593020450F`, unpacks it into `build/`, copies `musl/` over it, and builds it with musl's own Makefile and the clang of [../asc2-llvm/](../asc2-llvm/). musl's `configure` does not know Alm; the Makefile passes what it would write on the command line.

* `build/sysroot/include/`: the headers
* `build/sysroot/lib/libc.a`: the library, the math functions among them
* `build/sysroot/lib/crt1.o`, `crti.o`, `crtn.o`: the start of a program and the two ends of its `.init` and `.fini`

`make tree` only checks and unpacks the archive, and `make headers` installs the headers, which need no compiler: musl makes `bits/alltypes.h` and `bits/syscall.h` from the `.in` files of the port with `sed`.

## The Port

The kernel's side of each fact below is in [../asc2-linux/linux/arch/alm/](../asc2-linux/linux/arch/alm/).

* System calls: `int 0x80` with the number in `r7`, the arguments in `r0` to `r5` and the result in `r0`, in [syscall_arch.h](musl/arch/alm/syscall_arch.h). A 64-bit argument takes two registers, the lower half first, with no gap before it. The numbers in [bits/syscall.h.in](musl/arch/alm/bits/syscall.h.in) are those of the kernel's generic table for a 32-bit machine with 64-bit times only, as on riscv32, and the port's three calls in the range from 244 to 259 that the table leaves to a machine: `set_thread_area` (244), `get_thread_area` (245) and `atomic_cmpxchg_32` (246).
* Atomics: Alm has no compare-and-swap. `a_cas` of [atomic_arch.h](musl/arch/alm/atomic_arch.h) is the system call `atomic_cmpxchg_32(p, t, s)`, which stores `s` at `p` if `p` holds `t` and returns what `p` held; every other atomic of musl is built from it. A barrier keeps only the compiler from moving memory accesses, since one CPU runs its loads and stores in order.
* The thread pointer: Alm has no register for it. The kernel keeps it for each thread; `get_thread_area` reads it, in [pthread_arch.h](musl/arch/alm/pthread_arch.h), and `set_thread_area` sets it. It points just past the thread's `struct pthread`, and the thread's TLS follows.
* The start: [crt_arch.h](musl/arch/alm/crt_arch.h) gives `_start_c` the address of `argc` on the stack as its argument.
* Signals: the kernel writes the two instructions of the way back from a handler on the stack itself, so the port has no `SA_RESTORER` and no `__restore`. The `ucontext_t` of [bits/signal.h](musl/arch/alm/bits/signal.h) is the kernel's: its `uc_mcontext` holds the 13 registers of `user_regs_struct`, `r0` to `r7`, `fp`, `sp`, `lr`, `ip` and `flags`.
* `long double` is `double`, 64 bits in soft float ([bits/float.h](musl/arch/alm/bits/float.h)). The machine has no floating point, so the generic `fenv` of musl applies: one rounding mode and no exceptions.
* `stat` uses the system call `statx`, since the generic table has no `stat` call for a 32-bit machine; [kstat.h](musl/arch/alm/kstat.h) is empty.

The assembly, in the syntax of `asa`:

| File | Function |
| --- | --- |
| [setjmp.s](musl/src/setjmp/alm/setjmp.s) | `setjmp` keeps `r4` to `r7`, `fp`, `sp` and `lr` |
| [longjmp.s](musl/src/setjmp/alm/longjmp.s) | `longjmp` puts them back |
| [sigsetjmp.s](musl/src/signal/alm/sigsetjmp.s) | `sigsetjmp`, which also keeps the signal mask |
| [clone.s](musl/src/thread/alm/clone.s) | `__clone`, the start of a thread on its own stack |
| [syscall_cp.s](musl/src/thread/alm/syscall_cp.s) | the system call in which a thread can be cancelled |
| [__unmapself.s](musl/src/thread/alm/__unmapself.s) | a thread frees its own stack and exits |
| [vfork.s](musl/src/process/alm/vfork.s) | `vfork`, whose child runs on the parent's stack |

## Checks

```bash
make asm-check
make test-host
make RTLIB=path_to_runtime_library test-build
make RTLIB=path_to_runtime_library test-run
```

`make asm-check` assembles each file of the port's assembly with `asa`, without the lines of `.type` and `.hidden`, which `asa` does not know.

`make test-host` builds each program of [test/](test/) for the computer that runs the build and compares its output with `test/NAME.expect`. The programs print nothing that depends on the size of `long` or on an address, so a 64-bit computer gives the same output as Alm:

* [hello.c](test/hello.c): one line.
* [printf.c](test/printf.c): every conversion of `printf` with its flags, widths, precisions and length modifiers.
* [malloc.c](test/malloc.c): 20000 random steps of `malloc`, `calloc`, `realloc` and `free`, each block checked.
* [qsort.c](test/qsort.c): `qsort` of numbers, strings and structures, and `bsearch`.
* [setjmp.c](test/setjmp.c): `setjmp`, `sigsetjmp` with the mask, and signal handlers that return or leave by `siglongjmp`.
* [string.c](test/string.c): the string and memory functions at every alignment, and `strtol` and its family.
* [div64.c](test/div64.c): 64-bit division, remainder, products and shifts.
* [double.c](test/double.c): `snprintf` of doubles at every precision, `strtod` and the exact arithmetic of IEEE 754.

`make test-build` builds the same programs for Alm as static ELF files linked at `0x00400000`, with the runtime library of `asc2-llvm` for the soft float and the 64-bit division.

`make test-run` runs them under Linux on Alm. It builds the kernel of `alm_defconfig` of [asc2-linux](../asc2-linux/) in `build/kernel`, with an initramfs of the programs and of [test/run/init.c](test/run/init.c), which runs each program between the lines `musl: begin NAME` and `musl: end NAME STATUS` and halts the machine. The kernel boots in `asc_reftrace_8m` as the `mmu-boot-check` of asc2-linux does; each program must end with status 0 and print its `test/NAME.expect` between its two lines.

## License

musl is distributed under the MIT license; its text and musl's list of authors are in [COPYRIGHT](COPYRIGHT), a copy of the file of the release. The files of [musl/](musl/) are modelled on musl's files for riscv32, or1k and m68k and carry the same license.
