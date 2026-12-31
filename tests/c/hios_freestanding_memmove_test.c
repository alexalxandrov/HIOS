/* HIOS freestanding memmove regression tests. SPDX-License-Identifier: MIT. */
#include "string.h"

#include <stddef.h>
#include <stdint.h>

static int bytes_equal(
    const unsigned char *left, const unsigned char *right, size_t length)
{
    for (size_t i = 0u; i < length; ++i)
        if (left[i] != right[i]) return 0;
    return 1;
}

int main(void)
{
    unsigned char overlap_forward[8] = {0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u};
    const unsigned char expected_forward[6] = {2u, 3u, 4u, 5u, 6u, 7u};
    memmove(overlap_forward, overlap_forward + 2u, 6u);
    if (!bytes_equal(overlap_forward, expected_forward, 6u)) return 1;

    unsigned char overlap_backward[8] = {0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u};
    const unsigned char expected_backward[8] = {
        0u, 1u, 0u, 1u, 2u, 3u, 4u, 5u
    };
    memmove(overlap_backward + 2u, overlap_backward, 6u);
    if (!bytes_equal(overlap_backward, expected_backward, 8u)) return 2;

    const unsigned char source[4] = {9u, 8u, 7u, 6u};
    unsigned char destination[4] = {0u, 0u, 0u, 0u};
    memmove(destination, source, sizeof(source));
    if (!bytes_equal(destination, source, sizeof(source))) return 3;

    unsigned char adjacent[8] = {1u, 2u, 3u, 4u, 0u, 0u, 0u, 0u};
    const unsigned char expected_adjacent[8] = {1u, 2u, 3u, 4u, 1u, 2u, 3u, 4u};
    memmove(adjacent + 4u, adjacent, 4u);
    if (!bytes_equal(adjacent, expected_adjacent, sizeof(adjacent))) return 4;

    unsigned char unchanged[4] = {1u, 2u, 3u, 4u};
    memmove(unchanged + 1u, unchanged, 0u);
    const unsigned char expected_unchanged[4] = {1u, 2u, 3u, 4u};
    if (!bytes_equal(unchanged, expected_unchanged, sizeof(unchanged))) return 5;

    return 0;
}
