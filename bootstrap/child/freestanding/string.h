/* Minimal freestanding string API used by the isolated VFS service. SPDX-License-Identifier: MIT. */
#ifndef HIOS_CHILD_STRING_H
#define HIOS_CHILD_STRING_H
#include <stddef.h>
void *memcpy(void *destination, const void *source, size_t length);
void *memmove(void *destination, const void *source, size_t length);
void *memset(void *destination, int value, size_t length);
int memcmp(const void *left, const void *right, size_t length);
int strcmp(const char *left, const char *right);
void *memchr(const void *memory, int value, size_t length);
size_t strlen(const char *text);
#endif
