/*
    What `asm/flat.h` of the kernel takes from <linux/uaccess.h>, for
    `check.c`, which runs the functions of that file on this computer. The
    memory of a program is an array here, and every access to it succeeds.
*/

#ifndef TEST_LINUX_UACCESS_H
#define TEST_LINUX_UACCESS_H

#include <errno.h>
#include <stdint.h>
#include <string.h>

typedef uint32_t u32;

// The marks of the kernel for its checker of types
#define __user
#define __force

#define get_user(value, pointer) (memcpy(&(value), (pointer), sizeof(*(pointer))), 0)
#define put_user(value, pointer) (memcpy((pointer), &(u32) { (value) }, sizeof(u32)), 0)

#define copy_from_user(to, from, size) (memcpy((to), (from), (size)), 0)
#define copy_to_user(to, from, size)   (memcpy((to), (from), (size)), 0)

#endif
