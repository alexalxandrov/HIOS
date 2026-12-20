# seL4 qualification plan — HIOS primary kernel

Status: **ACTIVE QUALIFICATION PLAN**. Standalone seL4 is owner-approved by ADR-0001 (ACCEPTED, 2026-12-20). This plan qualifies the exact source, configuration and platform; it does not reopen the kernel-family choice absent blocking evidence.

## Objective and decision boundary

- **Selected kernel:** standalone upstream seL4.
- **Initial baseline:** seL4 17.0.0. Pin immutable source, matching l4v proof release, sel4test manifest and all transitive revisions before any build. The official seL4Test instructions use manifest tag `refs/tags/17.0.0` for a compatible release checkout. The complete test and formal-proof source locks, including transitive commits and manifest blob IDs, are recorded in [SEL4-17.0.0-SOURCE-LOCK.md](SEL4-17.0.0-SOURCE-LOCK.md). Retrieved Git object IDs on 2026-12-20: manifest tag resolves directly to commit `655b1f2a67de058571b5f653688aa55440745192`; seL4 annotated tag `17.0.0` resolves to commit `62e345c240a15671484530b4e6e069ce266c28d7`; l4v tag `seL4-17.0.0` resolves to commit `12c300e75bb0ca0c82f76496fafacd7e614c0aba`.
- **Architecture:** x86_64 generic / documented PC99 path initially. Whiskey Lake must not be presumed equivalent to Skylake.
- **System ownership:** HIOS builds its own initial task/system manager, ABI, IPC policy, capability allocation, drivers/services, storage/network/graphics, desktop and security policy.
- **Conditional alternative:** L4Re/Fiasco is a research reference/fallback only if concrete qualification evidence blocks a mandatory HIOS requirement.
- **Frameworks:** Microkit, CAmkES, MCS and similar tools are not implicitly selected. Track their configuration/proof scope separately.
- **Source reuse:** kernel choice does not approve any driver, loader, service, library or donor code import.

## Target and toolchain facts recorded on 2026-12-20

- Target 001 is HP EliteBook x360 1030 G4, Intel Core i7-8665U (Whiskey Lake), 4 cores / 8 threads, 15 GiB OS-visible RAM. Linux observed VT-d/DMAR and interrupt remapping; this is not HIOS validation.
- Kali inventory: 8 logical CPUs, 15.4 GiB RAM, 10.4 GiB available at collection, 317.3 GiB free on the HIOS checkout filesystem (not reserved build space).
- Present: Git 2.53.0, GNU Make 4.4.1, GCC/G++ 16.2, Clang 21.1, x86_64-linux-gnu GCC/G++/ld.
- Missing: CMake, Ninja, QEMU, repo, Ham, Rust/cargo/rustup, xorriso and OVMF in checked standard locations. Do not install automatically. The architecture decision is independent of local tool availability.
- Linux reported PAT, XSAVE, FPU, SSE, PDPE1GB and FSGSBASE present; re-check exact CPUID/runtime assumptions in the chosen seL4 configuration.

## Non-Docker build-environment policy and dependencies

The HIOS repository rule prohibits Docker. Do not use Docker to build seL4 or to isolate its dependencies. QEMU remains allowed as a disposable hardware emulator; this does not make virtual machines part of HIOS.

The upstream host-dependency guide describes the native Linux build path using:
- Google `repo` to obtain the multi-repository source tree;
- CMake and Ninja for configuration/build generation;
- a C/C++ compiler and standard build utilities;
- Python 3 and the upstream `sel4-deps` requirements in a Python virtual environment;
- QEMU system emulation for the x86_64 simulation flow;
- supporting tools such as XML utilities, ncurses, protobuf compiler/runtime, device-tree compiler, xxd, curl and Git.

