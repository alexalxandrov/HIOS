# HIOS untyped inventory and candidate policy

Status: **PROPOSED HOST-ONLY MODEL — NOT AN ALLOCATOR OR AUTHORITY DECISION**

Related evidence:
- [Pinned seL4 17.0.0 BootInfo audit](SEL4-17.0.0-BOOTINFO-AUDIT.md)
- [Pinned seL4 17.0.0 untyped retype audit](SEL4-17.0.0-UNTYPED-RETYPE-AUDIT.md)
- [Bootstrap/two-service prototype plan](HIOS-BOOTSTRAP-PROTOTYPE-PLAN.md)
- [ADR-0002: native ABI and IPC](../adr/0002-native-abi-ipc.md), still PROPOSED

## Purpose

The initial root task receives a mixed BootInfo.untyped slot range. Every descriptor must be paired with the corresponding initial CNode slot, and device untyped capabilities must remain unavailable to ordinary RAM allocation policy.

The first host-side model is deliberately non-mutating. It produces an inventory and ranks possible RAM candidates for later review. It does not implement a kernel allocator, consume an untyped cap, or create any seL4 object.

## Pinned mapping

For the pinned classic, non-MCS seL4 17.0.0 x86_64 layout:

- BootInfo.untyped is a half-open slot range [start, end).
- Descriptor i corresponds to CNode slot start + i.
- Each descriptor provides paddr, sizeBits, and isDevice.
- The count end - start must equal the descriptor count and remain within the build-specific CONFIG_MAX_NUM_BOOTINFO_UNTYPED_CAPS capacity.
- paddr is physical-address metadata, never a pointer to dereference.
- The range is mixed: isDevice=true descriptors are not RAM allocation candidates.

These semantics are tied to the exact source revision in the BootInfo audit. Do not carry this mapping to MCS, another architecture or a different seL4 release without a new source review.

## Host-only model

tools/hios_untyped_inventory.py provides:

1. build_untyped_inventory(bootinfo): pairs descriptors with their initial CNode slot and validates slot/descriptor count, descriptor types, size bits, physical alignment, address overflow and physical overlap.
2. rank_ram_candidates(inventory, object_size_bits): returns only non-device records whose declared size is at least the requested size, ordered smallest-sufficient first, then by physical base and slot for deterministic output.

The model is pure and non-mutating. It has no access to seL4, CSpace, untyped free-index state, memory maps or hardware. It cannot call seL4_Untyped_Retype, copy/mint/revoke/delegate capabilities or change kernel state.

## Security policy

- **Device untyped caps are always excluded** from RAM candidates, regardless of their sizeBits.
- No physical address is dereferenced or treated as a virtual address.
- A candidate is not a guarantee that a particular object can be retyped. The exact object size, alignment, free-index state, kernel configuration and pinned API must be checked by a future allocator.
- The initial root CNode and global control capabilities remain private to bootstrap.
- This model does not authorize handing any untyped capability to a service.
- No device assignment, bus mastering, DMA, MMIO, IRQ or IOMMU operation is in scope.

## Validation

Host CI [run #31](https://github.com/alexalxandrov/HIOS/actions/runs/50678650004) passed all 53 tests. The inventory tests cover slot-to-descriptor mapping, device exclusion, deterministic candidate ranking, invalid request sizes, inconsistent descriptor counts, duplicate slots, overlapping physical ranges and misaligned manually constructed descriptors. These remain synthetic tests; the QEMU root task does not yet enumerate or validate live capability object types and rights.

A successful host test proves only the Python model's tested behaviour. It does not prove the kernel's live capability objects, rights, untyped free-index state or physical memory safety.

## Next gates

1. Keep the generated build configuration and BootInfo decoder profile synchronized.
2. Review the complete inventory against the pinned source and the observed QEMU BootInfo output.
3. Add a separately reviewed policy for reserving bootstrap metadata and selecting an object-specific untyped cap.
4. Only then design a disposable QEMU test for one harmless object allocation. The test must verify object type, rights, failure behaviour and absence of device authority.
5. Do not introduce child services, capability delegation or a persistent allocator until the single-object test and negative tests pass and the owner reviews the authority graph.

This document does not accept ADR-0002 or freeze a public ABI.
