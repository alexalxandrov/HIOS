# HIOS physical boot diagnostics — Target 001

**Status:** exact-head host/QEMU/OVMF diagnostics passed for the current developer image; physical Target 001 entry remains UNQUALIFIED and no new USB write has been performed.
**Target:** HP EliteBook x360 1030 G4, Intel Core i7-8665U / Cannon Point-LP PCH.
**Branch:** `feature/persistent-supervisor-tcb-prototype`.

## 1. Latest physical observation

On 2026-12-23 the owner wrote the corrected 128-MiB UEFI image to the Transcend 8GB USB from Parrot OS. The writer reported:
- image byte comparison: PASS;
- backup GPT relocation: completed;
- `sgdisk -v`: no problems found;
- target: `/dev/sdc`, Transcend 8GB.

The owner repeated the one-time UEFI boot on Target 001. The visible result was unchanged from the prior attempt: the display remained at the last GRUB handoff marker, `HIOS_GRUB_BOOT_HANDOFF_BEGIN`. This is not proof that GRUB failed to transfer control. There is still no physical serial capture, so the current evidence does not distinguish kernel entry, kernel early failure, initial-task entry, or a running root task without a visible GOP mapping.

Do not reflash the USB until a diagnostic image has passed its CI gates and the owner explicitly approves a fresh write to a freshly identified USB device.

## 2. Root-task diagnostic markers

Commit `164e9af41b8d4f0d3bad5aa06b0020e50678d513` adds serial checkpoints to `bootstrap/src/main.c` which are independent of GOP availability:

- `HIOS_DIAG_ROOT_TASK_ENTRY`
- `HIOS_DIAG_STAGE bootinfo_validation_begin/pass`
- `HIOS_DIAG_STAGE framebuffer_metadata_parse_begin/pass`
- `HIOS_DIAG_DISPLAY_PATH ...`
- `HIOS_DIAG_STAGE framebuffer_prepare_begin/pass/skipped_nonfatal`
- `HIOS_DIAG_STAGE child_elf_validation_begin/pass`
- `HIOS_DIAG_STAGE retype_experiment_begin/pass`
- `HIOS_DIAG_STAGE child_cspace_experiment_begin/pass`
- `HIOS_DIAG_STAGE final_idle_loop`

Fatal validation paths emit `HIOS_DIAG_FATAL stage=...` before entering the existing fail-stop `seL4_Yield()` loop.

The intent is to separate two independent facts:
1. whether the root task has started and how far it progressed;
2. whether an early GOP mapping was available and the screen banner could be written.

The existing visible `HIOS_ROOT_TASK_ENTERED display=gop` message remains a framebuffer-pixel checkpoint and is intentionally not used as the only root-task-entry signal.

The root-task marker commit was followed by a GOP diagnostic text panel implementation on the same branch. The panel is a bounded **80 columns × 16 rows** framebuffer text area with 5×7 glyphs in 6×8 cells and a rolling 16-line log. The separate 84×7 status banner remains at the top; the text panel starts eight pixels below it so the final `HIOS_PC_BOOTED` banner does not overwrite diagnostic lines. The framebuffer mapping is sized from the actual GOP pitch and the combined banner/panel extent; page count is bounded at 256, and the CSpace range search fails closed if enough empty slots are unavailable. Early checkpoints are buffered before GOP mapping and replayed when the display path becomes ready. A full debug-panel pixel readback compares the rendered 80×16 area against the expected glyph bitmap and emits a checksum marker before marking the panel ready. Serial `printf` checkpoints remain independent of display availability.

The UEFI/OVMF workflow now requires `HIOS_DEBUG_SCREEN_READY cols=80 rows=16 char_height=8 top_pixels=8 mapped_pages=` and `HIOS_DEBUG_SCREEN_READBACK_PASS cols=80 rows=16 top_pixels=8` in addition to the existing final-banner pixel readback. CI must pass on the exact current head before this is considered validated. The screen-panel code and its OVMF marker are still not physical-hardware evidence.

## 3. seL4 serial-port configuration: source-audited

The pinned seL4 source revision is `62e345c240a15671484530b4e6e069ce266c28d7`.

Source inspection confirms:

