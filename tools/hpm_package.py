#!/usr/bin/env python3
"""Strict host reference parser/writer for HIOS HPM1 source-bundle containers.

This is not a TUF verifier, signature checker, installer or target trust anchor.
Only an authenticated TUF target may make a parsed package eligible for review.
"""
from __future__ import annotations

import argparse
import hashlib
import os
import re
import stat
import struct
import unicodedata
from dataclasses import dataclass
from pathlib import Path
from typing import Any
from urllib.parse import urlsplit

MAGIC = b"HIOSPKG\0"
HEADER = struct.Struct("<8sHHIQII")
SCHEMA = "hios-hpm-manifest/v1"
PACKAGE_KIND = "source-bundle/v1"
MAX_MANIFEST_BYTES = 1024 * 1024
MAX_FILES = 4096
MAX_PATH_BYTES = 1024

_ID = re.compile(r"^[a-z0-9][a-z0-9._+-]{0,127}$")
_SEMVER = re.compile(
    r"^(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)"
    r"(?:-[0-9A-Za-z.-]+)?(?:\+[0-9A-Za-z.-]+)?$"
)
_GIT_REV = re.compile(r"^(?:[0-9a-f]{40}|[0-9a-f]{64})$")
_ARCHIVE_REV = re.compile(r"^sha256:[0-9a-f]{64}$")
_CAP = re.compile(r"^[a-z][a-z0-9_.-]{0,31}:[^\x00\r\n]{1,256}$")
_LICENSE = re.compile(r"^[A-Za-z0-9 .+()/-]{1,256}$")

_TOP_KEYS = {
    "schema", "package_kind", "package_id", "version", "architecture", "abi",
    "source", "recipe_sha256", "license", "license_files", "dependencies",
    "build", "capabilities", "files",
}
_SOURCE_KEYS = {"url", "revision", "source_tree_sha256"}
_BUILD_KEYS = {"toolchain_sha256", "adapter", "profile", "options_sha256"}
_DEP_KEYS = {"package_id", "version", "abi"}
_FILE_KEYS = {"path", "role", "offset", "size", "sha256", "mode"}
_ROLES = {"source", "patch", "build-metadata", "license-notice", "source-data"}
_ADAPTERS = {"cmake", "meson"}

class HPMError(ValueError):
    """HPM1 bytes or manifest violate the v1 container contract."""

@dataclass(frozen=True)
class PackageLimits:
    max_package_bytes: int = 256 * 1024 * 1024
    max_manifest_bytes: int = MAX_MANIFEST_BYTES
    max_payload_bytes: int = 255 * 1024 * 1024
    max_files: int = MAX_FILES
    max_file_bytes: int = 64 * 1024 * 1024
    max_path_bytes: int = MAX_PATH_BYTES
    max_cbor_depth: int = 32
    max_cbor_items: int = 100_000

@dataclass(frozen=True)
class HPMFile:
    path: str
    role: str
    offset: int
    size: int
    sha256: bytes
    mode: int

@dataclass(frozen=True)
class HPM1Package:
    package_id: str
    version: str
    architecture: str
    abi: str
    manifest: dict[str, Any]
    payload: bytes
    files: tuple[HPMFile, ...]
    package_sha256: str

def _fail(message: str) -> None:
    raise HPMError(message)

def _head(major: int, value: int) -> bytes:
    if not isinstance(value, int) or isinstance(value, bool) or value < 0 or value > 0xFFFFFFFFFFFFFFFF:
        _fail("CBOR integer is outside the unsigned 64-bit range")
    if value < 24:
        return bytes([(major << 5) | value])
    if value <= 0xFF:
        return bytes([(major << 5) | 24, value])
    if value <= 0xFFFF:
        return bytes([(major << 5) | 25]) + struct.pack(">H", value)
    if value <= 0xFFFFFFFF:
        return bytes([(major << 5) | 26]) + struct.pack(">I", value)
    return bytes([(major << 5) | 27]) + struct.pack(">Q", value)

