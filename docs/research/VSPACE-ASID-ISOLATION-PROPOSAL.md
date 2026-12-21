# Child VSpace / ASID isolation proposal

Status: **PROPOSED — DESIGN ONLY — NOT OWNER-APPROVED FOR IMPLEMENTATION**

Baseline: standalone seL4 17.0.0, x86_64, classic non-MCS, single-core, `KernelFastpath=OFF`, `KernelIOMMU=OFF`, `KernelMaxNumNodes=1`. Kernel source lock: `62e345c240a15671484530b4e6e069ce266c28d7`.

This note is the next design gate after [the child-TCB/Cspace experiment](CHILD-TCB-CSPACE-ISOLATION-PLAN.md). It does not change ADR-0002, select a public ABI, implement an allocator, or authorize code. The current prototype proves CSpace separation only: parent and child still share the initial VSpace and IPC-buffer mapping.

## 1. Decision boundary

The next experiment should demonstrate **two simultaneously live user address spaces** with distinct PML4 roots and ASIDs, one parent-controlled child TCB, isolated user pages, one narrowly granted IPC endpoint, and a fault endpoint that reports a deliberate unmapped-address access.

The process manager remains the sole authority for:
- non-device Untyped capabilities and kernel-object creation;
- ASIDControl and ASIDPool capabilities;
- each child PML4, PDPT, PageDirectory, PageTable and frame mapping capability;
- the child TCB and child CNode capabilities.

The child receives no Untyped, ASIDControl, ASIDPool, PML4, PDPT, PageDirectory, PageTable, frame-map, IRQ, I/O-port, IOSpace, IO-page-table, device-untyped, MMIO or DMA authority. A different CSpace root is not a substitute for a different VSpace root.

This is an address-space experiment, not a complete sandbox, process manager, executable loader, DMA boundary or production service.

## 2. Pinned-source findings

### 2.1 x86_64 page-table hierarchy and sizes

The pinned x86_64 ABI uses a four-level hierarchy:

```
PML4 root
  └─ PDPT
      └─ Page Directory (PD)
          └─ Page Table (PT)
              └─ 4 KiB frame
```

The relevant object types are:
- `seL4_X64_PML4Object`
- `seL4_X86_PDPTObject`
- `seL4_X86_PageDirectoryObject`
- `seL4_X86_PageTableObject`
- `seL4_X86_4K` for a 4 KiB frame

The pinned x86_64 constants set `seL4_PML4Bits`, `seL4_PDPTBits`, `seL4_PageDirBits`, `seL4_PageTableBits` and `seL4_PageBits` to 12. Each table object and a normal page frame is therefore 4 KiB. Each paging level has a 9-bit index; the page offset is 12 bits.

