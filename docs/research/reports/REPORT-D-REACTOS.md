# Report D — ReactOS, NT architecture and driver compatibility

Status: **INITIAL RESEARCH SYNTHESIS — PARTIAL**. Checked 2026-12-20. No code imported; no NT compatibility subsystem selected.

## 1. Executive conclusion

1. **ReactOS is an NT-architecture implementation, not a microkernel framework.** Its kernel target is NT 5.2 and its architecture includes NT Executive components such as Object Manager, I/O Manager, scheduler, PnP/power managers, HAL and kernel-mode drivers. The project architecture page describes x86 and x64 support. This makes it valuable for understanding NT semantics, but not a natural code base for HIOS's capability-first user-space driver model.
2. **WDM drivers are not portable device algorithms.** They depend on NT driver objects, device objects, IRPs and I/O stack locations, dispatch routines, IRQL, MDLs, kernel memory management, DMA APIs, interrupt objects, PnP/power IRPs, object handles and NT synchronization primitives. A .sys file cannot simply be moved into a HIOS driver process.
3. **The NT I/O Manager is a complete protocol and lifecycle framework.** IRPs carry a request through one or more stacked drivers; each driver gets its own stack location and can complete, forward or pend the request. PnP and power managers use the same IRP machinery. WDM compatibility would require significant NT object, dispatcher, IRQL, DMA, interrupt and lifecycle emulation.
4. **A full NT driver-compatibility layer conflicts with the early HIOS objective.** It would create a second kernel personality and a large compatibility surface before HIOS has its own ABI and DMA model. It is not a shortcut to Wi-Fi, graphics or storage support.
5. **The best value is architectural study, not whole-subsystem reuse.** Learn PDO/FDO/filter stacks, bus/function/class layering, IRP routing and cancellation, PnP state transitions, power handling, and device-interface discovery. Re-express those concepts with HIOS capabilities and asynchronous service protocols.
6. **Some independently licensed components may be candidates, but audit them separately.** ReactOS's ACPI tree includes uACPI under an MIT license. The current ReactOS copy is not automatically the best integration route; evaluate upstream uACPI directly and constrain its OS interface. Wine components may be LGPL and FastFAT sample sources have separate Microsoft licensing; neither should be assumed under the root GPL or imported wholesale.
7. **ReactOS's current stable release remains alpha.** ReactOS 0.4.16 was released 2026-08-29 after 18 months of development and contains improvements to video, audio, storage, networking and the installer. The release notes also document incomplete or newly replaced parts of the hardware stack; the project itself warns that ReactOS is alpha and is not guaranteed safe or compatible with a given machine.
8. **The project is actively developing beyond the release.** Its official build page listed 0.4.17 development builds on 2026-12-19. This does not establish a stable x64 release or Target 001 support.
9. **No NT/Win32 compatibility is required for HIOS v1.** Keep the option for a later user-mode Win32 subsystem separate from the native HIOS ABI. If compatibility becomes important, evaluate Wine components and user-mode APIs first, not Windows kernel drivers.
10. **Recommendation:** ReactOS is reference-only for NT architecture and a conditional candidate for independently reusable libraries/files. Do not adopt ReactOS as a kernel, do not import its I/O Manager/PnP/Object Manager, and do not promise .sys compatibility.

## 2. Current project state and architecture

### Release and development state

- Latest official stable release observed: **ReactOS 0.4.16**, published 2026-08-29.
- ReactOS's own README identifies the project as alpha quality and says the codebase is primarily GPL-2.0, with other licenses present.
- 0.4.16 introduced a graphical installer / unified live-and-install image and improvements to video, audio, networking, storage and third-party syncs.
- The release notes describe a new HDA bus driver and KMDF integration, a new ATA driver, FastFAT improvements, and network API changes. These are meaningful milestones, but the notes also document earlier incomplete audio support and long-standing ATA/boot issues.
- On 2026-12-19 the official build page listed 0.4.17 development builds. Nightly builds are newer than the stable release and can include regressions.

### Architecture

ReactOS implements the Windows NT family architecture. The project architecture page describes the NT 5.2 target and x86/x64 platforms. Main subsystems include:

- **HAL:** platform, interrupt and low-level hardware abstraction.
- **Kernel / Executive:** scheduler, dispatcher, synchronization, memory manager, security and executive objects.
- **Object Manager:** named objects, handles, access checks, references and object lifetimes.
- **I/O Manager:** driver objects, device objects, file objects, IRPs, completion/cancellation and driver stacks.
- **PnP Manager:** device enumeration, requirements/resources, driver matching, device start/stop/remove and rebalance flows.
- **Power Manager:** system/device power-state transitions and corresponding driver requests.
- **Configuration Manager / Registry:** persistent configuration expected by drivers and services.
- **Kernel-mode driver frameworks:** WDM and parts of KMDF/other support frameworks.
- **Win32 subsystem and user-mode services:** system processes, Win32 APIs, services, shell and applications.

