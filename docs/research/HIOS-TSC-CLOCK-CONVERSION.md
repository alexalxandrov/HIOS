# HIOS TSC clock conversion provider

Status: conversion-layer prototype only. It is not an enabled hardware driver.

## Scope

This component adapts an injected 64-bit counter reader and an externally supplied integer-MHz frequency to the existing HIOS monotonic-nanosecond clock-source interface.

It does not execute RDTSC/RDTSCP, read CPUID, read MSRs, access ACPI/HPET/PIT/APIC, map MMIO, configure interrupts, or wake threads. No raw hardware access implementation is included.

## Frequency and time domain

The caller supplies `frequency_mhz`. The intended source is validated platform metadata, such as the x86 seL4 BootInfo TSC-frequency chunk parsed by `hios_tsc_frequency_parse_extra()`. This component does not infer a frequency from CPU base/turbo specifications and does not independently validate the supplied rate.

The initial counter sample establishes the epoch. Returned time is elapsed nanoseconds since initialization, calculated as:

`elapsed_ns = floor(delta_ticks * 1000 / frequency_mhz)`

The implementation splits quotient and remainder before multiplication, avoiding a potentially overflowing `delta_ticks * 1000` intermediate. Overflow is reported; time is never saturated or fabricated. Integer-MHz precision is preserved exactly as supplied by BootInfo; this is not a claim of sub-MHz calibration accuracy.

## Failure behavior

- Null arguments or zero frequency are rejected.
- A failed counter read propagates its status.
- A counter value below the initialization sample is reported as regression.
- Conversion overflow is reported.
- On read failure, the caller's output value is unchanged.
- The generic clock-source wrapper additionally rejects a backwards nanosecond result.
- A 64-bit counter wrap is not extended; it is treated as regression. TSC wrap is not expected on practical target lifetimes, but the policy is explicit.

## Qualification still required

Before supplying a real counter reader:
1. collect and preserve Target 001 raw CPUID leaves, including maximum extended leaf, `0x80000007` invariant-TSC bit and `0x15` ratio/crystal fields;
2. establish the exact seL4 configuration and whether the selected execution context may execute the chosen counter instruction;
3. validate BootInfo TSC frequency provenance, including whether the pinned seL4 code used a static value, MSR path or PIT calibration;
4. compare TSC elapsed time with an independent qualified reference across representative durations and power-state transitions;
5. establish single-core pinning or an SMP synchronization/migration policy;
6. define suspend/resume and source-failure behavior.

The seL4 local APIC scheduler timer and TSC-deadline feature remain kernel-owned. This provider creates no timer interrupts or wakeups.

## Validation

Host tests use a deterministic fake counter. They cover zero/invalid initialization, read errors, nanosecond quantization, elapsed-time conversion, regression, overflow and the BootInfo-MHz input contract. CI runs strict compiler warnings and ASan/UBSan. These checks validate arithmetic and API behavior, not the physical TSC on Target 001.
