/* Small freestanding SHA-256 implementation for trusted image identity checks. SPDX-License-Identifier: MIT. */
#ifndef HIOS_SHA256_H
#define HIOS_SHA256_H

#include <stddef.h>
#include <stdint.h>

#define HIOS_SHA256_DIGEST_BYTES 32u

/*
 * Compute SHA-256 without allocation or external dependencies.
 * Returns 0 on success and -1 for invalid pointers or an unrepresentable
 * bit length. data may be NULL only when length is zero.
 */
int hios_sha256_digest(const uint8_t *data, size_t length,
                       uint8_t digest[HIOS_SHA256_DIGEST_BYTES]);

#endif
