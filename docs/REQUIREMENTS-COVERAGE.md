# HIOS requirements coverage matrix

Snapshot: `main` at `7d6edf11b903fc5a682065bba693afb9c9e9397c` (2026-12-24). This document distinguishes project requirements from implemented and validated functionality. A requirement being documented does not mean it is implemented.

Status meanings:
- **DOCUMENTED** — present in controlling project documentation or an accepted ADR.
- **PROTOTYPE** — a limited implementation exists; the stated scope is not production qualification.
- **PARTIAL** — some supporting infrastructure exists, but the requirement is not met end-to-end.
- **NOT IMPLEMENTED** — no implementation is present in the current `main` snapshot.
- **UNQUALIFIED** — the relevant physical, security or formal validation has not been completed.

| Requirement | Current status on main | Evidence / limitation |
|---|---|---|
| Native bare-metal x86_64 OS | PROTOTYPE | seL4 bootstrap, GRUB2/UEFI and disposable QEMU/OVMF paths exist. This is not a usable general-purpose OS. |
| Standalone upstream seL4 kernel foundation | DOCUMENTED / PARTIAL | ADR-0001 is accepted and seL4 17.0.0 source identities are recorded. The lock explicitly says the local source checkout has not yet been created or built; release-signature authentication and full target qualification remain open. |
| Minimal trusted computing base | PROTOTYPE | Root task and endpoint-only resident Supervisor prototype exist. The final service manager and full authority model are not implemented. |
| Capability-oriented authority and least privilege | PROTOTYPE | CSpace separation, attenuated endpoint capabilities, separate child VSpaces/ASIDs and bounded resource accounting are exercised in emulation. This is not a complete system authority policy. |
| Isolated native services and restart lifecycle | PROTOTYPE | Two service contexts and client restart/recovery paths exist in the current prototype. PR #47 proposes service VSpace rollback integration but is not merged into this snapshot. |
| Native ABI and stable IPC contracts | PARTIAL | Supervisor/service protocol prototypes exist; ADR-0002 remains PROPOSED and no public/stable HIOS ABI is frozen. |
| File-ingestion controls for USB, network, archives, documents and executables | NOT IMPLEMENTED | Requirement is in the project charter; no end-to-end ingestion/quarantine service exists. |
| Execution control independent of malware scanning | NOT IMPLEMENTED | Policy and execution enforcement service are not implemented. |
| Immutable/cryptographically protected system components and verified updates | NOT IMPLEMENTED | Current UEFI image is an unsigned developer image. Secure Boot, signed update manifests, anti-rollback and recovery policy are not qualified. |
| Tamper-evident audit logs | NOT IMPLEMENTED | Serial/debug output exists; authenticated, tamper-evident persistent logging does not. |
| Source-based package/build system with isolated builds and provenance | PARTIAL | Source revisions and UEFI image provenance are recorded. There is no complete HIOS package manager, recipe system or installed-software build sandbox. |
| Compiler/toolchain bootstrap from source | NOT IMPLEMENTED | The project requires a source-built compiler bootstrap; no complete compiler/toolchain bootstrap process is implemented. |
| Provenance and license tracking for each donor component | PARTIAL | The universal policy defines mandatory component records and exact license/provenance obligations. The donor component inventory is not yet complete. |
| IRQ and interrupt authority isolation | NOT IMPLEMENTED / UNQUALIFIED | IRQ ownership and device interrupt isolation remain research/ADR work; no qualified production driver/IRQ delegation model exists. |
| Failure recovery and rollback across all system services | PARTIAL | Prototype child/service lifecycle and rollback mechanisms exist, but syscall-level failure injection, supervisor containment and system-wide recovery are incomplete. |
| Formal verification of the HIOS system | NOT IMPLEMENTED | Upstream seL4 proof artifacts cover only a defined kernel configuration/scope; no proof of the HIOS kernel modifications, boot chain, services or whole OS is claimed. |
| Compile every installed program and component from authenticated pinned source during installation | NOT IMPLEMENTED | Explicit project requirement; no installer/package transaction system implements it. |
| Maximum-practical-debug default | PARTIAL / PR #52 PENDING | Draft PR #52 changes the freestanding child to `-Og -g3`, removes `NDEBUG`, enables frame pointers and disables sibling-call optimization. The linker and both ELF validators now support up to eight RX pages; exact-head CI confirms `.debug_info` and `.debug_frame`. The built RX segment is 0x1b3e bytes and occupies two 4-KiB pages. Stack protection and runtime unwind tables remain explicit freestanding exceptions pending a trusted canary seed and unwinder. The change is not yet on `main`. See HIOS-AUDIT-CONFIG-001. |
| Custom GUI and desktop | NOT IMPLEMENTED | GOP framebuffer debug surface and banner are bring-up diagnostics, not a GUI, compositor or desktop. |
| Usable daily-driver operating system | NOT IMPLEMENTED | The repository is still in bootstrap/foundation qualification; it is not a usable daily-driver OS. |
| Device/driver model and production drivers | NOT IMPLEMENTED | ADRs and research exist; no qualified storage, network, USB, audio, GPU or general device-driver stack exists. |
| DMA/IOMMU isolation | UNQUALIFIED | The selected seL4 profile has IOMMU disabled; target VT-d and interrupt-remapping limitations are documented. No DMA-capable device may be delegated to an untrusted driver. |
| SMP | UNQUALIFIED | Initial qualification is single-core. Multicore behaviour and its assurance scope are not qualified. |
| Secure/measured boot | NOT IMPLEMENTED / UNQUALIFIED | OVMF tests use an unsigned developer GRUB image; Secure Boot, measured boot and TPM policy are not validated. |
| Target 001 physical hardware boot | UNQUALIFIED | Emulator results do not qualify the HP EliteBook x360 1030 G4. No physical boot/recovery evidence is accepted by this snapshot. |
| Universal donor policy (Windows, macOS, Linux, BSD and other OSes) | DOCUMENTED | Any OS is eligible as a donor; direct copying/adaptation is allowed where exact legal rights permit. Per-component provenance, licensing and security review remain mandatory. |
| Project-wide line-by-line security review | NOT COMPLETE | The audit ledger is open; no file has final security sign-off. |
| Non-Docker native development/build path | DOCUMENTED / PROTOTYPE | The project explicitly requires native non-Docker workflows; current bootstrap CI uses native hosted runners. This does not establish a complete reproducible developer toolchain. |
| No firmware/EFI/host changes without owner approval | DOCUMENTED | Project charter requires explicit approval before firmware, EFI variables, bootloader, partition or host configuration changes. |

## Current decision gates

1. Do not treat QEMU/OVMF success as physical hardware qualification, Secure Boot qualification, IOMMU/DMA qualification or proof of the whole HIOS system.
2. Do not claim the install-time source-build requirement is implemented until a package/installer architecture, isolated build execution, provenance and audit gates exist.
3. Do not close a security finding solely because a normal boot or happy-path CI run passes. Failure injection must exercise the real operation and cleanup path.
4. Keep service lifecycle rollback, supervisor startup/containment, build-profile policy, source authentication, workflow supply-chain pinning and full line coverage open until evidence is recorded.
5. Do not merge or release from this matrix. It is a coverage record, not an owner approval or security sign-off.
