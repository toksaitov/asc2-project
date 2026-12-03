/*
 * The rights of the pages of a program of musl, run under qemu-alm and in
 * the kernel with the MMU. The machine cannot write or run a page that it
 * may not read, so a page with any right may be read and run: one that may
 * only be written and one that may only be run, whether mmap maps it so or
 * mprotect changes it so. Only a page that may be written takes a store,
 * and a page with no right may not be read. Each result is a line that
 * begins with "= ".
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include <elf.h>
#include <fcntl.h>
#include <setjmp.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/auxv.h>
#include <sys/mman.h>
#include <unistd.h>

#define PAGE_SIZE 4096

/*
 * A function of two instructions that returns 42, copied into the pages
 * or mapped from the program's file. Its 8 bytes are aligned to 8, so that
 * they lie in one page.
 */
int answer(void);
extern const char answer_end[];

__asm__(
".section .text\n"
".p2align 3\n"
".global answer\n"
"answer:\n"
"    li 0x2a r0\n"
"    ret\n"
".global answer_end\n"
"answer_end:\n"
);

static sigjmp_buf fault;

static void handler(int signo)
{
    siglongjmp(fault, 1);
}

// A page with the rights of `prot`.
static char *map(int prot)
{
    char *page = mmap(NULL, PAGE_SIZE, prot, MAP_PRIVATE | MAP_ANONYMOUS,
                      -1, 0);

    if (page == MAP_FAILED) {
        perror("Failed to map a page");
        return NULL;
    }
    return page;
}

// A page that may be read and written, with a copy of answer().
static char *map_answer(void)
{
    char *page = map(PROT_READ | PROT_WRITE);

    if (page)
        memcpy(page, (const void *)answer, answer_end - (const char *)answer);
    return page;
}

/*
 * The offset in the program's file of answer(), from the program header of
 * the segment that holds it: the loader maps the segment's bytes from the
 * file, from p_offset on, to p_vaddr on. -1 if no segment holds it.
 */
static off_t answer_offset(void)
{
    const Elf32_Phdr *phdr = (const Elf32_Phdr *)getauxval(AT_PHDR);
    size_t count = getauxval(AT_PHNUM), i;
    uintptr_t addr = (uintptr_t)answer;

    for (i = 0; i < count; i++) {
        if (phdr[i].p_type == PT_LOAD && addr >= phdr[i].p_vaddr &&
            addr < phdr[i].p_vaddr + phdr[i].p_filesz)
            return addr - phdr[i].p_vaddr + phdr[i].p_offset;
    }
    return -1;
}

/*
 * The page of the program's file that holds answer(), mapped with the
 * rights of `prot`, so that a page with no right to be written holds the
 * code from the start. answer() is as far into the page as into its page of
 * the program's memory, since the loader maps p_offset and p_vaddr to the
 * same place in a page.
 */
static char *map_file(const char *path, int prot)
{
    off_t offset = answer_offset();
    char *page;
    int fd;

    if (offset < 0) {
        fprintf(stderr, "Failed to find answer() in the program's file\n");
        return NULL;
    }
    fd = open(path, O_RDONLY);
    if (fd < 0) {
        perror("Failed to open the program's file");
        return NULL;
    }
    page = mmap(NULL, PAGE_SIZE, prot, MAP_PRIVATE, fd,
                offset & ~(off_t)(PAGE_SIZE - 1));
    close(fd);
    if (page == MAP_FAILED) {
        perror("Failed to map the program's file");
        return NULL;
    }
    return page;
}

/*
 * Whether write() takes the first word of the page: the kernel reads it for
 * the program, with the program's rights.
 */
static int readable(const char *page)
{
    int fds[2], ok;

    if (pipe(fds) != 0) {
        perror("Failed to make a pipe");
        return 0;
    }
    ok = write(fds[1], page, 4) == 4;
    close(fds[0]);
    close(fds[1]);
    return ok;
}

// Whether the copy of answer() at `code` runs and returns 42.
static int runs(const char *code)
{
    int (*function)(void) = (int (*)(void))code;

    if (sigsetjmp(fault, 1))
        return 0;
    return function() == 42;
}

// Whether a store to the first word of the page is taken.
static int stores(char *page)
{
    if (sigsetjmp(fault, 1))
        return 0;
    *(volatile int *)page = 0;
    return 1;
}

/*
 * Prints the three results of a page, in the order taken: the store comes
 * last, since it may write over the code.
 */
static void report(const char *how, const char *what, char *page,
                   const char *code)
{
    int read_ok, run_ok, store_ok;

    read_ok = readable(page);
    run_ok = runs(code);
    store_ok = stores(page);
    printf("= %s %s: write() reads it %d, it runs %d, it takes a store %d\n",
           how, what, read_ok, run_ok, store_ok);
}

// A page that may only be written is written with the code first.
static void check_mmap_write(void)
{
    char *page = map(PROT_WRITE);

    if (!page)
        return;
    memcpy(page, (const void *)answer, answer_end - (const char *)answer);
    report("mmap", "write-only", page, page);
    munmap(page, PAGE_SIZE);
}

static void check_mmap(const char *path, const char *what, int prot)
{
    char *page = map_file(path, prot);

    if (!page)
        return;
    report("mmap", what, page,
           page + ((uintptr_t)answer & (PAGE_SIZE - 1)));
    munmap(page, PAGE_SIZE);
}

static void check_mprotect(const char *what, int prot)
{
    char *page = map_answer();

    if (!page)
        return;
    if (mprotect(page, PAGE_SIZE, prot) != 0)
        perror("Failed to change the rights of a page");
    report("mprotect", what, page, page);
    munmap(page, PAGE_SIZE);
}

int main(int argc, char **argv)
{
    struct sigaction sa;

    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = handler;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGSEGV, &sa, NULL);

    check_mmap_write();
    check_mmap(argv[0], "exec-only", PROT_EXEC);
    check_mmap(argv[0], "none", PROT_NONE);
    check_mprotect("write-only", PROT_WRITE);
    check_mprotect("exec-only", PROT_EXEC);
    check_mprotect("none", PROT_NONE);
    return 0;
}
