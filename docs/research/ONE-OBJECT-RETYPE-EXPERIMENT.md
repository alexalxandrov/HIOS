# One-object untyped retype experiment

Status: **QEMU VALIDATED — PROTOTYPE 1**

Branch: `feature/untyped-retype-one-object`

## Goal

Extend prototype 0 with exactly one successful seL4 kernel-object creation in disposable, single-core x86_64 QEMU. The object is an Endpoint. No child task or service is started.

Pinned kernel source: seL4 17.0.0 commit `62e345c240a15671484530b4e6e069ce266c28d7`.

## Object and source selection

- Object: `seL4_EndpointObject`.
- Pinned X64 object size: `seL4_EndpointBits = 4`, therefore 16 bytes.
- The user size parameter for this fixed-size object is zero; `getObjectSize()` obtains the fixed size from `seL4_EndpointBits`.
- Source: smallest BootInfo untyped descriptor with `isDevice == 0` and `sizeBits >= seL4_EndpointBits`.
- Source CPtr: `BootInfo.untyped.start + descriptor_index`.
- Destination: `BootInfo.empty.start`, verified null before any call.
- Destination CNode path: initial thread CNode, `node_index=0`, `node_depth=0`, matching the pinned tutorials' direct root-CNode invocation pattern.

The experiment selects one source and does not scan/retry after a non-memory error. It does not assume the BootInfo descriptor reveals the live `capFreeIndex`.

## Negative checks

1. Request an Untyped object smaller than `seL4_MinUntypedBits`. The pinned kernel returns `seL4_InvalidArgument` before free-index handling. Verify the destination remains null and the source remains an untyped cap.
2. Request a CNode whose actual size exponent is exactly one bit larger than the selected untyped block. This is valid in the pinned object-size range but cannot fit; expect `seL4_NotEnoughMemory`, with destination still null and source still untyped. The test is skipped only if the selected source is already at `seL4_MaxUntypedBits`.
3. If a device untyped of sufficient size exists, attempt to create an Endpoint from it. The pinned kernel returns `seL4_InvalidArgument`; verify the destination remains null and the source remains an untyped cap. If no qualifying device untyped exists, emit an explicit SKIP marker.
4. After successful Endpoint creation, attempt to retype into the occupied source CNode slot itself. The pinned kernel checks destination emptiness before untyped free-index handling and returns `seL4_DeleteFirst`. Verify the endpoint and source capability tags remain as expected. This does not create a second object.

The cap-tag checks use debug-only `seL4_DebugCapIdentify`. In the pinned X64 tagged union at `include/arch/x86/arch/64/mode/object/structures.bf`, the tags are null=0, untyped=2 and endpoint=4. These are internal cap tags, not `seL4_ObjectType` values. The QEMU build explicitly enables `KernelDebugBuild=ON`; this is a test configuration, not a release-kernel policy.

## QEMU result — run #40

**PASS** — [GitHub Actions run #40](https://github.com/alexalxandrov/HIOS/actions/runs/50680747218)

- Native x86_64 build, root-task/kernel ELF checks and generated-config evidence all passed.
- CMake cache: `KernelMaxNumBootinfoUntypedCaps=230`, `KernelDebugBuild=ON`, `KernelFastpath=OFF`, `KernelIOMMU=OFF`, `KernelMaxNumNodes=1`.
- Live BootInfo: 94 untyped slots and 65,126 empty CNode slots in this debug build.
- Selected RAM source: CPtr 399, descriptor index 83, physical base `0x1fe08800`, `sizeBits=11`, `isDevice=0`.
- Selected device source: CPtr 316, physical base `0x0`, `sizeBits=20`; Endpoint creation was rejected with `seL4_InvalidArgument`.
- Undersized Untyped: expected/actual `seL4_InvalidArgument` (1); destination stayed null.
- Insufficient memory: requested CNode exponent 12 against source exponent 11; expected/actual `seL4_NotEnoughMemory` (10); destination stayed null.
- Successful Endpoint creation: `seL4_NoError` (0), object exponent 4, size 16 bytes, destination CPtr 410.
- Cap identification: null=0, untyped=2, endpoint=4; all runtime assertions matched.
- Occupied destination: expected/actual `seL4_DeleteFirst` (8); both source and Endpoint cap tags remained correct.
- Readiness markers: `HIOS_RETYPE_READY objects_created=1 type=endpoint device_authority=unchanged services=0` and `HIOS_BOOTSTRAP_READY prototype=1 authority=single-endpoint services=0`.
- QEMU exited with timeout code 124 after the readiness marker, as expected for the root task's permanent yield loop.

Evidence artifact [17388177650](https://github.com/alexalxandrov/HIOS/actions/runs/50680747218/artifacts/17388177650), SHA-256 `6824439d02ee61cba94c1af8fde9880be29a693bc19f838ce51d521844323683`.

## Explicit limitations

- `seL4_DebugCapIdentify` reports the cap type, not the internal untyped `capFreeIndex`. The experiment does not claim to read that field.
- BootInfo gives the untyped physical base and size but not the post-alignment object address or live free-index. The log records the source descriptor, not an invented object physical address.
- Capability rights are not independently enumerated by this experiment; no endpoint capability is delegated to another task.
- The test does not establish general allocation, rollback after successful allocation, revocation, CNode/VSpace isolation, IPC, child-task creation, device access, DMA, IOMMU, SMP, UEFI, or physical hardware readiness.
- The single successful retype permanently consumes one 16-byte Endpoint from the selected untyped for the lifetime of this disposable QEMU instance. The QEMU VM is discarded after the bounded smoke test.

## Next gate

The design-only [child TCB/CSpace isolation plan](CHILD-TCB-CSPACE-ISOLATION-PLAN.md) now records the proposed next experiment. It requires a separate owner approval before implementation, starts with a distinct CSpace but shared VSpace, and does not claim process memory isolation. Do not turn this one-object test into a persistent allocator or service manager. ADR-0002 remains PROPOSED.
