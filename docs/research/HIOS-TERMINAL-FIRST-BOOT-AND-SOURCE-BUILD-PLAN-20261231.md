# HIOS terminal-first boot and source-build plan

**Date:** 2026-12-31  
**Status:** OWNER-DIRECTED REQUIREMENT — IMPLEMENTATION OPEN  
**Controlling decision:** [ADR-0014](../adr/0014-source-built-system-and-terminal-first-boot.md)

## 1. Complete source-build rule

Every HIOS-controlled installed executable, driver, library, runtime, service, bootloader and application is built locally from authenticated immutable source. This covers GRUB, seL4, HIOS Bootstrap, input/display/graphics/compositor/font tooling, terminal/shell, later desktop components, HPM and user apps.

HPM packages are source bundles. A bundle may contain source code, patches, declarative recipes, dependency/source locks, provenance, license/notice files and reviewed non-executable source assets. It must not contain precompiled HIOS ELF/PE/Mach-O/COFF executables, object/archive/shared libraries or WebAssembly bytecode as install payloads. The HPM parser inspects file signatures/content as well as path names.

The only bootstrap exception is a minimal authenticated Stage-0 seed used to build Stage-1. Stage-1 is built from source and then rebuilds the complete HIOS toolchain and installed components. Stage-0 is temporary, pinned, recorded and excluded from the active HIOS generation. CI runners, QEMU and OVMF are disposable build/test infrastructure, not HIOS components shipped in the target image. UEFI firmware and platform microcode are external hardware substrate.

For each generated executable retain provenance binding source revision/tree hash, recipe/patch hashes, compiler and toolchain source identity, dependencies, flags, max-debug exceptions, tests and output digest.

## 2. First graphical screen: live HIOS terminal

The first HIOS graphical interface is a native full-screen terminal, not a terminal window shown after the desktop starts.

It displays buffered boot messages, live service/system output, an interactive prompt and command responses. All output is mirrored to serial/headless diagnostics. When graphics startup fails, serial remains the recovery channel; a static desktop or blank screen is not terminal acceptance.

### Required order

```text
UEFI firmware
  -> source-built GRUB UEFI
  -> source-built seL4 kernel
  -> source-built HIOS initial task / Bootstrap
  -> BootInfo + GOP validation
  -> bounded Display Service + software compositor
  -> keyboard input path
  -> source-built graphical terminal process
  -> startup-log replay + live log stream + prompt
  -> terminal READY gate
  -> desktop shell / windows / Dock / Launcher
  -> File Manager / settings / other apps
```

The desktop cannot preempt the terminal or expose an app launcher before terminal READY.

## 3. First terminal scope

### Rendering/text

- Full-screen fixed-grid terminal first; a resizable desktop terminal window may later reuse the same core.
- Caller-owned bounded cell buffer, explicit dimensions, bounded scrollback and cursor; no unbounded heap allocation.
- Strict incremental UTF-8 decoding, with Cyrillic coverage mandatory for the first user-facing profile.
- HIOS software graphics surface with source-derived and license-reviewed font assets. Generated glyph tables are build outputs, not precompiled executable package inputs.
- Line feed, carriage return, backspace, tab, wrapping, cursor and scrolling.
- Bounded SGR subset only. OSC, DCS, clipboard, hyperlinks, device-control and unknown escape families are rejected or inert. Parsing never invokes a host command.
- Deterministic fallback for unsupported codepoints; full shaping, combining marks, bidi and complex scripts remain later work.

### Command interpreter

The initial builtin table is `help`, `clear`, `version`, `status`, `logs`, `mem`, `ps`. It uses a bounded line editor and trusted command IDs. No arbitrary path execution, shell pipelines, redirection, scripts, package hooks or arbitrary ELF loading. Commands requiring VFS or HPM are unavailable until those services are accepted.

### Capability boundary

Terminal receives its own TCB/CSpace/VSpace and bounded memory, one display session, one keyboard-input endpoint and one bounded console/log endpoint. It receives no root CNode, Untyped, IRQ, PCI, MMIO, DMA, devices, raw block, VFS or package-install authority. A command is a request to a trusted service, never a capability grant.

## 4. FS-09 terminal milestones

Host validation on PR head `ed9820f76995c5d8fa5533f83ce9213369635746`: [Terminal Host Validation](https://github.com/alexalxandrov/HIOS/actions/runs/52976544357) passed all three CTest targets in both normal and ASan/UBSan builds. This covers the terminal core/parser, renderer against HIOS Graphics, and bounded line editor/fixed command allowlist. It does not cover a running terminal TCB, live framebuffer delegation, keyboard routing or startup ordering.

| Gate | Work | State | Acceptance |
|---|---|---|---|
| PM-4T-0 | Terminal ABI, cell/scrollback model, UTF-8 and safe control parser | **HOST PASS; SYSTEM INTEGRATION OPEN** | Core CTest and ASan/UBSan pass; kernel log-endpoint integration and fuzzing remain open |
| PM-4T-1 | Source-built font-data pipeline and graphics-surface renderer | **RENDERER HOST PASS; FONT PIPELINE OPEN** | Renderer builds against HIOS Graphics and passes normal/sanitizer tests; source-derived font assets, Cyrillic font fixtures and target surface lifecycle remain open |
| PM-4T-2 | Keyboard routing, line editor and fixed builtin table | **EDITOR HOST PASS; QEMU INPUT OPEN** | Line editor/allowlist tests pass normal and sanitizer builds; keyboard routing, text layout and QEMU end-to-end input remain open |
| PM-4T-3 | Isolated terminal TCB, display/input/log endpoints, startup replay | **BLOCKED BY DISPLAY/PROCESS LIFECYCLE** | Badge/session isolation, stale IPC, quiesce/revoke, log replay/stream and terminal process supervision |
| PM-4T-4 | Terminal-first boot gate and serial mirroring | OPEN | Terminal READY precedes desktop; QEMU and OVMF cold-boot ordering evidence |
| PM-4T-5 | Terminal qualification | OPEN | FS-10 review, fuzz, sanitizers, output/input stress, exact-head boot evidence |

PM-4T does not depend on PM-3 dynamic VFS grant/revoke. The first terminal receives no VFS session. PM-3 remains required for later VFS-backed applications and File Manager operations.

## 5. Desktop after terminal

After PM-4T passes:
1. launch the desktop shell/window manager as normal source-built native processes;
2. add Dock, Launcher, Control Center, window management and desktop lifecycle;
3. add File Manager after PM-3 VFS/storage acceptance;
4. add settings, package UI and other apps;
5. keep terminal as a first-class application and diagnostic recovery interface.

## 6. Source-build bootloader gate

The OVMF workflow is a test harness, but the GRUB image used by it must be generated by building pinned GRUB source. A distribution-provided `grub-efi-amd64-bin` executable is not acceptable as the HIOS bootloader artifact in a source-build acceptance run. QEMU, OVMF and disk-image utilities remain disposable test-host infrastructure, not installed HIOS components.

A source-build record must capture exact GRUB/seL4/Bootstrap source hashes, toolchain versions and build options. OVMF success qualifies only the emulator path; physical Target 001 qualification remains separate.

## 7. Explicit limitation

This plan does not claim that the terminal, source-build installer, Display delegation or keyboard path is implemented. Current desktop and font components are reusable prototypes, not a running GUI terminal. No physical storage, EFI variables, firmware, Secure Boot keys or physical media are touched.
