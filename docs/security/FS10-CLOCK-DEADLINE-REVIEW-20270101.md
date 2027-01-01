# FS-10 complete-file review — clock source and deadline queue

**Review date:** 2027-01-01 UTC  
**Reviewer:** ChatGPT GPT-6, owner-directed AI-assisted self-review  
**Immutable baseline:** `b79d382154677981e5ee42853df8c84082500dd1`  
**Tree:** `856c7c63f1d97b1a408d3aa3662e6da2a1398b0c`

This is a complete source read of four inventory candidates at the immutable baseline. It is initial manual triage, not final security sign-off, independent assurance, certification or formal verification.

## Exact coverage

| Path | Git blob SHA | Bytes | Lines | Coverage |
|---|---|---:|---:|---|
| `bootstrap/child/hios_clock_source.c` | `e23cfbb38ddd38d310e0f0d8c7a97dc51b176a3f` | 3,191 | 120 | 1–120 |
| `bootstrap/child/hios_deadline_queue.c` | `949a13a2dc5ad8e828df81b38f95743e9cb8d74e` | 5,156 | 181 | 1–181 |
| `bootstrap/include/hios_deadline_queue.h` | `1a24e95dcbd6dea2073587622b6cffbf5021f01b` | 2,437 | 88 | 1–88 |
| `bootstrap/include/hios_clock_source.h` | `d0d5f1dbd4ec5ad5748db4ded8ce6ff17b675758` | 1,211 | 78 | 1–78 |

**Total:** 4 unique complete files / 467 lines. All four were `NOT REVIEWED` in the immutable-baseline inventory before this checkpoint.

## Trust boundaries and assumptions

- The clock-source wrapper accepts a caller-supplied operations table and context pointer. The provider, operations table and context are trusted to remain alive for the source lifetime; the header explicitly documents single-threaded/non-reentrant use.
- The software clock is a deterministic test/pre-hardware provider. It performs no device access and requires external serialization.
- The deadline queue is fixed-capacity, allocation-free and single-writer. It stores owner ID, generation, ticket, token and absolute deadline; it does not read a clock or provide synchronization.
- Callers must use one monotonic nanosecond domain for deadline and current-time values. The queue does not establish that clock property itself.

## Review observations

### `hios_clock_source.c` / `hios_clock_source.h`

- Null arguments and missing provider callbacks are rejected.
- Uninitialized source/provider state is rejected before reading.
- Provider errors are propagated without publishing a new output timestamp.
- The wrapper rejects time regression and updates `last_ns` only after a successful, non-regressing read.
- Software-clock advance checks `UINT64_MAX - now_ns` before addition; overflow is returned without changing the clock.
- Zero-delta advance is permitted, consistent with the documented nondecreasing (not strictly increasing) contract.
- No synchronization is implemented; this is consistent with the explicit single-threaded/non-reentrant contract, but callers must not share these objects concurrently.

### `hios_deadline_queue.c` / `hios_deadline_queue.h`

- Capacity and ticket overflow are checked before insertion. Ticket zero is reserved; `UINT64_MAX` is not issued, avoiding wraparound.
- Insertion is sorted by absolute deadline and preserves FIFO order for equal deadlines.
- Cancellation requires exact ticket + owner + generation; generation-wide cancellation requires exact owner + generation.
- Pop removes only the earliest event when it is due; peek does not mutate the queue.
- Queue operations are allocation-free and have bounded linear work over the fixed capacity of 32.
- The queue trusts its own internal event ordering/uniqueness invariants and is not a corruption-resistant serialized input parser. This is acceptable only while the queue remains private trusted state as documented.
- It does not schedule or cancel actual kernel work and cannot establish quiescence. A deadline expiring must not be treated as proof that a TCB or IPC operation has stopped.

## Findings

No new standalone finding is opened from these four files at this review depth.

The explicit single-writer/single-threaded assumptions are material: if future callers use these structures across TCBs or concurrently, they must add synchronization or serialize ownership rather than relying on this implementation.

## Validation limits

- Complete manual source/header read: performed for all four exact blobs and all listed lines.
- Static analysis, compiler/sanitizer execution, fuzzing and runtime tests: not run as part of this review checkpoint.
- No hardware, QEMU or OVMF claim is made by this source review.
- These files remain `PASS 1 - manual read; no sign-off`; no file is marked `AUDIT COMPLETE`.

