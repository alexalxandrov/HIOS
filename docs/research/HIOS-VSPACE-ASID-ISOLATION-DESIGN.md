# HIOS VSpace and ASID isolation design

Status: **DESIGN PROPOSAL — NOT ACCEPTED; NO IMPLEMENTATION AUTHORIZED BY THIS DOCUMENT**.
Kernel baseline: seL4 17.0.0, X64, classic non-MCS, single-core, Fastpath OFF, IOMMU OFF.
Pinned kernel commit: `62e345c240a15671484530b4e6e069ce266c28d7`.

## 1. Purpose and boundary

Prototype 2 proves a child TCB with a distinct CSpace and an attenuated Endpoint. Parent and child still share the initial VSpace, code/data/stack and IPC buffer. It is not memory isolation.

This design proposes the next narrow experiment: create one child TCB with a separately constructed x86_64 VSpace, private code/data/stack/IPC mappings and one explicitly shared test page. After that single-child gate passes, extend to two services. It does not approve a permanent process ABI, general allocator, production supervisor, device access, DMA, SMP or physical boot.

## 2. Pinned x86_64 API facts

The following facts were checked against the pinned seL4 source commit above:

- `libsel4/sel4_arch_include/x86_64/sel4/sel4_arch/objecttype.h` declares `seL4_X64_PML4Object`.
- `libsel4/arch_include/x86/sel4/arch/objecttype.h` declares `seL4_X86_PDPTObject`, `seL4_X86_PageDirectoryObject`, and `seL4_X86_PageTableObject`.
- `libsel4/arch_include/x86/interfaces/object-api-arch.xml` defines `seL4_X86_ASIDControl_MakePool`: it consumes an exact 4 KiB non-device Untyped and creates an ASID pool for 1024 VSpaces. It defines `seL4_X86_ASIDPool_Assign`, which assigns an ASID to a Page Directory.
- The same x86 API defines map/unmap operations for PDPT, PageDirectory, PageTable and Page objects. The map operations require an ASID-assigned VSpace and reject kernel virtual addresses, duplicate mappings and incompatible object types.
- `libsel4/sel4_arch_include/x86_64/interfaces/object-api-sel4-arch.xml` identifies the X64 PDPT mapping interface; the top-level VSpace object is PML4.
- `TCB_Configure` on the pinned non-MCS API accepts the child CSpace root, VSpace root, IPC-buffer virtual address and IPC-buffer frame capability. The IPC buffer must be aligned to `seL4_IPCBufferSizeBits` and must not cross a page boundary.
- BootInfo audit records fixed initial CNode slot 5 as ASIDControl and slot 6 as the initial ASID pool for this baseline. These are bootstrap-only authorities.

These are interface facts, not yet a validated end-to-end construction sequence. The implementation must compile against generated headers from the exact pinned build and assert every syscall result.

## 3. Proposed object and authority graph

Bootstrap (initial task):
- retains initial CSpace/VSpace and the minimum ASIDControl authority;
- owns the untyped capabilities used for the experiment;
- creates a dedicated ASID pool from one exact 4 KiB RAM untyped, unless the initial ASID pool is deliberately reused after an explicit capacity/ownership analysis;
- creates a PML4, PDPT, PageDirectory and PageTable hierarchy for the child;
- assigns the PML4 to the pool using the pinned x86 ASID API;
- maps only child-owned frames into the child VSpace;
- configures and starts the child TCB with the new PML4 and a separately mapped IPC buffer;
- delegates only the child's CSpace and Endpoint authority; never delegates untyped, ASIDControl, ASID pool, page-table caps, frame caps for unrelated memory, IRQ or device authority.

Child:
- separate CSpace root (already demonstrated by Prototype 2);
- separate PML4 root and ASID;
- private code, read-only data, writable data, stack and IPC-buffer frames;
- one explicitly shared page only for the shared-memory test;
- no capability to modify the bootstrap VSpace or the peer's private frames/page tables.

