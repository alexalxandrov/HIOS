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
- useful as a separate static-composition reference or experiment for capability distribution and event-driven IPC;
- **not suitable as the first proof-oriented HIOS prototype** if that prototype is intended to stay on the classic X64 proof baseline: Microkit changes the kernel configuration to MCS, and no matching x86-64 MCS proof is documented;
- poor fit as the entire HIOS desktop runtime if HIOS requires dynamic process creation, a general process lifecycle and an extensible application environment;
- its uniprocessor-only domain scheduler conflicts with a straightforward SMP desktop target;
- does not remove the seL4 x86 SMP/IOMMU/interrupt-remapping proof gaps; static composition is not a substitute for those guarantees.

Microkit is not selected by ADR-0001 or ADR-0002. No Microkit SDK has been pinned or imported by this note. A future Microkit experiment must be recorded as a separate MCS configuration, not as a build of the accepted classic X64 qualification baseline.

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

## 3.1. Proposed service topology (research hypothesis)

The diagram shows logical authority boundaries, not a selected process layout. Arrows labelled “bounded capabilities” mean that the receiver gets only the explicit object/rights set; they do not represent ambient access.

```mermaid
flowchart TB
    FW[UEFI firmware] --> BL[Reviewed boot chain]
    BL --> K[Standalone seL4 kernel]
    K --> ROOT[Initial task / bootstrap]
    ROOT -->|RAM untyped + object authority, reduced after bootstrap| RM[RAM and kernel-object resource manager]
    ROOT -->|minimal policy and delegation authority| CA[Capability authority manager]
    ROOT -->|initial service endpoints only| SR[Service registry / discovery]
    RM --> PM[Dynamic process manager]
    CA --> PM
    SR --> PM
    PM --> S1[System service A]
    PM --> S2[System service B]
    PM --> APP[User applications]
    CA --> DM[Device authority manager]
    DM --> DRV[Isolated device drivers]
    DRV --> HW[Physical devices - disabled until DMA + IRQ gate]
    SR -->|authorized capability handoff| S1
    SR -->|authorized capability handoff| S2
    SR -->|authorized capability handoff| APP
```

Security observations:
- The initial task starts with unusually broad authority and must explicitly partition it; the diagram does not imply the bootstrap can simply exit while capabilities remain untracked.
- The RAM/object manager may hold RAM untyped and a bounded ability to retype kernel objects. It must never receive device-untyped as general-purpose memory.
- The process manager should consume pre-authorized resource grants rather than own the root CNode or global untyped authority.
- The device authority manager is deliberately separate. In the initial two-service prototype it should hold no physical bus-mastering device authority; no driver starts with DMA-capable hardware.
- The service registry handles naming and discovery only. It returns an authorized capability or rejects the lookup; a name does not grant authority.
- Whether the capability authority manager is a separate process or a small part of the bootstrap is open. Splitting a manager into more processes does not automatically reduce TCB if those processes retain broad authority or can mint it.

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




## 8. HIOS bootstrap and authority model sketch

This is a research-derived proposal to guide the first prototype. It is **not an accepted implementation design** and does not authorize code imports.

### 8.1 What seL4 gives the initial task

The seL4 boot protocol starts the initial root task with a CSpace, VSpace and TCB plus capabilities to the initial kernel objects and untyped physical memory. The initial `seL4_BootInfo` describes untyped regions, including device-untyped regions. Most physical memory is managed by user level rather than by the kernel.

Important consequence: the initial task begins with very broad authority. HIOS must make the bootstrap's authority partition explicit and testable; the root task must not become an unreviewed permanent "god process".

### 8.2 Proposed authority compartments

Evaluate a staged authority split:

