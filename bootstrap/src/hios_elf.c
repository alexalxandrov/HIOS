/* Bounded ELF64 child-image validator. SPDX-License-Identifier: MIT. */
#include "hios_elf.h"

#include <stdbool.h>
#include <string.h>

#define HIOS_ELF_HEADER_SIZE 64u
#define HIOS_ELF_PROGRAM_HEADER_SIZE 56u
#define HIOS_ELF_SECTION_HEADER_SIZE 64u
#define HIOS_ELF_MAX_PROGRAM_HEADERS 16u
#define HIOS_ELF_MAX_SECTION_HEADERS 128u
#define HIOS_ELF_MAX_RX_PAGES 13u
#define HIOS_ELF_CHILD_BASE UINT64_C(0x00600000)
#define HIOS_ELF_CHILD_RODATA_BASE UINT64_C(0x0060d000)
#define HIOS_ELF_CHILD_DATA_BASE UINT64_C(0x0060e000)
#define HIOS_ELF_CHILD_END UINT64_C(0x00610000)
#define HIOS_ELF_PT_LOAD 1u
#define HIOS_ELF_PT_DYNAMIC 2u
#define HIOS_ELF_PT_INTERP 3u
#define HIOS_ELF_PT_TLS 7u
#define HIOS_ELF_PT_GNU_STACK UINT32_C(0x6474e551)
#define HIOS_ELF_PF_X 1u
#define HIOS_ELF_PF_W 2u
#define HIOS_ELF_PF_R 4u
#define HIOS_ELF_SHT_RELA 4u
#define HIOS_ELF_SHT_REL 9u

typedef struct {
    uint8_t ident[16];
    uint16_t type;
    uint16_t machine;
    uint32_t version;
    uint64_t entry;
    uint64_t phoff;
    uint64_t shoff;
    uint32_t flags;
    uint16_t ehsize;
    uint16_t phentsize;
    uint16_t phnum;
    uint16_t shentsize;
    uint16_t shnum;
    uint16_t shstrndx;
} hios_elf64_ehdr_t;

typedef struct {
    uint32_t type;
    uint32_t flags;
    uint64_t offset;
    uint64_t vaddr;
    uint64_t paddr;
    uint64_t filesz;
    uint64_t memsz;
    uint64_t align;
} hios_elf64_phdr_t;

_Static_assert(sizeof(hios_elf64_ehdr_t) == HIOS_ELF_HEADER_SIZE,
               "ELF64 header layout must match the wire format");
_Static_assert(sizeof(hios_elf64_phdr_t) == HIOS_ELF_PROGRAM_HEADER_SIZE,
               "ELF64 program header layout must match the wire format");

static bool range_fits(size_t total, uint64_t offset, size_t count, size_t item_size)
{
    if (offset > (uint64_t)total) {
        return false;
    }
    const size_t start = (size_t)offset;
    return count <= (total - start) / item_size;
}

