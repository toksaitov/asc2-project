/*
    asc2-sdk-check: checks an unpacked SDK from end to end. It builds the
    examples with `make`, runs them on the emulators, boots the three
    systems, debugs a program, and compares what the machine has printed
    and counted with what is written here and in the `.expect` files of
    the examples. It prints a line for each step and ends with `passed`,
    or with the first failure and the output of the command that failed.

    The work is done on a copy of `examples/`, `alm/` and `images/` in a
    folder of its own, under the system's folder for temporary files and
    with a space in its name. The program removes it however it ends.
*/

#define _POSIX_C_SOURCE 200809L

#include <dirent.h>
#include <limits.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <signal.h>
#include <string.h>
#include <time.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif

#define PROGRAM_NAME "asc2-sdk-check"

#define COMMAND_SIZE 4096
#define LOG_FILE "log.txt"      // what the last command has printed
#define SERVER_WAIT 20          // seconds for the debug server to name its port
#define SERVER_TEXT "Waiting for a debugger on port "
#define SHELL_CHARACTERS "\"$`\\" // what the shell changes inside double quotes

// An image of `examples/bare` and what a run of it must give
typedef struct image
{
    const char *name;      // of the image, without `.bin`
    const char *expect;    // the file with what it prints
    const char *until;     // the text that ends the run of a program that never ends
    unsigned long retired; // the instructions that the run takes
    uint32_t sum;          // of the bytes of the image: the same on every host
} image_t;

static const image_t images[] = {
    { "hello-s", "hello-s.expect", "Almurut II!", 252, 0xf8e36c53 },
    { "hello-tcc", "hello.expect", NULL, 74354, 0x6a4804f8 },
    { "hello-clang", "hello.expect", NULL, 40221, 0x102a74a7 },
    { "hello-gcc", "hello.expect", NULL, 53684, 0x84570073 }
};

// The files that `make clean` must have removed
static const char *built_files[] = {
    "examples/bare/hello-s.bin", "examples/bare/hello-tcc.bin",
    "examples/bare/hello-clang.bin", "examples/bare/hello-gcc.bin",
    "examples/rach2/disk.img", "examples/linux/disk.img"
};

static char sdk[PATH_MAX];  // the folder of the SDK
static char work[PATH_MAX]; // the folder of the work, "" until it is made
static const char *step;    // what is being checked, for the line of a failure

/* The Host */

/*
    Finds the folder of the SDK: this program's own file is
    `lib/asc2/asc2-sdk-check` in it, and the system names the file with its
    links resolved, so the program may be started by its bare name.
*/
static bool find_sdk(void)
{
#ifdef __APPLE__
    char given[PATH_MAX];
    uint32_t given_size = sizeof(given);
    if (_NSGetExecutablePath(given, &given_size) != 0 || realpath(given, sdk) == NULL) {
        return false;
    }
#else
    // Linux keeps the name as the target of this link
    ssize_t length = readlink("/proc/self/exe", sdk, sizeof(sdk) - 1);
    if (length <= 0) {
        return false;
    }
    sdk[length] = '\0';
#endif

    // The name of the file and the two folders above it are cut off
    for (int i = 0; i < 3; ++i) {
        char *slash = strrchr(sdk, '/');
        if (slash == NULL) {
            return false;
        }
        *slash = '\0';
    }

    return true;
}

// Puts `bin/` of the SDK at the front of the PATH of this program and its commands
static bool set_path(void)
{
    const char *old = getenv("PATH");
    size_t size = strlen(sdk) + strlen("/bin:") + (old != NULL ? strlen(old) : 0) + 1;
    char *path = (char *) malloc(size);
    if (path == NULL) {
        return false;
    }

    snprintf(path, size, "%s/bin:%s", sdk, old != NULL ? old : "");
    bool is_set = setenv("PATH", path, 1) == 0;
    free(path);

    return is_set;
}

