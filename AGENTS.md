# HIOS — mandatory instructions for AI agents and contributors

Read this file and the documents listed in the root README before doing any work. These rules apply to every task, agent, sub-agent, and automated coding tool.

## Project identity

HIOS is an independent, security-first, native bare-metal operating system. The target is a usable desktop OS, not a VM host or a distribution of another OS.

## Hard constraints

1. **Do not introduce virtual machines as an architectural layer.** Do not propose or implement Linux VM, QNX VM, Windows VM, or a VM-based composition model as the normal system design. Emulator use for development/testing is allowed; it is not part of the target OS architecture.
2. **Do not turn HIOS into Genode or import Genode subsystems.** Genode is reference-only: inspect its architecture, source code, interfaces, and techniques to learn. No copied code, linked dependencies, wholesale subsystem adoption, or Genode-derived base unless the owner explicitly revises this rule.
3. **Use the accepted kernel decision.** Standalone upstream seL4 is the owner-approved HIOS kernel foundation (ADR-0001 ACCEPTED, 2026-12-20). Do not silently replace it or treat L4Re/Fiasco as an equal primary candidate. L4Re remains a conditional fallback/reference only if evidence shows a mandatory requirement is blocked. The exact seL4 configuration, SMP, IOMMU, boot chain and hardware still require qualification.
4. **Do not import code just because it is open source.** Check the exact repository, version, file-level license, copyright notices, provenance, dependencies, security history, architecture assumptions, and maintenance status.
5. **ReactOS is a candidate donor, not a blanket permission.** Review files and licensing individually. Keep any future NT/Win32 compatibility work outside the trusted core unless explicitly approved.
6. **QNX is primarily an architectural reference unless a specific component is demonstrably available under terms permitting the intended use.** Never copy proprietary QNX code or assets.
7. **Never claim formal verification for the complete HIOS system because seL4 is verified.** Verification properties apply only to the exact verified kernel/configuration and assumptions, not automatically to drivers, boot chain, services, hardware, or the desktop.
8. **Do not claim that scanning proves a file safe.** Use quarantine, provenance, signatures, execution control, isolation, and integrity enforcement as separate mechanisms.
9. **Never weaken security to make a demo work without documenting the trade-off and obtaining owner approval.**
10. **No destructive host operations.** Do not repartition disks, flash firmware, change Secure Boot keys, install bootloaders, overwrite EFI entries, alter kernel parameters, or run privileged hardware changes without explicit user approval.
11. **Do not install packages or modify the owner's Kali machine.** Provide commands first; the owner executes them. Inventory collection must remain read-only apart from writing its report file.
12. **Do not invent hardware facts.** Use the checked-in inventory or request fresh command output. Mark unknown fields as unknown.
13. **Do not introduce Docker into HIOS development or architecture.** Build/test environments must use a native, reproducible non-Docker toolchain. QEMU may be used only as a disposable emulator for development tests; it is not part of HIOS's runtime architecture.

## Required workflow

Before editing:
- Read [docs/STATUS.md](docs/STATUS.md) first. Treat it as a dated handoff snapshot and re-check live GitHub Actions before changing workflows or reporting run results.
- For bootstrap/initial-task work, read [the pinned seL4 17.0.0 BootInfo audit](docs/research/SEL4-17.0.0-BOOTINFO-AUDIT.md) and the [bootstrap prototype plan](docs/research/HIOS-BOOTSTRAP-PROTOTYPE-PLAN.md).
- Inspect active Actions runs before editing `.github/workflows/sel4-17.0.0-x64-crefine.yml` or `tools/verify-sel4-source-lock.sh`; both paths trigger the expensive proof workflow, whose concurrency group can cancel an active run.
- read the relevant project documents, including docs/PLATFORM_TARGET_001.md before hardware-specific work and docs/adr/README.md before architecture changes;
- inspect the current repository state and git history;
- identify the exact task, affected components, interfaces, and threat impact;
- state assumptions and unresolved questions in the task notes.

During implementation:
- keep changes small and reviewable;
- do not make unrelated refactors;
- use explicit error handling;
- preserve least privilege;
- document every imported source and license;
- add tests for both expected behaviour and failure cases;
- keep privileged code and parsers as small as practical.

