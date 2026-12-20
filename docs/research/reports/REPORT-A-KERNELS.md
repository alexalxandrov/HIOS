# Report A — kernel and native OS foundation survey

Status: **HISTORICAL PRE-DECISION RESEARCH SYNTHESIS — PARTIAL**. Checked 2026-12-20. The owner later accepted standalone seL4 in ADR-0001 on 2026-12-20. Earlier L4Re-first ordering and candidate rankings in this report are superseded; preserve them only as historical source observations. This is not an independent-agent report and does not authorize code imports.

## 1. Executive conclusion

1. **L4Re/Fiasco is now the strongest practical foundation candidate to investigate first** for native HIOS. It has an x86-64 microkernel, a broader native service framework, ACPI/PCI resource management, IOMMU/DMA-space facilities, UEFI image generation, and an NVMe server. The open framework is not a ready-made general-purpose desktop, and the certified L4Re Secure Separation Kernel must be assessed separately from the public framework.
2. **The L4Re Secure Separation Kernel 1.0.2 certification is unusually relevant but bounded.** The exact evaluated TOE received EUCC High / EAL4+ (including AVA_VAN.3 and ALC_FLR.3). Its published hardware requirements span Intel Broadwell–Meteor Lake with VT-x/EPT and Intel IOMMU, which includes the target CPU generation. The HP laptop itself, its firmware, peripherals, boot chain, and a future HIOS build are not certified.
3. **The certified L4Re separation model has two target-relevant constraints:** PCI device ownership is reassigned only after reboot with another configuration; and its strongest side-channel separation assumptions rely on CPU cores on different sockets with no shared L1/L2 and certain microarchitectural structures. Target 001 is a single-socket laptop. Capability isolation remains a useful design concept, but HIOS must not claim certified strong separation across compartments on this machine without a precise argument.
4. **seL4 remains the strongest formal-verification candidate at the kernel level, not an automatically verified PC operating system.** The documented X64 proof is C-level functional correctness without the fast path and is scoped to PC99. Current verified configurations exclude device address translation through IOMMU and kernel startup. The proof does not establish target-specific SMP, VT-d, boot, driver, or desktop correctness.
5. **Microkit 2.4.0 is not a shortcut to a verified desktop.** It uses seL4's MCS kernel configuration and is designed for a statically configured system with resources assigned at initialization. Its manual describes an embedded/IoT-oriented framework; its current MCS C implementation does not inherit a completed x86 proof. Compare Microkit and standalone seL4 separately.
6. **L4Re has a head start in useful services, but not enough to call it turnkey.** Its framework includes user-space resource management and a native NVMe server. Current L4Re USB documentation describes OHCI and HID keyboard/pointer support, not a ready xHCI driver for Target 001. Its published Ixl network driver list does not include Intel AX200.
7. **NOVA is lower priority for HIOS's first prototype.** It has a capability-oriented native multi-server model, but its own README calls it experimental and not feature-complete. Its virtualization/hypervisor design is central, and the associated NRE environment still has important native desktop gaps.
8. **Redox and HelenOS are valuable full-system comparators**, particularly for Rust/native services, VFS, graphics, and driver boundaries. Their general desktop ambitions do not prove support for the exact Target 001 devices.
9. **A custom HIOS kernel is a real option, but it should not be the first implementation path.** It creates the largest amount of unaudited privileged code and forces HIOS to build memory management, scheduling, IPC, interrupts, capability revocation, ACPI, PCI, IOMMU, and boot security before the first useful system.
10. **Do not decide from certification or proof labels alone.** The next gate should compare reproducible minimal boots and one real native service path under the same test plan, including DMA/IOMMU and restart failure handling.

## 2. Scope and method

This report evaluates native bare-metal x86-64 OS foundations for the HP EliteBook x360 1030 G4. It compares the kernel and the system-building framework separately. The objective is a coherent HIOS desktop with native processes and drivers; virtual machines are not an operating-system composition mechanism. Emulators may be used only for development tests.

