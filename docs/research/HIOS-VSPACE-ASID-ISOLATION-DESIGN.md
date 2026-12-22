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

## 12. Pinned implementation audit (2026-12-22)

This section records implementation behaviour checked directly at the pinned kernel commit, not merely API declarations.

### ASID-pool decision

**Preferred for the first single-child experiment: reuse the initial ASID pool in BootInfo slot 6. Do not create a second pool unless a concrete test proves reuse is unavailable.**

Evidence:
- `src/arch/x86/kernel/vspace.c`, `ASIDPool_Assign` decoder: validates that the supplied pool cap matches the live kernel ASID table entry, then scans the pool for the first free ASID, skipping ASID 0. It returns `seL4_DeleteFirst` when all 1024 entries are occupied.
- `performASIDPoolInvocation` records the selected ASID-to-PML4 association in the pool and marks the PML4 cap mapped.
- `src/arch/x86/64/kernel/vspace.c`, initial-task setup: the initial VSpace is inserted into its ASID pool at `IT_ASID`.
- `src/arch/x86/kernel/vspace.c`, `deleteASID`: final deletion of the matching mapped PML4 cap invalidates that ASID and clears only its pool entry.
- `src/arch/x86/object/objecttype.c`, `Arch_finaliseCap`: final deletion of an ASID-pool cap calls `deleteASIDPool`; that function invalidates every VSpace in the pool and removes the pool from the kernel ASID table. Therefore, a pool cap is an authority over the entire pool lifecycle, not a per-child handle.

A dedicated pool would consume an exact 4 KiB non-device Untyped. Its final-cap deletion invalidates every ASID in that pool. This adds no benefit for one child and complicates cleanup. Keep the initial pool cap in bootstrap only; never delegate it to a child. The exact runtime free-slot result must still be recorded and asserted in QEMU.

### Mapping hierarchy and automatic global mappings

- `src/arch/x86/64/object/objecttype.c`, PML4 retype path calls `copyGlobalMappings()` immediately after creating a PML4 object.
- `src/arch/x86/64/kernel/vspace.c`, `copyGlobalMappings` copies the kernel's global PML4 entries from `TLBBITMAP_PPTR` through the end of the PML4. A new child PML4 is therefore not literally empty: it inherits the kernel-global high-half mappings required by this kernel build.
- User payload, data, stack, IPC and shared test mappings must remain in a deliberately selected user range and must not overlap those reserved global entries.
- The user mapping sequence is: assign the PML4 to an ASID; map PDPT into PML4; map PageDirectory into PDPT; map PageTable into PageDirectory; map 4 KiB frames into PageTable. Every operation must be checked for success. The mapping APIs reject unassigned VSpaces and occupied slots.

### TCB configuration and fault endpoint

For this pinned **non-MCS** build, `src/object/tcb.c`, `decodeTCBConfigure` consumes four message words: fault-endpoint CPtr, CSpace data, VSpace data and IPC-buffer virtual address; the three extra capabilities are the CSpace root, VSpace root and IPC-buffer frame. The fault-endpoint CPtr must be designed explicitly in the child's CSpace for fault-reporting tests. A zero fault endpoint is not a substitute for a tested recovery path.

The IPC buffer is validated against the supplied frame capability by `checkValidIPCBuffer`; retain the API's alignment and single-page constraints and test rejection paths.

### Teardown semantics and limits

- Final deletion of the matching PML4 cap calls `deleteASID`, which invalidates and clears that one ASID mapping.
- Final deletion of the ASID-pool cap calls `deleteASIDPool`, invalidating every live VSpace in the pool. The initial pool must remain live for the bootstrap.
- Final deletion of mapped PDPT, PageDirectory and PageTable caps unmaps their paging structures. The x86 PageTable unmap path explicitly returns `seL4_RevokeFirst` if more than one cap exists; teardown must account for all derived caps before unmapping.
- Frame unmap invalidates the translation for the mapped ASID. Do not free/retype a frame until its mapping is removed and all relevant caps are accounted for.
- The first prototype should retain paging objects and frames until QEMU exits if the complete dependency-safe cleanup sequence is not yet proven. It must not destroy or retype the shared initial ASID pool.

