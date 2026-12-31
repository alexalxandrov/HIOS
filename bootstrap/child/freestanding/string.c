/* Minimal freestanding implementations for child service images. SPDX-License-Identifier: MIT. */
#include "string.h"

#include <stdint.h>

void *memcpy(void *destination, const void *source, size_t length)
{
    unsigned char *out = (unsigned char *)destination;
    const unsigned char *in = (const unsigned char *)source;
    for (size_t i = 0; i < length; ++i) out[i] = in[i];
    return destination;
}

void *memmove(void *destination, const void *source, size_t length)
{
    unsigned char *out = (unsigned char *)destination;
    const unsigned char *in = (const unsigned char *)source;
    if (out == in || length == 0u) return destination;

    /*
     * The freestanding HIOS child targets a flat x86_64 address space.
     * Relational comparisons between pointers to distinct C objects are
     * undefined, so use the target's integer address representation instead.
     * Subtraction avoids forming a potentially overflowing end address.
     */
    const uintptr_t destination_address = (uintptr_t)out;
    const uintptr_t source_address = (uintptr_t)in;
    if (destination_address < source_address ||
        destination_address - source_address >= length) {
        for (size_t i = 0u; i < length; ++i) out[i] = in[i];
    } else {
        for (size_t i = length; i != 0u; --i) out[i - 1u] = in[i - 1u];
    }
    return destination;
}

void *memset(void *destination, int value, size_t length)
{
    unsigned char *out = (unsigned char *)destination;
    const unsigned char byte = (unsigned char)value;
    for (size_t i = 0; i < length; ++i) out[i] = byte;
    return destination;
}

int strcmp(const char *left, const char *right)
{
    if (left == NULL || right == NULL) {
        if (left == right) return 0;
        return left == NULL ? -1 : 1;
    }
    while (*left != '\\0' && *left == *right) {
        ++left;
        ++right;
    }
    const unsigned char a = (unsigned char)*left;
    const unsigned char b = (unsigned char)*right;
    return a < b ? -1 : a > b ? 1 : 0;
}

void *memchr(const void *memory, int value, size_t length)
{
    if (memory == NULL && length != 0u) return NULL;
    const unsigned char *bytes = (const unsigned char *)memory;
    const unsigned char target = (unsigned char)value;
    for (size_t i = 0u; i < length; ++i) {
        if (bytes[i] == target) return (void *)(bytes + i);
    }
    return NULL;
}

int memcmp(const void *left, const void *right, size_t length)
{
    const unsigned char *a = (const unsigned char *)left;
    const unsigned char *b = (const unsigned char *)right;
    for (size_t i = 0; i < length; ++i) {
        if (a[i] != b[i]) return a[i] < b[i] ? -1 : 1;
    }
    return 0;
}

size_t strlen(const char *text)
{
    size_t length = 0;
    if (text == NULL) return 0;
    while (text[length] != '\0') ++length;
    return length;
}
