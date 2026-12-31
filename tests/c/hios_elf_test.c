/* Host tests for the exact Bootstrap child ELF validator. SPDX-License-Identifier: MIT. */
#include "hios_elf.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define CHECK(x) do { ++checks; if (!(x)) { \
    fprintf(stderr, "FAIL line=%d: %s\n", __LINE__, #x); return 1; \
} } while (0)

typedef struct {
    uint8_t ident[16];
    uint16_t type, machine;
    uint32_t version;
    uint64_t entry, phoff, shoff;
    uint32_t flags;
    uint16_t ehsize, phentsize, phnum, shentsize, shnum, shstrndx;
} test_ehdr_t;

typedef struct {
    uint32_t type, flags;
    uint64_t offset, vaddr, paddr, filesz, memsz, align;
} test_phdr_t;

typedef struct {
    uint32_t name, type;
    uint64_t flags, addr, offset, size;
    uint32_t link, info;
    uint64_t addralign, entsize;
} test_shdr_t;

static unsigned checks;

static void put_phdr(uint8_t *data, uint16_t index, test_phdr_t ph)
{
    const size_t offset = sizeof(test_ehdr_t) +
                          (size_t)index * sizeof(test_phdr_t);
    memcpy(data + offset, &ph, sizeof(ph));
}

static test_phdr_t get_phdr(const uint8_t *data, uint16_t index)
{
    test_phdr_t ph;
    const size_t offset = sizeof(test_ehdr_t) +
                          (size_t)index * sizeof(test_phdr_t);
    memcpy(&ph, data + offset, sizeof(ph));
    return ph;
}

static void set_phdr(uint8_t *data, uint16_t index, test_phdr_t ph)
{
    put_phdr(data, index, ph);
}

static void make_valid_elf(uint8_t *data, size_t size)
{
    memset(data, 0, size);
    test_ehdr_t eh = {0};
    eh.ident[0] = 0x7f; eh.ident[1] = 'E'; eh.ident[2] = 'L'; eh.ident[3] = 'F';
    eh.ident[4] = 2; eh.ident[5] = 1; eh.ident[6] = 1;
    eh.type = 2; eh.machine = 62; eh.version = 1;
    eh.entry = UINT64_C(0x00600000);
    eh.phoff = sizeof(test_ehdr_t);
    eh.phnum = 4;
    eh.phentsize = sizeof(test_phdr_t);
    eh.shoff = eh.phoff + (uint64_t)eh.phnum * eh.phentsize;
    eh.shnum = 1;
    eh.shentsize = sizeof(test_shdr_t);
    eh.ehsize = sizeof(test_ehdr_t);
    memcpy(data, &eh, sizeof(eh));

    const test_phdr_t phdrs[4] = {
        {1, 5, 0x1000, 0x00600000, 0, 1, 0x2000, 0x1000},
        {1, 4, 0x2000, 0x0061a000, 0, 1, 1, 0x1000},
        {1, 6, 0x3000, 0x0061b000, 0, 1, 1, 0x1000},
        {UINT32_C(0x6474e551), 6, 0, 0, 0, 0, 0, 16}
    };
    for (uint16_t i = 0; i < 4; ++i) put_phdr(data, i, phdrs[i]);
    const test_shdr_t sh = {0};
    memcpy(data + (size_t)eh.shoff, &sh, sizeof(sh));
}

static hios_elf_status_t validate(uint8_t *data, size_t size)
{
    hios_elf_validation_result_t result = {0};
    return hios_elf_validate_child(data, size, 4096, &result);
}

