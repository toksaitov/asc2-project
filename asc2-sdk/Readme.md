ASC2 SDK Packages
=================

This directory builds the SDK packages for ASC2. For downloads and the current release status, see [Getting Started](../Readme.md#software-development-kit). If you have unpacked a package, follow its `Readme.md`. The source of that guide is [Guide.md](Guide.md).

## Building the Linux Packages

The [SDK workflow](../.github/workflows/sdk.yaml) builds the host programs on x86-64 and 64-bit Arm in the environment defined by [linux/Containerfile](linux/Containerfile). The x86-64 build also makes the Alm libraries, kernels, and disks used by both packages.

In a fresh checkout inside the x86-64 build container, run these commands from the root of the repository:

```sh
make -C asc2-sdk llvm gcc gdb qemu tools alm
make -C asc2-sdk collect audit archive
```

The [Makefile](Makefile) stages each part in `build/parts/` under this directory. `collect` assembles `build/asc2-sdk/`, `audit` checks its Linux binaries, and `archive` writes the `.tar.xz` file in `build/`. The workflow shows how the Arm package takes the Alm files from the x86-64 build.

[libs.sh](libs.sh) builds the host libraries and GNU Make. [examples/](examples/) holds the sample programs. The collection step adds the first assembly program from [asc2-firmware/hello.s](../asc2-firmware/hello.s). [check.c](check.c) builds and runs the examples from the unpacked package.
