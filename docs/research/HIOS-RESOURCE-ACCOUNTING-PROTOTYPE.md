# HIOS resource accounting prototype

**Status:** Three-service, six-dimension prototype integrated into the freestanding Bootstrap. Exact-source host, native/QEMU and UEFI/OVMF validation passed for code commit `b0221b257fa34165bb5e864a59fe2d8cd30fc151`. This is not a production allocator, general quota manager or complete global seL4 object taxonomy.

## Scope and service identities

The fixed-capacity, allocation-free ledger tracks three long-lived service identities:

| Service ID | Owner | Lifetime in this prototype |
|---:|---|---|
| 1 | Server | Runs through the client recovery cycle, then is stopped and revoked |
| 2 | Client | Faulted and selectively restarted; each old generation is revoked before replacement |
| 3 | Resident Supervisor | Long-lived control-plane metadata/event service; remains alive and retains its resources |

Six resource dimensions are tracked for each service:

| Dimension | Server quota | Client quota | Supervisor quota | What is counted |
|---|---:|---:|---:|---|
| TCB | 1 | 1 | 1 | One service TCB |
| CSpace slots | 16 | 16 | 16 | Full reserved capacity of each service CNode |
| Frames | 6 | 5 | 6 | Five child mappings (text, rodata, data, stack, IPC); server-only private Frame; Supervisor shared-owner Frame |
| Page-table objects | 4 | 4 | 4 | PML4, PDPT, PageDirectory and PageTable |
| Endpoint objects | 0 | 0 | 2 | Supervisor's dedicated request and reply Endpoint objects |
| Untyped bytes | Descriptor-sized | Descriptor-sized | Descriptor-sized | Full size of each distinct service-owned RAM Untyped source descriptor |

The Endpoint dimension applies to the two Endpoints created from the Supervisor's dedicated Untyped pool. The server/client endpoint capabilities used by the test protocol come from a separate shared control-plane pool and are not counted as objects owned by those user-service pools.

## Live retype/revoke integration

The root Bootstrap links the ledger into the freestanding executable. Service object creation uses an accounting wrapper:

1. Reserve the requested resource quantity against the exact service ID and kind.
2. Call `seL4_Untyped_Retype`.
3. Verify the resulting capability tag.
4. Roll back a failed reservation only when the destination remains NULL. If the post-retype cap state is uncertain, retain the reservation and fail closed.

The Supervisor's dedicated RAM Untyped pool is accounted in full before its object creation. Two Endpoint objects, its 16-slot CNode capacity, TCB, four page-table objects and six Frames are reserved before their actual retypes. The root task retains the source Untyped, TCB and CNode lifecycle authority. The Supervisor itself receives only its existing receive-only request Endpoint and send-only reply Endpoint; it receives no allocation, retype, revoke, device, IRQ, MMIO, DMA or ASID authority.

During client recovery, Bootstrap suspends and cleans up the old client generation, revokes its source Untyped, and only then drains the corresponding ledger counters. The replacement generation reserves its source-pool footprint before its objects are created. The server follows the same source-revoke-before-release rule at final cleanup.

The resident Supervisor is different: it is deliberately not stopped or revoked by the user-service cleanup sequence. Its resource usage must remain nonzero. Before the final runtime PASS marker, Bootstrap checks that:
- every Supervisor quota is fully used, with zero remaining capacity;
- its owned Untyped source cap remains present and its byte usage equals the full reserved descriptor;
- both root-owned Endpoint caps remain present;
- its CNode, TCB and shared-owner Frame caps remain non-null;
- the four page-table and five child-mapping VSpace slots remain non-null; and
- the unused private VSpace slot remains NULL.

The corresponding runtime markers are `HIOS_RESOURCE_SUPERVISOR_RETAINED` and `HIOS_RESOURCE_LEDGER_PASS services=3 ... user_usage_zero=1 supervisor_retained=1`.

## Contract and limitations

- Unknown service IDs and resource kinds fail closed.
- Quotas cannot be lowered below current usage.
- Reserve checks quota bounds and arithmetic overflow without changing usage on failure.
- Release rejects underflow.
- Query returns quota, usage and remaining capacity.
- Operations are serialized by the single Bootstrap/root-task lifecycle path. The ledger is not atomic and is not callable by child services.
- Quotas and service identities are fixed prototype policy, not dynamic admission control.

The six dimensions do **not** account for every object in the whole system. Explicit exclusions include Bootstrap/root-task objects, the separate shared control-plane Endpoint/Notification/Frame pool, ASID-pool occupancy, per-slot occupancy inside the CSpace capacity, and arbitrary kernel-internal resources. The Untyped byte counter records the owned source-pool footprint, not a byte-precise sum of every typed descendant. Page-table accounting counts objects, not populated entries or memory bytes.

This increment is stronger than a detached metadata-only ledger because reservations bracket actual retype calls and release follows successful source-Untyped revoke. It is still not a general seL4 allocator, full system-wide quota enforcement, recoverable allocator transaction journal, concurrent accounting system or production process manager.

## Exact-head validation

Validated code source SHA: `b0221b257fa34165bb5e864a59fe2d8cd30fc151`.

- Host [run #51595017176](https://github.com/alexalxandrov/HIOS/actions/runs/51595017176): **PASS** — 498 Resource Accounting checks, 11 Guardian policy checks, 58,850 Deadline Queue checks including 10,000 deterministic model operations, 169,235 Supervisor wire-decoder checks including 50,000 mutated frames, and 99 Python tests.
- Native x86_64 QEMU [run #51595017327](https://github.com/alexalxandrov/HIOS/actions/runs/51595017327): **PASS**, 10/10 independent cold starts. Runtime markers include `HIOS_RESOURCE_SUPERVISOR_RETAINED`, the three-service/six-dimension `HIOS_RESOURCE_LEDGER_PASS`, Guardian runtime validation, and client-only Supervisor recovery. [Evidence artifact #17771552143](https://github.com/alexalxandrov/HIOS/actions/runs/51595017327/artifacts/17771552143), archive SHA-256 `35cfd72eae73b1e351d2a0eded43ee29ca3f701f70009545efe4cf44125b4417`.
- UEFI/GRUB2/OVMF [run #51595017148](https://github.com/alexalxandrov/HIOS/actions/runs/51595017148): **PASS**, 10/10 independent cold boots. Each run wrote and read back all 588 GOP banner pixels and emitted the retained-Supervisor and ledger markers. [Evidence artifact #17771368589](https://github.com/alexalxandrov/HIOS/actions/runs/51595017148/artifacts/17771368589), archive SHA-256 `36e4a02bfe2300b1b035643b77d72f696cdf768c041ffb90a12a5988c352fdaf`.
- Hosted workflow lint [run #51595017278](https://github.com/alexalxandrov/HIOS/actions/runs/51595017278): **PASS**. The separate X64 one-session formal-proof checkpoint was **SKIPPED** by the public runner; no new formal-proof result is claimed.

These are emulator and host-test results, not physical Target 001 qualification. ADR-0002 remains PROPOSED. PR #39 remains Draft/unmerged; `main` is unchanged.
