# HIOS isolated block-service contract — draft v1

- **Status:** DRAFT for internal engineering review; not an accepted public ABI.
- **Date:** 2026-12-27.
- **Scope:** serialized, capability-controlled block I/O through disposable image-backed providers.
- **Related:** ADR-0002 (PROPOSED), ADR-0003 (PROPOSED), ADR-0004 (PROPOSED), ADR-0008 (PROPOSED), ADR-0009 (ACCEPTED — limited VFS prototype), FS-00 through FS-03.
- **Validated implementation checkpoint:** `dd1d81a72d63f295eca6fcafe8b59f57c10a374c` on `feature/fs01-isolated-vfs-20261227`.
- **Implementation state:** policy core, INFO/READ/WRITE/FLUSH, isolated Block Service TCB, host file-backed test provider and QEMU RAM-image fixture passed the current FS-03 host/QEMU/UEFI engineering gates.

This document records the internal prototype contract. It is not a frozen public ABI and does not authorize physical storage access. The host file-backed provider is a CI fixture; the QEMU TCB uses a private one-block RAM image. Neither path accesses an owner disk or a physical controller.

## 1. Purpose and scope

Create a separate block-service boundary between filesystem/partition services and storage providers.

The block service is responsible for:
- identifying a logical block device object and its geometry;
- granting per-session, generation-bound rights to that object;
- validating each request's LBA range, block count, buffer direction, size and sequence;
- serializing requests and reporting completion separately from durability;
- ordering WRITE and FLUSH operations for the same logical device;
- containing provider failures and invalidating stale sessions after restart.

The provider is responsible for the mechanics of a particular block source (initially a host/QEMU image fixture), not for filesystem or path policy.

Out of scope for v1:
- physical NVMe, AHCI, USB mass-storage or other hardware-controller access;
- PCI enumeration/configuration, BAR/MMIO, IRQ, DMA, IOMMU or bus-master authority;
- partition-table writes, format, discard/trim, secure erase, firmware commands or device administration;
- filesystem parsing, VFS path resolution, file permissions, journaling or crash recovery;
- concurrent requests, multi-queue operation, asynchronous completion or an unbounded worker pool;
- public ABI stability or automatic retry of an uncertain write.

## 2. Trust and authority boundaries

Candidate data path:

`VFS session -> filesystem service -> partition object -> block session -> block service -> image/provider adapter`

For the initial implementation the filesystem/partition layers may remain host-testable modules, but the authority model must not collapse these responsibilities into a single raw-LBA API.

- Bootstrap/Supervisor remains the trusted object creator, capability-policy owner, resource accountant and lifecycle executor.
- The block service receives only its own TCB/CSpace/VSpace, its endpoint, bounded request/buffer capabilities and the exact provider object needed for the fixture.
- The block service receives no root CNode, Untyped, IRQControl, I/O-port, PCI, MMIO, DMA or IOMMU authority.
- A filesystem parser receives only a block session with explicit rights and a bounded buffer; it does not receive provider internals or a physical address.
- A client packet cannot create authority by naming a device, namespace, partition, LBA, CSpace slot or service.
- A session token is an identifier, not authority by itself. The trusted kernel-derived endpoint badge and session generation must both match.
- Buffer memory is transferred/mapped as a bounded capability with an explicit direction. A numeric address or an arbitrary client pointer is never accepted as a buffer capability.
- A raw LBA is meaningful only after authorization against a granted device/partition object and range.

## 3. Device object and geometry

A logical block-device object has an opaque identity and generation, owned by the block service.

Required geometry:
- `block_count`: nonzero number of addressable logical blocks;
- `block_size`: initially support 512 or 4096 bytes, matching the current bounded read implementation;
- `max_transfer_blocks`: nonzero and no greater than 128 for v1;
- read/write/flush feature bits established by the trusted provider registration, not by the client request;
- device generation and online/offline state.

All arithmetic must be checked before provider invocation:
- require `block_count > 0`, valid supported block size and a nonzero transfer limit;
- require `1 <= request.block_count <= max_transfer_blocks`;
- require `request.lba < block_count` and `request.block_count <= block_count - request.lba`;
- check multiplication `block_count * block_size` for overflow before conversion to `size_t`;
- require the mapped buffer length to cover the exact byte count;
- reject misaligned or undersized buffers according to the provider's declared alignment contract;
- reject requests whose range or byte count overflows, even if a later provider might truncate it.

