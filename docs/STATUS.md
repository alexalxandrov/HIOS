## 2026-12-23 — Early root-task GOP checkpoint passes hosted validation

- On exact feature commit `5c8d78b751466a51b7638d8c7a5b6889491bc60a`, QEMU [#51384843095](https://github.com/alexalxandrov/HIOS/actions/runs/51384843095) and OVMF [#51384843053](https://github.com/alexalxandrov/HIOS/actions/runs/51384843053) both completed **success**. QEMU passed **10/10** independent cold runs. OVMF passed **10/10** independent cold runs on the exact same SHA.
- Each OVMF serial log verifies the ordered markers: `HIOS_GRUB_BOOT_HANDOFF_BEGIN`, `HIOS_ROOT_TASK_ENTERED display=gop stage=before_runtime_experiments`, `HIOS_PERSISTENT_SUPERVISOR_LOOP_READY`, and final `HIOS_PC_BOOTED display=gop`. The final 84×7 GOP pixel readback is 200 white pixels with checksum `0xa274bbad52080b27`.
- Artifact [17685442498](https://github.com/alexalxandrov/HIOS/actions/runs/51384843053/artifacts/17685442498), ZIP SHA-256 `a967a83a356890bf4c8eee8c02b4902db6e26a02c20f46462f8754824255bb4f`; internal checksum manifest passed.
- Diagnostic 128-MiB image SHA-256: `15ba4ba4a29bbf62fa860c314c5b0cc388f1f3b7cab6eefa1efd814ea52417c5`. Primary/backup GPT and partition CRCs, HIOSBOOT ESP and FAT32 boot sector validated.
- **Physical HIOS boot remains unverified.** The owner-reported second attempt reached the GRUB handoff line. The Transcend LED merely went dark; no actual USB disconnect was observed. The early visual checkpoint is now available in OVMF, but requires a new physical test to establish whether it appears on the HP.
- The new diagnostic image has not been written to USB. Before another physical run, refresh the read-only Target 001 inventory on the actual HP, review recovery, re-identify external media and use only the one-time Boot Menu. Internal BC511/Kali, EFI NVRAM/BootOrder, Secure Boot keys/settings and firmware remain untouched.
- Detailed evidence boundary: [first-boot observations](research/HIOS-FIRST-BOOT-OBSERVATIONS.md).

## 2026-12-23 — Early framebuffer checkpoint added for post-handoff diagnosis

- Feature branch commits [327feba](https://github.com/alexalxandrov/HIOS/commit/327feba0e88f5257b96db89185e57406adc04e06), [d81c420](https://github.com/alexalxandrov/HIOS/commit/d81c420b45a0bcb237258df4acce03d536f81335) and [5c8d78b](https://github.com/alexalxandrov/HIOS/commit/5c8d78b751466a51b7638d8c7a5b6889491bc60a) add an early `HIOS_ROOT_TASK` framebuffer marker after BootInfo/framebuffer validation and before runtime experiments. The final `HIOS_PC_BOOTED` marker remains after those experiments.
- The early framebuffer mapping uses dedicated virtual address `0x005a0000` (not the execute-test address `0x00580000`) and CSpace slots below the reserved final 32-slot service block. OVMF CI requires the new marker in the primary run and all ten cold runs.
- Exact-commit QEMU/OVMF validation for `5c8d78b751466a51b7638d8c7a5b6889491bc60a` is pending. Do not use a new physical image until both workflows pass on the same commit.
- Owner clarified that the USB activity LED simply went dark; no actual device removal or USB reset was observed. This is consistent with GRUB finishing disk reads and is not evidence of a USB fault.
- No new physical attempt, firmware change, internal-disk change, or USB write has been made.

