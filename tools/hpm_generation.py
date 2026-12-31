#!/usr/bin/env python3
"""Host-only reference model for immutable HIOS system-generation publication.

This module does not access HIOS ext4, seL4, physical storage, EFI or firmware.
"""
from __future__ import annotations
import hashlib
import json
import os
import re
import shutil
import stat
import uuid
import unicodedata
from pathlib import Path
from typing import Callable, Mapping

_ID = re.compile(r"^[a-z0-9][a-z0-9._-]{0,63}$")
_MAX_FILES = 4096
_MAX_FILE = 64 * 1024 * 1024
_MAX_TOTAL = 1024 * 1024 * 1024
_MANIFEST = "GENERATION.json"
_POINTER = "active-generation"

class GenerationError(ValueError):
    """Generation is invalid or cannot be safely published."""

def _id(value: str) -> str:
    if not isinstance(value, str) or not _ID.fullmatch(value):
        raise GenerationError("invalid generation identifier")
    return value

def _path(value: str) -> str:
    if not isinstance(value, str) or not value or len(value.encode("utf-8")) > 1024:
        raise GenerationError("unsafe generation file path")
    parts = value.split("/")
    if value.startswith("/") or "\\" in value or any(p in ("", ".", "..") for p in parts):
        raise GenerationError("unsafe generation file path")
    if any(ord(c) < 32 for c in value) or unicodedata.normalize("NFC", value) != value:
        raise GenerationError("unsafe generation file path or non-NFC path")
    return value

def _fsync_dir(path: Path) -> None:
    fd = os.open(path, os.O_RDONLY | getattr(os, "O_DIRECTORY", 0))
    try:
        os.fsync(fd)
    finally:
        os.close(fd)

def _write_new(path: Path, data: bytes, mode: int = 0o644) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    fd = os.open(path, os.O_WRONLY | os.O_CREAT | os.O_EXCL | getattr(os, "O_NOFOLLOW", 0), mode)
    try:
        with os.fdopen(fd, "wb", closefd=False) as stream:
            stream.write(data)
            stream.flush()
        os.fsync(fd)
    finally:
        os.close(fd)

def _read_regular(path: Path, limit: int) -> bytes:
    fd = os.open(path, os.O_RDONLY | getattr(os, "O_NOFOLLOW", 0))
    try:
        info = os.fstat(fd)
        if not stat.S_ISREG(info.st_mode) or not 0 <= info.st_size <= limit:
            raise GenerationError("expected a bounded regular file")
        chunks = []
        remaining = info.st_size
        while remaining:
            data = os.read(fd, min(1024 * 1024, remaining))
            if not data:
                raise GenerationError("short read")
            chunks.append(data)
            remaining -= len(data)
        return b"".join(chunks)
    finally:
        os.close(fd)

def _build_manifest(generation_id: str, files: Mapping[str, bytes]) -> bytes:
    _id(generation_id)
    if not isinstance(files, Mapping) or not files or len(files) > _MAX_FILES:
        raise GenerationError("invalid generation file count")
    paths = [_path(p) for p in files]
    if len(paths) != len(set(paths)) or _POINTER in paths or _MANIFEST in paths:
        raise GenerationError("duplicate or reserved generation path")
    ordered = sorted(paths, key=lambda p: p.encode("utf-8"))
    for p in ordered:
        if not isinstance(files[p], bytes) or len(files[p]) > _MAX_FILE:
            raise GenerationError("generation file exceeds the reference limit")
        if any(other.startswith(p + "/") for other in ordered):
            raise GenerationError("file/directory path collision")
    total = sum(len(files[p]) for p in ordered)
    if total > _MAX_TOTAL:
        raise GenerationError("generation exceeds the reference size limit")
    rows, offset = [], 0
    for p in ordered:
        data = files[p]
        rows.append({"path": p, "offset": offset, "size": len(data), "sha256": hashlib.sha256(data).hexdigest(), "mode": 0o755 if p.startswith("bin/") else 0o644})
        offset += len(data)
    doc = {"schema": "hios-system-generation/v1", "generation_id": generation_id, "file_count": len(rows), "payload_bytes": total, "files": rows}
    return (json.dumps(doc, ensure_ascii=False, sort_keys=True, separators=(",", ":")) + "\n").encode("utf-8")