int main(void)
{
    uint8_t data[0x5000];
    make_valid_elf(data, sizeof(data));
    hios_elf_validation_result_t result = {0};
    CHECK(hios_elf_validate_child(data, sizeof(data), 4096, &result) == HIOS_ELF_OK);
    CHECK(result.entry == UINT64_C(0x00600000));
    CHECK(result.load_segments == 3);
    CHECK(result.executable_pages == 2);

    CHECK(validate(data, sizeof(test_ehdr_t) - 1) == HIOS_ELF_TRUNCATED_HEADER);

    make_valid_elf(data, sizeof(data));
    data[0] = 0;
    CHECK(validate(data, sizeof(data)) == HIOS_ELF_BAD_IDENT);

    make_valid_elf(data, sizeof(data));
    test_phdr_t ph = get_phdr(data, 2);
    ph.vaddr = UINT64_C(0x00600000);
    set_phdr(data, 2, ph);
    CHECK(validate(data, sizeof(data)) == HIOS_ELF_BAD_LOAD_SEGMENT);

    make_valid_elf(data, sizeof(data));
    ph = get_phdr(data, 3);
    ph.flags |= 1u;
    set_phdr(data, 3, ph);
    CHECK(validate(data, sizeof(data)) == HIOS_ELF_BAD_STACK_HEADER);

    make_valid_elf(data, sizeof(data));
    test_ehdr_t eh;
    memcpy(&eh, data, sizeof(eh));
    eh.phnum = 5;
    eh.shoff = eh.phoff + (uint64_t)eh.phnum * eh.phentsize;
    memcpy(data, &eh, sizeof(eh));
    put_phdr(data, 4, get_phdr(data, 3));
    CHECK(validate(data, sizeof(data)) == HIOS_ELF_BAD_STACK_HEADER);

    make_valid_elf(data, sizeof(data));
    ph = get_phdr(data, 1);
    ph.vaddr++;
    set_phdr(data, 1, ph);
    CHECK(validate(data, sizeof(data)) == HIOS_ELF_BAD_LOAD_SEGMENT);

    make_valid_elf(data, sizeof(data));
    ph = get_phdr(data, 1);
    ph.memsz = 4097;
    set_phdr(data, 1, ph);
    CHECK(validate(data, sizeof(data)) == HIOS_ELF_BAD_LOAD_SEGMENT);

    make_valid_elf(data, sizeof(data));
    ph = get_phdr(data, 0);
    ph.memsz = 25u * 4096u;
    set_phdr(data, 0, ph);
    CHECK(validate(data, sizeof(data)) == HIOS_ELF_OK);

    make_valid_elf(data, sizeof(data));
    ph = get_phdr(data, 0);
    ph.memsz = 26u * 4096u;
    set_phdr(data, 0, ph);
    CHECK(validate(data, sizeof(data)) == HIOS_ELF_OK);

    make_valid_elf(data, sizeof(data));
    ph = get_phdr(data, 0);
    ph.memsz = 27u * 4096u;
    set_phdr(data, 0, ph);
    CHECK(validate(data, sizeof(data)) == HIOS_ELF_BAD_LOAD_SEGMENT);

    make_valid_elf(data, sizeof(data));
    ph = get_phdr(data, 0);
    ph.memsz = 8u * 4096u;
    set_phdr(data, 0, ph);
    CHECK(validate(data, sizeof(data)) == HIOS_ELF_OK);

    make_valid_elf(data, sizeof(data));
    ph = get_phdr(data, 0);
    ph.memsz = 13u * 4096u;
    set_phdr(data, 0, ph);
    CHECK(validate(data, sizeof(data)) == HIOS_ELF_OK);

    make_valid_elf(data, sizeof(data));
    ph = get_phdr(data, 0);
    ph.memsz = 14u * 4096u;
    set_phdr(data, 0, ph);
    CHECK(validate(data, sizeof(data)) == HIOS_ELF_OK);

    make_valid_elf(data, sizeof(data));
    ph = get_phdr(data, 0);
    ph.memsz = 23u * 4096u;
    set_phdr(data, 0, ph);
    CHECK(validate(data, sizeof(data)) == HIOS_ELF_OK);

    make_valid_elf(data, sizeof(data));
    ph = get_phdr(data, 0);
    ph.memsz = 24u * 4096u;
    set_phdr(data, 0, ph);
    CHECK(validate(data, sizeof(data)) == HIOS_ELF_OK);

    make_valid_elf(data, sizeof(data));
    ph = get_phdr(data, 1);
    ph.offset = sizeof(data);
    ph.filesz = 1;
    set_phdr(data, 1, ph);
    CHECK(validate(data, sizeof(data)) == HIOS_ELF_BAD_LOAD_SEGMENT);

    make_valid_elf(data, sizeof(data));
    test_shdr_t sh = {0};
    sh.type = 4;
    memcpy(&eh, data, sizeof(eh));
    memcpy(data + (size_t)eh.shoff, &sh, sizeof(sh));
    CHECK(validate(data, sizeof(data)) == HIOS_ELF_RELOCATION_PRESENT);

    make_valid_elf(data, sizeof(data));
    memcpy(&eh, data, sizeof(eh));
    eh.shoff = UINT64_MAX;
    memcpy(data, &eh, sizeof(eh));
    CHECK(validate(data, sizeof(data)) == HIOS_ELF_BAD_SECTION_HEADER_TABLE);

    make_valid_elf(data, sizeof(data));
    memcpy(&eh, data, sizeof(eh));
    eh.shoff = eh.phoff + sizeof(test_phdr_t);
    memcpy(data, &eh, sizeof(eh));
    CHECK(validate(data, sizeof(data)) == HIOS_ELF_BAD_PROGRAM_HEADER_TABLE);

    CHECK(hios_elf_validate_child(data, sizeof(data), 2048, &result) == HIOS_ELF_BAD_ARGUMENT);
    printf("HIOS_ELF_TEST_PASS checks=%u\n", checks);
    return 0;
}
