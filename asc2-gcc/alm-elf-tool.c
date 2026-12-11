/*
    Under the GNU General Public License v3 or later, as GCC is; see
    COPYING3.
    SPDX-License-Identifier: GPL-3.0-or-later

    alm-elf-tool: the assembler, the linker, the archiver and the readers
    of objects that GCC for Alm calls. They are programs of LLVM, and this
    program starts each of them under the name of its GNU tool:

        as        the assembler of Alm inside clang
        ld        ld.lld
        ar        llvm-ar
        ranlib    llvm-ranlib
        nm        llvm-nm
        objdump   llvm-objdump

    The program is installed as `as`, with a link to it under each of the
    other names, and `argv[0]`, with or without the prefix `alm-elf-`,
    tells it which tool it is. The programs of LLVM are in the folder
    `LLVM_BIN`, a path from the folder of this program's own file, so GCC
    and LLVM may be moved together.
*/

#define _XOPEN_SOURCE 700
#define _DARWIN_C_SOURCE

#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "../asc2-emulated/program_dir.h"
#ifdef _WIN32
#include "../asc2-emulated/win_process.h"
#endif
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif

#ifndef LLVM_BIN
#define LLVM_BIN "../../../../../asc2-llvm/build/bin"
#endif

#define TARGET_PREFIX "alm-elf-"

// _spawnv() of Windows takes what follows the dot of `ld.lld` for the
// extension of the file's name and adds no `.exe`
#ifdef _WIN32
#define EXE ".exe"
#else
#define EXE ""
#endif

// The tools that take their arguments as they are, and the programs of LLVM behind them
static const char *plain_tools[][2] = {
    { "ld", "ld.lld" },
    { "ar", "llvm-ar" },
    { "ranlib", "llvm-ranlib" },
    { "nm", "llvm-nm" }
};

/* The Programs of LLVM */

/*
    Writes the path of `tool` in LLVM's folder into `path`. The system names
    this program's file with its links resolved, so the folder is found
    when the program is started by a bare name or through a link; where the
    system has no name for the file, the folder of `argv[0]` is taken.
*/
static bool tool_path(const char *argv0, const char *tool, char *path, size_t size)
{
    char *dir = program_dir(argv0);
    if (dir == NULL) return false;
    int length = snprintf(path, size, "%s/%s/%s%s", dir, LLVM_BIN, tool, EXE);
    free(dir);
    return length >= 0 && (size_t) length < size;
}

/*
    Replaces this program with `tool` of LLVM. `args` are its arguments,
    with the first place free for its path and NULL after the last. The
    standard input and output and the exit status are the tool's own.
    Returns only when the tool cannot be started.
*/
static int run(const char *argv0, const char *tool, const char **args)
{
    char path[PATH_MAX];
    if (!tool_path(argv0, tool, path, sizeof(path))) {
        fprintf(stderr, "The path of '%s' of LLVM is too long\n", tool);
        return EXIT_FAILURE;
    }

    args[0] = path;
#ifdef _WIN32
    return win_run(path, args);
#else
    execv(path, (char *const *) args);
    perror(path);
#endif

    return EXIT_FAILURE;
}

/* The Tools */

// `-gdwarf-2` to `-gdwarf-5`
static bool is_dwarf_option(const char *arg)
{
    return strncmp(arg, "-gdwarf-", 8) == 0 && arg[8] >= '2' && arg[8] <= '5' && arg[9] == '\0';
}

