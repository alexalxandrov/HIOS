# Donor-source and code-reuse policy

Status: PROPOSED. This document controls all external code reuse.

## Categories

### A. Reference-only projects

These may be studied for design, interfaces, algorithms, code structure, test strategy, and lessons learned. Their code must not be copied into HIOS unless the owner explicitly revises this policy and a separate license/provenance review approves the exact files.

- **Genode:** reference-only. Study its component architecture, native seL4 integration, driver adaptation techniques, graphics, storage, and service boundaries. Do not fork it, use it as the base, import its subsystems, link its libraries, or copy implementation code by default.
- **QNX / BlackBerry:** reference architecture and public documentation. QNX proprietary source and assets are not donors unless a valid license explicitly permits the intended use.
- Other projects may be added here by an owner-approved change.

### B. Candidate code donors — per-component approval required

- **seL4:** candidate kernel foundation and related components, subject to exact platform, proof-scope, and license review.
- **Linux:** selected drivers, protocol implementations, libraries, and algorithms; each port must be isolated and adapted to HIOS interfaces.
- **FreeBSD:** selected drivers, filesystem, network, libc, and utility code.
- **NetBSD:** selected drivers, libraries, filesystem and rump-kernel components.
- **OpenBSD:** selected security primitives, libraries, utilities, drivers, and algorithms.
- **ReactOS:** selected code for research or a possible later Windows compatibility subsystem; strict file-level license and provenance review is mandatory.
- **GrapheneOS / Android Open Source Project:** selected hardening techniques and components only; review Android dependencies, licensing, and hardware assumptions.
- **Fuchsia:** capability/component design and selected code only after dependency and license analysis.
- **Redox OS:** selected Rust components and design ideas after review.
- **HelenOS / L4Re:** research and selective code candidates, not assumed dependencies.

This list is not blanket permission to copy code.

### C. Original HIOS implementation

Prefer original implementations for:
- HIOS ABI and IPC contracts;
- policy and authority model;
- trust database and file-ingestion workflow;
- desktop shell and core user experience;
- package recipe/metadata format;
- integration and adaptation layers;
- security audit and recovery orchestration.

## Mandatory import process

Before importing any external file:
1. Identify the exact upstream repository and immutable revision/commit.
2. Identify the exact files and their copyright headers.
3. Record SPDX license identifiers and all notices.
4. Determine whether the intended linking, modification, and distribution are permitted.
5. Identify dependencies and hidden assumptions about the donor OS kernel/runtime.
6. Define the HIOS adapter and privilege boundary.
7. Review known vulnerabilities and maintenance status.
8. Add a component record under `docs/components/`.
9. Add tests for the adapted component.
10. Obtain owner approval for the import.

Never copy from a web code snippet with unknown provenance. Never remove copyright notices. Never mix incompatible licenses without review.

## ReactOS-specific constraints

ReactOS is relevant because it explores Windows NT compatibility and includes user-mode and kernel-mode compatibility work. However:
- do not copy the repository wholesale;
- inspect each file and its provenance;
- preserve all applicable copyright and license notices;
- do not assume a Windows driver binary can run natively on HIOS;
- keep any future NT/Win32 compatibility subsystem outside the trusted computing base;
- do not make Windows compatibility a prerequisite for the first desktop.

## Genode-specific constraints

Genode is a study target, not an implementation base. Agents may read its code to understand how it solves a problem, then independently design and implement an HIOS solution or use a separately approved donor project. Do not reproduce Genode code line-for-line or mechanically translate it.

## Component record template

Create `docs/components/<component>.md` with:
- Name, purpose, status.
- Upstream URL and exact revision.
- Imported files/subdirectories.
- SPDX identifiers, notices, and license assessment.
- Porting/adaptation notes.
- Donor-kernel dependencies.
- HIOS interfaces used.
- Required capabilities, MMIO, IRQ, DMA and firmware access.
- Security review, tests, known limitations.
- Update and vulnerability tracking plan.


## ReactOS-specific donor restriction update — 2026-12-20

ReactOS remains a candidate for **reference and selectively licensed components only**, not as a kernel, driver framework or hidden NT ABI for native HIOS.

- Do not import the NT Executive, Object Manager, I/O Manager, PnP Manager, Power Manager, HAL, WDM/KMDF infrastructure or ReactOS .sys drivers as HIOS-native services.
- Do not treat ReactOS's project exception for runtime-linking proprietary modules as permission to reuse GPL source in HIOS.
- Review uACPI as its own MIT-licensed upstream dependency; do not infer that ReactOS's surrounding ACPI integration glue shares that license.
- FastFAT sources with Microsoft copyright headers and no local license statement remain on hold until exact source ancestry and MS-PL applicability are demonstrated. Audit the upstream Microsoft sample separately.
- Wine DDK headers and user-mode components require exact upstream revision and per-file LGPL/other-license review.
- Any future Win32 compatibility remains optional, user-mode, and outside the HIOS trusted computing base. Native HIOS applications and drivers must not depend on NT object or IRP semantics.