| Component | Proposed authority | Explicitly excluded |
|---|---|---|
| Bootstrap / initial task | Read boot information; create the first minimal services; transfer only selected capabilities | Long-lived general device authority after bootstrap; policy-edit authority for ordinary apps |
| RAM / object resource manager | Selected RAM untyped caps; controlled object retype and memory accounting | Device-untyped, MMIO, IRQControl, IOSpace, IO-page-table and PCI configuration authority |
| Capability / process manager | Create process CSpaces, VSpaces and TCBs from delegated resources; install a policy-approved capability set | General device-untyped and unrestricted device authority |
| Service registry | Names, service metadata and lookup policy; return a capability only after authorization | Authority merely because a caller knows a name/path |
| Device manager | PCI discovery, device-untyped/MMIO/IRQ authority and any qualified IOMMU operations | Package signing, user-file policy, arbitrary app process authority |
| Driver service | Only the exact MMIO, IRQ, I/O-port and memory/shared-buffer capabilities required for its device | Global untyped, root CNode, unrelated device caps or unrestricted DMA buffers |
| Application process | Its own CSpace/VSpace, executable/data frames and explicit service capabilities | Untyped, root CNode, device-untyped, IRQControl, IOSpace or IO-page-table authority |

This table deliberately separates the process manager from device authority. The exact split between resource and capability managers remains open: creating a TCB/CSpace/VSpace requires kernel-object authority, so the bootstrap and manager design must be reasoned about at the capability level, not merely by service names.

### 8.3 Memory and kernel-object allocation

seL4 gives the root task untyped capabilities for physical memory. An untyped capability can be retyped into kernel objects (and capabilities to those objects) or into child untyped capabilities. Retype is incremental: each untyped tracks a watermark, alignment can waste gaps, and memory cannot be reclaimed until all relevant children are revoked.

Consequences for HIOS:
- The resource manager must track parent/child untyped derivation, physical ranges, object type, alignment, ownership and reclamation state.
- Do not treat physical memory as an ordinary heap. RAM untyped authority can create kernel objects and is therefore powerful authority.
- Keep device-untyped separate from RAM untyped. Device-untyped is not a generic memory pool and must never be passed to ordinary applications.
- Prototype allocator policy with explicit failure tests: exhaustion, alignment waste, partial retype failure, capability-slot exhaustion, revocation and attempted reuse before reclaim.
- Prefer deterministic reservations for kernel objects and system services; define separately how application pages are granted/reclaimed.

### 8.4 CSpace and capability lifecycle

A seL4 capability is an unforgeable permission token; a CNode stores capabilities in CSlots and each TCB has a CSpace root. Two caps to the same object may carry different permissions. CNode operations include Copy, Mint, Move, Delete and Revoke.

Proposed HIOS rules:
- Every process/service receives a fresh, bounded CSpace tree. Never share the bootstrap's root CNode.
- A public HIOS handle is an opaque, per-process handle-table entry, not a raw physical address or service name. Resolve it to a capability in the caller's own CSpace.
- Every delegated capability has an explicit rights set, intended recipient, derivation parent, owner, lifetime, and revocation path.
- Track a derivation root for each revocable authority grant. seL4 `CNode_Revoke` deletes child capabilities derived from the selected capability; test this with copies/minted caps distributed to multiple services.
- HIOS generation counters are useful to reject stale handles after service restart or slot reuse, but generation checks are not a substitute for deleting/revoking the kernel capabilities themselves.
- Service lookup returns a newly delegated or policy-approved capability; lookup success by name alone never authorizes access.
- Treat authority to retype RAM, create CNodes/TCBs/VSpaces, set priorities, manage IRQs, or configure I/O address spaces as separate high-impact authorities.

### 8.5 Process creation transaction

A preliminary dynamic-process creation transaction should be atomic from the service/API perspective and fail closed on partial construction:

1. Validate package identity, signature/provenance policy and executable format. Keep executable parsing low-authority and resource-limited; a valid signature is not proof that a parser or binary is safe.
2. Ask the RAM/resource manager for bounded frames and kernel-object allocations; record every capability and parent derivation.
3. Construct a fresh CSpace tree with no inherited authority except the deliberate bootstrap/application ABI set.
4. Construct a VSpace; map only the approved ELF segments, stack, TLS, IPC buffer and read-only system interfaces.
5. Create the TCB and configure its CSpace, VSpace, IPC buffer, fault endpoint, scheduling parameters and initial register state.
6. Install only the process's approved service capabilities, with rights attenuation and explicit delegation ancestry.
7. Start the TCB only after all mappings, IPC endpoints, fault routes and policy records are complete.
8. On any failure, suspend the TCB if it was started, revoke/delete created capabilities and reclaim objects only after all mappings and derived authorities are safely removed.

