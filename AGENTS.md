# HIOS — mandatory instructions for AI agents and contributors

Read this file and the documents listed in the root README before doing any work. These rules apply to every task, agent, sub-agent, and automated coding tool.

## Project identity

HIOS is an independent, security-first, native bare-metal operating system. The target is a usable desktop OS, not a VM host or a distribution of another OS.

## Hard constraints

1. **Do not introduce virtual machines as an architectural layer.** Do not propose or implement Linux VM, QNX VM, Windows VM, or a VM-based composition model as the normal system design. Emulator use for development/testing is allowed; it is not part of the target OS architecture.
2. **Universal donor policy applies.** Any OS project, including Genode, Windows/NT/ReactOS, macOS/Darwin/XNU, Linux, BSD, QNX-related open-source components, and microkernel systems, may be considered for direct code copying, substantial ports, complete components, architecture, and workarounds. No donor family is categorically reference-only. Exact source, license, provenance, dependency, security and integration review is mandatory. HIOS must not become a fork or lose its accepted kernel/system identity merely by importing a component.
3. **Use the accepted kernel decision.** Standalone upstream seL4 is the owner-approved HIOS kernel foundation (ADR-0001 ACCEPTED, 2026-12-20). Do not silently replace it or treat L4Re/Fiasco as an equal primary candidate. L4Re remains a conditional fallback/reference only if evidence shows a mandatory requirement is blocked. The exact seL4 configuration, SMP, IOMMU, boot chain and hardware still require qualification.
4. **Do not import code without a complete review.** Direct copying, including large code sections and whole components, is permitted when exact license terms allow it. Check exact repository/revision, file-level license, notices, provenance, dependencies, security history, architecture assumptions and maintenance status.
5. **Windows and macOS are full donor families.** Windows/NT/ReactOS and macOS/Darwin/XNU may contribute ideas, code, drivers, services, subsystems and compatibility implementations, including direct copies where licensed. Review each exact component; compatibility layers remain separately isolated where appropriate.
6. **No proprietary or restricted code without rights.** QNX, Apple, Microsoft and any other proprietary code/assets may be reused only where a valid license or other legal permission allows the intended use. Publicly licensed components from any ecosystem remain eligible donors.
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
- document every imported source, exact revision, file scope and license;\n- perform security review of every changed line and affected dependency; existing code is not exempt;
- add tests for both expected behaviour and failure cases;
- keep privileged code and parsers as small as practical.

Before finishing:
- run relevant tests/builds where possible;
- report exact commands and results;
- distinguish tested, untested, simulated, and assumed behaviour;
- update docs and ADRs;
- list security implications, audited scope, findings, patches and remaining risks;
- never claim hardware validation unless it was actually performed on the target machine.

## Current engineering handoff — 2026-12-24

docs/STATUS.md is the operational source of truth. Main commit `b3da87685383efe330c3676acac667c9b7c3c46c` includes PR #36 (advisory Guardian fault intent), PR #37 (preferred 1920×1080×32 GOP with 1280×800 fallback and bounded map), and PR #38 (protocol-v4 four-entry event ring). Post-merge host, QEMU and UEFI/OVMF passed; ten cold boots verified queue semantics and Full HD GOP handoff.

Event queue is intentionally single-writer: bootstrap/Guardian sends typed events to the Supervisor over the existing request Endpoint. PEEK/ACK and backpressure/replay semantics are tested. There is no direct child-to-supervisor asynchronous delivery, timeout/cancellation or persistent audit store yet. Supervisor remains endpoint-only; bootstrap is still the lifecycle executor. ADR-0002 remains PROPOSED.

Next priority: implement an explicit Guardian executor path that consumes queued FAULTED events and validates service identity, generation and exact retained resource handles before lifecycle changes. Follow with per-service resource accounting/quotas (TCB, CSpace slots, frames, Untyped), then timer/IRQ model and native device-manager contracts. Do not delegate TCB, CNode, Untyped, IRQ, MMIO, device or DMA authority to Supervisor.

Current OVMF image is 128 MiB and source-bound to main commit above, SHA-256 `a55322d91a38505e625ee56a16d81b5b93e219f00d03a249f778345a4e617420`. It is unsigned and not Secure Boot qualified. It still needs physical Target 001 validation. Do not write external media, modify internal NVMe/Kali, alter UEFI variables or flash firmware without explicit user authorization for the exact operation.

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