hios_elf_status_t hios_elf_validate_child(
    const uint8_t *data,
    size_t size,
    size_t page_size,
    hios_elf_validation_result_t *result)
{
    if (data == NULL || result == NULL || page_size != 4096u) {
        return HIOS_ELF_BAD_ARGUMENT;
    }
    if (size < HIOS_ELF_HEADER_SIZE) {
        return HIOS_ELF_TRUNCATED_HEADER;
    }

    hios_elf64_ehdr_t header;
    memcpy(&header, data, sizeof(header));
    if (header.ident[0] != 0x7f || header.ident[1] != 'E' ||
        header.ident[2] != 'L' || header.ident[3] != 'F' ||
        header.ident[4] != 2 || header.ident[5] != 1 ||
        header.ident[6] != 1) {
        return HIOS_ELF_BAD_IDENT;
    }
    if (header.type != 2 || header.machine != 62 || header.version != 1 ||
        header.ehsize != HIOS_ELF_HEADER_SIZE ||
        header.phentsize != HIOS_ELF_PROGRAM_HEADER_SIZE) {
        return HIOS_ELF_BAD_HEADER;
    }
    if (header.phnum == 0 || header.phnum > HIOS_ELF_MAX_PROGRAM_HEADERS ||
        !range_fits(size, header.phoff, header.phnum, HIOS_ELF_PROGRAM_HEADER_SIZE)) {
        return HIOS_ELF_BAD_PROGRAM_HEADER_TABLE;
    }
    if (header.shnum == 0 || header.shnum > HIOS_ELF_MAX_SECTION_HEADERS ||
        header.shentsize != HIOS_ELF_SECTION_HEADER_SIZE ||
        !range_fits(size, header.shoff, header.shnum, HIOS_ELF_SECTION_HEADER_SIZE)) {
        return HIOS_ELF_BAD_SECTION_HEADER_TABLE;
    }
    const uint64_t ph_table_end =
        header.phoff + (uint64_t)header.phnum * HIOS_ELF_PROGRAM_HEADER_SIZE;
    const uint64_t sh_table_end =
        header.shoff + (uint64_t)header.shnum * HIOS_ELF_SECTION_HEADER_SIZE;
    if (header.phoff < HIOS_ELF_HEADER_SIZE ||
        header.shoff < HIOS_ELF_HEADER_SIZE ||
        (header.phoff < sh_table_end && header.shoff < ph_table_end)) {
        return HIOS_ELF_BAD_PROGRAM_HEADER_TABLE;
    }

    uint64_t load_page_starts[3] = {0u, 0u, 0u};
    uint64_t load_page_ends[3] = {0u, 0u, 0u};
    uint16_t load_count = 0u;
    uint16_t rx_count = 0u, ro_count = 0u, rw_count = 0u;
    uint16_t rx_pages = 0u;
    bool entry_is_executable = false;
    bool stack_seen = false;

    for (uint16_t i = 0; i < header.phnum; ++i) {
        hios_elf64_phdr_t ph;
        const size_t offset = (size_t)header.phoff +
                              (size_t)i * HIOS_ELF_PROGRAM_HEADER_SIZE;
        memcpy(&ph, data + offset, sizeof(ph));

        if (ph.type == HIOS_ELF_PT_DYNAMIC || ph.type == HIOS_ELF_PT_INTERP ||
            ph.type == HIOS_ELF_PT_TLS) {
            return HIOS_ELF_FORBIDDEN_PROGRAM_HEADER;
        }
        if (ph.type == HIOS_ELF_PT_GNU_STACK) {
            if (stack_seen || (ph.flags & HIOS_ELF_PF_X) != 0u) {
                return HIOS_ELF_BAD_STACK_HEADER;
            }
            stack_seen = true;
        }
        if (ph.type != HIOS_ELF_PT_LOAD) {
            continue;
        }

        if (load_count >= 3u || ph.filesz > ph.memsz || ph.memsz == 0u ||
            ph.vaddr < HIOS_ELF_CHILD_BASE ||
            ph.vaddr >= HIOS_ELF_CHILD_END ||
            (ph.vaddr & ((uint64_t)page_size - 1u)) != 0u ||
            ph.align != page_size ||
            (ph.offset & ((uint64_t)page_size - 1u)) != 0u ||
            ph.offset > (uint64_t)size ||
            ph.filesz > (uint64_t)size - ph.offset ||
            ph.memsz > UINT64_MAX - ph.vaddr ||
            ph.vaddr + ph.memsz > HIOS_ELF_CHILD_END ||
            ph.vaddr + ph.memsz > UINT64_MAX - ((uint64_t)page_size - 1u)) {
            return HIOS_ELF_BAD_LOAD_SEGMENT;
        }

        const uint64_t page_start = ph.vaddr;
        const uint64_t byte_end = ph.vaddr + ph.memsz;
        const uint64_t page_end =
            (byte_end + (uint64_t)page_size - 1u) &
            ~((uint64_t)page_size - 1u);
        const uint64_t page_count = (page_end - page_start) / page_size;
        if (page_count == 0u) {
            return HIOS_ELF_BAD_LOAD_SEGMENT;
        }

        if (ph.flags == (HIOS_ELF_PF_R | HIOS_ELF_PF_X)) {
            if (ph.vaddr != HIOS_ELF_CHILD_BASE ||
                page_count > HIOS_ELF_MAX_RX_PAGES) {
                return HIOS_ELF_BAD_LOAD_SEGMENT;
            }
            rx_pages = (uint16_t)page_count;
            ++rx_count;
            if (header.entry >= ph.vaddr && header.entry < byte_end) {
                entry_is_executable = true;
            }
        } else if (ph.flags == HIOS_ELF_PF_R) {
            if (ph.vaddr != HIOS_ELF_CHILD_RODATA_BASE ||
                page_count != 1u) {
                return HIOS_ELF_BAD_LOAD_SEGMENT;
            }
            ++ro_count;
        } else if (ph.flags == (HIOS_ELF_PF_R | HIOS_ELF_PF_W)) {
            if (ph.vaddr != HIOS_ELF_CHILD_DATA_BASE ||
                page_count != 1u) {
                return HIOS_ELF_BAD_LOAD_SEGMENT;
            }
            ++rw_count;
        } else {
            return HIOS_ELF_BAD_LOAD_SEGMENT;
        }

        for (uint16_t j = 0; j < load_count; ++j) {
            if (page_start < load_page_ends[j] &&
                load_page_starts[j] < page_end) {
                return HIOS_ELF_DUPLICATE_LOAD_PAGE;
            }
        }
        load_page_starts[load_count] = page_start;
        load_page_ends[load_count] = page_end;
        ++load_count;
    }

    if (!stack_seen) {
        return HIOS_ELF_BAD_STACK_HEADER;
    }
    if (load_count != 3 || rx_count != 1 || ro_count != 1 || rw_count != 1) {
        return HIOS_ELF_BAD_SEGMENT_LAYOUT;
    }

    for (uint16_t i = 0; i < header.shnum; ++i) {
        const size_t offset = (size_t)header.shoff +
                              (size_t)i * HIOS_ELF_SECTION_HEADER_SIZE + 4u;
        uint32_t section_type;
        memcpy(&section_type, data + offset, sizeof(section_type));
        if (section_type == HIOS_ELF_SHT_RELA || section_type == HIOS_ELF_SHT_REL) {
            return HIOS_ELF_RELOCATION_PRESENT;
        }
    }

    if (!entry_is_executable || header.entry != HIOS_ELF_CHILD_BASE) {
        return HIOS_ELF_BAD_ENTRY;
    }

    result->entry = header.entry;
    result->load_segments = load_count;
    result->executable_pages = rx_pages;
    return HIOS_ELF_OK;
}

const char *hios_elf_status_string(hios_elf_status_t status)
{
    static const char *const names[] = {
        "ok", "bad_argument", "truncated_header", "bad_ident", "bad_header",
        "bad_program_header_table", "bad_section_header_table",
        "forbidden_program_header", "bad_stack_header", "bad_load_segment",
        "duplicate_load_page", "bad_segment_layout", "relocation_present",
        "bad_entry"
    };
    const size_t count = sizeof(names) / sizeof(names[0]);
    return (unsigned)status < count ? names[status] : "unknown";
}
