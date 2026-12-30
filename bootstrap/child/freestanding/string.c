/* Minimal freestanding implementations for child service images. SPDX-License-Identifier: MIT. */
#include "string.h"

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
    if (out < in || out >= in + length) {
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