The current `HIOS_BLOCK_MAX_TRANSFER_BLOCKS=128` is an upper bound, not a requirement to allocate a 512 KiB buffer per client. Request metadata stays in a fixed, bounded IPC/shared page; data uses a separately granted bounded buffer capability. The initial service remains serialized and permits one in-flight request at a time.

## 4. Sessions, handles and rights

A block session is created only by trusted control-plane setup and is bound to:
- one nonzero kernel-derived endpoint badge;
- one device/partition object identity and generation;
- a rights mask;
- a session slot/generation;
- fixed request and buffer quotas.

Proposed v1 rights:
- `INFO`: query geometry and supported operation flags;
- `READ`: read logical blocks;
- `WRITE`: write logical blocks;
- `FLUSH`: request a durability barrier for earlier writes.

The first read-only bring-up grants only `INFO|READ`. A later disposable-image write test may grant `INFO|READ|WRITE|FLUSH` to a dedicated test session. There is no general client RPC for granting rights. No `DISCARD`, `FORMAT`, `RAW_ADMIN` or controller-admin right exists in v1.

Rules:
- A request is authorized only if the received badge, live session generation, object generation and operation right all match.
- A device removal, service restart, failed recovery or generation change invalidates old sessions and all outstanding request identifiers.
- A raw device name, partition ordinal, GUID or LBA does not substitute for a granted handle.
- A partition-scoped block handle restricts the allowed LBA range. Filesystem code receives partition-relative block ranges, not authority over the whole parent device.
- Session revocation prevents new requests and does not permit buffers to be reclaimed until the old service/provider is quiescent and outstanding operations are known to have stopped or been contained.

## 5. Request/response model

The current internal C packet is fixed-width, versioned and bounded in `hios_block_service.h`. Its layout remains an implementation detail for this prototype and is not a frozen public ABI.

Common request envelope:
- magic and protocol version;
- opcode;
- strictly increasing per-session sequence number;
- opaque session token. The token binds service generation and session-slot generation; the trusted server-side session also retains volume generation;
- device/partition-relative LBA and block count for data operations;
- exact data byte count and zero-required flags/reserved fields.

The isolated v1 TCB transport uses one bounded 4 KiB shared page with fixed request, response and 512-byte transfer-data regions. Opcode defines the data direction. No caller pointer, physical address, arbitrary offset or caller-selected buffer identity is accepted. The TCB copies payloads to/from private service staging before invoking provider callbacks.

Proposed operations:

| Operation | Required right | Semantics |
|---|---|---|
| INFO | INFO | Return only the granted volume ID, volume block count, volume generation, block size, transfer ceiling and rights granted to this session. No parent LBA or provider details; no side effects. |
| READ | READ | Read exactly the requested whole logical blocks, subject to provider completion status. |
| WRITE | WRITE | Submit exact whole logical blocks; completion does not imply durability. |
| FLUSH | FLUSH | Establish a persistence barrier for earlier accepted writes to the same logical device. |

No byte-granular or unaligned operation is defined at this layer. Partial-block read/modify/write, allocation policy and metadata transactions belong above the block service and require their own serialization and recovery design.

Every response returns the echoed request sequence, typed status, write/durable epochs, exact transferred byte count when meaningful and a durability indication only for a successful FLUSH. INFO additionally returns the granted volume metadata and session-rights mask. Responses do not expose provider pointers, physical addresses, controller registers, parent-device first LBA or internal object addresses.

A well-formed, authenticated request consumes its sequence even if it is denied by the operation right or fails in the provider. Invalid envelopes and unauthenticated badges do not advance the sequence. Replays and lower sequences fail closed.

## 6. READ semantics

- READ covers whole logical blocks only.
- A successful READ reports the exact number of completed blocks and bytes; successful short reads are not silently converted to full success.
- On any error, the caller must discard the destination buffer unless the response explicitly reports a valid completed prefix and the upper layer deliberately supports prefix handling.
- The initial filesystem integration should treat a failed multi-block read as unusable data and discard the entire destination range.
- Provider errors map to a bounded block-service status; arbitrary provider error codes are not passed directly to clients.
- READ never changes device contents and may be granted independently from WRITE.

## 7. WRITE and partial-failure semantics

WRITE completion and durability are distinct.

