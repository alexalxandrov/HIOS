> **Owner decision update — 2026-12-31:** The project owner assigned ChatGPT GPT-6 to conduct the available FS-10 technical review. The review is AI-led and owner-directed, **not an independent third-party audit or certification**. The full review scope and line-level evidence requirements remain in force. Its immutable baseline is `b79d382154677981e5ee42853df8c84082500dd1`; the audit branch is `audit/fs10-ai-led-20261231`. See [FS-10 AI-led review protocol](../security/FS10-AI-LED-REVIEW-PROTOCOL-20261231.md). HPM/package/source-build/atomic-install/complete-system-image requirements have been removed from the FS-09 exit gate and moved to planned FS-11; see [FS-11 plan](HIOS-FS-11-PACKAGING-AND-INSTALLATION-PLAN-20261231.md).

---

# FS-10 release qualification — 2026-12-30

**Status: NOT COMPLETE.** The independent audit prompt is ready at [FS10-INDEPENDENT-SECURITY-AUDIT-PROMPT.md](../security/FS10-INDEPENDENT-SECURITY-AUDIT-PROMPT.md). This is a task specification only; no independent audit has been performed or signed off by that prompt yet.

# FS-10 — release audit and qualification checkpoint

- **Status:** NOT COMPLETE — release gate remains open.
- **Date:** 2026-12-30.
- **Scope:** filesystem work through the current FS-09 client/model integration and FS-10 software/release qualification. Physical Target 001 qualification remains separate.
- **Baseline:** `main` at `c7b2a8e017188b5aed3e86e32954755ac067712b` (2026-12-30).
- **Primary audit record:** [security audit coverage ledger](../security/AUDIT-COVERAGE.md).
- **Related:** [filesystem end-to-end roadmap](HIOS-FILESYSTEM-END-TO-END-ROADMAP.md), [FS-08 cache design](HIOS-FS-08-CACHE-DESIGN-20261230.md), [FS-09 mount-layout contract](HIOS-SYSTEM-MOUNT-LAYOUT-FS-09-20261230.md).

## 1. Acceptance status

| FS-10 criterion | Evidence / current position | State |
|---|---|---|
| Review every changed source line and imported component | A fresh current-main/candidate inventory is generated as `REPOSITORY-AUDIT-INVENTORY-20261230.csv` (266 executable/source/build/test/CI candidates, 3,700,520 bytes). The inventory is a coverage map only; all rows remain NOT REVIEWED pending line-level audit and finding disposition. | **BLOCKED** |
| Exact-source strict diagnostics, host tests, ASan/UBSan and parser-fuzz regression | FS-09 RPC client/model source `1152156` passed RPC client 64, transport shim 34, file-manager model 138 and CTest 29/29. PR #127 exact head `0ad2e60` also passed the COW sweep (15 write/7 FLUSH cuts; ext4 writer 896 checks), CTest 29/29, strict diagnostics, ASan/UBSan and parser fuzz. | **PASS for bounded hosted scope** |
| Re-run the durability/fault matrix | FS-07's 19-write/7-FLUSH matrices and FS-08 cache-enabled runtime smoke, mutation/remount and invalidation paths are covered. The complete 19/7 power-loss matrix has not been re-run end-to-end with the cache-enabled seL4 runtime as one exact-source acceptance suite. | **PARTIAL** |
| Exact-source QEMU and UEFI/OVMF | PR #127 exact head `0ad2e60`: QEMU [#52807935393](https://github.com/alexalxandrov/HIOS/actions/runs/52807935393) PASS including boot marker and Supervisor rollback fault injection; UEFI/OVMF [#52807935775](https://github.com/alexalxandrov/HIOS/actions/runs/52807935775) PASS, 10/10 independent cold boots with 588-pixel GOP readback. | **PASS for bounded prototype boot scope** |
| Repeated cold boots with mount/recovery invariants | PR #127 QEMU passed on exact head; UEFI/OVMF completed 10/10 cold boots and GOP readback on exact head. | **PASS for bounded prototype boot scope** |
| Reproducible image manifest | Existing boot workflows generate exact-source provenance for the disposable GPT/FAT32 boot image. There is no complete installed system image containing the primary ext4 root and a package/install manifest. | **PARTIAL** |
| ADR, component, status and roadmap synchronization | ADR-0002 and ADR-0006 were accepted by the owner on 2026-12-30 at the direction level. Detailed Native ABI/IPC, package, sandbox, transaction and compatibility-runtime specifications remain open; downstream docs must stay synchronized. | **PARTIAL / TECHNICAL SPECIFICATIONS OPEN** |
| Physical Target 001 | No independently approved disposable physical target, read-only inventory or physical test authorization is present. The active Kali NVMe and all physical media remain excluded. | **OUT OF SCOPE / NOT QUALIFIED** |
| DMA/IOMMU and interrupt-remapping qualification | Target 001 controller assignment remains blocked by the existing seL4 DMA/IOMMU and MSI/MSI-X interrupt-remapping gates. | **NOT QUALIFIED** |

