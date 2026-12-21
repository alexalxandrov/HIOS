# HIOS bootstrap and two-service prototype plan

Status: **PROPOSED ENGINEERING PLAN — NOT AN ACCEPTED ABI OR IMPLEMENTATION DECISION**. ADR-0001 selects standalone seL4. ADR-0002 remains PROPOSED. This plan makes the minimum prototype measurable; it does not approve a public ABI, a final process manager, or a driver framework.

## 1. Purpose

Before accepting ADR-0002, demonstrate that HIOS can construct a small, native, dynamically restartable service system directly on the seL4 API while preserving explicit capability boundaries.

The prototype is deliberately smaller than a desktop OS. It is a security-mechanism experiment, not the first usable HIOS release.

## 2. Scope and non-goals

In scope:

- one HIOS bootstrap/root task;
- two independent user services: an IPC server and an IPC client;
- a distinct CSpace and VSpace for each service;
- explicit endpoint and notification capabilities;
- typed, size-bounded request/reply messages;
- one bounded shared-memory region with an explicit ownership protocol;
- capability delegation, rights attenuation, revocation and stale-handle tests;
- controlled service failure and restart with a new service generation;
- reproducible build and QEMU TCG evidence.

Explicitly out of scope:

- physical boot, UEFI/bootloader integration and changes to firmware, TPM, EFI variables or disks;
- PCI discovery, MMIO, IRQ assignment, bus mastering, DMA or IOMMU programming;
- graphics, storage, networking, USB and real device drivers;
- SMP, MCS scheduling, real-time claims or microarchitectural isolation claims;
- POSIX, Linux, BSD, NT or other donor ABI compatibility;
- a final application ABI, syscall numbering or permanent service registry;
- importing capDL loader, Microkit or CAmkES into the runtime.

QEMU is a disposable test environment only. The implementation toolchain must remain native and non-Docker.

## 3. Qualification baseline

Before implementing the initial task or authority allocator, read [the pinned seL4 17.0.0 BootInfo/initial-task audit](SEL4-17.0.0-BOOTINFO-AUDIT.md). It records the exact initial CNode slots, `capRegister` BootInfo handoff, extra x86 BootInfo chunks and mixed RAM/device untyped range. The prototype must add a host-testable BootInfo/authority-inventory parser and negative tests before service creation. This source audit does not approve an ABI or code import.

Use the exact pinned seL4 17.0.0 test and verification inputs recorded in `SEL4-17.0.0-SOURCE-LOCK.md`.

The initial experiment is limited to the classic x86-64, single-core, PC99 configuration. The proof-aligned CSpec experiment uses:

- `KernelVerificationBuild=ON`;
- `KernelFastpath=OFF`;
- `KernelMaxNumNodes=1`;
- `KernelIOMMU=OFF`;
- `KernelX86MicroArch=nehalem`.

The fastpath-disabled configuration is a deliberate proof-alignment deviation from the upstream `X64_verified.cmake` setting; it is not the upstream configuration. A successful CRefine run would cover only the release's X64 slowpath C-level refinement. It would not prove the HIOS user services, the linked kernel binary, boot chain, DMA path, SMP or physical hardware.

Do not treat the prototype as a proof result. Keep the build configuration, generated headers, preprocessed C, ELF, tool versions, logs and checksums with each run.

## 4. Minimal authority graph

The first prototype uses three protection domains:

1. **Bootstrap** — starts as the seL4 initial task. It creates the service objects and retains the small set of parent capabilities needed for this experiment. It is the only component allowed to allocate kernel objects in this prototype.
2. **Service A (server)** — receives a restricted endpoint capability and, where needed, a notification capability. It has no root CNode, untyped, IRQ-control, device-untyped, I/O-page-table, PCI-configuration or MMIO authority.
3. **Service B (client)** — receives only the client-side endpoint capability and an explicitly granted shared-memory mapping. It has no capability to Service A's TCB, CSpace root, VSpace root or private memory.

