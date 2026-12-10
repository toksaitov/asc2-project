/* Map a guest disk. Named disks have one writer. The SDK's boot disks
   use private pages, so a guest can write without changing the master. */

#ifdef _WIN32
#include <windows.h>
typedef struct host_disk
{
    HANDLE file;
    HANDLE mapping;
    uint8_t *bytes;
    size_t size;
} host_disk_t;

static bool disk_open(host_disk_t *disk, const char *path, bool snapshot)
{
    LARGE_INTEGER size;
    disk->file = CreateFileA(path, snapshot ? GENERIC_READ : GENERIC_READ | GENERIC_WRITE,
                             snapshot ? FILE_SHARE_READ : 0, NULL, OPEN_EXISTING, 0, NULL);
    if (disk->file == INVALID_HANDLE_VALUE || !GetFileSizeEx(disk->file, &size) ||
        size.QuadPart < 0 || (uint64_t) size.QuadPart > SIZE_MAX) {
        fprintf(stderr, "Failed to open disk %s (Windows error %lu)\n", path, GetLastError());
        return false;
    }
    disk->size = (size_t) size.QuadPart;
    if (disk->size != 0) {
        disk->mapping = CreateFileMappingA(disk->file, NULL, snapshot ? PAGE_WRITECOPY : PAGE_READWRITE, 0, 0, NULL);
        if (disk->mapping != NULL) {
            disk->bytes = MapViewOfFile(disk->mapping, snapshot ? FILE_MAP_COPY : FILE_MAP_WRITE, 0, 0, 0);
        }
        if (disk->bytes == NULL) {
            fprintf(stderr, "Failed to map disk %s (Windows error %lu)\n", path, GetLastError());
            return false;
        }
    }
    return true;
}

static bool disk_close(host_disk_t *disk, bool snapshot)
{
    bool ok = true;
    if (disk->bytes != NULL) {
        ok = snapshot || FlushViewOfFile(disk->bytes, 0);
        UnmapViewOfFile(disk->bytes);
    }
    if (disk->mapping != NULL) CloseHandle(disk->mapping);
    if (disk->file != NULL && disk->file != INVALID_HANDLE_VALUE) CloseHandle(disk->file);
    return ok;
}
#else
#include <fcntl.h>
#include <sys/file.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

typedef struct host_disk
{
    int fd;
    uint8_t *bytes;
    size_t size;
} host_disk_t;

static bool disk_open(host_disk_t *disk, const char *path, bool snapshot)
{
    struct stat info;
    disk->fd = open(path, snapshot ? O_RDONLY : O_RDWR);
    if (disk->fd < 0 || fstat(disk->fd, &info) != 0) {
        perror(path);
        return false;
    }
    if (flock(disk->fd, (snapshot ? LOCK_SH : LOCK_EX) | LOCK_NB) != 0) {
        fprintf(stderr, "Disk image is in use: %s\n", path);
        return false;
    }
    if (!S_ISREG(info.st_mode) || info.st_size < 0 || (uintmax_t) info.st_size > SIZE_MAX) {
        fprintf(stderr, "Invalid disk image: %s\n", path);
        return false;
    }
    disk->size = (size_t) info.st_size;
    if (disk->size != 0) {
        void *bytes = mmap(NULL, disk->size, PROT_READ | PROT_WRITE,
                           snapshot ? MAP_PRIVATE : MAP_SHARED, disk->fd, 0);
        if (bytes == MAP_FAILED) {
            perror(path);
            return false;
        }
        disk->bytes = bytes;
    }
    return true;
}

static bool disk_close(host_disk_t *disk, bool snapshot)
{
    bool ok = true;
    if (disk->bytes != NULL) {
        ok = snapshot || msync(disk->bytes, disk->size, MS_SYNC) == 0;
        munmap(disk->bytes, disk->size);
    }
    if (disk->fd >= 0) close(disk->fd);
    return ok;
}
#endif
