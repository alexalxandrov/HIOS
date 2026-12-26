# HIOS X86-64 W^X kernel/API extension design

Status: **PARTIAL X64 PATCH PROTOTYPE — STRONG W^X NOT YET ESTABLISHED**

Target kernel base: seL4 17.0.0, commit `62e345c240a15671484530b4e6e069ce266c28d7`.

Owner decision: preserve W^X; do not introduce a prototype-only RWX exception. This design is the selected direction under ADR-0007.

## 1. Problem statement

The pinned X86-64 user-page mapping path constructs leaf PTEs with XD cleared unconditionally. The public `seL4_X86_Page_Map` operation accepts `seL4_CapRights_t` and cache attributes, but the current rights type has no execute permission. Consequently, a writable mapping is also executable on this kernel.

The relevant pinned implementation is `src/arch/x86/64/kernel/vspace.c:makeUserPTE()`. The X86-64 frame-cap representation is in `include/arch/x86/arch/64/mode/object/structures.bf`; the frame cap currently contains `capFVMRights`, `capFIsDevice`, and four padding bits in its second word.

## 2. Security objective

For every user leaf mapping, the kernel must enforce:

- executable mappings are never writable;
- writable mappings are never executable;
- read-only executable mappings are permitted;
- read-only non-executable mappings are permitted;
- writable non-executable mappings are permitted;
- a caller cannot gain execute permission by passing a Map argument that exceeds the authority of its frame capability;
- a derived frame capability may attenuate execute authority, and cannot amplify it;
- unmap/remap and mapping updates must preserve the same checks;
- parent and child address spaces receive independent PTE permissions.

This is a per-mapping permission model. It does not claim protection against speculative execution, cache side channels, DMA, or writable aliases outside the kernel's managed user mappings.

## 3. Candidate permission representation

The design must distinguish two things:

1. **Authority carried by the frame capability.** This is the maximum permission that can be granted when the frame is mapped.
2. **Permissions requested for a particular mapping.** These are a subset of the frame capability's authority.

The current frame capability stores read/write authority in `capFVMRights`. The X86-64 frame-cap bitfield has four currently unused padding bits, so one candidate is a `capFExecute` bit. The Map invocation also needs an execute request bit. The kernel must reject an executable request if the frame capability lacks execute authority.

The public generic `seL4_CapRights_t` currently has four fields (GrantReply, Grant, Read, Write), and its shared bitfield is used beyond X86. Extending that generic type is an API/ABI change with cross-architecture consequences. Do not silently repurpose padding or change the constructor signature until all users and generated interfaces have been audited.

Candidate API shapes to compare:

- Extend `seL4_CapRights_t` with an Execute bit, with a compatibility plan for existing four-argument constructors and all architectures.
- Add an X86-specific mapping-rights type and a corresponding capability attenuation mechanism, avoiding an accidental generic API change but requiring careful integration with CNode Mint/Copy semantics.

A design is not complete until capability derivation can attenuate execute authority. A Map-only boolean is insufficient.

## 3a. Confirmed pinned-source details

The follow-up audit narrowed the implementation points:

- `include/arch/x86/arch/64/mode/object/structures.bf` defines the X64 `frame_cap`. Its second word currently stores `capFVMRights` (2 bits), `capFIsDevice` (1 bit), and four padding bits. One padding bit is available for a frame-cap execute-authority flag without changing the cap's overall word size.
- `src/arch/x86/object/objecttype.c:Arch_maskCapRights()` handles frame-cap derivation. It currently applies `maskVMRights()` to `capFVMRights` and returns the updated frame cap. This is the natural place to attenuate a new `capFExecute` bit using the new execute bit in `seL4_CapRights_t`.
- `src/arch/x86/kernel/vspace.c:maskVMRights()` currently derives only read/write mapping rights. The X86 frame Map decoder reads the caller's rights mask, reads `capFVMRights`, and calls `maskVMRights()` before constructing the mapping. Execute authority/request must be checked alongside this path, not inferred from `vm_rights_t`.
- `src/arch/x86/64/object/objecttype.c` creates small, large and huge frame caps with `capFVMRights=VMReadWrite` and `capFIsDevice=deviceMemory`; all frame-cap constructors must initialize the new execute-authority field explicitly.
- The X64 frame-cap layout has room for the authority bit, but the public `seL4_CapRights_t` layout and generated `seL4_CapRights_new` interface are shared. Adding Execute there has cross-architecture API consequences. The implementation must settle a compatibility strategy and audit every architecture before changing the shared bitfield.

These findings establish feasible storage and enforcement points; they do not yet settle the authority default for newly retyped frames, the public constructor compatibility strategy, or the formal proof impact.

## 3b. Rights-word and CNode derivation path

The pinned sources confirm that the generic rights object is represented as a single machine word: `include/api/types.h` implements `rightsFromWord()` by assigning `seL4_CapRights_t.words[0]`, while `wordFromRights()` masks the value with `MASK(seL4_CapRightsBits)`. The current shared bitfield in `libsel4/mode_include/64/sel4/shared_types.bf` allocates four low bits to GrantReply, Grant, Read and Write, with the remaining 28 low-word bits and upper word reserved as padding.

The CNode path is also confirmed: `src/object/cnode.c` obtains the rights mask from the syscall word for both CNode Copy and Mint, calls `maskCapRights()`, and then derives the resulting capability. For architecture frame caps, `src/object/objecttype.c` dispatches to `Arch_maskCapRights()`. This makes the generic rights word the natural propagation channel for Execute authority, but changing the generated shared bitfield also changes the generated `seL4_CapRights_new` constructor signature from four to five parameters.

Compatibility alternatives that must be evaluated before implementation:

1. **Extend generic `seL4_CapRights_t`:** add an Execute field in the existing padding, update generated bit-count/constructor/getter, and migrate all in-tree call sites. This is the cleanest single rights model for both CNode derivation and Page Map, but it is a public source/API change and must be explicitly versioned.
2. **Keep the generic four-field API and add X86-specific raw-rights helpers:** preserve the old constructor and ordinary API, but provide X86-specific Copy/Mint/Map helpers that encode the execute bit in a reserved rights-word bit. Ordinary legacy Copy/Mint masks would deliberately clear Execute. This reduces source breakage but adds architecture-specific wrappers and risks divergence between generic and X86 rights semantics.
3. **Map-only Execute argument plus separate capability attenuation mechanism:** not preferred. It creates a second authority channel and is harder to reason about consistently than one rights word.