Evidence was checked against upstream source repositories, official manuals, release notes, certification documents, and vendor security material. Exact repository snapshots below are pinned where available. Certification statements apply only to the precise evaluated product/configuration. “Supported” in an upstream source is not a claim that HIOS has validated the target hardware.

### Source snapshots inspected

| Project | Snapshot inspected | Current evidence |
|---|---|---|
| seL4 | Official 17.0.0 release; Microkit 2.4.0 | Release notes and current verified-configurations / x86 configuration documents |
| L4Re Fiasco | `L4Re/fiasco`, commit `8ccef5463c3e7d780f51e26c426d2fa554e011ce` | x86-64 kernel repository, README and SPDX package manifest |
| L4Re core | `L4Re/l4re-core`, commit `e30157ea008d8dc91813a97d7d62d273c74ff1b7` | Native framework components and SPDX package manifest |
| L4Re NVMe server | `kernkonzept/nvme-driver`, commit `4019a0a9333eb8de397176c3669ebee5468a6f2f` | README, package SPDX and component dependency manifest |
| L4Re USB | `l4re/usb`, commit `732af3142dae17f548bd67a484b181da27fa2c4e` | README and package SPDX |
| L4Re Ixl | `l4re/ixl`, commit `02895b209f7d68963557589712d5dddad688cd8b` | README and BSD-style license |
| NOVA | `udosteinberg/NOVA`, commit `ec4a8794da5ea6057441bd7c84781ea542f37395` | README and license file |
| HelenOS | `HelenOS/helenos`, commit `776168b19bf9e89b6b6162ca77e9ac593964142f` | Repository activity and published architecture |
| Redox | `redox-os/redox`, commit `151d2ea630d4754d632eb8557a246dd90453b6de` | Build repository README and project documentation |

## 3. Candidate comparison

| Candidate | Native x86-64 PC path | Authority / isolation model | Existing native OS services | DMA / IOMMU position | Desktop feasibility | Current HIOS assessment |
|---|---|---|---|---|---|---|
| **L4Re / Fiasco** | x86-64 supported; generic x86 PC platform uses ACPI; UEFI image path documented | IPC/capabilities and resource delegation; Io server grants PCI/MMIO/IRQ resources; DMA spaces / IOMMU facilities | Moe, Ned, Sigma0, Io, VFS, libc/pthreads, NVMe server, network and graphics-related components; not a finished laptop desktop | Explicit IOMMU and DMA-space mechanisms. The certified SSK has stronger evaluated configuration requirements; exact upstream framework settings still need validation | Best near-term framework starting point, but xHCI/AX200/GPU and full desktop remain gaps | **Priority 1 for prototype comparison** |
| **seL4 standalone** | x86-64 PC99 platform and X64 verified configuration; startup and target boot still separate | Capability-based kernel objects and explicit authority | Small kernel foundation; HIOS would need to design/build most OS services | KernelIOMMU code exists; current verified configurations exclude IOMMU device translation | Strong kernel-security research foundation; substantial OS construction required | **Priority 2; strongest formal-assurance candidate** |
| **seL4 + Microkit 2.4** | x86-64 Microkit target; documented x86 boot uses Multiboot2 loader | Protection domains, protected procedure calls, notifications, static initial resource assignment | Small static-system framework and SDK, not a general laptop desktop service suite | IOMMU support exists in release history; proof scope remains separate and MCS config has its own proof status | Useful for constrained static service prototypes; less natural for a dynamic daily-use desktop | **Do not treat as a complete OS base** |
| **NOVA / NRE** | x86-64, ACPI and multicore focus | Capability-based microhypervisor, user-mode multi-server services | NRE is an associated native environment, still described as work-in-progress | VT-d support is a project feature, but target-specific configuration and validation required | Lower confidence; missing service/device coverage and experimental status | **Priority 4** |
| **Redox OS** | x86-64 and real-hardware ambitions | Rust microkernel, user-space services/drivers, scheme/resource model | Broader VFS, graphics, applications and userland than a bare kernel | Review individual driver/device support; no proof of target's complete device set | Best full-OS comparator and selected Rust/service donor research | **Priority 3 as full-system comparator** |
| **HelenOS** | Portable microkernel OS with AMD64 target | User-space services and message-passing components | Filesystem, networking, drivers and GUI components | Must establish the exact DMA/IOMMU model for Target 001 | Good architectural comparison; less mature laptop ecosystem | **Reference / secondary comparator** |
| **New HIOS kernel** | Could target exact UEFI PC | HIOS-defined capability model | None initially | HIOS must build the entire device/DMA security path | Largest engineering and assurance burden | **Keep as strategic alternative, not first prototype** |

