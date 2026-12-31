# ADR-0006: Application runtime, package management and compatibility

- Status: **ACCEPTED — PRODUCT/ARCHITECTURAL DIRECTION; IMPLEMENTATION DETAILS OPEN**
- Date: 2026-12-20
- Decision owner: HIOS project owner
- Related: ADR-0002 (native ABI/IPC), ADR-0003 (drivers), ADR-0005 (graphics/input)

## Context

HIOS needs a coherent way to install, build, update, remove and run software without inheriting another operating system's kernel ABI or turning the project into a Linux distribution. The desired ecosystem should combine the maintainability of signed binary repositories with the configurability and source-build discipline associated with Gentoo, while allowing carefully isolated compatibility environments for selected Windows, POSIX/Linux and eventually macOS applications.

The native HIOS ABI, process model, IPC, filesystem interfaces, graphics API and permission model are not yet fully specified. This ADR is accepted at the product/architectural direction level; it does not freeze a public ABI, package format, repository protocol, HPM CLI, build sandbox, transaction implementation or compatibility ABI/runtime.

## Requirements

1. Native HIOS applications must use HIOS-owned ABI and capability-mediated services.
2. Installing software must not require arbitrary privileged package scripts.
3. Binary installation, source builds, dependency resolution, updates and rollback must be reproducible and auditable.
4. Compatibility code must be isolated from the trusted core and must not receive ambient device, kernel or administrator authority.
5. Imported code requires exact revision, license, provenance, dependency and threat-surface review.
6. Porting automation must report uncertainty and tests; it must not claim universal or verified compatibility.
7. The system must remain non-VM-based. QEMU is a disposable development/test tool only, not the normal application compatibility architecture.
8. **Long-term application compatibility with other operating-system ecosystems is a required HIOS product capability**, not an optional feature to be abandoned. Its supported OS families, application classes, versions, implementation techniques and delivery milestones will be specified and qualified later; no universal compatibility guarantee is implied.

## Accepted direction and staged architecture

### 1. Native runtime

HIOS-native executables are the primary application format. They link against a versioned HIOS SDK and use HIOS-native service contracts. The native loader validates executable metadata and policy before creating a process. Application permissions are expressed as explicit capability grants, not inferred from file extensions or installer identity.

The exact executable format, ABI versioning, dynamic linker, runtime libraries and process lifecycle remain coupled to ADR-0002 and are not frozen here.

### 2. HPM package manager

Working name: **HPM (HIOS Package Manager)**. HPM is a proposal, not an existing implementation or approved command-line interface.

HPM should manage system components and applications through a transactional package database and content-addressed store. The owner-directed installation policy is **source-first and compile-on-install**: every installed program and component must be built locally during installation from authenticated, immutable, pinned source inputs. A downloaded prebuilt binary is not the normal install artifact and must not bypass this build policy.

- Source build: resolve a reviewed declarative recipe and exact source/dependency revisions; verify hashes, signatures/provenance and licenses; build in an isolated, resource-limited sandbox; capture compiler/toolchain identity, build options, debug profile, tests and outputs; then stage the locally built result for installation.
- Build cache: a local content-addressed cache may reuse an output only when the full source, patch, dependency, toolchain and build-option identity matches. Cache hits remain provenance-bound and must not silently turn remote prebuilt binaries into trusted installation artifacts.
- Transaction: stage the complete package/system generation, validate dependency and capability declarations, then commit via a recoverable system-generation switch. A transaction must cover package metadata and service state as well as files; per-file COW overwrite is not sufficient for a multi-package system update.
- Removal/update: preserve dependency integrity, prevent partial upgrades, and support rollback to a known-good system generation.
- Repository trust: signed recipe/source metadata, key rotation/revocation, freshness/rollback protection, transparency/audit records and reproducible-build comparison remain requirements; a valid signature alone is not proof that source or output is safe.
- Debug profile: the default build must enable maximum practical debugging (full symbols, strict diagnostics, assertions, frame pointers/unwind data where supported, debug logging and applicable instrumentation). A freestanding exception must be recorded with its reason; silently stripping debug data or weakening diagnostics is prohibited.

Illustrative future commands (not an approved CLI contract):

```text
hpm search <query>
hpm info <package>
hpm install <package>
hpm remove <package>
hpm configure <package>
hpm rollback
```

### 3. Declarative package recipes

Prefer a constrained declarative recipe format over unrestricted Bash ebuilds. A recipe should describe:

- package identity, version and target ABI/architecture;
- immutable source URLs/revisions and checksums;
- license and copyright notices;
- build-system adapter and declared build dependencies;
- feature options and dependency conditions;
- patch set with provenance;
- build and test commands executed only inside the build sandbox;
- output files, runtime dependencies, service declarations and permission requests;
- reproducibility/provenance metadata.

Any unavoidable hook must execute unprivileged in the build sandbox. Package installation should be performed by a small trusted transaction engine from validated package metadata, not by executing arbitrary package-supplied root scripts.

### 4. Portable application formats and compatibility layers

