# seL4 qualification plan — HIOS primary kernel

Status: **ACTIVE QUALIFICATION PLAN**. Standalone seL4 is owner-approved by ADR-0001 (ACCEPTED, 2026-12-20). This plan qualifies the exact source, configuration and platform; it does not reopen the kernel-family choice absent blocking evidence.

## Objective and decision boundary

- **Selected kernel:** standalone upstream seL4.
- **Initial baseline:** seL4 17.0.0. Pin immutable source, matching l4v proof release, sel4test manifest and all transitive revisions before any build. The official seL4Test instructions use manifest tag `refs/tags/17.0.0` for a compatible release checkout.
- **Architecture:** x86_64 generic / documented PC99 path initially. Whiskey Lake must not be presumed equivalent to Skylake.
- **System ownership:** HIOS builds its own initial task/system manager, ABI, IPC policy, capability allocation, drivers/services, storage/network/graphics, desktop and security policy.
- **Conditional alternative:** L4Re/Fiasco is a research reference/fallback only if concrete qualification evidence blocks a mandatory HIOS requirement.
- **Frameworks:** Microkit, CAmkES, MCS and similar tools are not implicitly selected. Track their configuration/proof scope separately.
- **Source reuse:** kernel choice does not approve any driver, loader, service, library or donor code import.

## Gate 0 — source and build reproducibility

1. Use official versioned seL4Test manifest tag `refs/tags/17.0.0`; confirm it resolves and record its immutable commit SHA before syncing.
2. Pin matching proof release `seL4-17.0.0` (l4v release tag; published short commit `12c300e`) and record full SHA. Record all project SHAs resolved by the manifest.
3. Record source provenance, licenses, toolchain versions, exact configuration, commands and sanitized logs.
4. Use a fresh, isolated workspace and QEMU TCG. Do not install missing tools without explicit owner approval.
5. Reproduce upstream x86_64 simulation build and tests; explain each skip/failure.
6. Keep raw paths and host-specific logs private; commit only reviewed sanitized evidence.

Official checkout/build reference sequence (documentation only; not yet run):

~~~bash
repo init -u https://github.com/seL4/sel4test-manifest.git -b refs/tags/17.0.0
repo sync
mkdir build-x86_64
cd build-x86_64
../init-build.sh -DPLATFORM=x86_64 -DSIMULATION=TRUE
ninja
./simulate
~~~

Before syncing, verify that the tag exists and resolves to the expected release; after sync, record the full SHA of every project. This does not authorize running the commands on Kali.

**Pass:** clean workspace reproduces the build/config from pinned inputs. This is not physical validation or proof of the whole HIOS system.

## Gate 1 — upstream kernel and proof-scope ledger

Record the exact kernel config, fast-path setting, debug interfaces and matching proof artifacts. Explicitly map proof claims versus exclusions. The documented X64 proof is C-level functional correctness without the fast path; current verified-config exclusions include IOMMU address translation, kernel startup and debug/profiling/printing interfaces. x86 SMP is separately supported but not covered by the X64 proof scope.

**Pass:** each assurance claim is traceable to exact artifact, configuration, assumptions and exclusions.

## Gate 2 — HIOS-owned runtime design

Specify (before implementation) an initial task/system manager and two isolated user services. Define capability creation/delegation/revocation, typed bounded IPC, async notifications, cancellation, quotas, fault handling, restart and stale-handle behavior. Do not adopt L4Re's ABI or service graph wholesale.

**Future pass criteria:** unauthorized access fails; malformed/oversized messages reject; revoked capabilities remain revoked across restart; tests are repeatable. This document alone does not authorize implementation.

## Gate 3 — read-only platform discovery in emulation

Bounded parsing and deterministic reporting for memory map, ACPI, MADT/APIC, timer, CPU topology, PCI and DMAR. Test malformed and hostile tables. No device initialization and no bus mastering.

**Pass:** hostile input is safely rejected and does not cause uncontrolled memory/resource behavior.

## Gate 4 — SMP qualification

Treat SMP as distinct from the formally covered X64 baseline. Test core startup, scheduler, IPI, TLB shootdowns, synchronization, interrupt delivery, core online/offline and fault behavior in emulator, using the exact intended configuration.

**Pass:** stress/fault tests show no deadlocks, stale mappings, authority leaks or corruption. This is test evidence, not a formal-verification claim.

## Gate 5 — VT-d/IOMMU and interrupt remapping

This is security-critical and outside current X64 proof scope. Emulated tests must demonstrate:
- restrictive default-deny DMA domains;
- safe mapping/unmapping and confirmed IOTLB invalidation completion;
- fault containment and audit;
- revoke/invalidate before memory reuse;
- interrupt remapping and requester identity controls;
- PCI isolation-group, root-port, ACS and P2P analysis;
- driver quiesce/reset/restart lifecycle.

No broad identity mapping. Unknown isolation means the device stays disabled.

**Pass:** unmapped DMA is contained and adversarial sequences confirm safe revocation ordering. Emulator behavior is not physical VT-d qualification.

## Gate 6 — UEFI/GOP boot chain and recovery

The documented seL4 PC99 route is Multiboot-compatible; HIOS must separately design/review its UEFI loader chain, image trust, rollback, recovery and GOP framebuffer handoff. Preserve framebuffer metadata before ExitBootServices.

No EFI variable writes, Secure Boot key operations, firmware modifications, disk/USB image writes or physical boot without separate explicit owner approval and a tested recovery route.

## Gate 7 — Target 001 physical qualification (separate approval)

Target: HP EliteBook x360 1030 G4, Intel i7-8665U / Whiskey Lake. Kali occupies the internal system disk, which is not to be written or used for raw-device testing. After all emulator gates, physical tests may be separately proposed for ACPI/APIC, CPU features, memory map, timer, PCI/DMAR, GOP and safe read-only input/storage. Wi-Fi, LTE, audio, suspend, GPU acceleration and remaining devices require individual gates.

## Assurance ledger and exit criteria

For every claim, record release, config hash, source SHA, proof artifact, assumptions, exclusions, test evidence and responsible reviewer. Distinguish upstream formal proof, upstream tests, HIOS tests, emulator observations and Target 001 validation.

Initial qualification exit requires:
- reproducible pinned seL4 17.0.0 baseline and upstream test results;
- proof-scope matrix for exact chosen config;
- emulated read-only ACPI/PCI/DMAR discovery;
- explicit SMP and IOMMU risk evidence/plans;
- reviewed UEFI loader/recovery architecture;
- a bounded HIOS-owned prototype proposal for the next implementation phase.

Never claim HIOS, its boot chain, SMP, IOMMU, drivers, services or laptop as formally verified merely because seL4 is used.

## Primary references (checked 2026-12-20)

- https://docs.sel4.systems/Hardware/X64.html
- https://docs.sel4.systems/Hardware/
- https://docs.sel4.systems/projects/sel4/verified-configurations.html
- https://docs.sel4.systems/projects/sel4/configurations.html
- https://docs.sel4.systems/projects/sel4/frequently-asked-questions.html
- https://docs.sel4.systems/releases/sel4/17.0.0.html
- https://github.com/seL4/l4v/releases
- https://docs.sel4.systems/seL4Test.html
- https://docs.sel4.systems/Developing/Building/Using
- https://github.com/seL4/sel4test-manifest
