# Security assurance and compile-at-installation policy

Status: OWNER-DIRECTED PROJECT POLICY (2026-12-24).

This document defines two mandatory HIOS-wide requirements:
1. security review covers every line and every component, including code already present in the repository;
2. every program and component is compiled during installation, with maximum debug/diagnostic information enabled.

The universal donor and direct-copying rules are defined in [DONOR_POLICY.md](DONOR_POLICY.md).

## 1. Security is the primary acceptance criterion

No component is exempt because it is old, upstream, widely deployed, written in a memory-safe language, generated, previously tested, or already merged into main. Scope includes:
- boot chain, kernel configuration and initial task;
- system manager, supervisors, IPC, capabilities and resource accounting;
- drivers, firmware loaders, device services and hardware adapters;
- storage, filesystems, network stack, graphics, input and audio;
- libraries, runtimes, compatibility layers, applications and utilities;
- package manager, installer, update/rollback system and build tooling;
- scripts, generators, CI workflows, test harnesses and dependency manifests.

Security review is continuous and revision-based. A code change, dependency update, compiler/toolchain change, build-flag change, configuration change, or newly discovered vulnerability reopens the affected review.

## 2. Required review and evidence

For each component, maintain a security record with:
- threat model, assets, trust boundaries and attacker-controlled inputs;
- line/file review coverage and reviewer/revision;
- static-analysis and compiler-diagnostic results;
- tests, property checks, fuzz targets and sanitizer results where applicable;
- dependency/SBOM and known-vulnerability status;
- findings with severity, affected revisions, fixes/patches and regression tests;
- residual risks, unsupported configurations and explicit release blockers.

Review at minimum memory safety, integer arithmetic, concurrency, parser robustness, IPC/capability validation, privilege transitions, resource exhaustion, DMA/IOMMU/IRQ/MMIO, cryptography, update integrity, installer/build injection and supply-chain risks.

Use multiple complementary techniques. No single scanner, test suite, formal proof, donor reputation or language feature proves the complete system secure. Clearly distinguish reviewed, tested, formally verified, hardware-qualified and unknown.

Every confirmed issue receives a tracked remediation: fix, upstream patch, HIOS patch, privilege reduction, isolation, or explicit owner-approved risk acceptance. Critical unresolved vulnerabilities block release. Patches must retain upstream provenance and be covered by regression tests.

## 3. Compile every component during installation

The required installation model is source-build-at-installation:
- every application and program is compiled during installation;
- every system component is compiled during installation too, including services, libraries, drivers, runtimes and utilities;
- the installer/package system must not silently substitute a prebuilt binary as the normal path;
- source, compiler, linker, build scripts, dependencies, configuration and output identities are recorded;
- builds run in isolated, resource-limited environments with explicit dependency declarations;
- build failures stop installation rather than silently falling back to an unreviewed binary.

This is a project-wide requirement, not merely an optional developer mode or a rule for third-party applications.

## 4. Maximum debug and diagnostics

All installation builds enable the maximum practical debug/diagnostic information:
- full debug symbols and source-level line information;
- compiler warnings at the strictest practical level, with warnings treated as errors where feasible;
- runtime assertions, invariant checks and diagnostic instrumentation;
- stack traces, symbol tables and crash-diagnostic metadata;
- sanitizer/instrumentation builds where supported and meaningful;
- retained build logs, exact compiler/linker versions, flags and build manifests.

Do not strip debug information from the installed system by default. Do not disable assertions or diagnostics merely for performance without an explicit, reviewed owner decision. If a component or target cannot support a particular diagnostic option, record the reason and the substitute evidence.

Security hardening flags and mitigations must also be enabled where supported. Maximum debug information does not mean disabling stack protection, control-flow protections, RELRO, PIE/ASLR, NX/W^X, bounds checks, or other hardening. Debuggability and hardening should be combined.

## 5. Important engineering consequence

Compiling all components at installation is not itself a security guarantee. The compiler, linker, build scripts, source inputs, dependencies, build environment and installer become part of the trusted supply chain and must be secured and audited. Build isolation, reproducible manifests, provenance, signature verification of source/metadata, and controlled toolchain updates are required design topics.

The project must resolve the operational tension between maximum debug information and release hardening through explicit build profiles without violating the core requirement: installed components are compiled at installation and retain maximum practical diagnostics. Any profile distinction must be documented, and no profile may silently turn source-build-at-installation off.

## 6. Current implementation status

This policy records the intended HIOS requirements. It does not claim that the current installer already compiles all components, that every existing line has been audited, or that all security findings have been fixed. Those are implementation and qualification tasks to be tracked in the roadmap and component security records.
