# HIOS

**HIOS is an independent, native, bare-metal operating-system research and development project.**

The goal is to design and build a security-first, general-purpose desktop OS by combining carefully selected ideas and ported implementations from established operating systems, while keeping one coherent native architecture, ABI, security model, and user experience.

This is **not** a Linux distribution, a Qubes-like VM workstation, or a Genode fork.

## Non-negotiable project direction

- **Native execution, no VM-based OS composition.** The target system runs its kernel, system services, drivers, graphics stack, and applications natively. Virtual machines are not the architecture or a required compatibility layer.
- **Own system design.** HIOS owns its architecture, system contracts, security policy, user experience, and integration decisions.
- **Selective reuse, not wholesale replacement.** Code may be written from scratch or selectively ported from explicitly approved donor projects. Every imported component must have a documented source, license, version, changeset, dependencies, and security boundary.
- **Genode is reference-only.** Study its architecture, interfaces, implementation techniques, and code for understanding. Do not adopt Genode as the base, copy subsystems, or add Genode dependencies unless the project owner explicitly changes this rule.
- **ReactOS is an approved research/donor candidate.** Evaluate its code selectively and file-by-file, with license and provenance review. It is not automatically approved for the trusted core.
- **Security is architectural.** File scanning is not a substitute for isolation, least privilege, integrity enforcement, secure update, and fail-closed policy.
- **Build from source.** The long-term package/build system should support source recipes, dependency declarations, sandboxed builds, provenance, reproducibility checks, and signed outputs.
- **Hardware-first validation.** The initial target is the owner's actual x86_64 HP machine. Hardware facts must be collected from the installed Kali Linux environment and stored as a reviewed inventory artifact.

## Current status

The repository currently contains the project charter, contributor/agent rules, donor policy, threat model, roadmap, an initial target-hardware profile, and proposed ADRs. These documents do **not** mean that a kernel, bootloader, driver, ABI, or desktop implementation has been selected or completed.

Current working hypothesis:
- evaluate the public L4Re/Fiasco framework as the leading practical prototype candidate because it supplies a native x86-64 service environment and UEFI path;
- evaluate standalone seL4 as the principal formal-kernel-assurance comparator, keeping its proof scope separate from SMP, IOMMU, startup, drivers, and HIOS services;
- evaluate Microkit 2.4.0 separately as a static MCS system-construction SDK, not as a desktop OS;
- use Redox and HelenOS as complete component-OS comparators, and NOVA as a capability/multi-server alternative;
- investigate Linux and BSD drivers for Target 001, while using ReactOS primarily for NT architecture research and optional user-mode compatibility study;
- use QNX/BlackBerry and Genode only as architectural references under the current donor policy;
- keep all kernel/framework and ABI decisions PROPOSED until the same reproducible prototype gates have been passed and the owner approves the relevant ADR.

## Start here

Every human or AI contributor must read, in order:

1. [AGENTS.md](AGENTS.md) — mandatory rules for all agents.
2. [docs/PROJECT_CHARTER.md](docs/PROJECT_CHARTER.md) — scope and non-goals.
3. [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) — current architectural hypotheses and boundaries.
4. [docs/DONOR_POLICY.md](docs/DONOR_POLICY.md) — what may and may not be reused.
5. [docs/THREAT_MODEL.md](docs/THREAT_MODEL.md) — security goals and assumptions.
6. [docs/ROADMAP.md](docs/ROADMAP.md) — staged work and decision gates.
7. [docs/PLATFORM_TARGET_001.md](docs/PLATFORM_TARGET_001.md) — sanitized HP target hardware profile.
8. [docs/adr/README.md](docs/adr/README.md) — proposed architecture decision records.
9. [inventory/README.md](inventory/README.md) — hardware inventory instructions.

Do not begin implementation based on assumptions that are not recorded in these documents. Update the relevant documentation when a decision is made.

## Target platform status

Read-only hardware reports have been collected from Kali Linux on the owner's HP EliteBook x360 1030 G4. The sanitized engineering profile is maintained in [docs/PLATFORM_TARGET_001.md](docs/PLATFORM_TARGET_001.md).

The raw reports remain local and are ignored by Git. Do not publish them without explicit review. Hardware-specific implementation must use the platform profile and distinguish Linux-observed behaviour from HIOS validation.

See [inventory/README.md](inventory/README.md) for collector details and privacy guidance.


## Research program

The six parallel research tracks and agent instructions are indexed in [docs/research/README.md](docs/research/README.md). Each track has a ready-to-delegate GitHub issue. Research tasks do not authorize code imports or architecture decisions.

## Repository status labels

Use these labels in documentation and issues:
- **PROPOSED** — idea only; not approved.
- **RESEARCHING** — evidence is being collected.
- **DECIDED** — owner-approved architectural decision.
- **IMPLEMENTING** — code is actively being written.
- **VALIDATED** — tested on the documented hardware/configuration.
- **REJECTED** — explicitly not selected; record why.

No contributor or agent may silently turn a PROPOSED choice into a DECIDED one.