## 4. L4Re / Fiasco — current practical lead

### 4.1 What exists

The Fiasco repository describes an L4Re microkernel and explicitly supports 64-bit x86. It is not the complete OS environment: user-level applications and the framework are in other repositories. The L4Re core package contains the initial memory manager (`sigma0`), root task (`moe`), default init (`ned`), libc/libstdc++ and kernel bindings, among other components.

The documented x86 platform path uses ACPI and a generic PC configuration rather than requiring a bespoke board-support package for every laptop. L4Re documentation also describes generating an x86-64 UEFI image (for example, `make efiimage E=hello`, producing `bootx64.efi`) that can be started directly from UEFI or through GRUB. This is a concrete native boot path worth testing in an emulator first.

The Io server discovers platform/PCI resources and mediates access to I/O memory, ports and interrupts through client resource interfaces. This is a relevant foundation for a HIOS-owned device manager, provided HIOS defines the exact authority policy and does not blindly inherit broad default mappings.

The public L4Re documentation describes file-system/VFS facilities, native resource managers, network drivers, NVMe and AHCI support, and graphics components. This is more operating-system infrastructure than seL4 alone supplies. It still does not amount to a supported daily-driver desktop for Target 001.

### 4.2 Certified Secure Separation Kernel: important, exact scope only

L4Re Secure Separation Kernel CC 1.0.2 received EUCC High / EAL4+ certification. The published evaluation includes AVA_VAN.3 and ALC_FLR.3. The report describes 4,500+ automated developer tests and 288 security-critical tests reviewed by the evaluation team.

Its Security Target lists Intel x86-64 processors from Broadwell through Meteor Lake, requires VT-x with EPT and an Intel IOMMU, and describes IOMMU-based DMA protection. Target 001's i7-8665U is in the stated CPU-generation range, and the Linux inventory reports VT-x/EPT and VT-d initialization. This makes the evaluation technically relevant to HIOS's target, but does not validate this exact HP platform.

**The certificate does not cover HIOS or the laptop hardware.** The evaluation is for the precise SSK 1.0.2 target-of-evaluation, configuration and assumptions. The hardware, firmware, bootloader, peripheral drivers and HIOS services are not thereby certified. The certification report also says it does not assess cryptographic algorithm strength or cryptographic mechanisms.

### 4.3 Two critical limitations for this laptop

**PCI ownership and reconfiguration.** The certified security model states that a PCI device with exclusive access can be reassigned to another compartment only by rebooting the TOE with an alternative configuration. Do not design HIOS around freely moving a PCI controller between driver compartments at runtime if relying on this model. Dynamic USB device connection behind an already-owned xHCI controller is a separate question.

**Strong side-channel separation.** The Security Target's strongest separation assumptions include CPU cores on different sockets that do not share L1/L2 caches and other microarchitectural structures. Target 001 is a single-socket laptop. This does not invalidate all capability separation or all L4Re uses, but it means the certified strong-separation claim must not be carried over unqualified to isolation between HIOS workloads on this CPU.

