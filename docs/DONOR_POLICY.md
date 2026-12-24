# Donor-source and code-reuse policy

Status: **OWNER-DIRECTED POLICY — 2026-12-24**.

The controlling policy is [Universal donor, security-audit and source-build policy](UNIVERSAL-DONOR-SECURITY-AND-SOURCE-BUILD-POLICY.md).

## Universal donor eligibility

Any operating system or software project may be considered as a donor. This explicitly includes Windows/NT, macOS/Darwin/XNU, Linux, FreeBSD, OpenBSD, NetBSD, seL4 ecosystem projects, L4Re, Genode, QNX components where rights permit, HelenOS, Redox, Fuchsia, Android/AOSP, ReactOS, Wine, standalone libraries, drivers, runtimes and tools.

There is no blanket reference-only list and no OS is excluded solely by name. Earlier restrictions in this file that designated a project (including Genode or ReactOS) as reference-only or prohibited copying are superseded by this owner-directed policy. This does not grant rights to proprietary or incompatible-licensed code.

## Permitted reuse spectrum

Subject to exact legal rights and security review, HIOS may:
- adapt ideas, algorithms and interfaces;
- reimplement behaviour;
- port individual functions or files;
- directly copy and modify code fragments or substantial directories;
- integrate complete components or subsystems;
- retain documented compatibility shims and temporary workarounds.

Direct copying is an allowed engineering method, not blanket permission to ignore copyright, patents, license compatibility, notices, attribution, source-distribution or other obligations. Never remove notices or misrepresent provenance. Do not use proprietary code without explicit rights.

## Mandatory component record

Every imported or substantially adapted component must have a record under `docs/components/` containing:
- name, purpose, status and HIOS owner;
- upstream URL and immutable revision;
- exact imported files/subdirectories and local patch set;
- SPDX identifiers, copyright notices and license assessment;
- dependencies, donor-kernel/runtime assumptions and ABI leakage;
- HIOS adapter/interfaces, authority, MMIO, IRQ, DMA and firmware access;
- threat surface, security findings, tests and validation status;
- known limitations, maintenance owner and vulnerability/update tracking plan.

Temporary workarounds are permitted when documented with rationale, scope, security consequences, tests and a removal/replacement condition.

## Security gate

Security review applies to every HIOS line and component, existing and new. Use manual review and appropriate static/dynamic analysis, compiler diagnostics, tests, fuzzing, sanitizers where supported, dependency/provenance audits and targeted hardware validation. Track findings and remediation. A successful boot, previous test pass, clean scanner result, memory-safe language or upstream reputation does not exempt code or prove it safe.

## Build and installation

The target installation model compiles every installed program and component, including system components, from authenticated, pinned source during installation. Use isolated, resource-limited builds, a recorded toolchain and a maximum-practical-debug profile by default. Preserve symbols, assertions, diagnostics and applicable sanitizer support; document target-specific incompatibilities. Prebuilt remote binaries are not the normal installation payload.

## No silent architecture decisions

The accepted kernel foundation remains standalone upstream seL4 (ADR-0001). Donor eligibility does not automatically select an ABI, framework, driver model, subsystem or component. Proposed ADRs remain proposed until owner approval. Imported code must fit HIOS's coherent architecture and explicit trust boundaries.
