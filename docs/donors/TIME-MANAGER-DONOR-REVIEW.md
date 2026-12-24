# HIOS Time Manager donor and implementation review

- Review date: 2026-12-24
- HIOS base: `7d6edf11b903fc5a682065bba693afb9c9e9397c`
- Donor: `seL4/util_libs`
- Donor revision reviewed: `ef49a397b7044fc38b609a99a8c6265a97913b8e`
- Relevant upstream files: `libplatsupport/src/local_time_manager.c`, `libplatsupport/src/plat/pc99/ltimer.c`, `libplatsupport/src/plat/pc99/hpet.c`, `libplatsupport/src/plat/pc99/pit.c`
- License observed in the reviewed timer sources: BSD-2-Clause; copyright Data61, CSIRO.

## Decision

Use `local_time_manager.c` as an algorithmic reference for multiplexing multiple deadlines over one clock/timer source. The HIOS implementation in this change is newly authored and does not copy source-code blocks from the donor. Therefore the new HIOS files retain the repository's MIT license and do not incorporate donor source under BSD-2-Clause. If later changes copy or adapt donor code, retain the original copyright/license notices and record the exact copied files and modifications.

## Why this donor

The upstream library is part of the seL4 ecosystem and already demonstrates a user-space time manager over a logical timer abstraction. It provides a useful, auditable reference for timer multiplexing and absolute/relative/periodic deadlines. It is not accepted as a drop-in implementation.

## Rejected donor details

- The PC99 backend's IRQ offset workaround is not imported. HIOS IRQ ownership must remain in the separately controlled seL4 capability/notification path.
- No HPET/PIT MMIO or I/O-port access is introduced by this change.
- No timer interrupt allocation, IRQ routing, firmware parsing or device authority is added.
- No claim is made that HPET, PIT, TSC, ACPI, IOMMU or interrupt remapping is qualified on Target 001.

## HIOS-specific design changes

- Inject a monotonic clock callback; no hardware clock is read by the manager.
- Reuse the existing fixed-capacity, allocation-free HIOS deadline queue.
- Preserve owner and generation checks for cancellation.
- Use checked arithmetic for relative and periodic deadlines.
- Keep a stable public periodic-timer ticket while updating the underlying queue ticket on each period.
- Skip missed periodic intervals without generating catch-up bursts; the next deadline remains phase-locked to the original deadline.
- Bound each poll pass to at most the queue capacity.
- Require single-writer, non-reentrant use. A future integration must enforce this execution model rather than assume it.

## Evidence and limitations

Host unit tests exercise fake-clock success/failure, past deadlines, overflow, one-shot dispatch, periodic phase preservation, stable cancellation handles, and generation cleanup. Sanitizer results are recorded by CI for the exact PR commit. These tests do not qualify hardware timer backends, IRQ delivery, scheduler wakeups, concurrency, or end-to-end runtime integration.
