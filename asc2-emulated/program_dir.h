/* Return the directory containing the running program, following links. */

#include <limits.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#elif defined(_WIN32)
#include <windows.h>
#else
#include <unistd.h>
#endif

static char *program_dir(const char *given)
{
    char file[4096];
    const char *path = given;
#ifdef __APPLE__
    char name[sizeof(file)];
    uint32_t size = sizeof(name);
    if (_NSGetExecutablePath(name, &size) == 0 && realpath(name, file) != NULL) {
        path = file;
    }
#elif defined(_WIN32)
    DWORD length = GetModuleFileNameA(NULL, file, sizeof(file));
    if (length > 0 && length < sizeof(file)) {
        for (char *p = file; *p; ++p) if (*p == '\\') *p = '/';
        path = file;
    }
#else
    ssize_t length = readlink("/proc/self/exe", file, sizeof(file) - 1);
    if (length > 0 && length < (ssize_t) sizeof(file) - 1) {
        file[length] = '\0';
        path = file;
    }
#endif
    const char *slash = strrchr(path, '/');
    size_t len = slash ? (size_t) (slash - path) : 1;
    char *dir = malloc(len + 1);
    if (dir != NULL) {
        memcpy(dir, slash ? path : ".", len);
        dir[len] = '\0';
    }
    return dir;
}
