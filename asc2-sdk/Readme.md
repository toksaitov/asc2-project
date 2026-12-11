Building the ASC2 SDK
=====================

The [user guide](Guide.md) becomes `Readme.md` at the top of each archive. The [release notes](Release.md) supply the body of the GitHub release. The release job fills in the six download links.

## Build

The [workflow](../.github/workflows/sdk.yaml) builds native host programs on Linux, macOS and Windows. Linux builds use the AlmaLinux 8 image in `linux/Containerfile`. The x86-64 Linux builder also produces the Alm libraries, kernels and disk images. The board builder compiles the frozen chip sources for the Tang Nano 20K and the bridge firmware with the Pico SDK.

From a Git checkout on the Linux x86-64 builder, `make` copies the tracked source files into a fresh build tree. Existing compiler configurations and objects in the checkout do not enter this build. The finished kit, archive, parts and sources go in `build`.

The Makefile installs each component under `build/parts`. The host targets are `llvm`, `gcc`, `gdb`, `qemu`, `tools` and `runtime`. The shared targets are `alm` and `boards`. Run `make collect audit archive` with all parts present. The archive contains one directory named `asc2-sdk`.

The kit builds CPython from its source archive on Linux and macOS and uses the embeddable distribution on Windows. Both and their SHA-256 checksums come from the [Python release](https://www.python.org/downloads/release/python-31411/).

On Windows the kit's `make` runs its commands with [BusyBox for Windows](https://frippery.org/busybox/). The author's site refuses GitHub's runners, so the workflow builds both programs from the author's release with `busybox.sh`. `make runtime` takes them from `build/busybox` when they are there and otherwise downloads the author's.

## Check

On a clean machine unpack the archive in a path containing a space, set up the terminal as the user guide describes and run `asc2-sdk-check`. It builds the examples in a temporary directory and checks compiler output, guest sessions and both debuggers. A nonzero exit means a check failed. The release workflow also runs the platform suites against the Linux SDK.
