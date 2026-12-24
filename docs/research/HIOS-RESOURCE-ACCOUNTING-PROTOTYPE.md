# HIOS resource accounting metadata prototype
Status: implementation on branch `feature/guardian-resource-accounting-prototype`; pending CI and owner review.

## Scope
This standalone fixed-capacity ledger tracks per-service quotas and usage for TCB count, CSpace slots, frames, and Untyped bytes. Service IDs are currently the two prototype IDs (server=1, client=2). It has no heap allocation and performs checked reserve/release arithmetic.

## Authority and safety boundary
This ledger is metadata, not enforcement of kernel allocation. The caller must authenticate service identity and retain the authority to allocate/revoke the actual seL4 objects. The Supervisor must not be given TCB, CNode, Untyped, Frame, ASIDControl, device, IRQ, MMIO or DMA capabilities merely to update counters. A successful reserve is not proof that a corresponding kernel object exists; caller integration must couple allocation success/failure and accounting transactionally. The current API is single-threaded/non-atomic and assumes serialized calls.

## Contract
- Unknown service IDs and resource kinds fail closed.
- Quotas cannot be lowered below current usage.
- Reserve checks arithmetic overflow before addition and rejects over-quota amounts without changing usage.
- Release rejects underflow without changing usage.
- Query returns quota, usage and remaining amount.
- Initial quotas and usage are zero; callers must configure quotas before reservations.

## Not implemented
Guardian lifecycle execution, integration with actual seL4 allocation/revoke paths, admission control, per-service capabilities, concurrency synchronization, persistent accounting/audit, dynamic service registration, resource reclamation proof, and hardware qualification remain out of scope for this isolated metadata increment. This must not be described as production quota enforcement.
