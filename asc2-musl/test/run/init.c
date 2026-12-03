/* The /init of the run of the test programs under Linux on Alm: it runs each
   program of /bin in turn, between two marker
   lines on the console, and halts the machine. */

#include <stdio.h>
#include <unistd.h>
#include <sys/reboot.h>
#include <sys/wait.h>

static const char *tests[] = {
    "hello", "printf", "malloc", "qsort", "setjmp", "string", "div64", "double"
};

int main(void)
{
    char path[64];
    char *argv[2];
    char *envp[] = { 0 };
    int status;
    pid_t pid;

    for (size_t i = 0; i < sizeof(tests) / sizeof(tests[0]); ++i) {
        snprintf(path, sizeof(path), "/bin/%s", tests[i]);
        printf("musl: begin %s\n", tests[i]);
        fflush(stdout);
        pid = fork();
        if (pid == 0) {
            argv[0] = path;
            argv[1] = 0;
            execve(path, argv, envp);
            perror("Failed to run the program");
            _exit(127);
        }
        if (pid < 0 || waitpid(pid, &status, 0) != pid) {
            perror("Failed to wait for the program");
            status = -1;
        }
        printf("musl: end %s %d\n", tests[i], status);
        fflush(stdout);
    }
    reboot(RB_HALT_SYSTEM);
    return 0;
}
