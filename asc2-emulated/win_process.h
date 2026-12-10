/* Start a Windows program with the argument boundaries of execv.
   A quote or the end of a quoted argument doubles its preceding backslashes. */

#include <process.h>

static int win_run(const char *program, const char **args)
{
    size_t count = 0;
    while (args[count] != NULL) ++count;
    char **quoted = calloc(count + 1, sizeof(*quoted));
    int status = EXIT_FAILURE;
    if (quoted == NULL) return status;
    for (size_t i = 0; i < count; ++i) {
        char *out = quoted[i] = malloc(2 * strlen(args[i]) + 3);
        if (out == NULL) goto end;
        *out++ = '"';
        const char *p = args[i];
        for (;;) {
            size_t slashes = 0;
            while (*p == '\\') {
                ++slashes;
                ++p;
            }
            if (*p == '"' || *p == '\0') slashes *= 2;
            while (slashes-- != 0) *out++ = '\\';
            if (*p == '\0') break;
            if (*p == '"') *out++ = '\\';
            *out++ = *p++;
        }
        *out++ = '"';
        *out = '\0';
    }
    intptr_t result = _spawnv(_P_WAIT, program, (const char *const *) quoted);
    if (result == -1) perror(program);
    else status = (int) result;
end:
    for (size_t i = 0; i < count; ++i) free(quoted[i]);
    free(quoted);
    return status;
}
