# HIOS isolated block-service contract — draft v1

- **Status:** DRAFT for FS-03 engineering review; not an accepted public ABI
- **Date:** 2026-12-27
- **Scope:** serialized, capability-controlled block I/O through disposable image-backed providers
- **Related:** ADR-0002 (PROPOSED), ADR-0003 (PROPOSED), ADR-0004 (PROPOSED), ADR-0008 (PROPOSED), ADR-0009 (ACCEPTED — limited VFS prototype), FS-00/FS-01/FS-02
- **Current code baseline:** `services/storage/include/hios_block.h` and `services/storage/src/hios_block.c` implement bounded read-only block callbacks only. This draft does not claim that a block service TCB, WRITE or FLUSH already exists.

This document proposes the internal contract for FS-03. It is deliberately separated from the VFS contract: block requests carry a granted device/volume object and block range, never a file path. The first implementation provider is a deterministic disposable image fixture. Physical controller access remains blocked by the DMA/IOMMU and interrupt-remapping qualification requirements.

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

The internal packet is fixed-width, versioned and bounded. Exact C layout and wire ABI remain to be implemented and reviewed separately.

Common request envelope:
- magic and protocol version;
- opcode;
- strictly increasing per-session sequence number;
- session token and object-generation token;
- device/partition-relative LBA and block count (for data operations);
- buffer capability identity, offset, length and direction;
- zero-required reserved fields.

Proposed operations:

| Operation | Required right | Semantics |
|---|---|---|
| INFO | INFO | Return validated geometry and supported flags; no side effects. |
| READ | READ | Read exactly the requested whole logical blocks, subject to provider completion status. |
| WRITE | WRITE | Submit exact whole logical blocks; completion does not imply durability. |
| FLUSH | FLUSH | Establish a persistence barrier for earlier accepted writes to the same logical device. |

No byte-granular or unaligned operation is defined at this layer. Partial-block read/modify/write, allocation policy and metadata transactions belong above the block service and require their own serialization and recovery design.

Every response returns:
- echoed sequence and current object/session generation;
- a typed status;
- requested block count and completed block count;
- exact transferred byte count when meaningful;
- a durability indication only for a successful FLUSH with the provider guarantee defined below;
- no provider pointer, physical address, controller register or internal object address.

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

## 10. Deterministic image-backed provider and fault model

The first provider is host-side and disposable. It must not open or mutate the owner's physical storage.

Test image model:
- a generated image with a declared block size, block count and stable fixture identity;
- bounded read/write operations against an owned byte array or a newly created temporary image file;
- a volatile write view and a durable view so FLUSH behavior can be tested deterministically;
- no path from client packet to arbitrary host filesystem path; image identity is registered by the trusted test harness.

Required fault injection:
1. fail READ before modifying the destination;
2. short READ / I/O failure after a known prefix;
3. fail WRITE before modifying any block;
4. fail WRITE after a known completed prefix;
5. model a torn logical block/sector;
6. accept WRITE into the volatile view, then fail FLUSH;
7. successful FLUSH promotes the accepted volatile prefix to the durable view;
8. simulate power loss by discarding volatile state and reloading the durable view;
9. provider disappearance/reset between requests and while a request is outstanding;
10. stale session/object generation and replayed sequence.

Tests must verify both returned status/completion fields and resulting image bytes. A diagnostic marker is not a substitute for checking actual content and durable image state.

## 11. Capability and buffer ownership

- The block service holds the registered provider object and private service state. Clients cannot choose a callback/context or pass a host path.
- Each client receives only a narrowly scoped endpoint and bounded buffer capability for the request direction.
- READ destination pages are writable to the service only for the bounded range; WRITE source pages are readable to the service and must not be modified during the request.
- The service snapshots request metadata before validation and must reject aliasing between the request/response, private state, geometry, provider state and transfer buffer where mutation or TOCTOU could occur.
- Buffer byte count must equal the checked block_count × block_size request size; no over-read or over-write is permitted.
- No client physical address is used. Capability identity, offset and length are validated by the service.
- The service remains single-threaded, serialized and bounded in memory/CPU for v1.

## 12. Host, sanitizer and QEMU acceptance gates

Host:
- geometry, block-size, LBA/count overflow, transfer ceiling, buffer-size and alignment tests;
- INFO/READ/WRITE/FLUSH rights and session/badge/generation tests;
- request sequence, replay and stale-session tests;
- partial completion, no hidden retry, write-before-flush vs durable-after-flush tests;
- injected failure matrix, torn-write simulation and recovery/reopen checks;
- strict warnings, ASan, UBSan, leak checks and CMake/CTest.

QEMU:
- use only a disposable image-backed provider;
- prove separate service CSpace/VSpace and a bounded receive-only endpoint;
- verify that the block service has no PCI, MMIO, IRQ, DMA, IOMMU or raw controller authority;
- verify that VFS/filesystem clients cannot bypass session rights or partition-range bounds;
- test service restart, quiescence, revoked capabilities, stale generations and failed-transaction handling.

UEFI/OVMF:
- rerun boot-chain compatibility after integrating the block-service TCB;
- do not use firmware variables, physical media or the Target 001 NVMe device for block-service tests.

## 13. Explicit residuals and decisions not made

- This draft is an internal engineering contract, not an accepted ADR and not a public ABI.
- The permanent writable filesystem format is undecided. FS-04 must prepare a comparison and proposed ADR; only the project owner may accept that format decision.
- Current pinned seL4/Target 001 DMA/IOMMU and MSI/MSI-X interrupt-remapping limitations still block untrusted physical NVMe assignment.
- A passing image-backed service test is not physical-device qualification, crash-consistency proof for a filesystem, formal verification or whole-system security certification.
- Filesystem journaling, atomic metadata transactions, allocation, snapshots, encryption and recovery remain higher-layer design work.
- Discard/trim, device admin, concurrent queues, NCQ/NVMe command semantics and reset authority are deferred.

## 14. FS-03 proposed exit gate

FS-03 is complete only when:
- the internal block request/session contract is reconciled with implementation and public-internal comments;
- host image tests verify READ/WRITE/FLUSH semantics, buffer/range validation, authorization, partial failure and durability model;
- fault injection verifies resulting image bytes across failures and simulated power loss;
- strict host, ASan/UBSan and CMake/CTest pass;
- disposable QEMU integration validates the service isolation and capability boundary;
- no physical controller or owner disk is accessed.