/*
    Makes the folder of the work, with the number of this process in its
    name, copies the three folders of the SDK into it, and goes there.
*/
static bool make_work(void)
{
    const char *tmp = getenv("TMPDIR");
    int length = snprintf(work, sizeof(work), "%s/asc2 sdk check %ld",
                          tmp != NULL && tmp[0] != '\0' ? tmp : "/tmp", (long) getpid());
    if (length < 0 || (size_t) length >= sizeof(work) || strpbrk(work, SHELL_CHARACTERS) != NULL) {
        fputs(PROGRAM_NAME ": TMPDIR names a folder that the shell cannot take as it is\n", stderr);
        work[0] = '\0';
        return false;
    }
    if (mkdir(work, 0700) != 0) {
        perror(PROGRAM_NAME ": failed to make a folder for the work");
        work[0] = '\0';
        return false;
    }

    char command[COMMAND_SIZE];
    length = snprintf(command, sizeof(command), "cp -R \"%s/examples\" \"%s/alm\" \"%s/images\" \"%s/\"",
                      sdk, sdk, sdk, work);
    if (length < 0 || (size_t) length >= sizeof(command) || system(command) != 0 || chdir(work) != 0) {
        fputs(PROGRAM_NAME ": failed to copy the examples, alm and images of the SDK\n", stderr);
        return false;
    }

    return true;
}

static void remove_work(void)
{
    if (work[0] == '\0') {
        return;
    }

    char command[COMMAND_SIZE];
    int length = snprintf(command, sizeof(command), "rm -rf \"%s\"", work);
    if (length < 0 || (size_t) length >= sizeof(command) || chdir("/") != 0 || system(command) != 0) {
        fprintf(stderr, PROGRAM_NAME ": failed to remove %s\n", work);
    }
}

static void nap(void)
{
    struct timespec tenth = { .tv_sec = 0, .tv_nsec = 100000000 };
    nanosleep(&tenth, NULL);
}

/* Files */

// Returns the bytes of a file with a zero byte after them, or NULL
static char *read_file(const char *path, size_t *size)
{
    FILE *file = fopen(path, "rb");
    if (file == NULL) {
        return NULL;
    }

    char *bytes = NULL;
    long length = 0;
    if (fseek(file, 0, SEEK_END) == 0 && (length = ftell(file)) >= 0 && fseek(file, 0, SEEK_SET) == 0 &&
        (bytes = (char *) malloc((size_t) length + 1)) != NULL) {
        if (fread(bytes, 1, (size_t) length, file) != (size_t) length) {
            free(bytes);
            bytes = NULL;
        } else {
            bytes[length] = '\0';
            if (size != NULL) {
                *size = (size_t) length;
            }
        }
    }
    fclose(file);

    return bytes;
}

static void print_file(const char *path)
{
    char *bytes = read_file(path, NULL);
    if (bytes != NULL) {
        fputs(bytes, stdout);
        free(bytes);
    }
}

/* Steps */

// Prints the line of a failed step, with the reason, and what the last command has printed
static bool failed(const char *format, ...)
{
    va_list args;
    va_start(args, format);
    printf("FAILED: %s\n    ", step);
    vprintf(format, args);
    printf("\n");
    va_end(args);

    print_file(LOG_FILE);

    return false;
}

// Runs a command with its output in the log; any status but 0 is a failure
static bool run(const char *format, ...)
{
    char command[COMMAND_SIZE];
    va_list args;
    va_start(args, format);
    int length = vsnprintf(command, sizeof(command), format, args);
    va_end(args);
    if (length < 0 || (size_t) length >= sizeof(command) - sizeof(" > " LOG_FILE " 2>&1")) {
        return failed("a command is too long");
    }

    command[length] = '\0';
    strcat(command, " > " LOG_FILE " 2>&1");
    if (system(command) != 0) {
        command[length] = '\0';
        return failed("%s", command);
    }

    return true;
}

static bool passed(void)
{
    printf("ok  %s\n", step);
    fflush(stdout);

    return true;
}

// Is `text` in the file?
static bool has_text(const char *path, const char *text)
{
    char *bytes = read_file(path, NULL);
    bool is_there = bytes != NULL && strstr(bytes, text) != NULL;
    free(bytes);

    return is_there ? true : failed("%s has no '%s'", path, text);
}

static bool same_files(const char *path, const char *expect_path)
{
    size_t size = 0;
    size_t expect_size = 0;
    char *bytes = read_file(path, &size);
    char *expect = read_file(expect_path, &expect_size);
    bool is_same = bytes != NULL && expect != NULL && size == expect_size && memcmp(bytes, expect, size) == 0;
    free(bytes);
    free(expect);

    return is_same ? true : failed("%s differs from %s", path, expect_path);
}

