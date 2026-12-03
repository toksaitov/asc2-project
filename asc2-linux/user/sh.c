/*
    sh: the shell of Linux on ASC2.

    The shell reads a line, splits it into words at the blanks, and runs the
    command that the first word names. `echo`, `ls`, `cat`, `mount`, and
    `exit` are parts of the shell itself. Any other first word names a
    program: a path if it has a slash, a file of `/bin` if it has none.

    A program is started with vfork() and execve(). A kernel without an MMU
    cannot give a child a copy of the memory of its parent, so it has no
    fork(). vfork() makes a child that runs in the memory of the shell, on
    the stack of the shell, while the shell sleeps; execve() turns the child
    into the program and wakes the shell, which waits for the program to end.
*/

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/mount.h>
#include <sys/wait.h>

#define PROMPT "# "

#define MAX_LINE  256 // bytes of a line with the zero byte after it
#define MAX_WORDS 32
#define MAX_PATH  256

static char line[MAX_LINE];
static char *words[MAX_WORDS + 1];

// The status of the last command, which `exit` without a number ends the shell with
static int last_status;

// The bytes of a file on the way to the output, and the entries of a
// directory as the kernel packs them, each at a multiple of 8
static char file_buf[512];
static char dir_buf[1024] __attribute__((aligned(8)));

/* Lines */

// Reads a line into `line`, without its newline. Returns the number of its
// bytes, or -1 at the end of the input.
static int read_line(void)
{
    int size = 0;
    int too_long = 0;

    for (;;) {
        char c;
        if (read(0, &c, 1) <= 0) {
            if (size == 0) {
                return -1;
            }
            break;
        }

        if (c == '\n') {
            break;
        }

        if (size < MAX_LINE - 1) {
            line[size++] = c;
        } else {
            too_long = 1;
        }
    }

    if (too_long) {
        fprintf(stderr, "sh: a line has at most %d bytes\n", MAX_LINE - 1);
        size = 0;
    }
    line[size] = '\0';

    return size;
}

// Cuts `line` into words at the blanks and ends `words` with NULL. Returns
// the number of the words.
static int split_line(void)
{
    int count = 0;
    char *at = line;

    for (;;) {
        while (*at == ' ' || *at == '\t' || *at == '\r') {
            *at++ = '\0';
        }
        if (*at == '\0') {
            break;
        }

        if (count == MAX_WORDS) {
            fprintf(stderr, "sh: a line has at most %d words\n", MAX_WORDS);
            count = 0;
            break;
        }
        words[count++] = at;

        while (*at != '\0' && *at != ' ' && *at != '\t' && *at != '\r') {
            ++at;
        }
    }
    words[count] = NULL;

    return count;
}

/* Commands of the Shell */

static int run_echo(int argc, char *argv[])
{
    for (int i = 1; i < argc; ++i) {
        fputs(argv[i], stdout);
        if (i + 1 < argc) {
            fputc(' ', stdout);
        }
    }
    fputc('\n', stdout);

    return 0;
}

// Prints the names in a directory, one on a line, with a slash after the
// name of a directory. For a file it prints the path.
static int list(const char *path)
{
    int status = 0;

    int dir = open(path, O_RDONLY | O_DIRECTORY);
    if (dir < 0) {
        if (errno == ENOTDIR) {
            puts(path);
            return 0;
        }
        fprintf(stderr, "ls: %s: %s\n", path, strerror(errno));
        return 1;
    }

    for (;;) {
        int size = getdents64(dir, (struct linux_dirent64 *) dir_buf, sizeof(dir_buf));
        if (size < 0) {
            fprintf(stderr, "ls: %s: %s\n", path, strerror(errno));
            status = 1;
        }
        if (size <= 0) {
            break;
        }

        for (int at = 0; at < size;) {
            struct linux_dirent64 *entry = (struct linux_dirent64 *) (dir_buf + at);

            if (strcmp(entry->d_name, ".") != 0 && strcmp(entry->d_name, "..") != 0) {
                fputs(entry->d_name, stdout);
                puts(entry->d_type == DT_DIR ? "/" : "");
            }
            at += entry->d_reclen;
        }
    }

    close(dir);

    return status;
}

static int run_ls(int argc, char *argv[])
{
    int status = 0;

    if (argc == 1) {
        return list(".");
    }

    for (int i = 1; i < argc; ++i) {
        if (list(argv[i]) != 0) {
            status = 1;
        }
    }

    return status;
}