The Security Target also requires appropriate PCI isolation: ACS must be enabled/configured when available, or devices assigned to strongly separated compartments must not share a PCI root port. The Linux IOMMU-group report is a starting clue, not proof that the exact required topology is enforced by HIOS.

### 4.4 Certification and support are not the same as the public framework

The public L4Re framework components controlled by Kernkonzept moved from GPLv2 to MIT terms starting 15 September 2025; third-party components and dependencies retain their own licenses. Current Fiasco and L4Re core SPDX manifests declare MIT at package level, but package-level `FilesAnalyzed: false` is not a file-by-file audit. Earlier releases and third-party parts need their own terms.

The SSK's security-update/advisory service is available through a purchased security-support option during the certificate lifetime; public free access to all certified maintenance material is not established. Do not assume the open framework's current `main` is byte-for-byte the certified TOE or receives the same evaluated maintenance process.

**Practical conclusion:** evaluate open L4Re/Fiasco as an integration framework, and use the certified SSK only as a design/evaluation reference unless the project separately establishes access, support, exact configuration and licensing. Do not claim certified strong separation for the HIOS laptop.

## 5. seL4 — best proof story, but assurance boundary is narrower than the product goal

### 5.1 Kernel proof facts

The official seL4 X64 verified configuration establishes C-level functional correctness without the fast path and lists PC99 as the platform. Current verified-configuration documentation states that the proof does not account for IOMMU/SMMU device address translation or kernel startup at boot. The configuration must not be described as proving the HP laptop, the HIOS boot chain, PCI enumeration, drivers, SMP, desktop services or the complete system.

The x86 configuration page exposes a `KernelIOMMU` option for VT-d, but this is implementation/configuration support, not proof coverage. The target's IOMMU must be independently initialized and tested.

The documented x86 microarchitecture choices include generic and several named generations through Skylake; Whiskey Lake is not named. Use generic configuration as the initial candidate and verify exact CPU feature assumptions. Do not simply label Whiskey Lake as Skylake.

### 5.2 SMP and desktop workload

Target 001 is a 4-core / 8-thread laptop. The current seL4 caveats distinguish the verified X64 configuration from SMP support: SMP functionality exists, but SMP is not included in the same formal proof. MCS with SMP on Intel is an experimental/unverified configuration. This matters for a general-purpose desktop that needs multicore performance and IOMMU-backed devices.

The proof of one configuration is still meaningful and valuable. It just should not be presented as a proof of a production HIOS configuration that enables features excluded from that proof.

### 5.3 Microkit 2.4 is a distinct decision

Microkit is a system-construction SDK for static architectures in which protection domains and system resources are assigned up front. It is designed for embedded, IoT and cyber-physical systems. Current Microkit 2.4.0 uses seL4 17.0.0 and makes the MCS kernel configuration mandatory.

The Microkit 2.4.0 release contains security-relevant authority changes: reply capabilities no longer grant reply permission; protection domains no longer inherit the parent's fault endpoint. This is useful for HIOS design, but also means the release is breaking and needs careful upgrade testing.

The current Microkit manual says the SDK uses the MCS configuration. The MCS C implementation's formal verification remains in progress; available project updates describe work on non-x86 platforms rather than a completed x86 proof. Thus, Microkit does not make a desktop configuration with MCS, SMP and IOMMU formally verified simply because seL4 has a verified X64 configuration.

**Practical conclusion:** do not bundle the label “seL4/Microkit verified” into one claim. Compare (a) standalone seL4 with an HIOS-owned startup/runtime/service architecture, and (b) Microkit as a static protection-domain SDK. Microkit may accelerate a fixed embedded control subsystem, but its static system model and MCS proof status make it a weaker default for a dynamic laptop desktop.

### 5.4 17.0.0 release findings that affect HIOS tests