def encode_deterministic_cbor(value: Any) -> bytes:
    """Encode the deliberately small HPM CBOR data model deterministically."""
    if isinstance(value, bool) or value is None:
        _fail("booleans and null are not part of the HPM v1 CBOR profile")
    if isinstance(value, int):
        return _head(0, value)
    if isinstance(value, bytes):
        return _head(2, len(value)) + value
    if isinstance(value, str):
        try:
            encoded = value.encode("utf-8", "strict")
        except UnicodeEncodeError as exc:
            raise HPMError("CBOR text is not valid UTF-8") from exc
        return _head(3, len(encoded)) + encoded
    if isinstance(value, list):
        return _head(4, len(value)) + b"".join(encode_deterministic_cbor(x) for x in value)
    if isinstance(value, dict):
        pairs = []
        for key, item in value.items():
            if not isinstance(key, str):
                _fail("HPM maps require text keys")
            encoded_key = encode_deterministic_cbor(key)
            pairs.append((len(encoded_key), encoded_key, encode_deterministic_cbor(item)))
        pairs.sort(key=lambda row: (row[0], row[1]))
        if any(pairs[i - 1][1] == pairs[i][1] for i in range(1, len(pairs))):
            _fail("duplicate CBOR map key")
        return _head(5, len(pairs)) + b"".join(k + v for _, k, v in pairs)
    _fail(f"unsupported CBOR value type: {type(value).__name__}")

class _CBORDecoder:
    def __init__(self, raw: bytes, limits: PackageLimits):
        self.raw = raw
        self.pos = 0
        self.limits = limits
        self.items = 0

    def _take(self, count: int) -> bytes:
        if count < 0 or count > len(self.raw) - self.pos:
            _fail("truncated CBOR item")
        result = self.raw[self.pos:self.pos + count]
        self.pos += count
        return result

    def _argument(self, additional: int) -> int:
        if additional < 24:
            return additional
        sizes = {24: 1, 25: 2, 26: 4, 27: 8}
        if additional not in sizes:
            _fail("indefinite-length or reserved CBOR additional information")
        size = sizes[additional]
        value = int.from_bytes(self._take(size), "big")
        minimum = {1: 24, 2: 256, 4: 65536, 8: 4294967296}[size]
        if value < minimum:
            _fail("non-minimal CBOR integer or length")
        return value

    def item(self, depth: int = 0) -> Any:
        if depth > self.limits.max_cbor_depth:
            _fail("CBOR nesting depth exceeded")
        self.items += 1
        if self.items > self.limits.max_cbor_items:
            _fail("CBOR item count exceeded")
        initial = self._take(1)[0]
        major, additional = initial >> 5, initial & 31
        if major == 0:
            return self._argument(additional)
        if major in (2, 3):
            length = self._argument(additional)
            if length > len(self.raw) - self.pos:
                _fail("truncated CBOR string")
            encoded = self._take(length)
            if major == 2:
                return encoded
            try:
                return encoded.decode("utf-8", "strict")
            except UnicodeDecodeError as exc:
                raise HPMError("invalid UTF-8 CBOR text") from exc
        if major == 4:
            count = self._argument(additional)
            if count > self.limits.max_cbor_items - self.items:
                _fail("CBOR array item count exceeded")
            return [self.item(depth + 1) for _ in range(count)]
        if major == 5:
            count = self._argument(additional)
            if count > (self.limits.max_cbor_items - self.items) // 2:
                _fail("CBOR map item count exceeded")
            result: dict[str, Any] = {}
            previous: tuple[int, bytes] | None = None
            for _ in range(count):
                start = self.pos
                key = self.item(depth + 1)
                encoded_key = self.raw[start:self.pos]
                if not isinstance(key, str):
                    _fail("HPM map keys must be UTF-8 text")
                order = (len(encoded_key), encoded_key)
                if previous is not None and order <= previous:
                    _fail("CBOR map keys are duplicate or not deterministically ordered")
                previous = order
                result[key] = self.item(depth + 1)
            return result
        if major == 7:
            _fail("simple values, booleans and floating-point CBOR are forbidden")
        if major == 6:
            _fail("CBOR tags are forbidden")
        _fail("negative integers and unsupported CBOR major types are forbidden")

def decode_deterministic_cbor(raw: bytes, limits: PackageLimits | None = None) -> Any:
    if not isinstance(raw, bytes):
        _fail("CBOR input must be bytes")
    selected = limits or PackageLimits()
    decoder = _CBORDecoder(raw, selected)
    value = decoder.item()
    if decoder.pos != len(raw):
        _fail("trailing bytes after CBOR manifest")
    return value

def _exact_keys(value: Any, expected: set[str], where: str) -> dict[str, Any]:
    if not isinstance(value, dict):
        _fail(f"{where}: expected a CBOR map")
    actual = set(value)
    if actual != expected:
        _fail(f"{where}: missing={sorted(expected - actual)} unknown={sorted(actual - expected)}")
    return value

