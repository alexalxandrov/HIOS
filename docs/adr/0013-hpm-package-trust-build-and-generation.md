# ADR-0013: HPM v1 package format, repository trust, build isolation and generation transactions

- Status: **ACCEPTED — OWNER-AUTHORIZED FS-11 DESIGN**
- Date: 2026-12-31
- Decision owner: HIOS project owner
- Design execution: ChatGPT GPT-6, explicitly authorized by the owner to select conservative implementation details and proceed without per-mechanism approval.
- Related: ADR-0002 (Native ABI/IPC), ADR-0006 (application runtime and packages), ADR-0012 (single primary ext4 volume), FS-09 PM-3/PM-5, FS-10, FS-11 plan.

## Context

ADR-0006 and the universal donor/source-build policy require HIOS to install every system component and application from authenticated, immutable source, use a resource-bounded non-Docker build environment, preserve maximum practical debugging, and commit package changes transactionally. The exact package format, repository trust, build sandbox and transaction mechanism were open. The owner authorized the design choices below on 2026-12-31.

This ADR selects the architecture. It does not assert that the HIOS runtime already provides dynamic VFS sessions, enforced per-process resource quotas, a cryptographic verifier, a build sandbox, full ext4 directory/file semantics, Secure Boot, a trusted clock, or a production installer.

## Decisions

### 1. HPM v1 artifact format

- Use a HIOS-owned, versioned HPM1 source-bundle container with a fixed 32-byte little-endian header, deterministic-CBOR manifest and contiguous source-input payload. The container is a binary transport format, not a precompiled executable package.
- Use the deterministic encoding requirements of RFC 8949 for CBOR. Reject duplicate map keys, indefinite-length items, non-minimal integer encodings, unknown critical schema fields, invalid UTF-8, non-NFC paths and out-of-order file entries.
- The manifest binds package ID/version, `package_kind=source-bundle/v1`, target architecture/ABI, exact source revision/tree digest, recipe and patch digests, license/notice metadata, dependency/toolchain provenance, declared capability requests, and source-input path/role/offset/size/SHA-256. Generated install outputs belong only in a separate local build-provenance record.
- HPM v1 contains only regular source-input files normalized to mode 0644. Each payload file has role `source`, `patch`, `build-metadata`, `license-notice` or `source-data`; no payload member is an install-tree output.
- Do not invent an embedded signature envelope. Authenticate the exact complete .hpm byte stream using its length and SHA-256 entry in signed TUF target metadata. Offline transfer requires the complete trusted TUF metadata chain and the package target entry; a bare .hpm file is never trusted by itself.
- Reject precompiled executable/bytecode content regardless of extension, including ELF, PE/COFF, Mach-O, WebAssembly modules, object files, static archives and shared libraries. Inspect file content; an extension denylist alone is insufficient. Package identity and file paths are data, not authority.

### 2. Repository trust, key lifecycle and rollback policy

- Adopt The Update Framework (TUF) metadata model, pinned to TUF specification v1.0.36, rather than creating a proprietary repository-signing protocol.
- Use Ed25519 signatures and independent role keys. Initial production policy: Root threshold 2-of-3 offline keys; Targets threshold 2-of-3 offline release keys; Snapshot 1-of-1 offline key; Timestamp 1-of-1 short-lived online key restricted to timestamp metadata. Delegated Targets roles may separate HIOS system packages from third-party namespaces.
- Root-key rotation/revocation follows TUF's sequential root-metadata update procedure and threshold verification. Trusted metadata versions and expiry are checked on every update. Persist the highest accepted root/targets/snapshot/timestamp versions in the trusted package state.
- Default metadata lifetimes: Timestamp 24 hours, Snapshot 7 days, Targets 90 days, Root 365 days. These are HIOS policy defaults, not values mandated by TUF; changing them requires a documented policy update.
- The root public keys are provisioned in the immutable boot/system trust anchor, never downloaded from the repository they authenticate. Private root and release keys remain offline. The online timestamp key cannot sign targets or root metadata.
- Fail closed when trusted time is unavailable or metadata is expired. The current HIOS platform has not qualified a secure clock or Secure Boot chain. Therefore the initial developer image cannot claim robust freeze/rollback resistance against an attacker who can replace the entire boot image or roll back the whole disk snapshot. TPM/measured-boot or another monotonic trust anchor is a separate release gate.
- A package downgrade is rejected unless an explicit trusted rollback operation selects a retained known-good generation. Rolling back application data or system files must never roll back the TUF root/key-revocation state.

### 3. Declarative source recipes and isolated Build Worker