The architecture is modular and layered, but its drivers are fundamentally integrated with the NT kernel API. That is materially different from HIOS's objective of exposing a small kernel mechanism layer and running native device services in separate address spaces.

## 3. NT I/O and driver model — implications for HIOS

### 3.1 Driver objects and device stacks

Typical WDM device stack:

    Application / Win32 API
            |
            v
    NT I/O Manager (creates IRP)
            |
            v
    Filesystem / class / filter driver
            |
            v
    Function driver (FDO)
            |
            v
    Bus driver (PDO for physical device)
            |
            v
    Hardware

The exact stack varies by device. Key abstractions:
- **DRIVER_OBJECT:** loaded driver image and dispatch entry points.
- **DEVICE_OBJECT:** per-device instance and stack position.
- **PDO (Physical Device Object):** bus driver representation of an enumerated physical device.
- **FDO (Functional Device Object):** function driver attachment to service a device.
- **Filter DO:** filter attachment that intercepts/transforms I/O.
- **IRP:** request packet with a fixed header and per-driver I/O stack locations.
- **IO_STACK_LOCATION:** operation code, parameters and driver-specific context for one layer.
- **File Object / handle:** per-open state and access context exposed to clients.

This layering is valuable as a design concept. HIOS can model bus → function → class → policy/filter services without copying the NT object model or requiring a global kernel-mode driver stack.

### 3.2 IRP lifecycle

Microsoft's documentation explains that the I/O Manager receives a request, creates an IRP, routes it through the appropriate drivers, tracks it until completion, and returns the status to the caller. Each driver sees its own stack location and can pass the request to the next lower driver. The PnP and power managers use IRPs to carry device lifecycle operations.

Important behaviours include:
- asynchronous completion and STATUS_PENDING;
- completion routines and stack unwinding;
- cancellation races and cancel-safe queues;
- driver-created and reused IRPs;
- buffering/direct I/O and MDL lifetimes;
- per-request and per-device extensions;
- dispatch by major/minor function codes;
- IRQL constraints and synchronous waits;
- PnP remove/stop/query operations and device power transitions.

HIOS should borrow the conceptual lifecycle requirements (request identity, cancellation, completion, dependency stacks, teardown ordering), but not the IRP wire format or internal NT assumptions.

### 3.3 Why a .sys driver cannot simply run

A kernel-mode driver expects a specific NT kernel and ABI:
- imported ntoskrnl.exe and HAL exports;
- WDM/KMDF entry points and dispatch conventions;
- NT calling conventions, data layouts, object types and status codes;
- IRQL, spinlock, DPC, APC, work-item and timer semantics;
- NT pool allocation and MDL-based memory pinning/mapping;
- DMA adapter, scatter/gather and common-buffer APIs;
- interrupt objects and ISR/DPC sequencing;
- PnP/power IRP state machines;
- registry, device-interface and service installation expectations;
- security/object-handle semantics.

Even if HIOS implements similarly named calls, the contract must match expected semantics, timing and failure behaviour. Hardware drivers also assume kernel-mode privileges; running them directly in a HIOS driver process would violate the isolation design unless a much larger emulation/hardware-mediation architecture exists.

**Conclusion:** a .sys file is not a portable source driver and not a safe userspace plugin. HIOS should port hardware protocols and algorithms through its own APIs, not binary-load NT drivers.

## 4. Licensing and provenance sample audit

The ReactOS repository root contains a GPL-2.0 license, but the project states that almost all source is GPL and some parts use LGPL, BSD or public-domain terms. Its intellectual-property guideline is project policy, not legal advice. A repository badge or root COPYING file is insufficient for an individual import.

This sample audit was made against ReactOS master commit 9942cdf63468c61d01be13156318ac1c2b610f9a as observed on 2026-12-20:

