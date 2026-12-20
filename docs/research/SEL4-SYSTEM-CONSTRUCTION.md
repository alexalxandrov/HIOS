# seL4 system-construction options for HIOS

Status: **RESEARCH NOTE — NO SYSTEM-FRAMEWORK DECISION**. Kernel ADR-0001 is ACCEPTED (standalone seL4). This note informs ADR-0002 and the HIOS service model; it does not accept an ABI, manager, runtime or third-party framework.

## 1. HIOS requirement

HIOS is intended to become a general-purpose native desktop OS, not a statically wired embedded appliance. Its system model must eventually support:
- a small privileged system manager and capability allocator;
- isolated long-lived system services;
- dynamic application/process creation and termination;
- explicit capability delegation, attenuation and revocation;
- typed/versioned IPC, asynchronous events, cancellation and backpressure;
- independently restartable services and drivers;
- bounded shared-memory channels;
- a reviewable boot-time authority graph and a runtime authority policy.

The kernel-family choice does not decide any of these.

## 2. Upstream options

### Direct seL4 API + HIOS-owned manager

The seL4 initial task receives a root CSpace and initial capabilities. The CSpace tutorial explains that capabilities are authority-bearing references, not interchangeable with the objects they name. This is the lowest-framework route and leaves HIOS in control of its service contracts and dynamic runtime.

Advantages:
- no framework-defined HIOS ABI or component lifecycle is inherited;
- HIOS can separate the small boot/system manager from dynamic process and service managers;
- capability allocation, delegation, revocation, quotas and service restart can be defined around HIOS's threat model;
- no fixed Microkit protection-domain ceiling or event-only runtime model.

Costs:
- HIOS must implement and test object creation, CSpace management, address-space construction, ELF loading, IPC contracts, scheduling policy, fault routing, service lifecycle and resource accounting;
- the initial manager/allocator is security-critical and must remain small;
- every user-level runtime/library needs separate license and provenance review.

This route offers the strongest ownership but the highest implementation responsibility.

### capDL and capDL loader

The capDL loader is a C program intended to run as the initial root task. It creates kernel objects and capabilities from a declarative capDL specification. The documented correctness result is a proof of the loader algorithm at the model level, **not a proof of the C implementation**.

Potential HIOS use:
- study capDL's declarative system description and authority-graph representation;
- optionally use a pinned upstream capDL loader in a disposable prototype after a separate source/license audit;
- use a generated static initial-object manifest for early boot, while keeping HIOS runtime process creation and policy separate.

Limitations:
- a static initial graph is not a dynamic desktop process manager;
- a model-level proof does not authenticate the loader binary, parser, build chain or actual hardware handoff;
- any imported capDL code needs its own component record and provenance review.

No capDL code import is approved.

### Microkit 2.4.0

The official Microkit manual describes a small OS/SDK for systems with a **static architecture**, where resources are allocated up front.

Relevant properties for HIOS:
- a protection domain (PD) is the basic component/thread abstraction;
- the manual specifies a maximum of 63 PDs;
- PDs have `init`, `notified`, optional `protected` and conditional `fault` entry points rather than a conventional process `main` lifecycle;
- channels connect exactly two PDs;
- the runtime is event-driven; the manual says Microkit does not provide timers or a sleep API;
- the x86-64 generic image is Multiboot-oriented; the tool emits kernel ELF images plus an initial-task image. The manual notes that a bootloader may require a 32-bit kernel ELF even for x86-64, and that QEMU expects the 32-bit image;
- the x86-64 generic target documents PAT, XSAVE, FPU, SSE, PDPE1GB and FSGSBASE requirements. Target 001's read-only inventory reported these flags present, but this does not qualify the platform or SMP configuration.

Assessment:
- strong candidate for a small, statically composed prototype or isolated system-control subsystem;
- potentially useful for validating capability distribution and event-driven IPC with a small number of domains;
- poor fit as the entire HIOS desktop runtime if HIOS requires dynamic process creation, a general process lifecycle and an extensible application environment;
- does not remove the seL4 x86 SMP/IOMMU proof gaps; static composition is not a substitute for those guarantees.

Microkit is not selected by ADR-0001. No Microkit SDK has been pinned or imported by this note.

### CAmkES

CAmkES provides an ADL, component/connector model, generated glue code and a bootable static component system. The current seL4 tutorial overview says CAmkES is being superseded by Microkit and recommends starting new projects with Microkit. CAmkES remains useful for studying component interfaces and static composition, but is not the default candidate for new HIOS infrastructure.

No CAmkES code import is approved.

