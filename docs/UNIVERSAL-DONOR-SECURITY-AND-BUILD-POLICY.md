# HIOS universal donor, security and installation-build policy

Status: OWNER-DIRECTED PROJECT POLICY (2026-12-24). This policy supersedes narrower donor restrictions in earlier research notes. The accepted standalone seL4 kernel decision remains in force unless the owner changes ADR-0001.

## 1. Mission: select the best of every operating system

HIOS is an independent native operating system. Its goal is to combine the strongest suitable technologies, implementations and practical solutions from operating systems and related projects into one coherent HIOS system.

Every operating system is a full participant in donor research. There is no OS-level exclusion and no default reference-only category. This explicitly includes, without limitation:

- Windows and the NT family: NT architecture, kernel-adjacent and user-mode components, drivers, services, APIs, compatibility code, utilities, algorithms and implementation techniques.
- macOS and Darwin: XNU/Mach, I/O Kit, launch/services architecture, graphics, frameworks, libraries, APIs, drivers and user-space components.
- Linux and Android/AOSP.
- FreeBSD, OpenBSD, NetBSD and other BSD systems.
- seL4 ecosystem, L4Re, Genode, Redox, HelenOS, QNX, Fuchsia, Haiku, Solaris/illumos, MINIX and other operating systems.
- Smaller, discontinued, research, embedded, real-time and specialized systems where their solutions are useful.

The list is intentionally open. Windows and macOS are not limited to compatibility targets or architectural inspiration: they may be considered as sources of actual code and complete components just like other systems.

## 2. Reuse is allowed at every scale

Subject to the mandatory review gates below, HIOS may:
- learn and adapt design ideas, algorithms, protocols and interfaces;
- copy and modify individual lines, functions, files and libraries;
- port large subsystems or complete components;
- reuse drivers, services, frameworks, runtimes, utilities and compatibility layers;
- combine code from multiple donor operating systems in one HIOS component;
- retain, replace or improve practical workarounds ("hacks") when they solve a real problem;
- translate an implementation to another language or execution model;
- use an upstream component substantially intact where its architecture, license and security properties fit.

No preference for rewriting from scratch is imposed merely to make code "original". The preferred solution is the best suitable, maintainable and secure implementation, whether newly written or reused.

"All systems participate" means all are eligible for investigation and lawful reuse; it does not mean every component must be imported, that proprietary source is automatically available, or that incompatible code should be forced into HIOS.

## 3. Legal, provenance and dependency gates remain mandatory

Owner authorization to copy code does not waive copyright, license, patent, export, trademark, attribution or redistribution obligations.

Before importing a component or code fragment:
1. Record the exact upstream project, repository URL, immutable commit/release and source file paths.
2. Preserve copyright headers, SPDX identifiers and required notices.
3. Determine the exact file-level license, linking obligations, patent clauses, source-disclosure requirements and redistribution permissions.
4. For proprietary or source-available code (including Windows, Apple and QNX components), verify lawful access and a license that permits the intended modification, build, use and distribution. Do not assume that public binaries, headers, symbols or documentation grant source-copying rights.
5. Record transitive dependencies, toolchain requirements, donor-kernel assumptions, ABI expectations and firmware/binary blobs separately.
6. Identify required privileges, hardware access and the component's HIOS isolation boundary.
7. Track upstream security advisories, CVEs, patches, maintenance state and local divergence.
8. Create or update a component record under `docs/components/`.
9. Add HIOS-specific tests, negative tests and security evidence.
10. Keep imported material attributable and independently reviewable.

If a license or provenance question is unresolved, quarantine the candidate from distributable builds until resolved. Do not erase notices, disguise copied code, or mix incompatible licenses.

## 4. Security is the overriding acceptance criterion

Security review applies to the entire repository and the entire product, not just new donor code. Existing HIOS code is not grandfathered in.

Every line of source, generated source where applicable, build recipe, configuration, dependency, system component and application component is in scope. Review is continuous and repeated when code, compiler, flags, dependencies, configuration, interfaces or threat assumptions change.

The review program must combine, as applicable:
- manual source review and threat modeling;
- static analysis, compiler diagnostics and linting;
- memory/undefined-behaviour/concurrency sanitizers on supported host and target builds;
- fuzzing and property-based testing of parsers, protocols and untrusted-input boundaries;
- unit, integration, regression, negative and fault-injection tests;
- dependency and known-vulnerability scanning;
- license/provenance and supply-chain review;
- privilege, capability, IPC, DMA, MMIO, interrupt and lifecycle analysis;
- reproducible-build and artifact-integrity checks;
- independent adversarial review for high-risk components.

