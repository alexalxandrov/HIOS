# ADR-0010: Isolated GOP display service and scanout ownership

- Status: ACCEPTED — limited Display control-plane prototype; GOP delegation remains gated (2026-12-26)
- Date: 2026-12-26
- Decision owner: HIOS project owner

## Context

HIOS currently has a Bootstrap-owned GOP diagnostic framebuffer path and a CPU software graphics core. The graphics core composes off-screen surfaces and can convert a composed surface into supported scanout formats, but it is not an isolated display service. Allowing arbitrary clients or the Bootstrap root task to retain routine scanout write access would weaken service boundaries and complicate recovery.

The desktop product reference is macOS Tahoe 26. The detailed visual and interaction requirements are maintained in [the Tahoe 26 desktop reference](../research/MACOS-TAHOE-26-DESKTOP-REFERENCE.md).

## Decision

Create a dedicated, isolated, single-purpose display service. Bootstrap remains responsible for obtaining GOP mode metadata before ExitBootServices, validating and reserving the physical framebuffer range, creating the required frame capabilities, configuring the service CSpace/VSpace, starting and supervising its TCB, and revoking its authority during teardown/recovery.

The project owner explicitly approved delegation of narrowly bounded GOP framebuffer access to this dedicated service. This approval is not permission to write to physical disks, alter partitions, change EFI variables, replace bootloaders or install HIOS on the laptop.

### Authority granted to display service

- Only the exact validated GOP framebuffer page range needed for scanout.
- A bounded read/write, non-executable mapping (RW/NX) using the HIOS X86-64 seL4 execute-rights extension and the verified UC cache attribute. The bootstrap now has a negative Page Map test proving that an explicit Execute request against the GOP device-frame capability is rejected; device-frame caps default to no Execute authority. A debug-build-only PTE readback audit now verifies the installed leaf PTE has XD=1 and PAT selector index 3 (PAT=0, PCD=1, PWT=1), and verifies the live PAT MSR PA3 is UC. It passed on exact-head OVMF, including ten independent cold boots; the readback is `XD=1`, `PAT/PCD/PWT=0/1/1`, `PAT index=3`, `PA3=0`, `RW=1`, `Present=1`, and zero Execute authority. The ordinary-RAM one-way seal closes writable descendants for frames in the trusted retype lineage, but the kernel prototype is not a general reverse map for arbitrary overlapping physical objects. See [the execute-policy research note](../research/SEL4-X86-GOP-EXECUTE-POLICY.md) and [the W^X extension design](../research/SEL4-X86-64-WX-KERNEL-API-EXTENSION-DESIGN.md).
- The mapping must use the architecture's correct device/uncached memory attributes; this must be verified against the pinned seL4 x86 implementation and firmware memory map before enabling writes.
- Read-only display mode metadata: width, height, pitch/stride, pixel format and mapped byte length.
- HIOS-owned compositor/render buffers and narrowly scoped IPC endpoints/shared pages as needed.

### Authority explicitly not granted

- Root CNode or Untyped capabilities.
- Arbitrary physical-memory mapping or arbitrary MMIO.
- PCI configuration access, I/O ports, DMA, IOMMU, IRQControl or device-reset authority.
- Access to unrelated firmware memory.
- Authority for applications to map the physical framebuffer directly.
- Storage writes, EFI variable writes or boot-chain modification.

### Service responsibilities

1. Validate the complete mode descriptor with checked arithmetic before any access.
2. Own all routine writes to scanout memory after service startup.
3. Accept only bounded HIOS surface/frame requests through a fixed IPC contract.
4. Validate source dimensions, stride, format, damage rectangles and buffer lengths before rendering.
5. Clip all rectangles and reject overflow, malformed metadata and stale generation IDs.
6. Keep the existing serial/headless diagnostic path as a recovery channel.
7. Expose a bounded status/health protocol; Bootstrap supervises deadline, quiescence, revocation and restart generation.
8. Do not grant raw framebuffer capabilities to ordinary applications or the future window manager.