Service A and Service B must have different CSpace roots and different VSpace roots. The only shared memory is the explicitly created test region. The bootstrap's initial authority is recognised as a major trusted-computing-base risk; this prototype does not claim to solve the long-term split between bootstrap, resource allocator and capability-policy manager.

A service name, integer slot number, pointer, path or device identifier is never authority. A capability is authority. A peer-provided CPtr or raw address must never be interpreted as a capability or memory grant.

## 5. IPC contract under test

No wire format is frozen by this plan. The prototype should test the following semantics before assigning stable field widths or ABI numbers:

- protocol major/minor version;
- operation code;
- request identifier;
- service generation;
- payload length and flags;
- bounded result/error status.

Every request must validate its message label, actual message length, expected capability count, reserved fields, operation code, generation and payload bounds before performing an operation. Reject unknown mandatory flags and malformed or oversized messages. Do not accept a raw pointer or CSpace slot from a peer.

Use seL4 endpoint IPC for synchronous request/reply and a notification for an explicit asynchronous event test. A badge may distinguish a sender or endpoint role, but it is not a substitute for checking the granted capability and protocol state. Capability transfer must be explicit; the receiver must validate the number and type of capabilities it actually received.

The first prototype should avoid storing reply capabilities for later completion unless a test specifically requires it. If delayed replies are later needed, verify the pinned release's `SaveCaller` behaviour and include bounded reply-slot accounting.

Backpressure belongs in the HIOS protocol: define a maximum in-flight request count, queue bound, and overload response. Do not infer that a successful kernel IPC call implies an unbounded application queue. A timeout is not proof that an operation was cancelled. Cancellation must be an explicit protocol state transition with an acknowledgement or a documented terminal outcome.

## 6. Capability lifecycle experiment

The bootstrap creates a parent endpoint capability and delegates only the minimum required rights to Service A and Service B. Use the pinned kernel API to copy or mint child capabilities with attenuated rights and distinct badges. Do not grant `AllRights` by default.

The experiment must exercise this complete sequence:

1. Create the endpoint and the two isolated services.
2. Delegate the intended endpoint capabilities and verify that each service can perform only its assigned role.
3. Send messages in both directions required by the protocol; verify sender badges and request/reply matching.
4. Deliberately attempt an operation requiring a capability or right that was not delegated; it must fail.
5. Create at least one additional derived capability, including a capability transferred over IPC, so the derivation chain is tested rather than only a local slot deletion.
6. Revoke the parent capability's descendants using the exact pinned seL4 CNode revoke semantics. Verify that every old derived copy, including copies held by the services, is no longer invokable.
7. Start a replacement service with a newly created endpoint and a strictly newer generation. Verify that stale endpoint capabilities and stale-generation requests cannot reach the replacement service.
8. Do not reuse the old object's memory or slots until object teardown and capability cleanup have been separately verified.

Important limit: revocation removes derived capabilities; it does not undo an operation that already completed, erase data a service has already read, cancel arbitrary external side effects, or replace a driver-specific DMA/interrupt quiescence protocol. The test report must distinguish capability revocation from application-level cancellation and resource teardown.

## 7. Bounded shared-memory experiment

Use one page-sized frame as the only shared-memory data path. Map that same frame into the two service VSpaces deliberately; do not share their complete address spaces.

The protocol must define:

- which service owns the region at each stage;
- read/write access required by each side;
- fixed region length and checked offset/length arithmetic;
- sequence number and service generation;
- a release/acknowledgement transition before ownership changes;
- behaviour on client crash, server crash, timeout and restart;
- when the contents are cleared before the frame is reused.

No physical address is sent in IPC. No device or DMA mapping is involved. Fuzz the descriptor parser and test zero-length, maximum-length, overflow, out-of-range and stale-sequence descriptors.

## 8. Required test matrix

