## 2026-12-23 — Early framebuffer checkpoint added for post-handoff diagnosis

- Feature branch commits [327feba](https://github.com/alexalxandrov/HIOS/commit/327feba0e88f5257b96db89185e57406adc04e06), [d81c420](https://github.com/alexalxandrov/HIOS/commit/d81c420b45a0bcb237258df4acce03d536f81335) and [5c8d78b](https://github.com/alexalxandrov/HIOS/commit/5c8d78b751466a51b7638d8c7a5b6889491bc60a) add an early `HIOS_ROOT_TASK` framebuffer marker after BootInfo/framebuffer validation and before runtime experiments. The final `HIOS_PC_BOOTED` marker remains after those experiments.
- The early framebuffer mapping uses dedicated virtual address `0x005a0000` (not the execute-test address `0x00580000`) and CSpace slots below the reserved final 32-slot service block. OVMF CI requires the new marker in the primary run and all ten cold runs.
- Exact-commit QEMU/OVMF validation for `5c8d78b751466a51b7638d8c7a5b6889491bc60a` is pending. Do not use a new physical image until both workflows pass on the same commit.
- Owner clarified that the USB activity LED simply went dark; no actual device removal or USB reset was observed. This is consistent with GRUB finishing disk reads and is not evidence of a USB fault.
- No new physical attempt, firmware change, internal-disk change, or USB write has been made.