References:
- [x86_64 object type declarations](https://github.com/seL4/seL4/blob/62e345c240a15671484530b4e6e069ce266c28d7/libsel4/sel4_arch_include/x86_64/sel4/sel4_arch/objecttype.h)
- [x86_64 size and IPC-buffer constants](https://github.com/seL4/seL4/blob/62e345c240a15671484530b4e6e069ce266c28d7/libsel4/sel4_arch_include/x86_64/sel4/sel4_arch/constants.h)
- [x86_64 page-table structures](https://github.com/seL4/seL4/blob/62e345c240a15671484530b4e6e069ce266c28d7/include/arch/x86/arch/64/mode/object/structures.h)

A newly created PML4 is not necessarily an entirely empty physical table: `Mode_createObject()` calls `copyGlobalMappings()` before returning its cap. The intended user mappings remain separate, while the kernel's global mappings are installed as required by the kernel. Do not describe a child VSpace as containing literally no mappings.

### 2.2 ASID pool creation and assignment

The relevant API operations are:
- `seL4_X86_ASIDControl_MakePool`: constructs an ASID pool from an Untyped capability representing exactly one 4 KiB non-device memory object;
- `seL4_X86_ASIDPool_Assign`: assigns an unassigned PML4 root to a pool and gives that VSpace an ASID.

The PML4 must be assigned before it is used as a TCB VSpace root or as the root argument to page-table mapping calls. The pinned kernel finds a free slot in the pool when assigning a root. A root already assigned to a pool is not assignable again.

**Pinned-source discrepancy:** the prose in the ASID MakePool API description says that a pool has space for 1024 VSpaces. The same pinned x86_64 headers define `seL4_ASIDPoolIndexBits = 9`, and the ASID-pool structure contains `2^9` entries (512). Use the exact pinned constants and implementation, not the stale prose count, when sizing or accounting ASID pools. This proposal does not rely on a total system-wide ASID count.

On finalisation of the last mapped PML4 cap, the kernel calls `deleteASID()`, invalidates the ASID/TLB state and removes that VSpace from the pool's lookup array. Finalisation of the last ASID-pool cap calls `deleteASIDPool()`, which invalidates the pool's ASIDs. Therefore, a pool shared by multiple children is manager-lifetime state; do not delete it to retire one child.

References:
- [x86_64 ASID APIs](https://github.com/seL4/seL4/blob/62e345c240a15671484530b4e6e069ce266c28d7/libsel4/sel4_arch_include/x86_64/interfaces/object-api-sel4-arch.xml)
- [ASID pool constants](https://github.com/seL4/seL4/blob/62e345c240a15671484530b4e6e069ce266c28d7/libsel4/sel4_arch_include/x86_64/sel4/sel4_arch/constants.h)
- [ASID cap layout and pool size comment](https://github.com/seL4/seL4/blob/62e345c240a15671484530b4e6e069ce266c28d7/include/arch/x86/arch/64/mode/object/structures.bf)
- [ASID allocation, deletion and invalidation](https://github.com/seL4/seL4/blob/62e345c240a15671484530b4e6e069ce266c28d7/src/arch/x86/kernel/vspace.c)
- [PML4 and ASID-pool cap finalisation](https://github.com/seL4/seL4/blob/62e345c240a15671484530b4e6e069ce266c28d7/src/arch/x86/64/object/objecttype.c)

### 2.3 Mapping API sequence

The pinned API provides these relevant operations:
1. `seL4_X86_PDPT_Map`: map a PDPT into the PML4 root;
2. `seL4_X86_PageDirectory_Map`: map a PD into the PDPT selected by the virtual address;
3. `seL4_X86_PageTable_Map`: map a PT into the PD selected by the virtual address;
4. `seL4_X86_Page_Map`: map a 4 KiB frame into the leaf PT.

The parent must create and retain the mapping caps. The page-structure objects are not given to the child. The child executes in the VSpace installed in its TCB; its CSpace contains no cap with which it could modify that VSpace.

The map calls can fail because the parent level is missing, the root has no ASID, the virtual address is outside the user range, a slot is already occupied, or a mapping cap is already mapped elsewhere. Every return value must be checked. Never treat a successful retype as proof that mapping succeeded.

The corresponding unmap APIs are `seL4_X86_Page_Unmap`, `seL4_X86_PageTable_Unmap`, `seL4_X86_PageDirectory_Unmap` and `seL4_X86_PDPT_Unmap`. The page-table, page-directory and PDPT unmap paths require the mapping cap to be final; otherwise the kernel can return `seL4_RevokeFirst`. These structures must therefore have one tracked mapping-cap lineage with no unaccounted copies at teardown.

References:
- [x86_64 PDPT map/unmap API](https://github.com/seL4/seL4/blob/62e345c240a15671484530b4e6e069ce266c28d7/libsel4/sel4_arch_include/x86_64/interfaces/object-api-sel4-arch.xml)
- [x86 PageDirectory, PageTable and Page map/unmap APIs](https://github.com/seL4/seL4/blob/62e345c240a15671484530b4e6e069ce266c28d7/libsel4/arch_include/x86/interfaces/sel4arch.xml)
- [x86_64 map/unmap implementation](https://github.com/seL4/seL4/blob/62e345c240a15671484530b4e6e069ce266c28d7/src/arch/x86/64/kernel/vspace.c)

### 2.4 TCB Configure, IPC buffer and fault endpoint

The selected configuration is classic non-MCS. Its `seL4_TCB_Configure` operation sets the child's CSpace root, VSpace root, fault-endpoint CPtr and IPC buffer. The x86 path requires the VSpace root to have an ASID. The `fault_ep` argument is a CPtr in the **child's CSpace**, not a CPtr in the manager's CSpace.

The IPC buffer:
- is 1024 bytes in this pinned x86_64 build;
- must be aligned to `seL4_IPCBufferSizeBits`;
- must not cross a page boundary;
- must be backed by a non-device page capability;
- must also be mapped into the child's new VSpace at the specified virtual address.

Use a dedicated child IPC-buffer frame. Do not reuse the parent's active IPC buffer: even where sharing is mechanically possible, it creates concurrent mutable state and is unnecessary for this isolation test.

For the classic non-MCS fault path, the pinned kernel looks up the configured fault CPtr in the child's CSpace and accepts an Endpoint cap only when it has send rights plus either grant or grant-reply rights. If that capability is absent or insufficient, the normal VM fault cannot be delivered through that handler and the thread takes the double-fault path. Use a **separate** fault endpoint from the ordinary request/reply endpoint. The child gets only the minimum cap needed for kernel fault delivery; the manager holds the receiving cap.

References:
- [classic TCB Configure API and IPC-buffer contract](https://github.com/seL4/seL4/blob/62e345c240a15671484530b4e6e069ce266c28d7/libsel4/include/interfaces/object-api.xml)
- [TCB Configure validation and invocation](https://github.com/seL4/seL4/blob/62e345c240a15671484530b4e6e069ce266c28d7/src/object/tcb.c)
- [classic x86 fault-endpoint lookup and rights validation](https://github.com/seL4/seL4/blob/62e345c240a15671484530b4e6e069ce266c28d7/src/kernel/faulthandler.c)
- [x86_64 VM-fault message fields](https://github.com/seL4/seL4/blob/62e345c240a15671484530b4e6e069ce266c28d7/libsel4/sel4_arch_include/x86_64/sel4/sel4_arch/types.bf)

### 2.5 Blocking limitation: x86_64 W^X is not expressible through this API

This is a material limitation of the pinned 17.0.0 x86_64 path.

The public `seL4_X86_Page_Map` API exposes frame read/write rights and `seL4_X86_VMAttributes`. The latter is a cache-policy selection; it does not provide an execute-never bit. In the pinned x86_64 kernel, `makeUserPTE()` sets the PTE `xd` field to `0` unconditionally. The user page-structure entries also use `xd = 0`. On x86, setting XD is how a page is marked non-executable; leaving it zero does not disable execution.

Consequences:
- a code page can be mapped read-only, but it is still executable;
- writable data, stack and IPC-buffer pages are also executable;
- a full per-page W^X policy cannot be enforced through this API/configuration;
- an acceptance test must **not** claim W^X success for this release.

This is a **security blocker for any design requirement that depends on non-executable user data pages**. It must remain explicit in the threat model and in release claims. Resolving it requires a separately reviewed upstream/API/configuration change or a different qualified execution-protection mechanism, plus matching kernel build and assurance evidence. Do not patch the kernel as part of this proposal and do not silently weaken the W^X requirement to make the demo pass.

References:
- [x86 Page Map API](https://github.com/seL4/seL4/blob/62e345c240a15671484530b4e6e069ce266c28d7/libsel4/arch_include/x86/interfaces/sel4arch.xml)
- [x86_64 PTE construction (`makeUserPTE`, XD field)](https://github.com/seL4/seL4/blob/62e345c240a15671484530b4e6e069ce266c28d7/src/arch/x86/64/kernel/vspace.c)
- [x86_64 size and page mapping constants](https://github.com/seL4/seL4/blob/62e345c240a15671484530b4e6e069ce266c28d7/libsel4/sel4_arch_include/x86_64/sel4/sel4_arch/constants.h)

## 3. Proposed authority layout

### Manager CSpace

The manager retains:
- its initial CSpace/VSpace/TCB and the existing initial-task authority;
- the selected non-device Untyped caps;
- ASIDControl and the manager-owned ASIDPool cap;
- the one PML4 cap for each child;
- each child's PDPT, PD, PT and frame mapping caps;
- the child TCB cap and child CNode cap;
- the parent-side endpoint caps used for normal IPC and fault receipt.

No process manager or general allocator is implemented by this proposal. Allocation remains an explicitly controlled test fixture.

### Child CSpace

The child CSpace should contain only:
- one ordinary service Endpoint cap with send-only rights for the current zero-word IPC test;
- one separate fault Endpoint cap with the rights required by the classic fault-delivery path;
- later, only explicitly approved service capabilities required by a test contract.

The child receives no cap to:
- the root CNode or any manager CNode;
- Untyped, ASIDControl or ASIDPool;
- PML4/PDPT/PD/PT objects;
- frame caps or mapping caps;
- the child's TCB or another service's TCB;
- device, interrupt, I/O-port, IOSpace or DMA authority.

The page-table and frame caps remain in the manager's CSpace. Passing a PML4 capability to `TCB_Configure` does not require placing a PML4 cap in the child's CSpace.

## 4. Proposed construction sequence

This is an ordering proposal, not executable code. Every invocation must be checked and recorded in a rollback ledger.

1. **Preflight.** Verify that this is the selected classic non-MCS x86_64 build and the expected generated constants. Check all destination CNode slots are empty. Select only RAM/non-device untyped capabilities. The BootInfo descriptor does not report the live untyped free index; do not calculate successful retype capacity from the descriptor alone. See [the pinned untyped audit](SEL4-17.0.0-UNTYPED-RETYPE-AUDIT.md).
2. **Create or reuse a manager-owned ASID pool.** Call `seL4_X86_ASIDControl_MakePool` using a fresh exact 4 KiB non-device untyped capability. Keep the pool cap manager-only and retain it for the lifetime of all child VSpaces assigned to it.
3. **Create the child PML4 root.** Retype one `seL4_X64_PML4Object` from RAM untyped. Keep its cap only in the manager CSpace.
4. **Assign an ASID.** Call `seL4_X86_ASIDPool_Assign` with the pool and the PML4 root. This must succeed before any page-table map operation or TCB Configure using that root.
5. **Create and map the paging structures.** Allocate one PDPT, one PageDirectory and one PageTable from non-device RAM untyped. Map in order: PDPT into PML4; PD into PDPT; PT into PD. Use a fixed, documented test VA region below `seL4_UserTop`; reject kernel-range, misaligned and overflowing addresses before calling the kernel.
6. **Create private frames.** Allocate separate 4 KiB frames for child code, child data, child stack and the child IPC buffer. Keep at least one unmapped guard page between test regions where the mapping layout permits it. The parent and child must not use the same frame for private data.
7. **Initialize frames safely.** The manager must have a known way to write bytes into newly allocated frames before the child starts. The proposed mechanism is a linker-reserved scratch VA in the manager's existing VSpace: temporarily map a frame there, copy the small position-independent/freestanding test image or initial data, unmap the scratch alias, then map the frame in the child VSpace. **This step is blocked until the current root-task linker map proves the scratch window is reserved and unmapped.** Do not pick an arbitrary high VA or assume it is free. No general ELF loader is implied.
8. **Map child frames.** Map child code with read-only cap rights; map data, stack and IPC buffer with the minimum read/write rights needed. The pinned x86_64 path leaves XD clear, so all these user mappings remain executable; this is the W^X limitation above, not a hidden test pass.
9. **Create child CSpace and TCB.** Keep the two endpoint caps in exact known child slots. Configure the TCB with the child CSpace root, the assigned PML4 root, the child fault-endpoint CPtr, the child IPC-buffer VA and the non-device buffer-frame cap. The IPC buffer page must already be mapped in the child VSpace. Leave the thread suspended until all state has been checked.
10. **Set initial registers and run.** Install a minimal freestanding, position-independent child entry point and stack pointer. The current prototype's no-libc/no-TLS constraint remains in force. Resume only after checking the complete capability and mapping ledger.
11. **Verify IPC and memory separation.** Preserve the existing one-way endpoint test, then execute the address-space and fault tests in Section 6.

### Scratch mapping and image loading are explicit prerequisites

The current child prototype does not provide a general user-image loader, page allocator or dynamic VSpace allocator. A separate VSpace can be constructed without those components, but a runnable child still needs initialized code, stack, data and IPC-buffer pages.

Before implementation, inspect the exact bootstrap link script, ELF segments and currently mapped root VSpace. Record a non-overlapping scratch virtual region and test map/unmap there. Do not infer free virtual addresses from source layout alone. If a safe scratch mapping cannot be established, stop at page-table construction and make image loading a separate design task.

## 5. Teardown and rollback

A child VSpace must not be considered reusable merely because its TCB has stopped.

### Normal teardown order

1. Suspend the child through its manager-owned TCB cap. Prevent any further execution in the child VSpace.
2. Delete the child TCB while the manager still owns all relevant caps. This removes the TCB's internal references to the CSpace root, VSpace root and IPC-buffer frame. Do not try to reclaim a CSpace or VSpace while the TCB still refers to it.
3. Delete the child CNode capability from the manager CSpace, cleaning up the child endpoint/fault-endpoint slots and all remaining child CSpace contents.
4. Unmap every mapped 4 KiB frame from the child VSpace using its tracked mapping cap. Include the child IPC-buffer frame and any explicit shared pages.
5. Unmap the PageTable, then the PageDirectory, then the PDPT. Table caps must be final at unmap time; `seL4_RevokeFirst` means a capability copy remains and teardown must stop until that lineage is resolved.
6. Delete the final manager-held PML4 cap. The pinned x86_64 finalisation path calls `deleteASID()` for a final mapped PML4 cap, invalidating the ASID and removing the VSpace from the pool.
7. Revoke the dedicated source Untyped capabilities only after all derived objects/caps are gone. Follow the audited untyped reset semantics; never infer a live free index from the BootInfo descriptor. Do not return physical pages to a future allocator until all mappings and derivation caps have been accounted for.
8. Keep the manager's ASIDPool until every child assigned to it is retired. Deleting the final pool cap invalidates the pool's ASIDs; it is not a per-process cleanup operation.

### Failure handling

- Do not resume a child after any partial construction failure.
- Record every successful retype, ASID assignment, map, cap mint and TCB configuration in a per-child ledger.
- Roll back only completed operations, in reverse dependency order.
- If an unmap fails, returns `seL4_RevokeFirst`, or the final ASID removal cannot be established, keep the child suspended and quarantine the affected frames and page-table objects. Do not reuse the memory.
- A failed cleanup is a resource leak requiring diagnosis, not permission to continue.
- Test failure injection after every allocation, ASID assignment, page-table map, frame map, CNode operation and TCB configuration boundary.

## 6. Acceptance matrix for a future Prototype 3

All tests run on disposable single-core QEMU with the exact pinned kernel/configuration. These tests qualify only this prototype and configuration.

| Gate | Required observation | Status before implementation |
|---|---|---|
| Distinct roots | Parent and child have different PML4 objects; child root assigned through the manager's ASID pool | Not tested |
| Distinct address spaces | Same user VA resolves to different private physical frames/data in parent and child | Not tested |
| Parent-private memory | Child access to a parent-only VA produces a VM fault delivered to the expected fault endpoint | Not tested |
| Fault decoding | Parent checks VMFault type, faulting IP and address; no handler-cap double fault | Not tested |
| IPC boundary | Existing send-only child-to-parent Endpoint test still passes; no receive right is added to that cap | Existing CSpace prototype only |
| Capability absence | Child CSpace contains no Untyped, ASID, page-table, frame-map or device authority; negative invocations fail as expected for the pinned API | Not tested |
| Shared-page allowlist | If shared memory is later added, only a documented frame is mapped into both VSpaces with the declared rights | Not tested |
| Read/write rights | Code frame is read-only; private data/stack/IPC frames have only required read/write rights | Not tested |
| W^X | **Not available on the pinned x86_64 17.0.0 mapping path. Must not be marked passed.** | **BLOCKED** |
| ASID retirement | Retiring one child removes its VSpace/ASID without deleting the manager's shared pool | Not tested |
| No residual mappings | After teardown, no child frame or table remains mapped; final PML4 deletion retires its ASID | Not tested |
| Safe memory reuse | Untyped revoke/reset and a later controlled retype prove no stale mapping or cap remains | Not tested |
| Rollback | Fault-injection after every construction step leaves no runnable partial child; uncertain resources remain quarantined | Not tested |
| Multiple children | Two independent child roots can run concurrently (or under the single-core scheduler) without private-page crossover | Not tested |

The VM-fault payload on this baseline exposes the faulting instruction pointer, fault address, prefetch-fault indicator and fault status. Use the generated x86_64 VMFault accessors from the pinned libsel4 headers; do not hard-code message-register indices without checking the generated interface.

## 7. Open questions / blockers before implementation

1. **Execute-disable support:** can HIOS accept the explicit no-W^X limitation for a disposable research prototype, or is an upstream/API change required before any untrusted service runs? The answer must be owner-approved; this note does not downgrade the requirement.
2. **Root scratch window:** which linker-reserved virtual range can the bootstrap use to initialize fresh frames, and what evidence proves it is unmapped in the parent VSpace?
3. **Service image format:** should the first child test use one compiled freestanding position-independent code page, or should a separate image-loader design precede it? No general ELF parser is implied.
4. **Resource reservation:** which exact live non-device untyped slots can supply the ASID pool, PML4, PDPT, PD, PT and four private frames? BootInfo size descriptors alone do not reveal each live cap's free index.
5. **ASID accounting:** add a pinned test which assigns two roots into one pool, rejects double assignment of a root, retires one root and successfully assigns a fresh root without disturbing the other.
6. **Fault endpoint:** test the classic non-MCS fault endpoint cap rights and parent receive/reply sequence end-to-end.
7. **Address-space layout:** define a small, collision-free user VA region for the test and validate all mapping indexes, alignment and bounds.
8. **MCS / SMP:** explicitly out of scope. Do not carry this design to MCS, x86 SMP or a different seL4 revision without a separate API/lifecycle/source audit.

## 8. Security consequences

Positive:
- Parent and child user mappings become separate; a compromised child cannot read/write the parent's user pages merely by reusing the same virtual address.
- Manager-only page-table and Untyped caps prevent the child from mapping arbitrary physical memory or minting new kernel objects through the intended CSpace boundary.
- The fault endpoint gives the manager a concrete signal for an unmapped-address attempt.

Residual:
- This does not defend against the x86 microarchitectural/timing-channel limitations already recorded in the HIOS threat model.
- It does not isolate DMA or device bus masters; no device authority is included.
- It does not prove the service image loader, process manager, ABI, memory allocator or complete HIOS system.
- The lack of per-page execute-disable means data and stack pages remain executable under this pinned kernel path. A separate decision is required before treating child VSpaces as the production security boundary for untrusted code.

## 9. Source and provenance

All kernel/API claims above are tied to the exact kernel commit in the HIOS source lock:
`62e345c240a15671484530b4e6e069ce266c28d7`.

Primary sources:
- [generic TCB object API](https://github.com/seL4/seL4/blob/62e345c240a15671484530b4e6e069ce266c28d7/libsel4/include/interfaces/object-api.xml)
- [x86 object API: PageDirectory, PageTable and Page](https://github.com/seL4/seL4/blob/62e345c240a15671484530b4e6e069ce266c28d7/libsel4/arch_include/x86/interfaces/sel4arch.xml)
- [x86_64-specific object API: PDPT and ASID](https://github.com/seL4/seL4/blob/62e345c240a15671484530b4e6e069ce266c28d7/libsel4/sel4_arch_include/x86_64/interfaces/object-api-sel4-arch.xml)
- [x86_64 sizes and limits](https://github.com/seL4/seL4/blob/62e345c240a15671484530b4e6e069ce266c28d7/libsel4/sel4_arch_include/x86_64/sel4/sel4_arch/constants.h)
- [x86 ASID implementation](https://github.com/seL4/seL4/blob/62e345c240a15671484530b4e6e069ce266c28d7/src/arch/x86/kernel/vspace.c)
- [x86_64 VSpace mapping implementation](https://github.com/seL4/seL4/blob/62e345c240a15671484530b4e6e069ce266c28d7/src/arch/x86/64/kernel/vspace.c)
- [x86_64 object finalisation](https://github.com/seL4/seL4/blob/62e345c240a15671484530b4e6e069ce266c28d7/src/arch/x86/64/object/objecttype.c)
- [classic fault IPC](https://github.com/seL4/seL4/blob/62e345c240a15671484530b4e6e069ce266c28d7/src/kernel/faulthandler.c)

HIOS context:
- [current child CSpace prototype](CHILD-TCB-CSPACE-ISOLATION-PLAN.md)
- [pinned BootInfo audit](SEL4-17.0.0-BOOTINFO-AUDIT.md)
- [pinned untyped retype audit](SEL4-17.0.0-UNTYPED-RETYPE-AUDIT.md)
- [current engineering handoff](../STATUS.md)
- [architecture boundary](../ARCHITECTURE.md)
- [HIOS threat model](../THREAT_MODEL.md)

No external source code has been imported. This document is a source-based design proposal only; no kernel, bootstrap, test, workflow or hardware files were changed.
