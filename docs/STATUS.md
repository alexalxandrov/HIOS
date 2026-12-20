# HIOS engineering status and agent handoff

Last checked: **2026-12-20 19:39:21 UTC**  
Repository: [alexalxandrov/HIOS](https://github.com/alexalxandrov/HIOS)  
Main HEAD observed immediately before this status refresh: `a08fb154ac6bc29b24d95fa8c9938f97f3902fc9`

This file is the short operational handoff for every new contributor or AI agent. It is a dated snapshot, not a live status page: re-check linked GitHub Actions runs before making workflow changes or claiming a result.

## 1. Project state

**Current stage: seL4 foundation qualification, then HIOS bootstrap engineering.**

- HIOS is a native bare-metal x86_64 security-first desktop OS.
- ADR-0001 — standalone upstream seL4 — is **ACCEPTED**.
- ADR-0002 — native ABI and IPC — remains **PROPOSED**. No final ABI, process manager, runtime framework or service registry is approved.
- The initial release qualification baseline is seL4 17.0.0, classic X64, single-core, proof-aligned CSpec with `KernelFastpath=OFF`, `KernelIOMMU=OFF`, `KernelMaxNumNodes=1`, and `KernelX86MicroArch=nehalem`.
- The CRefine scope is X64 slowpath C-level refinement only. It is not linked-kernel-ELF verification, fastpath proof, HIOS verification, boot-chain proof, IOMMU qualification or target-hardware qualification.
- The pinned upstream seL4Test QEMU smoke test previously passed 124 tests, with 59 disabled. It is upstream kernel test evidence, not a HIOS system test.
- No HIOS initial task/rootserver, native service, device driver, bootloader or desktop has been implemented yet.

## 2. Active formal-proof CI runs

Both runs were verified active at the timestamp above. Neither has a theorem result.

| Run | Status at last check | Current step | Notes |
|---|---|---|---|
| [#22 — 50661948723](https://github.com/alexalxandrov/HIOS/actions/runs/50661948723) | `in_progress` | Run exact X64 CRefine session; started 18:24:39 UTC | Legacy workflow without verbose output. Active since 18:24:39 UTC. Live log endpoint returned `BlobNotFound`. |
| [#23 — 50670329015](https://github.com/alexalxandrov/HIOS/actions/runs/50670329015) | `in_progress` | Build and assert proof-aligned X64 C specification inputs; started 19:39:21 UTC | New diagnostic workflow. Setup, exact source-lock sync, Isabelle 2025-2 initialization and parser generation had advanced; CSpec/preprocessed-input gate was active. |

### Why there are two runs

PR [#7](https://github.com/alexalxandrov/HIOS/pull/7) was merged into `main` by squash commit [`e3aa0fc`](https://github.com/alexalxandrov/HIOS/commit/e3aa0fc2e05d33b5a68e00b4e6c7eb853a916ae6). The PR changed only `.github/workflows/sel4-17.0.0-x64-crefine.yml`.

The merged workflow now:
- records the exact `run_tests --dry-run --verbose CRefine` dependency plan;
- runs the regression suite with `--verbose`;
- records a JUnit report;
- emits CPU, process, memory and disk telemetry every 60 seconds;
- preserves the exact `run_tests` exit status through the `tee` and telemetry wrapper;
- uses concurrency group `sel4-17.0.0-x64-crefine-observable`.

Run #22 was started with the previous concurrency group. Changing the group in the merged workflow allowed #22 to remain active; the push triggered run #23 under the new group. Do not merge a workflow change that restores the old shared group while either run is active.

The shell wrapper was locally tested with a successful command and a synthetic failure: exit 0 was saved/reported as 0, and exit 7 as 7. The merged workflow's YAML and execution path are now being tested by run #23. The diagnostic implementation has **not** yet been validated end-to-end in CI.

### CRefine caveats

- The upstream X64 regression chain includes CParser and Haskell translator prerequisites, then `c-kernel`, `CKernel`, `CSpec`, `CBaseRefine`, and `CRefine`. Until verbose output is available, do not infer which inner test is active merely from the outer workflow step.
- Upstream runner default `--stuck-timeout=600` classifies a test as STUCK after less than 5% average process-tree CPU across that window. Absence of STUCK is only indirect evidence of activity, not evidence that a particular theorem is progressing.
- The upstream CRefine test has a 36,000-second CPU timeout; the GitHub job wall-clock timeout is 300 minutes.
- A CRefine pass would validate only the exact pinned X64 slowpath C-level refinement session/configuration. Do not broaden the claim.

## 3. seL4 17.0.0 source qualification

Formal proof source lock:

- seL4 kernel: `62e345c240a15671484530b4e6e069ce266c28d7`
- matching l4v: `12c300e75bb0ca0c82f76496fafacd7e614c0aba`
- Isabelle 2025-2: `e64f55a6b7d0e803f73f13e346e7630f3f021dc8`
- verification manifest commit: `769124de60692b1ad9f52596a1db439f4fccd8f6`

Read [SEL4-17.0.0-SOURCE-LOCK.md](research/SEL4-17.0.0-SOURCE-LOCK.md) before reproducing a proof/test workspace. Pinned IDs provide reproducibility, not independent authentication of release signatures; signature authentication against a separately trusted upstream key remains open.

The exact X64 proof-scope findings and CI evidence are in [SEL4-17.0.0-X64-PROOF-MAP.md](research/SEL4-17.0.0-X64-PROOF-MAP.md).

## 4. New pinned-source BootInfo audit

Completed a source audit against the exact seL4 17.0.0 kernel commit. Read [SEL4-17.0.0-BOOTINFO-AUDIT.md](research/SEL4-17.0.0-BOOTINFO-AUDIT.md) before changing bootstrap or service authority code.

Key findings:

1. The initial task receives the root CNode as its CSpace root. The fixed initial CNode slots 0–15 include the initial TCB/CNode/VSpace, IRQControl, ASIDControl, IOPortControl, IOSpace, Domain control and BootInfo/IPC objects (some entries may be null depending on configuration).
2. The kernel passes the BootInfo virtual pointer in the architecture's `capRegister` when entering the initial user image. The exact x86 startup shim still needs to be validated against the selected HIOS ELF entry/runtime.
3. The `BootInfo.untyped` range contains a mixed list of untyped caps. The descriptor list provides `paddr`, `sizeBits` and `isDevice`; device and non-device untypeds occupy the same slot range.
4. The root task must not hand its root CNode, global control caps or device untyped caps to ordinary services. Create isolated service CNodes and delegate only explicit, attenuated capabilities.
5. Extra x86 BootInfo data is variable-length, chunked data. Parse `extraLen`, chunk header/length and extra page capacity with overflow-safe checks. Use `seL4_BootInfoFrameBits`, not a hard-coded 4 KiB assumption.
6. The kernel's Multiboot parser and ELF structural checks are not a substitute for signed-artifact authentication by a trusted boot stage.

This is a source audit only. No HIOS parser, bootstrap implementation, physical boot, EFI/TPM/firmware action or disk modification has been performed.

## 5. Architecture and security guardrails

- HIOS owns its ABI, service manager, driver model, desktop and security policy. Do not wholesale adopt Linux/BSD/NT/QNX/Redox/Genode ABI or subsystems.
- No Docker anywhere in HIOS development or architecture.
- QEMU is allowed only as a disposable development/test emulator, not a runtime/architectural layer.
- Keep ordinary services free of root CNode, untyped, IRQ-control, I/O-port, IOSpace, I/O-page-table, PCI configuration, MMIO and DMA authority.
- Do not assign DMA-capable devices to untrusted drivers. The pinned seL4 release lacks VT-d MSI/MSI-X interrupt remapping; target IOMMU/SMP paths are not qualified.
- UEFI GOP is the initial display direction; no early i915/GPU acceleration.
- Do not touch the owner's Kali installation, disk partitions, EFI variables, bootloader, Secure Boot keys, firmware or TPM without explicit approval and a reviewed recovery path.
- Do not claim hardware validation without an actual, explicitly authorized target-hardware test.

## 6. Next tasks for the next agent

1. Check live status and logs for [run #22](https://github.com/alexalxandrov/HIOS/actions/runs/50661948723) and [run #23](https://github.com/alexalxandrov/HIOS/actions/runs/50670329015). Preserve the exact result and evidence artifacts. Do not cancel or restart either run without a concrete reason.
2. Once run #23 reaches the verbose proof step, use its live logs and telemetry to identify the exact inner regression test, resource use and real progress. If logs remain unavailable, record the specific endpoint/status and do not guess.
3. Add a small, host-testable HIOS BootInfo/authority-inventory parser with synthetic fixtures derived from the pinned seL4 headers. Include overflow, malformed chunk, inconsistent slot-range, descriptor-count and device-untyped negative tests. Do not use real target BootInfo or hardware yet.
4. Define the initial task's minimum authority partition and service grants. Keep ADR-0002 PROPOSED; do not freeze the public ABI.
5. Only after parser tests pass and a native non-Docker workspace is approved, build a disposable single-core QEMU rootserver/two-service prototype.

## 7. Workflow editing caution

The proof workflow's push filter includes both the workflow file and `tools/verify-sel4-source-lock.sh`. A change to either path triggers a new 5-hour workflow run. The workflow uses `cancel-in-progress: true` within its concurrency group. Check active run groups before editing either path. Documentation-only updates do not trigger this workflow.

Update this status file whenever any active run changes state, a major validation gate changes, or an agent completes a task that materially changes the handoff.
