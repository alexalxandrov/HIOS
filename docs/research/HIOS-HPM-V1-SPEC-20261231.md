# HIOS HPM v1 package format and repository contract

- **Status:** accepted design under ADR-0013; target parser/installer not implemented.
- **Date:** 2026-12-31.
- **Scope:** deterministic package bytes, metadata, trust and extraction rules for the first native HIOS package-manager prototype.

## 1. HPM1 container

Every HPM v1 package is one deterministic binary file. There is no ZIP/TAR layer, no compression layer and no package-supplied extraction program.

### Fixed header — 32 bytes, little-endian

| Offset | Size | Field | Required value / meaning |
|---:|---:|---|---|
| 0 | 8 | magic | ASCII HIOSPKG followed by NUL |
| 8 | 2 | major | 1 |
| 10 | 2 | minor | 0 for this specification |
| 12 | 4 | manifest_bytes | 1..1,048,576 |
| 16 | 8 | payload_bytes | exact sum of all file sizes; bounded by installer policy |
| 24 | 4 | file_count | 1..4,096 |
| 28 | 4 | flags | zero; any non-zero value is rejected |

The fixed header is followed by exactly manifest_bytes of deterministic CBOR, followed by exactly payload_bytes of source-input contents. No trailing data is permitted. HPM1 is a source-bundle transport container, not a prebuilt binary application store; generated executables/libraries are outputs only after a local, provenance-bound build. Package authentication is external: a signed TUF Targets metadata entry binds the complete .hpm target's byte length and SHA-256.

### Manifest map

The CBOR top-level map uses only these keys in v1:

| Key | Type | Meaning |
|---|---|---|
| schema | text | hios-hpm-manifest/v1 |
| package_kind | text | source-bundle/v1; rejects any other v1 value |
| package_id | text | canonical lowercase package identifier |
| version | text | pinned semantic version |
| architecture | text | x86_64 |
| abi | text | hios-native-v1 |
| source | map | HTTPS URL, immutable commit/archive identity and source-tree SHA-256 |
| recipe_sha256 | 32-byte byte string | exact recipe TOML bytes |
| license | text | SPDX-style expression |
| license_files | array of relative text paths | notices/licenses included with the package |
| dependencies | array | exact package ID/version/ABI constraints |
| build | map | toolchain digest, adapter, max-debug profile and build options digest |
| capabilities | array | requested capabilities; not grants |
| files | array | sorted source-input file records; never precompiled install outputs |

Each file record is a map with path (UTF-8 NFC relative POSIX path inside the source bundle), role (source, patch, build-metadata, license-notice or source-data), offset (payload-relative), size, sha256 and mode (0644 only; executable mode forbidden).

### Exact v1 nested-map schema

The following exact field sets are normative; unknown keys at any level are rejected:

- `source`: `url` (HTTPS text), `revision` (full lowercase 40- or 64-hex Git object ID, or `sha256:<64 lowercase hex>` immutable archive identity), and `source_tree_sha256` (32-byte CBOR byte string).
- `build`: `toolchain_sha256` and `options_sha256` (each a 32-byte CBOR byte string), `adapter` (`cmake` or `meson`), and `profile` (`max-debug`).
- Each `dependencies` entry: `package_id`, exact `version`, and `abi` (`hios-native-v1`). Dependency IDs are unique and self-dependencies are rejected.
- Each `files` entry: `path`, `role`, `offset`, `size`, `sha256` (32-byte CBOR byte string), and `mode` (unsigned integer 420 decimal / octal 0644).
- `recipe_sha256` is a 32-byte CBOR byte string. `capabilities` contains unique request strings only; it never grants authority.

The HIOS host reference implementation is `tools/hpm_package.py`. It implements the fixed header, constrained deterministic-CBOR codec, structural manifest validation, contiguous payload and digest checks, path/type policy, signature-based rejection of executable and nested archive content, and deterministic writing. Its result is **untrusted format validation only**. It does not fetch sources, verify TUF metadata, validate Ed25519 signatures, authenticate a target, extract files, invoke a build, or install packages. The TUF/Ed25519 and target implementation gates remain mandatory. File records are sorted by UTF-8 path bytes with contiguous non-overlapping offsets. Source-bundle paths do not designate install destinations; those are derived only from reviewed local build outputs and trusted installer policy.

### Deterministic CBOR profile

- Follow RFC 8949 core deterministic encoding: definite lengths, shortest integer/length representation and deterministic map-key ordering.
- Reject duplicate map keys, indefinite-length items, floating-point values, unsupported CBOR tags, non-minimal encodings and trailing CBOR bytes.
- Reject unknown top-level/record fields unless a future schema version explicitly marks a field as critical and defines its handling.
- Limits: 1 MiB manifest, 4,096 files, path up to 1,024 UTF-8 bytes, package and extracted-file limits set by the installed HIOS policy. The parser must check all arithmetic for overflow before allocating or copying.

## 2. Paths and file types

Only regular source-input files are supported. The payload contains source, patches, declarative build metadata, notices/licenses and reviewed non-executable source assets; it is not an install-tree archive.