The exact order and kernel calls must be prototyped against the pinned seL4 release. This is a logical transaction boundary, not a claim that the kernel offers an all-in-one atomic process-create syscall.

### 8.6 Service crash, restart and revocation

A restart is a new service generation, not just a new TCB:
- mark the old generation unavailable in the registry;
- stop new client requests and explicitly cancel or drain in-flight operations;
- suspend/stop the old service and its worker TCBs;
- revoke all delegated capabilities rooted in the old generation's grant tree;
- remove IPC endpoints/notifications and mappings only after references and shared-buffer ownership are resolved;
- reclaim kernel objects/untyped children only after all derived caps are revoked and the kernel's reclamation conditions are met;
- allocate a fresh CSpace/VSpace/TCB set and a new generation identifier;
- re-authorize clients individually; do not silently copy old capabilities into the new generation.

For device drivers, process restart is insufficient. IRQ masking/acknowledgement, DMA quiescence, reset/fencing, IOMMU invalidation and completion, and interrupt-source containment must occur before buffers or device state are reused. Under seL4 17.0.0 on Target 001, the DMA and MSI-remapping gates remain blocking.

### 8.7 IPC contract shape

A first HIOS IPC protocol can be built above seL4 endpoints and notifications:
- bounded typed request/reply messages for control operations;
- notifications for asynchronous completion/events (with explicit queues or sequence counters where event coalescing is unacceptable);
- shared-memory regions passed as explicit capabilities with owner, direction, bounds, lifetime, cache/ownership rules and revocation;
- per-request IDs, service generations, cancellation tokens and explicit operation state;
- backpressure and quotas enforced at the service boundary, not assumed from a timeout;
- errors distinguish rejected, expired, cancelled, completed and unknown state. A client timeout does not prove that a server or hardware operation stopped.

Protocol serialization and validation remain HIOS-owned. Kernel CPtrs and raw device addresses are not public application ABI.

### 8.8 Scheduling: classic versus MCS

Do not decide this from taste or from a single performance benchmark.

- The classic seL4 scheduler uses TCB priorities and round-robin time slices.
- MCS adds scheduling-context capabilities with budget/period limits, per-CPU scheduling control and passive RPC servers that can execute on a client's donated scheduling context.
- MCS may help HIOS enforce CPU-use budgets and contain denial-of-service from services. It changes IPC/reply and thread lifecycle semantics and needs careful resource-accounting design.
- The seL4 17.0.0 verified-configuration list includes an MCS proof configuration for RISC-V but no x86-64 MCS proof configuration. Treat x86 MCS as unverified unless exact future upstream evidence changes this.
- The documented domain scheduler for strict confidentiality is a separate mechanism; Microkit 2.4.0 says domain scheduling is only available in non-SMP (unicore) configurations. Verify the exact kernel configuration before relying on temporal partitioning.

Prototype classic and MCS as separate configurations only after the single-core X64 baseline is reproducible. Do not mix proof claims across them. ADR-0002 must explicitly decide which scheduling model HIOS needs and what temporal-isolation assurance it can claim.

## 9. Primary references added for this sketch

- seL4 capability objects, CNodes, CSpaces and rights: https://docs.sel4.systems/Tutorials/capabilities.html
- Physical memory, untyped/device-untyped, retype watermarks and reclamation: https://docs.sel4.systems/Tutorials/untyped.html
- TCB CSpace/VSpace/fault endpoints and base scheduler: https://docs.sel4.systems/Tutorials/threads.html
- MCS scheduling-context budgets, periods and passive servers: https://docs.sel4.systems/Tutorials/mcs.html
- x64 proof and absence of x86 timing-channel guarantees: https://github.com/seL4/seL4/blob/17.0.0/CAVEATS.md
- capDL loader's model-level (not implementation-level) correctness statement: https://docs.sel4.systems/projects/capdl/c-loader-app.html
- Microkit domain scheduling is non-SMP only: https://docs.sel4.systems/projects/microkit/manual/2.4.0/