- WRITE submits complete logical blocks within the authorized object range.
- A response with status OK means the provider reported completion of the requested blocks according to its write callback contract. It does **not** mean those blocks are persistent across power loss.
- If a write fails after zero or more blocks were modified, the service reports the completed prefix when it is known; otherwise it returns an indeterminate I/O result. The caller treats the affected range as potentially modified.
- A multi-block WRITE is not atomic in v1. The service must not promise all-or-nothing semantics.
- After a timeout, reset or uncertain provider result, the service must not automatically retry a WRITE: the first attempt may have partially or fully reached the image/device.
- A caller that needs safe metadata updates must use an upper-layer transaction/recovery protocol and must not infer transaction atomicity from block request boundaries.
- The first write tests use only disposable generated images. Fault injection must cover failure before any block, after a completed prefix, and a torn logical block/sector where the image provider can model it.

## 8. FLUSH and durability

FLUSH is a barrier, not a synonym for successful WRITE.

For one logical device:
- The single-threaded v1 service establishes a total order of accepted requests.
- A successful FLUSH waits for all earlier accepted WRITEs to that object to reach the provider and for the provider's persistence operation to succeed.
- FLUSH may not be acknowledged as durable if the provider has no persistence operation or reports an error.
- A successful WRITE followed by a failed FLUSH is reported as written-but-not-confirmed-durable; upper layers must treat the affected metadata/data as potentially lost after power failure.
- A later FLUSH does not retroactively make a prior failed WRITE a known-good transaction; the caller must reconcile state using its own transaction protocol.
- If the backend has a volatile cache, the provider must define what FLUSH makes persistent. For a file-backed host fixture this means using a real host persistence primitive and reporting failure, not just copying into an in-memory buffer.
- A memory-only fixture may implement deterministic volatile/durable snapshots for tests, but it must label this as a simulated durability model and not claim host or physical persistence.

Cross-session ordering is device-wide, not per filename or LBA. The serialized v1 service provides the total order; a future concurrent/queued service must explicitly preserve or revise these barrier rules.

## 9. Timeout, reset, disappearance and restart

- A supervisor deadline is not cancellation of a synchronous request/provider callback.
- A timeout means completion may be unknown. In particular, a WRITE may have modified some or all of its range.
- The service is stopped/quiesced and its endpoint/session/buffer capabilities are revoked before reusing request memory or provider state.
- If quiescence cannot be established, retain memory and resources and fail closed.
- Device disappearance or provider reset invalidates the current object generation and all sessions bound to it.
- Restart creates a newer service/object generation; stale sessions and request sequence values cannot be reused.
- No hidden unbounded retry loop exists. READ retry, if added later, is an explicit bounded policy. WRITE retry is prohibited after uncertain completion.
- Provider reset and controller recovery are internal lifecycle operations; there is no client RESET or controller-admin operation in v1.

## 10. Deterministic image-backed providers and fault model

Two disposable fixtures cover different layers. Neither may access the owner's physical storage.

Host file-backed fixture:
- creates a new temporary file in the CI runner's temporary directory;
- keeps a separate volatile view in memory and writes it to the file only on FLUSH using pwrite/fdatasync;
- closes and reopens the file to verify unflushed-write loss and successful-FLUSH persistence;
- injects a 100-byte torn write and failed FLUSH, then verifies response fields and resulting bytes;
- removes the temporary file during test cleanup.

QEMU TCB fixture:
- uses a private one-logical-block RAM image inside the isolated Block Service TCB;
- verifies INFO, initial READ, WRITE, volatile READ, FLUSH, partition-boundary rejection, post-FLUSH READ and graceful stop/revoke;
- is intentionally RAM-only; it validates service isolation and IPC/lifecycle, not a hardware or host-file block adapter.

Required host fault injection includes failed/short READ, failed/torn WRITE, failed FLUSH, volatile-vs-durable state, provider disappearance/reset, stale generation and replay. Tests verify returned status/completion fields and resulting image bytes. Power loss is simulated by discarding volatile state and restoring/reopening the durable image; this is not a physical power-cut test.

## 11. Capability and buffer ownership