- relative paths only; no leading slash, backslash, empty component, dot or dot-dot component;
- UTF-8, Unicode NFC, no NUL or control characters;
- no duplicate paths and no file/directory prefix collision;
- extraction must be descriptor-relative, use no-follow semantics, create files exclusively in a private staging generation, and reject any symlink or non-directory parent.

The source-bundle extractor normalizes every file to 0644 and grants no executable authority. The parser rejects executable/bytecode content by file signature inspection: ELF, PE/COFF, Mach-O, WebAssembly, object files, static archives and shared libraries, irrespective of filename extension. The trusted Build Worker compiles the source and records generated-output provenance before installation.

## 3. TUF repository metadata

Repository metadata follows TUF v1.0.36. The trusted root metadata pins the role public keys and thresholds. TUF metadata signs exact package target lengths and hashes; the HPM manifest cannot override or self-assert repository trust.

Initial HIOS role policy:

| Role | Threshold | Key custody | Default expiry |
|---|---:|---|---:|
| Root | 2 of 3 | offline, separated storage | 365 days |
| Targets | 2 of 3 | offline release keys | 90 days |
| Snapshot | 1 of 1 | offline | 7 days |
| Timestamp | 1 of 1 | online, restricted to timestamp | 24 hours |

A package is installable only after the client validates the current trusted root chain, role thresholds, target hash/length, snapshot consistency, metadata versions and expiry. Delegated Targets roles separate core HIOS/system packages from third-party namespaces. Private root/release keys are never present in package repositories or Build Worker environments.

TUF's sequential root rotation and metadata version rules provide key-change and metadata rollback controls relative to the client's trusted state. HIOS still needs a protected persistence and trusted-time design. A whole-disk snapshot rollback can rewind disk-resident metadata state; current HIOS has no qualified TPM/monotonic counter or Secure Boot/measured-boot chain to defeat that threat. No stronger claim is permitted.

## 4. Source recipe

recipe.toml uses hios-hpm-recipe/v1, strict keys and only fixed build adapters. v1 adapters are CMake and Meson. Build inputs are passed as argument arrays, never interpolated into a shell command string. Unknown fields (including hooks, post_install, install_script and custom executors) are rejected.

The recipe pins:
- package identity, semantic version, architecture, native ABI and explicit license/notice files;
- an HTTPS source URL, full immutable commit ID or archive SHA-256, and source-tree digest;
- exact build/runtime dependency versions;
- build adapter, configure/build/test arguments and exact expected output paths;
- capability requests, which remain untrusted declarations requiring separate owner policy.

The only v1 build profile is max-debug. The build record binds source, recipe, patch set, dependency closure, compiler/toolchain, environment options, test results and output SHA-256 values. If a freestanding flag is incompatible, the build record names it and provides the reason.

## 5. Build-worker boundary

The trusted fetcher authenticates and stages all sources before invoking the Build Worker. The Build Worker is a separate TCB with a private CSpace/VSpace, no network, no device or kernel-control capabilities, no root CNode or Untyped authority, no Block Service or signing-key access, read-only source/toolchain inputs, and bounded private scratch/output space. It can emit candidate artifacts only. A trusted HPM supervisor checks source and output identity, license/recipe policy, tests and package metadata before the package can enter installation staging.

The sandbox resource limits must be enforced by actual allocation and scheduling controls, not a metadata-only quota ledger. A timed-out worker is not considered stopped until it is quiesced and its capabilities/resources are revoked. These requirements depend on FS-09 Process Manager/VFS milestones and remain unimplemented.

## 6. Generation transaction

The first install and every system/package update produce a complete immutable generation at /system/generations/<generation-id>/. The package database, system files, service declarations and generation manifest are part of the generation. User data under /home is outside system rollback.

The installer validates the completed generation, verifies every file against its package manifest, flushes the staged tree and manifest, then atomically replaces the small regular file /system/state/active-generation using one COW/JBD2 transaction and a successful durable SYNC/FLUSH. That file replacement is the only publication point. The active system resolver reads it when binding the system root; it must never merge old and new generations implicitly.

Before publication, the old generation remains active. After publication, the new generation is active. Old complete generations are retained for an explicit rollback/health-acceptance window; abandoned staging trees are cleaned during recovery. A corrupt or missing active generation fails closed and requires an explicit trusted recovery/rollback operation.

The HIOS ext4 implementation must first grow beyond the current 4-KiB file and limited nested-directory profile. The host reference model in tools/hpm_generation.py is not evidence of real ext4 durability or target installation.

## 7. Required rejection tests

The parser/verifier test matrix must include malformed/truncated headers, integer overflow, non-canonical CBOR, duplicate CBOR keys, unknown critical fields, path traversal, Unicode normalization collisions, duplicate paths, file/directory collisions, overlapping/gapped offsets, payload length mismatch, digest mismatch, unsupported file types/modes, TUF threshold failure, expired metadata, revoked keys, lower metadata versions, target hash/length mismatch, dependency cycles, unpinned source/toolchain, missing license notices, unauthorized capabilities, symlink substitution, storage exhaustion and failures at every write/FLUSH boundary.

No HPM1 package is trusted until the complete TUF verifier and parser pass this matrix on the exact source revision and receive FS-10 review.