// The sum of the bytes of a file, by the function FNV-1a of 32 bits
static bool sum_file(const char *path, uint32_t *sum)
{
    size_t size = 0;
    uint8_t *bytes = (uint8_t *) read_file(path, &size);
    if (bytes == NULL) {
        return failed("%s cannot be read", path);
    }

    *sum = 0x811c9dc5;
    for (size_t i = 0; i < size; ++i) {
        *sum = (*sum ^ bytes[i]) * 0x01000193;
    }
    free(bytes);

    return true;
}

/* The Checks */

/*
    Every name in `bin/` starts by its bare name. A program asked for
    `--version` prints it, or its usage; only a program that the system
    cannot start ends with the status 126 or 127, or names a shared
    library that it has not found. `xv6-mkfs` takes its first argument for
    the disk it writes, so it is started with none.
*/
static bool check_names(void)
{
    step = "every program of bin/ starts by its name";

    char path[PATH_MAX + sizeof("/bin")];
    snprintf(path, sizeof(path), "%s/bin", sdk);
    DIR *dir = opendir(path);
    if (dir == NULL) {
        return failed("%s cannot be read", path);
    }

    bool is_started = true;
    int count = 0;
    struct dirent *entry;
    while (is_started && (entry = readdir(dir)) != NULL) {
        const char *name = entry->d_name;
        if (name[0] == '.' || strcmp(name, PROGRAM_NAME) == 0) {
            continue;
        }

        char command[COMMAND_SIZE];
        int length = snprintf(command, sizeof(command), "%s%s < /dev/null > " LOG_FILE " 2>&1",
                              name, strcmp(name, "xv6-mkfs") == 0 ? "" : " --version");
        int status = length > 0 && (size_t) length < sizeof(command) ? system(command) : -1;
        if (status == -1 || !WIFEXITED(status) || WEXITSTATUS(status) == 126 || WEXITSTATUS(status) == 127) {
            is_started = failed("%s has not started", name);
        } else {
            char *output = read_file(LOG_FILE, NULL);
            if (output != NULL && strstr(output, "error while loading shared libraries") != NULL) {
                is_started = failed("%s has not found a shared library", name);
            }
            free(output);
        }
        ++count;
    }
    closedir(dir);

    if (is_started && count == 0) {
        return failed("%s holds no program", path);
    }

    return is_started && passed();
}

static bool check_build(void)
{
    step = "make builds every example";

    return run("make -C examples") && passed();
}

/*
    An image of the bare machine: its bytes, what it prints and how many
    instructions it takes in `asc_reftrace`, whose last line with `-c` is
    `retired` and the number, and what it prints in QEMU.
*/
static bool check_image(const image_t *image)
{
    static char name[128]; // the step's name outlives the call
    snprintf(name, sizeof(name), "%s.bin runs in asc_reftrace and in qemu-system-alm", image->name);
    step = name;

    char path[128];
    snprintf(path, sizeof(path), "examples/bare/%s.bin", image->name);
    char expect[128];
    snprintf(expect, sizeof(expect), "examples/bare/%s", image->expect);

    char until[128] = "";
    if (image->until != NULL) {
        snprintf(until, sizeof(until), "-u \"%s\"", image->until);
    }
    if (!run("asc_reftrace -q -c %s -o console.txt %s", until, path) || !same_files("console.txt", expect)) {
        return false;
    }

    char *count = read_file(LOG_FILE, NULL);
    unsigned long retired = 0;
    bool is_counted = count != NULL && sscanf(count, "retired %lu", &retired) == 1;
    free(count);
    uint32_t sum = 0;
    if (!is_counted || !sum_file(path, &sum)) {
        return failed("asc_reftrace has printed no count");
    }
    if (retired != image->retired || sum != image->sum) {
        return failed("%lu instructions and the sum 0x%08x, not %lu and 0x%08x",
                      retired, (unsigned int) sum, image->retired, (unsigned int) image->sum);
    }

    if (image->until != NULL) {
        snprintf(until, sizeof(until), ",until=%s", image->until);
    }
    if (!run("qemu-system-alm -M \"asc2,max-retired=10000000%s\" -display none -monitor none "
             "-serial file:console.txt -bios %s", until, path) ||
        !same_files("console.txt", expect)) {
        return false;
    }

    return passed();
}

