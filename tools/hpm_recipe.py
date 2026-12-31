#!/usr/bin/env python3
"""Non-executing validator for declarative HIOS HPM v1 source recipes."""
from __future__ import annotations
import argparse
import hashlib
import re
import tomllib
import unicodedata
from dataclasses import dataclass
from pathlib import Path
from typing import Any
from urllib.parse import urlsplit

MAX_RECIPE_BYTES = 256 * 1024
_ID = re.compile(r"^[a-z0-9][a-z0-9+.-]{0,62}$")
_SEMVER = re.compile(r"^(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)(?:-[0-9A-Za-z.-]+)?(?:\+[0-9A-Za-z.-]+)?$")
_COMMIT = re.compile(r"^(?:[0-9a-f]{40}|[0-9a-f]{64})$")
_SHA256 = re.compile(r"^[0-9a-f]{64}$")
_DEP = re.compile(r"^([a-z0-9][a-z0-9+.-]{0,62})@((?:0|[1-9][0-9]*)\.(?:0|[1-9][0-9]*)\.(?:0|[1-9][0-9]*)(?:-[0-9A-Za-z.-]+)?(?:\+[0-9A-Za-z.-]+)?)$")
_CAP = re.compile(r"^[a-z][a-z0-9_.-]{0,31}:[^\x00\r\n]{1,256}$")
_LICENSE = re.compile(r"^[A-Za-z0-9 .+()/-]+$")

class RecipeError(ValueError):
    """Recipe is malformed or violates the HPM v1 policy."""

@dataclass(frozen=True)
class RecipeSummary:
    package_id: str
    version: str
    adapter: str
    source_commit: str
    recipe_sha256: str
    output_paths: tuple[str, ...]

def _keys(value: Any, expected: set[str], where: str) -> dict[str, Any]:
    if not isinstance(value, dict):
        raise RecipeError(f"{where}: expected TOML table")
    missing, unknown = expected - value.keys(), value.keys() - expected
    if missing or unknown:
        raise RecipeError(f"{where}: missing={sorted(missing)} unsupported={sorted(unknown)}")
    return value

def _str(value: Any, where: str, limit: int = 1024) -> str:
    if not isinstance(value, str) or not value or len(value.encode("utf-8")) > limit:
        raise RecipeError(f"{where}: expected a non-empty string of at most {limit} UTF-8 bytes")
    if any(c in value for c in ("\x00", "\r", "\n")):
        raise RecipeError(f"{where}: control characters are forbidden")
    return value

def _list(value: Any, where: str) -> list[str]:
    if not isinstance(value, list) or len(value) > 128:
        raise RecipeError(f"{where}: expected an array of at most 128 strings")
    items = [_str(v, f"{where}[{i}]") for i, v in enumerate(value)]
    if len(items) != len(set(items)):
        raise RecipeError(f"{where}: duplicate values are forbidden")
    return items

def _path(value: Any, where: str) -> str:
    p = _str(value, where, 1024)
    parts = p.split("/")
    if p.startswith("/") or "\\" in p or any(x in ("", ".", "..") for x in parts):
        raise RecipeError(f"{where}: path must be normalized and relative")
    if any(ord(ch) < 32 for ch in p) or unicodedata.normalize("NFC", p) != p:
        raise RecipeError(f"{where}: path must be printable UTF-8 NFC")
    return p

