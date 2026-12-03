/* The part of <string.h> that libc.c, host.c and TinyCC's library give. */

#ifndef STRING_H
#define STRING_H

#include <stddef.h>

void *memcpy(void *dest, const void *src, size_t size);
void *memmove(void *dest, const void *src, size_t size);
void *memset(void *dest, int c, size_t size);
int memcmp(const void *a, const void *b, size_t size);
void *memchr(const void *ptr, int c, size_t size);
void *mempcpy(void *dest, const void *src, size_t size);
size_t strlen(const char *str);
int strcmp(const char *a, const char *b);
int strncmp(const char *a, const char *b, size_t size);
char *strcpy(char *dest, const char *src);
char *strncpy(char *dest, const char *src, size_t size);
char *strcat(char *dest, const char *src);
char *strchr(const char *str, int c);
char *strrchr(const char *str, int c);
char *strdup(const char *str);

#endif