Current recommendation for review: prefer option 1 for HIOS if the compatibility break is accepted and fully migrated in the pinned tree. It avoids split generic/X86 authority semantics. Do not implement until the generated interface, every in-tree call site, tutorial build glue and all affected architectures have been enumerated. The 64-bit rights object remains one machine word, so adding one low-word bit does not by itself enlarge the syscall argument or rights-object storage; the generated constructor/API change is the primary compatibility concern.

## 3c. Cross-architecture layout audit

The Execute authority storage cannot be added blindly to the common X86 frame-cap code:

- X86-64 frame caps have four padding bits in the second word, as noted above.
- X86-32 frame caps do not have an equivalent free bit in the same layout: their fields occupy the available positions, with only one padding bit in each word and a different split layout.
- ARM64 frame caps have six padding bits; RISC-V64 has fifteen. These are not evidence that those architectures already enforce the proposed Execute semantics.
- `src/arch/x86/object/objecttype.c:Arch_maskCapRights()` is shared by X86-32 and X86-64. Any new `capFExecute` getter/setter must therefore be guarded by the actual build architecture or moved into mode-specific helpers. An unconditional X64 field access would break the X86-32 build.
- X86 EPT mappings are a separate path in `src/arch/x86/kernel/ept.c`; the HIOS X64 user-VSpace W^X change must not accidentally claim or alter guest-EPT execute semantics.

This strengthens the case for keeping the initial change explicitly X86-64-only and compiling a configuration matrix that includes at least the selected PC99 X64 profile plus an X86-32 compile check for shared source compatibility. ARM and RISC-V should either reject unsupported Execute-right requests or receive separately designed semantics; silently ignoring the new bit is not acceptable.

## 4. Kernel enforcement path to audit and modify

Before implementation, trace the exact pinned call chain from generated syscall stub through the X86 page invocation decoder to PTE creation. The patch must cover:

- frame-cap creation/retype defaults;
- frame-cap copy/mint/rights masking and derivation;
- frame-cap finalization and mapping metadata;
- Map invocation argument decoding;
- conversion from frame-cap authority plus requested mapping rights to effective execute permission;
- `makeUserPTE()` and all user leaf-PTE creation/update paths;
- large-page mappings, if enabled by the selected configuration;
- any alternate mapping paths (including EPT, IOMMU, kernel mappings and IPC-buffer setup) so the X86-64 change does not accidentally alter unrelated permissions.

The XD bit must be set for non-executable user leaf mappings and clear only for mappings with explicit execute authority and request. Upper-level paging entries must not accidentally override the intended leaf restriction. The design must check CPU NX support and the kernel's existing NXE setup assumptions.

## 5. Required invariants and negative tests

At minimum, the kernel/API test matrix must establish:

| Frame-cap execute authority | Requested mapping | Expected |
|---|---|---|
| absent | read-only, non-executable | success; XD=1 |
| absent | writable, non-executable | success; XD=1 |
| absent | executable | reject |
| present | read-only, executable | success; XD=0 |
| present | writable, non-executable | success; XD=1 |
| present | writable + executable | reject |
| attenuated child cap | executable | reject |
| attenuated child cap | read-only, non-executable | success; XD=1 |

Also test:
- remapping an existing frame with changed execute permission;
- unmap followed by remap;
- capability copy/mint attenuation and attempted amplification;
- IPC-buffer frame mappings;
- code, rodata, data, stack, shared page and guard page in a distinct child VSpace;
- parent-private page access from child and child-private page access from parent;
- execution attempt from writable data/stack/IPC pages faults;
- execution from read-only code page succeeds;
- writable data remains writable but non-executable;
- no writable executable aliases of the same physical frame across either address space.

The QEMU test must inspect effective page-table entries or use controlled execution-fault probes. ELF program-header validation alone is not evidence of runtime W^X.

## 6. Formal assurance and provenance

The modified kernel is a new HIOS kernel revision, not the unchanged upstream seL4 17.0.0 binary. Existing upstream proof results do not automatically prove the modified kernel.

Required assurance work:
- keep the upstream kernel pin and patch series reproducible;
- identify all modified C, bitfield, API XML, generated interface and proof sources;
- determine which Isabelle theories and C refinement proofs are affected;
- run the relevant proof targets on the exact modified source;
- record resource-limit stops separately from theorem failures;
- do not claim full seL4 verification unless the modified implementation is covered by the corresponding proof chain;
- add focused proof obligations for capability attenuation and the W^X invariant if the existing proof framework does not cover them.

## 7. Implementation sequencing

1. Complete source audit of frame-cap layout, rights masking, Map invocation decoding, PTE creation and all alternate X86 mapping paths.
2. Select and document the public API shape and compatibility impact.
3. Create a reproducible patch against the exact pinned kernel commit and a matching libsel4 API update.
4. Build kernel and HIOS root task on hosted GitHub Actions.
5. Add kernel-level negative tests for rights escalation and RWX.
6. Add the ADR-0007 child-VSpace QEMU experiment only after the kernel enforces the new permission model.
7. Run at least ten cold QEMU boots and preserve logs, ELF metadata, page-table evidence and checksums.
8. Run the affected formal proof targets and publish an explicit assurance statement.

## 8. Non-goals

This extension does not introduce a general process ABI, dynamic loader, user-mode allocator, service manager, SMP policy, DMA isolation, IOMMU policy, device drivers or physical-hardware qualification.

## 9. Current status

No kernel code has been changed. No execute permission is currently enforced by the pinned kernel. The separate child ELF remains a build artifact only and is not loaded or executed. The design remains open until the capability attenuation and public API shape are resolved by source audit.


## 3d. Boot-time executable authority and frame-cap defaults (follow-up audit)

The pinned X86-64 boot path exposes an additional compatibility requirement:

- `create_mapped_it_frame_cap(..., bool_t executable UNUSED)` explicitly ignores its `executable` argument in `src/arch/x86/64/kernel/vspace.c`.
- The helper `create_it_frame_cap()` currently creates initial-task frame caps with `VMReadWrite`; the executable property is not retained in the cap.
- The same boot helper is used for the initial task's ELF image, while `src/kernel/boot.c` creates the initial IPC-buffer and BootInfo frame caps by passing `executable=false`. Those non-code mappings must remain non-executable after the extension.
- The X64 frame-cap constructors used for newly retyped small, large and huge frames currently initialize only `capFVMRights` and `capFIsDevice`. An execute-authority bit must be initialized explicitly at every constructor, including boot-created caps.