### Exact ELF evidence and child-payload decision

The earlier post-merge Prototype 2 run #66 did not retain the linked user ELF. The evidence workflow was extended on this branch and run #69 completed successfully:
- [Run #69](https://github.com/alexalxandrov/HIOS/actions/runs/51169826114), commit `d5bc9233c47bd145b0378e423c3bcf874a3a1cdb`.
- [Artifact 17595156488](https://github.com/alexalxandrov/HIOS/actions/runs/51169826114/artifacts/17595156488), ZIP SHA-256 `2d074d2aa4b4e6ba9d10a2d3d16642da73c48db7404c9760eed642197617dbe2`.
- The native build, ELF-evidence capture, generated-config capture and existing Prototype 2 QEMU checks all passed. QEMU again reported `HIOS_CHILD_READY ... shared_vspace=1 memory_isolation=0` and `HIOS_BOOTSTRAP_READY prototype=2 ...`. This remains CSpace-only evidence.

Exact root-task ELF findings from `readelf -h -l -S -r`:
- `hios-bootstrap.elf` is ELF64 x86-64, statically linked, entry point `0x40b87a`, BuildID `60552fb7943aa1d0d4b9ba4a8c6b9fefe71b7e3b`.
- SHA-256: `fc0d84ab8682a9b7638204e36a263ec8de78ca74d109244d612dd7eb31f2db89`.
- The boot-module image is byte-identical to `hios-bootstrap.elf` in this build (same size and SHA-256).
- LOAD segments: R at `0x400000`; RX at `0x401000` (file/memory size `0x153b2`); RW at `0x417000` (file size `0x89f8`, memory size `0x1150c0`). The RW segment groups `.rodata`, `.eh_frame`, init/fini arrays, `.data`, `__vsyscall` and `.bss`; it is not a W^X-ready split image.
- The ELF has an 8-byte `.tbss` TLS segment and advertises a GNU_STACK with RWE flags. It has no relocations.
- The large BSS, TLS requirement and executable-stack declaration make the current root-task ELF unsuitable as the child payload. Do not copy or reuse its code/data pages as a shortcut.

**Payload recommendation:** build a separate, freestanding child ELF/test image with no libc, no TLS, no external relocations, an explicit entry point and separate R-X code, R-- read-only data, and R-W non-executable data. Give it a private non-executable stack and a dedicated IPC frame. Validate its ELF program headers and SHA-256 in CI before mapping it. This is a design recommendation, not implementation approval.

### Consequence for the next implementation review

The initial-pool option is preferred, subject to a runtime free-ASID assertion. The child payload should be a separate minimal freestanding image, not the existing root-task ELF. Remaining blockers are the fixed user virtual layout against generated kernel configuration, the precise fault-endpoint test/reply policy, and the complete capability-safe teardown order. The source audit was completed before owner approval. The project owner accepted ADR-0007 on 2026-12-22; implementation may proceed within the accepted scope.

Additional fault-path source check:
- `src/kernel/faulthandler.c`, non-MCS `sendFaultIPC`: the kernel resolves the configured fault-endpoint CPtr in the faulting TCB's own CSpace. The cap must be an Endpoint with `CanSend` and either `CanGrant` or `CanGrantReply`; otherwise fault delivery itself becomes a fault and the kernel enters double-fault handling.
- Therefore the ordinary application IPC capability minted with `seL4_CanWrite` is **not sufficient** as the child's fault endpoint. Use a separate, dedicated fault endpoint cap with only the minimum required fault-reply authority (prefer testing `CanSend | CanGrantReply`), placed at a known child CSpace slot. The parent retains the receive side and validates the fault message before replying or terminating the child.
- Negative tests must include: missing fault CPtr, wrong cap type, endpoint without send, endpoint with send but no grant/grant-reply, and a valid fault endpoint that delivers a guard-page fault to the parent. The fault handler must not resume a child after an unclassified or unexpected fault.

## 13. Candidate low-user virtual layout (proposal)

The retained root-task ELF occupies the parent image range beginning at `0x400000`; its last loadable memory byte is below `0x530000`. The child should use a separate low-canonical range so a parent-only mapping can be tested without aliasing the child's own payload.

Candidate child layout, all addresses page-aligned:

| Region | Candidate virtual range | Mapping |
|---|---:|---|
| Child ELF reservation | `0x00600000–0x00610000` | Only the payload's actual PT_LOAD pages; R-X code, R-- rodata, R-W/NX data |
| Guard | `0x006ff000–0x00700000` | Unmapped |
| Child stack | `0x00700000–0x00702000` | Private R-W/NX, 8 KiB |
| Child IPC buffer | `0x00710000–0x00711000` | Private frame, IPC-buffer alignment checked |
| Shared test frame | `0x00720000–0x00721000` | One explicit shared physical frame; parent virtual alias still to be selected after parent runtime/stack mapping audit |
| Parent-only negative-test address | `0x00401000` | Known parent RX code page from the captured root ELF; must remain unmapped in child |

All candidate child addresses are in the low canonical user half and occupy one 2 MiB PageDirectory window (one child PageTable after the upper hierarchy is mapped). The candidate payload window is a bound, not a promise that the eventual ELF fits: CI must reject an image whose PT_LOAD pages exceed it or overlap another region. The parent-only negative test must fault when the child reads `0x00401000`; the parent must remain able to execute its own code.

The pinned PC99 X64 hardware header `include/plat/pc99/plat/64/plat_mode/machine/hardware.h` defines `USER_TOP=0x7fffffffffff` and `PPTR_BASE=0xffffff8000000000`. The captured generated kernel header for this build has `CONFIG_MAX_NUM_NODES=1` and explicitly disables `CONFIG_ENABLE_SMP_SUPPORT`. Therefore `TLBBITMAP_ROOT_ENTRIES=0`, `TLBBITMAP_PPTR=PPTR_BASE=0xffffff8000000000` (PML4 index 511), and `copyGlobalMappings()` copies only PML4 index 511. Every candidate user address above is below `USER_TOP` and has PML4 index 0, so it is outside the automatically copied kernel-global range for this pinned non-SMP configuration. If SMP support is enabled in a future build, the TLB-bitmap reservation and copied range change and must be re-derived from that build's generated configuration; do not carry this address claim across configurations. CI must assert these generated values and fail closed if they change. The parent's actual initial stack/runtime mappings still need to be checked before selecting the parent alias for the shared frame. This is the accepted prototype's candidate layout, not a permanent ABI. The implementation must still validate it against the generated build and actual parent mappings.

## 14. Implementation gate discovered after owner acceptance: X64 NX

The owner accepted ADR-0007, and implementation branch `feature/child-vspace-isolation-prototype` has begun the separate freestanding child-ELF build. Before runtime mapping, the exact pinned X64 leaf mapping implementation was rechecked. `makeUserPTE()` passes literal `0` for the PTE XD bit; the public Page Map API exposes only read/write rights and cache attributes. Therefore the accepted W^X requirement cannot be met by the unmodified pinned seL4 17.0.0 API. The ELF's R-X/R--/R-W program headers and non-executable GNU_STACK do not enforce runtime NX.

The detailed source evidence and choices are in [SEL4-17.0.0-X64-EXECUTE-PERMISSIONS.md](SEL4-17.0.0-X64-EXECUTE-PERMISSIONS.md). No runtime page mapping has been implemented. The child ELF build and validator are image-metadata work only.

The two safe choices are:
1. Preserve W^X and design/review a kernel+libsel4 extension (with a new kernel pin/configuration and new assurance work).
2. Obtain explicit owner approval for a disposable-prototype-only W^X exception, documenting that writable child data/stack/IPC pages are executable and making no W^X claim.

This is a concrete blocker, not an ordinary test failure. The accepted ADR remains accepted; its W^X requirement remains unsatisfied until one of those choices is approved.
