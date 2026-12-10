/* Start an installed tool from bin, with its private files beside it. */

#define _DEFAULT_SOURCE
#define _DARWIN_C_SOURCE
#define _XOPEN_SOURCE 700
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "../asc2-emulated/program_dir.h"
#ifdef _WIN32
#include "../asc2-emulated/win_process.h"
#endif

static char *relative(const char *dir, const char *name)
{
    size_t size = strlen(dir) + strlen(name) + 5;
    char *path = malloc(size);
    if (path != NULL) snprintf(path, size, "%s/../%s", dir, name);
    return path;
}

int main(int argc, char *argv[])
{
    char *dir = program_dir(argv[0]);
    if (dir == NULL) return EXIT_FAILURE;
    const char **args = calloc((size_t) argc + 4, sizeof(*args));
    if (args == NULL) return EXIT_FAILURE;
    int n = 0;
    args[n++] = relative(dir, TOOL);
#ifdef SCRIPT
    args[n++] = "-I";
    args[n++] = relative(dir, SCRIPT);
    if (args[n - 1] == NULL) return EXIT_FAILURE;
#endif
#ifdef MAKE_SHELL
    char *shell = relative(dir, "lib/shell/sh.exe");
    char *bin = relative(dir, "lib/shell");
    const char *old = getenv("PATH");
    if (shell == NULL || bin == NULL) return EXIT_FAILURE;
    size_t size = strlen(bin) + (old ? strlen(old) : 0) + 2;
    char *path = malloc(size);
    if (path == NULL) return EXIT_FAILURE;
    snprintf(path, size, "%s;%s", bin, old ? old : "");
    _putenv_s("PATH", path);
    _putenv_s("MAKESHELL", shell);
#endif
    if (args[0] == NULL) return EXIT_FAILURE;
    for (int i = 1; i < argc; ++i) args[n++] = argv[i];
#ifdef _WIN32
    return win_run(args[0], args);
#else
    execv(args[0], (char *const *) args);
    perror(args[0]);
    return EXIT_FAILURE;
#endif
}