- The block service holds the registered provider object and private service state. Clients cannot choose a callback/context or pass a host path.
- Each client receives a narrowly scoped endpoint capability and access to one bounded shared request page. The page contains fixed request/response fields and a 512-byte v1 transfer-data region.
- READ data is copied from private service staging into the bounded shared data region; WRITE data is copied from the region into private service staging before provider invocation. INFO and FLUSH have no data payload.
- The service snapshots request metadata before validation and rejects aliasing between request/response, private state, provider state and host staging buffers where mutation or TOCTOU could occur.
- Buffer byte count must equal the checked block_count × block_size request size; no over-read or over-write is permitted.
- No client pointer or physical address is used. A separate transfer-frame capability may be introduced for larger or multi-block TCB transfers; it is not part of the serialized one-block v1 transport.
- The service remains single-threaded, serialized and bounded in memory/CPU for v1.

## 12. Host, sanitizer and emulator acceptance evidence

Host:
- Storage Host Core [#52155907693](https://github.com/alexalxandrov/HIOS/actions/runs/52155907693): strict block/GPT, ext2, FatFs, VFS/RPC and disposable file-backed image tests, ASan/UBSan and CMake/CTest 8/8 — PASS;
- INFO/READ/WRITE/FLUSH rights, session/badge/generation, sequence/replay, partial completion, durability and injected failure cases — PASS;
- file-backed fixture validates pwrite/fdatasync/reopen, unflushed-write loss, successful-FLUSH persistence, a 100-byte torn-write prefix and failed-FLUSH behavior.

QEMU:
- [#52155907702](https://github.com/alexalxandrov/HIOS/actions/runs/52155907702): 10/10 cold boots and bounded fault-injection suite — PASS;
- isolated TCB validates INFO followed by READ/WRITE/READ/FLUSH/boundary-check/READ, with strict monotonic request sequencing;
- separate CSpace/VSpace, receive-only endpoint, badge-bound client, resource reclaim and absence of PCI/MMIO/IRQ/DMA/IOMMU/controller authority are verified;
- QEMU uses a private one-block RAM image fixture, not a physical or host-file block device.

UEFI/OVMF:
- [#52155907802](https://github.com/alexalxandrov/HIOS/actions/runs/52155907802): exact-source GPT/FAT32 removable image and provenance, 10/10 cold boots and GOP write/readback of 588 pixels — PASS;
- no firmware variables, physical media or Target 001 NVMe device is used.

Supporting checks:
- Resource Accounting [#52155907701](https://github.com/alexalxandrov/HIOS/actions/runs/52155907701) and Python [#52155907750](https://github.com/alexalxandrov/HIOS/actions/runs/52155907750) — PASS;
- hosted refinement [#52155907734](https://github.com/alexalxandrov/HIOS/actions/runs/52155907734) validates workflow/lint only; its X64 proof checkpoint was skipped.

## 13. Explicit residuals and decisions not made

- This draft is an internal engineering contract, not an accepted ADR and not a public ABI.
- The permanent writable filesystem format is undecided. FS-04 must prepare a comparison and proposed ADR; only the project owner may accept that format decision.
- Current pinned seL4/Target 001 DMA/IOMMU and MSI/MSI-X interrupt-remapping limitations still block untrusted physical NVMe assignment.
- A passing image-backed service test is not physical-device qualification, crash-consistency proof for a filesystem, formal verification or whole-system security certification.
- Filesystem journaling, atomic metadata transactions, allocation, snapshots, encryption and recovery remain higher-layer design work.
- Discard/trim, device admin, concurrent queues, NCQ/NVMe command semantics and reset authority are deferred.

## 14. FS-03 engineering prototype exit gate

**COMPLETE (2026-12-27)** for the internal v1 engineering prototype at `dd1d81a72d63f295eca6fcafe8b59f57c10a374c`.

- The internal request/session contract is reconciled with the current C policy core and isolated TCB transport; the contract remains draft and the public ABI is not frozen.
- Host file-backed tests verify INFO/READ/WRITE/FLUSH, buffer/range validation, authorization, partial failure and the durability model.
- Fault injection verifies resulting image bytes across torn-write, failed-FLUSH and simulated power-loss/reopen cases.
- Strict host, ASan/UBSan and CMake/CTest pass.
- Disposable QEMU integration validates the isolated service, seven-request sequence, Supervisor lifecycle, resource cleanup and capability boundary over 10/10 cold boots.
- Exact-source UEFI/OVMF removable-media boot passes 10/10 cold boots.
- No physical controller or owner disk is accessed.

This gate does not imply a production provider, public ABI freeze, physical-device qualification, real power-cut test, filesystem transaction/recovery implementation, formal proof or whole-system security certification.
