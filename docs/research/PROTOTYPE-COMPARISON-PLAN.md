# Native prototype comparison plan — L4Re/Fiasco vs seL4

Status: **HISTORICAL COMPARISON PLAN — SUPERSEDED FOR KERNEL SELECTION**. ADR-0001 accepted standalone seL4 on 2026-12-20. Retained as fallback/reference evidence only; authorizes no code import, package installation, host change, firmware operation or physical boot.

## 1. Objective

Compare two practical candidates on the same milestones without turning HIOS into either donor OS:

- **Candidate L:** public L4Re/Fiasco framework, with HIOS-owned test services.
- **Candidate S:** standalone seL4 kernel, with a minimal HIOS-owned initial task and service pair.
- **Optional comparator M:** Microkit 2.4.0 as a separate static MCS system-construction SDK. It is not equivalent to standalone seL4 and is not a desktop-base decision.

The target architecture remains native bare metal. QEMU is used only as a disposable development test environment.

## 2. Known facts that affect the test

### Target 001
- HP EliteBook x360 1030 G4.
- Intel Core i7-8665U, Whiskey Lake, 4 cores / 8 threads, 15 GiB OS-visible RAM.
- UEFI boot; Secure Boot was disabled at the inventory collection time.
- Linux observed VT-d / DMAR initialization, translated default DMA domains, queued invalidation and interrupt remapping.
- The current hardware profile does **not** record all CPU feature flags required by Microkit x86_64 generic (PAT, XSAVE, FPU, SSE, 1 GiB pages, FSGSBASE). They remain unknown until a fresh inventory.

### L4Re/Fiasco
- Official x86 platform documentation says x86 uses ACPI and a single generic platform configuration intended to run on x86 systems.
- L4Re documents a direct UEFI image target: for x86-64, the command is: make efiimage E=hello. It produces bootx64.efi.
- The public framework has an Io platform/resource manager, native user-level services and an NVMe server.
- The L4Re NVMe server presents a Virtio-block interface to its clients. This is a service protocol, not a requirement for HIOS to use virtual machines; HIOS can write an adapter to its own block IPC.
- The USB package currently documents OHCI and HID keyboard/pointing devices, not a ready target xHCI driver. Ixl does not list the target AX200.
- The public L4Re source manifest currently lists component projects without explicit per-project revision pins. A reproducible run therefore requires a generated lock record containing each resolved Git commit.

### seL4
- Official PC99 x86-64 documentation describes a Multiboot-compatible image and a GRUB2 boot route.
- The documented X64 verified configuration is not a proof of the full HIOS system, bootloader, IOMMU configuration, startup or target SMP.
- Current verified-configurations documentation excludes device address translation through IOMMU.
- Microkit 2.4.0 uses the seL4 MCS configuration and a static, predeclared domain/channel architecture; its MCS kernel-code proof is not complete.
- Microkit x86_64 generic supports up to 16 CPU cores, but its normal build is uni-core; an SMP-prefixed configuration is separate. The target has 4 cores, subject to CPUID/runtime confirmation.
- Microkit x86_64 generic requires CPU flags PAT, XSAVE, FPU, SSE, PDPE1GB and FSGSBASE. The target inventory has not yet confirmed these exact flags.
- For QEMU, the Microkit manual uses the 32-bit ELF variant of its kernel even though the platform is x86-64. A bootloader/Multiboot2 path must be part of the test, not overlooked.

## 3. Pre-build inventory gate

Run only after the owner chooses to collect the development environment report. The collector:
- does not install packages;
- does not run a compiler or build;
- does not touch disks, EFI variables, firmware, TPM or boot settings;
- records tool availability and versions, CPU flags relevant to the x86 generic build, RAM and free space on the HIOS checkout filesystem;
- does not record hostname, username, serials, UUIDs, MAC/IP addresses or full filesystem paths;
- writes a local, Git-ignored report with mode 0600.

Command from the HIOS checkout root:

~~~bash
bash tools/collect-dev-environment.sh
~~~

Expected local output: inventory/dev-environment-report.md. Inspect it before sharing; it is intentionally ignored by Git.

**Stop here if** the free space is insufficient for two source trees/build trees, if the required toolchain is missing, or if the CPU flags needed by the chosen seL4/Microkit config are absent. Do not install anything automatically.

## 4. Reproducible source pinning

### Candidate L — L4Re/Fiasco

Official build guide:
- Ham initializes a workspace from the L4Re manifest.
- Ham synchronizes framework components, including Fiasco.
- L4Re and Fiasco use separate build directories.
- The x86-64 toolchain is configured for amd64/x86_64; GNU Make is used for both.
- The upstream guide's hello-cfg scenario can be built/launched under QEMU.

**Reproducibility rule:** pin the L4Re manifest repository commit before synchronization, then record the exact Git SHA for every checked-out component after sync. The current default manifest does not pin the per-component revisions; a branch name alone is not a reproducible source identity. Store the full source lock under the test results and do not run a later sync into the same worktree.

