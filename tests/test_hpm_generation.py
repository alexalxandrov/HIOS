from __future__ import annotations
import tempfile
import unicodedata
import unittest
from pathlib import Path
from tools.hpm_generation import GenerationError, activate_existing_generation, publish_generation, recover

class HPMGenerationTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.root = Path(self.temp.name)
        self.a = {"bin/init": b"version one", "etc/system.conf": b"mode=debug\n"}
        self.b = {"bin/init": b"version two", "etc/system.conf": b"mode=debug\n", "share/release.txt": b"second"}
        publish_generation(self.root, "gen-0001", self.a)
    def tearDown(self):
        self.temp.cleanup()
    def test_crash_before_pointer_commit_keeps_old(self):
        def fail(point):
            if point == "after_generation_durable":
                raise RuntimeError("simulated crash before commit")
        with self.assertRaisesRegex(RuntimeError, "before commit"):
            publish_generation(self.root, "gen-0002", self.b, fault_injector=fail)
        self.assertEqual(recover(self.root), "gen-0001")
    def test_crash_after_pointer_commit_keeps_new(self):
        def fail(point):
            if point == "after_pointer_switch":
                raise RuntimeError("simulated crash after commit")
        with self.assertRaisesRegex(RuntimeError, "after commit"):
            publish_generation(self.root, "gen-0002", self.b, fault_injector=fail)
        self.assertEqual(recover(self.root), "gen-0002")
    def test_publish_and_explicit_rollback(self):
        self.assertEqual(publish_generation(self.root, "gen-0002", self.b), "gen-0002")
        self.assertEqual(activate_existing_generation(self.root, "gen-0001"), "gen-0001")
        self.assertEqual(recover(self.root), "gen-0001")
    def test_rejects_traversal_and_absolute_path(self):
        with self.assertRaisesRegex(GenerationError, "unsafe"):
            publish_generation(self.root, "gen-0003", {"../escape": b"x"})
        with self.assertRaisesRegex(GenerationError, "unsafe"):
            publish_generation(self.root, "gen-0004", {"/absolute": b"x"})
    def test_rejects_non_nfc_path(self):
        with self.assertRaisesRegex(GenerationError, "non-NFC"):
            publish_generation(self.root, "gen-0007", {unicodedata.normalize("NFD", "café.txt"): b"x"})

    def test_generation_is_immutable(self):
        with self.assertRaisesRegex(GenerationError, "already exists"):
            publish_generation(self.root, "gen-0001", self.b)
    def test_corrupt_active_file_fails_closed(self):
        target = self.root / "generations" / "gen-0001" / "etc" / "system.conf"
        target.write_bytes(b"tampered")
        with self.assertRaisesRegex(GenerationError, "integrity mismatch"):
            recover(self.root)
    def test_symlinked_parent_fails_closed(self):
        target = self.root / "generations" / "gen-0001" / "etc"
        saved = self.root / "saved-etc"
        target.rename(saved)
        target.symlink_to(saved, target_is_directory=True)
        with self.assertRaisesRegex(GenerationError, "symlink"):
            recover(self.root)
    def test_only_abandoned_staging_is_removed(self):
        staging = self.root / "generations" / ".gen-0009.staging-crash"
        staging.mkdir()
        (staging / "partial").write_bytes(b"partial")
        self.assertEqual(recover(self.root), "gen-0001")
        self.assertFalse(staging.exists())
        self.assertTrue((self.root / "generations" / "gen-0001").is_dir())

if __name__ == "__main__":
    unittest.main()
