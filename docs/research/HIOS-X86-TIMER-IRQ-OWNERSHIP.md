# x86 timer and IRQ ownership research for HIOS

**Status:** Research note only. No timer driver, IRQ route, device owner, or public ABI is selected.

## 1. Keep the kernel scheduler timer separate

The pinned seL4 17.0.0 x86 kernel initializes the local APIC timer in its own boot/interrupt path. In the kernel source, `src/arch/x86/kernel/apic.c` measures the APIC timer, programs its count from `CONFIG_TIMER_TICK_MS`, configures the LVT timer vector, and acknowledges active APIC interrupts with EOI. This is kernel scheduler machinery, not an ordinary user-space timer interface.

HIOS user services must not reprogram the kernel's local APIC timer or claim its vector. A user-level deadline service should use a separate platform timer device/IRQ that is explicitly exposed through seL4 capabilities, or a clock source plus a separately selected wakeup mechanism.

Pinned source references:
- seL4 17.0.0 `apic.c`: https://github.com/seL4/seL4/blob/62e345c240a15671484530b4e6e069ce266c28d7/src/arch/x86/kernel/apic.c
- seL4 x86 boot path: https://github.com/seL4/seL4/blob/62e345c240a15671484530b4e6e069ce266c28d7/src/arch/x86/kernel/boot_sys.c

## 2. Upstream PC99 logical-timer abstraction

At the pinned HIOS tutorials dependency set, upstream `util_libs/libplatsupport` supplies a PC99 `ltimer_t` abstraction. Its default description attempts to find HPET through the ACPI HPET table and uses HPET when the device can be described. If that path fails, it falls back to the 8254 PIT. For PIT-backed time readings, the library calibrates TSC frequency against PIT and then exposes a monotonic nanosecond timestamp. The PC99 driver exposes one interrupt for the selected timer; HPET may additionally require a mapped physical-memory region.

Relevant pinned upstream files:
- `libplatsupport/src/plat/pc99/ltimer.c`: https://github.com/seL4/util_libs/blob/ef49a397b7044fc38b609a99a8c6265a97913b8e/libplatsupport/src/plat/pc99/ltimer.c
- `libplatsupport/src/plat/pc99/pit.c`: https://github.com/seL4/util_libs/blob/ef49a397b7044fc38b609a99a8c6265a97913b8e/libplatsupport/src/plat/pc99/pit.c
- `libplatsupport/src/plat/pc99/hpet.c`: https://github.com/seL4/util_libs/blob/ef49a397b7044fc38b609a99a8c6265a97913b8e/libplatsupport/src/plat/pc99/hpet.c
- `libplatsupport/plat_include/pc99/platsupport/plat/pit.h`: https://github.com/seL4/util_libs/blob/ef49a397b7044fc38b609a99a8c6265a97913b8e/libplatsupport/plat_include/pc99/platsupport/plat/pit.h
- `libplatsupport/plat_include/pc99/platsupport/plat/hpet.h`: https://github.com/seL4/util_libs/blob/ef49a397b7044fc38b609a99a8c6265a97913b8e/libplatsupport/plat_include/pc99/platsupport/plat/hpet.h

Important constraints visible in that implementation:
- PIT is a 16-bit down-counter with a bounded single timeout. The logical-timer wrapper handles longer timeouts by programming intermediate interrupts and comparing against TSC-derived absolute time.
- The PIT implementation does not support long periodic timeouts directly.
- HPET time is read from its main counter and its comparator is programmed for an absolute time. The upstream wrapper emulates periodic timeouts by reprogramming the comparator after each interrupt.
- The upstream PC99 default implementation is a useful porting reference, not a guarantee that every firmware/OVMF/physical platform has a usable HPET or a safe IRQ route.

## 3. seL4 IRQ and Notification authority

The seL4 capability model makes interrupt delivery an explicit authority grant:
- the initial task holds IRQControl;
- it creates an IRQHandler capability for a selected interrupt source;
- it may bind the IRQHandler to a Notification capability and then delegate only the resulting capabilities required by the timer service;
- the service acknowledges the interrupt using the IRQHandler operation and waits on its Notification.

A Notification is a signal word, not a timer and not a clock. A signal can wake a waiting thread; a bound Notification can also be delivered while that TCB is receiving from an Endpoint. The receiver distinguishes IPC from notification delivery by the badge. Notifications are not a substitute for explicit ownership, masking, acknowledgement and device-specific interrupt routing.

Pinned seL4 manual references:
- IRQHandler and IRQControl: https://github.com/seL4/seL4/blob/62e345c240a15671484530b4e6e069ce266c28d7/manual/parts/io.tex
- Notification semantics and TCB binding: https://github.com/seL4/seL4/blob/62e345c240a15671484530b4e6e069ce266c28d7/manual/parts/notifications.tex

## 4. Consequence for the HIOS deadline queue

The new `hios_deadline_queue` module is a policy-neutral data structure:
- it accepts absolute monotonic nanosecond deadlines supplied by a caller;
- orders entries by deadline and FIFO ticket;
- binds every entry to an owner and generation;
- never reads TSC/HPET/PIT, programs a comparator, acknowledges an IRQ, blocks, or wakes a TCB.

This separation is intentional. A deadline queue answers **which event is due?** A clock source answers **what time is it?** A timer driver answers **how is the next wakeup generated?** An IRQ capability answers **who may receive and acknowledge the interrupt?** These responsibilities must not collapse into a single unreviewed module.

## 5. Options still open

The next hardware-backed timer experiment can compare, without yet selecting:
1. PC99 HPET through ACPI, with a narrowly delegated MMIO mapping plus one IRQHandler/Notification path.
2. PC99 PIT as a compatibility fallback, with its shorter maximum interval and periodic-timeout limitations made explicit.
3. A TSC-based monotonic clock paired with a separate one-shot wakeup source; TSC alone does not wake a blocked thread.

Selection requires a read-only Target 001 ACPI/GOP/interrupt inventory, a check that the chosen IRQ is not already owned or routed to the kernel, and an explicit capability/authority design. No BIOS/UEFI setting, APIC route or physical IRQ was changed for this research. Physical timer/IRQ qualification is NOT RUN.
