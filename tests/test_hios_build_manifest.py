#!/usr/bin/env python3
"""Tests for exact-commit HIOS UEFI build provenance manifests."""
from __future__ import annotations

import hashlib
import json
import os
import sys
import tempfile
import unittest
from unittest.mock import patch
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from tools.hios_build_manifest import (
    BOOTSTRAP_WORKFLOW_NAME,
    ManifestError,
    create_manifest,
    sha256_file,
    write_manifest,
)

SOURCE_SHA = "0123456789abcdef0123456789abcdef01234567"
WORKFLOW_SHA = "abcdef0123456789abcdef0123456789abcdef01"
REQUIRED_FILES = (
    "BOOTX64.EFI",
    "kernel.elf",
    "hios-rootserver",
    "grub-early.cfg",
    "grub.cfg",
    "hios-uefi-usb.img",
)


class HIOSBuildManifestTests(unittest.TestCase):
    def setUp(self) -> None:
        self.temp = tempfile.TemporaryDirectory()
        self.root = Path(self.temp.name)
        for name in REQUIRED_FILES:
            (self.root / name).write_bytes(("fixture:" + name).encode("ascii"))
        (self.root / "bootstrap-run-identity.json").write_text(
            json.dumps({
                "id": 12345,
                "name": BOOTSTRAP_WORKFLOW_NAME,
                "event": "push",
                "status": "completed",
                "conclusion": "success",
                "head_branch": "main",
                "head_sha": SOURCE_SHA,
                "created_at": "2026-12-23T20:00:00Z",
            }),
            encoding="utf-8",
        )
        (self.root / "uefi-tool-versions.txt").write_text(
            "grub-install 2.12\nqemu 8.2\n", encoding="utf-8"
        )
        (self.root / "image-validation.txt").write_text(
            "HIOS_UEFI_IMAGE_VALID bytes=134217728 disk_sectors=262144\n",
            encoding="utf-8",
        )
        self._write_sums()

    def tearDown(self) -> None:
        self.temp.cleanup()

    def _write_sums(self) -> None:
        lines = []
        for name in REQUIRED_FILES:
            lines.append(f"{sha256_file(self.root / name)}  {name}")
        (self.root / "SHA256SUMS").write_text("\n".join(lines) + "\n", encoding="ascii")

    def _create(self):
        return create_manifest(
            self.root,
            repository="alexalxandrov/HIOS",
            source_commit=SOURCE_SHA,
            workflow_commit=WORKFLOW_SHA,
            git_ref="refs/heads/main",
            workflow_run_id="67890",
            workflow_run_attempt="2",
        )

    def test_manifest_binds_image_hash_and_source_commit(self) -> None:
        manifest = self._create()
        self.assertEqual(manifest["schema"], "hios-uefi-build-manifest/v1")
        self.assertEqual(manifest["source"]["bootstrap_commit"], SOURCE_SHA)
        self.assertEqual(manifest["source"]["workflow_commit"], WORKFLOW_SHA)
        self.assertEqual(manifest["bootstrap_input"]["head_sha"], SOURCE_SHA)
        self.assertEqual(
            manifest["image"]["sha256"],
            sha256_file(self.root / "hios-uefi-usb.img"),
        )
        self.assertEqual(manifest["image"]["bytes"], (self.root / "hios-uefi-usb.img").stat().st_size)

    def test_manifest_contains_every_component_in_sha256sums(self) -> None:
        manifest = self._create()
        names = {entry["filename"] for entry in manifest["components"]}
        self.assertEqual(names, set(REQUIRED_FILES))

    def test_write_manifest_emits_a_verifiable_detached_checksum(self) -> None:
        manifest_path, checksum_path = write_manifest(
            self.root,
            repository="alexalxandrov/HIOS",
            source_commit=SOURCE_SHA,
            workflow_commit=WORKFLOW_SHA,
            git_ref="refs/heads/main",
            workflow_run_id="67890",
            workflow_run_attempt="2",
        )
        expected = hashlib.sha256(manifest_path.read_bytes()).hexdigest()
        self.assertEqual(
            checksum_path.read_text(encoding="ascii"),
            f"{expected}  BUILD-MANIFEST.json\n",
        )

    def test_manifest_outputs_replace_symlinks_without_following_them(self) -> None:
        kernel_path = self.root / "kernel.elf"
        grub_path = self.root / "grub.cfg"
        kernel_before = kernel_path.read_bytes()
        grub_before = grub_path.read_bytes()
        manifest_path = self.root / "BUILD-MANIFEST.json"
        checksum_path = self.root / "BUILD-MANIFEST.sha256"
        manifest_path.symlink_to(kernel_path.name)
        checksum_path.symlink_to(grub_path.name)

        written_manifest, written_checksum = write_manifest(
            self.root,
            repository="alexalxandrov/HIOS",
            source_commit=SOURCE_SHA,
            workflow_commit=WORKFLOW_SHA,
            git_ref="refs/heads/main",
            workflow_run_id="67890",
            workflow_run_attempt="2",
        )

        self.assertEqual(kernel_path.read_bytes(), kernel_before)
        self.assertEqual(grub_path.read_bytes(), grub_before)
        self.assertFalse(written_manifest.is_symlink())
        self.assertFalse(written_checksum.is_symlink())
        expected = hashlib.sha256(written_manifest.read_bytes()).hexdigest()
        self.assertEqual(
            written_checksum.read_text(encoding="ascii"),
            f"{expected}  BUILD-MANIFEST.json\n",
        )

    def test_symlinked_sha256sums_is_rejected(self) -> None:
        sums_path = self.root / "SHA256SUMS"
        target = self.root / "checksums-copy.txt"
        target.write_text(sums_path.read_text(encoding="ascii"), encoding="ascii")
        sums_path.unlink()
        sums_path.symlink_to(target.name)
        with self.assertRaisesRegex(ManifestError, "SHA256SUMS is not a regular file"):
            self._create()

    def test_symlinked_bootstrap_identity_is_rejected(self) -> None:
        identity_path = self.root / "bootstrap-run-identity.json"
        target = self.root / "identity-copy.json"
        target.write_bytes(identity_path.read_bytes())
        identity_path.unlink()
        identity_path.symlink_to(target.name)
        with self.assertRaisesRegex(ManifestError, "bootstrap run identity is not a regular file"):
            self._create()

    def test_sha256sums_symlink_swap_immediately_before_open_is_rejected(self) -> None:
        sums_path = self.root / "SHA256SUMS"
        target = self.root / "raced-checksums.txt"
        target.write_text(sums_path.read_text(encoding="ascii"), encoding="ascii")
        original_open = os.open
        swapped = False

        def swap_before_open(path, flags, *args, **kwargs):
            nonlocal swapped
            if Path(path) == sums_path and not swapped:
                sums_path.unlink()
                sums_path.symlink_to(target.name)
                swapped = True
            return original_open(path, flags, *args, **kwargs)

        with patch("tools.hios_build_manifest.os.open", side_effect=swap_before_open):
            with self.assertRaisesRegex(ManifestError, "SHA256SUMS is not a regular file"):
                self._create()
        self.assertTrue(swapped)

    def test_checksum_target_symlink_swap_immediately_before_open_is_rejected(self) -> None:
        target_path = self.root / "BOOTX64.EFI"
        replacement = self.root / "replacement.bin"
        replacement.write_bytes(b"attacker-controlled replacement")
        original_open = os.open
        swapped = False

        def swap_before_open(path, flags, *args, **kwargs):
            nonlocal swapped
            if Path(path) == target_path and not swapped:
                target_path.unlink()
                target_path.symlink_to(replacement.name)
                swapped = True
            return original_open(path, flags, *args, **kwargs)

        with patch("tools.hios_build_manifest.os.open", side_effect=swap_before_open):
            with self.assertRaisesRegex(ManifestError, "checksum target is missing or not a regular file"):
                self._create()
        self.assertTrue(swapped)

    def test_identity_symlink_swap_immediately_before_open_is_rejected(self) -> None:
        identity_path = self.root / "bootstrap-run-identity.json"
        target = self.root / "identity-race-copy.json"
        target.write_bytes(identity_path.read_bytes())
        original_open = os.open
        swapped = False

        def swap_before_open(path, flags, *args, **kwargs):
            nonlocal swapped
            if Path(path) == identity_path and not swapped:
                identity_path.unlink()
                identity_path.symlink_to(target.name)
                swapped = True
            return original_open(path, flags, *args, **kwargs)

        with patch("tools.hios_build_manifest.os.open", side_effect=swap_before_open):
            with self.assertRaisesRegex(ManifestError, "bootstrap run identity is not a regular file"):
                self._create()
        self.assertTrue(swapped)

    def test_fifo_evidence_is_rejected_without_blocking(self) -> None:
        evidence = self.root / "uefi-tool-versions.txt"
        evidence.unlink()
        os.mkfifo(evidence)
        with self.assertRaisesRegex(
            ManifestError, "UEFI tool-version evidence is not a regular file"
        ):
            self._create()

    def test_directory_substituted_for_required_evidence_is_rejected(self) -> None:
        evidence = self.root / "image-validation.txt"
        evidence.unlink()
        evidence.mkdir()
        with self.assertRaisesRegex(ManifestError, "UEFI image-validation evidence is not a regular file"):
            self._create()

    def test_modified_image_is_rejected_by_sha256sums(self) -> None:
        (self.root / "hios-uefi-usb.img").write_bytes(b"modified")
        with self.assertRaisesRegex(ManifestError, "SHA-256 mismatch"):
            self._create()

    def test_bootstrap_from_another_commit_is_rejected(self) -> None:
        identity = json.loads((self.root / "bootstrap-run-identity.json").read_text(encoding="utf-8"))
        identity["head_sha"] = "f" * 40
        (self.root / "bootstrap-run-identity.json").write_text(json.dumps(identity), encoding="utf-8")
        with self.assertRaisesRegex(ManifestError, "does not match"):
            self._create()

    def test_failed_bootstrap_run_is_rejected(self) -> None:
        identity = json.loads((self.root / "bootstrap-run-identity.json").read_text(encoding="utf-8"))
        identity["conclusion"] = "failure"
        (self.root / "bootstrap-run-identity.json").write_text(json.dumps(identity), encoding="utf-8")
        with self.assertRaisesRegex(ManifestError, "not completed successfully"):
            self._create()

    def test_missing_component_is_rejected(self) -> None:
        (self.root / "kernel.elf").unlink()
        with self.assertRaisesRegex(ManifestError, "missing or not a regular file"):
            self._create()

    def test_invalid_checksum_line_is_rejected(self) -> None:
        (self.root / "SHA256SUMS").write_text("../escape  BOOTX64.EFI\n", encoding="ascii")
        with self.assertRaisesRegex(ManifestError, "invalid SHA256SUMS"):
            self._create()

    def test_unvalidated_image_is_rejected(self) -> None:
        (self.root / "image-validation.txt").write_text("validation failed\n", encoding="utf-8")
        with self.assertRaisesRegex(ManifestError, "did not pass"):
            self._create()

    def test_partial_or_invalid_commit_identity_is_rejected(self) -> None:
        with self.assertRaisesRegex(ManifestError, "full 40-character"):
            create_manifest(
                self.root,
                repository="alexalxandrov/HIOS",
                source_commit="0123",
                workflow_commit=WORKFLOW_SHA,
                git_ref="refs/heads/main",
                workflow_run_id="67890",
                workflow_run_attempt="1",
            )


if __name__ == "__main__":
    unittest.main()
