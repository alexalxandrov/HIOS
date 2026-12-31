"""Compile and run the exact C state-ledger module used by the child ELF."""
from __future__ import annotations
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path
ROOT = Path(__file__).resolve().parents[1]
class SupervisorStateLedgerTests(unittest.TestCase):
    def test_c_state_ledger_contract(self) -> None:
        compiler = shutil.which('cc')
        self.assertIsNotNone(compiler, 'C compiler is required for supervisor state tests')
        with tempfile.TemporaryDirectory(prefix='hios-supervisor-state-') as directory:
            executable = Path(directory) / 'supervisor-state-test'
            command = [compiler, '-std=c11', '-Wall', '-Wextra', '-Werror', '-I', str(ROOT / 'bootstrap/include'), str(ROOT / 'bootstrap/child/hios_supervisor_state.c'), str(ROOT / 'tests/c/hios_supervisor_state_test.c'), '-o', str(executable)]
            built = subprocess.run(command, cwd=ROOT, text=True, capture_output=True, timeout=30, check=False)
            self.assertEqual(built.returncode, 0, msg=built.stdout + built.stderr)
            result = subprocess.run([str(executable)], cwd=ROOT, text=True, capture_output=True, timeout=10, check=False)
            self.assertEqual(result.returncode, 0, msg=result.stdout + result.stderr)
            self.assertIn('HIOS_SUPERVISOR_STATE_TEST_PASS', result.stdout)
            self.assertIn('HIOS_SUPERVISOR_DISPLAY_LIFECYCLE_TEST_PASS', result.stdout)
            self.assertIn('HIOS_SUPERVISOR_STALE_GENERATION_QUEUE_TEST_PASS', result.stdout)
if __name__ == '__main__': unittest.main()