seL4 17.0.0 includes an x86_64 kernel-entry RFLAGS hardening fix and a VT-d IOMMU unmap/cache-invalidation fix. The release material says the old IOMMU behaviour could leave DMA access to an unmapped/reallocated region; the `KernelIOMMU` path remains unverified. Treat these as required regression-test cases in any HIOS adaptation, not as evidence that HIOS has resolved the problems.

## 6. NOVA and NRE

NOVA is a capability-based microhypervisor with support for scheduling, communication, spatial/temporal separation and a user-mode multi-server environment. The project explicitly says its code is experimental and not feature-complete. Its architecture emphasizes microkernel and hypervisor functionality. It can host native services; HIOS need not use guest VMs, but the maturity and scope of the native ecosystem remain a risk.

The NRE environment is described as a work-in-progress. The current material has notable gaps for a general desktop: limited storage, incomplete networking and no broad native device ecosystem. NOVA remains a worthwhile capability-model comparator, but not the first practical path for Target 001.

Its repository license file is GPLv2-oriented; inspect the exact kernel and every library/component before any reuse. Do not treat repository-level license metadata or the ability to call an API as blanket proof of all dependencies' terms.

## 7. Redox OS and HelenOS

### Redox

Redox is a Rust-based microkernel operating system with a broader full-system scope: kernel, user-space services, filesystem, display server and applications. The project publishes an MIT license for the main repository and describes real-hardware support as a development target. It is a valuable comparator for HIOS's native service model, resource namespaces, Rust component design and desktop development.

The exact Target 001 device matrix remains unproven. In particular, do not infer AX200, Intel UHD 620, Cannon Point-LP xHCI, SOF audio, Thunderbolt or LTE support from general x86-64 capability. Study its driver sources and current hardware-compatibility report individually.

### HelenOS

HelenOS is a portable microkernel-based multi-server OS written from scratch. Its architecture is relevant because filesystems, network services, drivers and GUI functions are separate components, with an emphasis on clean interfaces rather than compatibility with another OS. It offers useful source and service-architecture lessons. Check the current AMD64 maturity, exact build path, actual driver list and file-level licenses before making it a code donor or target boot candidate.

**Practical conclusion:** use Redox and HelenOS as complete-system comparators; they may reveal service and desktop components HIOS should independently design or selectively port. Neither is currently proven to support the complete HP device set.

## 8. Custom kernel path

A custom kernel gives HIOS maximum control over object semantics, scheduling, IPC, ABI and security policy. It also creates a second, independent research-and-implementation project before HIOS can reach its actual goal.

A credible custom kernel would need, at minimum: UEFI handoff and early CPU setup; physical/virtual memory; SMP startup; scheduler; exception and interrupt handling; capability/object model; endpoint IPC; memory sharing and revocation; ACPI; PCI; VT-d/IOMMU; interrupt remapping; timer/power management; reliable debug/recovery; and threat-tested driver/service boundaries.

This path may become justified if all existing candidates violate an essential HIOS requirement. At present, there is no evidence that a new kernel would provide better security or a faster path to a usable desktop than adapting an existing kernel/framework. Keep it as a strategic alternative, not the first bring-up path.

## 9. Current candidate ordering — a research priority, not a kernel decision

| Rank for next prototype | Candidate | Why it is worth testing first | Main disqualifier / risk to resolve |
|---:|---|---|---|
| 1 | **L4Re/Fiasco public framework** | Native x86-64 framework; UEFI path; Io, user-space services, DMA spaces and NVMe service; MIT package baseline for current Kernkonzept-controlled components | Exact SSK strong-separation constraints, PCI reassignment, one-socket side-channel assumptions, xHCI/AX200 gaps, and exact proof/security-support boundaries |
| 2 | **Standalone seL4** | Most compelling formal verification work for kernel core and capability model | HIOS must build much of the OS; IOMMU, startup and target SMP remain outside the relevant proof configuration |
| 3 | **Redox / HelenOS** | End-to-end service and desktop architecture comparison; potential selective code donors | Exact Target 001 driver readiness, maturity and per-file integration cost |
| 4 | **NOVA / NRE** | Capability-based native multi-server design | Experimental/incomplete services and hypervisor-centered design |
| Strategic | **New HIOS kernel** | Complete control if necessary | Largest TCB and validation burden; no demonstrated advantage yet |

