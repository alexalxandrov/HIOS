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

## Current engineering handoff — 2026-12-20

`docs/STATUS.md` is the operational source of truth for the current branch/merge state, validated prototypes, active CI runs and next-task handoff. Read it before relying on any older summary in a research report or issue. Re-check live GitHub Actions and the current `main` HEAD before making claims or changing workflows.

The current bootstrap evidence is deliberately staged:

- Prototype 0: HIOS initial root task obtains BootInfo and reports bounded metadata under disposable QEMU.
- Prototype 1: one 16-byte Endpoint is retyped from a non-device Untyped capability under disposable QEMU.
- Prototype 2: one child TCB and a 16-slot child CSpace are created; one Endpoint capability is minted with `seL4_CanWrite`; child-to-parent zero-word IPC succeeds; child caps/objects are cleaned up and source Untypeds are revoked. The experiment has nine successful feature-branch native-build/disposable-QEMU runs and was merged into `main` by PR #10, squash commit `62dcf5f431c75de27c3bfcf81f4c10c134728d89`. Post-merge main QEMU run #66 also passed on the merge commit; evidence is recorded in `docs/research/CHILD-TCB-CSPACE-ISOLATION-PLAN.md`.

**Prototype 2 is CSpace-separation evidence only.** Parent and child share the initial VSpace and IPC-buffer mapping. It is not memory isolation, a sandbox, an independently address-spaced service, a process manager, a stable IPC ABI, or a production service. `DebugCapIdentify` checks cap type, not rights bits; send-only rights are supplied by the exact `seL4_CNode_Mint(..., seL4_CanWrite, ...)` call. A separate negative receive-rights syscall test is still absent. The TCB-specific insufficient-memory negative is not covered by this BootInfo profile; the equivalent CNode insufficient-memory case is covered.

Do not turn these prototypes into a persistent allocator, public ABI, service manager, independent VSpace, driver or device-authority path without a separate design, threat review, tests and owner approval. ADR-0002 remains PROPOSED. The next architecture gate is a separately reviewed VSpace/ASID and memory-mapping design; passing the shared-VSpace prototype does not authorize its implementation.

The selected baseline remains standalone seL4 17.0.0, classic non-MCS X64, single-core, `KernelFastpath=OFF`, `KernelIOMMU=OFF`, and `KernelMaxNumNodes=1` for the current bootstrap experiment. Do not transfer proof claims to other configurations. Target 001, SMP, VT-d/IOMMU, MSI/MSI-X interrupt remapping, UEFI boot, drivers and physical hardware remain unqualified. Never claim a physical boot or full-HIOS verification from QEMU results.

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
