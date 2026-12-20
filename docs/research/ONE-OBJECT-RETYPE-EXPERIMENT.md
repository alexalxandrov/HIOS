# One-object untyped retype experiment

Status: **IMPLEMENTED IN BRANCH / QEMU VALIDATION PENDING**

Branch: \`feature/untyped-retype-one-object\`

## Goal

Extend prototype 0 with exactly one successful seL4 kernel-object creation in disposable, single-core x86_64 QEMU. The object is an Endpoint. No child task or service is started.

Pinned kernel source: seL4 17.0.0 commit \`62e345c240a15671484530b4e6e069ce266c28d7\`.

## Object and source selection

- Object: \`seL4_EndpointObject\`.
- Pinned X64 object size: \`seL4_EndpointBits = 4\`, therefore 16 bytes.
- The user size parameter for this fixed-size object is zero; \`getObjectSize()\` obtains the fixed size from \`seL4_EndpointBits\`.
- Source: smallest BootInfo untyped descriptor with \`isDevice == 0\` and \`sizeBits >= seL4_EndpointBits\`.
- Source CPtr: \`BootInfo.untyped.start + descriptor_index\`.
- Destination: \`BootInfo.empty.start\`, verified null before any call.
- Destination CNode path: initial thread CNode, \`node_index=0\`, \`node_depth=0\`, matching the pinned tutorials' direct root-CNode invocation pattern.

The experiment selects one source and does not scan/retry after a non-memory error. It does not assume the BootInfo descriptor reveals the live \`capFreeIndex\`.

## Negative checks

1. Request an Untyped object smaller than \`seL4_MinUntypedBits\`. The pinned kernel returns \`seL4_InvalidArgument\` before free-index handling. Verify the destination remains null and the source remains an untyped cap.
2. If a device untyped of sufficient size exists, attempt to create an Endpoint from it. The pinned kernel returns \`seL4_InvalidArgument\`; verify the destination remains null and the source remains an untyped cap. If no qualifying device untyped exists, emit an explicit SKIP marker.
4. After successful Endpoint creation, attempt to retype into the occupied source CNode slot itself. The pinned kernel checks destination emptiness before untyped free-index handling and returns \`seL4_DeleteFirst\`. Verify the endpoint and source capability tags remain as expected. This does not create a second object.

The cap-tag checks use debug-only \`seL4_DebugCapIdentify\`. In the pinned X64 \`structures_64.bf\` declaration order, the tags are null=0, untyped=1 and endpoint=2. The QEMU build explicitly enables \`KernelDebugBuild=ON\`; this is a test configuration, not a release-kernel policy.

## Success conditions

The QEMU log must contain:
- initial BootInfo and CNode slot metadata;
- null destination and untyped source tag checks;
- undersized-Untyped negative test with the exact expected error;
- device-untyped negative test or explicit skip;
- exactly one successful Endpoint retype and endpoint cap-tag verification;
- occupied-destination negative test with \`seL4_DeleteFirst\`;
- \`HIOS_RETYPE_READY objects_created=1 type=endpoint device_authority=unchanged services=0\`;
- \`HIOS_BOOTSTRAP_READY prototype=1 authority=single-endpoint services=0\`.

Any failed assertion emits \`HIOS_BOOTSTRAP_ERROR\`; CI rejects that marker.

## Explicit limitations

- \`seL4_DebugCapIdentify\` reports the cap type, not the internal untyped \`capFreeIndex\`. The experiment does not claim to read that field.
- BootInfo gives the untyped physical base and size but not the post-alignment object address or live free-index. The log records the descriptor, not an invented object physical address.
- The test does not establish general allocation, rollback after successful allocation, revocation, CNode/VSpace isolation, IPC, child-task creation, device access, DMA, IOMMU, SMP, UEFI, or physical hardware readiness.
- The single successful retype permanently consumes one small object from the selected untyped for the lifetime of this disposable QEMU instance. The QEMU VM is discarded after the bounded smoke test.

## Next gate after QEMU passes

Review the exact run log and generated config, then add a separate disposable experiment for a child CNode/TCB with a deliberately restricted capability set. Do not turn this one-object test into a persistent allocator or service manager. ADR-0002 remains PROPOSED.