/*
    The assembler: clang with the options of GNU as that GCC passes. An
    option that is not among them is refused, so that GCC's configure, which
    tries options one by one, finds what the assembler supports. With no
    input file the assembler reads its standard input, as GNU as does.
*/
static int assemble(int argc, char *argv[], const char **args)
{
    const char *out = "a.out";
    bool has_input = false;
    size_t count = 1;

    args[count++] = "--target=alm";
    args[count++] = "-c";
    args[count++] = "-x";
    args[count++] = "assembler";
    args[count++] = "-o";
    size_t out_at = count++;

    for (int i = 1; i < argc; ++i) {
        const char *arg = argv[i];
        if (strcmp(arg, "--version") == 0) {
            args[1] = "--version";
            args[2] = NULL;
            return run(argv[0], "clang", args);
        } else if (strcmp(arg, "-o") == 0 && i + 1 < argc) {
            out = argv[++i];
        } else if (strcmp(arg, "-I") == 0 && i + 1 < argc) {
            args[count++] = arg;
            args[count++] = argv[++i];
        } else if ((strncmp(arg, "-I", 2) == 0 && arg[2] != '\0') || strcmp(arg, "-g") == 0 || is_dwarf_option(arg)) {
            args[count++] = arg;
        } else if (arg[0] == '-' && is_dwarf_option(arg + 1)) {
            // `--gdwarf-5` of GNU as
            args[count++] = arg + 1;
        } else if (strcmp(arg, "-W") == 0 || strcmp(arg, "--no-warn") == 0) {
            args[count++] = "-w";
        } else if (strcmp(arg, "-v") == 0 || strcmp(arg, "-Qy") == 0 || strcmp(arg, "-Qn") == 0) {
            // nothing to tell clang
        } else if (strcmp(arg, "-") == 0 || arg[0] != '-') {
            args[count++] = arg;
            has_input = true;
        } else {
            fprintf(stderr, TARGET_PREFIX "as: Invalid option '%s'\n", arg);
            return EXIT_FAILURE;
        }
    }
    if (!has_input) {
        args[count++] = "-";
    }
    args[out_at] = out;
    args[count] = NULL;

    return run(argv[0], "clang", args);
}

/*
    The reader of objects, which GCC's configure calls on the objects of its
    checks of the assembler: `-Wf`, GNU objdump's dump of the frame
    information, is `--dwarf=frames` of llvm-objdump.
*/
static int dump(int argc, char *argv[], const char **args)
{
    for (int i = 1; i < argc; ++i) {
        args[i] = strcmp(argv[i], "-Wf") == 0 ? "--dwarf=frames" : argv[i];
    }
    args[argc] = NULL;

    return run(argv[0], "llvm-objdump", args);
}

int main(int argc, char *argv[])
{
    int status = EXIT_FAILURE;

    // The assembler has seven arguments of its own, and gives clang at most as many more as it gets
    const char **args = malloc(sizeof(*args) * ((size_t) argc + 9));
    if (args == NULL) {
        perror("Not enough memory for the arguments");
        goto end;
    }

    // The tool is the name of the program after the last `/`, without the prefix of the target
    const char *name = strrchr(argv[0], '/');
#ifdef _WIN32
    char *back = strrchr(argv[0], '\\');
    if (back != NULL && (name == NULL || back > name)) name = back;
    char *suffix = strrchr(argv[0], '.');
    if (suffix != NULL && strcasecmp(suffix, ".exe") == 0) *suffix = '\0';
#endif
    name = name != NULL ? name + 1 : argv[0];
    if (strncmp(name, TARGET_PREFIX, strlen(TARGET_PREFIX)) == 0) {
        name += strlen(TARGET_PREFIX);
    }

    if (strcmp(name, "as") == 0) {
        status = assemble(argc, argv, args);
        goto end;
    }
    if (strcmp(name, "objdump") == 0) {
        status = dump(argc, argv, args);
        goto end;
    }
    for (size_t i = 0; i < sizeof(plain_tools) / sizeof(plain_tools[0]); ++i) {
        if (strcmp(name, plain_tools[i][0]) == 0) {
            memcpy(args, argv, sizeof(*args) * ((size_t) argc + 1));
            status = run(argv[0], plain_tools[i][1], args);
            goto end;
        }
    }
    fprintf(stderr, "Invalid name of a tool: '%s'\n", name);

end:
    free(args);

    return status;
}