Do not give a service a page-table or frame capability merely because its mapping exists. Mapping authority remains in bootstrap for this experiment.

## 4. Address-space layout proposal

Use a deliberately tiny, fixed, low canonical virtual layout for the first test. Exact addresses and page counts must be selected only after comparing the generated ELF program headers, runtime requirements and seL4 kernel virtual range for this build.

Required regions:
1. code: page-aligned, executable, not writable;
2. read-only data: non-writable;
3. writable data/BSS: writable, non-executable;
4. stack: private, writable, non-executable, with an unmapped guard page;
5. IPC buffer: dedicated frame at a page-aligned address satisfying seL4 IPC-buffer alignment;
6. shared test page: separate frame mapped into bootstrap and child, with the minimum rights required by the test;
7. all gaps unmapped.

No identity mapping, blanket copy of the bootstrap address space, arbitrary high-half mapping or inherited kernel mapping is allowed. Do not map the same private frame into both parent and child. Do not map a frame twice into incompatible VSpaces.

## 5. Frame population and ELF/runtime constraints

The current root task is a statically linked C initial task. A child in a different VSpace cannot execute by reusing the parent's function pointer or static stack address.

Before code:
- inspect the final linked bootstrap ELF and linker/program headers from the exact CI build;
- decide whether the child experiment uses a dedicated tiny position-independent test payload, a separately linked child ELF, or carefully copied bootstrap text/data pages;
- document relocation, entry-point, stack ABI, red-zone, TLS, libc and global-data assumptions;
- do not call musl/libc from the child unless a distinct valid TLS/runtime setup is built;
- do not copy arbitrary bootstrap pages or expose parent secrets to the child;
- verify NX/W^X support and the exact VM attributes in generated headers.

Preferred experiment: a tiny standalone child payload with no libc, no TLS and no external relocations, linked for the selected child virtual layout. This avoids treating a root-task C function address as a valid child entry address. Selection remains subject to the ELF inspection.

## 6. ASID pool lifecycle

The pinned API requires a 4 KiB RAM Untyped for `seL4_X86_ASIDControl_MakePool`; each pool contains up to 1024 VSpaces. Do not assume that a new pool is necessary: first inspect the initial ASID pool's available capacity and lifecycle constraints.

The experiment must record:
- source untyped descriptor, physical base and sizeBits;
- whether the initial or dedicated ASID pool is used and why;
- destination CSpace slot and resulting cap tag;
- each VSpace assignment result;
- teardown/reclamation semantics from the pinned kernel implementation.

Do not attempt to revoke/retype the backing untyped while the ASID pool or any assigned VSpace remains live. Do not reuse an ASID or page-table frame until the old TCB is stopped, mappings are removed, ASID/VSpace association is safely dismantled according to the pinned API, and all derived capabilities are accounted for. If the pinned API does not expose a safe teardown path for the experiment, retain the pool/VSpace until the end of the QEMU run and report the limitation rather than inventing one.

## 7. Construction sequence (proposed)

1. Add a host-side design/test model for virtual-region overlap, page alignment, canonical-address bounds, permissions and frame ownership.
2. Inspect exact generated config and linked ELF; record the X64 page-table hierarchy and runtime assumptions.
3. Select non-device untyped sources with sufficient sizeBits and physically distinct ownership; validate destination slots before any retype.
4. Allocate the ASID-pool backing object only if the initial pool cannot safely be reused; call the pinned MakePool API and verify the returned cap.
5. Retype PML4, PDPT, PageDirectory, PageTable and 4 KiB frames from RAM untypeds; do not use device untypeds.
6. Map the paging hierarchy in the exact pinned order; check every syscall result and expected error path.
7. Assign the PML4 to the ASID pool before page mappings that require an assigned VSpace.
8. Map only the child's dedicated payload, data, stack and IPC frames; set W^X permissions; leave guard page unmapped.
9. Configure child TCB with separate CSpace and PML4 root; set entry/stack registers only after all mappings are validated.
10. Start child. It reports a fixed marker over its delegated send-only Endpoint and reads/writes its own canary.
11. Parent verifies IPC and reads its own canary. Child attempts to access an unmapped guard page and a parent-only mapping in separate negative runs; fault handler must capture and classify the fault without allowing the child to continue with corrupted state.
12. Shared-page test is separate: map one designated frame in both VSpaces and verify visibility only there.
13. Stop child, revoke/delete delegated endpoint and TCB/CNode caps, unmap frames and paging structures in a dependency-safe order. Verify parent state and unrelated capabilities remain unchanged.
14. Run repeated clean QEMU boots and publish serial output, ELF, config, source lock, object inventory, syscall results and hashes.

