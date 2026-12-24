import struct
import unittest

from tools.verify_hios_child_elf import validate

ELF_HEADER = struct.Struct("<16sHHIQQQIHHHHHH")
PROGRAM_HEADER = struct.Struct("<IIQQQQQQ")
SECTION_HEADER = struct.Struct("<IIQQQQIIQQ")

def make_elf(code_flags=5, extra_phdr=None, section_type=0, rx_pages=1):
    ro_vaddr = 0x600000 + rx_pages * 0x1000
    data_vaddr = ro_vaddr + 0x1000
    ro_offset = 0x1000 + rx_pages * 0x1000
    data_offset = ro_offset + 0x1000
    phdrs = [
        (1, code_flags, 0x1000, 0x600000, 0, rx_pages * 0x1000, rx_pages * 0x1000, 0x1000),
        (1, 4, ro_offset, ro_vaddr, 0, 1, 1, 0x1000),
        (1, 6, data_offset, data_vaddr, 0, 1, 1, 0x1000),
        (0x6474E551, 6, 0, 0, 0, 0, 0, 16),
    ]
    if extra_phdr is not None:
        phdrs.append(extra_phdr)
    phoff = ELF_HEADER.size
    shoff = phoff + len(phdrs) * PROGRAM_HEADER.size
    shnum = 2 if section_type else 1
    data = bytearray(max(0x5001, data_offset + 0x1001))
    ident = b"\x7fELF" + bytes([2, 1, 1]) + bytes(9)
    ELF_HEADER.pack_into(data, 0, ident, 2, 62, 1, 0x600000,
                         phoff, shoff, 0, ELF_HEADER.size,
                         PROGRAM_HEADER.size, len(phdrs),
                         SECTION_HEADER.size, shnum, 0)
    for index, phdr in enumerate(phdrs):
        PROGRAM_HEADER.pack_into(data, phoff + index * PROGRAM_HEADER.size, *phdr)
    if section_type:
        SECTION_HEADER.pack_into(data, shoff + SECTION_HEADER.size,
                                 0, section_type, 0, 0, 0, 0, 0, 0, 0, 0)
    return bytes(data)

class ChildElfValidatorTests(unittest.TestCase):
    def test_rejects_non_elf(self):
        with self.assertRaisesRegex(ValueError, "truncated ELF header"):
            validate(b"not an elf")

    def test_rejects_bad_magic(self):
        data = bytearray(make_elf())
        data[0:4] = b"BAD!"
        with self.assertRaisesRegex(ValueError, "ELF64 little-endian"):
            validate(bytes(data))

    def test_accepts_separated_read_execute_and_write_segments(self):
        result = validate(make_elf())
        self.assertEqual(result["entry"], 0x600000)
        self.assertEqual(result["segments"], 3)

    def test_rejects_writable_executable_segment(self):
        with self.assertRaisesRegex(ValueError, "W\^X"):
            validate(make_elf(code_flags=7))

    def test_rejects_distinct_segments_sharing_one_page(self):
        # RX code and RO data have distinct file ranges but target one page.
        # Hardware permissions apply to the page, so page separation is required.
        data = bytearray(make_elf())
        phoff = ELF_HEADER.unpack_from(data)[5]
        values = list(PROGRAM_HEADER.unpack_from(data, phoff + PROGRAM_HEADER.size))
        values[3] = 0x600000
        PROGRAM_HEADER.pack_into(data, phoff + PROGRAM_HEADER.size, *values)
        with self.assertRaisesRegex(ValueError, "page-level W\\^X"):
            validate(bytes(data))

    def test_rejects_ro_segment_inside_second_rx_page(self):
        data = bytearray(make_elf(rx_pages=2))
        phoff = ELF_HEADER.unpack_from(data)[5]
        values = list(PROGRAM_HEADER.unpack_from(data, phoff + PROGRAM_HEADER.size))
        values[3] = 0x601000
        PROGRAM_HEADER.pack_into(data, phoff + PROGRAM_HEADER.size, *values)
        with self.assertRaisesRegex(ValueError, "page-level W\\^X"):
            validate(bytes(data))

    def test_rejects_duplicate_gnu_stack_headers(self):
        duplicate_stack = (0x6474E551, 7, 0, 0, 0, 0, 0, 16)
        with self.assertRaisesRegex(ValueError, "duplicate or executable GNU_STACK"):
            validate(make_elf(extra_phdr=duplicate_stack))

    def test_rejects_extra_load_segment(self):
        extra = (1, 4, 0x4000, 0x603000, 0, 1, 1, 0x1000)
        with self.assertRaisesRegex(ValueError, "exactly three PT_LOAD"):
            validate(make_elf(extra_phdr=extra))

    def test_accepts_eight_page_rx_segment(self):
        result = validate(make_elf(rx_pages=8))
        self.assertEqual(result["rx_pages"], 8)

    def test_rejects_rx_segment_over_eight_pages(self):
        with self.assertRaisesRegex(ValueError, "RX segment exceeds"):
            validate(make_elf(rx_pages=9))

    def test_rejects_multi_page_ro_segment(self):
        data = bytearray(make_elf())
        phoff = ELF_HEADER.unpack_from(data)[5]
        values = list(PROGRAM_HEADER.unpack_from(data, phoff + PROGRAM_HEADER.size))
        values[6] = 0x1001
        PROGRAM_HEADER.pack_into(data, phoff + PROGRAM_HEADER.size, *values)
        with self.assertRaisesRegex(ValueError, "RO/RW data segments"):
            validate(bytes(data))

    def test_rejects_tls_program_header(self):
        tls = (7, 4, 0, 0x603000, 0, 0, 0x1000, 0x1000)
        with self.assertRaisesRegex(ValueError, "forbidden program header"):
            validate(make_elf(extra_phdr=tls))

    def test_rejects_overlapping_header_tables(self):
        data = bytearray(make_elf())
        values = list(ELF_HEADER.unpack_from(data))
        values[6] = values[5] + PROGRAM_HEADER.size
        ELF_HEADER.pack_into(data, 0, *values)
        with self.assertRaisesRegex(ValueError, "tables overlap"):
            validate(bytes(data))

    def test_rejects_relocation_section(self):
        with self.assertRaisesRegex(ValueError, "relocation section"):
            validate(make_elf(section_type=4))

if __name__ == "__main__":
    unittest.main()
