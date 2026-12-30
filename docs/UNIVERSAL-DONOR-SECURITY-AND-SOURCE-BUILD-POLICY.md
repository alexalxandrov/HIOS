# Universal donor, security-audit and install-time source-build policy

Status: **OWNER-DIRECTED PROJECT POLICY — 2026-12-24**. This document records the project owner's explicit direction. It does not claim that the mechanisms described here are already implemented.

## 1. Mission: combine the best of operating systems

HIOS may study, select, adapt, port, combine and — where legally permitted — directly copy source code from **any operating system or software project** when it materially improves HIOS. There is no donor whitelist and no blanket reference-only classification imposed by an earlier policy.

Eligible sources include, without limitation:
- Microsoft Windows and the Windows/NT ecosystem, including compatible open-source implementations and legally available source components;
- Apple macOS, Darwin, XNU and related open-source components;
- Linux and its ecosystem;
- FreeBSD, OpenBSD, NetBSD and other BSD systems;
- seL4, L4Re, Genode, QNX documentation/components where licensing permits, HelenOS, Redox, Fuchsia, Android/AOSP, and other operating systems;
- standalone libraries, drivers, runtimes, utilities, compilers, build systems and security tools.

The goal is to use the best suitable implementations and techniques from across these systems, not to imitate one OS or mechanically concatenate incompatible subsystems. HIOS retains one coherent native architecture, authority model, interfaces, desktop experience and security policy. The accepted standalone upstream seL4 kernel decision remains in force unless the owner changes ADR-0001.

### Reuse spectrum

All of the following are in scope, subject to the gates below:
1. Learn and adapt an idea, algorithm or design.
2. Reimplement an interface or behaviour.
3. Port a small function or source fragment.
4. Copy and adapt substantial source files or directories.
5. Integrate a complete component or subsystem.
6. Retain a compatibility shim, workaround or temporary technical "hack" where necessary.

Direct copying is explicitly permitted as a project approach; it is not automatically legally permitted for every source. Preserve copyright notices and comply with the exact applicable license, attribution, source-offer, patent, trademark and distribution obligations. Proprietary or unavailable source must not be obtained or reused without explicit rights. Do not misrepresent clean-room work, provenance or license compatibility.

## 2. Donor selection and import gates

Do not reject a donor merely because it is Windows, macOS, Linux, BSD or another OS. Evaluate the actual component against:
- functional quality and maturity;
- security history, maintainership and patch cadence;
- source provenance, immutable revision and file-level licensing;
- dependency closure and hidden assumptions about donor kernel, runtime, ABI, memory model, privilege, device model and build system;
- porting cost and maintainability;
- attack surface, authority required and isolation feasibility;
- test coverage, fuzzability and ability to reproduce builds.

For every imported or substantially adapted component, maintain `docs/components/<component>.md` with upstream URL, immutable revision, exact files, notices/SPDX identifiers, license analysis, local patch set, dependency inventory, HIOS adapter/ABI, privilege and hardware access, security findings, tests, known limitations and update/vulnerability tracking.

A temporary workaround is allowed only when its scope, rationale, security consequences, owner, removal/replacement condition and tests are documented. A workaround must not silently weaken a security boundary.

## 3. Security is the overriding acceptance criterion

Security review applies to **all HIOS code and components**, not only new donor imports. Existing code, generated code, build scripts, test harnesses, boot components, firmware interfaces, package recipes, system services, applications, and third-party dependencies are all in scope.

The review expectation is line-by-line and component-by-component: every source line must be covered by an appropriate review method, with findings tracked to disposition. This does not mean a scanner can mathematically prove every line safe. Use layered evidence: manual review, static analysis, compiler diagnostics, sanitizers where applicable, unit/property tests, fuzzing, protocol/state-machine tests, dependency and license audits, reproducible-build checks, and targeted dynamic/hardware testing.

At minimum, assess:
- memory safety, bounds, integer overflow, pointer validity, lifetime, aliasing and undefined behaviour;
- privilege boundaries, capabilities, least authority, confused-deputy paths and isolation;
- IPC parsing, serialization, malformed input, state transitions, replay and resource exhaustion;
- concurrency, races, deadlocks, cancellation and failure recovery;
- MMIO, DMA, IOMMU, interrupts, device reset and firmware loading;
- cryptography, authentication, key handling, randomness and downgrade paths;
- filesystem/path handling, archive extraction, TOCTOU and untrusted content parsing;
- build scripts, compiler/linker flags, dependency resolution, generated code and supply-chain inputs;
- update, rollback, package transaction and recovery paths.

Every finding receives severity, affected revision/lines, exploitability assessment, owner/status, remediation or explicit risk acceptance, regression test and re-review. Fix or patch vulnerabilities before the affected component is accepted for its intended trust level. Critical/high findings block release; unresolved lower-severity findings require explicit documented disposition. Re-audit after source changes, dependency updates, compiler changes or threat-model changes. Prior tests and successful boot do not exempt existing code.

Never make an absolute "secure" or "vulnerability-free" claim. State scope, methods, versions, coverage gaps and residual risks.

