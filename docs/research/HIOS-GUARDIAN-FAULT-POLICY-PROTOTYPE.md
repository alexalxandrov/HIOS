# Guardian fault-event policy and root-owned lifecycle prototype

**Status:** Runtime integration implemented on feature/guardian-resource-accounting-prototype. Exact-head host, native/QEMU and UEFI/OVMF validation passed for `09b6a185362daaf0010ea0a1467fec3cc4e86270`, including ten cold QEMU and ten cold OVMF runs. This is a root-task Guardian path, not a separate privileged service.

## Runtime path

The root Bootstrap already owns the service TCBs, CNodes, Untyped pools and fault-receiving endpoint. When the expected client VMFault is received, Bootstrap verifies the fault badge, instruction pointer and fault address against the controlled test case and marks the client generation FAULTED.

It then performs the Guardian protocol over the existing resident Supervisor request/reply endpoints:

1. Transition the Supervisor's registered client record to FAULTED and require the advisory escalation result.
2. Push a monotonically sequenced FAULTED event for the exact service ID and generation.
3. PEEK the non-destructive queue head and validate the returned sequence/service/generation/type through the Guardian policy helper.
4. Require the Bootstrap-observed state to be FAULTED. The policy returns RESTART_INTENT only when every predicate matches.
5. ACK exactly the validated queue head. If push, peek, policy validation or exact-head ACK fails, the recovery path aborts before teardown.
6. Only after successful validation and ACK does Bootstrap suspend the failed client, unmap/delete its objects, revoke its source Untyped, verify the old capabilities are gone, drain its resource counters, and create the next generation.

The root task also mirrors STARTING, RUNNING, STOPPING and STOPPED through the same Supervisor state/event channel. It uses monotonically increasing runtime event/request identifiers distinct from the earlier unit-test sequence. The same process lifecycle is exercised for server and client; the controlled fault is selective to the client, while the server remains RUNNING during client recovery.

## Policy contract

The helper requires a non-null event, nonzero expected and observed sequence, nonzero expected service ID/generation, exact sequence match, exact service identity, exact generation, FAULTED event type and Bootstrap-observed FAULTED state. It returns a rejection reason for any mismatch.

The expected sequence is sourced by Bootstrap from the event it just pushed and then confirmed by the synchronous PEEK response; the RPC wrapper also checks the echoed request ID, service ID, generation and response type. The helper does not infer trust from a service-supplied pointer or user-controlled address.

## Authority boundary

The Supervisor is still only a metadata ledger and bounded event queue. It holds its existing receive-only request Endpoint and send-only reply Endpoint; no TCB, CNode, Untyped, Frame, ASIDControl, device, IRQ, MMIO or DMA authority is added. The root Bootstrap—not the Supervisor—performs suspend, cleanup, revoke, retype, configuration, resume and generation creation.

The Guardian policy helper is compiled into the root task and executes there. It is not an independent TCB, not a general policy engine and not a public ABI. Child services cannot send requests on the Guardian/Supervisor request endpoint; the root task translates the verified kernel fault into the metadata event.

## Recovery ordering and fail-closed rules

- The current generation is the only generation eligible for event validation.
- A stale sequence, stale generation, wrong service ID, wrong event type or non-FAULTED observed state cannot authorize recovery.
- No resource counter is released before the corresponding source Untyped revoke succeeds and capability cleanup is verified.
- No new client generation is registered until the prior generation has been stopped, revoked and unregistered.
- A failed validation, queue operation, ACK, suspend, cleanup or revoke aborts the disposable experiment. This prototype does not yet implement a general retry journal for partially completed cleanup.

## Validation

Host tests cover event pointer/argument checks, exact-sequence mismatch, wrong service, stale generation, wrong state and wrong type. On the exact validated PR head, the integrated QEMU/OVMF path emitted HIOS_GUARDIAN_RESTART_AUTHORIZED for the controlled VMFault and HIOS_GUARDIAN_RUNTIME_PASS only after recovery and cleanup completed. Ten cold QEMU runs and ten cold OVMF runs passed. Physical Target 001 execution remains a separate owner/hardware gate and is NOT RUN.