// Rach2 with the two programs on its disk: the session at its shell, the file that `hello` wrote, and a sound disk after it
static bool check_rach2(void)
{
    step = "Rach2 boots, runs the two programs from its disk and keeps the file of hello";

    return run("make -C examples/rach2 run") &&
           same_files("examples/rach2/session.txt", "examples/rach2/session.expect") &&
           same_files("examples/rach2/hello.txt", "examples/rach2/hello.expect") &&
           run("asc_krffs check examples/rach2/after.img") &&
           passed();
}

static bool check_xv6(void)
{
    step = "xv6 boots to its shell in asc_reftrace_8m and in qemu-system-alm";

    return run("asc_reftrace_8m -q -n 1000000000 -u \"$ \" -d images/xv6/fs.img -o console.txt images/xv6/xv6.bin") &&
           has_text("console.txt", "init: starting sh") &&
           run("qemu-system-alm -M \"asc2,max-retired=0,until=$ \" -m 8M -display none -monitor none "
               "-serial file:console.txt -drive file=images/xv6/fs.img,format=raw -bios images/xv6/xv6.bin") &&
           has_text("console.txt", "init: starting sh") &&
           passed();
}

// What the session of `examples/linux` must show: the program of musl with its two arguments
static bool has_linux_session(const char *path)
{
    return has_text(path, "Hello from Linux on Alm!") &&
           has_text(path, "argument 1: one") &&
           has_text(path, "argument 2: two");
}

static bool check_linux(void)
{
    step = "Linux boots to the shell of BusyBox and runs a new program in asc_reftrace_8m";
    if (!run("make -C examples/linux run") || !has_linux_session("examples/linux/session.txt") || !passed()) {
        return false;
    }

    step = "Linux boots to the shell of BusyBox and runs a new program in qemu-system-alm";
    if (!run("qemu-system-alm -M \"asc2,max-retired=0,input=examples/linux/session.in,prompt=# ,until=System halted\" "
             "-m 8M -display none -monitor none -serial file:console.txt "
             "-drive file=examples/linux/disk.img,format=raw -bios images/linux/loader.bin") ||
        !has_linux_session("console.txt") || !passed()) {
        return false;
    }

#ifdef __linux__
    step = "qemu-alm runs the programs of Linux with no kernel of Alm";
    if (!run("qemu-alm examples/linux/hello one two") || !has_linux_session(LOG_FILE) ||
        !run("qemu-alm examples/linux/hello-s") || !has_text(LOG_FILE, "Hello from assembly!") || !passed()) {
        return false;
    }
#endif

    return true;
}

// The session of LLDB, once the server has named its port in `server.txt`
static bool debug_with_lldb(void)
{
    unsigned int port = 0;
    for (time_t start = time(NULL); port == 0 && time(NULL) - start < SERVER_WAIT; nap()) {
        char *line = read_file("server.txt", NULL);
        const char *text = line != NULL ? strstr(line, SERVER_TEXT) : NULL;
        if (text != NULL && strchr(text, '\n') != NULL) {
            sscanf(text + strlen(SERVER_TEXT), "%u", &port);
        }
        free(line);
    }
    if (port == 0) {
        return failed("asc_gdb has named no port");
    }

    return run("alm-lldb -b -o \"target create examples/bare/hello-clang.elf\" -o \"gdb-remote 127.0.0.1:%u\" "
               "-o \"breakpoint set -n main\" -o \"continue\" -o \"target variable divisor\" "
               "-o \"register read cr0\" -o \"process kill\"", port) &&
           has_text(LOG_FILE, "stop reason = breakpoint 1") && has_text(LOG_FILE, "divisor = 7") &&
           has_text(LOG_FILE, "cr0 = 0x");
}

