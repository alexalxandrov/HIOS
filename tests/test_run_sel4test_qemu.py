#!/usr/bin/env python3
"""Regression tests for the interactive seL4Test QEMU CI wrapper."""
from __future__ import annotations

import subprocess
import sys
import tempfile
import textwrap
import unittest
from pathlib import Path

WRAPPER = Path(__file__).resolve().parents[1] / "tools" / "run-sel4test-qemu.py"


def write_simulate(directory: Path, body: str) -> None:
    script = directory / "simulate"
    script.write_text(
        "#!/usr/bin/env python3\n" + textwrap.dedent(body),
        encoding="utf-8",
    )
    script.chmod(0o755)


class QemuWrapperTests(unittest.TestCase):
    def run_wrapper(self, directory: Path, *args: str) -> subprocess.CompletedProcess[str]:
        return subprocess.run(
            [sys.executable, str(WRAPPER), *args],
            cwd=directory,
            capture_output=True,
            text=True,
            timeout=8,
            check=False,
        )

    def test_success_marker_closes_qemu_and_returns_zero(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            directory = Path(tmp)
            write_simulate(
                directory,
                """
                import os, time
                os.write(1, b"All is well ")
                time.sleep(0.05)
                os.write(1, b"in the universe\\r\\n")
                while True:
                    data = os.read(0, 64)
                    if b"\\x01x" in data:
                        break
                """,
            )
            result = self.run_wrapper(directory, "--timeout", "3", "--exit-grace", "2")
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("SUCCESS marker observed", result.stdout)
            self.assertIn("PASS: seL4Test success marker observed", result.stdout)

    def test_missing_marker_times_out_and_terminates_simulator(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            directory = Path(tmp)
            write_simulate(
                directory,
                """
                import time
                print("still running", flush=True)
                time.sleep(30)
                """,
            )
            result = self.run_wrapper(directory, "--timeout", "0.3", "--exit-grace", "1")
            self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
            self.assertIn("success marker not seen", result.stdout)

    def test_early_exit_without_marker_is_failure(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            directory = Path(tmp)
            write_simulate(directory, "print('boot failed', flush=True)\n")
            result = self.run_wrapper(directory, "--timeout", "3")
            self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
            self.assertIn("before the success marker", result.stderr)

    def test_nonzero_qemu_exit_after_marker_is_failure(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            directory = Path(tmp)
            write_simulate(
                directory,
                """
                import os, sys
                os.write(1, b"All is well in the universe\\r\\n")
                while True:
                    data = os.read(0, 64)
                    if b"\\x01x" in data:
                        break
                sys.exit(7)
                """,
            )
            result = self.run_wrapper(directory, "--timeout", "3", "--exit-grace", "2")
            self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
            self.assertIn("exited with status 7", result.stderr)


if __name__ == "__main__":
    unittest.main()
