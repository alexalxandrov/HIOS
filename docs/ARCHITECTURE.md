# HIOS architecture

Status: **KERNEL SELECTED — standalone seL4** (ADR-0001 ACCEPTED, 2026-12-20). ABI, service framework, driver model and target configuration remain under research.

## Core architectural rule

HIOS is a native, component-oriented operating system. Its kernel and system services run directly on the machine. Components may occupy separate protection domains/address spaces and communicate through explicit IPC or typed interfaces. This is not a VM composition architecture.

A development emulator may be used to test boot images, but that does not change the target architecture.

## Accepted kernel foundation

**Standalone upstream seL4 is the accepted HIOS kernel foundation.** This is an owner-approved architectural decision recorded in [ADR-0001](adr/0001-kernel-foundation.md), not a temporary prototype preference.

HIOS will build its own native system around seL4:
- HIOS-owned initial task/system manager and service graph;
- HIOS-native ABI, capability allocation policy and typed IPC contracts;
- HIOS device/resource manager and isolated drivers;
- HIOS storage, networking, graphics/input, desktop and package/security services.

L4Re/Fiasco is not the selected framework. It remains the main comparative reference/fallback if concrete qualification evidence exposes a blocking seL4 limitation. Redox and HelenOS remain full-system architectural comparators and selective donor research sources.

Microkit, CAmkES and MCS are not automatically part of the selected base. They may be evaluated as optional system-construction tools or alternative user-space frameworks, but their use requires separate evidence and must not blur the distinction between standalone seL4 X64 proof claims and other configurations.

### Initial qualification baseline

- Upstream release baseline: seL4 17.0.0; exact retrieved source IDs are recorded in [SEL4-QUALIFICATION-PLAN.md](research/SEL4-QUALIFICATION-PLAN.md): kernel `62e345c…`, manifest `655b1f2…`, matching l4v `12c300e…`. Tag/signature and resolved-manifest checks are still required before syncing or building.
- Initial architecture target: x86_64 PC99/generic path for Target 001; Whiskey Lake must not be silently equated with Skylake.
- The X64 proof is limited to C-level functional correctness. It does not provide X64 high-level integrity/confidentiality/non-interference proofs and excludes IOMMU address translation, kernel startup, debug/profiling/printing interfaces, the HIOS boot chain, drivers, services or the laptop as a whole. The release-specific CAVEATS say no fast-path proof; however, `configs/X64_verified.cmake` sets `KernelFastpath=ON`. This configuration/proof mismatch must be reconciled before calling a built binary proof-covered.
- x86 SMP is supported but must be tested separately; its multicore verification status is not covered by the X64 proof.
- `KernelIOMMU` exists for VT-d, but x86 remains unverified. In seL4 17.0.0, VT-d IOMMU interrupt remapping for MSI/MSI-X is absent; only Intel Q35 Express and Intel 5500 are listed as tested VT-d chipsets. Target 001 is not yet qualified. No DMA-capable device may be passed to an untrusted driver or allowed to bus-master until a complete DMA and interrupt-isolation solution is independently demonstrated.
- The seL4 PC99 x86 image uses a Multiboot-compatible boot path. A UEFI loader chain and recovery design remain to be qualified.

See [SEL4-QUALIFICATION-PLAN.md](research/SEL4-QUALIFICATION-PLAN.md) for the active technical work plan. HIOS development must remain non-Docker; prepare a native, reproducible toolchain in a separate approved environment. The earlier equal-candidate comparison is historical and superseded.

## seL4 system-construction research

[SEL4-SYSTEM-CONSTRUCTION.md](research/SEL4-SYSTEM-CONSTRUCTION.md) records the current bootstrap, capability-allocation, process-lifecycle, IPC and scheduling research. The working hypothesis is a HIOS-owned dynamic manager over the direct seL4 API with a small static boot graph. This is not an accepted framework or ABI decision; ADR-0002 remains PROPOSED.

## Proposed layers

### 1. Boot and platform establishment
- UEFI boot path for the first x86_64 target, subject to hardware inventory.
- Secure/measured boot design, key ownership, recovery and rollback policy.
- ACPI discovery, APIC/interrupt handling, CPU topology, memory map.
- PCI enumeration and IOMMU discovery.
- Hardware inventory and capability reporting.

### 2. Kernel and authority
- Kernel responsibilities should remain small.
- Define address-space, thread, scheduling, interrupt, mapping, IPC, capability and fault semantics.
- Decide how authority is created, delegated, revoked, and audited.
- Keep the trusted boot chain and kernel configuration reproducible.
- Do not assume the complete system inherits seL4's proof.

### 3. Native service model
Potential services:
- initial task / system manager;
- device and bus manager;
- storage and block-device service;
- VFS and filesystem servers;
- USB host and device-class services;
- network interface and network-stack services;
- graphics/display and input services;
- audio service;
- process/application launcher;
- security policy service;
- logging and update services.

Each service must have a defined IPC contract, capability requirements, failure model, and restart/recovery behaviour.

### 4. Driver architecture
Drivers should run outside the kernel where possible. Define HIOS-native device APIs first. Port a driver only through a narrow adaptation layer; do not expose a complete Linux or BSD kernel ABI to all of HIOS.

