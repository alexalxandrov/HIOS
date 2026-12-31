# HIOS FS-11 — Packaging and System Installation

**Status:** IN PROGRESS — ADR-0013 accepted; host reference tools started; target installer not implemented.  
**Decision date:** 2026-12-31.  
**Owner decision:** HPM/package/install work is moved out of FS-09 so that FS-09 can be accepted on its native application-runtime and File Manager criteria. This is a scheduling/scope separation only; ADR-0006 remains accepted as the long-term direction.

## Implementation checkpoint — 2026-12-31

The owner authorized the concrete design details; see [ADR-0013](../adr/0013-hpm-package-trust-build-and-generation.md), [HPM v1 specification](HIOS-HPM-V1-SPEC-20261231.md), and [implementation roadmap](HIOS-FS-11-IMPLEMENTATION-ROADMAP-20261231.md).

A host-only reference foundation has been implemented for strict recipe validation and immutable-generation publication, with tests that inject failures on both sides of the active-pointer commit. It is not an HIOS ext4 installer, does not invoke the compiler, does not implement TUF/Ed25519 verification, and does not launch a seL4 Build Worker.

The target installer remains blocked by FS-09 dynamic VFS/process lifecycle and enforced quotas, the current 4-KiB ext4 writer limit, missing crypto verification/provider, and incomplete FS-10. No physical storage, EFI, firmware, Secure Boot key or owner-machine configuration was touched.

## 1. Goal

Deliver the first reproducible, security-reviewed HIOS system installation and application packaging path. This phase owns the implementation of the Native-first HIOS Package Manager (HPM), source-build-on-install, package provenance and signatures, isolated build execution, transactional multi-file installation, and a complete installed system image.

This is not implemented by this planning record.

## 2. In-scope work

1. **Package identity and format**
   - Versioned package manifest and package identity.
   - Exact source/artifact provenance, dependency closure, file-level licensing and component records.
   - Authenticated package metadata and a defined trust/key-rotation/revocation model.
   - No path, label or package ID is treated as execution authority by itself.

2. **Source-build-on-install**
   - Build every program and system component from pinned, authenticated source during installation, consistent with ADR-0006.
   - Pin compiler, linker, build tools and dependencies; verify source locks and build inputs.
   - Retain maximum-practical diagnostics, symbols, assertions and applicable sanitizers; explicitly document freestanding/target-specific exceptions.
   - Use an isolated, resource-bounded, non-Docker build environment. Do not silently grant the build process device, kernel, root-CNode or unrelated storage authority.

3. **Transactional installation**
   - Stage complete package changes without exposing partial state.
   - Define durable commit points, journal/flush ordering, interruption recovery, rollback and idempotent retry semantics.
   - Test multi-file/multi-package installation and removal, dependency failure, storage exhaustion and every write/FLUSH fault boundary.
   - Reuse the accepted ext4/JBD2 bounded profile only within its verified limits; expand the profile before relying on unsupported filesystem semantics.

4. **System image and boot integration**
   - Produce a complete installed ext4 system image with a source-bound manifest and reproducible build record.
   - Preserve the separate FAT32 EFI System Partition boundary; no firmware/EFI modification without explicit owner approval for the exact operation.
   - Define first-install, upgrade, recovery and rollback flows.
   - Keep unsigned developer images distinct from Secure Boot-qualified releases.

5. **Application integration**
   - Integrate HPM with the trusted static app catalog/process manager only after executable provenance and digest verification are enforced.
   - Treat dynamic package installation as a trusted privileged operation with explicit authorization and audit records.
   - Maintain FS-09's least-privilege VFS and application-session model.

## 3. Dependencies and ordering

- FS-09 PM-2/PM-3 establishes actual isolated application creation and VFS session lifecycle.
- FS-09 PM-4/PM-5 establishes the File Manager and multi-client lifecycle needed for meaningful package UX and app integration.
- FS-05/FS-06/FS-07 provide the bounded writable ext4/JBD2 and recovery foundation; unsupported features remain fail-closed.
- FS-10 reviews package/install code and its supply chain as it is introduced. FS-10 cannot sign off on code that does not yet exist.
- ADR-0006 is the accepted direction, but concrete package format, trust/key lifecycle, build isolation and transaction interfaces require separate detailed specifications and owner decisions before implementation.

## 4. Exit gates (to be specified before implementation)

- Versioned HPM format, manifest schema, key/trust and provenance policy accepted by the owner.
- Source-build toolchain and dependency closure pinned, reproducible, and verified on a clean native non-Docker runner.
- Build isolation/resource boundary tested with adversarial build inputs and denial cases.
- Multi-file/multi-package install, upgrade, remove and rollback are atomic under exhaustive write/FLUSH fault injection.
- Complete ext4 system image has a verifiable source-bound manifest and deterministic validation procedure.
- Exact-head strict host tests, sanitizers, fuzzing, supply-chain checks, QEMU and UEFI/OVMF qualification pass.
- Every new executable/build/test/workflow input receives FS-10 line-level security review and finding disposition.
- Release signing, Secure Boot and physical Target 001 qualification are tracked as separate gates, not inferred from emulator success.

## 5. Explicit non-goals for this planning phase

- No implementation or claim of HPM/package/install completion.
- No Docker.
- No arbitrary runtime ELF or package path loading.
- No writes to physical disks, EFI variables, firmware or Secure Boot keys without separate exact-operation authorization.
- No claim of full ext4/POSIX compatibility or formal verification of the complete HIOS system.

