#!/usr/bin/env python3
"""Tests for the read-only seL4 X64 build evidence collector."""
from __future__ import annotations

import subprocess
import tempfile
import unittest
from pathlib import Path

SCRIPT = Path(__file__).resolve().parents[1] / "tools" / "capture-sel4-x64-build-evidence.sh"


class CaptureEvidenceTests(unittest.TestCase):
    def setUp(self) -> None:
        self.temp = tempfile.TemporaryDirectory()
        self.root = Path(self.temp.name)
        self.build = self.root / "build"
        self.build.mkdir()
        self.out = self.root / "evidence"

    def tearDown(self) -> None:
        self.temp.cleanup()

    def create_build(self, fastpath: bool) -> None:
        (self.build / "CMakeCache.txt").write_text(
            "KernelVerificationBuild:BOOL=ON\n"
            f"KernelFastpath:BOOL={'ON' if fastpath else 'OFF'}\n"
            "KernelMaxNumNodes:STRING=1\n"
            "KernelX86MicroArch:STRING=nehalem\n",
            encoding="utf-8",
        )
        generated = self.build / "generated"
        generated.mkdir(exist_ok=True)
        header = "#define CONFIG_VERIFICATION_BUILD 1\n"
        if fastpath:
            header += "#define CONFIG_FASTPATH 1\n"
        (generated / "config.h").write_text(header, encoding="utf-8")
        preprocessed = (
            "fastpath_call(cptr, msgInfo);\n"
            "fastpath_reply_recv(cptr, msgInfo);\n"
            if fastpath
            else "slowpath(syscall);\n"
        )
        (self.build / "kernel_all_pp.c").write_text(preprocessed, encoding="utf-8")
        (self.build / "kernel.elf").write_bytes(b"test-kernel-elf")

    def run_capture(self) -> subprocess.CompletedProcess[str]:
        return subprocess.run(
            ["bash", str(SCRIPT), str(self.build), str(self.out)],
            capture_output=True,
            text=True,
            timeout=10,
            check=False,
        )

    def test_upstream_fastpath_enabled_evidence(self) -> None:
        self.create_build(fastpath=True)
        result = self.run_capture()
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        report = (self.out / "report.txt").read_text(encoding="utf-8")
        self.assertIn("KernelFastpath:BOOL=ON", report)
        self.assertIn("KernelX86MicroArch:STRING=nehalem", report)
        self.assertIn("fastpath_call call site: present", report)
        self.assertIn("fastpath_reply_recv call site: present", report)
        self.assertTrue((self.out / "files/kernel.elf").is_file())

    def test_fastpath_disabled_comparison_evidence(self) -> None:
        self.create_build(fastpath=False)
        result = self.run_capture()
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        report = (self.out / "report.txt").read_text(encoding="utf-8")
        self.assertIn("KernelFastpath:BOOL=OFF", report)
        self.assertIn("KernelX86MicroArch:STRING=nehalem", report)
        self.assertIn("fastpath_call call site: absent", report)
        self.assertIn("fastpath_reply_recv call site: absent", report)

    def test_missing_kernel_elf_fails_closed(self) -> None:
        self.create_build(fastpath=True)
        (self.build / "kernel.elf").unlink()
        result = self.run_capture()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("kernel.elf was not captured", result.stderr)

    def test_missing_cmake_cache_is_rejected(self) -> None:
        result = self.run_capture()
        self.assertEqual(result.returncode, 2, result.stdout + result.stderr)
        self.assertIn("CMakeCache.txt missing", result.stderr)


if __name__ == "__main__":
    unittest.main()