def _text(value: Any, where: str, limit: int = 1024) -> str:
    if not isinstance(value, str) or not value or len(value.encode("utf-8")) > limit:
        _fail(f"{where}: expected non-empty UTF-8 text (max {limit} bytes)")
    if any(unicodedata.category(ch).startswith("C") for ch in value):
        _fail(f"{where}: control/format characters are forbidden")
    return value

def _digest(value: Any, where: str) -> bytes:
    if not isinstance(value, bytes) or len(value) != 32:
        _fail(f"{where}: expected a 32-byte SHA-256 value")
    return value

def _path(value: Any, limits: PackageLimits) -> str:
    path = _text(value, "file.path", limits.max_path_bytes)
    parts = path.split("/")
    if (path.startswith("/") or "\\" in path or
        any(part in ("", ".", "..") for part in parts)):
        _fail("file path must be a normalized relative POSIX path")
    if unicodedata.normalize("NFC", path) != path:
        _fail("file path must be Unicode NFC")
    return path

def _reject_executable_or_archive(data: bytes, path: str) -> None:
    prefix = data[:4096]
    magics = (
        (b"\x7fELF", "ELF"), (b"MZ", "PE/DOS executable"),
        (b"\x00asm", "WebAssembly"), (b"!<arch>\n", "ar archive"),
        (b"BC\xc0\xde", "LLVM bitcode"),
        (b"\xca\xfe\xba\xbe", "Mach-O/fat/java bytecode"),
        (b"\xbe\xba\xfe\xca", "Mach-O"),
        (b"\xfe\xed\xfa\xce", "Mach-O"),
        (b"\xce\xfa\xed\xfe", "Mach-O"),
        (b"\xfe\xed\xfa\xcf", "Mach-O"),
        (b"\xcf\xfa\xed\xfe", "Mach-O"),
        (b"PK\x03\x04", "nested ZIP archive"),
        (b"\x1f\x8b", "nested gzip archive"),
        (b"BZh", "nested bzip archive"),
        (b"\xfd7zXZ\x00", "nested xz archive"),
    )
    for magic, label in magics:
        if prefix.startswith(magic):
            _fail(f"file {path!r} contains forbidden {label} content")
    if len(prefix) >= 262 and prefix[257:262] == b"ustar":
        _fail(f"file {path!r} contains forbidden nested TAR archive")
    if len(prefix) >= 64 and prefix.startswith(b"MZ"):
        pe_offset = int.from_bytes(prefix[0x3C:0x40], "little")
        if pe_offset <= len(prefix) - 4 and prefix[pe_offset:pe_offset + 4] == b"PE\0\0":
            _fail(f"file {path!r} contains forbidden PE content")
    # COFF object files do not have a universal magic. Recognize common x86
    # machine IDs only with the object-file header shape (no optional header).
    if len(prefix) >= 20:
        machine, sections = struct.unpack_from("<HH", prefix)
        optional_bytes = struct.unpack_from("<H", prefix, 16)[0]
        if machine in {0x014C, 0x8664, 0xAA64, 0x01C0, 0x01C4} and 0 < sections <= 96 and optional_bytes == 0:
            _fail(f"file {path!r} resembles a COFF object")