- `src/arch/x86/kernel/cmdline.c` parses `console_port=` when kernel printing is enabled.
- The same file parses `debug_port=` for debug builds / kernel printing.
- `src/arch/x86/kernel/boot_sys.c` passes the Multiboot2 command-line tag to `cmdline_parse()`.
- `src/plat/pc99/machine/io.c` initializes the selected I/O base as a 16550-compatible UART at 115200 baud, 8 data bits, no parity, one stop bit, and sends kernel debug output through that port.

Therefore a GRUB Multiboot2 command line can direct seL4 kernel output to a verified I/O-port base instead of assuming the default COM1 address `0x3f8`. The chosen port must first be confirmed from Target 001's live PCI resources. Do not guess an I/O address or change firmware/AMT provisioning as part of this diagnostic.

References:
- [Pinned seL4 cmdline.c](https://github.com/seL4/seL4/blob/62e345c240a15671484530b4e6e069ce266c28d7/src/arch/x86/kernel/cmdline.c)
- [Pinned seL4 Multiboot2 boot parser](https://github.com/seL4/seL4/blob/62e345c240a15671484530b4e6e069ce266c28d7/src/arch/x86/kernel/boot_sys.c)
- [Pinned PC99 UART initialization](https://github.com/seL4/seL4/blob/62e345c240a15671484530b4e6e069ce266c28d7/src/plat/pc99/machine/io.c)

## 4. Target 001 serial-controller candidate

The checked-in hardware inventory records PCI function `00:16.3`, Intel Cannon Point-LP Keyboard and Text (KT) Redirection, PCI ID `8086:9de3`, with Linux driver `serial`. This is a plausible serial diagnostic endpoint, distinct from assuming a legacy COM1 at `0x3f8`.

A fresh read-only inventory supplied by the owner now preserves the live BAR/I/O-port address and ttyS mapping. Intel AMT provisioning was checked independently and is `unprovisioned`; this does not establish that Serial-over-LAN is enabled or reachable.

Intel's Cannon Point-LP PCH datasheet identifies device `9de3` as D22:F3, Keyboard and Text Redirection. Intel describes the KT/SOL function as a standard PCI serial device that can redirect serial data to a management console through integrated LAN. That establishes the device's intended role, not that AMT/SOL is enabled or remotely reachable on this particular HP.

- [Intel Cannon Point-LP PCH datasheet](https://cdrdv2-public.intel.com/337867/337867_CNL_PCH_LP_Datasheet_rev006.pdf)
- [PCI ID 8086:9de3 details](https://manuals.plus/devices/pci/8086/device/9de3)

## 5. Read-only Parrot inventory required

Before adding the target-specific `console_port=` and `debug_port=` arguments to the GRUB image, run the following in Parrot. These commands only inspect PCI resources, tty registration, kernel logs and I/O-port allocation; they do not write to the controller or alter firmware settings.

```bash
printf '\n=== PCI KT Redirection function ===\n'
sudo lspci -nnk -s 00:16.3
sudo lspci -vv -s 00:16.3

printf '\n=== PCI resource BARs ===\n'
cat /sys/bus/pci/devices/0000:00:16.3/resource

printf '\n=== ttyS device mapping ===\n'
for p in /sys/class/tty/ttyS*; do
    [ -e "$p" ] || continue
    printf '%s -> ' "$(basename "$p")"
    readlink -f "$p/device"
done

printf '\n=== Serial driver inventory ===\n'
sudo cat /proc/tty/driver/serial

printf '\n=== I/O port allocation ===\n'
grep -Ei 'serial|uart|2060' /proc/ioports || true

printf '\n=== Relevant boot messages ===\n'
sudo dmesg --color=never | grep -Ei 'ttyS|serial|9de3|KT Redirection|AMT|SOL' || true
```

Record the actual I/O BAR start/length and the matching ttyS mapping. If the device exposes an 8-byte I/O region and a matching 16550 tty, compare the values rather than inferring them from a device name.

## 6. Next gates

1. Complete the read-only Parrot inspection above.
2. Confirm the exact UART I/O base and whether it is the KT Redirection function.
3. Validate the root-task marker changes in native QEMU and UEFI/OVMF CI.
4. If a reliable capture route exists, add the exact verified `console_port=` and `debug_port=` values to the GRUB Multiboot2 command line and verify the complete diagnostic stream under OVMF.
5. Determine whether physical capture is possible through Intel AMT SOL or another supported serial route. AMT provisioning/network changes are separate owner-controlled actions and are not assumed.
6. Only then prepare a new USB image. Physical write and one-time F9 boot require fresh owner approval and fresh USB identification.

No internal storage, UEFI NVRAM, BootOrder, Secure Boot state/keys, firmware, PCI configuration or AMT provisioning has been changed by this work.


## 7. Updated Target 001 findings — 2026-12-23

The owner supplied a fresh inventory from Linux on the HP EliteBook x360 1030 G4, BIOS R94 01.32.00. The shell prompt identified the session as Kali; the USB image writing itself was performed on Parrot OS.

- PCI function `00:16.3`: Intel Cannon Point-LP KT Redirection, PCI ID `8086:9de3`, driver `serial`, module `8250_pci`.
- BAR0: I/O ports `0x4060–0x4067` (8 bytes).
- BAR1: MMIO `0xe9213000–0xe9213fff` (4 KiB).
- tty: `/dev/ttyS0`, sysfs device path resolves to PCI function `0000:00:16.3`.
- Kernel driver report: `ttyS0 at I/O 0x4060 (irq = 19, base_baud = 115200) is a 16550A`.
- MEI: PCI `00:16.0`, `8086:9de0`, driver `mei_me`; `/dev/mei0` exists, state `ENABLED`.
- MEI firmware version `12.0.96.2562`; HBM `2.2`.
- `mei-amt-check`: AMT present true, provisioning state `unprovisioned`, legacy mode false.

This confirms the KT serial function and its I/O BAR and confirms the MEI transport responds. It does **not** prove AMT provisioning or SOL availability. No AMT, BIOS or firmware settings were changed. The I/O base is a Target 001 observation and must not be treated as a universal HIOS constant.

## 8. Updated next gates

1. Complete exact-head native QEMU and ten cold UEFI/OVMF CI for the expanded GOP diagnostic screen; require the panel-ready marker and retain evidence.
2. Keep PR #39 Draft/unmerged and `main` unchanged; no merge is authorized by the current workflow instruction.
3. Use the exact-SHA UEFI image from the feature branch only after fresh USB identification and explicit owner authorization for the write.
4. Re-run the read-only Target 001 PCI/tty inventory and confirm that `00:16.3` still maps to `ttyS0` at I/O base `0x4060` before selecting the HP-specific GRUB profile.
5. Use the one-time F9 boot menu; do not change BootOrder, Secure Boot keys/state, firmware, NVRAM or AMT provisioning. Capture the local KT UART output and photograph the GOP panel.
6. Physical root-task entry, UART capture and visible GOP output remain UNQUALIFIED until demonstrated on Target 001.

AMT provisioning/network changes are not required for the visible GOP diagnostic panel and remain separate owner-controlled operations. No internal storage, UEFI NVRAM, BootOrder, Secure Boot state/keys, firmware, PCI configuration or AMT provisioning has been changed by this work.


## 9. GRUB-visible serial profiles — added 2026-12-23

The UEFI GRUB configuration now presents a **five-second visible menu** with two boot entries:

- `HIOS — Standard UEFI / COM1 (OVMF)`: explicit `console_port=0x3f8 debug_port=0x3f8`, default entry for reproducible OVMF/QEMU serial evidence.
- `HIOS — HP EliteBook x360 1030 G4 / KT UART 0x4060`: explicit `console_port=0x4060 debug_port=0x4060`, based on the owner's read-only PCI BAR and ttyS0 inventory.

The GRUB output is configured for both serial and EFI console when the GRUB serial terminal initializes; if serial initialization is unavailable, EFI console remains active. The menu permits selecting the HP-specific port without changing firmware or AMT provisioning. Kernel serial output on the KT interface is only a local UART routing configuration; because AMT is unprovisioned, this does not claim external SOL capture is available.

The UEFI workflow's dependency resolver now accepts a successful native/QEMU bootstrap run for the exact same SHA and branch from either `push` or `pull_request`. It still rejects any run with a different commit, branch, workflow name, or failed conclusion.

## 10. GOP virtual-address isolation and exact-SHA artifact — exact-head emulator CI passed

The framebuffer mapping had two low-address conflicts after the extent was expanded for the 80×16 panel:

1. UEFI/OVMF run [51415130131](https://github.com/alexalxandrov/HIOS/actions/runs/51415130131) reported `seL4_FailedLookup` (error 6) at virtual address `0x600000`, frame index 96, with mapping base `0x005a0000`. The workflow resolver had accepted an older QEMU artifact: the artifact run's own `head_sha` was `7cedc0e45d34ca1284abfbbbaadf731eadbdd31d`, while PR metadata had dynamically refreshed to a newer branch head. This OVMF run therefore did not validate the source revision it was associated with.
2. Trial base `0x00500000` overlapped the root-task stack at `0x53ef80`; OVMF faulted during the expanded mapping.
3. Restoring base `0x005a0000` avoided the stack but overlapped root-task data/BSS at `0x600400`, observed after the framebuffer map became ready. The low VSpace region is therefore not safe for the expanded GOP extent.

Current cumulative branch correction:

- GOP mapping base is a dedicated high canonical user virtual address: `0x0000008000000000` (PML4 index 1), away from root-task ELF, stack, IPC buffer, and BSS.
- Bootstrap allocates three RAM-backed hierarchy objects (PDPT, PageDirectory, PageTable), reserves three CSpace slots after the Frame-cap range, and maps the hierarchy into the initial root PML4/PDPT/PD before mapping GOP Frames. The GOP extent is bounded at 256 4-KiB pages and fits within one 2-MiB leaf PageTable window.
- Each hierarchy retype and map step has a serial checkpoint; failures are fail-closed. The root PageTable cap is retained and not delegated to services. The child VSpace experiment continues to build its own low-address hierarchy, so the GOP mapping no longer occupies its test window.
- The UEFI artifact resolver requires the successful bootstrap/QEMU run's own `head_sha` to equal the exact expected source SHA. It no longer accepts a dynamically updated `pull_requests[].head.sha` field as artifact identity.
- OVMF CI requires `HIOS_FRAMEBUFFER_PAGE_TABLE_PLAN`, `HIOS_FRAMEBUFFER_PAGE_TABLE_READY`, framebuffer map/readback markers, and the final banner.

The prior failures are retained as diagnostic evidence, not as successful physical boot. Exact-head native QEMU and UEFI/OVMF cold-boot validation passed on branch commit `09b6a185362daaf0010ea0a1467fec3cc4e86270` (ten independent cold runs in each emulator; see [QEMU](https://github.com/alexalxandrov/HIOS/actions/runs/51554213567) and [UEFI/OVMF](https://github.com/alexalxandrov/HIOS/actions/runs/51554213584)). OVMF may negotiate either the preferred 1920×1080×32 mode or its declared 1280×800×32 fallback; CI validates the corresponding pitch, panel extent, mapped page count and 2-MiB upper bound. Physical Target 001 remains UNQUALIFIED.


## 11. Guardian/resource-accounting Target 001 acceptance checklist — 2026-12-24

**Status: NOT RUN on physical Target 001.** Emulator success (QEMU/OVMF) is not physical qualification. This session cannot attach to the laptop, observe its serial/GOP output, identify its currently inserted USB device, or verify its live firmware configuration. Do not mark the following steps passed from CI evidence.

### Preconditions

- Record the exact branch commit SHA, successful native/QEMU artifact identity and generated UEFI image SHA-256.
- Confirm the intended image is generated from that exact source SHA and that its detached build manifest verifies.
- On the target host, re-run the read-only PCI/tty inventory in sections 5 and 7; confirm PCI 00:16.3 is still the KT Redirection function and that its current I/O BAR still maps to the expected serial device. Treat 0x4060 as a recorded device observation, not a platform-wide constant.
- Identify the USB device by model, serial, capacity and current mount points before any write. Do not use a guessed /dev/sdX name. Confirm no internal disk or mounted partition is targeted.

### Physical boot procedure (owner-operated)

1. Prepare the exact-SHA removable image only after explicit owner authorization for the USB write. Verify the image checksum before writing and read back/verify the written media after safe unmount.
2. Use the one-time F9 boot menu; do not change BootOrder, Secure Boot keys/state, firmware settings, NVRAM or AMT provisioning.
3. Select the HIOS UEFI removable-media entry and the HP EliteBook / KT UART profile only after confirming the current BAR/tty mapping.
4. Capture root-task serial output through the local UART/approved capture path and photograph the physical display. AMT SOL must not be assumed available; the recorded MEI state is not proof of provisioning or remote SOL access.
5. Require the complete final marker set from the exact artifact: root-task entry, persistent Supervisor loop, both service generations, Guardian authorization after exact PEEK and before ACK, client-only revoke/recovery, zero resource usage after revoke, and final HIOS GOP banner/readback.
6. Record cold power-cycle repeats separately from a warm reboot. Preserve raw serial logs, photographs, image checksum, firmware/PCI inventory and any failure logs.

### Acceptance record

- Target model / BIOS revision: **not re-observed in this session**
- Source commit / image SHA-256: **not yet recorded on physical target**
- USB identity and read-back verification: **NOT RUN**
- One-time F9 UEFI boot: **NOT RUN**
- KT UART ttyS0 capture: **NOT RUN**
- Physical GOP banner/readback: **NOT RUN**
- Cold-start repeatability: **NOT RUN**
- AMT/SOL: **not claimed; provisioning remains owner-controlled**

No physical USB write, internal-storage operation, UEFI NVRAM/BootOrder update, Secure Boot change, firmware change, PCI configuration write or AMT provisioning was performed by this session.


## 12. Current four-owner developer image — 2026-12-24

The exact PR-head source `27ae9367bacb9cfc4501d9d41a104cc0867812c6` passed host tests, 10/10 native QEMU cold boots and 10/10 UEFI/OVMF cold boots. The UEFI evidence artifact is [#17775355445](https://github.com/alexalxandrov/HIOS/actions/runs/51601611633/artifacts/17775355445), archive SHA-256 `cce38359f80b4960266fb5522c3415035017792ccc0e6590f85b65817ee38a31`. Its raw 128-MiB GPT/FAT32 image SHA-256 is `482ee7d0b89fcf1e3805d2bfcca9f71c61a8c664bfd5d19c49871794661d4196`.

The image's visible five-second GRUB menu has two profiles: standard COM1 (`0x3f8`) for OVMF/QEMU and the HP EliteBook x360 1030 G4 KT UART (`0x4060`) based on the owner's 2026-12-23 read-only inventory. Re-run that inventory before selecting the HP profile; `0x4060` is a target-specific observation, not a global constant. The image is an **unsigned developer image and is not Secure Boot qualified**.

Emulator validation alone does not qualify Target 001. The owner subsequently reported a successful physical boot and runtime test, recorded in section 13. This report does not establish full hardware qualification or independently bind the tested media to the image hash.


## 13. Owner-reported physical validation of PR #39 image — 2026-12-24

**Status: LIMITED PHYSICAL BRING-UP REPORTED SUCCESSFUL; FULL HARDWARE QUALIFICATION REMAINS OPEN.**

After receiving the 128-MiB developer image from PR-head commit `27ae9367bacb9cfc4501d9d41a104cc0867812c6`, the owner confirmed all of the following for Target 001 (HP EliteBook x360 1030 G4):

- The system booted from the USB image successfully.
- Guardian Recovery operated successfully.
- The system remained stable during the reported test, without hangs or unexpected reboots.

**Evidence classification:** owner-reported test result. The report is not independently observed by CI or this repository. The exact USB media identity and read-back checksum transcript, raw KT UART capture, physical GOP pixel-readback evidence, and number of independent cold-power-cycle repetitions were not supplied with this confirmation. Therefore the physical test is recorded as successful bring-up, not as full hardware qualification.

The image published for this test has raw SHA-256 `482ee7d0b89fcf1e3805d2bfcca9f71c61a8c664bfd5d19c49871794661d4196`; the owner confirmation does not independently prove that the bytes written to the USB matched this hash.

Still not qualified: Secure Boot, TPM measured boot/anti-rollback, SMP, VT-d/IOMMU and DMA isolation, device/IRQ ownership, production timer/IRQ integration, storage, input, networking, desktop operation, and whole-system formal verification. ADR-0002 remains PROPOSED. No claim is made that AMT/SOL was provisioned or used.