Therefore the extension cannot be implemented only in the ordinary Page Map syscall. It must also update the boot-time initial-task mapping path so ELF executable segments receive the intended execute permission, while the IPC buffer, BootInfo, data, stack and other non-code frames remain XD. The existing `executable` parameter is an intended integration point, but the pinned X64 implementation currently marks it UNUSED.

### Authority default remains an explicit design gate

The frame-cap execute-authority default for retyped RAM is **not decided**. Two superficially simple defaults both have costs:

- Default execute authority on every non-device RAM frame preserves the ability of a trusted loader to map code, but any holder of an unattenuated frame cap can request execution. Capability delegation must reliably remove execute authority from ordinary services.
- Default no execute authority is safer for ordinary data frames, but the current API has no reviewed operation that can safely promote a populated frame to executable after code loading. A Map-only flag would improperly create execute authority from nothing.

The design must specify the trusted code-loading transition, including how writable aliases are removed before executable authority is granted. A future API must not let an existing writable cap coexist with a newly granted executable alias to the same physical frame.

## 3e. Physical-frame alias invariant (not just per-PTE W^X)

Rejecting a single mapping that requests Write+Execute is necessary but not sufficient for the stronger HIOS invariant. Two different frame capabilities may refer to the same physical frame region; if one can create a writable mapping and another an executable mapping, each PTE can individually satisfy W^X while the physical page still has a writable+executable alias pair.

The implementation must choose and prove one of these models before coding:

1. **Capability-authority partition:** the kernel ensures a physical frame cannot have writable authority and executable authority simultaneously across derived caps. This requires a sound derivation/retype model and a way to transition a frame from writable to executable only after writable descendants and mappings are revoked.
2. **Kernel-tracked alias exclusion:** maintain enough physical-frame mapping/authority metadata to reject executable mappings while any writable alias exists, and reject writable mappings while any executable alias exists. This is a broader kernel change with concurrency, revocation, large-page overlap and lifecycle implications.
3. **Explicitly weaker claim:** enforce W^X per individual PTE only and state that physical-frame alias exclusion is not guaranteed. This does not satisfy the current stronger ADR-0007 design statement and therefore cannot be silently substituted.

Current status: unresolved design gate. No claim is made that per-PTE XD alone proves alias-safe W^X.


## 6a. Pinned l4v refinement-source impact audit

The pinned l4v source at `12c300e75bb0ca0c82f76496fafacd7e614c0aba` confirms that the change crosses the abstract Haskell model, generated C representation and X64 C-refinement layer. This is not a kernel-C-only patch.

Confirmed locations and implications:

- `spec/haskell/src/SEL4/API/Types.lhs`: `rightsFromWord` currently decodes exactly four low-word bits into `CapRights`; `wordFromRights` is its inverse. Adding Execute requires updating this model and its word round-trip properties.
- `spec/haskell/src/SEL4/Object/ObjectType.lhs`: architecture-specific capability derivation and `maskCapRights` are delegated to the architecture module. The X64 abstract frame-cap model and its rights masking must gain the same execute-authority semantics as C.
- `proof/crefine/X64/SR_lemmas_C.thy`: `cap_rights_from_word_canon` and `cap_rights_from_word` explicitly describe the four rights bits; `cap_rights_to_H_from_word` proves the C-to-Haskell rights conversion. These definitions/lemmas must be extended consistently.
- `proof/crefine/X64/CSpace_C.thy`: `maskCapRights_cap_cases`, `maskVMRights_spec`, `frame_cap_rights`, `Arch_maskCapRights_ccorres` and the bitfield-to-boolean lemmas cover rights masking and frame-cap correspondence. They are direct proof touchpoints for execute-right attenuation.
- `proof/crefine/X64/Wellformed_C.thy`: the C frame-cap lift maps the current C fields into the abstract `PageCap`. The new execute-authority bit must appear in the C/abstract relation and the cap well-formedness constraints.
- `proof/crefine/X64/VSpace_C.thy`: the current `makeUserPTE_spec` explicitly fixes `pte_CL.xd_CL = 0`. This postcondition must be changed to relate XD to the new executable mapping permission; downstream VSpace correspondence lemmas must then prove the same relation.
- `proof/crefine/X64/Arch_C.thy` and the X64 CSpace/refinement theories contain the mapping/unmapping and capability-state correspondence obligations that can be affected by new frame-cap state and permission checks.

This audit establishes the formal work is wider than adding a field and setting PTE XD. At minimum, the abstract `CapRights` and X64 `PageCap` models, word conversion, capability masking, C/abstract cap relation, PTE specification, and relevant C/refinement correspondence must move together. The existing upstream proof result does not cover any such modified source until these obligations are rebuilt and proved.

The exact first implementation patch should therefore be prepared as a coordinated kernel + libsel4 + l4v change set, with generated interfaces regenerated from source definitions rather than hand-edited. No source patch has been applied yet.


## 6b. Candidate physical-frame W^X transition using MDB revocation

A further source trace identifies a possible way to avoid a global per-page alias database. This is a **candidate requiring formal and implementation validation**, not an approved implementation claim.

### Pinned-source facts

- X86 frame-cap map state (`capFMappedASID`, `capFMappedAddress`, `capFMapType`) is stored in each capability. The Page Map decoder rejects remapping a mapped frame cap to a different address, but this is per-cap state.
- `Arch_deriveCap()` falls through to `Mode_deriveCap()` for ordinary frame caps; the current code does not prohibit deriving an unmapped frame cap.
- `Arch_isCapRevocable()` in the pinned X86 header returns false for frame caps (only IO-port caps are revocable).
- Consequently, the existing mapping metadata alone does not establish physical-frame alias exclusion: copies/derived caps can carry independent per-cap state unless the derivation model prevents them.
- CNode Copy/Mint pass the result of `maskCapRights()` to `deriveCap()`, and `cteInsert()` records the result of `isCapRevocable()` in the MDB. `cteRevoke()` deletes descendants marked revocable.

### Candidate transition

Use a single authoritative frame-cap lineage for each retyped physical frame:

1. Make every frame-cap derivation from another frame cap revocable in the MDB, including same-rights copies. Rights attenuation remains monotonic: Copy/Mint can remove Execute or Write but cannot add either.
2. Add a privileged X64 frame-cap operation to *seal* a frame as executable. It is only valid on the authoritative retype-result frame cap, never on a derived frame cap.
3. Require the authoritative cap to be unmapped. The manager first loads bytes while the cap is writable, removes its writable mapping, then asks the kernel to seal.
4. The seal operation revokes all derived frame-cap descendants using the MDB lineage, verifies that no descendants remain, and atomically changes the authoritative cap's maximum mapping rights from writable to executable/read-only. It must not create a second cap or leave the original writable cap alive.
5. Subsequent copies can only derive from the sealed RX authority. A later writable transition must require the inverse exclusive transition and revoke all RX descendants first; preferably HIOS should make executable sealing one-way for the initial implementation.
6. Device frame caps never receive Execute authority. Boot-created initial-task code frames are created RX from the loader's ELF executable flag; IPC, BootInfo, data and stack frames are created non-executable.