## 10. Prototype test matrix before ADR-0002

The following tests are the minimum evidence for accepting a HIOS-native process/service architecture. They are user-level prototype tests on an emulated development build; passing them is not a formal proof and does not qualify SMP, DMA, physical devices or the laptop.

| ID | Test | Required result |
|---|---|---|
| BOOT-01 | Parse initial BootInfo and enumerate all untyped/device-untyped capabilities | Every region is uniquely identified by physical range, size, device flag and parent; malformed/overlapping records fail closed |
| MEM-01 | Retype RAM untyped into frames, CNodes, TCBs and VSpaces | Only authorized manager can create kernel objects; allocation ledger agrees with kernel state |
| MEM-02 | Allocation exhaustion, alignment waste and partial retype failure | No overlapping allocation, silent leak, or reuse before the parent/child derivation is safely reclaimed |
| MEM-03 | Pass device-untyped to ordinary allocator | Rejected; device memory never enters general RAM allocation |
| CAP-01 | Create two distinct service CSpaces/VSpaces | No default authority from service A is present in service B or vice versa |
| CAP-02 | Delegate a read-only capability, attempt write/mint/retype outside rights | Only explicitly granted operations succeed; all forbidden operations fail |
| CAP-03 | Copy/mint a test capability into multiple service CSpaces, then revoke from the tracked derivation root | All derived children are removed; stale HIOS handles reject; no slot reuse confusion |
| PROC-01 | Create valid process from a bounded ELF image | New TCB gets only its intended CSpace, VSpace, IPC buffer, fault endpoint, stack and executable mappings |
| PROC-02 | Malformed ELF, integer overflow, bad alignment, overlapping segments, W+X request, missing resource | Parser remains confined; process never starts; all allocated objects/caps are rolled back |
| PROC-03 | Attempt to inherit bootstrap/root/device capabilities | Denied unless a specific capability appears in the process manifest and policy |
| IPC-01 | Valid request/reply with typed/versioned messages | Schema checked, maximum size enforced, unknown version/opcode rejected |
| IPC-02 | Capability transfer with attenuated rights | Receiver gets only expected object type and rights; sender cannot cause ambient authority |
| IPC-03 | Repeated notifications before consumer runs | Event coalescing is detected/handled through explicit queue or sequence counter; no lost critical completion |
| IPC-04 | Client timeout while service/hardware operation continues | Timeout is reported as unknown/in-flight until explicit cancellation or completion acknowledgement |
| LIFE-01 | Crash/restart service with active clients and pending work | Old generation unavailable, old capabilities revoked, handles stale, pending work resolved/failed explicitly |
| LIFE-02 | Fail at each process-construction step | No orphan TCB, CNode, VSpace, frame mapping or authority grant after rollback |
| NEG-01 | Ordinary app attempts to access device-untyped, IRQControl, IOSpace, IO-page-table or PCI config authority | All access denied; no physical device is enabled in this prototype |
| NEG-02 | Malicious service sends oversized, malformed and reordered requests | Receiver rejects safely; resource quotas/backpressure prevent unbounded allocation or queue growth |

### Test execution discipline

- Keep the first HIOS prototype single-core and non-MCS until the proof/configuration question and scheduling decision are separately resolved.
- Keep the fastpath build/proof discrepancy visible; test configuration must record its exact generated config and cannot be called proof-covered based solely on a config filename.
- Use separate positive and negative tests. A test suite that only demonstrates successful service creation is insufficient.
- For every test, record exact commit lock, compiler/toolchain versions, config hash, QEMU version, logs and binary hashes.
- Fault injection and emulator results establish prototype behaviour only. They do not replace formal verification or Target 001 physical validation.
- No driver, IOMMU, interrupt-remapping, USB, NVMe, network or GPU path is part of this prototype.