Before finishing:
- run relevant tests/builds where possible;
- report exact commands and results;
- distinguish tested, untested, simulated, and assumed behaviour;
- update docs and ADRs;
- list security implications and remaining risks;
- never claim hardware validation unless it was actually performed on the target machine.

## Current engineering handoff — 2026-12-23

`docs/STATUS.md` is the operational source of truth for the current branch/merge state, validated prototypes, active Actions runs and next-task handoff. Re-check the live `main` HEAD and GitHub Actions before every implementation or status claim.

The current main branch includes:
- Standalone seL4 17.0.0 as the accepted kernel foundation (ADR-0001), using the current classic X64 single-core bootstrap profile. Do not transfer proof claims to SMP, IOMMU-enabled, MCS or other configurations.
- A HIOS-owned initial root task, BootInfo validation, embedded child ELF validation, Untyped retype experiments, child CSpace/VSpace/ASID setup, and separate service address spaces for the current bounded prototype.
- Two-service typed IPC, bounded shared-memory checks, client fault/revocation/restart-generation experiments, asynchronous Notification delivery and a shared-endpoint event-stream experiment.
- A separate resident supervisor TCB with its own CSpace, VSpace and ASID. Its child-side experiment holds only request/reply Endpoint capabilities; the bootstrap remains the creator/guardian. The bounded metadata ledger tracks only the two fixed test services and has no lifecycle-action, allocator, device, IRQ or DMA authority. It is not a production service manager or final ABI.
- A UEFI/GRUB2/Multiboot2 removable-media image path, GOP diagnostics and a distinct HIOS_PC_BOOTED banner. PR #33 scaled the 80×16 diagnostics panel to 12×16-pixel character cells; the mapping is bounded to one 2-MiB page-table span and UEFI/OVMF checks exact pixel readback.

PR #32 integrated the cumulative bootstrap/supervisor work into main. PR #33 merged the 2× GOP diagnostic display change as commit `9a407b1bb6814aca4ee93a4c5942f22e1b65f47b`. The exact PR-head QEMU and UEFI/OVMF runs passed; post-merge QEMU run #51436715104 passed. See `docs/STATUS.md` for the current post-merge UEFI run and image-artifact status.

**Physical status:** the owner confirms that the pre-ledger main-branch image booted as expected on Target 001 (HP EliteBook x360 1030 G4), including the enlarged 2× GOP diagnostics panel and `FINAL IDLE LOOP`. The newer main image with the Supervisor state ledger passed 10/10 UEFI/OVMF cold boots but has not yet been physically retested. Treat the earlier result as owner-confirmed physical bootstrap evidence, not full hardware qualification. Exact image-to-boot SHA mapping, serial capture, fresh read-only inventory, repeat physical cold boots and clean recovery to Kali remain outstanding.

**Architecture boundary:** ADR-0002 (Native ABI and IPC) remains PROPOSED. The current prototype wire formats and slot numbers are not a frozen public ABI. Do not extend the bounded metadata ledger into a production service manager, add lifecycle-action/allocator authority, or delegate device/IRQ/DMA capabilities without a separately reviewed design, threat analysis, tests and explicit owner approval. Only the project owner may accept a major architecture decision.

**Physical-operation boundary:** never write an external USB, repartition media, change firmware/UEFI variables, modify Secure Boot keys, touch the internal NVMe or modify Kali without the user's explicit approval for the exact operation and device. QEMU/OVMF is permitted only as a disposable development/test environment, never as HIOS's target runtime architecture.

## Required component record

Every external code component must have a record under `docs/components/` containing:
- component name and purpose;
- upstream URL and exact revision;
- source files or subdirectory imported;
- license/SPDX identifier and notices;
- local modifications;
- dependencies and ABI assumptions;
- required privileges and hardware access;
- attack surface and known limitations;
- tests and validation status;
- update/patch tracking plan.

## Architecture decision records

Put approved decisions in `docs/adr/NNNN-short-title.md`. Each ADR must include:
- status: proposed / accepted / rejected / superseded;
- context and requirements;
- options considered;
- decision and rationale;
- security consequences;
- licensing consequences;
- migration/reversal plan.

Only the project owner can mark a major architectural decision accepted.

## Communication

Be precise. Do not disguise a prototype as production code. Do not say a component is secure merely because it is written in Rust, uses a microkernel, has a signature, or passes a scanner. Explain the actual enforcement boundary.