## 4. Build every installed program and component from source

The intended HIOS installation model is source-first: **every program and component, including all system components and all user-installed software, is compiled by the compiler during installation**.

This requirement covers, as applicable:
- kernel and boot/system components;
- drivers, system services, libraries and runtimes;
- desktop components and utilities;
- native applications and compatibility-layer components;
- any other installable executable or compiled component.

Prebuilt binaries must not be the normal installation payload. Source, recipes, toolchain and dependencies must be authenticated and pinned; builds must run in isolated, resource-limited environments with explicit capabilities and controlled network access. The installer/package manager must not execute arbitrary package-supplied privileged scripts. Build outputs must be bound to source and recipe hashes, compiler/toolchain identity, dependency versions, build options and audit results.

### Maximum-debug build profile

The owner requires the maximum practical debugging configuration for installation builds. Define and preserve a named HIOS maximum-debug profile with:
- full debug symbols and source-level debug information;
- compiler warnings at the strictest supported level, with warnings treated as errors where practical;
- runtime assertions, invariant checks and diagnostic instrumentation;
- stack, bounds, undefined-behaviour, race and memory sanitizers where supported and compatible with the target;
- frame pointers and useful unwind/backtrace information;
- debug logging and crash diagnostics;
- no silent stripping of symbols or diagnostic metadata.

Security and correctness take precedence over blindly enabling every debug flag. Some instrumentation is incompatible with freestanding/kernel code, real-time paths, boot stages, or a particular compiler/architecture. For each component, record enabled, unavailable and incompatible options and why. Do not silently disable checks. Where a production/performance profile is eventually needed, it must be a separately named, explicitly reviewed profile; it does not replace the required maximum-debug installation profile by default.

The system must compile during installation, not merely download a prebuilt "debug" binary. The compiler/toolchain itself must also be built from source as part of installation. Because a compiler is needed to build the compiler, the installation design must specify an explicit, auditable bootstrap chain (for example, a minimal stage-0 seed used only to build a source-built stage-1 toolchain, which then builds the complete HIOS toolchain and all installed components). Any seed executable is a narrowly scoped bootstrap trust input, not an installed HIOS component; authenticate and pin it, minimize it, record its provenance, and replace it with the source-built toolchain as early as possible. The bootstrap chain and its trust assumptions require their own threat review. A future design may cache locally built outputs, but cache entries must be content-addressed, provenance-verified and reproducible against the pinned inputs; cache use must not turn remote prebuilt binaries into trusted installation artifacts.

## 5. Security audit coverage ledger

The project must maintain a machine-readable or otherwise reviewable audit-coverage ledger for the repository. It should enumerate source files and generated/third-party inputs, reviewed line ranges or whole-file coverage, reviewer/tool and version, revision/hash, findings, remediation commits, regression tests, and next-review triggers. Unreviewed or newly changed ranges remain explicitly NOT REVIEWED; do not infer coverage from a directory-level checkbox. Security review is continuous and must be repeated after modifications.

## 6. Security and build pipeline

The future package/build system must provide:
1. authenticated source and recipe acquisition;
2. immutable source/dependency/toolchain pinning;
3. license/provenance validation before build;
4. isolated build execution and resource limits;
5. maximum-debug compilation profile by default;
6. static analysis and applicable sanitizer/test stages;
7. component-specific security review and vulnerability disposition;
8. artifact/source/recipe/toolchain hash binding;
9. signed local installation records and integrity verification;
10. transactional installation, rollback and recovery;
11. vulnerability monitoring and rebuild/patch workflows.

Signatures establish identity and integrity relative to a key; they do not prove source safety. A successful build or clean scanner result does not prove the program is safe.

## 7. Status and implementation discipline

This policy is an owner-directed target. It does **not** mean that HIOS already has an install-time compiler, package manager, universal donor integrations, complete line-level audit coverage, or maximum-debug profile. Those require design, implementation, tests and owner-reviewed acceptance criteria.

ADR-0001 standalone seL4 remains ACCEPTED. On 2026-12-30, the owner accepted ADR-0002 at the Native ABI/IPC architectural-direction level and ADR-0006 at the application runtime/package/required-compatibility direction level. Their detailed public interfaces and implementation mechanisms remain open as stated in those ADRs. ADR-0003 and ADR-0004 remain PROPOSED; ADR-0005 and the other records retain their individual statuses. This policy permits direct donor-code reuse from any OS, including Windows and macOS, only where exact legal rights permit and the required provenance, license, dependency, security and component-record gates are met. It does not silently approve an individual import or finalize unrelated driver, graphics, storage, ABI or package-format details.

## 8. Definition of done for this policy

- The donor policy and contributor instructions consistently permit any OS as a donor, including direct code copying where legally permitted.
- No OS is excluded solely by name or prior "reference-only" label.
- Every reused component has traceable provenance, license analysis, security review and a patch/update plan.
- Existing HIOS code is included in the security-audit backlog.
- The package/build design specifies compile-on-install for every program/component and maximum practical debugging.
- Implementation status and evidence are reported honestly; policy text is never presented as proof of implementation.