## 2. Repository-wide audit findings that remain open

The main-branch audit ledger states that no file has final security sign-off and that no file may be labelled AUDIT COMPLETE until exact line coverage, methods/tools/versions, findings, remediation commits, regression evidence and residual risks are recorded.

The following are still explicit blockers:

- The historical 122-file baseline is stale; a fresh 266-candidate CSV inventory now pins candidate paths, blob SHAs and byte sizes against the FS-10 working tree. Full line coverage is still absent.
- Service lifecycle/rollback still lacks exhaustive syscall-level fault injection at every real seL4 retype/map/unmap/delete/suspend/revoke operation.
- The child build now defaults to `HIOS_CHILD_DEBUG_PROFILE=ON` (`-Og -g3`, assertions, frame pointers) and CI requires `.debug_info`/`.debug_frame`. The child still disables stack protector and runtime unwind tables as documented freestanding exceptions; the project-wide policy needs per-component review and an approved canary/unwinder design.
- ADR-0006's package-manager, signed repository and isolated build-sandbox direction is accepted, but the concrete formats/mechanisms and install-time source-build implementation are not complete.
- PRs #48, #50 and #51 are merged. PR #50 pinned most workflows, but four current workflows still used mutable `actions/checkout@v4`; this work pins those remaining references to the already-verified commit. Branch protection and required checks remain a separate owner-governance decision (`main` is currently unprotected).
- Secure Boot, signed updates, physical recovery, DMA/IOMMU, SMP, production device drivers and physical storage are not qualified.
- The FS-09 VFS client and 32-entry UI-independent manager model are merged, but live per-app seL4 capability/session lifecycle, persistent VFS service, native process launcher and graphical file-manager application are not implemented; FS-09 remains incomplete.

These are project/release blockers, not findings that can be fixed by marking filesystem phases complete.

## 3. Filesystem scope and claims

The completed FS-05–FS-07 gates apply only to the explicitly bounded HIOS ext4/JBD2 profile. They do not establish general ext4, POSIX or Linux compatibility, a production-scale root filesystem, physical power-loss safety, physical NVMe support, or formal verification.

FS-08 is COMPLETE for the declared bounded cache/runtime scope on exact source `addbcfd7dd840c91fcce02e59e833fc1df2318f9`, with host, QEMU and OVMF evidence. The full cache-enabled power-loss matrix remains a residual integration test rather than a general ext4/physical-storage claim.

