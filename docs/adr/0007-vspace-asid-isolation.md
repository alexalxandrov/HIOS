# ADR-0007: VSpace construction and ASID ownership

- **Status:** PROPOSED — owner review required
- **Date:** 2026-12-22
- **Scope:** first isolated child-service experiment on pinned seL4 17.0.0 X64, single-core, classic non-MCS
- **Related:** ADR-0001 (accepted seL4 foundation), ADR-0002 (native ABI/IPC, proposed), ADR-0004 (DMA/IOMMU policy, proposed)

## Context

HIOS Prototype 2 proves a child TCB with a distinct CSpace and an attenuated Endpoint, but parent and child share the initial VSpace, code/data/stack and IPC buffer. The project cannot claim service memory isolation until a child runs under a distinct address-space root with independently mapped private frames.

The pinned x86_64 seL4 API exposes a PML4 VSpace root, x86 PDPT/PageDirectory/PageTable objects, ASIDControl MakePool and ASIDPool Assign. A pool is backed by an exact 4 KiB non-device Untyped and contains up to 1024 VSpaces. The initial CNode audit identifies ASIDControl at fixed slot 5 and the initial ASID pool at slot 6. These details are documented in [the VSpace/ASID design](../research/HIOS-VSPACE-ASID-ISOLATION-DESIGN.md).

## Decision proposal

For the first experiment, retain the initial task as the sole authority owner. Construct one child VSpace with a distinct PML4 and assigned ASID; map a dedicated child payload, private data, stack and IPC-buffer frames; delegate only a send-only Endpoint. Permit exactly one shared test frame, explicitly mapped into both address spaces. Keep all page-table and frame capabilities in the bootstrap.

Do not yet select a permanent process ABI, allocator, service manager, SMP policy, DMA model or physical boot path.

## Alternatives under evaluation

1. **Reuse the initial ASID pool.** Lower object count and avoids a second pool, but capacity and teardown/reuse semantics must be checked against the pinned kernel.
2. **Create a dedicated ASID pool.** Explicit ownership and a fresh pool, but consumes an exact 4 KiB RAM Untyped and introduces lifecycle/reclamation obligations.
3. **Keep sharing the initial VSpace.** Rejected as an isolation milestone; it is useful only for the already completed CSpace experiment.

## Security consequences

- The child must not receive untyped, ASIDControl, ASID-pool, page-table, unrelated frame, IRQ, device, MMIO or DMA capabilities.
- Private frames must not be mapped into both spaces; a distinct PML4 alone is insufficient if frames are aliased.
- Child code must not reuse the parent's function pointer, stack, TLS or libc state. A dedicated minimal payload is preferred pending ELF inspection.
- W^X, unmapped guard pages, IPC-buffer alignment and all syscall error paths must be tested.
- ASID/page-table/frame teardown and reuse are security-sensitive; if safe reclamation cannot be proven from the pinned API, retain objects until QEMU exits.
- The single-core prototype does not prove SMP TLB shootdown or microarchitectural isolation.

## Licensing and provenance

No external code is imported. The design references the pinned upstream seL4 source under its existing project licensing and does not copy upstream implementation code.

## Validation required

See the design document's validation matrix. Required evidence includes generated config, exact linked ELF, object inventory, every syscall result, serial markers, negative mapping/fault tests and at least ten cold QEMU runs. No physical hardware, firmware or disk changes are in scope.

## Owner decision

This ADR remains PROPOSED until the owner reviews the ASID-pool lifecycle, child payload/ELF strategy, mapping hierarchy, fault handling and teardown sequence and explicitly accepts or rejects it.