## 8. Validation matrix and acceptance gates

| Test | Required outcome |
|---|---|
| Separate root | Child TCB configured with a PML4 different from initial VSpace |
| ASID | Child PML4 successfully assigned to a valid ASID pool |
| Private code/data | Child executes dedicated payload; parent and child private canaries differ |
| Parent-to-child access | Child cannot access a parent-only virtual mapping |
| Child-to-parent access | Parent-only memory is not mapped in child; guard/unmapped access faults |
| W^X | Code mapping is not writable; writable data is not executable |
| IPC buffer | Dedicated aligned frame is mapped at the configured child IPC address |
| Explicit shared page | Only the designated shared frame is visible in both spaces |
| Capability boundary | Child CSpace contains only explicitly delegated caps; no untyped/ASID/page-table/frame authority |
| Negative syscalls | Wrong cap type, duplicate mapping, unassigned VSpace, kernel VA, misalignment and insufficient memory are rejected as specified |
| Teardown | Child stopped; mappings removed; no stale capability can mutate a later generation |
| Repeatability | At least 10 cold QEMU runs on the same pinned build; all required markers and negative tests pass |

**Acceptance is limited to one isolated child address space in disposable QEMU.** It does not establish production allocator safety, general process isolation, SMP TLB shootdown, DMA/IOMMU isolation, physical hardware readiness or complete HIOS verification.

## 9. Explicit non-goals and blockers

- No persistent general-purpose physical memory allocator.
- No service manager, public IPC ABI or process loader.
- No device/IRQ/MMIO/PCI/DMA capability delegation.
- No SMP; current baseline remains single-core.
- No physical boot, bootloader selection or disk/firmware writes.
- No claim that seL4's verified kernel proof covers this HIOS user-level code.

## 10. Required review questions before implementation

1. Reuse initial ASID pool or allocate a dedicated pool? Show pinned implementation evidence for capacity, assignment and teardown.
2. Which child payload strategy is least complex and least privileged after inspecting the exact ELF?
3. Which page-table objects and mappings are required for the chosen virtual addresses in this X64 build?
4. Can all private frames be allocated without reusing a physical page still mapped in bootstrap?
5. What exact fault endpoint and recovery semantics are required for the unmapped-access test?
6. Can the chosen cleanup sequence safely reclaim the ASID pool and page-table hierarchy, or should this prototype retain them until QEMU exits?

Implementation begins only after this design and its threat boundary are reviewed and ADR-0007 is accepted by the owner.

## 11. Pinned source references

- Kernel source: https://github.com/seL4/seL4/tree/62e345c240a15671484530b4e6e069ce266c28d7
- X64 object types: `libsel4/sel4_arch_include/x86_64/sel4/sel4_arch/objecttype.h`
- x86 object types: `libsel4/arch_include/x86/sel4/arch/objecttype.h`
- x86 object API: `libsel4/arch_include/x86/interfaces/object-api-arch.xml`
- X64 object API: `libsel4/sel4_arch_include/x86_64/interfaces/object-api-sel4-arch.xml`
- Common TCB API: `libsel4/include/interfaces/object-api.xml`
- HIOS BootInfo audit: `docs/research/SEL4-17.0.0-BOOTINFO-AUDIT.md`
- Existing child CSpace experiment: `docs/research/CHILD-TCB-CSPACE-ISOLATION-PLAN.md`