Compatibility is a required long-term HIOS capability and a separate subsystem, never an extension of the trusted kernel or native service authority. The P1/P2/P3 labels below express proposed sequencing and research priority; they do not make the overall compatibility objective optional. The supported application subsets and acceptance tests must be defined in later implementation plans.

- **POSIX/Linux user-space compatibility (candidate P1/P2):** evaluate a narrow POSIX API and Linux syscall compatibility layer for porting applications. Linux kernel modules and drivers are explicitly out of scope. A Linux application may require more than POSIX: Linux-specific syscalls, procfs semantics, namespaces, epoll, io_uring, graphics and audio interfaces may require individual work.
- **Windows PE/Win32 compatibility (candidate P2):** investigate a user-mode PE loader and Win32 API implementation inspired by Wine's compatibility approach. Native x86-64 machine instructions can run on the CPU, but executable loading alone is insufficient: Win32/NT user-mode APIs, synchronization, process/thread semantics, registry/configuration, filesystem, networking, graphics and installer behaviour must be implemented or adapted. Kernel-mode Windows drivers are not supported. No promise of universal .exe/.msi compatibility is made. A Wine-derived implementation cannot be assumed to work unchanged because its Unix host interfaces and dependencies may not exist on HIOS.
- **WASM/WASI runtime (candidate P1):** evaluate as an early portable application target with explicit, capability-limited filesystem, network and graphics interfaces. WASM does not replace native applications or automatically provide a complete desktop API.
- **Darwin/macOS compatibility (candidate P3):** research Mach-O loading, Darwin syscall/Mach IPC semantics and selected framework compatibility only after the native runtime, POSIX and Win32 architecture are stable. Apple frameworks, entitlements, signing, proprietary components and licensing constraints require separate review. .app/.pkg/.dmg are container/installer formats, not a complete runtime compatibility solution.

No compatibility layer may load foreign kernel drivers, bypass HIOS permission policy, or directly access hardware. Compatibility processes receive only brokered HIOS service capabilities.

### 5. Assisted porting workflow

A future `hpm port` workflow may accept a source repository or archive and:

1. identify language, build system, target architecture, license and immutable source revision;
2. inspect imports, syscalls, libraries, graphics/audio dependencies and OS-specific assumptions;
3. map known APIs to HIOS-native or compatibility APIs;
4. produce a proposed porting report and patch set;
5. build and test in an isolated, resource-limited environment;
6. emit a package only when metadata, license checks and declared tests pass.

Automation may generate patches and identify blockers; it must not silently rewrite security-sensitive behaviour, execute untrusted build hooks with elevated authority, or label a port compatible without a defined test matrix and observed results. Manual porting remains expected for many applications.

## Alternatives considered

- **Binary-only app store:** easy installation but insufficient for source transparency, custom features and long-term porting.
- **Unrestricted source recipes:** flexible, but package-supplied privileged scripts enlarge the trusted computing base and undermine reproducibility.
- **Linux ABI as the system foundation:** rejected as inconsistent with HIOS's independent native architecture; Linux/POSIX compatibility may exist only as a separately isolated interface.
- **Universal automatic porting:** technically unrealistic across kernel APIs, graphics, DRM, drivers and proprietary frameworks; automation is advisory and test-driven.
- **Full OS virtualization for compatibility:** excluded by the project charter and non-VM architecture rule.

## Security consequences

Positive:
- package transactions, signed metadata, provenance and rollback can reduce supply-chain and update risks;
- constrained recipes and isolated builds reduce the authority of package authors;
- compatibility layers can be sandboxed behind explicit HIOS capabilities;
- foreign drivers and ambient hardware access remain outside the compatibility model.

Risks and required controls:
- package repositories and signing keys become high-value trust anchors;
- build sandboxes themselves require syscall, filesystem, network, CPU, memory and process limits;
- dependency confusion, stale metadata, compromised builders, malicious source and reproducibility gaps remain possible;
- compatibility APIs expand attack surface and may weaken isolation if they expose overly broad host interfaces;
- transactional rollback must include metadata and service state, not just file replacement.

## Licensing, source reuse and provenance

Windows, macOS/Darwin, Linux, BSD and other operating systems are full donor ecosystems for HIOS. **Direct code reuse is an approved engineering method**: HIOS may inspect, select, copy, adapt, port and integrate source files, substantial code sections or complete components from any donor OS when the exact rights permit it and the component fits the HIOS architecture. This includes Windows- and macOS-origin code; neither ecosystem is reference-only.

This is not blanket approval to copy every file. For each imported or substantially adapted component, verify the exact source repository and immutable revision, file-level license and notices, copyright/patent/distribution obligations, dependency closure, provenance, security history, architecture assumptions and maintenance status. Record the import and local patches under docs/components/, preserve required notices, and add HIOS-specific tests and security review. Public availability alone does not establish reuse rights. Proprietary or restricted source may be used only with explicit authorization and applicable rights; do not obtain or redistribute unavailable proprietary code. Do not misrepresent provenance or license compatibility. Compatibility code remains isolated behind HIOS-owned interfaces and cannot import foreign kernel drivers or acquire ambient hardware/kernel authority.

