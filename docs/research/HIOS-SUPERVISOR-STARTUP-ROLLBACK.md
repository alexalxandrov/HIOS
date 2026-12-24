# Resident Supervisor startup rollback

**Status:** implementation submitted for review; host rollback model added; exact-head CI pending.  
**Date:** 2026-12-24  
**Branch:** `security/journal-supervisor-bootstrap-20261224`  
**Base:** service VSpace rollback work in PR #47.

## Problem

The resident Supervisor's startup path created several kernel objects and delegated capabilities before it had a cleanup journal. A failure during partial construction, capability minting, VSpace creation, TCB resume or READY validation could leave a partially constructed Supervisor and derived capabilities behind. The user-service VSpace transaction added in PR #47 did not cover this path because `service_transaction_begin()` explicitly rejected the Supervisor role.

## Changes

The Supervisor now uses the same fixed-capacity rollback journal as user services:

1. Its persistent `hios_service_context_t` is static storage. Rollback callback contexts therefore remain valid for the lifetime of the resident Supervisor; the journal is not left pointing into a returned stack frame.
2. A transaction is started before any Supervisor Untyped retype. The TCB delete, five possible child-CNode slots, CNode delete and source revoke inverses are reserved up front.
3. Root request/reply Endpoint caps and the shared-owner Frame cap each get an explicit root-cap delete action before retype. Their slot and token identities are retained in the context.
4. A successfully minted child request or reply capability sets its own bit in `child_slots_minted_mask`. If the second Mint fails, rollback knows that the first child cap exists and deletes it.
5. Existing VSpace mapping/retype helpers add their inverses to the same journal.
6. Dependency construction makes the teardown order explicit: suspend TCB; delete TCB; delete child CSpace caps; unmap frames and page tables; delete VSpace and root auxiliary caps; delete CNode; revoke the source Untyped last. Root Endpoint caps wait for their child caps; the shared-owner Frame additionally waits for copied/mapped VSpace caps to be deleted.
7. The Resume attempt is treated conservatively: the context marks the TCB as potentially running before invoking `seL4_TCB_Resume`, so any unexpected result takes the suspend-before-delete path.
8. Failures after transaction start and before successful completion converge on one rollback label. Cleanup verifies that all tracked root slots are null, the original source is still an Untyped cap after revocation, child-slot tracking is empty, and resource-ledger usage is released only after revoke succeeds.

The rollback path remains fail-closed: if cleanup is incomplete after the retry helper's bounded attempts, startup yields and retries rather than returning while owned resources may remain live.

## Host test

`tests/c/hios_rollback_test.c` adds a Supervisor-specific rollback-order model. It checks:
- a failed first TCB suspend leaves every dependent action pending;
- a later retry completes suspension before TCB deletion;
- child CSpace caps are deleted before the CNode;
- VSpace frame unmap precedes VSpace cap deletion;
- root endpoint caps wait for their derived child caps;
- the shared-owner Frame waits for copied/mapped VSpace caps;
- source Untyped revoke is the final action.

This test exercises the generic rollback journal and a modeled dependency graph. It is **not** syscall fault injection and does not prove that each seL4 operation can fail/recover as modeled on hardware.

## Validation plan

The changed C test is already part of the existing host-side workflow and is also run under ASan/UBSan. The exact branch is configured to run:
- host C tests and sanitizer run;
- native x86_64 bootstrap/QEMU;
- UEFI GRUB2/OVMF using the exact successful bootstrap artifact.

No test result is claimed until the run for the exact branch head is inspected. QEMU/OVMF remain emulation evidence, not Target 001 qualification.

## Remaining limitations

- The READY handshake still uses blocking `seL4_RecvWithMRs`. If the child never sends a reply, control does not return to the rollback label; a bounded wait/deadline design remains required.
- Supervisor RPC send/receive operations also use blocking IPC. A failed or wedged Supervisor can still stall a caller before rollback logic regains control.
- The host test validates the journal's dependency model, not syscall-level injected failures. A future test seam is needed to inject errors at each retype, Mint, map, configure, Resume, Suspend, unmap, delete and revoke boundary.
- Some failures before transaction start occur during inventory selection/root-slot discovery, before any object retype. Those paths return directly because no Supervisor kernel objects or derived caps have been created yet.
- If the kernel refuses an inverse operation permanently, the current fail-closed loop can wait indefinitely. This is intentional resource-safety behavior, but it needs an explicit fatal/recovery policy before production use.
- The Supervisor remains a prototype; this work does not turn it into a general process manager, add service policies, or change the Guardian's root-task authority model.

## Security scope

No physical NVMe access, host modification, UEFI/firmware change, partition operation, source donor import or boot-media write is performed by this work. The change adds no new device authority and does not change public IPC ABI. PR #47 remains the required base for this stacked change; neither PR is merged by this work.
