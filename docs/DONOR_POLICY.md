# Donor-source and code-reuse policy

**Authoritative policy:** [Universal donor, security and installation-build policy](UNIVERSAL-DONOR-SECURITY-AND-BUILD-POLICY.md).

Status: OWNER-DIRECTED UNIVERSAL DONOR POLICY (2026-12-24). This entry point supersedes narrower donor restrictions in the historical material below.

## Current rule

Every operating system is eligible for donor research and lawful code reuse. This includes Windows/NT, macOS/Darwin, Linux, Android/AOSP, FreeBSD, OpenBSD, NetBSD, seL4 ecosystem projects, Genode, Redox, HelenOS, QNX, Fuchsia, Haiku, Solaris/illumos, MINIX, embedded/RTOS and discontinued or research systems.

There is no default reference-only OS and no scale restriction: individual lines, functions, files, libraries, drivers, services, frameworks, complete subsystems, compatibility layers and practical workarounds may be copied, modified, ported or combined where technically suitable and legally permitted. Windows and macOS are full code-donor participants, not merely compatibility targets.

The project owner explicitly authorizes direct copying and adaptation as a project direction. This does not grant rights to proprietary or third-party material. Exact file-level licensing, provenance, notices, dependencies and redistribution rights remain mandatory gates. Proprietary Windows, Apple or QNX source may be used only when lawfully available under terms permitting the intended activity.

Security is the overriding acceptance criterion. Every line and component is in scope, including existing HIOS code. Findings must be fixed, patched, removed, disabled, isolated or tracked as unresolved with an explicit risk disposition. No scanner or test suite proves code safe.

Every program and component, including system components, is intended to be compiled from source by the installer during installation. All builds use the maximum-debug profile by default, retaining debug symbols, assertions, diagnostics and the strongest compatible hardening/instrumentation. A secured bootstrap compiler is a documented staged-bootstrap trust anchor, not a general prebuilt-package exception.

## Mandatory component record

For each imported component create `docs/components/<component>.md` recording:
- donor project, upstream URL, immutable revision and exact source paths;
- file-level licenses, copyright notices, provenance and legal assessment;
- copied code, local patches, modifications and transitive dependencies;
- donor ABI/kernel assumptions and HIOS adaptation boundaries;
- required capabilities, privileges, hardware and firmware access;
- attack surface, known vulnerabilities, security review and test evidence;
- installation build recipe, compiler identity, flags and maximum-debug support;
- upstream monitoring, patch tracking and update plan.

## Status discipline

Eligibility is not selection. Selection is not import. Import is not audit. Audit is not proof of security. Tests and hardware validation must be reported separately. The accepted standalone seL4 kernel decision in ADR-0001 remains in force unless the owner changes that ADR.

## Superseded historical material

The older restrictions in the previous version (including Genode reference-only, ReactOS candidate-only, and narrow donor categories) are superseded and must not be followed where they conflict with the authoritative policy above.