Minimal sequence (documentation only; do not run before inventory/recovery gates):

~~~bash
mkdir -p "$HOME/hios-candidate-l"
cd "$HOME/hios-candidate-l"

# Initialize from a reviewed, pinned L4Re manifest revision.
ham init -u https://github.com/L4Re/manifest.git -r 5ff21e46799a4f333fb5ebc5a44d89c76474101b
ham sync

# From the HIOS checkout, capture every checked-out repository SHA:
# bash tools/record-source-lock.sh "$HOME/hios-candidate-l"
# The local lock file is created at the workspace root and has mode 0600.

# Build L4Re and Fiasco in separate out-of-tree directories.
# Exact make variables and parallelism are filled after the tool inventory.
~~~

The official build guide uses:
- L4Re build-directory initialization: make B=<l4re-build-dir>.
- Fiasco build-directory initialization: make B=<fiasco-build-dir>.
- Build both separately from their build directories.
- QEMU hello scenario: make E=hello-cfg qemu MODULE_SEARCH_PATH=<fiasco-build-dir>:<l4re-source>/conf/examples.
- UEFI image: make efiimage E=hello, producing images/bootx64.efi.

Do not run ham sync again after the lock record is captured unless a new candidate run and new lock are deliberately created.

### Candidate S — seL4 / sel4test

Use sel4test only as the upstream kernel/platform test harness, not as the HIOS OS or a compatibility architecture.

The current sel4test manifest includes explicit commit hashes for its projects. Pin the manifest itself to an immutable commit as well. The current manifest HEAD observed for this survey is 8c934ddad2183634c3c2284c436c42dbb98f7bad; verify it again before a future build.

The official PC99 page documents the x86_64 build and QEMU simulation flow:

~~~bash
repo init -u https://github.com/seL4/sel4test-manifest.git -b 8c934ddad2183634c3c2284c436c42dbb98f7bad
repo sync
mkdir -p build
cd build
../init-build.sh -DPLATFORM=x86_64 -DSIMULATION=1
ninja
./simulate
~~~

This is a documented upstream test flow, not yet validated on the owner's machine. Record the manifest commit and all resolved project SHAs. Use only the official generic x86_64 configuration at first; do not silently enable IOMMU or SMP and then claim the X64 proof applies.

### Optional Candidate M — Microkit

Evaluate Microkit separately after the standalone seL4 baseline:
- use the signed official Microkit 2.4.0 Linux x86-64 SDK;
- verify the SDK signature before use;
- inspect x86_64_generic and smp-x86_64_generic as distinct configurations;
- record exact CPU flags and the MCS proof status;
- use its examples only to test a fixed static service graph.

Do not combine results from standalone seL4 X64 and Microkit MCS into a single "verified seL4" claim.

## 5. Equal test gates

| Gate | Required evidence | Pass condition | Explicit non-claim |
|---|---|---|---|
| 0. Build reproducibility | Exact source lock, toolchain versions, build commands, clean build logs | A clean checkout can reproduce the build with the same pinned inputs | Does not prove target boot or security |
| 1. Emulator boot | Serial log, CPU config, firmware/loader chain, boot return code | Reaches kernel and first user task repeatedly under QEMU TCG | Does not prove physical HP compatibility |
| 2. UEFI path | OVMF boot log and loader/Multiboot module configuration | Each candidate has a documented UEFI boot path; bootloader assumptions are explicit | Different loader TCBs must not be hidden |
| 3. Platform discovery | Memory map, ACPI tables, MADT/APIC, timers, CPU topology, PCI inventory | Read-only discovery is bounded and produces a deterministic hardware report | No bus mastering, driver init or physical DMA yet |
| 4. Service isolation | Two user-mode services, distinct address spaces, IPC trace and authority tests | A service cannot access objects/capabilities not delegated to it | Process separation alone is not proof of driver safety |
| 5. IPC/lifecycle | Typed request/reply, async notification, cancellation, queue limits, stale-handle test | Malformed requests are rejected; service restart invalidates old handles | A timeout does not imply underlying device I/O was cancelled |
| 6. IOMMU in emulator | Emulated Intel IOMMU configuration, domain mapping, invalidation, fault log | Unmapped DMA is contained and memory is not reused before invalidation completion | QEMU IOMMU behavior is not physical VT-d qualification |
| 7. GOP/software display | UEFI framebuffer metadata and software-rendered test surface | Pixels display without i915/DRM and with bounded surface mapping | No GPU acceleration claim |
| 8. Read-only storage prototype | NVMe Identify and/or disposable virtual block device | Metadata/read-only requests work after DMA gate | Never access or write the owner's active Kali system disk |
| 9. Physical qualification | Owner-approved recovery path, one safe physical boot, read-only platform discovery | The candidate reaches the same early platform gates without changing host storage | No general hardware support claim beyond tested functions |

## 6. Comparison metrics