FS-09 remains incomplete: the app-facing RPC client and UI-independent file-manager model are merged/tested; a bounded same-inode COW overwrite path plus SYNC exists and two pre/post-commit recovery cuts are tested. The full COW write/FLUSH matrix passed exact Storage Host Core [#52805374271](https://github.com/alexalxandrov/HIOS/actions/runs/52805374271): 15 writes (9 old/6 new), 7 FLUSHes (4 old/3 new), ext4 writer 896 checks, CTest 29/29, ASan/UBSan and parser fuzz smoke. This proves bounded same-inode file-save recovery only. A native launched app, real per-app seL4 endpoint/page grants, persistent VFS service, GUI, multi-file atomic package staging, accepted HPM architecture and complete installed ext4 system image do not exist.

## 4. Release disposition

**FS-10 exit gate: NOT MET.** Do not create a release or claim production readiness from this checkpoint. Continue to record exact source SHA, image SHA-256, toolchain, test outcomes and residual risks. Physical hardware qualification remains a separate explicit approval gate and is not required to pretend that it has passed.

No physical disk/NVMe, EFI variable, firmware, Secure Boot key, host storage configuration, DMA/IRQ/MMIO/PCI assignment or active Kali NVMe was modified by this work.


## 5. Updated evidence — 2026-12-30

FS-08's bounded runtime gate is now complete on exact source SHA `addbcfd7dd840c91fcce02e59e833fc1df2318f9`:

- Storage Host Core run [#52788356242](https://github.com/alexalxandrov/HIOS/actions/runs/52788356242): PASS, 47 LRU checks + 27 compact-cache checks, ASan/UBSan, CTest 26/26.
- QEMU run [#52790170597](https://github.com/alexalxandrov/HIOS/actions/runs/52790170597): PASS, ten cold boots, cache-hit and byte-identity smoke after mount/remount, mutation matrix and Supervisor fault injection.
- UEFI/GRUB2/OVMF run [#52790170487](https://github.com/alexalxandrov/HIOS/actions/runs/52790170487): PASS, exact-source 128 MiB GPT/FAT32 developer image and ten cold boots. Image SHA-256 `6fdb3410a6234bc06c8601bd29ba9ce7fb8289d817e7bafee9a768e045303969`. This is unsigned; Secure Boot is not qualified.

FS-09 client/model increment is merged in PR [#125](https://github.com/alexalxandrov/HIOS/pull/125). Exact functional source commit `115215635fa77717a0430d123d447337b4ddc72c` passed host Storage Core (RPC client 64, transport shim 34, file-manager model 138 checks; ASan/UBSan; CTest 29/29), Python [#52799126010](https://github.com/alexalxandrov/HIOS/actions/runs/52799126010), and QEMU [#52799117909](https://github.com/alexalxandrov/HIOS/actions/runs/52799117909) 10/10 cold boots plus rollback fault injection. The seL4 transport remains host-shim tested, not kernel IPC qualified. The bounded existing-file save path uses same-inode COW overwrite + JBD2 and SYNC. Exact Storage Host Core [#52805374271](https://github.com/alexalxandrov/HIOS/actions/runs/52805374271) passed exhaustive COW recovery cuts: 15 writes (9 old/6 new), 7 FLUSHes (4 old/3 new), ext4 writer 896 checks, CTest 29/29, ASan/UBSan and parser fuzz smoke. Multi-file package atomicity remains absent.

These successes close the bounded FS-08 acceptance gate only. They do not close FS-09 or FS-10.

## 6. Remaining FS-10 release blockers

The following remain unmet:

1. Independent, line-by-line review and final security sign-off for every FS-08 and FS-09 source, test, build and CI change. The inventories in `AUDIT-COVERAGE.md` are evidence maps only and remain NOT REVIEWED.
2. Refresh the repository-wide file inventory against current main and reconcile all stale/historical audit records, imported components, toolchain and CI inputs. Record reviewer, methods/tools/versions, findings, remediation commits and residual risk.
3. Complete FS-09: live seL4 kernel IPC qualification of per-app endpoint/page grants, dynamic client lifecycle, persistent VFS service, native process launcher, graphical File Manager application, accepted package/install/source-build architecture, and multi-file package staging/atomic install semantics with recovery tests. The bounded same-inode COW write/FLUSH recovery matrix is now accepted on exact PR #127 test source.
4. Produce and boot a complete disposable installed system image with one ext4 root plus FAT32 ESP and auditable source-build/package provenance. Current UEFI artifact is a boot-chain developer image with FAT32 ESP; it is not an installed ext4 system image.
5. Close outstanding project security/lifecycle audit findings, including exhaustive seL4 rollback syscall fault injection and project-wide debug-profile policy.
6. Keep physical Target 001, DMA/IOMMU and interrupt-remapping explicitly unqualified until a separate safe hardware qualification is approved. No physical disk or active Kali NVMe access was used in this work.

**FS-10 remains NOT COMPLETE.** The repository-wide audit status remains OPEN and no file is marked AUDIT COMPLETE. Do not create a production release from these prototype milestones.


## 7. Current-main exact evidence and merged audit remediations — 2026-12-30

Current main after FS-09/documentation merges: `e5bef90923becf0913a6fd59c4393a555c047f6a`.

- FS-08 bounded cache/runtime: host, QEMU 10/10 and UEFI/OVMF 10/10 passed on the exact recorded runtime source; the developer image remains unsigned and has only a FAT32 ESP, not an installed ext4 root.
- FS-09 functional source `115215635fa77717a0430d123d447337b4ddc72c`: Storage Host Core [#52799125995](https://github.com/alexalxandrov/HIOS/actions/runs/52799125995) PASS (64 RPC client, 34 host transport shim, 138 file-manager checks; ASan/UBSan; CTest 29/29), Python [#52799126010](https://github.com/alexalxandrov/HIOS/actions/runs/52799126010) PASS; QEMU [#52799117909](https://github.com/alexalxandrov/HIOS/actions/runs/52799117909) PASS (10/10 cold boots and bounded rollback fault injection). PR #127 later passed exact current-head COW + emulator gates as listed below.
- Security PR #46 (child VSpace), #47 (service lifecycle), #48 (build manifest symlink protection), #50 (Action pinning in most workflows), and #51 (untyped CNode bounds) are merged. Their remediation status is updated in the audit ledger; merge/test evidence is not a substitute for a fresh independent review of every changed line.
- PR #52 is closed as superseded. The current main has a 25-page RX budget, page-level validator agreement and a default debug profile; its old one-to-eight-page branch is 1,834 commits behind and is not merged.
- PR #127 pins the remaining four `actions/checkout` tags. All eight applicable exact-head workflow suites passed on `1d2a7e8`; the global security audit remains open.
- PR #128 (`c7b2a8e`) closes manifest symlink TOCTOU/FIFO input handling with `O_NOFOLLOW|O_NONBLOCK`, descriptor-based `fstat`, pinned output directory operations, and five regression cases. Python 29/29, QEMU 17/17 and OVMF 10/10 passed on exact PR head `4bd4778`.
- The branch governance setting `protected=false` remains an owner-controlled external GitHub setting and is not changed by a source commit.

**Current disposition:** FS-08 COMPLETE for bounded runtime; FS-09 PARTIAL; FS-10 NOT COMPLETE. The audit inventory is refreshed, but no file receives `AUDIT COMPLETE` status from inventory generation or CI results alone.


## 8. PR #127 exact-head acceptance record — 2026-12-30

Exact PR-head `0ad2e6022123b8a12837c28f4ce564ca7fb2117d` validation:
- Storage Host Core [#52807935387](https://github.com/alexalxandrov/HIOS/actions/runs/52807935387): PASS; COW matrix `writes=15 old=9 new=6 flushes=7 old=4 new=3`, ext4 writer 896 checks, CTest 29/29, ASan/UBSan and parser fuzz smoke.
- Graphics Host Core [#52807935373](https://github.com/alexalxandrov/HIOS/actions/runs/52807935373): PASS.
- Input Host Core [#52807935553](https://github.com/alexalxandrov/HIOS/actions/runs/52807935553): PASS.
- Resource Accounting [#52807935493](https://github.com/alexalxandrov/HIOS/actions/runs/52807935493): PASS.
- Python [#52807935367](https://github.com/alexalxandrov/HIOS/actions/runs/52807935367): PASS (29/29).
- seL4 X64 hosted refinement [#52807935292](https://github.com/alexalxandrov/HIOS/actions/runs/52807935292): hosted checks PASS; the separate proof job was SKIPPED by its explicit runner policy.
- Native bootstrap/QEMU [#52807935393](https://github.com/alexalxandrov/HIOS/actions/runs/52807935393): PASS, including boot marker and bounded Supervisor timeout/rollback fault injection.
- UEFI/GRUB2/OVMF [#52807935775](https://github.com/alexalxandrov/HIOS/actions/runs/52807935775): PASS, 10/10 independent cold boots; 588 GOP banner pixels read back per run; PS/2 keyboard/mouse event path and Files preview checked. Evidence artifact [#18265486720](https://github.com/alexalxandrov/HIOS/actions/runs/52807935775/artifacts/18265486720).

This evidence closes the exact bounded host/QEMU/OVMF test scope only. The global audit remains OPEN; all candidate files remain NOT REVIEWED until an independent line-level audit is performed. No physical hardware, Secure Boot, IOMMU/DMA or production installed-system claim is made.


### Updated FS-10 blocker disposition after PR #127

The exhaustive same-inode COW write/FLUSH boundary matrix is no longer a blocker: exact Storage Host Core passed 15 write cuts and 7 FLUSH cuts with old-or-new recovery, ASan/UBSan and CTest 29/29. The remaining FS-09 blocker is system/application integration: live per-app kernel IPC, dynamic VFS sessions, native process lifecycle, graphical manager, multi-file package transaction, source-build installer and complete installed ext4 image. The remaining FS-10 blockers are independent line-level audit/sign-off of all 266 candidates, exhaustive real seL4 syscall rollback fault injection, debug-profile exception review, physical Target 001/IOMMU/interrupt qualification, Secure Boot/release-image qualification, and owner-controlled GitHub branch protection.


## 9. PR #128 — build-manifest TOCTOU remediation — 2026-12-30

Merged commit: `c7b2a8e017188b5aed3e86e32954755ac067712b`.

- Python [#52814888805](https://github.com/alexalxandrov/HIOS/actions/runs/52814888805): PASS, 29/29. Includes symlink swaps at the immediate pre-open boundary, non-regular directory input and FIFO evidence rejected without blocking.
- QEMU [#52814888825](https://github.com/alexalxandrov/HIOS/actions/runs/52814888825): PASS, 17/17 including bootstrap marker and Supervisor timeout/rollback fault injection.
- UEFI/GRUB2/OVMF [#52814888816](https://github.com/alexalxandrov/HIOS/actions/runs/52814888816): PASS, 10/10 cold boots; 588 GOP pixels read back on each boot. Artifact [#18268146554](https://github.com/alexalxandrov/HIOS/actions/runs/52814888816/artifacts/18268146554).
- Storage Host Core [#52813515687](https://github.com/alexalxandrov/HIOS/actions/runs/52813515687): PASS, 25/25 including ASan/UBSan and parser fuzz. C storage sources did not change in PR #128.

This closes the identified build-manifest symlink substitution and FIFO blocking implementation paths. It does not sign the manifest or qualify Secure Boot. The repository-wide audit remains OPEN and the refreshed 266-file inventory remains NOT REVIEWED.
