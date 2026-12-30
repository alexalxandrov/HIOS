# FS-10 — release audit and qualification checkpoint

- **Status:** NOT COMPLETE — release gate remains open.
- **Date:** 2026-12-30.
- **Scope:** filesystem work through FS-08 and the documented FS-09 mount-layout contract.
- **Baseline:** `main` at FS-07 merge `ecbe71b1441a2dbf910c4bfdcbf3236f9c547278`.
- **Primary audit record:** [security audit coverage ledger](../security/AUDIT-COVERAGE.md).
- **Related:** [filesystem end-to-end roadmap](HIOS-FILESYSTEM-END-TO-END-ROADMAP.md), [FS-08 cache design](HIOS-FS-08-CACHE-DESIGN-20261230.md), [FS-09 mount-layout contract](HIOS-SYSTEM-MOUNT-LAYOUT-FS-09-20261230.md).

## 1. Acceptance status

| FS-10 criterion | Evidence / current position | State |
|---|---|---|
| Review every changed source line and imported component | Main's audit ledger remains OPEN; older inventory is explicitly historical/stale. FS-08 files have been added to a new candidate inventory as NOT REVIEWED. No independent full review or finding disposition exists. | **BLOCKED** |
| Exact-source strict diagnostics, host tests, ASan/UBSan and parser-fuzz regression | FS-07 exact-head host/sanitizer/fuzz gate is recorded as PASS. FS-08 cache host tests passed on an earlier exact storage-source commit; current runtime candidate still needs a final exact-head storage run. | **PARTIAL** |
| Re-run the durability/fault matrix | FS-07 inherited the bounded 19-write-boundary and 7-FLUSH-barrier matrix; exact FS-08 runtime integration has not yet demonstrated the same matrix with its cache enabled. | **PARTIAL** |
| Exact-source QEMU and UEFI/OVMF | The current FS-08 child-payload candidate is still under QEMU/OVMF validation. Earlier cache-runtime candidates failed either the child ELF size gate or compile-time integration; those runs are not acceptance evidence. | **NOT ACCEPTED** |
| Repeated cold boots with mount/recovery invariants | FS-06 evidence includes ten cold boots per QEMU/OVMF workflow. No ten-boot exact-head result includes the FS-08 cache-enabled runtime yet. | **NOT ACCEPTED** |
| Reproducible image manifest | Existing boot workflows generate exact-source provenance for the disposable GPT/FAT32 boot image. There is no complete installed system image containing the primary ext4 root and a package/install manifest. | **PARTIAL** |
| ADR, component, status and roadmap synchronization | FS-09 mount layout and FS-08 implementation notes are being recorded. ADR-0006 remains PROPOSED; no system installer or app-facing file manager is accepted. | **PARTIAL** |
| Physical Target 001 | No independently approved disposable physical target, read-only inventory or physical test authorization is present. The active Kali NVMe and all physical media remain excluded. | **OUT OF SCOPE / NOT QUALIFIED** |
| DMA/IOMMU and interrupt-remapping qualification | Target 001 controller assignment remains blocked by the existing seL4 DMA/IOMMU and MSI/MSI-X interrupt-remapping gates. | **NOT QUALIFIED** |

## 2. Repository-wide audit findings that remain open

The main-branch audit ledger states that no file has final security sign-off and that no file may be labelled AUDIT COMPLETE until exact line coverage, methods/tools/versions, findings, remediation commits, regression evidence and residual risks are recorded.

The following are still explicit blockers:

- The historical 122-file audit inventory is stale and must be regenerated against the current main tree.
- Service lifecycle/rollback still lacks exhaustive syscall-level fault injection at every real seL4 retype/map/unmap/delete/suspend/revoke operation.
- The project-wide maximum-practical-debug policy is not uniformly implemented; freestanding exceptions require per-component records.
- ADR-0006 package-manager, signed repository and isolated build-sandbox architecture remain proposed; the install-time source-build requirement is not implemented.
- GitHub Actions immutable pinning and branch protection/required checks remain an owner-governance decision. Draft PRs are not merged into main and do not create a release.
- Secure Boot, signed updates, physical recovery, DMA/IOMMU, SMP, production device drivers and physical storage are not qualified.
- Desktop application process lifecycle and the file-manager application are not implemented; FS-09 is therefore not complete.

