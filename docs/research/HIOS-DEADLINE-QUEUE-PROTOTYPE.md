# HIOS fixed-capacity deadline queue prototype

**Status:** Implemented as an allocation-free C module on `feature/guardian-resource-accounting-prototype`. Exact-head host/QEMU/UEFI validation is pending for the current branch revision. The queue is linked into the freestanding Bootstrap target, but no hardware timer, IRQ or service callback is wired to it.

## Contract

The queue stores at most 32 absolute deadlines. It does not read a clock or program hardware. The caller supplies `now_ns` and each absolute deadline in the same monotonically increasing nanosecond domain.

Each event carries:
- an absolute deadline;
- an opaque monotonically assigned ticket;
- a 64-bit caller token;
- a nonzero owner/service ID;
- a nonzero owner generation.

Events are ordered by deadline, then ticket. Equal deadlines therefore retain FIFO insertion order. The public operations are:
- schedule an event;
- peek the earliest event without removing it;
- pop the earliest event only when `deadline_ns <= now_ns`;
- cancel one event only when ticket, owner and generation match;
- cancel all events belonging to one exact owner/generation pair.

No memory is allocated. The queue uses a bounded sorted array; insert, cancellation and pop are O(32) worst case. It is deliberately not a heap or a general-purpose timer driver.

## Safety and failure semantics

- Empty peek returns NOT_FOUND; empty or not-yet-due pop returns NOT_DUE.
- A full queue rejects insertion without consuming a ticket or changing the caller's output value.
- Ticket zero is never issued. Ticket exhaustion returns OVERFLOW rather than wrapping and risking ticket reuse.
- A caller with the wrong owner receives BAD_OWNER; an old generation receives STALE_GENERATION. Neither can cancel an event.
- Generation cleanup removes only events with both the exact owner ID and exact generation. A replacement generation's deadlines remain intact.
- Invalid arguments and rejected operations leave the queue contents unchanged.
- The data structure is single-writer and not internally synchronized. A future multi-threaded timer service must serialize all operations or add an explicitly designed synchronization boundary.

## Integration boundary

This change compiles the queue into the freestanding Bootstrap executable and adds a strict host C test target. It does not:
- read TSC, HPET, PIT, ACPI or any wall clock;
- allocate or acknowledge an IRQ;
- bind a seL4 Notification to a TCB;
- block, wake or reschedule a service;
- invoke callbacks in IRQ context;
- make a policy or scheduling decision about process priority.

The seL4 kernel's APIC timer and scheduling contexts remain separate from a user-level service's deadline queue. A later timer service must acquire only the timer/IRQ/MMIO authority explicitly assigned to it, translate IRQ delivery into a bounded wakeup path, and then call the queue from its own serialized execution context. That ownership model is intentionally not chosen in this prototype.

## Validation plan

The C host test covers empty state, argument validation, stable equal-deadline ordering, exact due boundary, cancellation authority, generation cleanup, capacity saturation, ticket exhaustion and a deterministic 10,000-operation differential model. The source is compiled with `-std=c11 -Wall -Wextra -Werror -ffreestanding`; the same source is also linked into the freestanding Bootstrap target. QEMU and UEFI/OVMF still need to show that this added object does not alter the existing Guardian/Resource Accounting runtime.

Physical Target 001 qualification remains separate. This queue has no hardware dependencies and does not make a physical boot, timer precision or IRQ-routing claim.