The upstream package examples target Ubuntu LTS, not Kali Rolling. Do not copy its `apt` commands onto Kali without a Kali-specific dependency audit and owner approval. The owner's inventory already has GCC, G++, Clang, Git, GNU Make and x86_64-linux-gnu binutils; it lacks CMake, Ninja, `repo`, QEMU and other dependencies. Do not infer a full buildable toolchain from the presence of GCC/Make alone.

Preferred sequence:
1. Identify an approved native Linux build host or native user-level toolchain location separate from the active Kali system installation.
2. Pin exact tool versions and Python dependencies; keep generated toolchain files and source worktrees under a dedicated development directory.
3. If this requires modifying the owner's Kali installation, stop and obtain explicit approval before any install or configuration change.
4. Do not use Docker or substitute a VM as a permanent HIOS development/runtime architecture.

Official dependency guidance: https://docs.sel4.systems/HostDependencies

## Gate 0 — source and build reproducibility

Use [SEL4-17.0.0-SOURCE-LOCK.md](SEL4-17.0.0-SOURCE-LOCK.md) as the authoritative inventory of the seL4Test and proof workspaces. The read-only [verify-sel4-source-lock.sh](../../tools/verify-sel4-source-lock.sh) checks manifest commits, manifest XML blob hashes, all project HEAD revisions, tracked modifications and rejects non-empty `.repo/local_manifests` overrides. It does not fetch, build or install anything.

1. Pin the seL4Test manifest at commit `655b1f2a67de058571b5f653688aa55440745192` (tag `refs/tags/17.0.0`).
2. Pin the seL4 kernel at commit `62e345c240a15671484530b4e6e069ce266c28d7` (annotated tag `17.0.0`).
3. Pin matching l4v proof sources at commit `12c300e75bb0ca0c82f76496fafacd7e614c0aba` (tag `seL4-17.0.0`). Record all project SHAs resolved by the manifest.
4. Record source provenance, licenses, toolchain versions, exact configuration, commands and sanitized logs.
5. Use a fresh, isolated workspace and QEMU TCG. Do not install missing tools without explicit owner approval. After syncing, run the read-only HIOS validator: `bash tools/verify-sel4-source-lock.sh test "$HOME/hios-lab/sel4test-17.0.0"` (or `proof` for the proof workspace). Review the validator's limits: it does not authenticate signatures, inspect ignored/untracked files, verify build outputs, or validate formal proof results.
6. Reproduce upstream x86_64 simulation build and tests; explain each skip/failure.
7. Keep raw paths and host-specific logs private; commit only reviewed sanitized evidence.

Official checkout/build reference sequence (documentation only; not yet run; exact project pins are in the source-lock file):

~~~bash
repo init -u https://github.com/seL4/sel4test-manifest.git -b refs/tags/17.0.0
repo sync
mkdir build-x86_64
cd build-x86_64
../init-build.sh -DPLATFORM=x86_64 -DSIMULATION=TRUE
ninja
./simulate
~~~

Before syncing, verify each tag and immutable SHA, record all project SHAs after sync, and verify release signatures against a trusted upstream key. GitHub currently reports the annotated release tags as signature verification `unknown_key`; do not treat that display alone as signature validation. This does not authorize running the commands on Kali.

**Pass:** clean workspace reproduces the build/config from pinned inputs. This is not physical validation or proof of the whole HIOS system.

## Manual CI smoke test

A manual GitHub Actions workflow is available at [seL4 17.0.0 x86_64 qualification smoke test](../../.github/workflows/sel4-17.0.0-smoke.yml). It runs on a disposable GitHub-hosted Ubuntu 22.04 runner and does not install or change anything on the owner's Kali host.

- Trigger: GitHub Actions `workflow_dispatch` only; it does not run on every push.
- Source: seL4Test manifest tag `17.0.0`, followed by the HIOS read-only source-lock validator.
- Configuration: x86_64 PC99, single-core, QEMU simulation, with `KernelIOMMU=OFF`.
- Output: build and QEMU test log, runner tool versions, and a Python dependency freeze in the Actions run summary.
- Scope: upstream smoke test only. It does not run l4v formal proof sessions, validate the fast-path proof discrepancy, exercise SMP/VT-d/MSI remapping, build HIOS services, or qualify Target 001.

