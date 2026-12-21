# Child TCB and CSpace isolation experiment plan

Status: **OWNER APPROVED — NINE QEMU PASSES, INCLUDING EIGHT HARDENED REPEATS**

Baseline: seL4 17.0.0, classic non-MCS X64, single-core, Fastpath OFF, IOMMU OFF. Source lock: `62e345c240a15671484530b4e6e069ce266c28d7`.

This plan is the next gate after prototype 1's one-Endpoint QEMU pass. It is not an authorization to allocate more objects or start another task. The project owner explicitly approved implementation in the conversation on 2026-12-20. Scope remains limited to this disposable QEMU experiment.

## Goal

Demonstrate a child thread with a separate CSpace root and one deliberately attenuated capability. The first test may share the initial task's VSpace and a controlled IPC-buffer mapping. That demonstrates **CSpace separation only**; it is not address-space or memory isolation and must not be called a sandbox or production service.

## Proposed minimal object set

1. One CNode with radix 4 (16 slots). In the pinned X64 object-size rule, `seL4_CapTableObject` size exponent is `seL4_SlotBits + userObjSize`. X64 `seL4_SlotBits=5`, so radix 4 requires exponent 9 (512 bytes).
2. One TCB. Its size exponent is `seL4_TCBBits`; the pinned X64 header makes this 11 or 12 depending on generated `CONFIG_XSAVE_SIZE`. The actual value must be read from the captured generated configuration, never hard-coded from a different build.
3. Reuse the Endpoint created by prototype 1. Do not create another endpoint object. Mint a child capability with `seL4_CanWrite` (send-only) into child CNode slot 1; retain the parent receive capability.

Use two distinct non-device untyped source caps for the CNode and TCB so the test does not depend on multiple allocations from one untyped free-index. Select each from live BootInfo descriptors with sizeBits sufficient for the exact generated object exponent. Device untypeds remain ineligible.

## Proposed CSpace layout

Parent initial CSpace:
- retains its root CNode and all global/control capabilities;
- retains the original full-rights Endpoint capability;
- holds the child CNode cap and child TCB cap in two verified empty initial slots;
- holds both untyped source caps and never delegates them.

Child CSpace:
- slot 0 remains null, proving the child did not inherit the parent's slot 0;
- slot 1 contains only the minted send-only Endpoint capability;
- no root CNode, untyped, IRQControl, IOPortControl, IOSpace, device untyped, MMIO or DMA capability is delegated.

The child root is installed with `seL4_TCB_Configure` using the child CNode cap. For a radix-4 CNode, the root cap must carry a zero-valued 60-bit guard: `seL4_CNode_CapData_new(0, 60)`. Child CPtrs therefore resolve with depth 4. The pinned non-MCS `TCB_Configure` stores the supplied fault-endpoint CPtr directly in `tcbFaultHandler`; CPtr 0 resolves to the null slot in the child CSpace and intentionally provides no fault handler. The API also requires the child CNode, initial VSpace and initial IPC-buffer frame as extra caps.

## Proposed execution sequence

1. Capture the exact generated `seL4_TCBBits`, `seL4_SlotBits`, `seL4_IPCBufferSizeBits`, `CONFIG_KERNEL_MCS` and `CONFIG_DEBUG_BUILD` values.
2. Validate two distinct RAM untyped candidates and two empty parent CNode slots. Record their descriptor indices, physical bases, sizeBits and cap tags.
3. Retype one 16-slot CNode and one TCB. Check exact expected error codes and cap tags after each call.
4. Mint the existing Endpoint into child CNode slot 1 using `seL4_CanWrite`, badge 0. Verify the destination slot is an Endpoint cap and the parent Endpoint cap remains unchanged.
5. Configure the child TCB with the new CSpace root and initial VSpace root. Use a dedicated static child stack in the shared VSpace. The prototype deliberately reuses the initial IPC-buffer virtual address and frame cap; the parent blocks in receive while the child sends a zero-word message. This shared buffer is a test convenience, not a safe concurrent-service design. The child entry must not use libc/TLS because a separate TLS block is not configured.
6. Set the child instruction pointer and stack pointer with `seL4_TCB_WriteRegisters`, then resume it.
7. Child code verifies slot 0 is null and slot 1 is an Endpoint cap using debug-only cap identification, then sends a zero-word message through slot 1. The capability is minted with `seL4_CanWrite` only. Parent blocks on the original receive-cap and verifies the message label/badge and child-written test result. The debug cap tag confirms object type, not the rights bits; send-only authority is established by the exact Mint invocation and successful send.
8. Suspend the child. Delete the child Endpoint cap from the child CNode, then delete the child TCB and CNode caps from the parent CSpace. Revoke each of the two distinct source untypeds to remove the retyped descendants and reset the objects. Verify the parent Endpoint remains valid and both parent destination slots are null.

