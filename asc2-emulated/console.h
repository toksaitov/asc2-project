/* Run at full speed, with the guest console on standard input and output. */

#ifdef _WIN32
#include <conio.h>
#else
#include <poll.h>
#include <termios.h>
#endif

static int run_console(device_t *dev)
{
#ifndef _WIN32
    struct termios saved, mode;
    bool terminal = isatty(STDIN_FILENO);
    if (terminal) {
        if (tcgetattr(STDIN_FILENO, &saved) != 0) return EXIT_FAILURE;
        mode = saved;
        mode.c_lflag &= ~(ICANON | ECHO);
        if (tcsetattr(STDIN_FILENO, TCSANOW, &mode) != 0) return EXIT_FAILURE;
    }
#endif
    int pending = -1;
    bool input = true;
    unsigned steps = 0;
    int status = EXIT_SUCCESS;
    while (!should_exit) {
        if (pending < 0 && input && (steps++ & 1023) == 0) {
#ifdef _WIN32
            HANDLE handle = GetStdHandle(STD_INPUT_HANDLE);
            DWORD mode, count;
            if (GetConsoleMode(handle, &mode)) {
                if (_kbhit()) pending = _getch();
            } else if (GetFileType(handle) != FILE_TYPE_PIPE ||
                       (PeekNamedPipe(handle, NULL, 0, NULL, &count, NULL) && count)) {
                pending = getchar();
                input = pending != EOF;
            }
#else
            struct pollfd fd = {STDIN_FILENO, POLLIN, 0};
            if (poll(&fd, 1, 0) > 0) {
                uint8_t byte;
                ssize_t n = read(STDIN_FILENO, &byte, 1);
                if (n == 1) pending = byte;
                else if (n == 0) input = false;
            }
#endif
        }
        if (pending >= 0 && rp_put_con_input(dev, pending == '\r' ? '\n' : (uint8_t) pending)) pending = -1;
        dev_step(dev, false, 0);
        uint8_t byte;
        if (rp_take_con_output(dev, &byte) && (putchar(byte) == EOF || fflush(stdout) == EOF)) {
            status = EXIT_FAILURE;
            break;
        }
        if (dev->cpu.double_fault) {
            fputs("Almurut II: double fault\n", stderr);
            status = EXIT_FAILURE;
            break;
        }
        if (cpu_is_parked(&dev->cpu)) break;
    }
#ifndef _WIN32
    if (terminal && tcsetattr(STDIN_FILENO, TCSANOW, &saved) != 0) status = EXIT_FAILURE;
#endif
    return status;
}