/*
    The debuggers stop hello-clang at `main` on the emulator's debug server,
    print a variable of the program and read `cr0`, a register that only
    the server's description names: a register that the debugger does not
    know reads as `void` in GDB and as an error in LLDB. GDB starts the
    server itself, through a pipe. LLDB connects to a port, which the
    server picks and names in its first line; the server is stopped when
    the session is over, whatever LLDB has done.
*/
static bool check_debuggers(void)
{
    step = "alm-elf-gdb debugs a program on asc_gdb";
    if (!run("alm-elf-gdb -batch -ex \"target remote | asc_gdb examples/bare/hello-clang.bin\" -ex \"break main\" "
             "-ex \"continue\" -ex \"print divisor\" -ex \"print/x $cr0\" -ex \"kill\" "
             "examples/bare/hello-clang.elf") ||
        !has_text(LOG_FILE, "Breakpoint 1, main") || !has_text(LOG_FILE, "$1 = 7") ||
        !has_text(LOG_FILE, "$2 = 0x") || !passed()) {
        return false;
    }

    step = "alm-lldb debugs a program on asc_gdb";
    if (system("asc_gdb -g 0 -n 10000000 examples/bare/hello-clang.bin > server.out 2> server.txt & "
               "echo $! > server.pid") != 0) {
        return failed("asc_gdb has not started");
    }
    char *pid_text = read_file("server.pid", NULL);
    long pid = pid_text != NULL ? strtol(pid_text, NULL, 10) : 0;
    free(pid_text);

    bool is_debugged = debug_with_lldb();
    if (pid > 0) {
        kill((pid_t) pid, SIGTERM);
    }

    return is_debugged && passed();
}

/*
    Each large tool finds its own files from the folder of the SDK,
    wherever that is: clang its headers, with the one of the accelerator
    among them, GDB its data, QEMU its keyboard layouts, which its VNC
    server reads, and GCC's `ranlib` the program of LLVM behind it.
*/
static bool check_places(void)
{
    step = "the large tools find their files in the folder of the SDK";

    FILE *file = fopen("array.c", "w");
    if (file == NULL || fputs("#include <alm_array.h>\n\nint main(void)\n{\n    return 0;\n}\n", file) < 0 || fclose(file) != 0) {
        return failed("array.c cannot be written");
    }

    return run("alm-clang -print-resource-dir") && has_text(LOG_FILE, sdk) &&
           run("alm-clang -c -o array.o array.c") &&
           run("alm-elf-gdb -batch -ex \"show data-directory\"") && has_text(LOG_FILE, sdk) &&
           run("qemu-system-alm -M asc2 -display none -monitor none -serial file:console.txt -vnc unix:vnc.socket -k de "
               "-bios examples/bare/hello-tcc.bin") &&
           same_files("console.txt", "examples/bare/hello.expect") &&
           run("alm-elf-ar rc libhello.a examples/bare/hello-gcc.o") &&
           run("alm-elf-ranlib libhello.a") &&
           run("alm-elf-nm --print-armap libhello.a") && has_text(LOG_FILE, "main in hello-gcc.o") &&
           passed();
}

static bool check_clean(void)
{
    step = "make clean removes what make has built";
    if (!run("make -C examples clean")) {
        return false;
    }

    for (size_t i = 0; i < sizeof(built_files) / sizeof(built_files[0]); ++i) {
        FILE *file = fopen(built_files[i], "rb");
        if (file != NULL) {
            fclose(file);
            return failed("%s is still there", built_files[i]);
        }
    }

    return passed();
}

int main(void)
{
    int status = EXIT_FAILURE;

    if (!find_sdk() || !set_path()) {
        fputs(PROGRAM_NAME ": failed to find the folder of the SDK\n", stderr);
        goto end;
    }
    if (strpbrk(sdk, SHELL_CHARACTERS) != NULL) {
        fprintf(stderr, PROGRAM_NAME ": the path of the SDK has a quote, a $, a backslash or a backquote,"
                " which the commands cannot take: %s\n", sdk);
        goto end;
    }
    printf("The SDK in %s\n", sdk);

    if (!make_work()) {
        goto end;
    }

    if (!check_names() || !check_build()) {
        goto end;
    }
    for (size_t i = 0; i < sizeof(images) / sizeof(images[0]); ++i) {
        if (!check_image(&images[i])) {
            goto end;
        }
    }
    if (!check_rach2() || !check_xv6() || !check_linux() || !check_debuggers() || !check_places() || !check_clean()) {
        goto end;
    }

    printf("passed\n");
    status = EXIT_SUCCESS;

end:
    remove_work();

    return status;
}
