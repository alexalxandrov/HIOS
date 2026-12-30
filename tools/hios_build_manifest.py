#!/usr/bin/env python3
"""Create a provenance manifest for a validated HIOS removable UEFI image.

The manifest ties the raw disk image and its boot components to the exact
repository commit and successful bootstrap/QEMU run that produced the input
ELFs. SHA256SUMS is verified before the manifest is written. The manifest is
not signed; BUILD-MANIFEST.sha256 is an integrity checksum, not a signature.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
import re
import secrets
import stat
from contextlib import contextmanager
from pathlib import Path
from typing import Any, Iterator

REQUIRED_FILES = {
    "BOOTX64.EFI",
    "kernel.elf",
    "hios-rootserver",
    "grub-early.cfg",
    "grub.cfg",
    "hios-uefi-usb.img",
}
BOOTSTRAP_WORKFLOW_NAME = "HIOS bootstrap prototype / QEMU"
SCHEMA = "hios-uefi-build-manifest/v1"
SHA256_LINE = re.compile(r"^([0-9a-f]{64})  ([A-Za-z0-9._-]+)$")
COMMIT_SHA = re.compile(r"^[0-9a-f]{40}$")


class ManifestError(ValueError):
    """The UEFI build evidence is incomplete or inconsistent."""


@contextmanager
def _open_regular_file(path: Path, description: str) -> Iterator[tuple[Any, os.stat_result]]:
    """Open one regular file atomically with respect to symlink substitution.

    The file is opened with O_NOFOLLOW before fstat validates the opened
    descriptor. A pathname check followed by Path.open/read_text is not safe:
    an attacker can replace the path with a symlink between those operations.
    """
    nofollow = getattr(os, "O_NOFOLLOW", None)
    nonblock = getattr(os, "O_NONBLOCK", None)
    if nofollow is None or nonblock is None:
        raise ManifestError(
            "platform lacks O_NOFOLLOW/O_NONBLOCK; refusing unsafe file access"
        )
    flags = os.O_RDONLY | nofollow | nonblock | getattr(os, "O_CLOEXEC", 0)
    try:
        descriptor = os.open(path, flags)
    except OSError as exc:
        raise ManifestError(
            f"{description} is not a regular file or could not be opened safely: {exc}"
        ) from exc

    stream = None
    try:
        metadata = os.fstat(descriptor)
        if not stat.S_ISREG(metadata.st_mode):
            raise ManifestError(f"{description} is not a regular file")
        stream = os.fdopen(descriptor, "rb")
        descriptor = -1
        yield stream, metadata
    except OSError as exc:
        raise ManifestError(f"cannot read {description}: {exc}") from exc
    finally:
        if stream is not None:
            stream.close()
        if descriptor >= 0:
            os.close(descriptor)


def _read_regular_bytes(path: Path, description: str) -> bytes:
    with _open_regular_file(path, description) as (stream, _):
        return stream.read()


def _regular_file_size(path: Path, description: str) -> int:
    with _open_regular_file(path, description) as (_, metadata):
        return metadata.st_size


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with _open_regular_file(path, f"SHA-256 input {path.name}") as (stream, _):
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def _read_sha256sums(root: Path) -> dict[str, str]:
    sums_path = root / "SHA256SUMS"
    try:
        lines = _read_regular_bytes(sums_path, "SHA256SUMS").decode("utf-8").splitlines()
    except UnicodeDecodeError as exc:
        raise ManifestError(f"SHA256SUMS is not valid UTF-8: {exc}") from exc

    entries: dict[str, str] = {}
    for line_number, line in enumerate(lines, 1):
        if not line:
            continue
        match = SHA256_LINE.fullmatch(line)
        if match is None:
            raise ManifestError(f"invalid SHA256SUMS line {line_number}")
        digest, filename = match.groups()
        if filename in entries:
            raise ManifestError(f"duplicate SHA256SUMS entry: {filename}")
        path = root / filename
        try:
            actual = sha256_file(path)
        except ManifestError as exc:
            raise ManifestError(
                f"checksum target is missing or not a regular file: {filename}"
            ) from exc
        if actual != digest:
            raise ManifestError(f"SHA-256 mismatch for {filename}")
        entries[filename] = digest

    missing = sorted(REQUIRED_FILES - entries.keys())
    if missing:
        raise ManifestError("SHA256SUMS is missing required files: " + ", ".join(missing))
    return entries


def _read_json(path: Path, description: str) -> dict[str, Any]:
    try:
        raw = _read_regular_bytes(path, description)
        value = json.loads(raw.decode("utf-8"))
    except (UnicodeDecodeError, json.JSONDecodeError) as exc:
        raise ManifestError(f"cannot read {description}: {exc}") from exc
    if not isinstance(value, dict):
        raise ManifestError(f"{description} must be a JSON object")
    return value


def create_manifest(
    artifact_dir: Path,
    *,
    repository: str,
    source_commit: str,
    workflow_commit: str,
    git_ref: str,
    workflow_run_id: str,
    workflow_run_attempt: str,
) -> dict[str, Any]:
    """Verify build inputs and return a deterministic provenance manifest."""
    root = artifact_dir.resolve()
    if not root.is_dir():
        raise ManifestError(f"artifact directory does not exist: {root}")
    if not COMMIT_SHA.fullmatch(source_commit):
        raise ManifestError("bootstrap commit must be a full 40-character lowercase SHA")
    if not COMMIT_SHA.fullmatch(workflow_commit):
        raise ManifestError("UEFI workflow commit must be a full 40-character lowercase SHA")
    if not repository.strip() or not git_ref.strip():
        raise ManifestError("repository and git ref must be non-empty")
    if not workflow_run_id.isdigit() or not workflow_run_attempt.isdigit():
        raise ManifestError("workflow run ID and attempt must be decimal integers")

    file_hashes = _read_sha256sums(root)
    bootstrap = _read_json(root / "bootstrap-run-identity.json", "bootstrap run identity")
    if bootstrap.get("name") != BOOTSTRAP_WORKFLOW_NAME:
        raise ManifestError("bootstrap run identity names the wrong workflow")
    if bootstrap.get("status") != "completed" or bootstrap.get("conclusion") != "success":
        raise ManifestError("bootstrap run was not completed successfully")
    if bootstrap.get("head_sha") != source_commit:
        raise ManifestError("bootstrap run commit does not match the UEFI image source commit")
    if not isinstance(bootstrap.get("id"), int):
        raise ManifestError("bootstrap run identity has no numeric run ID")

    tool_versions_path = root / "uefi-tool-versions.txt"
    image_validation_path = root / "image-validation.txt"
    try:
        tool_versions = _read_regular_bytes(
            tool_versions_path, "UEFI tool-version evidence"
        ).decode("utf-8").splitlines()
        image_validation = _read_regular_bytes(
            image_validation_path, "UEFI image-validation evidence"
        ).decode("utf-8").strip()
    except UnicodeDecodeError as exc:
        raise ManifestError(f"UEFI evidence is not valid UTF-8: {exc}") from exc
    if not image_validation.startswith("HIOS_UEFI_IMAGE_VALID "):
        raise ManifestError("raw image did not pass the GPT/ESP/FAT32 verifier")

    image_path = root / "hios-uefi-usb.img"
    manifest: dict[str, Any] = {
        "schema": SCHEMA,
        "source": {
            "repository": repository,
            "workflow_commit": workflow_commit,
            "bootstrap_commit": source_commit,
            "ref": git_ref,
        },
        "workflow": {
            "name": "HIOS UEFI GRUB2 / OVMF boot-chain prototype",
            "run_id": int(workflow_run_id),
            "run_attempt": int(workflow_run_attempt),
        },
        "bootstrap_input": {
            "run_id": bootstrap["id"],
            "workflow": bootstrap["name"],
            "event": bootstrap.get("event"),
            "head_branch": bootstrap.get("head_branch"),
            "head_sha": bootstrap["head_sha"],
            "created_at": bootstrap.get("created_at"),
        },
        "boot_profile": {
            "architecture": "x86_64",
            "handoff": "UEFI -> GRUB2 -> Multiboot2 -> seL4 17.0.0 -> HIOS root task",
            "disk_format": "raw GPT with one FAT32 EFI System Partition",
            "signature_status": "unsigned developer image; not Secure Boot qualified",
        },
        "image": {
            "filename": image_path.name,
            "bytes": _regular_file_size(image_path, "UEFI raw image"),
            "sha256": file_hashes[image_path.name],
            "validation": image_validation,
        },
        "components": [
            {"filename": name, "sha256": digest,
             "bytes": _regular_file_size(root / name, f"component {name}")}
            for name, digest in sorted(file_hashes.items())
        ],
        "evidence": {
            "sha256sums_sha256": sha256_file(root / "SHA256SUMS"),
            "bootstrap_run_identity_sha256": sha256_file(root / "bootstrap-run-identity.json"),
            "uefi_tool_versions_sha256": sha256_file(tool_versions_path),
            "image_validation_sha256": sha256_file(image_validation_path),
            "uefi_tool_versions": tool_versions,
        },
    }
    return manifest


def _atomic_write(path: Path, data: bytes) -> None:
    """Atomically replace an output using a pinned directory descriptor.

    The destination is replaced as a directory entry (a symlink is not
    followed). A held directory fd prevents a concurrent parent-path swap
    from redirecting temporary-file creation or the final rename.
    """
    nofollow = getattr(os, "O_NOFOLLOW", None)
    directory_flag = getattr(os, "O_DIRECTORY", None)
    if nofollow is None or directory_flag is None:
        raise ManifestError("platform lacks O_NOFOLLOW/O_DIRECTORY; refusing unsafe output")
    directory_flags = os.O_RDONLY | directory_flag | nofollow | getattr(os, "O_CLOEXEC", 0)
    try:
        directory_fd = os.open(path.parent, directory_flags)
    except OSError as exc:
        raise ManifestError(f"cannot safely open output directory {path.parent}: {exc}") from exc

    temporary_name = f".{path.name}.{os.getpid()}.{secrets.token_hex(8)}.tmp"
    descriptor = -1
    try:
        if not stat.S_ISDIR(os.fstat(directory_fd).st_mode):
            raise ManifestError("manifest output parent is not a directory")
        flags = (
            os.O_WRONLY | os.O_CREAT | os.O_EXCL | nofollow
            | getattr(os, "O_CLOEXEC", 0)
        )
        descriptor = os.open(
            temporary_name, flags, 0o600, dir_fd=directory_fd
        )
        with os.fdopen(descriptor, "wb") as stream:
            descriptor = -1
            stream.write(data)
            stream.flush()
            os.fsync(stream.fileno())
        # dir_fd anchors both names in the directory opened above.
        # os.replace replaces a destination symlink itself; it never follows it.
        os.replace(
            temporary_name, path.name,
            src_dir_fd=directory_fd, dst_dir_fd=directory_fd,
        )
        os.fsync(directory_fd)
    except BaseException:
        if descriptor >= 0:
            os.close(descriptor)
        try:
            os.unlink(temporary_name, dir_fd=directory_fd)
        except FileNotFoundError:
            pass
        raise
    finally:
        os.close(directory_fd)


def write_manifest(
    artifact_dir: Path,
    *,
    repository: str,
    source_commit: str,
    workflow_commit: str,
    git_ref: str,
    workflow_run_id: str,
    workflow_run_attempt: str,
) -> tuple[Path, Path]:
    manifest = create_manifest(
        artifact_dir,
        repository=repository,
        source_commit=source_commit,
        workflow_commit=workflow_commit,
        git_ref=git_ref,
        workflow_run_id=workflow_run_id,
        workflow_run_attempt=workflow_run_attempt,
    )
    root = artifact_dir.resolve()
    manifest_path = root / "BUILD-MANIFEST.json"
    checksum_path = root / "BUILD-MANIFEST.sha256"
    encoded = (json.dumps(manifest, ensure_ascii=False, indent=2, sort_keys=True) + "\n").encode("utf-8")
    _atomic_write(manifest_path, encoded)
    checksum = (
        f"{hashlib.sha256(encoded).hexdigest()}  {manifest_path.name}\n"
    ).encode("ascii")
    _atomic_write(checksum_path, checksum)
    return manifest_path, checksum_path


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--artifact-dir", type=Path, required=True)
    parser.add_argument("--repository", required=True)
    parser.add_argument("--source-commit", required=True, help="Exact commit for the bootstrap/QEMU input ELF")
    parser.add_argument("--workflow-commit", required=True, help="Exact commit checked out by the UEFI image builder")
    parser.add_argument("--ref", required=True)
    parser.add_argument("--workflow-run-id", required=True)
    parser.add_argument("--workflow-run-attempt", required=True)
    args = parser.parse_args()
    try:
        manifest_path, checksum_path = write_manifest(
            args.artifact_dir,
            repository=args.repository,
            source_commit=args.source_commit,
            workflow_commit=args.workflow_commit,
            git_ref=args.ref,
            workflow_run_id=args.workflow_run_id,
            workflow_run_attempt=args.workflow_run_attempt,
        )
    except (ManifestError, OSError) as exc:
        parser.exit(1, f"HIOS build manifest failed: {exc}\n")
    data = json.loads(_read_regular_bytes(manifest_path, "written build manifest").decode("utf-8"))
    image = data["image"]
    print(
        "HIOS_BUILD_MANIFEST_VALID "
        f"workflow_commit={data['source']['workflow_commit']} "
        f"bootstrap_commit={data['source']['bootstrap_commit']} "
        f"image={image['filename']} bytes={image['bytes']} "
        f"sha256={image['sha256']} "
        f"manifest_sha256={sha256_file(manifest_path)}"
    )
    print(f"HIOS_BUILD_MANIFEST_FILES manifest={manifest_path.name} checksum={checksum_path.name}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