## Why the first child test shares VSpace

A separate x86_64 VSpace requires its own page-table hierarchy, ASID assignment, mappings for code/data/stack/IPC buffer and teardown. That is a distinct authority and memory-isolation gate. Reusing the initial VSpace allows a smaller test of CSpace root installation and attenuated endpoint authority, but all parent/child virtual memory remains mutually accessible. The child must not be trusted with secrets or treated as an isolated service.

## Validation matrix

Passed in first QEMU run #50:

- CNode radix zero rejected with seL4_InvalidArgument.
- Device untyped rejected for both CNode and TCB creation with seL4_InvalidArgument.
- Wrong CSpace root and wrong VSpace root rejected by TCB Configure with seL4_IllegalOperation.
- Misaligned IPC-buffer address rejected with seL4_AlignmentError.
- A real 16-slot CNode and TCB were created from distinct non-device untyped descriptors.
- seL4_CNode_Mint installed the existing Endpoint in child slot 1 using seL4_CanWrite; child observed slot 0 null and slot 1 Endpoint, then successfully sent a zero-word IPC message.
- Parent received label 0x48494f53, length 0 and badge 0; child result was 1.
- Child was suspended; its endpoint cap, TCB and CNode caps were deleted; both source untypeds were revoked; parent slots became null and the original Endpoint remained valid.

Runs #56 through #61 and final PR-head validation [#63](https://github.com/alexalxandrov/HIOS/actions/runs/50685154973) all passed the hardened checks:
- CNode insufficient-memory rejection using a requested object one bit larger than its source untyped.
- Occupied parent destination rejection without consuming the CNode source.
- Full scan of all 16 child CSpace slots; slot 1 is the only non-null slot.

Known test limitations:
- The available BootInfo RAM untypeds have minimum sizeBits=11, equal to the generated TCB object size, so a too-small RAM source cannot be used to exercise TCB-specific insufficient-memory rejection. The CNode path covers this failure class.
- Endpoint rights are set by the exact seL4_CNode_Mint(..., seL4_CanWrite, ...) call. DebugCapIdentify reports cap type, not rights bits; a separate negative receive-rights syscall test is not yet implemented.
- The test scans all 16 child slots but does not deliberately trigger a guard fault using an out-of-range CPtr.

Every expected error is asserted by the program, not inferred from a debug log. The test fails closed if any child slot has an unexpected cap type or the final cleanup invariants do not hold.

## Pinned source references

- `libsel4/include/interfaces/object-api.xml`: Untyped Retype, CNode Mint, TCB Configure, TCB WriteRegisters, TCB SetPriority, TCB Suspend and TCB Resume contracts.
- `src/object/untyped.c`: object-size, free-index, destination-slot and device-untyped checks.
- `src/object/tcb.c`: TCB Configure validation and state update.
- `src/object/cnode.c`: CNode Mint/Copy and destination-slot validation.
- `libsel4/include/sel4/shared_types.h`: `seL4_CanWrite` and other rights constructors.
- `libsel4/sel4_arch_include/x86_64/sel4/sel4_arch/constants.h`: X64 TCB, CNode-slot, endpoint and page-size constants.

## Acceptance boundary

A passing result would establish one child TCB with a distinct CSpace and one send-only Endpoint cap under a shared VSpace. It would **not** establish memory isolation, a process model, service manager, stable IPC ABI, scheduler policy, robust fault handling, restart/revocation safety, device isolation, DMA/IOMMU safety, SMP, UEFI, or physical hardware readiness.