## 3. Preliminary direction for HIOS (not an ADR)

The best alignment with HIOS's ownership goals appears to be a **HIOS-native dynamic system manager built directly on the seL4 API**, with a deliberately small static boot graph and separately managed dynamic processes.

A plausible staged architecture to evaluate:

1. **Initial task / bootstrap:** validate boot information and memory map; retain only the minimum authority required to construct the first system services; create isolated CSpaces, VSpaces, TCBs, endpoints and notifications.
2. **Capability and resource manager:** own the authority to allocate/retype untyped memory and delegate capabilities. Keep device, IOSpace, IO-page-table, DMA and interrupt authority out of ordinary application CSpaces.
3. **Static core services:** start a small, explicit set of core servers (logging, memory/resource, service registry, storage bootstrap) from a manifest. Treat the manifest as input, not as authority by name alone.
4. **Dynamic process manager:** create application address spaces and threads on demand, load a reviewed executable format, assign a fresh restricted CSpace and resource quotas, and revoke authority at teardown.
5. **Typed IPC layer:** define HIOS-native request/reply and asynchronous notification protocols, bounded message sizes, cancellation, backpressure, shared-memory grants and service generations. Service names are discovery hints; capabilities remain the authority.
6. **Driver manager:** separate device discovery from device authority; grant MMIO/IRQ/IOSpace/IO-page-table capabilities only after the device's complete DMA isolation boundary is established. Driver restart must quiesce interrupts and DMA before memory reuse.
7. **Desktop runtime:** build sessions, user applications and user-visible services on the dynamic process model, not by assigning every application permanently in a static system description.

This is a hypothesis to test, not an accepted design. In particular, it does not yet decide whether the initial static graph should be emitted by capDL, a HIOS-owned manifest compiler, or hand-written bootstrap code.

## 4. Minimum prototype that should precede ADR-0002

On the pinned seL4 17.0.0 **single-core proof-oriented baseline** (or a clearly labelled unverified test configuration):
- one HIOS bootstrap/root manager;
- two isolated user-level services with separate CSpaces and VSpaces;
- one client and one server endpoint, plus a notification channel;
- capability delegation with rights attenuation;
- explicit revocation and proof that stale handles cannot be reused;
- controlled service fault and restart, with old capabilities rejected;
- bounded shared-memory transfer with ownership and lifetime rules;
- a negative test showing that neither ordinary service can mint or invoke an undelegated device/resource capability.

No physical devices, DMA, IOMMU or physical boot are needed for this prototype. Do not claim the prototype proves the entire OS secure.

## 5. Open questions for ADR-0002

- What exact objects and capabilities remain in the initial task after bootstrap?
- Is the root task retained as the permanent system manager, or does it hand most authority to a smaller allocator/manager?
- How are CNodes partitioned: per service, per process, hierarchical, or mixed?
- How are capability revocation and service-generation changes represented in the HIOS ABI?
- What is the dynamic executable-loading boundary, and how is its parser isolated?
- What scheduling model is selected (classic time-slice configuration or MCS)? Neither is selected here.
- How are memory quotas and untyped retype authority enforced?
- How are fault handlers separated from ordinary service management?
- Which parts of a static capDL manifest are useful, and which should be HIOS-native?

## 6. Decision guardrails

- ADR-0002 remains PROPOSED. This note does not select a framework, ABI or process model.
- Do not copy Microkit, CAmkES or capDL code without an exact file/version/license/provenance/dependency review.
- Do not adopt the Microkit static architecture simply because it is easier to build.
- Do not expose device or IOMMU capabilities to the general application manager by default.
- Do not claim formal correctness of capDL's C loader based on its model-level proof.
- Do not enable x86 SMP or DMA-capable devices on the assumption that system composition solves kernel assurance gaps.
- HIOS development remains native and non-Docker. QEMU is only a disposable development-test tool.

## 7. Primary references (checked 2026-12-20)

- seL4 capabilities and initial CSpace: https://docs.sel4.systems/Tutorials/capabilities.html
- capDL loader and model-level correctness: https://docs.sel4.systems/projects/capdl/c-loader-app.html
- Microkit 2.4.0 manual: https://docs.sel4.systems/projects/microkit/manual/2.4.0/
- Microkit purpose and static architecture: https://docs.sel4.systems/projects/microkit/
- Microkit x86-64 generic platform and CPU flags: https://docs.sel4.systems/projects/microkit/manual/2.4.0/
- CAmkES overview: https://docs.sel4.systems/projects/camkes/
- seL4 tutorials' current framework guidance: https://docs.sel4.systems/Tutorials/


