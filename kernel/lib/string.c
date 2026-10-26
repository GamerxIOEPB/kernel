#include <stddef.h>
#include <stdint.h>

#include <kernel/string.h>

void *memcpy(void *restrict dest, const void *restrict src, size_t count)
{
    uint8_t *out = dest;
    const uint8_t *in = src;

    for (size_t i = 0; i < count; i++) {
        out[i] = in[i];
    }

    return dest;
}

void *memmove(void *dest, const void *src, size_t count)
{
    uint8_t *out = dest;
    const uint8_t *in = src;

    if (out < in) {
        for (size_t i = 0; i < count; i++) {
            out[i] = in[i];
        }
    } else if (out > in) {
        for (size_t i = count; i > 0; i--) {
            out[i - 1] = in[i - 1];
        }
    }

    return dest;
}

void *memset(void *dest, int value, size_t count)
{
    uint8_t *out = dest;

    for (size_t i = 0; i < count; i++) {
        out[i] = (uint8_t)value;
    }

    return dest;
}

int memcmp(const void *lhs, const void *rhs, size_t count)
{
    const uint8_t *left = lhs;
    const uint8_t *right = rhs;

    for (size_t i = 0; i < count; i++) {
        if (left[i] != right[i]) {
            return left[i] < right[i] ? -1 : 1;
        }
    }

    return 0;
}

size_t strlen(const char *text)
{
    size_t length = 0;

    while (text[length] != '\0') {
        length++;
    }

    return length;
}

size_t strnlen(const char *text, size_t max_length)
{
    size_t length = 0;

    while (length < max_length && text[length] != '\0') {
        length++;
    }

    return length;
}

int strcmp(const char *lhs, const char *rhs)
{
    while (*lhs != '\0' && *lhs == *rhs) {
        lhs++;
        rhs++;
    }

    unsigned char left = (unsigned char)*lhs;
    unsigned char right = (unsigned char)*rhs;
    if (left == right) {
        return 0;
    }

    return left < right ? -1 : 1;
}

int strncmp(const char *lhs, const char *rhs, size_t max_length)
{
    for (size_t i = 0; i < max_length; i++) {
        unsigned char left = (unsigned char)lhs[i];
        unsigned char right = (unsigned char)rhs[i];

        if (left != right) {
            return left < right ? -1 : 1;
        }
        if (left == '\0') {
            return 0;
        }
    }

    return 0;
}

char *strcpy(char *restrict dest, const char *restrict src)
{
    char *result = dest;

    while ((*dest++ = *src++) != '\0') {
    }

    return result;
}

size_t strlcpy(char *dest, const char *src, size_t size)
{
    size_t source_length = strlen(src);

    if (size != 0) {
        size_t copy_length = source_length;
        if (copy_length >= size) {
            copy_length = size - 1;
        }

        memcpy(dest, src, copy_length);
        dest[copy_length] = '\0';
    }

    return source_length;
}

char *strchr(const char *text, int character)
{
    char target = (char)character;

    for (;;) {
        if (*text == target) {
            return (char *)text;
        }
        if (*text == '\0') {
            return NULL;
        }
        text++;
    }
}
