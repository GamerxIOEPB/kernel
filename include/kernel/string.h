#ifndef KERNEL_STRING_H
#define KERNEL_STRING_H

#include <stddef.h>

void *memcpy(void *restrict dest, const void *restrict src, size_t count);
void *memmove(void *dest, const void *src, size_t count);
void *memset(void *dest, int value, size_t count);
int memcmp(const void *lhs, const void *rhs, size_t count);

size_t strlen(const char *text);
size_t strnlen(const char *text, size_t max_length);
int strcmp(const char *lhs, const char *rhs);
int strncmp(const char *lhs, const char *rhs, size_t max_length);
char *strcpy(char *restrict dest, const char *restrict src);
size_t strlcpy(char *dest, const char *src, size_t size);
char *strchr(const char *text, int character);

#endif /* KERNEL_STRING_H */
