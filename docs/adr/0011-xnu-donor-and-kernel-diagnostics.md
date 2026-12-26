# ADR-0011: XNU-Inspired Engineering and Kernel Diagnostics

- **Status:** ACCEPTED (owner-directed policy)
- **Date:** 2026-12-26
- **Decision scope:** donor-source policy and diagnostic architecture direction
- **Implementation status:** policy accepted; the diagnostic subsystem described here is a target design, not a claim that it already exists.

## Context

HIOS is an independent native operating system built around standalone seL4. It may reuse well-engineered ideas and source code from established operating systems, but it must preserve its own architecture, ABI, capability boundaries, and security invariants.

The project owner explicitly authorized and encouraged the use of suitable XNU/macOS/Darwin principles and code, including an XNU-like quality of kernel diagnostics. This decision makes XNU an eligible donor; it does not make XNU the HIOS kernel architecture or authorize indiscriminate copying.

## Decision

### 1. XNU is an approved donor, subject to per-component review

HIOS may:

- adopt engineering patterns from XNU, including development/debug/release build profiles, symbol-rich debug artifacts, structured kernel diagnostics, panic reporting, debugger integration, tracepoints, and offline trace analysis;
- port or adapt individual XNU routines, algorithms, data structures, or larger components where they fit HIOS and their exact source-file licensing permits;
- use XNU source as a comparative implementation when designing HIOS-owned interfaces and subsystems.

HIOS must not:

- import code solely because it appears in the XNU repository;
- assume every file in XNU has the same license or provenance;
- copy an implementation without checking its source header, repository revision, license, dependencies, and compatibility with the HIOS distribution model;
- weaken HIOS capability isolation, least privilege, memory safety, W^X, or failure containment to preserve donor behavior;
- describe HIOS as XNU-derived or XNU-compatible merely because selected techniques or code were reused.

### 2. Mandatory provenance and license gate

Every imported code unit must have a donor record containing:

1. upstream project and canonical source URL;
2. immutable upstream commit or release identifier;
3. exact file and symbol/range imported;
4. source-file copyright and license notices;
5. SPDX identifier where confidently established;
6. local modifications and their dates;
7. dependency and security review;
8. rationale for importing rather than independently implementing;
9. compatibility disposition for the HIOS repository's licensing and redistribution model.

XNU is a multi-origin source tree. A repository-level label is not enough: inspect the exact file and any embedded third-party components. For files expressly covered by Apple Public Source License 2.0 (APSL-2.0), preserve required notices and license text, record modifications, and review the source-availability and other conditions before external distribution. If obligations are incompatible or unclear, do not copy the code; use the idea as a design reference or obtain a separate legal review.

Useful upstream references:

- [Apple XNU source tree](https://github.com/apple-oss-distributions/xnu)
- [XNU kernel debugging and build guidance](https://github.com/apple-oss-distributions/xnu/blob/main/README.md)
- [XNU kernel debug interfaces](https://github.com/apple-oss-distributions/xnu/blob/main/osfmk/kern/debug.h)
- [XNU LLDB kernel macros and debugging guidance](https://github.com/apple-oss-distributions/xnu/tree/main/tools/lldbmacros)
- [Apple Public Source License 2.0](https://opensource.apple.com/apsl/)
- [SPDX APSL-2.0 identifier and text](https://spdx.org/licenses/APSL-2.0.html)

These links are research entry points, not blanket license grants for every file in the tree.

### 3. HIOS kernel diagnostics: XNU-inspired, HIOS-owned

The target is a coherent diagnostic system with separate but correlatable channels:

**A. Early boot console**

- Available before the normal logging subsystem is initialized.
- Minimal, bounded, allocation-free and suitable for serial output.
- Emits stable machine-readable boot milestones so CI and emulator tests can verify progress.
- Keeps existing HIOS boot markers stable unless a deliberate versioned migration updates their consumers.

**B. Structured kernel log**

Each event should carry, where available:

- monotonic timestamp;
- severity: TRACE, DEBUG, INFO, NOTICE, WARN, ERROR, FATAL;
- subsystem/category;
- stable event identifier and schema version;
- CPU identifier;
- task/thread identifier or service identity;
- sequence number;
- compact key/value payload.

A human-readable serial rendering should be deterministic and grep-friendly, for example:

    HIOS t=000012345678 cpu=0 level=INFO subsystem=MM event=PAGE_MAP asid=4 result=ok

The example defines a style, not a frozen ABI. Machine consumers must rely on versioned event identifiers and fields, not parse arbitrary prose.

**C. High-volume trace stream**

- Prefer fixed-size binary trace records with event IDs and bounded arguments over formatted strings in hot paths.
- Use per-CPU or otherwise contention-bounded buffers where justified by the execution model.
- Provide explicit enable/disable masks and category filters.
- Provide an offline decoder that maps event IDs to names, schemas, and symbolized call sites.
- Trace collection must not block critical kernel paths or allocate memory from unsafe contexts.

**D. Panic and fatal-fault report**

- Preserve a minimal emergency path independent of normal locks and allocators.
- Capture the reason, CPU, current execution context, register state when available, instruction pointer, stack/backtrace when safely obtainable, build ID, and recent bounded trace/log tail.
- Avoid recursive logging and make best-effort output explicit.
- Support halt, debugger wait, or reboot policy as a build/boot configuration; never silently continue after an unrecoverable invariant violation.

**E. Debugger and symbols**

- Keep unstripped kernel and service symbols, DWARF or equivalent debug information, and build-ID association for development artifacts.
- Provide documented LLDB/GDB remote-debug workflows when the target transport supports them.
- Add HIOS-owned debugger helpers/macros for inspecting tasks, address spaces, capabilities, IPC endpoints, scheduler state, and trace buffers.
- Treat debugger access as privileged diagnostic authority, never as an ordinary service capability.

### 4. Security, reliability, and performance constraints

- Logging and tracing are diagnostic side channels: do not print capability values, secrets, user data, raw pointers, or address-space contents by default.
- User-space services receive only explicitly delegated, read-only diagnostic views; kernel-private buffers and privileged state remain protected.
- Logging must be bounded, rate-limited where necessary, and resilient to malformed format strings and untrusted event payloads.
- Interrupt, exception, panic, and early-boot paths must not depend on sleeping locks, heap allocation, filesystem availability, or a healthy scheduler.
- Trace overflow must be observable through dropped-event counters rather than silently corrupting records.
- Release builds may reduce verbosity, but must retain enough fatal diagnostics for post-mortem analysis. Development builds should preserve maximum practical symbols, assertions, and traceability.
- Diagnostic code itself is in scope for security review and fault injection.

## Consequences

Positive:

- HIOS gains a mature donor pool and can reuse proven implementation details instead of re-inventing every subsystem.
- Kernel failures become easier to reproduce, correlate, triage, and diagnose across QEMU, OVMF, serial logs, and physical hardware.
- Stable event schemas make CI assertions and offline analysis less brittle than ad-hoc text matching.

Costs and limits:

- Donor imports increase license, provenance, dependency, and maintenance obligations.
- A structured trace pipeline consumes memory and CPU budget and therefore needs explicit bounds and profiling.
- This ADR does not itself implement a logger, trace buffer, panic collector, debugger transport, or LLDB macros.
- No claim is made that XNU's complete debugging facilities are portable to seL4 or to HIOS's current bootstrap.

## Acceptance criteria for future implementation

A diagnostic implementation is not complete until it demonstrates:

1. stable early-boot markers remain visible over the supported serial path;
2. structured events have versioned IDs and bounded payloads;
3. ring-buffer overflow, filtering, and concurrent writers are tested;
4. panic-path output works without normal allocation or lock dependencies;
5. trace decoding and symbolization work against the exact build ID;
6. QEMU/OVMF CI can assert selected events without depending on unstable prose;
7. tests show that ordinary services cannot read privileged diagnostic state without an explicit capability;
8. release/development configurations have documented, tested differences.

## Status

The donor policy and the direction for an XNU-inspired HIOS diagnostic system are ACCEPTED by the project owner. Individual donor imports still require their own provenance, license, security, and integration review. The implementation criteria above remain open work.