| File / component | Observed notice / provenance | Preliminary classification | HIOS conclusion |
|---|---|---|---|
| ntoskrnl/io/iomgr/irp.c | File header says GPL; describes IRP handling | GPL-2.0 under project COPYING | Do not import unless a project-wide GPL decision is explicitly made; reference only |
| ntoskrnl/io/iomgr/driver.c | File header says GPL; driver object management | GPL-2.0 | Reference only; tightly coupled to NT Executive |
| ntoskrnl/io/iomgr/iofunc.c | File header says GPL; builds IRPs for I/O operations | GPL-2.0 | Reference only; tightly coupled |
| ntoskrnl/io/pnpmgr/pnpmgr.c | File header says GPL; PnP Manager initialization | GPL-2.0 | Reference only; NT device-stack lifecycle |
| ntoskrnl/ob/obhandle.c | File header says GPL; Object Manager handle tables | GPL-2.0 | Reference only; coupled to NT object model |
| drivers/storage/port/scsiport/scsiport.c | Explicit SPDX GPL-2.0-or-later | GPL-2.0-or-later | Do not import as HIOS storage service; depends on NT ScsiPort/kernel services |
| drivers/storage/port/scsiport/scsi.c | Explicit SPDX GPL-2.0-or-later | GPL-2.0-or-later | Same; study request processing only |
| drivers/filesystems/fastfat/create.c | Microsoft copyright 1989–2000; no explicit license in this file. ReactOS 0.4.16 notes say Microsoft FastFAT was imported; Microsoft Windows Driver Samples repo uses MS-PL at repository level | HOLD: exact provenance not fully established for this ReactOS copy; do not assume root GPL or MS-PL without verifying source ancestry/notices | Do not import from the ReactOS path; separately audit exact Microsoft sample revision and its NT dependencies |
| drivers/bus/acpi_new/uacpi/source/tables.c | Located in uACPI subtree with separate MIT LICENSE; public header reports uACPI 7.0.0 | MIT for the uACPI component, subject to version and file-scope audit | Potential direct library candidate; prefer evaluating upstream uACPI rather than ReactOS wrapper |
| sdk/include/wine/ddk/wdm.h | Wine DDK path; file has no local license header; ReactOS contains a Wine fork and LGPL-2.1 license file | HOLD: exact file provenance and license need tracing | Do not import until exact Wine revision and notices are established; use public WDM documentation for independent HIOS structures |

### Additional licensing findings

- ReactOS's official IP guideline says almost all project code is GPL; selected parts are LGPL, BSD or public domain. It also has a project-specific binary linking exception allowing non-free modules to be distributed with ReactOS. That exception does not make GPL source permissively reusable by HIOS and does not replace component license obligations.
- ReactOS uses a Wine fork, described by the Wine project as LGPL-licensed. Wine source in ReactOS is not one uniform licence bucket; audit exact files and imported libraries.
- The Microsoft Windows Driver Samples repository is licensed MS-PL at repository level. The FastFAT sample has Microsoft copyright headers, but the ReactOS copy must be traced and compared before assigning the sample repository license to each file.
- The uACPI component is a separately licensed library inside a larger GPL-oriented OS. Its own MIT LICENSE must travel with any permitted substantial portion; ReactOS OS integration glue is not automatically MIT.
- A separate permissive license on a file does not erase kernel ABI dependencies, and a reusable library is not automatically safe to execute with arbitrary platform privileges.

This is a technical screening audit, not a legal opinion. Any HIOS import still requires exact file, revision, complete dependency closure, notices and distribution-model approval under docs/DONOR_POLICY.md.

## 5. What HIOS may use from ReactOS

### A. Architecture and behaviour references — recommended

- PDO/FDO/filter device-stack semantics and why bus enumeration is separate from function drivers.
- IRP routing, completion/cancellation, pending asynchronous operations and teardown.
- PnP state transitions, driver start/stop/remove, resource requirements and power notifications.
- Object Manager handle lifetimes, object references, access checks and namespace concepts.
- Storage class/port/miniport division and request lifecycle.
- Device-interface naming and registry/configuration expectations.
- Driver verifier/testing concepts, crash dumps and kernel debugging workflow.

These are design lessons, not a mandate to clone NT.

### B. Potential independent library candidates — conditional

1. **uACPI:** MIT-licensed ACPI interpreter/source in the ReactOS tree; evaluate the upstream library directly. Keep AML evaluation and OperationRegion access behind a strict HIOS host interface, and do not give the AML interpreter unrestricted physical I/O authority.
2. **Wine user-mode components:** possible basis for optional user-mode Win32 compatibility much later. They require a HIOS API-translation design, dependency and per-file LGPL review. They are not native drivers or a substitute for HIOS's native ABI.
3. **Microsoft FastFAT sample:** potential source/reference if a FAT implementation is later required, but audit the exact upstream sample under MS-PL and rework NT I/O, cache-manager, memory, synchronization and MDL dependencies. It is not a plug-in HIOS filesystem service.
4. **Small algorithms and test cases:** only where self-contained and separately licensed; otherwise implement against public specifications.

### C. Not reusable as-is

- NT Executive, Object Manager, I/O Manager, PnP Manager, Power Manager.
- ReactOS HAL, scheduler, dispatcher, memory manager, IRQL/DPC/APC machinery.
- WDM/KMDF driver infrastructure as a HIOS-native service framework.
- SCSIport and Storport drivers or miniports.
- Filesystem drivers tied to NT FSRTL/cache manager/IRP contracts.
- Graphics, audio and network NT kernel drivers.
- .sys files of any origin.
- ReactOS bootloader or registry/configuration service as HIOS ABI.
- Wine fork as a complete prepackaged Win32 subsystem without dependency and ABI design.