def _validate(root: Path, generation_id: str) -> dict:
    _id(generation_id)
    base = root / "generations"
    directory = base / generation_id
    if base.is_symlink() or directory.is_symlink() or not directory.is_dir():
        raise GenerationError("generation directory missing or unsafe")
    raw = _read_regular(directory / _MANIFEST, 4 * 1024 * 1024)
    try:
        doc = json.loads(raw.decode("utf-8"))
    except (UnicodeDecodeError, json.JSONDecodeError) as exc:
        raise GenerationError("invalid generation manifest") from exc
    if doc.get("schema") != "hios-system-generation/v1" or doc.get("generation_id") != generation_id:
        raise GenerationError("generation identity mismatch")
    rows = doc.get("files")
    if not isinstance(rows, list) or len(rows) != doc.get("file_count"):
        raise GenerationError("generation manifest file count mismatch")
    previous, offset = b"", 0
    for row in rows:
        if not isinstance(row, dict) or set(row) != {"path", "offset", "size", "sha256", "mode"}:
            raise GenerationError("invalid generation file entry")
        p = _path(row["path"])
        encoded = p.encode("utf-8")
        if previous and encoded <= previous:
            raise GenerationError("generation paths are duplicated or unsorted")
        previous = encoded
        if row["offset"] != offset or not isinstance(row["size"], int) or row["size"] < 0 or row["size"] > _MAX_FILE:
            raise GenerationError("generation offsets or sizes are invalid")
        if row["mode"] not in (0o644, 0o755) or not re.fullmatch(r"[0-9a-f]{64}", str(row["sha256"])):
            raise GenerationError("generation mode or digest is invalid")
        parent = directory
        for part in p.split("/")[:-1]:
            parent = parent / part
            if parent.is_symlink() or not parent.is_dir():
                raise GenerationError("symlink or non-directory parent")
        content = _read_regular(directory.joinpath(*p.split("/")), _MAX_FILE)
        if len(content) != row["size"] or hashlib.sha256(content).hexdigest() != row["sha256"]:
            raise GenerationError(f"generation file integrity mismatch: {p}")
        offset += len(content)
    if offset != doc.get("payload_bytes") or offset > _MAX_TOTAL:
        raise GenerationError("generation payload size mismatch")
    return doc

def _read_pointer(root: Path) -> str | None:
    try:
        raw = _read_regular(root / _POINTER, 128).decode("ascii")
    except FileNotFoundError:
        return None
    except UnicodeDecodeError as exc:
        raise GenerationError("invalid active-generation pointer") from exc
    value = raw[:-1] if raw.endswith("\\n") else raw
    if not value or value.strip() != value or "\\n" in value or "\\r" in value:
        raise GenerationError("invalid active-generation pointer")
    return _id(value)

def _switch(root: Path, generation_id: str) -> None:
    temporary = root / f".{_POINTER}.{uuid.uuid4().hex}.tmp"
    _write_new(temporary, (generation_id + "\n").encode("ascii"), 0o600)
    try:
        os.replace(temporary, root / _POINTER)
        _fsync_dir(root)
    finally:
        try:
            temporary.unlink()
        except FileNotFoundError:
            pass

def publish_generation(root_path: Path, generation_id: str, files: Mapping[str, bytes], *, fault_injector: Callable[[str], None] | None = None) -> str:
    if root_path.is_symlink() or not root_path.is_dir():
        raise GenerationError("root must be a real directory")
    root = root_path.resolve(strict=True)
    _id(generation_id)
    manifest = _build_manifest(generation_id, files)
    base = root / "generations"
    if base.exists() and (base.is_symlink() or not base.is_dir()):
        raise GenerationError("generations path is unsafe")
    if not base.exists():
        base.mkdir(mode=0o700)
        _fsync_dir(root)
    destination = base / generation_id
    if destination.exists() or destination.is_symlink():
        raise GenerationError("immutable generation already exists")
    staging = base / f".{generation_id}.staging-{uuid.uuid4().hex}"
    staging.mkdir(mode=0o700)
    try:
        for p in sorted(files, key=lambda x: x.encode("utf-8")):
            _write_new(staging.joinpath(*_path(p).split("/")), files[p], 0o755 if p.startswith("bin/") else 0o644)
        _write_new(staging / _MANIFEST, manifest, 0o600)
        directories = [p for p in staging.rglob("*") if p.is_dir() and not p.is_symlink()]
        for d in sorted(directories, key=lambda p: len(p.parts), reverse=True):
            _fsync_dir(d)
        _fsync_dir(staging)
        os.replace(staging, destination)
        _fsync_dir(base)
    except BaseException:
        if staging.exists() and not staging.is_symlink():
            shutil.rmtree(staging)
            _fsync_dir(base)
        raise
    if fault_injector:
        fault_injector("after_generation_durable")
    _validate(root, generation_id)
    _switch(root, generation_id)
    if fault_injector:
        fault_injector("after_pointer_switch")
    return generation_id

def activate_existing_generation(root_path: Path, generation_id: str) -> str:
    root = root_path.resolve(strict=True)
    _validate(root, generation_id)
    _switch(root, generation_id)
    return generation_id

def recover(root_path: Path) -> str | None:
    root = root_path.resolve(strict=True)
    base = root / "generations"
    if base.exists():
        if base.is_symlink() or not base.is_dir():
            raise GenerationError("generations path is unsafe")
        for child in base.iterdir():
            if ".staging-" in child.name:
                if child.is_symlink() or not child.is_dir():
                    raise GenerationError("unexpected staging object")
                shutil.rmtree(child)
        _fsync_dir(base)
    active = _read_pointer(root)
    if active:
        _validate(root, active)
    return active
