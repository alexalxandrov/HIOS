# HIOS Architecture Decision Records

ADRs document architectural choices and their consequences. A document with status PROPOSED is a research record, not an approved decision.

Only the project owner may mark a major ADR ACCEPTED. Agents must not treat a proposed ADR as implementation authorization.

## Current records

| ADR | Topic | Status |
|---|---|---|
| [0001](0001-kernel-foundation.md) | Kernel foundation — standalone seL4 | **ACCEPTED** |
| [0002](0002-native-abi-ipc.md) | Native ABI and IPC | **ACCEPTED — ARCHITECTURAL DIRECTION; DETAILS OPEN** |
| [0003](0003-driver-model.md) | Native driver architecture and donor ports | PROPOSED |
| [0004](0004-dma-iommu-policy.md) | DMA and IOMMU security | PROPOSED |
| [0005](0005-graphics-and-input.md) | Graphics and input bring-up | **ACCEPTED — STAGE 1 GOP SOFTWARE DISPLAY** |
| [0006](0006-application-runtime-and-packages.md) | Application runtime, package management and compatibility | **ACCEPTED — DIRECTION; IMPLEMENTATION DETAILS OPEN** |
| [0007](0007-vspace-asid-isolation.md) | First isolated child VSpace and ASID ownership | **ACCEPTED** |

| [0008](0008-storage-and-filesystem.md) | Storage, block-device, VFS and filesystem architecture | PROPOSED |
| [0009](0009-isolated-vfs-service-v1.md) | Isolated VFS service v1 execution boundary | **ACCEPTED — LIMITED PROTOTYPE SCOPE** |
| [0010](0010-isolated-gop-display-service.md) | Isolated GOP Display Service authority boundary | **ACCEPTED — LIMITED CONTROL-PLANE PROTOTYPE; NO GOP DELEGATION** |
| [0011](0011-xnu-donor-and-kernel-diagnostics.md) | XNU donor policy and kernel diagnostics direction | **ACCEPTED — OWNER-DIRECTED POLICY** |
| [0012](0012-writable-filesystem-format.md) | Writable filesystem and primary-volume layout | **ACCEPTED — OWNER DECISION; IMPLEMENTING** |
| [0013](0013-hpm-package-trust-build-and-generation.md) | HPM v1 format, TUF repository trust, isolated build and generation transactions | **ACCEPTED — FS-11 DESIGN; IMPLEMENTATION OPEN** |\n| [0014](0014-source-built-system-and-terminal-first-boot.md) | Source-built HIOS system and terminal-first graphical boot | **ACCEPTED — OWNER-DIRECTED REQUIREMENT; IMPLEMENTATION OPEN** |

## Status meanings

- PROPOSED: options and evidence are being evaluated.
- ACCEPTED: owner-approved decision; implementation may follow the documented scope. An ADR may be accepted at a bounded direction level while its detailed public interfaces, security-sensitive mechanisms and implementation gates remain open; the ADR must state those limits explicitly.
- REJECTED: option explicitly not selected, with rationale.
- SUPERSEDED: replaced by a later ADR.