Capture the same values for each candidate:
- source and toolchain reproducibility;
- build time and peak disk use;
- kernel + initial task + loader binary sizes;
- boot time to first service (same QEMU CPU/memory settings);
- kernel and initial service memory overhead;
- number of privileged components in the tested boot;
- number of services required to reach a block interface;
- IPC round-trip latency and throughput for small messages;
- shared-memory throughput and revoke latency;
- fault containment and stale-capability behavior;
- SMP mode and exact CPU cores used;
- which security-critical features are within formal proof/certification scope versus merely implemented;
- driver framework readiness and target-specific gaps.

Do not rank candidates by raw line count or boot time alone.

## 7. Safety rules

- All first builds and tests are in a separate workspace and use QEMU TCG.
- Do not use KVM as a required part of the test; hardware virtualization is not HIOS's product architecture.
- Do not attach the internal SK hynix BC511 system disk to a test guest or issue raw NVMe commands to it.
- Do not write images to USB or internal storage.
- Do not install packages or change the Kali host.
- Do not enroll Secure Boot keys, alter EFI variables, clear/provision TPM, flash firmware, or change BIOS settings.
- Do not enable physical device bus mastering until the IOMMU/device-group gate has passed.
- Physical HP boot is a separate owner-approved gate after a tested recovery path exists.
- Keep raw logs and local source locks out of public commits if they expose private paths or system details; publish only sanitized results.

## 8. Candidate-specific expected outcomes

### L4Re/Fiasco
Expected to reach a native service graph and a UEFI boot image with less HIOS-owned low-level startup work. The main risks are coupling to L4Re-specific capability/IPC/device abstractions, the per-project source-lock problem, target xHCI/Wi-Fi gaps, and the difference between the public framework and the certified SSK.

### Standalone seL4
Expected to provide a smaller low-level kernel and a stronger kernel verification story for the exact X64 proof configuration, but HIOS must create most of the initial runtime/services and its own boot chain. The required platform configuration for a usable SMP/IOMMU device system is not covered by the same proof claims.

### Microkit 2.4
Expected to shorten the setup of a fixed static service graph. It is not expected to be the main desktop runtime because its model fixes protection domains and channels at initialization and uses MCS. Its proof and SMP status must be tracked independently.

## 9. Decision threshold

A kernel/framework may be proposed for selection only after:
1. at least one reproducible emulator boot;
2. two isolated services with capability delegation/revocation;
3. read-only ACPI/PCI/DMAR discovery;
4. demonstrated IOMMU policy in emulator, with exact limitations stated;
5. a real UEFI boot path documented;
6. complete source lock and license provenance;
7. a counterargument section showing why the other candidate is not better for the same workload.

No test result from this plan alone automatically accepts an ADR. The project owner approves ADR-0001 after reviewing the evidence.

## 10. Official references

- L4Re GNU Make build guide: https://www.l4re.org/getting_started/make.html
- L4Re x86 BSP / ACPI support: https://l4re.org/bsp/
- L4Re UEFI image build: https://l4re.org/use-cases/aws-ec2/index.html
- L4Re Io device/resource manager: https://www.l4re.org/doc/io.html
- L4Re native servers: https://www.l4re.org/doc/l4re_servers.html
- L4Re NVMe server: https://www.l4re.org/doc/l4re_servers_nvme_driver.html
- seL4 PC99 hardware and build path: https://docs.sel4.systems/Hardware/X64.html
- seL4 supported hardware and proof configurations: https://docs.sel4.systems/Hardware/
- Microkit 2.4.0 manual: https://docs.sel4.systems/projects/microkit/manual/2.4.0/
- Microkit 2.4.0 signed SDK downloads: https://docs.sel4.systems/projects/microkit/setting-up.html
- sel4test manifest: https://github.com/seL4/sel4test-manifest
- L4Re manifest: https://github.com/L4Re/manifest

---

**Historical recommendation (superseded):** the owner has since accepted standalone seL4 in ADR-0001. Do not follow this equal-candidate build sequence. Use [SEL4-QUALIFICATION-PLAN.md](SEL4-QUALIFICATION-PLAN.md) for current work. L4Re/Fiasco is a conditional fallback/reference only.


### Source-lock utility

After a successful L4Re sync, run the HIOS read-only lock recorder from the HIOS checkout:

~~~bash
bash tools/record-source-lock.sh "$HOME/hios-candidate-l"
~~~

It scans the workspace for Git repositories and records each relative path, sanitized origin URL, full commit SHA, branch and clean/dirty status. It does not fetch, checkout, reset, build or otherwise modify any source repository. By default it writes HIOS-source-lock.md at the workspace root with mode 0600.

The L4Re manifest itself is pinned in the example to commit 5ff21e46799a4f333fb5ebc5a44d89c76474101b. Its current default.xml does not pin every component revision. The source lock therefore captures the actual resolved component commits after sync. Preserve this lock for the run; do not re-run sync and assume it recreates the same source state.
