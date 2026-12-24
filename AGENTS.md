# HIOS — mandatory instructions for AI agents and contributors

Read this file and the documents listed in the root README before doing any work. These rules apply to every task, agent, sub-agent, and automated coding tool.

## Project identity

HIOS is an independent, security-first, native bare-metal operating system. The target is a usable desktop OS, not a VM host or a distribution of another OS.

## Hard constraints

1. **Native HIOS architecture.** Do not introduce virtual machines as the normal system-composition layer. Emulators are allowed for development and testing only.
2. **Universal donor eligibility.** Every operating system is a full candidate source: Windows/NT, macOS/Darwin, Linux, BSDs, Android/AOSP, seL4 ecosystem, Genode, QNX, Redox, HelenOS, Fuchsia, Haiku, Solaris/illumos, MINIX, embedded/RTOS and others. No OS is categorically reference-only. Direct copying and adaptation are allowed at any scale—from individual lines to complete components and practical workarounds—subject to the mandatory legal, provenance, dependency, security and integration reviews in [the universal policy](docs/UNIVERSAL-DONOR-SECURITY-AND-BUILD-POLICY.md).
3. **Windows and macOS are full donors.** Do not restrict Windows/ReactOS to compatibility research or macOS/Darwin to long-term API compatibility. Their actual source code and components may be evaluated and reused where lawfully available and technically suitable.
4. **No automatic proprietary-code rights.** Owner authorization to reuse code does not override copyright or license terms. Verify exact file-level rights, provenance and notices. Do not copy proprietary source unless lawfully obtained and licensed for the intended modification and distribution.
5. **Accepted kernel foundation.** Standalone upstream seL4 remains the owner-approved kernel foundation (ADR-0001 ACCEPTED). Donor eligibility does not silently replace it. Reopen it only through owner-directed ADR change.
6. **Security is the overriding gate.** Audit all code, not only new imports. Existing HIOS code is included. Every line, dependency, recipe, configuration and component is in scope for vulnerability review, fixes and patches. Track unresolved findings; critical findings block release. Never claim a scanner or test suite proves safety.
7. **Compile everything during installation.** Every installed program and component—including system components, services, drivers, libraries, runtimes and applications—is intended to be compiled from source by the installer. No opaque prebuilt package may silently bypass this rule. Secure the unavoidable bootstrap compiler/toolchain as a staged trust anchor.
8. **Maximum-debug builds by default.** Preserve full debug symbols, assertions and diagnostics; enable the strongest compatible warnings, hardening, sanitizers and instrumentation for each target. Do not disable security mitigations to obtain more convenient debugging. Document target-incompatible instrumentation.
9. **No unsupported security claims.** seL4 verification does not automatically verify drivers, boot chain, HIOS services, hardware or desktop. Scanning does not prove a file safe.
10. **Never weaken security for a demo** without documenting the trade-off and obtaining owner approval.
11. **No destructive host operations.** Do not repartition disks, flash firmware, change Secure Boot keys, install bootloaders, overwrite EFI entries, alter kernel parameters, or run privileged hardware changes without explicit user approval.
12. **Do not install packages or modify the owner's Kali machine.** Provide commands first; the owner executes them. Inventory collection must remain read-only apart from writing its report file.
13. **Do not invent hardware facts.** Use checked-in inventory or request fresh command output. Mark unknown fields as unknown.
14. **No Docker.** HIOS development/build/test environments use a native, reproducible non-Docker toolchain. QEMU may be used only as a disposable emulator for development tests.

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
