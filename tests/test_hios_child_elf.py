import struct
import unittest

from tools.verify_hios_child_elf import validate

class ChildElfValidatorTests(unittest.TestCase):
    def test_rejects_non_elf(self):
        with self.assertRaisesRegex(ValueError, "truncated ELF header"):
            validate(b"not an elf")

    def test_rejects_bad_magic(self):
        header = bytearray(64)
        struct.pack_into("<16sHHIQQQIHHHHHH", header, 0,
                         b"BAD!" + bytes(12), 2, 62, 1, 0x600000,
                         64, 0, 0, 64, 56, 1, 64, 1, 0)
        header.extend(bytes(56))
        with self.assertRaisesRegex(ValueError, "ELF64 little-endian"):
            validate(bytes(header))

if __name__ == "__main__":
    unittest.main()
