/* Bounded validator for the embedded HIOS child ELF. SPDX-License-Identifier: MIT. */
#ifndef HIOS_ELF_H
#define HIOS_ELF_H

#include <stddef.h>
#include <stdint.h>

typedef enum {
    HIOS_ELF_OK = 0,
    HIOS_ELF_BAD_ARGUMENT,
    HIOS_ELF_TRUNCATED_HEADER,
    HIOS_ELF_BAD_IDENT,
    HIOS_ELF_BAD_HEADER,
    HIOS_ELF_BAD_PROGRAM_HEADER_TABLE,
    HIOS_ELF_BAD_SECTION_HEADER_TABLE,
    HIOS_ELF_FORBIDDEN_PROGRAM_HEADER,
    HIOS_ELF_BAD_STACK_HEADER,
    HIOS_ELF_BAD_LOAD_SEGMENT,
    HIOS_ELF_DUPLICATE_LOAD_PAGE,
    HIOS_ELF_BAD_SEGMENT_LAYOUT,
    HIOS_ELF_RELOCATION_PRESENT,
    HIOS_ELF_BAD_ENTRY
} hios_elf_status_t;

typedef struct {
    uint64_t entry;
    uint16_t load_segments;
    uint16_t executable_pages;
} hios_elf_validation_result_t;

hios_elf_status_t hios_elf_validate_child(
    const uint8_t *data,
    size_t size,
    size_t page_size,
    hios_elf_validation_result_t *result);

const char *hios_elf_status_string(hios_elf_status_t status);

#endif
