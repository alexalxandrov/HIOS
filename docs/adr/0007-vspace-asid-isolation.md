# ADR-0007: VSpace construction and ASID ownership

- **Status:** ACCEPTED — owner approval recorded 2026-12-22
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

1. **Reuse the initial ASID pool — preferred for this prototype.** The pinned implementation assigns the first free ASID in the supplied pool (1024 entries, ASID 0 reserved). Final deletion of the matching PML4 cap clears that one ASID mapping. Keep the initial pool cap in bootstrap; do not delegate it.
2. **Create a dedicated ASID pool — not preferred for one child.** It consumes an exact 4 KiB non-device Untyped. Final deletion of the pool cap invalidates every VSpace in that pool, so it introduces broader lifecycle authority and cleanup obligations without a demonstrated benefit here.
3. **Keep sharing the initial VSpace.** Rejected as an isolation milestone; it is useful only for the already completed CSpace experiment.

## Security consequences

- The child must not receive untyped, ASIDControl, ASID-pool, page-table, unrelated frame, IRQ, device, MMIO or DMA capabilities.
- Private frames must not be mapped into both spaces; a distinct PML4 alone is insufficient if frames are aliased.
- Child code must not reuse the parent's function pointer, stack, TLS or libc state. Run #69's exact root-task ELF has TLS, a large BSS and an RWE GNU_STACK declaration; it is unsuitable as a child image. Use a separately linked freestanding payload with no libc/TLS/relocations and explicit R-X/R--/R-W segments.
- A newly retyped PML4 automatically receives kernel-global high-half mappings through `copyGlobalMappings()`; user mappings must avoid the reserved global range. The child VSpace is distinct, but not literally empty.
- W^X, unmapped guard pages, IPC-buffer alignment, an explicit child fault-endpoint CPtr and all syscall error paths must be tested. A pinned-source audit found that seL4 17.0.0 X64 unconditionally clears the user PTE XD bit and exposes no execute permission in the public frame Map API; therefore the accepted W^X requirement is blocked on the stock kernel. The owner explicitly chose to preserve W^X and develop a kernel/libsel4 extension; no RWX prototype exception is authorized. See the [execute-permission audit](../research/SEL4-17.0.0-X64-EXECUTE-PERMISSIONS.md) and [kernel/API extension design](../research/SEL4-X86-64-WX-KERNEL-API-EXTENSION-DESIGN.md). No runtime mapping may claim W^X until the extension enforces execute authority at both frame-cap derivation and PTE creation. On this non-MCS kernel, the fault endpoint is looked up in the child CSpace and must have CanSend plus CanGrant or CanGrantReply; the ordinary send-only application Endpoint is insufficient.
- Final deletion of the ASID-pool cap invalidates the whole pool; final deletion of a matching PML4 cap clears only that VSpace's ASID. PageTable unmap can return `seL4_RevokeFirst` when derived caps remain. If safe reclamation cannot be proven end-to-end, retain paging objects and frames until QEMU exits.
- The single-core prototype does not prove SMP TLB shootdown or microarchitectural isolation.

## Licensing and provenance

No external code is imported. The design references the pinned upstream seL4 source under its existing project licensing and does not copy upstream implementation code.

## Validation required

See the design document's validation matrix. Required evidence includes generated config, exact linked ELF, object inventory, every syscall result, serial markers, negative mapping/fault tests and at least ten cold QEMU runs. No physical hardware, firmware or disk changes are in scope.

## Pinned implementation audit

The source-level lifecycle, mapping and TCB configuration findings are recorded in [the VSpace/ASID design](../research/HIOS-VSPACE-ASID-ISOLATION-DESIGN.md), section 12. In brief: reuse the initial pool is preferred; PML4 creation copies kernel-global mappings; non-MCS TCB_Configure includes a fault-endpoint CPtr whose Endpoint requires send plus grant/grant-reply authority; and ASID-pool destruction is pool-wide. Run #69 now retains the exact root-task ELF and boot-module image. Inspection shows the current root-task ELF is not suitable as the child payload; the design recommends a separate minimal freestanding image. See the exact hashes and program headers in section 12 of the research design.

## Owner decision

The project owner explicitly accepted this ADR on 2026-12-22 with the scope and security boundaries above. Implementation may proceed within this scope. Acceptance does not approve a permanent process ABI, allocator, service manager, SMP, DMA/IOMMU, drivers, physical boot or hardware qualification.