Every discovered vulnerability or security defect must receive a tracked disposition: fix, patch, remove, disable, isolate, or explicitly document as unresolved with affected versions, exploitability, compensating controls and owner-approved risk acceptance. Critical issues block release. A scanner's clean result is not proof of safety. Passing tests is not proof of absence of vulnerabilities.

Security review and fixes must include already implemented HIOS code. Establish a repository-wide audit baseline and progressively re-audit components; do not claim that every line has been audited until evidence demonstrates it.

## 5. Installation-time compilation: source-built system

The intended installation model is source-build-first and compile-at-installation:

- Every installed program and component is built by a compiler as part of installation, including the kernel-side and user-space system components, services, drivers, libraries, runtimes, utilities and ordinary applications.
- The normal installation path must not install opaque precompiled application or system binaries as substitutes for compiling their source.
- Package metadata resolves source, exact revisions, dependencies, build recipes, licenses, patches and test requirements.
- Builds run in isolated, resource-limited environments with least privilege and controlled network access.
- The installer records source identities, compiler/toolchain identity, flags, environment, patches, test results and output hashes.
- Installation fails closed when source, signature/provenance, license, dependency, security gate or build validation requirements fail.
- Reproducibility is tested where feasible; outputs are integrity-protected and attributable to their source inputs.
- Prebuilt caches may be used only as verified acceleration inputs if the installation process still validates them against the exact source/toolchain/build recipe and can rebuild them. They must not silently bypass the source-build policy.

A compiler and minimal build environment must exist before the full system can be compiled. The bootstrap toolchain is therefore a separately secured trust anchor: pin and authenticate its source and build inputs, minimize it, document any unavoidable stage-0 binary, and work toward a verifiable staged bootstrap. This technical bootstrap requirement must not become a general exception for prebuilt system packages.

## 6. Maximum-debug build policy

All installation-time builds use HIOS's maximum-debug profile by default and retain useful diagnostics in installed artifacts. The profile should enable, as supported by each compiler/target:
- full debug symbols and source-level debug information (for example, `-g3`);
- assertions, invariant checks and checked interfaces;
- the strongest compatible compiler warnings, treating relevant warnings as errors;
- stack protection, control-flow protections and hardening options;
- address, undefined-behaviour, integer, memory and thread sanitizers where the target/runtime supports them;
- coverage, fuzzing hooks and diagnostic tracing in test builds;
- deterministic build metadata and symbol/source maps.

Bare-metal, kernel and privileged components cannot blindly use host-only sanitizers or instrumentation that changes correctness, ABI, timing, memory layout or interrupt behavior. Each unsupported instrumentation must be recorded with a technical reason and replaced by the strongest applicable checks. Debuggability must never disable security mitigations. Do not equate "maximum debug" with turning off ASLR, stack protections, W^X, privilege separation or other security controls.

If a later release profile needs different optimization or diagnostic trade-offs, document it and obtain owner approval; do not silently downgrade the default maximum-debug policy.

## 7. Integration rules

- HIOS owns its system architecture, security policy, authority model, package/build policy and final integration.
- The accepted standalone seL4 kernel foundation remains unchanged by this donor policy; donor eligibility does not silently replace ADR-0001.
- Donor code must be adapted to explicit HIOS interfaces and least-privilege capability boundaries. Avoid importing a donor OS's entire ambient authority model accidentally.
- A complete subsystem may be reused where technically and legally suitable, but its transitive dependencies and attack surface must be assessed as a whole.
- Compatibility layers are eligible for code reuse too, but must not bypass HIOS security controls.
- Workarounds are allowed, but must have an owner, rationale, tests, risk record and removal/replacement condition where appropriate.
- No VM-based composition is introduced merely to host donor operating systems. Emulators remain development/test tools, not the target architecture.
- Do not weaken security to obtain superficial compatibility or a demo.

## 8. Required component record

Create `docs/components/<component>.md` for every imported component, including:
- name, purpose, donor OS/project and status;
- upstream URL, immutable revision and exact imported paths;
- file-level SPDX/license notices and legal review;
- local patches and modifications;
- dependencies, toolchain, ABI and donor-kernel assumptions;
- capabilities, privileges, MMIO, IRQ, DMA, firmware and data access;
- threat analysis, attack surface and known vulnerabilities;
- security-review methods, tests, results and unresolved findings;
- upstream monitoring, patch tracking and update plan;
- installation-time build recipe and maximum-debug profile support.

## 9. Status and truthfulness

Research, eligibility, approval, import, audit and validation are separate states. A donor being eligible does not mean its code has been imported. A patch being written does not mean a vulnerability is fixed until tests and review support that conclusion. A build succeeding does not mean the component is secure. Documentation must distinguish proposed, selected, imported, audited, tested and hardware-validated states.