These are project/release blockers, not findings that can be fixed by marking filesystem phases complete.

## 3. Filesystem scope and claims

The completed FS-05–FS-07 gates apply only to the explicitly bounded HIOS ext4/JBD2 profile. They do not establish general ext4, POSIX or Linux compatibility, a production-scale root filesystem, physical power-loss safety, physical NVMe support, or formal verification.

FS-08 remains unaccepted until the exact same source SHA passes the runtime and host gates, including QEMU/OVMF and the durability/recovery regression with the cache enabled.

FS-09 remains unaccepted until an app-facing VFS client, file manager, package/install architecture and fresh disposable system-image workflow exist and pass end-to-end tests.

## 4. Release disposition

**FS-10 exit gate: NOT MET.** Do not create a release or claim production readiness from this checkpoint. Continue to record exact source SHA, image SHA-256, toolchain, test outcomes and residual risks. Physical hardware qualification remains a separate explicit approval gate and is not required to pretend that it has passed.

No physical disk/NVMe, EFI variable, firmware, Secure Boot key, host storage configuration, DMA/IRQ/MMIO/PCI assignment or active Kali NVMe was modified by this work.


## 5. Updated evidence — 2026-12-30

FS-08's bounded runtime gate is now complete on exact source SHA `addbcfd7dd840c91fcce02e59e833fc1df2318f9`:

- Storage Host Core run [#52788356242](https://github.com/alexalxandrov/HIOS/actions/runs/52788356242): PASS, 47 LRU checks + 27 compact-cache checks, ASan/UBSan, CTest 26/26.
- QEMU run [#52790170597](https://github.com/alexalxandrov/HIOS/actions/runs/52790170597): PASS, ten cold boots, cache-hit and byte-identity smoke after mount/remount, mutation matrix and Supervisor fault injection.
- UEFI/GRUB2/OVMF run [#52790170487](https://github.com/alexalxandrov/HIOS/actions/runs/52790170487): PASS, exact-source 128 MiB GPT/FAT32 developer image and ten cold boots. Image SHA-256 `6fdb3410a6234bc06c8601bd29ba9ce7fb8289d817e7bafee9a768e045303969`. This is unsigned; Secure Boot is not qualified.

FS-09 also has a tested partial building block: host VFS RPC client and seL4 transport adapter on branch `feature/fs09-vfs-client-20261230`; host run [#52785413220](https://github.com/alexalxandrov/HIOS/actions/runs/52785413220) passed 64 API checks, 29 transport-shim checks, strict warnings, ASan/UBSan and CTest 25/25. Draft PR [#123](https://github.com/alexalxandrov/HIOS/pull/123). The transport run uses a host-only seL4 shim and is not kernel IPC qualification.

These successes close the bounded FS-08 acceptance gate only. They do not close FS-09 or FS-10.

## 6. Remaining FS-10 release blockers

The following remain unmet:

1. Independent, line-by-line review and final security sign-off for every FS-08 and FS-09 source, test, build and CI change. The inventories in `AUDIT-COVERAGE.md` are evidence maps only and remain NOT REVIEWED.
2. Refresh the repository-wide file inventory against current main and reconcile all stale/historical audit records, imported components, toolchain and CI inputs. Record reviewer, methods/tools/versions, findings, remediation commits and residual risk.
3. Complete FS-09: live seL4 kernel IPC qualification of per-app endpoint/page grants, dynamic client lifecycle, persistent VFS service, process launcher, File Manager application, accepted package/install/source-build architecture, atomic replace and durable-save crash tests.
4. Produce and boot a complete disposable installed system image with one ext4 root plus FAT32 ESP and auditable source-build/package provenance. Current UEFI artifact is a boot-chain developer image with FAT32 ESP; it is not an installed ext4 system image.
5. Close outstanding project security/lifecycle audit findings, including exhaustive seL4 rollback syscall fault injection and project-wide debug-profile policy.
6. Keep physical Target 001, DMA/IOMMU and interrupt-remapping explicitly unqualified until a separate safe hardware qualification is approved. No physical disk or active Kali NVMe access was used in this work.

**FS-10 remains NOT COMPLETE.** The repository-wide audit status remains OPEN and no file is marked AUDIT COMPLETE. Do not create a production release from these prototype milestones.
