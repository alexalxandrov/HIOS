# HIOS resource accounting prototype

**Status:** Bootstrap-integrated prototype on feature/guardian-resource-accounting-prototype. Exact-head host, native/QEMU and UEFI/OVMF validation passed on source SHA `8b2659b788e0c5667bf8d88d25ceea7ef114e070`. The ledger tracks five dimensions for the two user services: TCBs, CSpace capacity, Frames, owned Untyped bytes and four page-table objects per service (PML4/PDPT/PD/PT). The control-plane Supervisor's objects remain outside this ledger. OVMF accepts the two explicitly requested negotiated GOP modes (1920×1080 and 1280×800 fallback) and checks the matching bounded framebuffer plan. Not a general-purpose allocator or production quota manager.

## Scope and live integration

The fixed-capacity, allocation-free ledger tracks two prototype user services (server ID 1, client ID 2) across five resource dimensions:

- **TCB count:** quota 1 for each service; reserved before the service TCB retype.
- **CSpace capacity:** quota 16 slots per service; the full 16-slot CNode capacity is reserved before its CNode retype.
- **Frames:** server quota 6 and client quota 5; each service text, rodata, data, stack and IPC frame is reserved before retype, plus the server-only private frame.
- **Page-table objects:** quota 4 per user service, corresponding to the PML4, PDPT, Page Directory and Page Table retypes in `prepare_service_vspace`. Each reservation precedes the actual retype; usage is released with the rest of the service ledger only after source Untyped revoke.
- **Untyped bytes:** the full size of each distinct service-owned RAM Untyped descriptor is reserved before service object creation. This represents the owned pool footprint, not a byte-precise sum of every typed descendant.

The root Bootstrap now links the ledger into the freestanding executable. Service CNode/TCB/frame creation goes through an accounting wrapper: reserve first, execute seL4_Untyped_Retype, then verify the resulting cap tag. A failed retype rolls back only when the destination is still NULL; if the syscall succeeded but the destination-cap state is uncertain, the reservation is retained and the disposable boot fails closed rather than risking an undercount. During client recovery, the old service is suspended and cleaned up, its source Untyped is revoked, and only then are its counters drained and checked as zero. The same source-pool quota is reserved before the replacement generation is created. Final server/client usage is released only after successful source revoke.

## Contract

- Unknown service IDs and resource kinds fail closed.
- Quotas cannot be lowered below current usage.
- Reserve checks overflow and quota bounds without changing usage on failure.
- Release rejects underflow.
- Query returns quota, usage and remaining amount.
- Calls are serialized by the single root-task lifecycle path; the ledger is not atomic and is not callable by child services.

## Authority and failure boundary

Bootstrap remains the sole owner of service CNode, TCB, Untyped, Frame and VSpace object capabilities. The resident Supervisor receives no allocation, revocation, device, IRQ, MMIO, DMA or ASID authority. Counters are metadata controlled by the trusted root task; they do not grant authority.

A failure during initial service construction is fail-closed and aborts the disposable boot experiment. This increment does not yet provide a recoverable allocator transaction/journal for partial-construction failures, general service admission control, concurrent updates, dynamic service registration, persistent audit, or memory reclamation across a running production system.

## Explicitly outside the current dimensions

The current five counters do not account for the control-plane Supervisor's own TCB, CNode, VSpace/page-table objects, endpoint/notification objects, shared-owner objects, or per-slot occupancy inside the 16-slot CSpace capacity. The Supervisor is intentionally outside the two-user-service ledger; its objects must not be counted as covered by the per-service page-table quota. Other bootstrap/control-owned objects remain for a later resource taxonomy revision. The page-table counter tracks object counts only, not page-table memory in bytes or populated entries. The Untyped byte counter records owned source-pool capacity rather than bytes consumed by each descendant object.

This is stronger than a detached metadata-only ledger because the named TCB, CNode-capacity and frame reservations now bracket actual retype calls and source-pool release follows revoke. It is still not production enforcement and must not be described as a complete seL4 object allocator.

## Validation

The independent C host matrix checks quotas, reserve/release, quota overrun, overflow/underflow, service isolation and query semantics, including the four-object page-table quota. On exact source SHA `8b2659b788e0c5667bf8d88d25ceea7ef114e070`, Resource Accounting passed 289 checks and the Python suite passed 99 tests ([host #51591554724](https://github.com/alexalxandrov/HIOS/actions/runs/51591554724)). The integrated QEMU test checks the full Bootstrap lifecycle and requires HIOS_RESOURCE_LEDGER_PASS with page_tables=tracked, then both user-service ledgers at zero after final revoke; ten independent cold runs passed ([#51591554811](https://github.com/alexalxandrov/HIOS/actions/runs/51591554811), [artifact #17770561329](https://github.com/alexalxandrov/HIOS/actions/runs/51591554811/artifacts/17770561329)). UEFI/OVMF consumed the same exact-SHA Bootstrap artifact; ten cold runs passed, including GOP mode/plan and framebuffer readback ([#51591554857](https://github.com/alexalxandrov/HIOS/actions/runs/51591554857), [artifact #17770840764](https://github.com/alexalxandrov/HIOS/actions/runs/51591554857/artifacts/17770840764)). The Supervisor control plane remains excluded from the two-service ledger.