Potential sources, subject to donor review:
- Linux drivers and subsystems;
- FreeBSD and NetBSD drivers/subsystems;
- selected OpenBSD code;
- original HIOS drivers.

A ported driver is not automatically isolated or safe. Document DMA, MMIO, interrupt, reset, firmware-loading, and privilege requirements.

### 5. Storage and trust
- HIOS-owned VFS and storage policy.
- Filesystem implementations selected after requirements and license review.
- Quarantine and content inspection for untrusted ingestion.
- Cryptographic object identity and provenance metadata.
- Execution policy separate from scan verdicts.
- Integrity verification for system files and approved immutable objects.
- Atomic, signed updates and rollback protection.

### 6. Networking
Define a native network-device contract and a separately testable network stack. Evaluate BSD and Linux sources; document protocol coverage, attack surface, and licensing. Network policy must be enforced outside the control of ordinary applications.

### 7. Graphics and desktop
- Start with a simple framebuffer path for bring-up.
- Define HIOS display, surface, input, font, clipboard, and window contracts.
- Build a small display server/compositor and window manager.
- Add GPU acceleration only after the basic display path is reliable.
- Evaluate Mesa/Linux DRM code selectively for GPU support; do not assume a Linux graphics stack can be dropped in without substantial porting.
- The desktop must not have authority to disable security policy.

### 8. Application and package ecosystem
- HIOS-native application ABI and SDK.
- Source recipes, dependency declarations, isolated build jobs, provenance and package signatures.
- Reproducibility checks where practical.
- Optional compatibility layers are separate projects and must not compromise the trusted core.
- ReactOS may be researched for a future selective Win32/NT compatibility layer, but this is not a foundational requirement.

## Major unknowns

- Which exact seL4 release, x86 configuration and SMP mode meet HIOS requirements?
- Can the target's VT-d/IOMMU topology be enforced safely despite the current proof-scope exclusion?
- Which UEFI loader chain and recovery design provide an acceptable trusted computing base?
- Which services and drivers can be ported without importing excessive kernel assumptions?
- What is the minimum driver set needed for the HP machine?
- Which graphics hardware is present, and what is the realistic acceleration path?
- What is the correct native ABI and language/runtime strategy?
- Which storage and network implementations meet the security and licensing constraints?

Resolve these with evidence and ADRs, not intuition.


## Application ecosystem — proposed direction

[ADR-0006](adr/0006-application-runtime-and-packages.md) records a **PROPOSED** design for native applications, a binary-first/source-capable HIOS package manager (working name HPM), constrained declarative recipes, transactional updates, provenance and optional compatibility layers. It is not an accepted ABI or implementation authorization.

The native HIOS ABI remains primary and is governed separately by ADR-0002. Candidate application targets are staged: WASM/WASI as an early portable runtime after capability APIs exist; POSIX/Linux user-space compatibility as a separately isolated porting interface; PE/Win32 compatibility as a later user-mode subsystem; and Darwin/Mach-O compatibility only as long-term research. Foreign kernel drivers are out of scope. Compatibility processes receive brokered HIOS capabilities and cannot bypass native security policy.

Source builds should use isolated, resource-limited environments and declarative recipes. The privileged package transaction engine must consume validated metadata rather than execute arbitrary package-supplied root scripts. Signatures establish artifact provenance/integrity relative to a trust key; they do not establish that an application is safe.


## Universal donor integration policy

Any OS may contribute code or designs to HIOS: Windows/NT, macOS/Darwin/XNU, Linux, BSD and other systems are all full donor ecosystems. Reuse may range from adapted ideas to direct copying of source fragments, large components or complete subsystems where exact licenses and distribution rights permit. Older "reference-only" or donor exclusions are superseded by [the universal donor policy](UNIVERSAL-DONOR-SECURITY-AND-SOURCE-BUILD-POLICY.md).

Donor code is not accepted on reputation alone. Record immutable provenance, exact files, license obligations, dependency closure, donor ABI assumptions, HIOS adapter, privilege boundary, security review, tests and patch tracking. Preserve a coherent native HIOS architecture and the accepted standalone seL4 kernel decision. Donor eligibility does not itself approve a particular ABI, driver framework or subsystem.


## Install-time source compilation and maximum-debug profile

The target HIOS installation model compiles every program and component, including kernel/system components, drivers, libraries, services, desktop software and user applications, from authenticated, pinned source during installation. Builds must be isolated and resource-limited, with source/recipe/toolchain provenance recorded.

Maximum practical debugging is the default install profile: retain debug symbols, assertions, strict compiler diagnostics, frame pointers/unwind information and applicable sanitizers/instrumentation. Freestanding or target-specific incompatibilities must be documented per component. This requirement is not yet an implemented package-manager feature.


## Source-built system and terminal-first GUI

All HIOS-controlled installed software is built locally from authenticated, immutable, pinned source. HPM delivers source bundles only and rejects precompiled executables/bytecode by content inspection. The authenticated Stage-0 seed exists only to bootstrap Stage-1 and is excluded from the installed HIOS generation. The first graphical interface is the full-screen terminal showing boot/log output and accepting keyboard input; desktop and File Manager start only after terminal READY. See [ADR-0014](adr/0014-source-built-system-and-terminal-first-boot.md).
