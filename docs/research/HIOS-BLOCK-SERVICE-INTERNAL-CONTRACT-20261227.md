# HIOS internal block-service contract v1

- **Status:** FS-03 host policy prototype in progress.
- **Date:** 2026-12-27.
- **Scope:** bounded, serialized, host-testable block-service policy core and deterministic image provider contract.
- **Related:** ADR-0008 (PROPOSED), ADR-0009 (accepted limited VFS prototype), FS end-to-end roadmap, `hios_block.h`, `hios_block_service.h`.

This document defines an internal prototype contract, not a frozen public ABI. It does not authorize physical storage access, an NVMe driver, bus mastering, DMA, IRQ, MMIO, PCI, disk writes or format operations against any owner disk. The first provider is an in-memory synthetic image only.

## 1. Trust and execution boundary

The block service owns device/volume session policy, request bounds, completion status and write-durability epochs. It does not parse GPT or filesystem metadata, resolve paths, mount filesystems or expose controller registers.

- Bootstrap remains the trusted object creator and lifecycle supervisor.
- VFS and filesystem services receive only volume-scoped block sessions. They do not receive controller, PCI, IRQ, MMIO, DMA or IOMMU authority.
- A session is granted by trusted control-plane code. There is no RPC operation for creating, escalating or revoking rights.
- Caller identity is the kernel-derived endpoint badge supplied out of band. A request packet cannot nominate its badge or rights.
- The initial policy core is single-threaded and serialized. It uses no heap allocation, locks or asynchronous queue.
- Provider callbacks and context are borrowed and must remain valid for the full service lifetime.

The current code is the host-testable policy core. It is not yet a dedicated block-service TCB or a seL4 IPC transport. The latter is a later FS-03 gate.

## 2. Device and volume identity

A provider exposes a nonzero device ID, nonzero generation, block count, block size and maximum transfer size. v1 accepts 512-byte and 4096-byte logical blocks. Maximum transfer is bounded by both provider geometry and `HIOS_BLOCK_MAX_TRANSFER_BLOCKS` (128 blocks).

A trusted grant binds:

- a nonzero kernel-derived client badge;
- a nonzero volume ID and volume generation;
- a device-relative first LBA and block count;
- independent READ, WRITE and FLUSH rights;
- a generation-tagged session token.

The granted range is validated against device geometry with subtraction-based checks (`count <= device_count - first_lba`). Client requests use an LBA relative to the granted volume. The service calculates the absolute LBA only after validating the relative range. A raw LBA, device ID or volume name is never authority by itself.

WRITE and FLUSH are paired in v1: a session that can write must also be able to explicitly flush; FLUSH without WRITE is not granted. READ-only sessions cannot write or flush. The service permits at most eight active sessions and rejects duplicate active badges.

## 3. Request envelope and staging buffer

The fixed request contains magic, version, opcode, nonzero sequence, opaque session token, relative LBA, block count, byte count and zero-only flags/reserved fields. Opcodes are READ, WRITE and FLUSH. There is no caller pointer, physical address, device name or caller-provided badge in the packet.

READ and WRITE require:
- a nonzero block count;
- count no greater than both the provider limit and 128;
- an exact byte count equal to `block_count * block_size`, with checked multiplication;
- a non-null staging window large enough for the request.

FLUSH has zero LBA, count and byte count and no data window. Request, response, service state, provider descriptor and staging window must not overlap. The v1 host API models a service-owned staging buffer; a future seL4 transport must map a separately granted bounded page/window and must not accept client physical addresses.

Malformed envelopes and invalid staging windows are rejected before sequence consumption. For a syntactically valid envelope authenticated by the right badge/session, a strictly increasing sequence is consumed before rights, volume-range or provider execution checks. Replays and non-increasing values are rejected. Session tokens include a generation; revocation advances the generation, and a slot retires rather than wrapping at exhaustion.

## 4. READ, WRITE and FLUSH semantics