### Blocking questions before implementation

- Prove how to identify an authoritative retype-result cap in the MDB without trusting user-controlled CSpace placement or an arbitrary ancestor.
- Confirm all ways frame caps can be created, copied, minted, moved, retyped, and mapped, including BootInfo/initial-task caps, and that no second independent root capability can name the same physical region.
- Confirm the MDB revoke operation can safely remove every derived frame cap before the rights transition, including preemption/restart behavior and capability deletion corner cases.
- Specify whether revocation should apply to every frame-cap derivation (observable API semantic change) or use a dedicated HIOS frame-cap lineage marker.
- Update abstract Haskell and Isabelle C/refinement models for the new MDB/frame-cap invariants and the seal invocation.
- Ensure the kernel's own direct map and boot mappings are explicitly outside the user-mapping W^X property or are themselves handled by the kernel's trusted mapping policy.

This candidate is attractive because it can make alias exclusion capability-lineage based rather than requiring a global physical-page registry. It is not yet proven sound. If the MDB cannot provide a unique, trustworthy root/lineage for every physical frame, the design must fall back to kernel-tracked physical-frame alias metadata; it must not weaken ADR-0007 to per-PTE W^X.


### MDB lineage refinement from retype insertion

The retype path gives the candidate a more concrete basis, but does not yet prove it:

- `src/object/objecttype.c:createNewObjects()` calls `insertNewCap(parent, destination, cap)` for every retyped object.
- `src/object/cnode.c:insertNewCap()` creates the new MDB node with its `mdb_prev` pointing to the source untyped-cap slot and marks the new node revocable.
- CNode Copy/Mint instead use `cteInsert()`, which sets the new node's revocable flag from `isCapRevocable(newCap, srcCap)`.
- X86 `Arch_isMDBParentOf()` currently returns true, after the generic same-region test. Therefore a proposed change that marks frame-cap-to-frame-cap derivations revocable could make the MDB revoke walk traverse the frame-cap descendants of a retype-result frame cap, while leaving the ordinary untyped-to-frame insertion semantics unchanged.

This suggests a concrete root test candidate: a frame cap whose immediate MDB predecessor is the untyped cap from which it was retyped is the root authority; a frame cap whose predecessor is another frame cap is derived and may not seal. This must be checked against list insertion/reordering, CNode Move/Rotate, deletion, boot-created frame caps and all MDB corner cases before implementation. A dedicated root-authority marker in the frame cap may be safer if MDB predecessor identity is not stable enough.

Do not interpret the above as proof that one frame cap root per physical region always exists. That still depends on untyped retype non-overlap, boot-time frame creation, and the complete set of object creation paths.


### Boot-created frame caps and root-marker refinement

The boot path rules out relying only on the immediate MDB predecessor to identify the sealing authority:

- `create_frames_of_region()` creates initial-task frame caps through `create_mapped_it_frame_cap()` / `create_unmapped_it_frame_cap()`, then exposes them with `provide_cap()`.
- `provide_cap()` calls `write_slot()`; `write_slot()` sets the CTE's MDB node to `nullMDBNode` (with revocable/first-badged flags set) rather than linking it to an untyped-cap parent.
- By contrast, user retype uses `createNewObjects()` -> `insertNewCap()`, which links the new CTE into the MDB under the source untyped cap.
- The initial thread's IPC-buffer setup also derives a copy through `deriveCap()` and `cteInsert()`.

Therefore an immediate-MDB-predecessor test would not uniformly identify all trusted frame-cap roots. A more robust candidate is a dedicated X64 frame-cap bit, e.g. `capFSealRoot`, set only by trusted kernel creation paths (user retype result and boot frame-cap creation) and cleared by `Arch_deriveCap()` for every CNode Copy/Mint-derived frame cap. CNode Move/Rotate would preserve the bit because they move the same authority rather than derive a new one. The seal operation would require this marker, require the cap to be unmapped, and revoke all frame-cap descendants before changing its rights.

This uses one of the X64 frame-cap padding bits, but the marker itself is not enough: every frame-cap constructor must initialize it; every derivation path must clear it; and every cap-creation path must be enumerated. Boot-created code frames should preferably be created RX directly from the ELF executable flag; the seal transition is primarily for dynamically retyped frames. Boot-created data, IPC and BootInfo frames remain non-executable. A dedicated marker is a candidate design improvement, not an implementation decision until the derivation and proof obligations are fully checked.


## 6c. Initial-task ELF segment permissions are not available to the current boot mapping loop

A source audit of the X86 boot loader found a more fundamental boot-time integration issue:

- `src/arch/x86/kernel/boot_sys.c:load_boot_module()` validates the boot module as ELF, calls `elf_getMemoryBounds()`, records only `p_reg`, `pv_offset` and `v_entry` in `ui_info_t`, zeroes the complete image region, then calls `elf_load()`.
- The pinned `ui_info_t` in `include/arch/x86/arch/kernel/boot.h` contains only those three fields. It does not carry PT_LOAD segment boundaries or `p_flags`.
- `src/arch/x86/kernel/boot.c:init_sys_state()` derives one contiguous `ui_reg` from `ui_info.p_reg` and maps the entire region through `create_frames_of_region()`.
- `src/kernel/boot.c:create_frames_of_region()` iterates every page in that region and currently calls `create_mapped_it_frame_cap(..., executable=true)` for every page.
- The X64 `create_it_frame_cap()` currently assigns `VMReadWrite` to every frame; `map_it_frame_cap()` installs writable PTEs with XD=0.

Therefore the initial task is effectively given a contiguous RWX image mapping today. Simply starting to honor the existing `executable` argument would still be wrong: the current caller passes `true` for every page in the user image region, and the frame-cap constructor currently has no per-page read/write policy.

### Required boot-loader interface change

To enforce W^X for the HIOS root task from its first instruction, the boot path must preserve ELF PT_LOAD permissions through to per-page frame-cap creation. Candidate design:

1. Extend the X86 boot image metadata from a single `ui_info_t` range/entry tuple to a bounded, validated list of load-segment descriptors containing virtual start/end, physical correspondence (or image offset), and ELF `PF_R/PF_W/PF_X` flags.
2. Parse descriptors from the already-validated ELF program-header table in `load_boot_module()`; do not retain an unchecked pointer into the boot module after it is no longer guaranteed to exist.
3. Validate segment count bounds, integer overflow, `p_filesz <= p_memsz`, user-address bounds, alignment, and that every page's effective permissions can be represented without W+X.
4. Build a per-page permission plan over the image's page-rounded extent. For each page, combine all PT_LOAD segments covering it; reject the image if any page would become both writable and executable. Do not silently grant Execute to a page merely because some other segment in the same contiguous image is executable.
5. Map code pages RX, rodata R--/XD, data and BSS RW/XD. Pages not covered by a PT_LOAD segment should remain unmapped where the boot ABI permits; otherwise map them with the least authority and document why.
6. Set frame-cap rights and leaf PTE XD from that per-page plan. Keep BootInfo, extra BootInfo and IPC buffer explicitly non-executable.
7. Add malformed ELF tests for overlapping segments, page-level W+X conflicts, truncated headers, overflow and excessive segment count, plus QEMU checks that the initial task's code is executable and data/stack/IPC pages fault on instruction fetch.

This is an X86 boot ABI/source change in addition to the Page Map API extension. It must be versioned with the exact seL4 source pin and reflected in the boot-state and formal models. The existing boot image ELF metadata is already available at `load_boot_module()`; the missing piece is carrying validated per-segment permissions through the boot-state interface instead of collapsing them into one contiguous region.

No claim is made that the existing boot loader currently enforces ELF segment permissions. It does not.


### ELF loader validation scope and a bounded boot permission table

The pinned `src/arch/x86/kernel/elf.c` audit narrows the boot change:

- `elf_checkFile()` already validates the ELF identity/class/machine, program-header table bounds, PT_LOAD file ranges, `p_filesz <= p_memsz`, and `p_vaddr + p_memsz` overflow.
- It currently accepts ET_EXEC and ET_DYN, does not bound `e_phnum` by a HIOS policy limit, and does not validate PT_LOAD `p_flags`, `p_align`, or page-level permission overlap.
- `elf_getMemoryBounds()` collapses all PT_LOAD segments to one minimum/maximum virtual range.
- `elf_load()` copies each PT_LOAD's file bytes to its virtual destination; it relies on the caller having zeroed the full destination region.

A practical HIOS boot ABI can avoid retaining pointers into the original boot module: while `load_boot_module()` still has the validated ELF header/program-header table, copy a bounded set of normalized PT_LOAD descriptors into kernel-owned boot state. The proposed descriptor needs only the page-rounded virtual range and normalized R/W/X flags (plus physical offset if later needed). The initial X64 profile should reject more than a small fixed maximum (candidate: 64 PT_LOAD entries), reject unsupported flags/invalid alignment, and reject any page whose union of segment flags contains both PF_W and PF_X. This bounds boot-time memory and processing and makes later `create_frames_of_region()` decisions independent of the boot module's lifetime.

The boot mapping loop should consume a normalized per-page permission lookup rather than a raw ELF pointer. Since `elf_load()` already zeroes BSS via the full-region `memzero()`, BSS pages inherit the flags of their containing PT_LOAD segment. The permission table must be validated before the first user mapping is installed. This also creates a clean host-test contract: given a synthetic ELF program-header table, the same normalized page plan must be produced or the image rejected.


### Complete X64 user leaf-entry audit: 4 KiB and 2 MiB

The X64 paging source has two user leaf constructors that both currently clear XD unconditionally:
- `makeUserPTE()` builds 4 KiB user leaf PTEs with `xd=0`.
- `makeUserPDELargePage()` builds 2 MiB user leaf PDEs with `xd=0`.

The 2 MiB path must receive and enforce the same effective execute permission as the 4 KiB path; otherwise a large-page mapping bypasses the new W^X policy. The ordinary upper-level `makeUserPDEPageTable()` also sets its XD bit to zero, which permits execution to be decided by lower-level entries; the implementation must preserve the architectural rule that upper-level XD can only further restrict execution, never re-enable a non-executable leaf. Invalid-entry constructors are not permission-bearing mappings. The boot-only `map_it_frame_cap()` separately constructs a PTE with `xd=0` and must be updated from boot per-page metadata.

Required code-level checklist is now explicit: 4 KiB user PTE, 2 MiB user large-page PDE, boot initial-task PTE, and every map/remap path that writes those entries. The 1 GiB page path is not enabled by the selected HIOS X64 configuration today, but must be audited if it is enabled later.


### CPU NX capability and EFER.NXE boot requirement

The X64 early boot assembly at pinned `src/arch/x86/64/head.S` currently enables syscall support by setting EFER.SCE (bit 0), and long mode by setting EFER.LME (bit 8). The audited `enable_x64_mode()` path does not set EFER.NXE (bit 11), and the boot assembly has no NX feature check in the inspected path.

Setting XD in a user PTE/PDE is not sufficient unless the processor supports NX and EFER.NXE is enabled. With NXE disabled, the XD bit is reserved and may cause a reserved-bit page fault rather than provide execute protection.

The kernel extension must therefore:
1. Check extended CPUID leaf `0x80000001`, EDX bit 20 (NX support) before enabling any user mapping with XD.
2. Fail closed during boot if NX is absent; do not silently fall back to RWX.
3. Set EFER.NXE (bit 11) while preserving existing EFER bits, alongside the existing SCE/LME setup, before page tables containing XD entries can be used.
4. Include the NX capability and EFER.NXE state in boot evidence and QEMU tests.
5. Verify that the selected QEMU CPU model exposes NX; do not rely on an implicit emulator default.

This makes early boot assembly and CPU feature validation part of the W^X patch and proof/provenance scope.


### Cross-architecture Execute-right semantics audit

The pinned non-X64 implementations confirm that the generic Execute field cannot simply be added and ignored elsewhere:

- ARM64 `src/arch/arm/64/object/objecttype.c:Arch_maskCapRights()` masks only `capFVMRights`.
- ARM32 `src/arch/arm/32/object/objecttype.c:Arch_maskCapRights()` does the same for both small-frame and frame caps.
- RISC-V `src/arch/riscv/object/objecttype.c:Arch_maskCapRights()` masks only `capFVMRights`.
- The corresponding architecture mapping implementations do not receive an Execute permission through the current generic `vm_rights_t` path.