| Test | Expected result |
|---|---|
| Boot and manifest validation | Exact pinned source/configuration is reported; no floating dependency is silently selected. |
| CSpace separation | Services have distinct CSpace roots; neither can invoke the other's private TCB/CSpace/VSpace capabilities. |
| VSpace separation | A private mapping written by one service is not visible in the other; only the declared shared frame is shared. |
| Minimum-rights delegation | Each service can use its granted endpoint role and cannot exercise undelegated rights. |
| Badge and protocol identity | Server distinguishes the caller by the received badge and validates the protocol generation. |
| Message validation | Wrong version, operation, length, flag, capability count or malformed descriptor is rejected before side effects. |
| Capability transfer | Only the expected capability is installed in the receiver's designated slot; unexpected transfers fail closed. |
| Revocation | All derived copies in the tested derivation chain become unusable after parent revocation. |
| Stale handle and generation | Old service capabilities and old-generation requests cannot address the replacement service. |
| Shared-memory bounds | Out-of-range, overflow and stale-sequence operations are rejected. |
| Service crash/restart | Failure is detected; old authority is revoked; replacement receives fresh objects and a higher generation. |
| Authority negative test | Neither service receives untyped, IRQ-control, device, I/O-page-table, PCI or MMIO capabilities. |
| Queue/backpressure | In-flight work stays within the configured bound; overload returns a defined error rather than consuming unbounded memory. |
| Repeatability | A clean CI build and QEMU run produce a complete evidence bundle; test outcomes are stable across repeated cold boots. |

Every negative test must check both the returned error and the absence of an unintended state change. A log line alone is not a passing security test.

## 9. Implementation sequence

1. **Toolchain gate:** prepare the native, pinned build workspace on a disposable CI runner. Do not install packages or alter Kali without owner approval.
2. **Bootstrap gate:** build the smallest HIOS-owned initial task and record BootInfo, object creation and service start-up. No device authority is delegated.
3. **Isolation gate:** create two services with separate CSpaces and VSpaces; prove private-memory separation.
4. **IPC gate:** add the typed request/reply protocol, badges, notification and malformed-message tests.
5. **Authority gate:** add rights attenuation, capability transfer and revocation/stale-handle tests.
6. **Lifecycle gate:** add bounded shared memory, service fault, restart generation and queue limits.
7. **Review gate:** preserve source identities, configuration, logs, ELF and checksums; review every failed and negative test before deciding whether ADR-0002 can be accepted.

Do not collapse these gates into one large initial implementation. A failing isolation or revocation test blocks further service-framework work.

## 9A. Prototype 0 evidence (2026-12-20)