Provider callbacks are synchronous and serialized. They return an explicit provider status and exact completed-byte count. Returning success with fewer bytes than requested is normalized to SHORT_IO. A provider reporting more bytes than requested is a protocol violation and quarantines the service.

- **READ:** the service reports bytes completed. On an I/O error or short read the caller must discard the entire staging window; partially filled data is not a successful read.
- **WRITE:** successful provider completion means the requested bytes reached the provider's volatile completion boundary, not stable storage. A successful WRITE always returns `durable = 0`. The service advances a monotonically increasing write epoch whenever any bytes were modified, including a partial/torn write reported with an error.
- **FLUSH:** only after the provider flush callback succeeds does the service set `durable_epoch = write_epoch` and return `durable = 1`. A failed flush leaves the prior durable epoch unchanged and returns FLUSH_FAILED (or the more specific device-gone/quarantined status). A later flush may make prior completed writes durable.
- **Ordering:** v1 is one synchronous operation at a time. A FLUSH is ordered after all earlier operations and before later operations in that service instance. No queue reordering or write coalescing is permitted.
- **Short/torn I/O:** partial bytes are surfaced exactly; the operation is not reported successful. A partial WRITE still advances the write epoch so the caller cannot mistake modified volatile state for no side effect.
- **Retry:** the service does not retry writes automatically. Retrying a non-idempotent higher-level transaction requires an explicit recovery policy; the block layer does not infer one.

The durable epoch is service-local observability, not a filesystem transaction ID or proof that a device with dishonest cache semantics has persisted data.

## 5. Device disappearance, timeout and reset

- DEVICE_GONE transitions the service to a terminal gone state; later requests fail without reaching the provider.
- TIMEOUT and RESET transition it to QUARANTINED; later requests fail closed.
- A timeout is not cancellation. The service must not recycle a staging buffer or TCB memory until the trusted supervisor has independently established provider quiescence and revoked any outstanding access.
- v1 does not implement automatic reset/rebind. Recovery requires a separately reviewed supervisor operation, a confirmed quiescent provider, a new device generation and fresh sessions. Old session tokens must never be revived.
- The host fixture can deterministically simulate short/torn writes, I/O failure, flush failure, device removal and timeout. It cannot establish real controller/DMA cancellation or hardware durability.

## 6. Deterministic image provider and test evidence

The regression fixture is a fixed-size in-memory image with separate volatile and durable byte arrays:

- WRITE changes only the volatile image.
- FLUSH copies volatile to durable only on success.
- Simulated power loss discards unflushed state by restoring volatile bytes from durable bytes.
- Fault injection can stop a write after a chosen byte prefix or make FLUSH fail.
- No host file, physical block device or external media is opened.

The host test covers session creation, volume-relative addressing, badge mismatch, read-only denial, sequence replay, volume-boundary rejection, alias rejection, short staging buffers, non-durable writes, successful flush, torn writes, failed flush, power-loss rollback, revocation/generation invalidation, device removal and timeout quarantine. The same test is compiled into normal and ASan/UBSan runs and added to CMake/CTest.

## 7. Remaining FS-03 exit gates

1. Review this contract and host policy core against the pinned seL4 IPC/object model; do not freeze a public ABI.
2. Add a dedicated block-service TCB with a receive-only endpoint, per-client badge-bound sessions and bounded staging buffers/capability inventory.
3. Add a disposable image-backed provider in QEMU and verify service lifecycle, request bounds, rights, flush ordering and fault injection on the exact source revision.
4. Add supervisor-mediated quiescence/recovery and device-generation replacement tests.
5. Keep the GPT parser separate and preserve its existing fail-closed behavior.
6. Keep all physical Target 001 NVMe access blocked until the DMA/IOMMU and interrupt-remapping gates are separately accepted and qualified.

FS-03 is not complete until the host provider, isolated TCB transport and disposable QEMU acceptance gates pass. FS-04 writable filesystem selection remains a separate PROPOSED decision and requires project-owner acceptance.