If the shared `seL4_CapRights_t` grows an Execute field, a non-X64 kernel must not silently accept a nonzero Execute request and behave as though it were honored. A safe API design needs an explicit unsupported-right validation point before CNode Copy/Mint rights masking and before Page Map decoding, or an architecture-specific API that cannot express Execute on those targets. The current `Arch_maskCapRights()` return type cannot report a syscall error, so simply adding an Execute mask there is insufficient for fail-closed rejection.

The implementation matrix must therefore include:
- X64: Execute authority can be created, attenuated, and mapped with XD semantics.
- ARM32/ARM64/RISC-V: a nonzero Execute request is rejected with a defined syscall error until those architectures have separately designed and verified semantics.
- All targets: legacy constructors and clients that leave Execute clear preserve existing behavior.

This is a source/API compatibility issue, not merely a frame-cap bitfield-layout issue.


## 15. Refined ABI strategy after tracing CNode and Page Map

The first proposal to add a fifth field to the generic `seL4_CapRights_t` bitfield is not the preferred implementation after tracing the pinned ABI more closely. The generic rights object is one machine word, but `seL4_CapRightsBits` is explicitly 4 and `wordFromRights()` masks to those four bits. The generated `seL4_CapRights_new` constructor is currently four-argument and is used by the public convenience macros. Changing the shared bitfield would unnecessarily change the constructor ABI and touch every architecture's generated interface.

A lower-impact X64-only alternative is now preferred for the HIOS fork, subject to a compile/test spike:

1. Keep the existing four-field generic `seL4_CapRights_t` bitfield and four-argument constructor unchanged.
2. Reserve the next low word bit (`BIT(seL4_CapRightsBits)`, currently bit 4) as an X86-64-only Execute mask bit. Expose typed helpers only in the X86-64 libsel4 architecture include, e.g. `seL4_X86_CapRights_setExecute()` / `getExecute()`, operating on `seL4_CapRights_t.words[0]`.
3. In the X64 kernel configuration, make `wordFromRights()` preserve the fifth bit. Keep the IA32 path's existing four-bit mask unchanged. The public generic constructor and structure size remain unchanged.
4. In the X64 frame-cap bitfield, replace one of the four padding bits with `capFExecute`; keep the X86-32 frame-cap layout untouched. The shared X86 `Arch_maskCapRights()` implementation must access this field only under the X64 build guard.
5. Make newly retyped RAM frame caps carry maximum Execute authority; device-memory frame caps carry none. CNode Copy/Mint then attenuates that authority through the same raw rights mask used for the existing Read/Write rights. The initial-task memory manager must not delegate executable frame caps indiscriminately.
6. In X86 Page Map, compute effective Execute as the intersection of frame-cap authority and the caller's X64 Execute mask. Reject a mapping that is both writable and executable. Pass the effective permission to the X64 PTE/PDE constructors; set XD when Execute is absent. Keep EPT mapping semantics separate.

This avoids a generic source/constructor break while retaining one capability-attenuation channel for X64 CNode Copy, Mint and Page Map. It does require a narrowly documented architecture-specific rights bit in the existing word encoding and a conditional `wordFromRights()` mask. No user-visible generic Execute right is claimed for IA32, ARM or RISC-V. This strategy is not yet implemented or validated.

### Mapping enforcement path established from the pinned source

- `src/object/cnode.c`: CNode Copy and Mint both call `rightsFromWord(getSyscallArg(4,...))`, then `maskCapRights()`. This is the authority-attenuation point.
- `src/arch/x86/object/objecttype.c`: X86 `Arch_maskCapRights()` currently intersects only `capFVMRights` through `maskVMRights()`; this is where the X64-only `capFExecute` attenuation must be added.
- `src/arch/x86/kernel/vspace.c`: `decodeX86FrameInvocation()` reads the Page Map rights word, intersects Read/Write, then calls `createSafeMappingEntries_PTE/PDE`. Execute must be intersected independently before constructing the mapping.
- `src/arch/x86/64/kernel/vspace.c`: `makeUserPTE()` currently passes literal `0` for the PTE XD field. The X64 PTE builder must instead receive effective Execute and set XD to its inverse. The large-page PDE builder must receive the same policy. X64 huge-page/EPT paths require separate audit; EPT must not be modified accidentally.
- `include/arch/x86/arch/64/mode/object/structures.bf`: X64 frame cap currently has four padding bits after `capFIsDevice`; X86-32's cap layout differs and has no equivalent field slot in the same layout.

### W^X scope and aliasing caveat

A check that rejects a single mapping with both Write and Execute is **per-mapping W^X**, not a proof that the same physical frame cannot be writable through one alias and executable through another. seL4 allows derived frame caps to be mapped independently after mapping state is reset by capability derivation. The first HIOS child prototype can maintain a stronger operational invariant by keeping frame caps in the trusted bootstrap/memory manager, never delegating frame caps to the child, mapping each private frame once, and using only the explicitly shared non-executable page for cross-VSpace sharing. A general-purpose memory manager would need a physical-frame alias policy or a disciplined authority-transfer protocol (e.g. remove all writable authority before granting executable authority); the current kernel mapping check alone must not be advertised as global physical-frame W^X.

### Outstanding constructor and boot-path audit

The X64 frame-cap constructor is also used by boot-time initial-task frame creation. Adding `capFExecute` changes the generated constructor signature and every X64 call site, including boot-created initial-task frame caps. Those call sites must explicitly initialize Execute authority. The X86-64 kernel boot mapper and the initial-task ELF PT_LOAD permission path are separate from the ordinary `seL4_X86_Page_Map` path and must be audited before claiming whole-system W^X. The first ADR-0007 gate remains limited to the isolated child mappings; the bootstrap/root task is trusted during this experiment, but its exception must be documented.


### Boot-time initial-task mapping: confirmed separate RWX path

A further pinned-source audit found that the X64 initial-task mapping path is distinct from the user `X86PageMap` syscall:
- `src/kernel/boot.c:create_frames_of_region()` maps each frame in the initial-task region by calling `create_mapped_it_frame_cap(..., false, true)`; the last `true` is the executable argument.
- `src/arch/x86/64/kernel/vspace.c:create_mapped_it_frame_cap()` currently marks that argument `UNUSED`.
- `map_it_frame_cap()` writes the boot PTE directly with `xd=0` and `read_write=1`.
- `create_it_frame_cap()` records `VMReadWrite` for the frame cap.

