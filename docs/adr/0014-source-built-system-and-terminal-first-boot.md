# ADR-0014: Source-built HIOS and terminal-first graphical boot

- **Status:** ACCEPTED — OWNER-DIRECTED PROJECT REQUIREMENT
- **Date:** 2026-12-31
- **Decision owner:** HIOS project owner
- **Related:** ADR-0005, ADR-0006, ADR-0010, ADR-0013, FS-09 PM-2/PM-4/PM-5, FS-11.

## Context

The owner explicitly requires every HIOS software component to be built from its source and requires the first HIOS graphical interface to be a live terminal showing system-console output. The terminal precedes the desktop environment and all other ordinary graphical applications. This ADR defines mandatory gates; it does not claim their implementation is already complete.

## Decisions

### 1. Source-only inputs and local build outputs

1. Every HIOS-controlled installed software component is built locally from authenticated, immutable and pinned source during installation. This includes the selected GRUB UEFI bootloader, seL4 kernel and HIOS extensions, initial/root task and Bootstrap, drivers, libraries, runtimes, services, graphics, compositor, font tooling, input, terminal, shell, later desktop/window manager/Dock/Launcher/File Manager/settings, HPM and user applications.
2. Installed machine code is a local build output, never a normal downloaded package payload. HPM v1 packages are `source-bundle/v1` containers. Their payloads contain source, patches, declarative build metadata, license/notice files and reviewed non-executable source assets only.
3. HPM payload files have constrained roles: `source`, `patch`, `build-metadata`, `license-notice`, or `source-data`. They are build inputs, not prebuilt install-tree members. Payload files are normalized to mode 0644.
4. Reject precompiled executables and bytecode independent of filename extension. Inspect file identity/content and reject ELF, PE/COFF, Mach-O, WebAssembly modules, object files, archives and shared libraries. An extension denylist alone is insufficient.
5. Every locally generated installed executable must have provenance binding exact source revision/tree digest, recipe and patch digests, compiler/toolchain source identity, dependency versions/hashes, build options, max-debug profile, tests and output digest. Remote binary caches must never bypass the same identity checks.
6. The default build profile is maximum practical debugging. Any freestanding/target-specific option that cannot be enabled is recorded with the component, omitted option and technical reason.
7. A minimal authenticated Stage-0 bootstrap seed may be used only to build a source-built Stage-1 toolchain. Stage-1 then rebuilds the complete HIOS toolchain and installed components. Stage-0 is pinned, minimized, provenance-recorded and excluded from the active HIOS generation.
8. UEFI firmware, CPU microcode and platform ROM are hardware substrate, not HIOS source components. Their identity/trust remains an explicit platform input; this ADR does not claim that HIOS compiles firmware. Closed firmware blobs are not silently admitted as HIOS components.

### 2. Terminal-first graphical startup

The first user-visible HIOS graphical interface is a full-screen native graphical terminal. It is not a terminal window inside the desktop and is not deferred until after the Dock or Launcher.

Required startup order:

1. UEFI firmware transfers control through the selected UEFI boot path.
2. HIOS's GRUB UEFI executable is built from pinned source; the seL4 kernel and HIOS initial task are also locally built from pinned source.
3. seL4 starts the source-built HIOS initial task. Bootstrap validates BootInfo, memory ownership and GOP metadata.
4. Bootstrap establishes the bounded Display Service and HIOS software compositor. The Display Service receives only exact validated scanout authority; ordinary clients never receive a physical address or raw framebuffer capability.
5. The keyboard path produces validated logical key events and Unicode text.
6. Bootstrap launches the source-built graphical terminal as the first ordinary graphical process. It receives a bounded display surface/session, keyboard input and console-output endpoint only. It receives no VFS, raw block, device, root CNode or arbitrary executable-loading authority.
7. The terminal renders buffered startup messages, streams live boot/service output and displays the command prompt. Output is mirrored to the serial/headless diagnostic path.
8. Only after terminal READY and terminal-first acceptance checks pass may Bootstrap/Process Manager start desktop shell and later applications. File Manager, Launcher, Dock, settings and other apps are downstream of this gate.

### 3. Initial shell and execution policy

- The initial command interpreter uses a fixed trusted builtin table: `help`, `clear`, `version`, `status`, `logs`, `mem` and `ps`. Commands expose only information available through authorized typed service interfaces.
- No arbitrary path execution, shell command strings, package hooks, dynamic ELF paths or user-supplied executable names are allowed.
- Commands requiring storage/package services remain unavailable until those services and their capability policies exist. The first terminal does not depend on VFS and receives no VFS rights.
- Terminal is a real isolated HIOS process, not an in-bootstrap text mock. It is started only from the trusted static registry and exact source-built image identity.
- The first text profile includes strict UTF-8 decoding and Cyrillic glyph coverage. Combining-mark shaping, bidi and complex scripts are separate later gates.
- Terminal control parsing is bounded. Initially accept line controls and safe SGR text attributes only; OSC, DCS, device-control, clipboard requests, arbitrary hyperlinks and unknown escape families are rejected or inert.

### 4. Terminal milestone before desktop

Add **PM-4T — terminal-first graphical system console** before PM-4 File Manager. PM-4T depends on bounded process launch plus Display and keyboard-input service contracts. It intentionally does not depend on PM-3 dynamic VFS join/grant/revoke because the first terminal has no filesystem access. PM-4 File Manager remains a later independent gate.

PM-4T requires strict host tests, sanitizers, IPC/session-negative tests, QEMU keyboard-input smoke, serial mirroring, boot-log replay/live output and UEFI/OVMF cold-boot evidence. A static desktop or terminal-looking splash does not satisfy the gate.

### 5. Acceptance boundary

Separate acceptance evidence is required for source/toolchain closure, Stage-0 to Stage-1 bootstrap, HPM executable-payload rejection, a live isolated Display Service and keyboard path, terminal log replay and prompt input, bounded UTF-8/Cyrillic/ANSI parsing, terminal READY before all desktop launches, FS-10 source review and exact-head QEMU/OVMF qualification.

## Current implementation boundary

The repository currently has a static GOP desktop preview, a bounded glyph-rendering primitive and a logical desktop-shell input contract. It does not yet have a live graphical terminal, terminal shell, integrated terminal input path or authenticated full source-build installer. The integrated Display TCB currently has no GOP/framebuffer capability; Bootstrap remains scanout writer. These are open implementation gaps.

No physical disk, EFI variable, firmware, Secure Boot key or physical boot medium is modified by this decision or its host-only implementation work.