### Initial implementation sequence

1. Host-test a pure C scanout descriptor validator and rectangle/stride arithmetic.
2. Build a deterministic in-memory display-service fixture and test it under ASan/UBSan.
3. Add the dedicated display TCB, own CSpace/VSpace, resource-ledger identity and rollback journal.
4. Complete and validate the HIOS X86-64 W^X kernel/libsel4 extension. Only then map the exact GOP frame range RW/NX with verified UC attributes, and prove no other physical range is mapped.
5. Move routine scanout writes out of Bootstrap and into the service.
6. Integrate the existing compositor and Tahoe-oriented shell incrementally.
7. Run exact-head host, sanitizer, QEMU and UEFI/OVMF tests. Physical Target 001 testing remains a separately approved and controlled operation.

## Current implementation snapshot (2026-12-26)

- PR #111 integrates a generation-tagged resident Display TCB with its own CSpace, VSpace/ASID, private IPC page, one attenuated response Notification, bounded PING/invalid-op/stale-generation/STOP handling, resource quotas and rollback journal.
- The current Display TCB has **zero GOP/framebuffer/device-memory capabilities**. It does not map or write scanout. Bootstrap still owns the GOP mapping and is the only scanout writer. The owner-approved delegation described above is a future step, not an already completed transfer.
- PR #112 adds a debug-build audit of the effective Bootstrap GOP leaf PTE and live PAT MSR. Ten independent OVMF cold boots verified exact frame identity, XD=1, RW=1, Present=1, PAT index 3 with PA3=UC, and no Execute authority on the device cap. This is not a general physical-frame alias reverse map or a formal proof.
- The resident Display control-plane and GOP PTE audit passed exact-head QEMU/OVMF workflows. Physical Target 001 qualification and any future transfer of scanout authority remain separate gates.

## Security and correctness constraints

- No framebuffer mapping is created from unchecked firmware metadata.
- Do not use the stock unmodified x86 mapping path for framebuffer delegation: its `makeUserPTE` implementation sets XD=0. The HIOS extension must set XD=1 for this mapping and reject Execute requests against the device-frame capability. Current per-PTE checks are not a complete physical-frame-wide W^X guarantee; the alias-exclusion gap is documented in the W^X extension design.
- Validate pitch >= minimum row bytes, width/height bounds, bytes-per-pixel and supported pixel layout.
- Keep GOP authority in Bootstrap until the debug PTE audit proves the exact mapped device frame, XD=1, RW=1 and UC PAT selector on the exact hosted QEMU/OVMF head; an Execute-denial syscall result alone is not a PTE readback.
- Check every multiplication, addition, page-rounding operation and physical-end calculation for overflow.
- The service must not assume GOP framebuffer memory is ordinary cacheable RAM.
- No write is permitted outside the exact mapped page range, including row padding unless explicitly included in the validated mapping contract.
- Teardown must establish service quiescence and revoke mapping authority before releasing/reusing backing objects.
- A timeout alone is not cancellation and does not prove the service stopped touching the framebuffer.
- If cache attributes or physical-range ownership cannot be proven, fail closed and retain the diagnostic console without starting the display service. The W^X extension must be validated before physical mapping; this decision does not waive any other safety gate.

## Consequences

Positive:
- Bootstrap no longer needs to be the long-lived display writer.
- A display fault is contained to a service boundary and can be supervised.
- The compositor and shell can evolve without granting applications device authority.

Costs:
- Additional TCB, CSpace, VSpace, page-table, frame and rollback accounting.
- Correct x86 device-memory/cache-attribute handling is a hard prerequisite.
- GOP is a boot-time output path, not a replacement for a future native GPU driver or display-mode service.
- This does not qualify Intel UHD 620 acceleration.

## Reversal

The service can be disabled and the serial/headless diagnostic path retained. Do not silently fall back to root-task framebuffer writes after the service has acquired scanout ownership.
