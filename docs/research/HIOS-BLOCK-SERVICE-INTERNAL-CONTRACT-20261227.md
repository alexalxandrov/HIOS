# HIOS internal block-service contract v1 — validated prototype checkpoint

- **Status:** FS-03 engineering prototype gate passed; this remains an internal draft, not an accepted public ABI.
- **Date:** 2026-12-27.
- **Validated source:** `dd1d81a72d63f295eca6fcafe8b59f57c10a374c`, branch `feature/fs01-isolated-vfs-20261227`.
- **Scope:** bounded, serialized block-service policy core, disposable host file-image provider, and isolated seL4 Block Service TCB with a RAM-only QEMU fixture.
- **Related:** ADR-0008 (PROPOSED), ADR-0009 (accepted limited VFS prototype), FS end-to-end roadmap, `hios_block.h`, `hios_block_service.h`.

This is an implementation contract for the v1 prototype, not a frozen public ABI. It does not authorize physical storage access, an NVMe driver, bus mastering, DMA, IRQ, MMIO, PCI, disk writes or format operations against any owner disk.

## 1. Trust and execution boundary

The block service owns device/volume session policy, request bounds, completion status and write-durability epochs. It does not parse GPT or filesystem metadata, resolve paths, mount filesystems or expose controller registers.

- Bootstrap remains the trusted object creator, capability-policy owner, resource accountant and lifecycle supervisor.
- The isolated Block Service TCB has a dedicated CSpace/VSpace, a receive-only endpoint, private provider state and a bounded shared request page.
- The client endpoint capability is minted with Call/Reply authority and a kernel-derived badge. The client packet cannot nominate a badge or rights.
- The service receives no root CNode, Untyped, IRQControl, I/O-port, PCI, MMIO, DMA or IOMMU authority.
- The policy core is single-threaded and serialized. It uses no heap allocation, locks or asynchronous queue.
- Provider callbacks and context are borrowed and must remain valid for the full service lifetime.

The QEMU TCB provider is a private one-logical-block RAM image used only to prove service isolation, IPC, request ordering and lifecycle. The host POSIX file-image provider is a separate test fixture; it is not exposed to the seL4 TCB and is not a hardware adapter.

## 2. Device, volume and session identity

A provider exposes a nonzero device ID, nonzero device generation, block count, block size and maximum transfer size. v1 accepts 512-byte and 4096-byte logical blocks. Maximum transfer is bounded by both provider geometry and `HIOS_BLOCK_MAX_TRANSFER_BLOCKS` (128).

A trusted grant binds:
- one nonzero kernel-derived client badge;
- one nonzero volume ID and volume generation;
- a device-relative first LBA and block count;
- INFO, READ, WRITE and FLUSH rights;
- a generation-tagged session token.

The opaque token encodes the service generation, session-slot generation and slot ID. The server-side session object retains the volume generation, first LBA, count and rights. INFO returns the granted volume ID/generation and geometry; it does not reveal the parent-device first LBA.

The granted range is validated against device geometry with subtraction-based checks (`count <= device_count - first_lba`). Client requests use an LBA relative to the granted volume. The service calculates the absolute LBA only after validating the relative range. A raw LBA, device ID or volume name is never authority by itself.

WRITE and FLUSH are paired in v1: a session that can write must also be able to explicitly flush; FLUSH without WRITE is not granted. The service permits at most eight active sessions and rejects duplicate active badges.

## 3. Request envelope and shared-page data window

The fixed request contains magic, version, opcode, nonzero sequence, opaque session token, relative LBA, block count, byte count and zero-only flags/reserved fields. Opcodes are INFO, READ, WRITE and FLUSH. There is no caller pointer, physical address, device name or caller-provided badge in the packet.

The isolated TCB uses one bounded 4 KiB shared page with fixed request, response and transfer-data fields. The v1 test transport limits data to one 512-byte logical block. Direction is implied by opcode:
- WRITE copies the shared data field into private service staging before provider dispatch.
- READ fills private service staging and copies successful returned bytes into the shared data field.
- INFO and FLUSH have no data payload and require an empty transfer field.
- The provider callback receives only the service's private staging buffer, not a client pointer.

The host policy API accepts a caller-owned staging pointer from its trusted test harness. It checks the exact byte count and rejects overlap with request, response, service, provider descriptor and provider context. A separate transfer-frame capability is a possible future extension for larger or multi-block TCB transfers; it is not part of this serialized one-block v1 transport.

Malformed envelopes, invalid staging windows and unauthenticated badges fail before sequence consumption. For a syntactically valid envelope authenticated by the right badge/session, a strictly increasing sequence is consumed before rights, volume-range or provider execution checks. Replays and non-increasing values are rejected.

