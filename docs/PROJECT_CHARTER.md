# HIOS project charter

Status: PROPOSED baseline; owner review required.

## Mission

Build an independent, security-first, general-purpose desktop operating system that runs natively on physical hardware. HIOS should combine a small trusted foundation, isolated native services, a carefully controlled driver ecosystem, a custom graphical environment, and a source-oriented software build system.

The project values verifiable boundaries and transparent provenance over compatibility at any cost.

## Intended properties

- Native bare-metal operation on x86_64 as the first target.
- A minimal trusted computing base (TCB), with drivers and complex services outside the kernel where feasible.
- Capability-oriented or equivalently strict authority management.
- Least-privilege services and applications.
- File-ingestion controls for USB, network downloads, removable media, archives, documents, and executable objects.
- Execution control independent of malware scanning.
- Immutable or cryptographically protected system components and verified updates.
- Auditable logs with tamper-evident integrity.
- Source-based package/build workflow with isolated builds and provenance.
- A custom GUI and desktop experience.
- A documented, selective reuse strategy for external code.
- A usable daily-driver target, developed incrementally rather than assumed at the start.

## Explicit non-goals

- A Linux distribution with a new theme or branding.
- A Qubes-style system whose normal application model depends on virtual machines.
- A Genode fork or Genode-based product.
- A collection of unrelated operating-system kernels stitched together.
- Blind binary compatibility with every Linux, BSD, or Windows application.
- A claim of absolute security or malware-free execution.
- A claim that every byte can be dynamically analysed with perfect detection.
- A requirement to rewrite every driver before the first boot.
- Commercial/QNX proprietary code reuse without explicit licensing rights.

## Initial target

The first development and validation target is the owner's HP x86_64 computer, currently running Kali Linux. Exact model, CPU, RAM, firmware, chipset, graphics, storage, network, USB controllers, and security capabilities are not yet documented. They must be collected before selecting a boot strategy or promising driver compatibility.

## Engineering principles

1. Define interfaces before integrating donor code.
2. Isolate imported components and constrain their authority.
3. Prefer simple, reviewable implementations in the trusted path.
4. Keep complex parsers and drivers out of the kernel where possible.
5. Preserve source provenance and license obligations.
6. Test failure paths, not only successful demos.
7. Make security policy explicit and observable.
8. Treat the hardware inventory as a source of facts, not assumptions.
9. Keep experimental and production-ready components clearly distinguished.
10. Use owner-approved ADRs for irreversible or high-impact decisions.
