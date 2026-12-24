# HIOS x86 monotonic clock-source qualification — Target 001

**Status:** Research only. No clock source, timer device, IRQ route, wakeup mechanism, public ABI, or service owner is selected. No hardware is accessed by this note.

## 1. Purpose and separation of responsibilities

The HIOS Time Manager (PR #54) accepts an injected monotonic-clock callback. It multiplexes deadlines but does not read a hardware counter, calibrate a clock, program a timer, acknowledge an interrupt, or wake a blocked thread.

Keep four separate responsibilities:

1. **Clock source:** read a monotonically increasing counter and convert it to a documented time domain.
2. **Deadline policy:** decide which queued event is due (the existing deadline queue and Time Manager).
3. **Wakeup source:** cause a waiting execution context to run near the next deadline.
4. **Interrupt authority:** own, receive, mask/unmask, and acknowledge the corresponding interrupt.

A clock source does not itself wake a thread. A Notification is a signal, not a clock. The seL4 kernel's local APIC scheduler timer is not a general-purpose HIOS timer resource.

## 2. Target 001 facts and evidence limits

The checked-in inventory identifies the target as HP EliteBook x360 1030 G4 with Intel Core i7-8665U, CPUID family/model/stepping 6/142/12, four cores/eight threads, and reports the CPU flag `tsc_deadline_timer`.

This is not enough to conclude that HIOS may use TSC as a stable clock:

- The inventory does not retain the raw CPUID leaf 0x80000007 result, so invariant-TSC support is **not yet evidenced** in the HIOS inventory.
- The inventory does not retain CPUID leaf 0x15 values or a measured TSC rate.
- The reported TSC-deadline feature is not equivalent to invariant-TSC support and does not authorize HIOS to program the local APIC timer.
- The initial HIOS/seL4 configuration is single-core. No cross-core TSC synchronization or migration guarantee is established for a future SMP configuration.

The CPU product specification confirms the i7-8665U is a Whiskey Lake product, but its base/turbo frequency figures are core-performance specifications, not a valid substitute for TSC frequency. Do not infer a TSC rate from 1.90 GHz base or 4.80 GHz turbo.

## 3. seL4 17.0.0 TSC frequency BootInfo

The exact pinned seL4 source revision used by HIOS is `62e345c240a15671484530b4e6e069ce266c28d7`.

In this source:

- x86 extended BootInfo chunk ID `SEL4_BOOTINFO_HEADER_X86_TSC_FREQ` is 5.
- The payload is a 32-bit unsigned frequency in **MHz**.
- `src/arch/x86/kernel/boot.c` appends the chunk with a header and four-byte payload.
- `src/plat/pc99/machine/hardware.c` implements `tsc_init()`.

The pinned PC99 `tsc_init()` logic is important to interpret correctly:

1. A build-time `CONFIG_PC99_TSC_FREQUENCY` can supply a static rate in Hz, converted to integer MHz.
2. Otherwise it tries `IA32_PLATFORM_INFO` only for a fixed allow-list of CPU model IDs.
3. If the CPU model is not in that allow-list, or the safe MSR read fails/returns an unusable ratio, it initializes the PIT and estimates TSC frequency from PIT wraparound measurements.
4. The PIT-derived result is reduced to integer MHz before it is placed in BootInfo.

The checked-in target inventory reports model decimal 142 (hex 0x8e). That value is not among the pinned `tsc_init()` allow-list entries (which end with the listed Nehalem-through-Skylake model constants). Therefore the target's BootInfo frequency is expected to take the PIT fallback path unless the HIOS kernel build sets `CONFIG_PC99_TSC_FREQUENCY`. This is a source-based expectation, not a measurement from the laptop.

**Consequences:** the BootInfo field is useful calibration metadata but is not a high-precision, independently validated clock qualification result. Its integer-MHz quantization and fallback provenance must be recorded. HIOS should reject a missing, zero, duplicate, malformed, or implausible frequency record; it must not silently substitute CPU base/turbo frequency.

Current Bootstrap validates the extra-BootInfo region and parses the framebuffer chunk, but does not yet extract or consume the TSC-frequency chunk. That is an identified implementation gap, not evidence that the field is absent.

## 4. Candidate clock sources

### A. Invariant TSC — preferred candidate for a low-overhead read-only clock

Advantages:
- Fast counter read without MMIO or I/O-port access.
- Intel documents invariant-TSC support through CPUID `0x80000007:EDX[8]`.
- On supported processors, invariant TSC runs at a constant rate across ACPI P-, C-, and T-states.
- The TSC can be used as a clock source while a separate timer/interrupt mechanism handles wakeups.

Required qualification:
- Runtime CPUID maximum extended leaf check before querying `0x80000007`.
- Require the invariant-TSC bit; do not infer it from TSC-deadline support.
- Establish frequency using a trustworthy source. Prefer CPUID leaf `0x15` only when denominator, numerator and nominal crystal frequency are all nonzero and the processor documents the relationship. Use checked wide-integer arithmetic and reject overflow/zero results.
- Do not use CPUID leaf `0x16` base/max MHz as a TSC frequency.
- Cross-check against an independent reference counter (HPET or ACPI PM timer) during qualification, including sleep/resume and long-duration drift.
- Establish whether user-mode `RDTSC` is permitted under the exact seL4 configuration (CR4.TSD policy) before using it from a service. If not, use a narrow trusted read interface rather than granting arbitrary privileged access.
- For SMP, require a documented synchronization policy and test per-core offsets, migration, resume and TSC adjustment. Until then, pin the clock-reader thread to one CPU or keep the configuration single-core.

A monotonic wrapper must handle counter wrap (if applicable), backwards samples, conversion overflow, and initialization failure. It must not fabricate elapsed time when the source becomes invalid.

### B. HPET main counter — independent reference / possible fallback

The HPET specification defines a monotonically increasing main counter and exposes its tick period in femtoseconds in the General Capabilities and ID register. The ACPI HPET table is needed to discover the hardware register block and its address.

Advantages:
- Independent of CPU core frequency and useful as a reference for TSC calibration.
- Counter period is discoverable from the hardware register.
- Can provide a clock source without relying on TSC frequency metadata.

Costs and risks:
- Requires validating ACPI table checksums, lengths, GAS address-space and address, mapping bounds, counter period, counter width and rollover.
- Requires MMIO mapping with a correct memory type and narrowly scoped device authority.
- A read-only counter mapping should be separated from comparator programming and interrupt routing.
- HPET presence, usability, firmware configuration and routing on Target 001 are not yet observed.
- Do not assume HPET is always enabled or that any particular comparator/IRQ is free.

Use HPET initially as a read-only calibration/reference candidate only after ACPI and MMIO qualification. Do not program comparators in this workstream.

### C. ACPI PM timer — possible independent reference

The ACPI PM timer may be available through the FADT and is independent of CPU P-states. It has a fixed 24-bit or 32-bit counter width depending on platform description and requires correct wrap handling.

It is a possible calibration/reference source, but the target's FADT contents, address-space type, access method and availability have not been collected. No I/O-port access is authorized or implemented.

### D. PIT — legacy fallback, not the preferred steady-state clock

The pinned seL4 PC99 TSC calibration uses PIT wraparound when its MSR path is unavailable. The PIT is useful for early calibration but is a narrow 16-bit down-counter with limited single-shot range and legacy I/O-port/IRQ implications.

Do not turn the PIT into a default HIOS runtime clock or program it from an ordinary service. The existing seL4 kernel may already own legacy timer routing and the kernel scheduler timer path. Any PIT use requires a separate authority and IRQ-ownership audit.

### E. Local APIC timer / TSC-deadline — not a user clock source

The pinned seL4 x86 kernel initializes the local APIC timer for kernel scheduling. In the MCS path it may use TSC-deadline mode when supported. This is kernel-owned machinery.

HIOS must not reprogram the kernel's APIC timer, reuse its vector, or assume that a reported TSC-deadline feature grants access to the APIC deadline MSR. A future HIOS wakeup design must use a separately qualified device/interrupt path or an explicit kernel-supported interface.

## 5. Preliminary recommendation — not an architecture decision

For the first single-core x86_64 prototype, investigate the following sequence:

1. Add a host-testable, fail-closed parser for the seL4 x86 TSC-frequency BootInfo chunk. Preserve the source and unit (integer MHz); do not yet use it as a sole clock qualification.
2. Collect raw Target 001 CPUID leaves `0x80000000`, `0x80000007`, `0x15`, `0x16`, plus the relevant seL4 build configuration and BootInfo value. This collection must be read-only. The repository utility `tools/hios_x86_clock_inventory.c` uses CPUID only and can be built/run on the target Linux installation with:
   ```sh
   gcc -std=c11 -Wall -Wextra -Werror -Wpedantic -Wconversion -Wsign-conversion \
     tools/hios_x86_clock_inventory.c -o /tmp/hios-x86-clock-inventory
   /tmp/hios-x86-clock-inventory
   ```
   It does not execute RDTSC/RDTSCP, read/write MSRs, access ACPI, touch MMIO/I/O ports, or modify system state. Preserve the complete output as inventory evidence.
3. Determine whether invariant TSC and user-mode TSC reads are actually available under the selected kernel configuration.
4. Compare the TSC rate against HPET or ACPI PM timer if the target exposes a valid reference. Keep reference discovery and MMIO/I/O access out of ordinary services.
5. Only after evidence exists, implement a narrow clock backend that feeds the existing injected Time Manager callback.
6. Treat wakeup/IRQ ownership as a separate design and approval item. Do not add timer comparator writes, APIC writes, IRQ allocation or Notification delegation in the clock-source patch.

No source selection, driver ownership, IRQ, MMIO, I/O-port, ACPI mutation, kernel configuration, or ABI decision is made by this research.

## 6. Required tests before implementation can be considered usable

Host-side tests should cover:
- malformed/truncated/duplicate/unknown extra-BootInfo chunks;
- zero and implausible frequency values;
- integer-MHz conversion, rounding policy and checked overflow;
- counter wrap and backwards samples;
- monotonicity under repeated reads;
- conversion near `UINT64_MAX`;
- failed counter reads and invalidation;
- calibration disagreement beyond an explicit threshold.

Emulator tests should distinguish deterministic virtual-clock behaviour from hardware accuracy. Physical qualification must separately record raw CPUID, ACPI tables, exact kernel build/configuration, counter samples, sleep/resume behaviour, and an independent reference comparison. No emulator result qualifies the physical laptop.

## 7. Donor and licensing notes

This document uses architecture and interface descriptions as research references; it imports no source code.

Reviewed references:
- Intel, *Intel 64 and IA-32 Architectures Software Developer's Manual*, CPUID leaf 0x15 and invariant TSC (CPUID 0x80000007:EDX[8]): https://cdrdv2-public.intel.com/868136/252046-081-sdm-change-document.pdf
- Intel, *IA-PC HPET Specification*, Revision 1.0a: https://www.intel.com/content/dam/www/public/us/en/documents/technical-specifications/software-developers-hpet-spec-1-0a.pdf
- Intel Core i7-8665U product specification (used only to establish product family/marketing frequencies, not TSC frequency): https://www.intel.com/content/www/us/en/products/sku/193563/intel-core-i78665u-processor-8m-cache-up-to-4-80-ghz/specifications.html
- seL4 17.0.0 pinned source, commit `62e345c240a15671484530b4e6e069ce266c28d7`:
  - `src/plat/pc99/machine/hardware.c`: https://github.com/seL4/seL4/blob/62e345c240a15671484530b4e6e069ce266c28d7/src/plat/pc99/machine/hardware.c
  - `src/arch/x86/kernel/boot.c`: https://github.com/seL4/seL4/blob/62e345c240a15671484530b4e6e069ce266c28d7/src/arch/x86/kernel/boot.c
  - `libsel4/include/sel4/bootinfo_types.h`: https://github.com/seL4/seL4/blob/62e345c240a15671484530b4e6e069ce266c28d7/libsel4/include/sel4/bootinfo_types.h
- HIOS `docs/research/HIOS-X86-TIMER-IRQ-OWNERSHIP.md` and `docs/PLATFORM_TARGET_001.md`.

The Intel and seL4 source references are not copied into HIOS. Any future code donor requires a separate file-level provenance, license, dependency and security review.
