# HIOS architecture

Status: RESEARCHING. No kernel, ABI, or driver framework has been finally selected.

## Core architectural rule

HIOS is a native, component-oriented operating system. Its kernel and system services run directly on the machine. Components may occupy separate protection domains/address spaces and communicate through explicit IPC or typed interfaces. This is not a VM composition architecture.

A development emulator may be used to test boot images, but that does not change the target architecture.

## Working hypothesis

Investigate seL4 as a possible low-level trusted foundation because of its capability model and formal-verification work. This is a hypothesis, not a final choice. Evaluate its actual x86_64 support, boot path, interrupt/timer/APIC support, SMP, IOMMU/DMA model, memory management, and the scope of applicable proof.

Investigate QNX-style resource managers and restartable user-space services as design references. Do not assume QNX code is available for reuse.

Investigate Genode only as a reference implementation and source of ideas. HIOS must own its architecture and implementation; do not make Genode a dependency or copy its subsystems.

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

- Is seL4 the right kernel for the target desktop workload and hardware?
- Should HIOS use a custom kernel instead?
- Which services and drivers can be ported without importing excessive kernel assumptions?
- What is the minimum driver set needed for the HP machine?
- Which graphics hardware is present, and what is the realistic acceleration path?
- What is the correct native ABI and language/runtime strategy?
- Which storage and network implementations meet the security and licensing constraints?

Resolve these with evidence and ADRs, not intuition.