The ordering reflects time-to-first-native-service and existing framework coverage, not a security ranking. If the user's primary weighting is formal kernel proof above time-to-desktop, the relative ordering of L4Re and seL4 changes; the IOMMU and SMP caveats still remain.

## 10. Prototype comparison gate — same workload for every candidate

Do not build a different toy for every kernel. Use the same acceptance sequence and record exact tags, toolchains, configs and test outputs.

### Gate A — reproducible boot
- Build from pinned source and toolchain without installing packages on the owner's Kali system.
- Build an emulator image; keep emulation strictly as a development/test environment.
- Produce a UEFI bootable image and confirm kernel entry, memory map and exit from firmware boot services.
- Provide serial or structured debug output and a recoverable image.
- Record boot protocol, firmware assumptions, page-table state and CPU features.

### Gate B — platform discovery
- Enumerate ACPI tables (MADT, FADT, MCFG, DMAR as applicable), CPU topology, APIC/x2APIC, timer and PCI.
- Confirm four physical cores/eight logical threads without treating SMT siblings as independent strong-security domains.
- Identify PCI BARs and interrupt resources without enabling DMA bus mastering prematurely.
- Compare discovered groups / requester IDs with the Linux-observed target inventory.

### Gate C — device authority and DMA
- Establish the IOMMU before enabling a DMA-capable device.
- Demonstrate restrictive per-device or per-group domains, interrupt remapping, and containment of unmapped DMA.
- Verify invalidation before memory reuse, reset with pending DMA, driver crash/restart and device reassignment.
- Explicitly test xHCI plus its shared-SRAM function as one group unless the target proves a safe narrower boundary.
- Record which paths are verified, unverified, or not implemented.

### Gate D — first native services
- Start an init/service manager and two isolated service processes.
- Demonstrate capability delegation/revocation and IPC failure containment.
- Bring up a framebuffer via UEFI GOP and a software-rendered console.
- Bring up NVMe Identify and a safe test I/O path only after DMA isolation; do not touch the owner's active system disk.
- Bring up basic USB HID only after xHCI DMA and descriptor parsing are isolated.
- Test service crash/restart and confirm device DMA is quiesced before recovery.

### Gate E — desktop cost estimate
- Map VFS, networking, audio, graphics/input, package/runtime and power management.
- Count imported components and their dependencies; do not count code lines alone.
- Estimate time-to-daily-driver and security-review cost separately.

**Pass condition:** one candidate must win on the same measured workload and the same threat assumptions. A kernel build that boots but has no safe DMA containment does not pass the device gate. A verified kernel configuration that excludes required runtime features does not pass the product gate.

## 11. Required open questions

- Does L4Re's generic x86-64 UEFI image boot reliably on this exact HP BIOS without changing NVRAM or Secure Boot settings?
- Which L4Re public components are technically and legally reusable under the current MIT / per-package model?
- What is the exact gap between the open L4Re framework and the certified SSK 1.0.2 TOE? What are the commercial support, updates and distribution terms?
- Can HIOS use L4Re user-space NVMe or Io concepts while defining independent HIOS IPC contracts and avoiding Virtio as a product-level virtual-machine architecture?
- How does the exact Target 001 PCIe hierarchy expose ACS and requester IDs? Is shared-SRAM/xHCI a hard boundary?
- What level of side-channel isolation does HIOS actually require between local applications, and what can a single-socket CPU provide?
- Can seL4 SMP and IOMMU paths meet HIOS requirements if they remain outside the current proof scope? What mitigations and independent validation are possible?
- What are the actual CPU flags required by Microkit x86-64, and which are exposed by the target firmware/CPU?
- What is the cost of adapting existing services versus writing HIOS-native ones?
- Which full OS (Redox/HelenOS) supplies a stable minimal desktop/input path for the target, and which devices are actually tested on real hardware?