// Writes all the bytes to the output, which may take fewer at once than it
// was given.
static int write_all(const char *bytes, ssize_t size)
{
    while (size > 0) {
        ssize_t written = write(1, bytes, (size_t) size);
        if (written <= 0) {
            return -1;
        }
        bytes += written;
        size -= written;
    }

    return 0;
}

// Copies the file to the output. Without a path it copies the input.
static int copy(const char *path)
{
    int status = 0;

    int file = path != NULL ? open(path, O_RDONLY) : 0;
    if (file < 0) {
        fprintf(stderr, "cat: %s: %s\n", path, strerror(errno));
        return 1;
    }

    for (;;) {
        ssize_t size = read(file, file_buf, sizeof(file_buf));
        if (size < 0) {
            fprintf(stderr, "cat: %s: %s\n", path != NULL ? path : "input", strerror(errno));
            status = 1;
        }
        if (size <= 0) {
            break;
        }

        if (write_all(file_buf, size) < 0) {
            status = 1;
            break;
        }
    }

    if (path != NULL) {
        close(file);
    }

    return status;
}

static int run_cat(int argc, char *argv[])
{
    int status = 0;

    if (argc == 1) {
        return copy(NULL);
    }

    for (int i = 1; i < argc; ++i) {
        if (copy(argv[i]) != 0) {
            status = 1;
        }
    }

    return status;
}

// Without arguments prints the file systems that are mounted, which the
// kernel lists in `/proc/mounts`.
static int run_mount(int argc, char *argv[])
{
    if (argc == 1) {
        return copy("/proc/mounts");
    }

    if (argc != 5 || strcmp(argv[1], "-t") != 0) {
        fputs("Usage: mount [-t type device directory]\n", stderr);
        return 2;
    }

    if (mount(argv[3], argv[4], argv[2], 0, NULL) < 0) {
        fprintf(stderr, "mount: %s on %s: %s\n", argv[3], argv[4], strerror(errno));
        return 1;
    }

    return 0;
}

static int run_exit(int argc, char *argv[])
{
    exit(argc > 1 ? atoi(argv[1]) : last_status);

    return 0;
}

typedef struct command
{
    const char *name;
    int (*run)(int argc, char *argv[]);
} command_t;

static const command_t commands[] = {
    { "echo",  run_echo  },
    { "ls",    run_ls    },
    { "cat",   run_cat   },
    { "mount", run_mount },
    { "exit",  run_exit  }
};

/* Programs */

// Starts the program that `argv[0]` names, with `argv` as its arguments,
// and waits for it. Returns its status, or 128 and the number of the signal
// that has ended it.
//
// The child of vfork() runs on this stack and in this memory. It must not
// return from this function, and what it writes the shell finds written.
static int run_program(char *argv[])
{
    static char path[MAX_PATH];

    const char *program = argv[0];
    if (strchr(program, '/') == NULL) {
        if (snprintf(path, sizeof(path), "/bin/%s", program) >= (int) sizeof(path)) {
            fprintf(stderr, "sh: %s: the name is too long\n", program);
            return 127;
        }
        program = path;
    }

    pid_t child = vfork();
    if (child < 0) {
        fprintf(stderr, "sh: %s: no new process: %s\n", argv[0], strerror(errno));
        return 127;
    }

    if (child == 0) {
        execve(program, argv, environ);

        if (errno == ENOENT) {
            fprintf(stderr, "sh: %s: not found\n", argv[0]);
        } else {
            fprintf(stderr, "sh: %s: %s\n", argv[0], strerror(errno));
        }
        _exit(127);
    }

    int status = 0;
    if (waitpid(child, &status, 0) < 0) {
        fprintf(stderr, "sh: %s: %s\n", argv[0], strerror(errno));
        return 127;
    }

    if (!WIFEXITED(status)) {
        fprintf(stderr, "sh: %s: ended by the signal %d\n", argv[0], WTERMSIG(status));
        return 128 + WTERMSIG(status);
    }

    return WEXITSTATUS(status);
}

int main(void)
{
    for (;;) {
        fputs(PROMPT, stdout);

        if (read_line() < 0) {
            fputc('\n', stdout);
            break;
        }

        int count = split_line();
        if (count == 0) {
            continue;
        }

        const command_t *command = NULL;
        for (size_t i = 0; i < sizeof(commands) / sizeof(commands[0]); ++i) {
            if (strcmp(words[0], commands[i].name) == 0) {
                command = &commands[i];
                break;
            }
        }

        last_status = command != NULL ? command->run(count, words) : run_program(words);
    }

    return last_status;
}