The workflow YAML and embedded shell scripts were syntax-checked locally in an isolated scratch directory. The first manual dispatch is [run #1](https://github.com/alexalxandrov/HIOS/actions/runs/50643727553), using HIOS commit `9e79628c50eb0a160e070e0bec8dc2d3dbdc42be`. Its manifest sync, source-lock validation, single-core PC99 configuration and `ninja` build steps all completed successfully. The QEMU step remained `in_progress`: the initial workflow called upstream `./simulate` directly, but that script starts interactive QEMU and requires the documented Ctrl-A/X sequence to exit after the `All is well in the universe` success marker. Run #1 is **not** a passing simulation result and must not be counted as qualification evidence; it was still reported in progress when run #2 completed.

The harness defect was fixed in [wrapper commit `28683f8`](https://github.com/alexalxandrov/HIOS/commit/28683f889ec85b4c439ca5da32d3ad7be07fcc7a) and [workflow commit `adad34e`](https://github.com/alexalxandrov/HIOS/commit/adad34e6d34e4ba9a1007c59a190008e208e7560). The new `tools/run-sel4test-qemu.py` watches for the documented success marker, sends Ctrl-A/X through a pseudo-terminal, and fails on a missing marker or non-clean exit. Four standard-library regression tests in `tests/test_run_sel4test_qemu.py` cover success, timeout/process termination, early exit without the marker, and non-zero exit after the marker; all four passed locally and in CI run #2. The updated workflow also uses a concurrency group to cancel overlapping executions of the updated workflow on subsequent dispatches; run #1 predates that setting.

**Successful CI evidence — run #2:** [GitHub Actions run #2](https://github.com/alexalxandrov/HIOS/actions/runs/50644610988), HIOS commit `2b9c56a37c29baaed03cd66a8e11798aa2363546`, completed with `conclusion: success` on 2026-12-20. The source-lock step, configuration and `ninja` build passed. The QEMU log ends with the seL4Test result `Test suite passed. 124 tests passed. 59 tests disabled.`, followed by `All is well in the universe`; the wrapper sent Ctrl-A/X and reported `PASS: seL4Test success marker observed and QEMU exited cleanly.` This is a successful upstream single-core x86_64 PC99 QEMU TCG smoke test from the pinned seL4Test 17.0.0 manifest. It is **not** a formal-proof result, HIOS system test, SMP/VT-d/MSI-remapping result, UEFI or Target 001 hardware qualification. `KernelIOMMU=OFF` for this run.

Ubuntu package versions and transitive Python dependencies are recorded by each run, not yet locked to immutable artifact hashes; this remains an initial smoke-test pipeline, not the final reproducible toolchain.

Run it from [GitHub Actions](https://github.com/alexalxandrov/HIOS/actions/workflows/sel4-17.0.0-smoke.yml) only when an actual test run is desired. A green result will mean the pinned upstream single-core simulation passed that run; it will not extend formal proof coverage.

## X64 proof-scope source audit — 2026-12-20

The exact release-matched l4v source was inspected and the findings are recorded in [SEL4-17.0.0-X64-PROOF-MAP.md](SEL4-17.0.0-X64-PROOF-MAP.md).

- The pinned X64 `CRefine` session uses `proof/crefine/X64/Refine_C.thy`. That theory explicitly says `Fastpath_C left out`; its entry/refinement lemmas assume `fp = False`; and the fastpath correspondence/refinement theorems are commented out.
- The pinned ARM `Refine_C.thy` imports `Fastpath_Equiv` and `Fastpath_C` and has an active `seL4_fastpath_refinement` theorem. This is a real architecture-specific difference.
- Binary verification is also unavailable for X64 in this exact release: `proof/tests.xml` defines `SimplExportAndRefine`, but the pinned `run_tests` exclusion list removes `SimplExportAndRefine` and `AsmRefine` for X64. The `proof/asmrefine/export/SEL4SimplExport.thy` imports `ArchSEL4SimplExport`; the pinned `proof/asmrefine/export` tree contains only ARM and RISCV64 architecture-specific exporters, no X64 one. `CRefine` therefore cannot be treated as machine-code verification.
- X64 `run_tests` excludes `Access`; the pinned tree has no X64 access-control or infoflow theory directory. Do not assign ARM-style access-control, integrity or information-flow proof claims to X64.
- The upstream `configs/X64_verified.cmake` sets `KernelVerificationBuild=ON`, `KernelMaxNumNodes=1` and `KernelFastpath=ON`. The successful generated-build audit confirmed `CONFIG_FASTPATH=1` and both fastpath syscall-entry call sites in preprocessed X64 C. A separate `KernelFastpath=OFF` build removed the macro and both call sites. Therefore the official X64 build includes code paths outside the X64 CRefine proof claim. The configuration/preprocessed-source discrepancy is now evidenced; binary-level reachability and formal fastpath verification remain open.
- The successful HIOS smoke CI #2 did **not** use `configs/X64_verified.cmake`. seL4Test's `easy-settings.cmake` defaults `VERIFICATION=OFF`; its `settings.cmake` passes that setting to the pinned `ApplyCommonReleaseVerificationSettings` helper, which sets `KernelVerificationBuild=OFF`. The workflow does not explicitly override `KernelFastpath`, whose kernel default is ON. It sets single-core and `KernelIOMMU=OFF`. This is a test configuration, not proof validation.
- Smoke run #2 did not preserve its CMakeCache or generated headers. That gap was closed by the separate [X64 proof-scope audit run #2](https://github.com/alexalxandrov/HIOS/actions/runs/50647013866), which uploaded CMakeCache, generated headers, preprocessed kernel C, kernel ELF, Ninja command lines and hashes for both the upstream and fastpath-disabled variants.

A dedicated push-triggered and manually dispatchable workflow, [X64 proof-scope configuration audit](../../.github/workflows/sel4-17.0.0-x64-proof-scope.yml), now has a successful full run: [run #2](https://github.com/alexalxandrov/HIOS/actions/runs/50647013866). It built both the exact upstream `X64_verified.cmake` and the separate `KernelFastpath=OFF` deviation. The run's artifact ID `17373768396` contains each CMakeCache, generated config header, preprocessed kernel, kernel ELF, Ninja command lines and hashes. The observed upstream config has `KernelVerificationBuild=ON`, `KernelFastpath=ON`, `KernelMaxNumNodes=1` (CMake type `INTERNAL`), `KernelIOMMU=OFF`, and `KernelX86MicroArch=nehalem`; its generated `CONFIG_FASTPATH` is 1 and both fastpath syscall-entry call sites are present. The comparison variant has the same verification/single-core/IOMMU settings, but `KernelFastpath=OFF`; the generated macro and both call sites are absent. Four collector regression tests passed in CI. The exact evidence and hashes are recorded in [SEL4-17.0.0-X64-PROOF-MAP.md](SEL4-17.0.0-X64-PROOF-MAP.md). This demonstrates config/preprocessed-source reachability, not binary verification or proof validity.

The pinned [X64 CRefine workflow](../../.github/workflows/sel4-17.0.0-x64-crefine.yml) applies `-DKernelFastpath=OFF` to match the X64 theory's `fp=False` assumption. Run [50656056490](https://github.com/alexalxandrov/HIOS/actions/runs/50656056490) generated parser grammar and passed all 26 kernel C-preprocessing stages, but Isabelle's `Word_Lib` document build failed because `lualatex` was missing; no theorem failed. Run [50658070673](https://github.com/alexalxandrov/HIOS/actions/runs/50658070673) was cancelled during component initialization by the workflow concurrency rule. Run [50658505015](https://github.com/alexalxandrov/HIOS/actions/runs/50658505015) completed Isabelle 2025-2 base HOL and saved the approximately 4.9 GB cache; parser generation passed; CSpec reached kernel preprocessing but failed when `bitfield_gen.py` imported `ply.yacc`. The log proves `ply-3.11` was installed by `sel4-deps==0.9.0` into the dedicated venv; the explicit PATH override put system Python first. Commit [bdbf286](https://github.com/alexalxandrov/HIOS/commit/bdbf286e469c4fe5a89de89367bf58830c3b5fb1) fixed this, and run [50659879975](https://github.com/alexalxandrov/HIOS/actions/runs/50659879975) confirmed `python3` resolved to the venv, `ply.yacc` 3.11 imported, parser generation passed, and Isabelle/HOL setup succeeded. CSpec then stopped at the `Word_Lib` document step because `ulem.sty` was absent; the CRefine theorem session was skipped, so this was a host TeX dependency failure, not a failed seL4 theorem. Commit [627ef65](https://github.com/alexalxandrov/HIOS/commit/627ef655aa8342d61fb7e8a37c2a00b59f67e90b) installs `texlive-plain-generic`, checks `kpsewhich ulem.sty`, and skips cache saving when the existing immutable cache was restored. Retry [50661948723](https://github.com/alexalxandrov/HIOS/actions/runs/50661948723) is in progress. No CRefine session has executed. A successful CRefine result will not prove fastpath or linked machine code.

**Gate remains open:** inspect compiler/linker output and establish machine-code reachability; execute and review the pinned X64 slowpath `CRefine` session; reconcile its generated config with the proof assumptions; and qualify hardware independently. Formal X64 binary verification is not available in this pinned l4v release: `SimplExportAndRefine`/`AsmRefine` are excluded for X64 and no X64 SydTV architecture exporter exists. A different proof/toolchain or later release with explicit X64 support would be a separate research decision. Never infer proof coverage from `KernelVerificationBuild=ON` or a filename containing `verified`.

## Gate 1 — upstream kernel and proof-scope ledger

Use the release-specific upstream sources, not only web summaries:
- `seL4/seL4` tag `17.0.0`;
- `seL4/l4v` tag `seL4-17.0.0`;
- `configs/X64_verified.cmake` and `CAVEATS.md` from that same kernel tag.

The X64 verified config targets PC99/x86_64 and sets `KernelMaxNumNodes=1`. Release-specific `CAVEATS.md` describes X64 proof as without VT-x and VT-d, with FPU, and no fast path; it describes the proof as C-level functional correctness. The proof does not cover machine code, compiler/linker, boot code, cache/TLB management, IOMMU address translation, or kernel startup. Do not claim integrity/confidentiality/non-interference proof for X64 based on the ARM/RISC-V proof properties.

**Fastpath assurance gap — do not conflate build option and proof scope:** `configs/X64_verified.cmake` in tag `17.0.0` sets `KernelFastpath=ON`. The x86 config declares `KernelFastpath` as “Enable IPC fastpath” with default ON, and the source includes the fastpath implementation. However, release `CAVEATS.md` and the verified-configurations page explicitly describe X64 proof as “no fast path”; the 17.0.0 release notes also state that the x86 fastpath is not verified on x64. Therefore the X64 proof claim must **not** be extended to the fastpath merely because the config file is named `X64_verified.cmake` or sets `KernelVerificationBuild=ON`. The build option, actual generated configuration, runtime code path and formal-proof scope are four distinct facts.

Before calling any HIOS build “proof-aligned”, capture the generated `config.h`, `kernel_all_pp.c`, compile definitions and resulting binary; establish whether the fastpath is present and reachable. Reconcile this against the exact matching `l4v` sessions. Preserve the untouched upstream X64 configuration as a reference; if HIOS disables fastpath or changes another option, record it as a configuration deviation and assess whether the proof still applies. Do not assume that changing a flag preserves proof coverage.

**SMP:** release `CAVEATS.md` says SMP is supported but not formally verified; it also says the SMP configuration is not expected to satisfy strong intransitive non-interference for information flow. The proof-oriented X64 config is single-core. SMP must be a separate HIOS security decision, not a default performance toggle.

**IOMMU:** x86 `KernelIOMMU` support exists, but address translation is not included in current verified configurations. Release 17.0.0 fixed a previous VT-d IOTLB invalidation defect, but the release still labels x86 `KernelIOMMU` unverified. The release caveats say DMA-capable device drivers must be trusted to configure devices safely unless IOMMU restrictions are established. HIOS must treat the device/resource manager and any component with IOSpace/IO page-table/device authority as TCB.

**Pass:** each assurance claim is traceable to exact artifact, configuration, assumptions and exclusions; the fastpath discrepancy is resolved from source/proof evidence.

## Gate 2 — HIOS-owned runtime design

Specify (before implementation) an initial task/system manager and two isolated user services. Define capability creation/delegation/revocation, typed bounded IPC, async notifications, cancellation, quotas, fault handling, restart and stale-handle behavior. Do not adopt L4Re's ABI or service graph wholesale.

**Future pass criteria:** unauthorized access fails; malformed/oversized messages reject; revoked capabilities remain revoked across restart; tests are repeatable. This document alone does not authorize implementation.

## Gate 3 — read-only platform discovery in emulation

Bounded parsing and deterministic reporting for memory map, ACPI, MADT/APIC, timer, CPU topology, PCI and DMAR. Test malformed and hostile tables. No device initialization and no bus mastering.

**Pass:** hostile input is safely rejected and does not cause uncontrolled memory/resource behavior.

## Gate 4 — SMP qualification

Treat SMP as distinct from the formally covered X64 baseline. Test core startup, scheduler, IPI, TLB shootdowns, synchronization, interrupt delivery, core online/offline and fault behavior in emulator, using the exact intended configuration.

**Pass:** stress/fault tests show no deadlocks, stale mappings, authority leaks or corruption. This is test evidence, not a formal-verification claim.

## Gate 5 — VT-d/IOMMU and interrupt remapping

This is security-critical and outside current X64 proof scope. Release 17.0.0 has two additional constraints from its pinned `CAVEATS.md`:
- VT-d support was tested only on Intel Q35 Express and Intel 5500. Other chipsets may disable IOMMU support, hang during bootstrap or behave incorrectly.
- The release does **not** provide VT-d IOMMU interrupt remapping for MSI/MSI-X.

Target 001 is not qualified against the release's chipset test matrix. The Linux boot log showing VT-d and interrupt remapping does not establish that seL4 can configure or preserve either mechanism.

Emulated tests must demonstrate:
- restrictive default-deny DMA domains;
- safe mapping/unmapping and confirmed IOTLB invalidation completion;
- fault containment and audit;
- revoke/invalidate before memory reuse;
- PCI isolation-group, requester identity, root-port, ACS and P2P analysis;
- driver quiesce/reset/restart lifecycle;
- an explicit analysis of the MSI/MSI-X interrupt path and any alternative isolation mechanism that does not rely on seL4 17.0.0's unavailable VT-d interrupt remapping.

The seL4 caveats explicitly place responsibility on the initial user-level task to grant DMA-capable device authority only to sufficiently trusted drivers when IOMMU isolation is unavailable or unverified. HIOS must not expose IOSpace, IO-page-table or device-untyped capabilities to ordinary applications.

**Security rule for this baseline:** do not grant bus mastering or assign DMA-capable devices to untrusted drivers until both DMA translation and interrupt-source isolation are independently demonstrated. A trusted-driver exception requires a separate owner-approved residual-risk decision and inclusion of the driver/resource manager in the TCB. No broad identity mapping. Unknown isolation means the device stays disabled.

**Pass:** unmapped DMA is contained and adversarial sequences confirm safe revocation ordering; the MSI/MSI-X limitation is either solved by a separately evidenced protected mechanism or recorded as a blocker for untrusted DMA-device support. Emulator behavior is not physical VT-d qualification.

## Gate 5A — Target 001 chipset and interrupt-source qualification (blocking)

The seL4 17.0.0 release caveats list only Intel Q35 Express and Intel 5500 as tested VT-d chipsets. Target 001's observed PCI inventory identifies Cannon Point-LP PCH functions and an HP 8637 board; this target is not in the documented test matrix. On other chipsets, upstream warns VT-d may be disabled, bootstrapping may hang, or runtime behaviour may be incorrect. The current Linux observation of two DMAR units and enabled interrupt remapping cannot be carried over to the seL4 boot.

The same release has no VT-d interrupt remapping for MSI/MSI-X. Treat this as a missing isolation primitive, not a routine test checkbox. While HIOS has no VM-based architecture, a user-level driver is still a separate trust domain; upstream's caveats require DMA-capable drivers to be trusted unless IOMMU restrictions are actually enforced. Without interrupt remapping, HIOS cannot claim that an MSI/MSI-X-capable device is safely isolated from untrusted driver code or the rest of the OS.

Required actions before any device assignment:
1. Identify exact DMAR units, device scopes, interrupt-remapping table support (IR/EIM), PCI requester IDs, root-port topology and ACS/P2P properties from read-only firmware/platform data.
2. For every target device, identify whether it uses MSI, MSI-X, INTx or another interrupt path; do not assume a fallback is safe merely because a device can be configured for it.
3. Determine whether a future seL4 release or a separately reviewed HIOS/loader implementation provides complete interrupt remapping and requester validation. No such implementation is currently selected or imported.
4. If remapping remains absent, keep the device and its driver inside an explicitly trusted TCB boundary or leave the device disabled. Any trusted-device exception requires an owner-approved, device-specific residual-risk record.
5. Keep the NVMe controller, AX200, xHCI controllers, GPU and Thunderbolt functions disabled from bus mastering until both DMA isolation and interrupt-source containment have passed independent review. The xHCI + shared SRAM group remains one initial trust boundary.

Do not change BIOS, UEFI variables, IOMMU settings, or boot parameters during this research stage. The old workaround of disabling VT-d is not a HIOS security solution and is not authorized on Target 001.

**Pass:** a source-backed chipset support assessment and a device-by-device interrupt/DMA threat argument. If the chosen seL4 release cannot satisfy the required isolation boundary, record a blocking HIOS requirement and return to the owner with the evidence; do not silently weaken the security requirement.

## Gate 5B — x86 information-flow and microarchitectural channels

The release-17.0.0 CAVEATS explicitly state that no x86 configuration provides timing or other microarchitectural channel guarantees. It warns that a user-level thread may extract another thread's secrets via timing channels and that existing mitigations are unlikely to be sufficient for dynamic systems.

HIOS is a dynamic desktop, so this cannot be dismissed as an embedded-only concern. Before multi-user or multi-trust-level co-residency:
- specify adversaries and secret classes that can share a CPU package, core, SMT sibling, cache hierarchy and memory subsystem;
- document whether SMT is enabled, whether untrusted tasks can migrate, and which services process cryptographic or authentication secrets;
- evaluate time partitioning, CPU affinity, core/cache sharing, predictor state and constant-time implementation requirements;
- distinguish mitigations that are measured, mitigations that are assumed, and properties that remain unproved;
- define what HIOS will and will not claim for confidentiality between concurrently running protection domains.

Do not claim that seL4 capability isolation alone prevents microarchitectural information leakage. If HIOS cannot accept this residual risk for a particular workload, isolate that workload or exclude it from concurrent untrusted co-residency until an adequate mitigation is demonstrated.

**Pass:** an owner-reviewed x86 information-flow policy and explicit residual-risk statement. This gate does not create or imply a formal timing-channel proof.

## Gate 6 — UEFI/GOP boot chain and recovery

The documented seL4 PC99 route is Multiboot-compatible; HIOS must separately design/review its UEFI loader chain, image trust, rollback, recovery and GOP framebuffer handoff. Preserve framebuffer metadata before ExitBootServices. This release's generic PC99 support is not proof of the HP laptop's UEFI/ACPI/APIC/IOMMU compatibility.

No EFI variable writes, Secure Boot key operations, firmware modifications, disk/USB image writes or physical boot without separate explicit owner approval and a tested recovery route.

## Gate 7 — Target 001 physical qualification (separate approval)

Target: HP EliteBook x360 1030 G4, Intel i7-8665U / Whiskey Lake. Kali occupies the internal system disk, which is not to be written or used for raw-device testing. After all emulator gates, physical tests may be separately proposed for ACPI/APIC, CPU features, memory map, timer, PCI/DMAR, GOP and safe read-only input/storage. Wi-Fi, LTE, audio, suspend, GPU acceleration and remaining devices require individual gates.

## seL4 17.0.0 release-specific regression focus

The 2026-10-30 release fixed a critical x86_64 kernel-entry bug involving user-controlled flags and a VT-d invalidation issue that could leave DMA access to unmapped/reallocated memory. Add explicit regression tests for x86 RFLAGS sanitization at syscall/interrupt/exception entry, IOMMU map/unmap invalidation completion and safe memory reuse. The release also contains x86 IOAPIC/ASID/SMP-related fixes; match tests to the exact configuration used.

The same release's CAVEATS say the kernel does not implement VT-d interrupt remapping for MSI/MSI-X and notes the limited chipset test matrix (Q35 Express and Intel 5500). Target 001's Cannon Point-LP PCH is not in that matrix. Treat this as an active blocking device-isolation gap rather than a test that can pass by merely observing Linux's IR log. Gate 5A defines the required response.

## Assurance ledger and exit criteria

For every claim, record release, config hash, source SHA, proof artifact, assumptions, exclusions, test evidence and responsible reviewer. Distinguish upstream formal proof, upstream tests, HIOS tests, emulator observations and Target 001 validation.

Initial qualification exit requires:
- reproducible pinned seL4 17.0.0 test and proof source sets, plus upstream test results;
- a reconciled answer for the X64 fast-path config/proof discrepancy;
- a documented decision whether the absent MSI-remapping capability blocks the HIOS target-device security model;
- an owner-reviewed policy for x86 timing and microarchitectural channels in a dynamic desktop;
- proof-scope matrix for exact chosen config;
- emulated read-only ACPI/PCI/DMAR discovery;
- explicit SMP and IOMMU risk evidence/plans;
- reviewed UEFI loader/recovery architecture;
- a bounded HIOS-owned prototype proposal for the next implementation phase.

Never claim HIOS, its boot chain, SMP, IOMMU, drivers, services or laptop as formally verified merely because seL4 is used.

## Primary references (checked 2026-12-20)

- https://docs.sel4.systems/Hardware/X64.html
- https://docs.sel4.systems/Hardware/
- https://docs.sel4.systems/projects/sel4/verified-configurations.html
- https://docs.sel4.systems/projects/sel4/configurations.html
- https://docs.sel4.systems/projects/sel4/frequently-asked-questions.html
- https://docs.sel4.systems/releases/sel4/17.0.0.html
- https://github.com/seL4/l4v/releases
- https://docs.sel4.systems/seL4Test.html
- https://docs.sel4.systems/Developing/Building/Using
- https://github.com/seL4/sel4test-manifest
- https://github.com/seL4/verification-manifest/blob/769124de60692b1ad9f52596a1db439f4fccd8f6/17.0.0.xml
- https://github.com/seL4/seL4/blob/17.0.0/CAVEATS.md
- https://github.com/seL4/seL4/blob/17.0.0/configs/X64_verified.cmake