def _validate_manifest(
    manifest: Any, file_count: int, payload: bytes, limits: PackageLimits
) -> tuple[str, str, str, str, tuple[HPMFile, ...]]:
    doc = _exact_keys(manifest, _TOP_KEYS, "manifest")
    if doc["schema"] != SCHEMA or doc["package_kind"] != PACKAGE_KIND:
        _fail("unsupported HPM manifest schema or package kind")
    package_id = _text(doc["package_id"], "package_id", 128)
    version = _text(doc["version"], "version", 128)
    if not _ID.fullmatch(package_id) or not _SEMVER.fullmatch(version):
        _fail("invalid canonical package ID or semantic version")
    architecture = _text(doc["architecture"], "architecture", 32)
    abi = _text(doc["abi"], "abi", 64)
    if architecture != "x86_64" or abi != "hios-native-v1":
        _fail("HPM v1 requires x86_64 and hios-native-v1")

    source = _exact_keys(doc["source"], _SOURCE_KEYS, "source")
    url = _text(source["url"], "source.url", 2048)
    try:
        parsed = urlsplit(url)
        hostname = parsed.hostname
    except ValueError as exc:
        raise HPMError("source URL is malformed") from exc
    if (parsed.scheme != "https" or not hostname or parsed.username is not None or
        parsed.password is not None or parsed.query or parsed.fragment):
        _fail("source URL must be HTTPS without credentials, query or fragment")
    revision = _text(source["revision"], "source.revision", 80)
    if not (_GIT_REV.fullmatch(revision) or _ARCHIVE_REV.fullmatch(revision)):
        _fail("source revision must be a full immutable Git ID or sha256 archive identity")
    _digest(source["source_tree_sha256"], "source.source_tree_sha256")
    _digest(doc["recipe_sha256"], "recipe_sha256")

    license_expr = _text(doc["license"], "license", 256)
    if not _LICENSE.fullmatch(license_expr) or license_expr.upper() in {"UNKNOWN", "NOASSERTION"}:
        _fail("explicit SPDX-style license expression is required")

    build = _exact_keys(doc["build"], _BUILD_KEYS, "build")
    _digest(build["toolchain_sha256"], "build.toolchain_sha256")
    _digest(build["options_sha256"], "build.options_sha256")
    if build["adapter"] not in _ADAPTERS or build["profile"] != "max-debug":
        _fail("build adapter must be cmake/meson and profile must be max-debug")

    deps = doc["dependencies"]
    if not isinstance(deps, list) or len(deps) > 256:
        _fail("dependencies must be an array of at most 256 pinned entries")
    seen_deps: set[str] = set()
    for index, item in enumerate(deps):
        dep = _exact_keys(item, _DEP_KEYS, f"dependencies[{index}]")
        dep_id = _text(dep["package_id"], f"dependencies[{index}].package_id", 128)
        dep_version = _text(dep["version"], f"dependencies[{index}].version", 128)
        dep_abi = _text(dep["abi"], f"dependencies[{index}].abi", 64)
        if not _ID.fullmatch(dep_id) or not _SEMVER.fullmatch(dep_version) or dep_abi != "hios-native-v1":
            _fail(f"dependencies[{index}] must pin package ID, semver and HIOS ABI")
        if dep_id in seen_deps or dep_id == package_id:
            _fail("duplicate or self-referential package dependency")
        seen_deps.add(dep_id)

    capabilities = doc["capabilities"]
    if not isinstance(capabilities, list) or len(capabilities) > 128:
        _fail("capabilities must be an array of at most 128 requests")
    if any(not isinstance(cap, str) or not _CAP.fullmatch(cap) for cap in capabilities):
        _fail("capabilities contain an invalid request")
    if len(capabilities) != len(set(capabilities)):
        _fail("duplicate capability requests are forbidden")

    rows = doc["files"]
    if not isinstance(rows, list) or len(rows) != file_count or not 1 <= len(rows) <= min(MAX_FILES, limits.max_files):
        _fail("manifest file count does not match the fixed header or policy")
    files: list[HPMFile] = []
    previous_path: bytes | None = None
    offset = 0
    paths: list[str] = []
    for index, item in enumerate(rows):
        row = _exact_keys(item, _FILE_KEYS, f"files[{index}]")
        path = _path(row["path"], limits)
        encoded_path = path.encode("utf-8")
        if previous_path is not None and encoded_path <= previous_path:
            _fail("file paths must be unique and sorted by UTF-8 bytes")
        previous_path = encoded_path
        role = _text(row["role"], f"files[{index}].role", 32)
        if role not in _ROLES:
            _fail(f"files[{index}] has unsupported source-input role")
        file_offset, size, mode = row["offset"], row["size"], row["mode"]
        if any(not isinstance(x, int) or isinstance(x, bool) for x in (file_offset, size, mode)):
            _fail(f"files[{index}] offset, size and mode must be unsigned integers")
        if file_offset < 0 or size < 0 or size > limits.max_file_bytes or mode != 0o644:
            _fail(f"files[{index}] exceeds size policy or has non-source mode")
        if file_offset != offset or size > len(payload) - offset:
            _fail("file offsets must be contiguous, non-overlapping and within payload")
        digest = _digest(row["sha256"], f"files[{index}].sha256")
        content = payload[offset:offset + size]
        if hashlib.sha256(content).digest() != digest:
            _fail(f"file digest mismatch: {path}")
        _reject_executable_or_archive(content, path)
        files.append(HPMFile(path, role, file_offset, size, digest, mode))
        paths.append(path)
        offset += size
    if offset != len(payload):
        _fail("file records do not account for the complete payload")
    ordered = sorted(paths, key=lambda p: p.encode("utf-8"))
    for index, path in enumerate(ordered):
        prefix = path + "/"
        if any(other.startswith(prefix) for other in ordered[index + 1:]):
            _fail(f"file/directory prefix collision at {path!r}")

    license_files = doc["license_files"]
    if not isinstance(license_files, list) or not license_files or len(license_files) > 128:
        _fail("at least one license notice file is required")
    if any(not isinstance(path, str) for path in license_files) or len(license_files) != len(set(license_files)):
        _fail("license_files contains invalid or duplicate paths")
    license_roles = {f.path for f in files if f.role == "license-notice"}
    for license_path in license_files:
        _path(license_path, limits)
        if license_path not in license_roles:
            _fail("every license_files path must refer to a license-notice payload entry")
    return package_id, version, architecture, abi, tuple(files)

