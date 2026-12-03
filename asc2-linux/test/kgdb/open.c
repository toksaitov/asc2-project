/*
 * open: opens a file whose name lies in a page that nothing has touched, so
 * that the kernel's copy of the name takes a page fault. First it stops the
 * kernel in kgdb, where run.sh sets the breakpoint at the open.
 */

#include <fcntl.h>
#include <stdio.h>
#include <sys/mman.h>
#include <unistd.h>

int main(void)
{
    int fd, trigger;
    char *name;

    // The name is the file /kgdb/name, mapped and not read.
    fd = open("/kgdb/name", O_RDONLY);
    if (fd < 0) {
        perror("Failed to open /kgdb/name");
        return 1;
    }
    name = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_PRIVATE, fd, 0);
    if (name == MAP_FAILED) {
        perror("Failed to map /kgdb/name");
        return 1;
    }
    close(fd);

    trigger = open("/proc/sysrq-trigger", O_WRONLY);
    if (trigger < 0 || write(trigger, "g", 1) != 1) {
        perror("Failed to stop in kgdb");
        return 1;
    }
    close(trigger);

    fd = openat(AT_FDCWD, name, O_RDONLY);
    if (fd < 0) {
        perror("Failed to open the file");
        return 1;
    }
    printf("open: %d\n", fd);
    close(fd);

    return 0;
}
