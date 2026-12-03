/*
    init: the first program of Linux on ASC2, the process 1.

    The kernel unpacks the files that were built into it, opens
    `/dev/console` as the input and the output of this program, and runs it.
    The program mounts the two file systems that the kernel fills by itself:
    `/proc`, with what the kernel knows of the processes and of the machine,
    and `/dev`, with a file for every device. Then it starts the shell.

    A process whose parent has ended becomes a child of the process 1, which
    must take the status of each one that ends. When the shell itself ends,
    the program has the kernel write what the disks do not yet hold and halt
    the machine. It never returns: a kernel whose process 1 has ended stops
    with a panic.
*/

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/mount.h>
#include <sys/reboot.h>
#include <sys/syscall.h>
#include <sys/wait.h>

#define SHELL "/bin/sh"

static void mount_at(const char *type, const char *path)
{
    if (mount(type, path, type, 0, NULL) < 0) {
        fprintf(stderr, "init: failed to mount %s on %s: %s\n", type, path, strerror(errno));
    }
}

int main(void)
{
    static char *shell_argv[] = { SHELL, NULL };

    mount_at("proc", "/proc");
    mount_at("devtmpfs", "/dev");

    // The child runs on this stack until execve(), so it stays in main().
    pid_t shell = vfork();
    if (shell == 0) {
        execve(SHELL, shell_argv, environ);
        fprintf(stderr, "init: failed to run %s: %s\n", SHELL, strerror(errno));
        _exit(127);
    }
    if (shell < 0) {
        fprintf(stderr, "init: no process for %s: %s\n", SHELL, strerror(errno));
    }

    // wait() fails when no child is left.
    for (;;) {
        pid_t child = wait(NULL);
        if (child == shell || child < 0) {
            break;
        }
    }

    puts("init: the shell has ended; halting the machine");
    syscall(__NR_sync);
    reboot(LINUX_REBOOT_CMD_HALT);

    // Only a kernel that has refused to halt comes here.
    for (;;) {
        sleep(60);
    }
}
