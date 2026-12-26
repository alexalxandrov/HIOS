# seL4 X86-64 execute and cache policy for HIOS GOP

Status: **HIOS X86-64 W^X extension selected; GOP device PTE/XD/UC readback audit passed exact-head hosted QEMU and UEFI/OVMF validation in Draft PR #105.**

- Pinned kernel: seL4 17.0.0, commit `62e345c240a15671484530b4e6e069ce266c28d7`.
- Canonical architecture decision: [ADR-0010](../adr/0010-isolated-gop-display-service.md).
- Kernel extension: [X86-64 W^X design](SEL4-X86-64-WX-KERNEL-API-EXTENSION-DESIGN.md).

## Stock-kernel limitation

The unmodified pinned x86 Page Map path constructs a 4-KiB user PTE with `xd = 0`. The legacy API therefore cannot prove a non-executable GOP mapping. `seL4_X86_Uncacheable` selects a cache policy; it does not set Execute Disable. The stock mapping path must not be used for Display scanout delegation.

Relevant pinned sources:
- [X86-64 `makeUserPTE`](https://github.com/seL4/seL4/blob/62e345c240a15671484530b4e6e069ce266c28d7/src/arch/x86/64/kernel/vspace.c#L952-L967).
- [X64 frame/PTE structures](https://github.com/seL4/seL4/blob/62e345c240a15671484530b4e6e069ce266c28d7/include/arch/x86/arch/64/mode/object/structures.bf).
- [x86 VM attribute values](https://github.com/seL4/seL4/blob/62e345c240a15671484530b4e6e069ce266c28d7/libsel4/arch_include/x86/sel4/arch/types.h).
- [PAT initialization](https://github.com/seL4/seL4/blob/62e345c240a15671484530b4e6e069ce266c28d7/src/arch/x86/kernel/vspace.c#L506-L526).

## Owner decision

The project owner selected the HIOS X86-64 kernel/libsel4 W^X extension on 2026-12-25. The earlier temporary Option B acceptance of an executable framebuffer under stock seL4 is superseded and is not current policy. The required GOP mapping is read/write, execute-disabled (RW/NX), using the pinned kernel's verified uncacheable (UC) memory type.

An HIOS kernel fork is a modified seL4 configuration. Upstream formal proof claims do not automatically transfer to this fork; the formal X64 model/refinement obligations remain open.

## Current implementation and evidence boundary

The current branch contains the following relevant mechanisms:

1. The X64 frame-cap Execute authority is independent of the legacy four-field rights constructor. CNode Copy/Mint attenuates Execute; newly retyped device frames default to no Execute authority.
2. Page Map intersects requested Execute with frame-cap authority, rejects Execute requests for device frames, and rejects a single writable+executable mapping.
3. The one-way `seL4_X86_Page_MakeExecutable` transition is limited to an unmapped 4-KiB non-device RAM frame with final-capability authority. It removes Write before granting Execute; a remaining duplicate capability blocks the transition.
4. The GOP bootstrap path requests `seL4_ReadWrite` plus `seL4_X86_Uncacheable`. It also probes that an explicit Execute request against the first GOP device-frame cap is rejected.
5. The current Draft PR adds a debug-build-only kernel audit at the leaf PTE installation point. It reads back the stored PTE fields and verifies: the PTE physical address equals the device-frame capability address; `XD=1`; `PAT=0`, `PCD=1`, `PWT=1` (PAT selector index 3); `RW=1`; `Present=1`; and Execute authority on the device cap remains zero. The pinned kernel's PAT initialization programs PA3 as `IA32_PAT_MT_UNCACHEABLE`, so selector index 3 denotes UC.

The exact diagnostic marker is `HIOS_GOP_PTE_AUDIT`. The UEFI/OVMF workflow requires it on the primary boot and every cold boot. This is a readback of the installed leaf PTE in the debug kernel, not merely a check of the Page Map return code. The implementation is not validated until the exact-head QEMU and OVMF runs pass.

## Remaining W^X scope

- Per-PTE W^X does not, by itself, prevent writable and executable aliases of one physical RAM frame.
- The one-way sealing path prevents writable descendants of a sealed RAM frame in its single trusted Untyped-retype lineage. The current implementation is not a general reverse map for arbitrary independently-created overlapping physical objects.
- Device frames are non-executable by default, and Page Map explicitly rejects an Execute request for them. The new PTE audit verifies the resulting device PTE's XD and UC selector.
- The kernel/API modification, generated ABI consumers, IA32 compatibility, formal X64 model/refinement, and broader alias model remain separate review gates.

Do not claim complete general-purpose physical-frame-wide W^X or inherited upstream formal verification from these tests.

## Display authority boundary

PR #103 validates a dedicated Display control-plane TCB, separate CSpace/VSpace, private IPC and complete startup rollback. It deliberately delegates zero GOP frames. Bootstrap remains the current scanout writer until the W^X/PTE, exact-range, capability-isolation and rollback gates are closed. No physical Target 001 operation is implied or authorized by hosted CI.