def parse_hpm1(raw: bytes, limits: PackageLimits | None = None) -> HPM1Package:
    """Parse and validate a complete HPM1 source bundle (without TUF trust)."""
    selected = limits or PackageLimits()
    if not isinstance(raw, bytes) or len(raw) < HEADER.size or len(raw) > selected.max_package_bytes:
        _fail("package size is outside policy or header is truncated")
    magic, major, minor, manifest_size, payload_size, file_count, flags = HEADER.unpack_from(raw)
    if magic != MAGIC:
        _fail("invalid HPM1 magic")
    if major != 1 or minor != 0:
        _fail("unsupported HPM package version")
    if not 1 <= manifest_size <= min(MAX_MANIFEST_BYTES, selected.max_manifest_bytes):
        _fail("manifest size is outside policy")
    if not 1 <= file_count <= min(MAX_FILES, selected.max_files):
        _fail("file count is outside policy")
    if flags != 0:
        _fail("unknown HPM1 header flags")
    if payload_size > selected.max_payload_bytes:
        _fail("payload exceeds policy")
    expected = HEADER.size + manifest_size + payload_size
    if expected != len(raw):
        _fail("header lengths do not match complete package bytes (trailing/truncated data)")
    manifest_raw = raw[HEADER.size:HEADER.size + manifest_size]
    manifest = decode_deterministic_cbor(manifest_raw, selected)
    payload = raw[HEADER.size + manifest_size:]
    package_id, version, architecture, abi, files = _validate_manifest(
        manifest, file_count, payload, selected
    )
    return HPM1Package(
        package_id, version, architecture, abi, manifest, payload, files,
        hashlib.sha256(raw).hexdigest(),
    )

def write_hpm1(manifest: dict[str, Any], payload: bytes) -> bytes:
    """Encode a candidate HPM1; output is re-parsed before it is returned."""
    if not isinstance(manifest, dict) or not isinstance(payload, bytes):
        _fail("write_hpm1 requires a manifest map and byte payload")
    manifest_bytes = encode_deterministic_cbor(manifest)
    file_count = len(manifest.get("files", [])) if isinstance(manifest.get("files"), list) else 0
    if len(manifest_bytes) > MAX_MANIFEST_BYTES or len(payload) > 0xFFFFFFFFFFFFFFFF:
        _fail("manifest or payload exceeds HPM1 encoding limits")
    raw = HEADER.pack(MAGIC, 1, 0, len(manifest_bytes), len(payload), file_count, 0) + manifest_bytes + payload
    parse_hpm1(raw)
    return raw

def _read_package_file(path: Path) -> bytes:
    """Read one bounded regular file without following a final symlink."""
    flags = os.O_RDONLY | getattr(os, "O_NOFOLLOW", 0)
    fd = os.open(path, flags)
    try:
        info = os.fstat(fd)
        if not stat.S_ISREG(info.st_mode) or info.st_size < HEADER.size:
            _fail("package input must be a regular file with a complete header")
        if info.st_size > PackageLimits().max_package_bytes:
            _fail("package input exceeds the host reference size limit")
        chunks = []
        remaining = info.st_size
        while remaining:
            block = os.read(fd, min(1024 * 1024, remaining))
            if not block:
                _fail("short read while loading package")
            chunks.append(block)
            remaining -= len(block)
        if os.read(fd, 1):
            _fail("package changed while being read")
        return b"".join(chunks)
    finally:
        os.close(fd)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("package", type=Path)
    args = parser.parse_args()
    try:
        package = parse_hpm1(_read_package_file(args.package))
    except (OSError, HPMError) as exc:
        parser.exit(1, f"HPM1 rejected: {exc}\n")
    print(
        f"HIOS_HPM1_VALID package={package.package_id} version={package.version} "
        f"files={len(package.files)} payload_bytes={len(package.payload)} "
        f"sha256={package.package_sha256}"
    )
    print("trust=UNVERIFIED tuf=NOT_CHECKED signature=NOT_CHECKED target_install=DISABLED")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