## 12. Primary sources

### seL4 / Microkit
- seL4 17.0.0 release notes: https://docs.sel4.systems/releases/sel4/17.0.0.html
- Microkit 2.4.0 release notes: https://docs.sel4.systems/releases/microkit/2.4.0.html
- Microkit 2.3.0 release notes (x86_64 IOMMU introduction): https://docs.sel4.systems/releases/microkit/2.3.0.html
- Verified configurations: https://docs.sel4.systems/projects/sel4/verified-configurations.html
- seL4 x86 configurations: https://docs.sel4.systems/projects/sel4/configurations.html
- seL4 kernel caveats: https://github.com/seL4/seL4/blob/master/CAVEATS.md
- Microkit user manual: https://docs.sel4.systems/projects/microkit/manual.html

### L4Re / Fiasco
- Fiasco source: https://github.com/L4Re/fiasco
- L4Re core framework source: https://github.com/L4Re/l4re-core
- Fiasco SPDX manifest: https://github.com/L4Re/fiasco/blob/main/LICENSE.spdx
- L4Re core SPDX manifest: https://github.com/L4Re/l4re-core/blob/main/LICENSE.spdx
- L4Re detailed introduction: https://www.l4re.org/detailed_introduction/index.html
- L4Re IO server: https://www.l4re.org/doc/io.html
- L4Re board support: https://l4re.org/bsp/
- L4Re NVMe server: https://github.com/kernkonzept/nvme-driver
- L4Re USB driver: https://github.com/l4re/usb
- L4Re Ixl userspace NIC drivers: https://github.com/l4re/ixl
- L4Re Secure Separation Kernel EUCC certificate / public evaluation material: https://www.commoncriteriaportal.org/nfs/ccpfiles/files/epfiles/EUCC-3087-2026-04-0003.pdf
- L4Re Secure Separation Kernel Security Target: https://www.commoncriteriaportal.org/nfs/ccpfiles/files/epfiles/EUCC-3087-2026-04-0003_ST.pdf
- L4Re security support option: https://www.kernkonzept.com/security/

### Other candidates
- NOVA: https://github.com/udosteinberg/NOVA
- HelenOS: https://github.com/HelenOS/helenos
- Redox OS: https://github.com/redox-os/redox
- Redox book: https://doc.redox-os.org/book/
- ReactOS architecture: https://reactos.org/architecture/

---

**Conclusion:** advance L4Re/Fiasco and standalone seL4 to a matched, evidence-driven boot/service prototype. Do not accept an ADR or import code yet. Keep Microkit as a separate static-system tool evaluation, Redox/HelenOS as full-system comparators, and NOVA/custom-kernel as lower-priority alternatives.

## 13. Owner decision superseding the preliminary ranking — 2026-12-20

The project owner has accepted **standalone upstream seL4 as the HIOS kernel foundation** in [ADR-0001](../../adr/0001-kernel-foundation.md). This decision supersedes the earlier L4Re-first practical-prototype ranking in this report.

The active task is no longer to choose between L4Re and seL4. It is to qualify the selected seL4 release/configuration for HIOS and Target 001. L4Re/Fiasco remains a conditional fallback/reference only if evidence demonstrates a blocking requirement that seL4 cannot meet at acceptable residual risk.