## Migration and reversal

Start with native HIOS packages and a source-build-on-install workflow after ADR-0002 defines the minimum executable and service interfaces. Keep HPM metadata versioned and migration-capable. Add WASM/WASI only after capability APIs exist. Treat POSIX, Win32 and Darwin as independently optional layers with separate milestones and threat models; they can be disabled or removed without changing the native kernel ABI or trusted core.

## Open questions

- What package and repository metadata format best supports signatures, rollback, reproducibility and mirrors?
- What is the minimum native package transaction and recovery model?
- Which build sandbox can be implemented safely with the chosen seL4 service model?
- Which POSIX/Linux application subset has measurable value for the target?
- Is Wine adaptation technically and legally viable without a Linux host ABI?
- Which WASI version and component model should be targeted?
- Which Windows application classes are in scope (console, Win32 GUI, .NET, games)?
- What exact macOS subset, if any, is worth supporting?

## Acceptance gate

The owner has accepted this ADR at the product/architectural direction level on 2026-12-30. That approval does not approve a concrete package format, public HPM CLI, repository trust protocol, build sandbox, transaction engine, compatibility ABI, foreign application runtime, or any individual donor import. Each security-critical or public interface requires its own specification, evidence and owner approval where appropriate. ADR-0002 is also accepted at the architectural-direction level; detailed Native ABI/IPC contracts remain a prerequisite for their dependent implementations. The security, driver and graphics ADRs remain independent.


## Owner-directed install-time compilation requirement — 2026-12-24

The HIOS installation model is required to compile **every installed program and component**, including system components, from authenticated, pinned source during installation. This requirement applies to kernel/system software, drivers, libraries, services, desktop components, runtimes, compatibility components and user applications. The HPM proposal above is now aligned with this direction; binary-first installation is not an allowed default.

The default build profile must enable maximum practical debugging: full symbols, strict diagnostics, assertions, frame pointers/unwind information, debug logging and applicable sanitizers/instrumentation. For freestanding or target-specific components where a flag is incompatible, the build record must identify the omitted option and reason. Do not silently strip debug information or silently weaken diagnostics.

Builds must be isolated, resource-limited and provenance-bound to exact source, recipes, dependencies, compiler/toolchain and options. Package installation must not execute arbitrary privileged package-supplied scripts. A prebuilt remote binary is not the normal installation artifact. Any local build cache must be content-addressed and verified against the pinned inputs.

This owner-directed requirement defines the accepted source-only direction; it does not mean HPM or compile-on-install is already implemented. ADR-0006 is ACCEPTED at the product/architectural direction level, while its implementation gates remain open. ADR-0014 further requires source-built boot components and terminal-first graphical startup. See [the universal donor, security and source-build policy](../UNIVERSAL-DONOR-SECURITY-AND-SOURCE-BUILD-POLICY.md).

## Owner acceptance — 2026-12-30

**ACCEPTED — HIOS PROJECT OWNER.** The accepted direction is:

1. **Native-first:** HIOS-native applications and HIOS-owned service interfaces are the primary system model. Foreign APIs are compatibility layers, not the trusted system foundation.
2. **Compatibility is required long-term:** HIOS must eventually support selected application ecosystems from other operating systems, including Windows and macOS/Darwin, as well as selected POSIX/Linux and portable application targets. The work is deliberately staged for later; exact versions, application classes, coverage goals, compatibility tiers and milestones must be researched and accepted separately. No claim of universal .exe, .msi, .app, .pkg, Linux or POSIX compatibility is made.
3. **Direct donor-code reuse is permitted:** code from Windows, macOS/Darwin and any other OS may be inspected, tested, copied, adapted, ported and integrated when file-level legal rights permit. This includes substantial code and complete components, not merely ideas or reference-only study. Every import must pass the project's exact-revision, licensing, provenance, dependency, security, architecture and maintenance gates, retain notices, and receive a component record and regression tests. Proprietary/restricted source without explicit rights is excluded.
4. **HPM and source-first installation:** the system is intended to compile every installed program and component from authenticated, immutable, pinned source during installation, with the maximum practical debug/diagnostic profile. A content-addressed local build cache is acceptable only when it is verified against the complete source, patch, dependency, toolchain and option identity.
5. **Safe installation:** builds run in an isolated, resource-bounded, capability-limited environment without Docker. Package-supplied privileged scripts are prohibited. Installation/update/removal must be transactional and recoverable across files, package metadata and relevant service state; single-file COW is not sufficient for system/package transactions.
6. **Compatibility remains non-VM-based:** QEMU may be used for disposable development tests, but OS virtualization is not the normal compatibility architecture. Compatibility processes receive only brokered HIOS capabilities; foreign kernel drivers are not loaded.

The approval is for these goals and constraints. Exact package/repository formats, signature and key-management details, HPM command syntax, compiler bootstrap implementation, sandbox construction, system-generation switching, executable formats, compatibility runtimes and target application matrices remain open technical work. The older text in this ADR describing compatibility targets as candidates records sequencing research; it must not be read as making long-term compatibility optional.
