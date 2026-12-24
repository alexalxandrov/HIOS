# HIOS Clock Source API and Software Backend

Status: implementation prototype; not a hardware clock qualification.

## Purpose

The Time Manager consumes a callback that returns monotonic nanoseconds. This component provides a narrow source abstraction that can supply that callback while keeping the source implementation separate from timer policy.

The initial backend is a deterministic software clock. It supports host tests and development before a hardware source has been qualified. It is not a wall clock and it does not advance autonomously.

## Contract

- A provider returns a timestamp in nanoseconds from one stable, monotonic epoch.
- The wrapper accepts equal timestamps but rejects a value lower than the last successfully returned value.
- Failed provider reads do not update the wrapper's last-value state or the caller's output.
- `hios_clock_source_now()` is an adapter matching the Time Manager's `int (*)(void *, uint64_t *)` callback convention: zero means success; nonzero means failure.
- The operations table and context must remain alive for the lifetime of the source.
- Source and software-clock calls are single-threaded and non-reentrant. External serialization is required.
- The software clock can only move forward. Advancing past `UINT64_MAX` fails without changing the stored time.

## Software backend

`hios_software_clock_t` is initialized at a caller-supplied nanosecond value. `hios_software_clock_advance()` adds a nonnegative delta with checked arithmetic. Reading the source returns the current stored value.

The backend does not:
- read a CPU timestamp counter or execute RDTSC/RDTSCP;
- read MSRs or ACPI tables;
- access HPET, PIT, APIC, MMIO or I/O ports;
- create interrupts, wakeups or scheduling activity;
- claim to measure elapsed physical time.

## Hardware backend qualification gates

A future hardware provider must not be added merely because a CPUID feature bit exists. Before it can be selected, the project must establish and record:
1. exact Target 001 CPUID and kernel/BootInfo evidence;
2. source frequency and calibration provenance, including uncertainty;
3. monotonicity across CPU migration, power states and virtualization conditions relevant to the target;
4. permitted instruction/MSR/MMIO access under the selected seL4 configuration and capability model;
5. overflow, wraparound, suspend/resume and failure behavior;
6. independent host tests and target evidence.

Clock reading is distinct from deadline scheduling, wakeup generation and interrupt ownership. This component changes none of those authorities.

## Validation

Host CI compiles the module with strict warnings and runs functional tests plus AddressSanitizer and UndefinedBehaviorSanitizer. An integration test passes `hios_clock_source_now` directly to the HIOS Time Manager and verifies that a scheduled event is not dispatched early and is dispatched once the software clock reaches its deadline.

Passing host tests is not hardware qualification, formal verification or certification.
