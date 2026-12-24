# Guardian fault-event validation policy prototype
Status: code and host test matrix added on `feature/guardian-resource-accounting-prototype`; CI validation pending.

## Goal
Implement a small, deterministic policy helper that validates the Supervisor's queued FAULTED event against Bootstrap/Guardian-owned facts before a recovery intent is considered.

## Accepted input conditions
- Event pointer is non-null.
- The trusted expected queue sequence, event sequence, expected service ID and expected generation are nonzero.
- Event sequence exactly matches the expected current queue-head sequence supplied by the trusted caller; a non-matching sequence is rejected as stale.
- Event service ID exactly matches the expected service ID.
- Event generation exactly matches the expected generation.
- Event type is FAULTED.
- Bootstrap-observed service state is FAULTED.

The helper returns RESTART_INTENT only when every predicate holds; otherwise it returns REJECT plus a specific reason. Host tests exercise sequence replay/mismatch, service mismatch, generation mismatch, observed-state mismatch, event-type mismatch, zero sequence and null/zero arguments. The caller must source `expected_sequence` from the trusted current queue head/PEEK result; this helper does not establish queue freshness by itself.

## Authority boundary / limitation
This is policy validation only. It does not peek or ACK the live Supervisor queue, suspend/delete/configure a TCB, revoke capabilities, retype Untyped, create a new process generation, or mutate the existing service registry. The bootstrap must independently own and validate the actual object capabilities. The helper must not be mistaken for an executor or full Guardian lifecycle implementation. Integration needs a separately reviewed transaction ordering, cleanup failure policy and actual seL4 runtime tests.