The strongest outstanding concerns are:
- the documented X64 proof is narrowly scoped and does not cover the entire HIOS boot/runtime;
- release-17.0.0 X64 verified configuration is single-core; SMP is supported but unverified and has an explicit information-flow caveat;
- IOMMU translation and kernel startup remain outside the verified configuration set;
- the seL4 release-specific device caveats make the initial task responsible for granting DMA-capable device authority only to sufficiently trusted drivers where IOMMU restrictions are not established;
- the release-17.0.0 X64 config sets `KernelFastpath=ON`, while the release caveats describe X64 proof as having no fast path; the exact proof/configuration relationship needs source-level reconciliation.

See [SEL4-QUALIFICATION-PLAN.md](../SEL4-QUALIFICATION-PLAN.md). This report remains useful as historical research, not as the active kernel recommendation.


---

## 12. Owner decision and release-specific qualification update (2026-12-20)

This report is historical pre-decision research. Its L4Re-first ordering and equal-candidate comparison are superseded. The owner accepted **standalone upstream seL4** as the HIOS kernel in [ADR-0001](../../adr/0001-kernel-foundation.md). L4Re/Fiasco is now a conditional fallback/reference only, not an equal primary candidate.

The exact seL4 17.0.0 source/proof manifest pins are recorded in [SEL4-17.0.0-SOURCE-LOCK.md](../SEL4-17.0.0-SOURCE-LOCK.md). That source lock identifies code; it does not authenticate release signatures, prove the local build or validate Target 001.

The pinned release sources add important limits that must be treated as active qualification gates:

1. **X64 proof scope:** C-level functional correctness only. It does not establish the high-level integrity, confidentiality or intransitive non-interference properties available on some other seL4 architectures/configurations.
2. **Fastpath discrepancy:** `configs/X64_verified.cmake` sets `KernelFastpath=ON`, while release 17.0.0 CAVEATS and the proof documentation say the X64 fast path is not verified. The actual generated configuration, preprocessed kernel, compile definitions, binary reachability and exact `l4v` sessions must be reconciled before any proof-alignment claim.
3. **SMP:** supported but not formally verified; the proof-oriented X64 config is single-core. CAVEATS also warns that SMP is not expected to satisfy strong intransitive non-interference for information flow.
4. **VT-d/IOMMU:** x86 `KernelIOMMU` remains unverified and IOMMU address translation is outside the verified X64 proof. Release 17.0.0 lists only Intel Q35 Express and Intel 5500 as tested VT-d chipsets. Other chipsets may disable IOMMU, hang during bootstrap or behave incorrectly.
5. **Interrupt remapping:** release 17.0.0 does not provide VT-d IOMMU interrupt remapping for MSI/MSI-X. Target 001's Linux logs showing interrupt remapping do not demonstrate that seL4 configures or preserves it. Do not enable bus mastering or assign DMA devices to untrusted drivers until a separate protected DMA and interrupt-isolation solution is demonstrated. A trusted-driver exception is a separate owner-approved TCB/residual-risk decision.
6. **Target 001:** the sanitized profile reports Intel Cannon Point-LP PCH/HP 8637 platform identifiers. This is not one of the two chipsets listed in seL4 17.0.0's VT-d test matrix. The target is therefore not qualified for that release's VT-d path.

The primary source is the pinned [seL4 17.0.0 CAVEATS.md](https://github.com/seL4/seL4/blob/17.0.0/CAVEATS.md), together with [X64_verified.cmake](https://github.com/seL4/seL4/blob/17.0.0/configs/X64_verified.cmake), the matching [l4v proof revision](https://github.com/seL4/l4v/tree/12c300e75bb0ca0c82f76496fafacd7e614c0aba), and [seL4 release notes](https://docs.sel4.systems/releases/sel4/17.0.0.html).

This update does **not** revoke the accepted kernel-family decision. It narrows what HIOS may claim and requires separate evidence for SMP, the fast path, DMA and interrupts. Any reconsideration of the kernel choice must be grounded in a concrete mandatory HIOS requirement that cannot be met within acceptable residual risk and must go through a new owner-approved ADR.