Therefore, the initial task is currently mapped RWX across the region handled by this boot path, even though its ELF `PT_GNU_STACK` metadata is now RW. The no-exec stack linker flag does not alter these kernel-created PTEs. This is not a regression in the user-child Map API; it is a separate, known boot-mapping limitation.

For ADR-0007, the initial child VSpace must receive the stricter per-segment policy through the new Map/Execute-cap path. The trusted initial task remains a bootstrap exception for the first prototype and must be described as such. A later hardening milestone must stop treating the initial task as one uniform RWX region: it needs segment-aware mapping based on validated ELF `PT_LOAD` permissions, including writable and executable flags, plus explicit stack/data non-executable mappings. Do not advertise whole-system W^X until this boot path is fixed.


### Formal assurance impact: pinned l4v model is not permission-equivalent yet

The matching pinned l4v source was inspected at `12c300e75bb0ca0c82f76496fafacd7e614c0aba`. Its X64 abstract model and C-refinement proofs currently encode the upstream no-XD behavior and do not represent an independent Execute capability right:
- `spec/haskell/src/SEL4/Object/ObjectType/X64.lhs` models `PageCap` with read/write `capVPRights`; `maskCapRights` only applies `maskVMRights`.
- `spec/haskell/src/SEL4/Kernel/VSpace/X64.lhs` computes Page Map permissions from `maskVMRights` and calls `createMappingEntries` with only those rights and VM attributes.
- `proof/crefine/X64/VSpace_C.thy` has `makeUserPTE_spec` requiring `pte_CL.xd_CL = 0`; this must be replaced with a theorem relating XD to the effective Execute permission.
- `proof/crefine/X64/CSpace_C.thy` proves `Arch_maskCapRights_ccorres`; the X64 abstract PageCap model and its C correspondence must gain the Execute authority field and attenuation.
- `proof/crefine/X64/CSpace_RAB_C.thy` contains `rightsFromWord_spec`; the X64 rights-word canonicalization must account for the reserved Execute bit without changing the generic four-rights model on other architectures.
- `proof/crefine/X64/Arch_C.thy` proves the X64 MMU decoder correspondence and must be updated for the new Page Map Execute mask and W^X rejection path.

The kernel patch therefore changes a verified kernel's implementation and its abstract contract. The existing upstream Isabelle proof result cannot be transferred to the modified kernel. The HIOS PR's current refinement workflow is lint-only for pull requests, and the earlier full upstream proof run stopped at the configured memory guard during CBaseRefine before completing the full regression. Until the X64 Haskell model, C-refinement, abstract refinement, and generated-code correspondence are updated and pass on the modified source, the extension must be described as an unverified HIOS kernel fork—not as covered by seL4's upstream proof.


## 10. Owner decision update — 2026-12-25

The project owner explicitly selected this HIOS X86-64 kernel/API extension for the GOP display service. Target framebuffer permissions are **read/write, execute-disabled (RW/NX)** with the verified UC cache attribute. The earlier temporary acceptance of an executable framebuffer mapping is superseded.

The repository contains an exact-match patch-application script, but its presence is not evidence that the extension is complete or correct. In particular, the generated public API/ABI, every syscall and capability derivation path, boot-time frame-cap defaults, all supported page sizes, and cross-architecture compile behavior must be audited. The extension remains unvalidated until exact pinned-source builds, negative kernel/API tests, and runtime page-table/execute-fault evidence pass. Do not enable physical GOP mapping before those gates.


## 11. Integration audit notes for the current patch script

The current patch script uses a reserved bit in the X64 rights word and adds X86-specific setter/getter helpers without changing the generic four-field `seL4_CapRights_new` constructor. This is a deliberate compatibility boundary, but it creates an integration obligation:

- Existing `seL4_CapRights_All` and ordinary four-field constructors do not request Execute. This is desirable for data and device mappings, but executable code mappings and executable frame-cap derivations must explicitly call `seL4_X86_CapRights_setExecute(..., 1)`.
- Audit every HIOS Page Map and CNode Copy/Mint call site. Do not assume the legacy `All` constant grants Execute.
- The kernel must intersect the request bit with the frame-cap `capFExecute` authority. CNode Copy/Mint must only attenuate that authority; a caller must not set the raw bit on a derived cap to amplify it.
- Device frames default to no execute authority. GOP frame caps must retain that default, and the display service must request read/write without execute.
- Executable mappings are currently restricted to 4 KiB pages by the prototype patch; large and huge page mappings default NX. Keep this restriction explicit until separately tested.
- The host static audit and successful kernel compilation are necessary but insufficient. Add kernel-level tests for Copy/Mint attenuation, Map authority rejection, RWX rejection, NXE initialization, and actual XD state; add a controlled execute-fault probe for a writable data page.

No claim of complete W^X enforcement is permitted until these call-site and runtime tests pass.


## 12. Current patch prototype: demonstrated scope and unresolved alias safety

The current HIOS branch contains `tools/apply_sel4_x64_execute_patch.py`, which applies an X86-64-only prototype to the pinned seL4 17.0.0 source. It adds a frame-cap Execute authority bit, an X86-specific rights-word setter/getter, CNode Copy/Mint attenuation, a Page Map Execute request/effective-right calculation, per-PTE XD selection, RWX rejection for a single mapping, NX defaults for large/huge mappings, and NX defaults for device frame caps. A separate pinned patch checks CPU NX support and enables EFER.NXE.

The root-task QEMU probe exercises a retyped RAM frame: RW/NX mapping, RX mapping, rejection of a single RWX mapping, a Mint-derived cap with Execute attenuated, and a child instruction-fetch VM fault from a mapping requested RX through that attenuated cap. This is useful runtime evidence for **per-mapping** Execute semantics on the tested QEMU profile. It does not prove the stronger physical-frame alias invariant.

### Critical unresolved gap: writable and executable aliases

The prototype stores Execute authority per frame capability and checks one Map request at a time. It does not yet track all capabilities and mappings that refer to the same physical frame. A source frame cap may retain both Write and Execute authority while a derived cap attenuates one permission; the current Map check can reject RWX on one PTE while still permitting a writable alias through one cap and an executable alias through another cap. The existing QEMU test unmaps the RW mapping before it exercises the RX/attenuated mapping, so it does not test simultaneous aliases.

Therefore the prototype currently demonstrates **per-PTE W^X only**, not physical-frame-wide W^X. It must not be described as complete W^X enforcement or as satisfying the stronger ADR-0007 security invariant until one of the following is implemented and tested:

1. a kernel-enforced frame-authority transition that prevents writable and executable descendant capabilities from coexisting for the same physical frame; or
2. kernel-tracked alias exclusion that rejects a writable mapping whenever an executable alias exists and vice versa, including across VSpaces, remaps, revocation, and supported page sizes.