def validate_recipe_bytes(raw: bytes) -> RecipeSummary:
    if not isinstance(raw, bytes) or not 1 <= len(raw) <= MAX_RECIPE_BYTES:
        raise RecipeError("recipe size is outside the permitted range")
    try:
        doc = tomllib.loads(raw.decode("utf-8"))
    except (UnicodeDecodeError, tomllib.TOMLDecodeError) as exc:
        raise RecipeError(f"invalid UTF-8 TOML: {exc}") from exc
    _keys(doc, {"schema", "package", "source", "build", "dependencies", "capabilities"}, "recipe")
    if doc["schema"] != "hios-hpm-recipe/v1":
        raise RecipeError("unsupported recipe schema")

    pkg = _keys(doc["package"], {"id", "version", "architecture", "abi", "license", "license_files"}, "package")
    package_id = _str(pkg["id"], "package.id", 63)
    version = _str(pkg["version"], "package.version", 64)
    if not _ID.fullmatch(package_id) or not _SEMVER.fullmatch(version):
        raise RecipeError("invalid package ID or semantic version")
    if pkg["architecture"] != "x86_64" or pkg["abi"] != "hios-native-v1":
        raise RecipeError("HPM v1 requires x86_64 and hios-native-v1")
    lic = _str(pkg["license"], "package.license", 256)
    if not _LICENSE.fullmatch(lic) or lic.upper() in {"UNKNOWN", "NOASSERTION"}:
        raise RecipeError("explicit SPDX-style license expression is required")
    licenses = [_path(x, "package.license_files") for x in _list(pkg["license_files"], "package.license_files")]
    if not licenses:
        raise RecipeError("at least one license or notice file is required")

    src = _keys(doc["source"], {"url", "commit", "tree_sha256"}, "source")
    url = _str(src["url"], "source.url", 2048)
    parsed = urlsplit(url)
    if parsed.scheme != "https" or not parsed.hostname or parsed.query or parsed.fragment:
        raise RecipeError("source URL must be HTTPS without query or fragment")
    commit = _str(src["commit"], "source.commit", 64)
    if not _COMMIT.fullmatch(commit):
        raise RecipeError("source commit must be a full immutable Git object ID")
    tree_hash = _str(src["tree_sha256"], "source.tree_sha256", 64)
    if not _SHA256.fullmatch(tree_hash):
        raise RecipeError("source tree digest must be lowercase SHA-256")

    build = _keys(doc["build"], {"adapter", "profile", "configure_args", "build_args", "test_args", "outputs"}, "build")
    adapter = _str(build["adapter"], "build.adapter", 32)
    if adapter not in {"cmake", "meson"}:
        raise RecipeError("only fixed cmake and meson adapters are allowed")
    if build["profile"] != "max-debug":
        raise RecipeError("HPM v1 requires max-debug build profile")
    for key in ("configure_args", "build_args", "test_args"):
        if not _list(build[key], f"build.{key}"):
            raise RecipeError(f"build.{key} must not be empty")
    outputs = [_path(x, "build.outputs") for x in _list(build["outputs"], "build.outputs")]
    if not outputs or set(outputs) & set(licenses):
        raise RecipeError("outputs must be non-empty and distinct from license files")

    deps = _keys(doc["dependencies"], {"build", "runtime"}, "dependencies")
    for kind in ("build", "runtime"):
        if any(not _DEP.fullmatch(x) for x in _list(deps[kind], f"dependencies.{kind}")):
            raise RecipeError(f"{kind} dependencies must be pinned as package-id@version")

    caps = _keys(doc["capabilities"], {"requests"}, "capabilities")
    for cap in _list(caps["requests"], "capabilities.requests"):
        if not _CAP.fullmatch(cap):
            raise RecipeError("capability request has invalid syntax")
        scope = cap.split(":", 1)[1]
        if scope.startswith("/") and ".." in scope.split("/"):
            raise RecipeError("capability scope contains parent traversal")

    return RecipeSummary(package_id, version, adapter, commit, hashlib.sha256(raw).hexdigest(), tuple(outputs))

def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("recipe", type=Path)
    args = parser.parse_args()
    try:
        result = validate_recipe_bytes(args.recipe.read_bytes())
    except (OSError, RecipeError) as exc:
        parser.exit(1, f"HPM recipe rejected: {exc}\n")
    print(f"HIOS_HPM_RECIPE_VALID package={result.package_id} version={result.version} adapter={result.adapter} source={result.source_commit} sha256={result.recipe_sha256}")
    print("policy=no-privileged-scripts profile=max-debug worker-network=disabled")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