The first HIOS-owned root-task prototype was merged to `main` by [PR #8](https://github.com/alexalxandrov/HIOS/pull/8), squash commit `f35c954d43f505de7411df8552913f30db7ca5d3`.

- Source: `bootstrap/src/main.c` and `bootstrap/CMakeLists.txt`.
- Pinned build: seL4 17.0.0 kernel commit `62e345c240a15671484530b4e6e069ce266c28d7`; tutorials manifest content lock `default.xml` blob `cd48ebb9026cb44e528be5f20f8e22c4d3f51f86`; tutorials project commit `9fa3ebef81e84e77029373b80a32bb87f884a356`.
- Configuration: x86_64 PC99, one node, `KernelFastpath=OFF`, `KernelIOMMU=OFF`, `KernelMaxNumUntypedCaps=230`.
- CI evidence: [run #25](https://github.com/alexalxandrov/HIOS/actions/runs/50677422023) completed successfully. Native compilation, root-task/kernel ELF checks, simulator launch and the required serial readiness marker all passed.
- Observed serial output: `HIOS_BOOTINFO node=0/1 cnode_bits=16 untyped_slots=95 extra_bytes=1292`, followed by `HIOS_BOOTSTRAP_READY prototype=0 authority=unchanged services=0`.
- QEMU ran until the workflow's 30-second bound and was terminated (timeout exit 124). This is expected for the current infinite yield loop; the test passes because the marker was observed before termination. Post-merge main run [#29](https://github.com/alexalxandrov/HIOS/actions/runs/50678974003) passed the same build/config/QEMU checks on the squash-merge commit; artifact [17387890547](https://github.com/alexalxandrov/HIOS/actions/runs/50678974003/artifacts/17387890547), SHA-256 `93956b9b137cdd269adbf7b63c48cbd634d7203d5953ba99dfc9e24033bf1011`.
- Evidence artifact: [hios-bootstrap-qemu-evidence](https://github.com/alexalxandrov/HIOS/actions/runs/50677422023/artifacts/17387076595), SHA-256 `ab17c60f8d37de31d2ecb76a271a01e025ea0d57bd73365b214cd0b760519202` (retention expires 2027-01-19).
- Build-profile verification: [run #28](https://github.com/alexalxandrov/HIOS/actions/runs/50678294694) passed after capturing the generated CMake cache and config header. It confirms `KernelMaxNumBootinfoUntypedCaps:STRING=230`, `KernelFastpath=OFF`, `KernelIOMMU=OFF`, `KernelMaxNumNodes=1`, and generated `CONFIG_MAX_NUM_BOOTINFO_UNTYPED_CAPS 230` (header `kernel/gen_config/kernel/gen_config.h`, line 146). The live BootInfo reports 95 untyped slots, which is below the configured maximum of 230. Evidence artifact [17386887338](https://github.com/alexalxandrov/HIOS/actions/runs/50678294694/artifacts/17386887338), SHA-256 `978e967ceac0d67a332e7e924a0ad1dcfe1de02bcad6e07eb3ac8d53bcba446b` (retention expires 2027-01-19).

This validates only that the initial user task starts under the disposable QEMU configuration, obtains a non-null BootInfo pointer, passes its current bounded metadata checks and reaches its readiness point. It does **not** validate the meaning or object types/rights of all reported capabilities, live parsing by the host decoder, capability allocation/revocation, service isolation, IPC, service restart, UEFI, DMA/IOMMU, SMP, or physical hardware. Bootstrap gate 2 is therefore only partially complete; gates 3–7 remain unstarted.
## 9B. Host BootInfo decoder property/mutation coverage

The host-side decoder was extended with four deterministic, seeded property/mutation tests in `tests/test_hios_bootinfo.py`:

- 128 generated valid untyped descriptor tables are round-tripped, including mixed RAM/device flags and varied aligned object sizes.
- 512 byte-level mutations of a valid BootInfo frame/extra-data area are checked to ensure malformed input either parses consistently or fails through the public `BootInfoError`, not an unexpected exception.
- 128 generated valid x86 MBMMAP chunks are round-tripped across the 0–50 entry range.
- 512 malformed MBMMAP payloads are checked for bounded, typed failure behaviour.

Host CI [run #31](https://github.com/alexalxandrov/HIOS/actions/runs/50678650004) passed compilation and all **53** unit tests (0.735 seconds), including inventory policy tests. These are deterministic synthetic tests, not fuzzing of live BootInfo or captured hardware data. They do not prove semantic correctness of unobserved capability slots.

The generated profile is now cross-checked by QEMU build-profile run #28 and post-merge main run #29: the CMake cache and generated header both specify 230, while the live root task reports 95 untyped slots. The remaining parser gate is to compare every field the host decoder claims to parse against the live root-task summary or a captured frame before adding any object allocation or capability delegation.



## 9C. Host-only untyped inventory model

A separate pure-Python model is implemented in `tools/hios_untyped_inventory.py`, with its constraints recorded in [UNTYPED-INVENTORY-POLICY.md](UNTYPED-INVENTORY-POLICY.md).

- It maps descriptor index (i) to initial CNode slot `BootInfo.untyped.start + i`.
- It validates descriptor/slot count, descriptor types, size bits, physical alignment, address overflow and physical overlap.
- It classifies `isDevice=true` descriptors as device and excludes them from RAM candidates.
- It ranks non-device candidates by smallest sufficient size, then physical base and slot.

Host CI run #31 and post-merge main run #30 passed all 53 tests, including device exclusion, slot mapping, deterministic candidate ranking and malformed manually constructed inventory checks. This is not a kernel allocator: it does not inspect or mutate seL4 Untyped freeIndex, perform a retype, create a capability or authorize delegation. The separate object-specific QEMU experiment is documented below.


## 9D. One-object retype prototype 1

Prototype 1 was merged to `main` by [PR #9](https://github.com/alexalxandrov/HIOS/pull/9), squash commit `26e86106cd8ce29946c4ec1eb6d82fe3c71422af`. It passed disposable QEMU [run #40](https://github.com/alexalxandrov/HIOS/actions/runs/50680747218), repeat runs [#43](https://github.com/alexalxandrov/HIOS/actions/runs/50681276110) and [#44](https://github.com/alexalxandrov/HIOS/actions/runs/50681582429), and post-merge main [run #45](https://github.com/alexalxandrov/HIOS/actions/runs/50681856107). It performs exactly one successful `seL4_Untyped_Retype` for a 16-byte X64 Endpoint, with no child task or service.

- Selects the smallest BootInfo RAM untyped with `sizeBits >= seL4_EndpointBits`; QEMU selected CPtr 399 / descriptor 83 / sizeBits 11.
- Uses `BootInfo.empty.start` as the destination and verifies the slot is null before retype.
- Checks debug cap tags against the pinned X64 tagged union: null=0, untyped=2, endpoint=4.
- Negative tests: undersized Untyped (`seL4_InvalidArgument`), CNode one bit larger than the source (`seL4_NotEnoughMemory`), device untyped Endpoint creation (`seL4_InvalidArgument`), and occupied destination (`seL4_DeleteFirst`).
- Exactly one Endpoint was created: object size exponent 4 / 16 bytes, destination slot 410. Both readiness markers were observed.
- Build profile: `KernelMaxNumBootinfoUntypedCaps=230`, `KernelDebugBuild=ON`, Fastpath OFF, IOMMU OFF, one node. Live BootInfo had 94 untyped descriptors in this debug build.
- Evidence artifact [17388177650](https://github.com/alexalxandrov/HIOS/actions/runs/50680747218/artifacts/17388177650), SHA-256 `6824439d02ee61cba94c1af8fde9880be29a693bc19f838ce51d521844323683`.

This validates a single object-creation path and selected failure paths only. `seL4_DebugCapIdentify` reveals cap type, not rights or `capFreeIndex`; the experiment does not measure the resulting object physical address. It does not validate child task isolation, IPC, restart, devices, DMA, IOMMU, SMP, UEFI or physical hardware. QEMU's exit 124 is the expected 30-second timeout after marker capture, not a failed test.

Prototype 2 now separately validates child CSpace separation, attenuated Endpoint mint, zero-word IPC and cleanup under a shared VSpace; see [CHILD-TCB-CSPACE-ISOLATION-PLAN.md](CHILD-TCB-CSPACE-ISOLATION-PLAN.md). ADR-0002 remains PROPOSED.

## 9E. Child TCB / CSpace prototype 2 — shared VSpace

Owner-approved implementation is on [feature/child-cspace-one-endpoint](https://github.com/alexalxandrov/HIOS/tree/feature/child-cspace-one-endpoint); PR [#10](https://github.com/alexalxandrov/HIOS/pull/10) is merged into `main` as squash commit `62dcf5f431c75de27c3bfcf81f4c10c134728d89`. Nine native-build + disposable-QEMU runs passed: first end-to-end [#50](https://github.com/alexalxandrov/HIOS/actions/runs/50683266072), six hardened repeats [#56](https://github.com/alexalxandrov/HIOS/actions/runs/50683655953), [#57](https://github.com/alexalxandrov/HIOS/actions/runs/50683898633), [#58](https://github.com/alexalxandrov/HIOS/actions/runs/50684103223), [#59](https://github.com/alexalxandrov/HIOS/actions/runs/50684325368), [#60](https://github.com/alexalxandrov/HIOS/actions/runs/50684508786) and [#61](https://github.com/alexalxandrov/HIOS/actions/runs/50684702572), final PR-head [#63](https://github.com/alexalxandrov/HIOS/actions/runs/50685154973), and same-source repeat [#64](https://github.com/alexalxandrov/HIOS/actions/runs/50685378032). Evidence artifact #64: [17389912269](https://github.com/alexalxandrov/HIOS/actions/runs/50685378032/artifacts/17389912269). Post-merge main run [#66](https://github.com/alexalxandrov/HIOS/actions/runs/50686654407) passed on merge commit `62dcf5f431c75de27c3bfcf81f4c10c134728d89`; evidence artifact [17390671441](https://github.com/alexalxandrov/HIOS/actions/runs/50686654407/artifacts/17390671441).

- Uses three physically distinct non-device RAM untypeds: one for the Endpoint, one for a radix-4 CNode, and one for the TCB.
- Creates a 16-slot child CNode and one TCB. The child CSpace root is configured with a 60-bit zero guard; slot 0 remains null.
- Mints the existing Endpoint into child slot 1 using seL4_CanWrite only. The child sends a zero-word message using TLS-independent seL4_SendWithMRs; the parent receives the expected label, zero badge and zero message length.
- TCB_Configure negative checks reject wrong CSpace root, wrong VSpace root and misaligned IPC buffer. Device untypeds are rejected for both CNode and TCB retype.
- Hardened runs #56–#61 and #63 also verify CNode insufficient-memory rejection, occupied parent destination rejection and exactly one non-null slot across the full child CSpace. Run #64 independently confirms child-to-parent IPC, cleanup/revocation and final readiness markers. Shared VSpace remains an explicit limitation.
- Cleanup suspends the child, deletes its Endpoint cap and parent TCB/CNode caps, then invokes seL4_CNode_Revoke on both object source untypeds. Parent slots return to null and the parent Endpoint remains valid.
- Latest evidence artifact [17389388900](https://github.com/alexalxandrov/HIOS/actions/runs/50684702572/artifacts/17389388900), SHA-256 5b8cc1d8dfd0571986b61c0b45e1c305e2d1e07c1f79ee2c50558158496c4f66.
- Limitations: shared initial VSpace and IPC buffer; no memory isolation, child TLS, service ABI, restart protocol, rights-bit introspection, separate VSpace or hardware validation. The generated TCB object size is 11 bits, equal to the smallest available RAM untyped, so a TCB-specific insufficient-memory case is unavailable in this BootInfo profile.

Next gate: design a distinct VSpace/ASID experiment before calling this a process-isolation or service prototype. ADR-0002 remains PROPOSED.

## 10. Evidence bundle

For every CI run, retain:

- HIOS commit and exact seL4 manifest/project commit IDs;
- toolchain and package versions;
- CMake cache, generated configuration header and relevant compile/link commands;
- kernel and HIOS ELF files or their exact hashes;
- QEMU command line and serial log;
- per-test result, including negative-test evidence;
- source and output checksums;
- an explicit list of skipped tests and unqualified areas.

A passing run must state whether it is only a functional QEMU test, a source-level proof result, or another specific evidence class. Do not combine these categories.

## 11. ADR-0002 acceptance gate

ADR-0002 must remain PROPOSED until:

- the full required test matrix passes in the pinned single-core QEMU configuration;
- the capability derivation/revocation test demonstrates invalidation of copies actually transferred to another service;
- service restart demonstrates a new generation and no reuse of stale authority;
- the message and shared-memory decoders reject malformed input without side effects;
- the owner reviews the architecture, evidence and remaining risks.

Passing this prototype is necessary evidence for the native service model, not sufficient evidence for production security, desktop readiness or a public ABI freeze.

## 12. References

The official seL4 tutorials explain CSpaces and the distinction between a capability and the object it names; CNode copy, mint, delete and revoke; endpoint IPC, message bounds, capability transfer, badges, reply capabilities and notifications. These tutorials are conceptual references, not a substitute for checking every call against the exact pinned 17.0.0 headers and generated configuration:

- https://docs.sel4.systems/Tutorials/capabilities.html
- https://docs.sel4.systems/Tutorials/ipc.html
- https://docs.sel4.systems/Tutorials/libraries-2.html
- https://docs.sel4.systems/Tutorials/untyped.html
- https://docs.sel4.systems/Tutorials/mapping.html

No implementation or ABI decision is made by this document.
