# HIOS — mandatory instructions for AI agents and contributors

Read this file and the documents listed in the root README before doing any work. These rules apply to every task, agent, sub-agent, and automated coding tool.

## Project identity

HIOS is an independent, security-first, native bare-metal operating system. The target is a usable desktop OS, not a VM host or a distribution of another OS.

## Mandatory desktop fidelity requirement

The desktop product target is **visual and interaction indistinguishability from the corresponding macOS Tahoe 26 Dark experience**. This is a measured replication requirement, not an aesthetic or inspiration reference. Descriptions such as "macOS-inspired", "Apple-like", "Liquid Glass style", "similar-looking" or "polished" do not satisfy it.

Before graphics/UI implementation or review, read [the controlling fidelity specification](docs/research/HIOS-APPLE-LIKE-DESKTOP-EXPERIENCE-TARGET.md). Apply its reference matrix and comparison method. For every changed surface, state and interaction:

- Use a real macOS Tahoe 26 Dark reference with recorded build/device/settings and matching effective resolution, scale and UI state. Do not invent missing reference details.
- Compare geometry, typography, icon scale/alignment, colors, opacity, materials, blur, shadows, animation and interaction behavior. Retain reference captures, HIOS captures, aligned overlays/difference images and pixel/perceptual metrics where applicable.
- Exercise real pointer and keyboard interactions and assert that the intended UI state and visible region actually changed. Do not count screenshot generation or successful workflow completion as proof that the named surface opened.
- Report unmeasured or uninspected states as **NOT MEASURED** / **UNVERIFIED**. Do not call a surface complete based on aesthetics, a mockup, host-only tests or an uninspected screenshot.
- Use only original or properly licensed assets. Do not use private Apple APIs or redistribute proprietary Apple assets without verified rights. Fidelity never overrides HIOS identity, seL4 isolation, least authority or other security requirements.

The owner-directed target is dark-only. A graphics change is accepted for fidelity only when its observable result and behavior are measured against the pinned macOS Tahoe 26 Dark reference, not when it merely looks attractive or "close enough".

## Hard constraints

1. **Do not introduce virtual machines as an architectural layer.** Do not propose or implement Linux VM, QNX VM, Windows VM, or a VM-based composition model as the normal system design. Emulator use for development/testing is allowed; it is not part of the target OS architecture.
2. **Any OS may be a donor.** Windows, macOS/Darwin, Linux, BSD, Genode, QNX (where rights permit), seL4 ecosystem projects and any other OS/software project may supply ideas, code fragments, large code sections or complete components. Direct copying and adaptation are in scope when the exact license and distribution rights permit it. No donor is reference-only solely because of its identity; the owner's universal donor policy supersedes older donor restrictions. Preserve one coherent HIOS architecture and security model.
3. **Use the accepted kernel decision.** Standalone upstream seL4 is the owner-approved HIOS kernel foundation (ADR-0001 ACCEPTED, 2026-12-20). Do not silently replace it or treat L4Re/Fiasco as an equal primary candidate. L4Re remains a conditional fallback/reference only if evidence shows a mandatory requirement is blocked. The exact seL4 configuration, SMP, IOMMU, boot chain and hardware still require qualification.
4. **Do not import code without review.** Direct copying is allowed as a technique, not as a waiver of legal or engineering obligations. Check exact repository/revision, file-level license, copyright notices, provenance, dependencies, security history, architecture assumptions, maintenance and vulnerability status. Record every imported component.
5. **Windows and macOS are full donor ecosystems.** They participate alongside Linux, BSD and all other systems in donor research, code reuse, component porting and compatibility work. Review exact source and licenses per component; do not impose an OS-wide exclusion. Keep imported components within explicitly designed HIOS trust boundaries.
6. **Respect actual rights.** No proprietary or otherwise restricted code may be copied or distributed without permission. Publicly available source is not automatically reusable. Preserve notices and satisfy license obligations.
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

Before security-audit work:
- read [the audit coverage ledger](docs/security/AUDIT-COVERAGE.md); update exact file/line coverage and findings, never infer review completion;
- distinguish initial triage from a completed security audit; record tool versions and residual risks;

Before finishing:
- run relevant tests/builds where possible;
- report exact commands and results;
- distinguish tested, untested, simulated, and assumed behaviour;
- update docs and ADRs;
- list security implications and remaining risks;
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


## Universal donor, security audit and install-time build requirements

Follow [Universal donor, security-audit and source-build policy](docs/UNIVERSAL-DONOR-SECURITY-AND-SOURCE-BUILD-POLICY.md) as the controlling project policy.

- All existing and new HIOS code is in scope for continuous, line-by-line and component-level security review. Prior implementation, tests or successful boots do not exempt code. Findings must be fixed/patches applied or explicitly dispositioned before acceptance at the relevant trust level.
- The long-term installation model compiles **every** program and component, including system components, during installation. The default requested profile is maximum practical debugging: symbols, strict diagnostics, assertions, applicable sanitizers, frame pointers/unwind data and retained logs. Document flags that are incompatible with freestanding or target-specific code rather than silently disabling them.
- These are project requirements, not claims that the complete audit or install-time compiler already exists.


## Owner-approved FS-10 review assignment — 2026-12-31

The project owner assigned ChatGPT GPT-6 to conduct the available FS-10 technical security review because no other reviewer is available. Follow [the AI-led FS-10 review protocol](docs/security/FS10-AI-LED-REVIEW-PROTOCOL-20261231.md) and use its immutable baseline and audit branch.

This is an owner-directed AI-assisted self-review, **not an independent third-party audit**. Never describe it as independent assurance or certification. The assignment does not reduce whole-repository line-level review, provenance, test, finding-disposition or residual-risk requirements. No file may be marked AUDIT COMPLETE without exact immutable coverage and documented disposition. Keep source remediation separate from the immutable audit baseline.

The former [independent-agent prompt](docs/security/FS10-INDEPENDENT-SECURITY-AUDIT-PROMPT.md) is superseded as an assignment request; retain it only as historical context.