Prototype 2 passed native build and disposable QEMU in [run #50](https://github.com/alexalxandrov/HIOS/actions/runs/50683266072), hardened repeats [#56](https://github.com/alexalxandrov/HIOS/actions/runs/50683655953), [#57](https://github.com/alexalxandrov/HIOS/actions/runs/50683898633), [#58](https://github.com/alexalxandrov/HIOS/actions/runs/50684103223), [#59](https://github.com/alexalxandrov/HIOS/actions/runs/50684325368), [#60](https://github.com/alexalxandrov/HIOS/actions/runs/50684508786), [#61](https://github.com/alexalxandrov/HIOS/actions/runs/50684702572), final PR-head [#63](https://github.com/alexalxandrov/HIOS/actions/runs/50685154973), and same-source repeat [#64](https://github.com/alexalxandrov/HIOS/actions/runs/50685378032). All nine passed the implemented child TCB/CSpace/IPC/cleanup checks. Hardened repeats #56–#61 and #63 passed CNode insufficient-memory/occupied-destination rejection and full 16-slot CSpace inventory; #64 confirmed IPC, cleanup/revocation and readiness markers. PR [#10](https://github.com/alexalxandrov/HIOS/pull/10) merged this implementation into `main` as squash commit `62dcf5f431c75de27c3bfcf81f4c10c134728d89`. Run #50 artifact [17389201316](https://github.com/alexalxandrov/HIOS/actions/runs/50683266072/artifacts/17389201316), SHA-256 `ec04a4be2e9f1378952f011613a952739dc636f9f0f2fadde76b2b7aeac59cea`; run #56 artifact [17389327245](https://github.com/alexalxandrov/HIOS/actions/runs/50683655953/artifacts/17389327245), SHA-256 `8b30ef53c2335b1e3d85b679ea12f1f24d95cf4f4e9122308417a91d0162c6dc`; run #57 artifact [17390030247](https://github.com/alexalxandrov/HIOS/actions/runs/50683898633/artifacts/17390030247), SHA-256 `b2c372e078f26448ef9f9cb62f9f1c1961a4495bfd184534079fe0ec7ccdb9a0`; run #58 artifact [17389601576](https://github.com/alexalxandrov/HIOS/actions/runs/50684103223/artifacts/17389601576), SHA-256 `6fa57ead7e316d42c2e281f3525b0b79e7a6393772b3723356891a754fab3f46`; run #59 artifact [17389637791](https://github.com/alexalxandrov/HIOS/actions/runs/50684325368/artifacts/17389637791), SHA-256 `3b967dd03ec84ddf36b718b5c4ad3e18b535e981ed29fd580b85efbd14dfa41f`; run #60 artifact [17389432503](https://github.com/alexalxandrov/HIOS/actions/runs/50684508786/artifacts/17389432503), SHA-256 `01689ee606da2471ec48e4b1fff8a89a5af5e057c6b41e10121db06acb294537`; run #61 artifact [17389388900](https://github.com/alexalxandrov/HIOS/actions/runs/50684702572/artifacts/17389388900), SHA-256 `5b8cc1d8dfd0571986b61c0b45e1c305e2d1e07c1f79ee2c50558158496c4f66`; run #63 artifact [17389069500](https://github.com/alexalxandrov/HIOS/actions/runs/50685154973/artifacts/17389069500), SHA-256 `a50783a0c79ea6a852b0d69057b91bb682eae843c2bfa8a9ff16c53434ded6cd`. Evidence artifact for run #64: [17389912269](https://github.com/alexalxandrov/HIOS/actions/runs/50685378032/artifacts/17389912269). Post-merge main validation [run #66](https://github.com/alexalxandrov/HIOS/actions/runs/50686654407), attempt 2, also passed native build, generated configuration, ELF checks and Prototype 2 QEMU markers on merge commit `62dcf5f431c75de27c3bfcf81f4c10c134728d89`; artifact [17390671441](https://github.com/alexalxandrov/HIOS/actions/runs/50686654407/artifacts/17390671441). ADR-0002 remains PROPOSED.