## 6. Proposed compatibility boundary

HIOS should maintain three separate layers:

1. **Native HIOS ABI:** original processes, IPC, capabilities, device class APIs, VFS, sockets, display, input and audio. No NT object types are required.
2. **Optional user-mode Win32 compatibility service (future only):** translates a carefully selected Win32 API subset to HIOS services. Candidate study source is Wine user-mode libraries, not ReactOS's kernel. This subsystem remains untrusted and isolated; it receives no kernel, IOMMU or device-manager authority.
3. **No kernel-mode NT driver compatibility in the initial architecture:** do not implement WDM/KMDF IRPs or load .sys modules. If this becomes a hard requirement, it needs a separate architecture review and must be isolated from the HIOS kernel/device manager. It is not a near-term driver-port strategy.

This lets HIOS run selected Win32 applications later without adopting the NT kernel or sacrificing its own native process/service model.

## 7. Target 001 relevance

Target 001 is a Whiskey Lake x86-64 laptop with Intel UHD 620, Cannon Point-LP xHCI, NVMe, AX200, SOF audio and platform-specific devices. ReactOS NT-driver work can help understand how a function/bus driver handles PCI PnP/resources, the HDA bus split, class/port/miniport layers, HID/I2C driver interfaces, and display miniport/user-mode graphics architecture.

It does **not** establish that ReactOS supports this HP model or those devices. ReactOS 0.4.16 describes newly introduced audio and ATA improvements, but those drivers target a Windows XP/Server 2003-compatible NT environment and do not port directly to a HIOS kernel.

The HP's existing Linux support remains a better direct source for hardware behaviour and protocol details. FreeBSD/Linux drivers remain more practical donors for native HIOS device ports than ReactOS WDM drivers.

## 8. Recommendations for ADR-0003 and the roadmap

- Keep ReactOS in the research/reference category for NT semantics and optional user-mode compatibility.
- Do not list ReactOS as a primary donor for initial NVMe, xHCI, AX200, i915, SOF or I2C-HID drivers.
- If HIOS later supports Win32, begin with a restricted user-mode compatibility API and Wine research. Do not begin with WDM driver compatibility.
- Add an import hold for FastFAT and Wine DDK files until exact provenance/licensing is verified.
- Consider upstream uACPI as a separate MIT library candidate, with a restricted host interface.
- Keep NT driver compatibility outside the TCB and out of the first desktop milestone.

No ADR is accepted or implementation authorized by this report.

## 9. Primary sources

### ReactOS
- Repository / current master: https://github.com/reactos/reactos
- Exact source snapshot: https://github.com/reactos/reactos/tree/9942cdf63468c61d01be13156318ac1c2b610f9a
- 0.4.16 release (2026-08-29): https://reactos.org/project-news/reactos-0416-released/
- Current official builds / 0.4.17 development builds: https://reactos.org/getbuilds/
- Download page and alpha warning: https://reactos.org/download/
- Architecture page: https://reactos.org/architecture/
- Intellectual Property Guideline: https://reactos.org/intellectual-property-guideline/
- Root GPL-2.0 COPYING: https://github.com/reactos/reactos/blob/master/COPYING

### NT driver model
- Microsoft IRP packet-driven I/O: https://learn.microsoft.com/en-us/windows-hardware/drivers/kernel/packet-driven-io-with-reusable-irps
- Microsoft points to consider about device objects: https://learn.microsoft.com/en-us/windows-hardware/drivers/kernel/points-to-consider-about-device-objects
- Microsoft WDM concepts for WDF: https://learn.microsoft.com/en-us/windows-hardware/drivers/wdf/wdm-concepts-for-kmdf-drivers
- IRP structure: https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/wdm/ns-wdm-_irp

### Reusable component candidates
- uACPI source in ReactOS: https://github.com/reactos/reactos/tree/9942cdf63468c61d01be13156318ac1c2b610f9a/drivers/bus/acpi_new/uacpi
- Microsoft Windows Driver Samples / FastFAT: https://github.com/microsoft/Windows-driver-samples/tree/main/filesys/fastfat
- Microsoft Windows Driver Samples license (MS-PL): https://github.com/microsoft/Windows-driver-samples/blob/main/LICENSE
- Wine project: https://github.com/reactos/wine
- Microsoft Windows Driver Frameworks: https://github.com/microsoft/Windows-Driver-Frameworks

---

**Conclusion:** use ReactOS to study NT semantics and assess a future optional user-mode Win32 subsystem. Do not use it as a kernel or direct donor for HIOS native device drivers. Keep HIOS independent and review each small library under its own source and license.