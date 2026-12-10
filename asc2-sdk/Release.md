Choose the archive for the computer you work on from the release assets. Each archive contains the Alm compilers, emulator, chip simulator, debuggers, three operating systems and the tools for the Tang Nano 20K.

| Your computer | Archive ending |
| --- | --- |
| Linux, Intel or AMD 64-bit (glibc 2.28 or later) | `linux-x86_64.tar.xz` |
| Linux, 64-bit Arm (glibc 2.28 or later) | `linux-arm64.tar.xz` |
| Mac with an Intel processor (macOS 14 or later) | `macos-x86_64.tar.xz` |
| Mac with Apple silicon (macOS 14 or later) | `macos-arm64.tar.xz` |
| Windows 10 version 1903 or later, or Windows 11, Intel or AMD 64-bit | `windows-x86_64.zip` |
| Windows 11 on Arm | `windows-arm64.zip` |

Extract the archive. Open a terminal in the extracted `asc2-sdk` folder and run `. ./env.sh` on Linux or macOS, `env.cmd` in Command Prompt, or `.\env.ps1` in PowerShell. To use the SDK in every new terminal, add its `bin` folder to your user `PATH`.

Copy `examples/bare/hello.c` to your work folder. There, type `alm-clang -g -o hello.elf hello.c` and `asc --console hello.elf`. The program prints a greeting and the result of a division. Open `Readme.md` in the package to run the chip simulator, boot Rach2, xv6 or Linux, debug a program, or run it on a board.

All six packages include prebuilt Tang designs. Linux x86-64, Apple silicon and Windows also include Apio to rebuild them. On Windows Arm, Apio's FPGA tools and picotool run as x86-64 programs.

The archive checks run on AlmaLinux 8, Debian 11 and 13, Ubuntu 20.04, 24.04 and 26.04, Fedora and openSUSE Leap 15.6, plus Arch on x86-64. The Mac runners use macOS 15 on Intel and Apple silicon and macOS 26 on Apple silicon. The Windows runners use Server 2022 and 2025 on x86-64 and Windows 11 on Arm.

The release assets include SHA-256 checksums. The corresponding sources are available with this release.