## 4. INFO, READ, WRITE and FLUSH semantics

- **INFO:** requires the distinct INFO right and an empty data payload. It returns the granted volume ID, volume block count, volume generation, block size, maximum transfer ceiling and rights granted to that session. It does not return the underlying device's first LBA, provider pointer or controller details. A read-only session without INFO is denied.
- **READ:** covers whole logical blocks only. The service reports exact bytes completed. On I/O error or short read the caller discards the entire staging window; partially filled data is not treated as successful.
- **WRITE:** submits whole logical blocks. Successful provider completion means bytes reached the provider's volatile completion boundary, not stable storage. A successful WRITE returns `durable = 0`. The service advances its write epoch whenever any bytes were modified, including a partial/torn write reported with an error.
- **FLUSH:** only after the provider flush callback succeeds does the service set `durable_epoch = write_epoch` and return `durable = 1`. A failed FLUSH leaves the prior durable epoch unchanged and returns FLUSH_FAILED or a more specific device-gone/quarantined status.
- **Ordering:** v1 is one synchronous operation at a time. FLUSH is ordered after earlier accepted operations and before later operations in that service instance. No queue reordering or write coalescing is permitted.
- **Short/torn I/O:** partial bytes are surfaced exactly; the operation is not reported successful. A partial WRITE still advances the write epoch so the caller cannot mistake modified volatile state for no side effect.
- **Retry:** the service does not retry writes automatically. Retrying a non-idempotent higher-level transaction requires an explicit recovery policy.

The durable epoch is service-local observability, not a filesystem transaction ID or proof that a device with dishonest cache semantics has persisted data. INFO/READ/WRITE/FLUSH responses echo the request sequence and typed status; responses also expose write/durable epochs and exact completed bytes where applicable. INFO alone carries volume geometry/rights metadata.

## 5. Device disappearance, timeout and reset

- DEVICE_GONE transitions the service to a terminal gone state; later requests fail without reaching the provider.
- TIMEOUT and RESET transition it to QUARANTINED; later requests fail closed.
- A timeout is not cancellation. The service must not recycle a staging buffer or TCB memory until the trusted supervisor has independently established provider quiescence and revoked any outstanding access.
- v1 does not implement automatic reset/rebind. Recovery requires a separately reviewed supervisor operation, a confirmed quiescent provider, a new device generation and fresh sessions. Old session tokens must never be revived.
- The host fixture can deterministically simulate short/torn writes, I/O failure, flush failure, device removal and timeout. It cannot establish real controller/DMA cancellation or hardware durability.

## 6. Deterministic image providers and evidence

Host file-backed fixture:
- creates a new temporary file in the CI runner's temporary directory;
- keeps a separate volatile view in memory and writes it to the file only on FLUSH using pwrite/fdatasync;
- closes and reopens the file to verify unflushed-write loss and successful-FLUSH persistence;
- injects a 100-byte torn write and failed FLUSH, then verifies response fields and resulting bytes;
- removes the temporary file during test cleanup.

QEMU fixture:
- uses a private one-logical-block RAM image inside the isolated Block Service TCB;
- verifies INFO, initial READ, WRITE, volatile READ, FLUSH, partition-boundary rejection, post-FLUSH READ and graceful stop/revoke;
- is intentionally RAM-only and proves no physical controller authority, not a hardware driver.

The host Storage Host Core test passed strict compilation, ASan/UBSan and CMake/CTest 8/8. QEMU passed 10/10 cold boots and the bounded Supervisor/Display fault-injection suite. UEFI/OVMF passed 10/10 cold boots from the exact-source removable GPT/FAT32 image with GOP banner write/readback (588 pixels). Exact workflow evidence is recorded in `docs/STATUS.md`.

## 7. Remaining limits and FS-03 exit gate

The FS-03 internal engineering prototype gate is complete. It is not a public ABI freeze or production device qualification:
- the QEMU TCB provider is RAM-only and single-block;
- the POSIX file provider is a host test fixture, not a seL4 storage-driver backend;
- power loss is simulated by discarding volatile state and reopening the temporary file;
- there is no physical NVMe/AHCI/USB driver, DMA, IRQ, MMIO, PCI or IOMMU path;
- no filesystem write transaction, journaling or crash-recovery protocol is implemented;
- no formal-proof or whole-system security certification is claimed.

FS-04 remains a separate format decision. Prepare a comparison and PROPOSED ADR; only the project owner may accept the permanent writable filesystem format.