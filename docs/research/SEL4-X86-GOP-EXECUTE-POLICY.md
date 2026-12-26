# seL4 x86 execute policy for the HIOS GOP display service

- Status: STOCK-KERNEL LIMITATION VERIFIED — OWNER SELECTED HIOS X86-64 W^X EXTENSION
- Date: 2026-12-25
- Kernel release: seL4 17.0.0
- Pinned kernel commit: `62e345c240a15671484530b4e6e069ce266c28d7`
- HIOS source-lock verifier: `tools/verify-sel4-source-lock.sh`

## Finding

The approved display-service architecture requires a bounded read/write, non-executable GOP framebuffer mapping. The currently pinned stock seL4 x86 API does not expose execute permission as a user-page mapping argument.

Evidence from the exact pinned source:

1. `libsel4/arch_include/x86/sel4/arch/types.h` defines `seL4_X86_VMAttributes` values for default/write-back, write-through, cache-disabled, uncacheable and write-combining. There is no execute-never VM attribute.
2. `src/arch/x86/64/kernel/vspace.c`, `makeUserPTE`, passes `xd = 0` to `pte_new`. In the x86 PTE definition, `xd` is the execute-disable bit. A zero therefore leaves the mapping executable.
3. `include/arch/x86/arch/64/mode/object/structures.bf` defines the `xd` field in PML4E, PDPTE, PDE and PTE structures.
4. `src/arch/x86/kernel/vspace.c`, `init_pat_msr`, initializes PAT entry PA3 to `IA32_PAT_MT_UNCACHEABLE`. The pinned libsel4 enum assigns `seL4_X86_Uncacheable = 3`. Thus the existing UC cache attribute is consistent with the kernel's PAT initialization, but it does not solve execute permission.

Exact source links:
- [Pinned x86 VM attributes](https://github.com/seL4/seL4/blob/62e345c240a15671484530b4e6e069ce266c28d7/libsel4/arch_include/x86/sel4/arch/types.h)
- [Pinned x86-64 makeUserPTE](https://github.com/seL4/seL4/blob/62e345c240a15671484530b4e6e069ce266c28d7/src/arch/x86/64/kernel/vspace.c#L952-L967)
- [Pinned x86 PTE bitfield](https://github.com/seL4/seL4/blob/62e345c240a15671484530b4e6e069ce266c28d7/include/arch/x86/arch/64/mode/object/structures.bf)
- [Pinned PAT initialization](https://github.com/seL4/seL4/blob/62e345c240a15671484530b4e6e069ce266c28d7/src/arch/x86/kernel/vspace.c#L506-L526)

## Consequence

The current ADR-0010 statement that the display service receives an RW/NX mapping cannot be implemented with the stock pinned x86 user-page mapping API. A call using `seL4_X86_Page_Map(..., seL4_ReadWrite, seL4_X86_Uncacheable)` is not proof of NX. The project owner selected the HIOS X86-64 W^X extension on 2026-12-25. The stock kernel limitation remains true; it is not an acceptable implementation for the GOP mapping. The modified kernel and matching libsel4 API must be proven to enforce RW/NX before the physical mapping can be enabled.

## Options

### A. Add explicit execute-disable support to the HIOS-pinned seL4 x86 mapping ABI/kernel — recommended

- Extend the x86 page-map interface with an explicit execute-disable attribute/permission.
- Ensure the kernel constructs PTEs with XD=1 only when requested, while preserving existing behavior for mappings that intentionally need execution.
- Update the generated libsel4 API, interface descriptions, HIOS mapping wrappers and all relevant tests.
- Add kernel/API tests proving executable code mappings remain executable and framebuffer/data mappings are non-executable.
- Run QEMU and UEFI/OVMF tests on the exact kernel revision.
- Record the kernel patch and new immutable commit in the HIOS source lock.

Trade-off: HIOS would run a modified seL4 kernel. The upstream formal verification result does not automatically apply to the modified kernel; the changed kernel code and proof assumptions would need review and re-verification before claiming the same assurance.

### B. Keep stock seL4 and explicitly accept an executable framebuffer mapping

- Retain the dedicated display TCB, separate CSpace/VSpace, bounded physical range, UC memory attribute and no direct framebuffer caps for applications.
- Ensure only trusted display-service code can write the mapped range; clients submit bounded surfaces through validated shared-memory/IPC contracts.
- Document that the framebuffer mapping is executable under the stock x86 mapping path and treat this as an accepted residual risk, not NX.
- Keep the service small, single-purpose and restartable.

Trade-off: preserves the stock kernel and its upstream provenance, but does not satisfy W^X for the framebuffer mapping.

### C. Keep all physical framebuffer writes in Bootstrap

Not selected as the target architecture. It would avoid delegating the mapping but would leave the privileged Bootstrap task as the permanent display writer and defeat the accepted service-isolation objective.

## Owner decision — 2026-12-25

**Selected: Option B.** The owner explicitly accepts that the bounded GOP framebuffer mapping created through the stock pinned seL4 x86 page-map path is executable because `makeUserPTE` sets XD=0. This preserves the stock kernel and its upstream provenance, but does not provide W^X for the framebuffer. The acceptance is limited to this residual risk; it does not authorize arbitrary physical mappings, broaden service capabilities, or waive validation and testing requirements.

Option A remains a possible future hardening project if HIOS later requires NX framebuffer mappings. Do not silently imply that Option B provides equivalent protection.

## Remaining implementation gates

- The host-side descriptor validator and in-memory scanout fixture are implemented and tested.
- The dedicated display TCB, child CSpace/VSpace, actual GOP capability mapping and root-writer handoff are not implemented; the owner's risk acceptance does not mean these have been built or tested.
- The execute-policy decision is resolved in favor of the HIOS X86-64 W^X extension. Physical mapping remains blocked until the extension passes kernel/API negative tests, exact modified-kernel build and runtime page-table/execute-fault evidence, and the dedicated display TCB, exact frame-range derivation, UC cache verification, capability isolation and rollback are complete.
- No disk, EFI variable, partition or bootloader changes are involved in either option.
