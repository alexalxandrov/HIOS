# HIOS universal donor and code-reuse policy

Status: OWNER-DIRECTED PROJECT POLICY (2026-12-24). This policy supersedes earlier restrictions that limited Windows/macOS to compatibility or reference roles, prohibited broad code reuse, or designated projects as reference-only by default.

## 1. Universal donor principle

HIOS may study, reuse, copy, port, adapt, combine, and maintain code and engineering approaches from **any operating system or operating-system project**, including but not limited to:

- Windows and the Windows NT ecosystem, including ReactOS and compatible open-source implementations;
- macOS, Darwin, XNU, and associated open-source components;
- Linux and Android/AOSP;
- FreeBSD, OpenBSD, NetBSD, DragonFly BSD;
- seL4, L4Re, Genode, HelenOS, Redox, Fuchsia, QNX-related publicly licensed components, and other systems.

There is no donor exclusion based solely on the donor's identity or operating-system family. Windows and macOS are full participants in the donor strategy, on the same footing as Linux and BSD. They are not restricted to being future compatibility targets or architectural references.

Permitted reuse may range from an algorithm or a few lines through substantial source files, complete subsystems, compatibility layers, driver implementations, integration glue, and pragmatic workarounds. Direct copying is permitted **when the exact source and its license allow the intended copying, modification, build, and distribution**.

The goal is to combine the strongest suitable implementations and ideas from across operating systems into one coherent HIOS product. HIOS must still define and enforce its own security policy, privilege boundaries, integration contracts, and system-wide invariants.

## 2. No blanket trust and no blanket exclusion

A donor's reputation, maturity, popularity, security history, or license family does not establish that a component is safe or suitable. Equally, a donor is not disqualified merely because it is Windows, macOS, Linux, BSD, or another system.

Every candidate is assessed at the exact source revision and file/component level. Large imports are allowed, but their full dependency trees, build steps, privileged behavior, and attack surfaces must be understood and reviewed. A component may be accepted with a documented adapter, sandbox, patch set, or temporary workaround if the residual risk is explicit and controlled.

## 3. Mandatory provenance and license controls

Before copying or distributing external code, record:

1. Upstream project, repository URL, exact immutable commit/tag and retrieval date.
2. Exact imported files and directory scope, including generated or vendored content.
3. Copyright notices, SPDX identifiers, license texts, exceptions, and attribution requirements.
4. Whether modification, linking, static/dynamic distribution, source publication, and binary distribution are permitted.
5. Dependency tree, submodules, generated sources, firmware, blobs, and build-time downloads.
6. Local HIOS modifications and patches, with reproducible patch history.
7. Required notices, source-offer obligations, reciprocal-license effects, patent terms, and redistribution conditions.

Do not remove notices or misrepresent provenance. Do not copy proprietary or restricted code without a valid right to do so. If a license or source ancestry is unclear, quarantine the candidate until resolved; this is a rights/provenance hold, not a permanent donor-family ban.

## 4. Mandatory security review — every line, every component

Security is the overriding acceptance criterion. **All HIOS code is in scope, including existing code, newly written code, copied code, generated code, build scripts, installers, package recipes, system services, drivers, libraries, applications, and update tooling.**

No file, line, subsystem, or previously tested implementation is grandfathered out of review. Review must be repeated when code, compiler, flags, dependencies, configuration, generated output, or threat assumptions change.

At minimum, review and test:
- memory safety, pointer validity, bounds, integer overflow/underflow, alignment and lifetime;
- unsafe language boundaries, FFI, serialization, parsers, decompression and malformed input;
- concurrency, races, deadlocks, reentrancy and shared mutable state;
- IPC validation, capability authority, privilege transitions and confused-deputy risks;
- MMIO, DMA, IOMMU, interrupt, firmware and device-reset behavior;
- filesystem, network, archive, document and executable ingestion;
- authentication, cryptography, key management, signatures and rollback;
- update/install/uninstall transactions and recovery paths;
- build-system injection, dependency confusion, supply-chain compromise and reproducibility;
- denial of service, resource exhaustion, logging leakage and fail-open behavior.

Use layered methods appropriate to the component: manual line-by-line review, static analysis, compiler diagnostics, sanitizers where available, fuzzing, property/model tests, dependency and vulnerability scanning, threat modeling, and adversarial integration tests. Record what was actually run and what remains untested. A clean scanner result is not proof of safety.

Every confirmed vulnerability or security defect must receive a tracked disposition: fix, upstream patch, local mitigation, isolation/containment, or documented rejection. Critical unresolved defects block release; exceptions require explicit owner approval, scope, mitigation, expiry/review date, and residual-risk statement. Patch imported code without losing upstream traceability.

## 5. Component integration requirements

For every imported or substantially adapted component, create a record under `docs/components/` containing:
- name, purpose, owner and status;
- upstream URL, immutable revision and exact imported files;
- license/provenance assessment and preserved notices;
- dependency and build graph;
- HIOS adapter/API and privilege/capability boundary;
- MMIO, IRQ, DMA, IOMMU, firmware and network requirements;
- security threat model, line-review status, findings and patch references;
- tests, fuzzing, static-analysis and sanitizer evidence;
- known limitations, residual risks and update/vulnerability tracking.

A component may be integrated as a large copied unit. Its boundary must nevertheless be explicit, its privileges minimized, and its security review cover the full imported unit and reachable dependencies.

## 6. Coherent HIOS system

Universal reuse does not mean combining incompatible kernels or importing every donor's assumptions unchanged. The accepted kernel foundation remains standalone upstream seL4 under ADR-0001. Donor code is adapted to the HIOS architecture or run behind explicit compatibility boundaries. HIOS retains ownership of its system-wide security policy, native authority model, service contracts, installation/build policy, and integration decisions.

## 7. Superseded restrictions

The following older positions are superseded by this policy:
- Windows/ReactOS limited to research or future user-mode compatibility.
- macOS/Darwin limited to long-term compatibility research.
- Genode or any other donor categorically marked reference-only as a blanket ban on code reuse.
- General prohibitions on wholesale or substantial code copying.
- A default preference that donor code may only be studied and independently reimplemented.

No source is automatically safe, license-compatible, or ready to run merely because this policy permits considering and copying it. Exact review remains mandatory.

## 8. Relationship to build and installation

All programs and components must follow the source-build-at-installation policy in [SECURITY-AND-SOURCE-BUILD-POLICY.md](SECURITY-AND-SOURCE-BUILD-POLICY.md). Prebuilt binaries are not the normal installation path. The policy requires compiler builds with maximum debug/diagnostic information enabled; exact production-hardening and debug-profile decisions must preserve that requirement and be documented rather than silently disabling diagnostics.
