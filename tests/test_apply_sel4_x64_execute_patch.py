"""Tests for safe filesystem confinement in the pinned seL4 patch tool."""
from __future__ import annotations

import tempfile
import unittest
from pathlib import Path

from tools.apply_sel4_x64_execute_patch import resolve_patch_target


class ResolvePatchTargetTests(unittest.TestCase):
    def setUp(self) -> None:
        self.temp = tempfile.TemporaryDirectory()
        self.base = Path(self.temp.name)
        self.root = self.base / "sel4"
        self.root.mkdir()

    def tearDown(self) -> None:
        self.temp.cleanup()

    def test_resolves_regular_file_inside_root(self) -> None:
        target = self.root / "src" / "arch" / "x86" / "64" / "kernel"
        target.mkdir(parents=True)
        source = target / "vspace.c"
        source.write_text("int safe_source;\n", encoding="utf-8")

        self.assertEqual(
            resolve_patch_target(self.root, "src/arch/x86/64/kernel/vspace.c"),
            source.resolve(),
        )

    def test_rejects_parent_traversal(self) -> None:
        outside = self.base / "outside.c"
        outside.write_text("do not overwrite\n", encoding="utf-8")

        with self.assertRaisesRegex(RuntimeError, "safe relative path"):
            resolve_patch_target(self.root, "../outside.c")

        self.assertEqual(outside.read_text(encoding="utf-8"), "do not overwrite\n")

    def test_rejects_file_symlink(self) -> None:
        outside = self.base / "outside.c"
        outside.write_text("do not overwrite\n", encoding="utf-8")
        link = self.root / "target.c"
        link.symlink_to(outside)

        with self.assertRaisesRegex(RuntimeError, "symlink"):
            resolve_patch_target(self.root, "target.c")

        self.assertEqual(outside.read_text(encoding="utf-8"), "do not overwrite\n")

    def test_rejects_directory_symlink_escape(self) -> None:
        outside = self.base / "outside"
        outside.mkdir()
        target = outside / "target.c"
        target.write_text("do not overwrite\n", encoding="utf-8")
        (self.root / "include").symlink_to(outside, target_is_directory=True)

        with self.assertRaisesRegex(RuntimeError, "symlink"):
            resolve_patch_target(self.root, "include/target.c")

        self.assertEqual(target.read_text(encoding="utf-8"), "do not overwrite\n")

    def test_rejects_missing_targets(self) -> None:
        with self.assertRaisesRegex(RuntimeError, "escapes or is missing"):
            resolve_patch_target(self.root, "missing.c")


if __name__ == "__main__":
    unittest.main()