- Use strict TOML hios-hpm-recipe/v1 files. The v1 schema supports only reviewed fixed build adapters (cmake and meson) with argument arrays; no shell command string, arbitrary custom plugin, post_install, root script or privileged package hook is permitted.
- Every source is fetched by a trusted fetcher using HTTPS and pinned to a full immutable Git object ID or an immutable archive SHA-256. Source tree digest, recipe digest, patches, exact build dependencies, toolchain, options, tests and resulting output hashes are recorded in provenance.
- The default and only v1 build profile is max-debug: full symbols, strict diagnostics, assertions, frame pointers/unwind data and applicable instrumentation. A freestanding or target-specific exception must be named and justified in the build record; it is not an implicit release profile.
- The Build Worker is a separate untrusted seL4 TCB with its own CSpace/VSpace. It receives only a read-only verified source snapshot, pinned toolchain input, private bounded scratch storage and a narrow output-staging capability. Network is disabled inside the worker; source acquisition is performed before the worker starts.
- The worker receives no root CNode, Untyped, kernel-control, device, PCI, MMIO, IRQ, DMA, IOMMU, raw Block Service, EFI or signing-key authority. It cannot install packages or mutate the active system generation. The trusted installer validates outputs and provenance and performs installation after the worker exits and its resources are quiesced/revoked.
- A minimal authenticated stage-0 seed may bootstrap a source-built stage-1 toolchain. Stage-1 then rebuilds the complete HIOS toolchain and all installed programs/components, including the selected GRUB UEFI loader, seL4 kernel, HIOS initial task/Bootstrap, graphics/input stack and terminal. The seed is temporary, pinned and provenance-recorded; it is not an installed HIOS component. See ADR-0014 for the source-only boot chain and terminal-first UI order.
- No Build Worker is enabled until actual kernel-object quotas, VFS join/revoke, worker quiescence and rollback are enforced. The current Process Manager resource ledger is metadata-only, and FS-09 PM-3/PM-5 are not complete.

### 4. Transactional installation and system generations

- HPM v1 publishes complete immutable system generations. The staging path is /system/generations/<generation-id>/; the active selector is the small root-owned regular file /system/state/active-generation.
- The installer builds and verifies the complete new generation, including package database, package file tree, service declarations and all generation-bound system metadata. User data under /home is not rolled back with the system generation.
- It flushes all staged content and the generation manifest, validates all file digests and dependency/capability policy, then replaces active-generation with one copy-on-write regular-file update and a successful durable SYNC/FLUSH. This single-file replacement is the transaction commit point. It does not depend on multi-file rename being atomic.
- Before the pointer commit, a crash leaves the old generation active; incomplete staging can be discarded. After the pointer commit, the new generation is active; recovery verifies the pointer and immutable generation manifest. Retained old generations provide explicit rollback. Ambiguous or corrupt active state fails closed; recovery must not guess based on directory names or timestamps.
- The complete new generation must be materialized before switching. Content-addressed build caches may reduce rebuild work only when source, recipe, patches, dependencies, toolchain and options all match; a cache never makes a remote prebuilt binary trusted.
- Generation publication is not considered implemented on HIOS until the ext4/JBD2 and VFS layers support the required nested directory tree, files larger than the current 4-KiB writer limit, durable SYNC, bounded recovery and atomic active-pointer COW replacement in the real FS TCB.

## Security consequences

Positive controls include standardized repository metadata roles and thresholds, explicit key rotation, immutable source and artifact identities, no privileged install scripts, network isolation during compilation, capability-limited staging, immutable system generations and a single durable publication point.

Residual risks remain: trust-anchor compromise, build-toolchain compromise, malicious source, parser bugs, incomplete reproducibility, metadata expiry without trusted time, disk-snapshot rollback, compromised boot chain, resource-exhaustion bugs, and implementation mistakes in the HPM/TUF/CBOR/ext4/VFS code. A valid signature proves identity/integrity relative to the trust root; it does not prove source safety or benign behaviour.

## Licensing consequences

Recipes must carry an explicit SPDX-style license expression and exact license/notice file paths. The build pipeline verifies that the source revision, patches and redistributed outputs are covered by the recorded rights. No source is imported solely because it is publicly accessible. Each donor component requires the existing docs/components/ provenance record and security review.

## Migration and reversal

The HPM1 header reserves a major/minor version boundary. A future incompatible package format requires a new major version and explicit migration tooling; parsers reject unknown major versions. TUF remains the repository trust layer if a later package payload layout changes. The generation pointer is versioned and remains independent of the physical EFI partition. A later owner-approved ADR may change thresholds or generation layout only with evidence and a migration path.

## Acceptance boundary

This ADR accepts the design decisions only. It does **not** close FS-11. Host-only recipe validation and generation-publication models are reference prototypes, not target installation code. FS-11 remains open until cryptographic metadata verification, source/toolchain bootstrap, real Build Worker isolation, filesystem/VFS support, exhaustive write/FLUSH fault testing, complete disposable system image generation, QEMU/OVMF qualification, and FS-10 review of every new trust-boundary file have passed.