A third option—explicitly weakening the project requirement to per-PTE W^X—would require a separate owner decision and an ADR amendment. It is not implied by the current GOP RW/NX approval.

### GOP-specific remaining proof

The QEMU probe currently exercises ordinary retyped RAM, not a device-memory frame covering the actual GOP range. Before the display service uses the extension, add a negative test proving that a device frame capability cannot be made executable through Page Map or CNode Copy/Mint, and a positive test proving a device frame can be mapped RW/NX with the intended UC attribute. The test must verify the effective PTE XD and PAT/cache bits, not merely the syscall return code.

The extension remains X86-64 prototype code. X86-32 compile compatibility, generated ABI consumers, all rights-bearing call sites, boot ELF segment permissions, formal proof impact, and physical-frame alias behavior remain separate gates. The static source audit is not runtime proof.


## 13. GOP device-frame Execute denial and effective PTE readback (2026-12-26)

The X64 Page Map decoder rejects an Execute request when the frame capability is device memory. The normal Bootstrap GOP mapping requests `seL4_ReadWrite` with `seL4_X86_Uncacheable`; the device frame's Execute authority remains zero.

The bootstrap first attempts an explicit Execute request against the first retyped GOP device frame and requires `seL4_IllegalOperation`. It then installs the ordinary RW + UC mapping. The OVMF workflow requires the denial marker; the generic PC99 QEMU profile has no validated device-Untyped range and therefore cannot exercise this path.

### Debug-only installed-PTE audit — PR #105

The patch-application script now adds a debug-build-only readback at the X86-64 leaf-PTE installation point. It runs only for device frame capabilities and inspects the PTE after writing it into the page-table slot. It fails the mapping before returning success unless all of these conditions hold:

- The PTE physical base equals the frame capability's physical base.
- `XD=1`, `RW=1`, and `Present=1`.
- The leaf PTE cache selector is `PAT=0, PCD=1, PWT=1`, i.e. PAT index 3.
- The frame capability's Execute authority is zero.
- A live read of `IA32_PAT_MSR` confirms PA3 is `IA32_PAT_MT_UNCACHEABLE` (value 0).

The `HIOS_GOP_PTE_AUDIT` diagnostic is emitted once per debug-kernel boot after the effective PTE fields and live PAT MSR value have passed these checks. The OVMF workflow requires that marker on the primary boot and every independent cold boot. Exact-head validation for PR #105 passed: [QEMU](https://github.com/alexalxandrov/HIOS/actions/runs/51975133090), [UEFI/OVMF](https://github.com/alexalxandrov/HIOS/actions/runs/51975133083), [host tests](https://github.com/alexalxandrov/HIOS/actions/runs/51975133109), and [workflow lint](https://github.com/alexalxandrov/HIOS/actions/runs/51975133094). OVMF read back the effective GOP PTE as `XD=1`, `PAT/PCD/PWT=0/1/1`, PAT index 3, live PA3=0 (UC), RW=1, Present=1, no Execute authority. Ten independent cold boots passed; cold run 10/10 confirmed 1920×1080×32 and 2,025 mapped pages.

This verifies the effective leaf-PTE fields and the PAT entry programmed by the kernel. It does **not** establish a general reverse map for arbitrary overlapping RAM frame objects or replace the separate MakeExecutable alias tests, formal proof work, IA32 compatibility build, or physical Target 001 qualification.



## 14. Draft implementation: one-way executable-frame seal (2026-12-25)

The initial per-PTE-only aliasing limitation described in section 12 has a proposed kernel-level mitigation on `decision/x64-frame-executable-seal-20261225`. This is a draft implementation and is not yet validated.

### Capability transition

- Newly retyped X64 RAM and device frame capabilities begin without Execute authority. Ordinary RAM begins as writable/NX; device frames remain non-executable.
- The new X64-only `seL4_X86_Page_MakeExecutable(frame)` operation accepts only a 4 KiB non-device frame with writable, NX authority and no active mapping.
- Before changing rights, the kernel calls `isFinalCapability(cte)`. In the pinned seL4 implementation this checks adjacent MDB entries with `sameObjectAs`; X64 frame-cap identity compares base address, page size, and device-memory class. A duplicate/copy/Minted cap to the same frame object therefore blocks sealing with `seL4_RevokeFirst`.
- On success the kernel changes that single final capability to read-only and executable. No reverse transition is exposed. All later Copy/Mint descendants can only attenuate these rights, so they cannot create writable descendants of the sealed frame.
- The X64 `Arch_deriveCap` path also refuses to derive from a source capability that already combines Write and Execute. Page Map rejects raw RWX requests before rights attenuation; executable 4 KiB mappings still require Execute authority.
- HIOS must continue to allocate each physical RAM frame from one trusted Untyped retype lineage. The design is not a global reverse map for arbitrary independently-created overlapping physical objects. Untyped authority is never delegated to services.

### Loader integration

Child and service ELF RX frames are written while temporarily mapped RW/NX in the trusted bootstrap, unmapped, sealed RO/X, and then installed into their isolated VSpaces. Writable data and stack frames remain RW/NX; read-only data remains R/NX. The host and QEMU/OVMF acceptance gates must require the successful seal markers.

The root initial task is an explicit exception. Pinned seL4 17.0.0's initial-task loader collapses the ELF image into a single contiguous range and creates all its image frames with Execute enabled; its image/data/stack layout is not page-classified by the kernel boot path. HIOS keeps this trusted root image RWX to avoid breaking data and stack writes. Extra BootInfo pages are marked NX. A segment-aware initial-task ELF mapper is required before claiming whole-system W^X or removing the bootstrap exception.

### Required validation still outstanding

- Exact pinned-source patch application and static audit.
- X64 kernel/libsel4/root-task build, generated API check, and runtime tests on the exact branch head.
- Negative MakeExecutable results while mapped and while duplicated; successful transition after duplicate deletion.
- Runtime proof that a derived cap cannot write through a second virtual alias of a sealed frame, plus an actual instruction-fetch fault through an Execute-attenuated mapping.
- Hardware page-table XD/PAT inspection for RAM and GOP mappings.
- IA32 build proving all X64-only ABI and boot-parameter changes are properly guarded.
- Updated formal seL4 model and proof obligations. Current hosted proof checkpoint remains lint-only/skipped; no formal verification claim is made.

No physical device, disk, EFI variable, partition, firmware setting or bootloader was accessed.
