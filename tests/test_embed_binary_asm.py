#!/usr/bin/env python3
"""Regression tests for the immutable HIOS child ELF embedding snapshot."""
from __future__ import annotations

import hashlib
import re
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path


REPOSITORY_ROOT = Path(__file__).resolve().parents[1]
SCRIPT = REPOSITORY_ROOT / "bootstrap" / "embed_binary_asm.py"


class EmbedBinaryAsmTests(unittest.TestCase):
    def setUp(self) -> None:
        self.temp = tempfile.TemporaryDirectory()
        self.root = Path(self.temp.name)
        self.source = self.root / "source payload.elf"
        self.output = self.root / "generated" / "embedded payload.S"
        self.header = self.root / "generated" / "identity.h"
        self.payload = b"\\x7fELF\\x02\\x01HIOS test image\\x00" * 17
        self.source.write_bytes(self.payload)

    def tearDown(self) -> None:
        self.temp.cleanup()

    def _run(self) -> subprocess.CompletedProcess[str]:
        return subprocess.run(
            [sys.executable, str(SCRIPT), str(self.source),
             str(self.output), str(self.header)],
            check=False, capture_output=True, text=True,
        )

    def test_incbin_and_digest_reference_same_snapshot(self) -> None:
        result = self._run()
        self.assertEqual(result.returncode, 0, result.stderr)

        snapshot = self.output.with_suffix(".bin")
        self.assertEqual(snapshot.read_bytes(), self.payload)
        digest = hashlib.sha256(self.payload).digest()
        actual_values = bytes(
            int(value, 16)
            for value in re.findall(r"0x([0-9a-f]{2})u", self.header.read_text(encoding="utf-8"))
        )
        self.assertEqual(actual_values, digest)

        assembly = self.output.read_text(encoding="utf-8")
        escaped_snapshot = str(snapshot.resolve()).replace("\\", "\\\\").replace('"', '\\"')
        self.assertIn(f'.incbin "{escaped_snapshot}"', assembly)
        self.assertNotIn(str(self.source.resolve()), assembly)

        # Changing the original after generation cannot alter the artifact that
        # the assembler will include or the digest emitted in the header.
        self.source.write_bytes(b"changed after identity generation")
        self.assertEqual(snapshot.read_bytes(), self.payload)
        self.assertEqual(
            bytes(int(value, 16) for value in re.findall(
                r"0x([0-9a-f]{2})u",
                self.header.read_text(encoding="utf-8"),
            )),
            hashlib.sha256(snapshot.read_bytes()).digest(),
        )

    def test_empty_source_is_rejected_before_outputs_are_created(self) -> None:
        self.source.write_bytes(b"")
        result = self._run()
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("refusing to embed an empty binary", result.stderr)
        self.assertFalse(self.output.exists())
        self.assertFalse(self.header.exists())
        self.assertFalse(self.output.with_suffix(".bin").exists())

    def test_missing_source_is_rejected(self) -> None:
        self.source.unlink()
        result = self._run()
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("input binary does not exist", result.stderr)
        self.assertFalse(self.output.exists())
        self.assertFalse(self.header.exists())

    def test_invalid_argument_count_is_rejected(self) -> None:
        result = subprocess.run(
            [sys.executable, str(SCRIPT)],
            check=False, capture_output=True, text=True,
        )
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("usage:", result.stderr)


if __name__ == "__main__":
    unittest.main()
