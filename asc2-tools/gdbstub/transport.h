/* Wait on debugger and console sockets, or the pipes of a local debugger. */

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <fcntl.h>
#include <io.h>

typedef intptr_t endpoint_t;

static ssize_t endpoint_read(endpoint_t fd, void *bytes, size_t size)
{
    if (fd == STDIN_FILENO) return _read(STDIN_FILENO, bytes, (unsigned) size);
    return recv((SOCKET) fd, bytes, (int) size, 0);
}

static ssize_t endpoint_write(endpoint_t fd, const void *bytes, size_t size)
{
    if (fd == STDOUT_FILENO) return _write(STDOUT_FILENO, bytes, (unsigned) size);
    return send((SOCKET) fd, bytes, (int) size, 0);
}

static int endpoint_poll(struct pollfd *fds, unsigned count, int timeout)
{
    /* WSAPoll accepts only sockets. With a pipe attached, look at both
       kinds of input between short waits, including broken pipes as EOF. */
    for (;;) {
        struct pollfd sockets[2];
        unsigned positions[2], n = 0;
        int ready = 0;
        for (unsigned i = 0; i < count; ++i) {
            fds[i].revents = 0;
            if (fds[i].fd == INVALID_SOCKET) continue;
            if (fds[i].fd == STDIN_FILENO) {
                DWORD bytes;
                if (!PeekNamedPipe(GetStdHandle(STD_INPUT_HANDLE), NULL, 0, NULL, &bytes, NULL) || bytes) {
                    fds[i].revents = POLLIN;
                    ++ready;
                }
            } else {
                positions[n] = i;
                sockets[n++] = fds[i];
            }
        }
        if (n != 0) {
            int result = WSAPoll(sockets, n, n == count ? timeout : 0);
            if (result < 0) return -1;
            for (unsigned i = 0; i < n; ++i) fds[positions[i]].revents = sockets[i].revents;
            ready += result;
        }
        if (ready || timeout == 0) return ready;
        Sleep(5);
        if (timeout > 0) timeout = timeout > 5 ? timeout - 5 : 0;
    }
}

#define endpoint_close closesocket
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>

typedef int endpoint_t;
#define endpoint_read read
#define endpoint_write write
#define endpoint_close close
#define endpoint_poll poll
#endif
