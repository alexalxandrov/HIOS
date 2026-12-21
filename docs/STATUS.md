# HIOS engineering status and agent handoff

Last checked: **2026-12-21 13:12 UTC**  
Repository: [alexalxandrov/HIOS](https://github.com/alexalxandrov/HIOS)  
Current `main` HEAD: `64aadeda5334b7efa8f1ed2aba9d5f4f83d4a4e4` (status-only refresh after the proof run was queued).  
Staged X64 CRefine checkpoint workflow merged by [PR #13](https://github.com/alexalxandrov/HIOS/pull/13).  
Prototype 2 merge commit from PR #10: `62dcf5f431c75de27c3bfcf81f4c10c134728d89`  
Prototype 1 merged by [PR #9](https://github.com/alexalxandrov/HIOS/pull/9), squash commit `26e86106cd8ce29946c4ec1eb6d82fe3c71422af`  
Prototype 2 merged by [PR #10](https://github.com/alexalxandrov/HIOS/pull/10) at **2026-12-20 22:09:49 UTC** (squash commit above).

This file is the short operational handoff for every new contributor or AI agent. It is a dated snapshot, not a live status page: re-check linked GitHub Actions runs before making workflow changes or claiming a result.

## 1. Project state

**Current stage: seL4 foundation qualification; bootstrap prototypes 0, 1 and 2 are merged. Prototype 2 has nine successful native-build/disposable-QEMU runs and demonstrates a child TCB, distinct CSpace, attenuated Endpoint IPC and cleanup/revocation. It does not establish memory isolation or a production service.**

- HIOS is a native bare-metal x86_64 security-first desktop OS.
- ADR-0001 — standalone upstream seL4 — is **ACCEPTED**.
- ADR-0002 — native ABI and IPC — remains **PROPOSED**. No final ABI, process manager, runtime framework or service registry is approved.
- The initial release qualification baseline is seL4 17.0.0, classic X64, single-core, proof-aligned CSpec with `KernelFastpath=OFF`, `KernelIOMMU=OFF`, `KernelMaxNumNodes=1`, and `KernelX86MicroArch=nehalem`.
- The CRefine scope is X64 slowpath C-level refinement only. It is not linked-kernel-ELF verification, fastpath proof, HIOS verification, boot-chain proof, IOMMU qualification or target-hardware qualification.
- The pinned upstream seL4Test QEMU smoke test previously passed 124 tests, with 59 disabled. It is upstream kernel test evidence, not a HIOS system test.
- A host-side seL4 BootInfo metadata decoder and synthetic tests now exist.
- The first HIOS-owned initial root-task prototype is merged to `main` by [PR #8](https://github.com/alexalxandrov/HIOS/pull/8), squash commit `f35c954d43f505de7411df8552913f30db7ca5d3`. `bootstrap/src/main.c` obtains BootInfo through the pinned seL4 runtime, validates a bounded metadata subset and emits a readiness marker. It deliberately creates no kernel objects, child tasks or delegated capabilities. [Run #25](https://github.com/alexalxandrov/HIOS/actions/runs/50677422023) passed in disposable QEMU; serial output reported `node=0/1`, `cnode_bits=16`, `untyped_slots=95`, `extra_bytes=1292`, followed by the exact readiness marker. The process was stopped by the expected 30-second timeout after marker capture. Run [#28](https://github.com/alexalxandrov/HIOS/actions/runs/50678294694) independently confirmed the generated build profile: CMake cache and generated header both set the untyped-capacity maximum to 230; Fastpath and IOMMU are OFF, max nodes is 1. The live count 95 is below the maximum. Config artifact [17386887338](https://github.com/alexalxandrov/HIOS/actions/runs/50678294694/artifacts/17386887338) SHA-256 `978e967ceac0d67a332e7e924a0ad1dcfe1de02bcad6e07eb3ac8d53bcba446b`.
- The disposable build/QEMU workflow has passed its first end-to-end initial-task smoke test in QEMU; the remaining work is service isolation, IPC, authority lifecycle and the rest of the prototype acceptance matrix. Runs #1–#8 failed during initial workflow/YAML setup. Runs #9–#11 and #18–#19 were cancelled/superseded by later branch commits. Run [#12](https://github.com/alexalxandrov/HIOS/actions/runs/50675214611) failed before source sync because the workflow redundantly checked out the manifest tip. Runs [#13](https://github.com/alexalxandrov/HIOS/actions/runs/50675346324)–[#16](https://github.com/alexalxandrov/HIOS/actions/runs/50675641737) failed at the manifest-revision assertion; run #17 also failed at that assertion. The latest workflow verifies the exact upstream `default.xml` Git blob `cd48ebb9026cb44e528be5f20f8e22c4d3f51f86`. Early failures were resolved in sequence: the pinned page-size constant, explicit simulator generation, argparse's dash-prefixed argument handling, and simulator working directory. [Run #25](https://github.com/alexalxandrov/HIOS/actions/runs/50677422023) passed the full native build, ELF checks and QEMU readiness-marker test. The QEMU output and evidence bundle are recorded in [the bootstrap prototype plan](research/HIOS-BOOTSTRAP-PROTOTYPE-PLAN.md).
- A host-only untyped inventory/candidate-ranking model exists in `tools/hios_untyped_inventory.py`; it excludes device untypeds and performs no kernel operation. Host CI [run #31](https://github.com/alexalxandrov/HIOS/actions/runs/50678650004) passed all 53 tests.
- Post-merge main CI [run #29](https://github.com/alexalxandrov/HIOS/actions/runs/50678974003) passed the native build, generated-config evidence step and QEMU readiness-marker smoke test on the merge commit. It again reported 95 untyped slots against a generated maximum of 230. Artifact [17387890547](https://github.com/alexalxandrov/HIOS/actions/runs/50678974003/artifacts/17387890547), SHA-256 `93956b9b137cdd269adbf7b63c48cbd634d7203d5953ba99dfc9e24033bf1011`.
- Prototype 1 is implemented on `feature/untyped-retype-one-object`. QEMU [run #40](https://github.com/alexalxandrov/HIOS/actions/runs/50680747218) passed native build, generated config, one Endpoint retype, cap-tag checks and four negative retype cases. Live BootInfo reported 94 untyped descriptors; the selected RAM source was slot 399 / descriptor 83 / sizeBits 11; the selected device source was slot 316 / sizeBits 20. Exactly one 16-byte Endpoint was created in slot 410. Evidence artifact [17388177650](https://github.com/alexalxandrov/HIOS/actions/runs/50680747218/artifacts/17388177650), SHA-256 `6824439d02ee61cba94c1af8fde9880be29a693bc19f838ce51d521844323683`. The QEMU process ended at the expected 30-second timeout after both readiness markers. Repeat [run #44](https://github.com/alexalxandrov/HIOS/actions/runs/50681582429) also passed the same one-object test on the updated branch tree; artifact [17388402058](https://github.com/alexalxandrov/HIOS/actions/runs/50681582429/artifacts/17388402058), SHA-256 `53e13dd384fdf56a56413b7b3c952bd36110b52da58bb1c09c4a33c2d95118e5`.
- The test verifies null/untyped/endpoint cap tags (0/2/4), undersized Untyped rejection, insufficient-memory rejection, device-untyped rejection and occupied-slot rejection. It does not inspect the internal freeIndex, object physical address, or endpoint rights.
- No HIOS service, process manager, device driver, bootloader or desktop exists yet.

## 2. X64 CRefine workflow results

**No X64 CRefine proof has passed.** The latest diagnostic attempt, run #24, was cancelled by the GitHub-hosted job wall-time limit while the upstream `CBaseRefine` Isabelle session was still running. This is an orchestration timeout, not evidence of a failed seL4 theorem.

### Run #24 — timeout at the five-hour job limit

[Run #24](https://github.com/alexalxandrov/HIOS/actions/runs/50748270157) ran on commit `0aa18dc8c93972b52af3285d0c18bbc4b80808e6`, started at **2026-12-21 07:05:37 UTC**, and reached the five-hour GitHub Actions job limit at approximately **12:05:47 UTC**. The check annotation explicitly says: `The job has exceeded the maximum execution time of 5h0m0s`. The workflow had `timeout-minutes: 300`.

The diagnostic evidence establishes:

- The setup, source-lock validation, Isabelle 2025-2 initialization, parser generation and proof-aligned X64 CSpec input build completed.
- The regression chain reached the Isabelle session `CBaseRefine`, displayed in logs as `Proofs/CBaseRefine` because `Proofs` is the chapter label. The verbose output contains **323 completed theory progress markers**; at cancellation, Isabelle was still executing proof commands in `Refine.Ipc_R` and `Refine.ArchArch_R`.
- `CBaseRefine` did **not** finish. No complete CBaseRefine session heap/checkpoint exists from this run. `CRefine` was not reached.
- Runner capacity at start was 16,367,500 KiB total RAM, 15,448,120 KiB available RAM and 88,943,060 KiB free disk (about 84.8 GiB). These initial figures do not prove that resource use remained healthy throughout, but the captured failure is the explicit five-hour wall-time cap, not an OOM report.
- The independent diagnostic collector completed successfully and preserved job annotations, job metadata and a 392,506-byte diagnostic artifact. The proof evidence artifact is 217,820 bytes.

Artifacts:
- [CRefine evidence — artifact 17435509652](https://github.com/alexalxandrov/HIOS/actions/runs/50748270157/artifacts/17435509652), SHA-256 `abec9d6c81705836f92a794587feea152eb03f089f082e04202d70576e295249`.
- [Independent diagnostics — artifact 17434719243](https://github.com/alexalxandrov/HIOS/actions/runs/50748270157/artifacts/17434719243), SHA-256 `f9bcece763985b499963d6d7fc34e9ac88c23315299e16b5a2a437224fc0d218`.
- [Pre-proof checkpoint — artifact 17415088615](https://github.com/alexalxandrov/HIOS/actions/runs/50748270157/artifacts/17415088615), SHA-256 `5d99e567940e80dc8ebb0a2685b3025c50550879d313c7bac44e3cac5b2d4346`.

The earlier [run #22](https://github.com/alexalxandrov/HIOS/actions/runs/50661948723) and [run #23](https://github.com/alexalxandrov/HIOS/actions/runs/50670329015) remain historical failures with unavailable logs; their underlying cause must not be inferred retrospectively.

### Staged session-boundary checkpoint proposal

The pinned upstream `proof/tests.xml` gives separate CPU limits: **CBaseRefine 28,800 seconds (8 hours)** and **CRefine 36,000 seconds (10 hours)**. The regression runner accepts individual test names, and the pinned `proof/ROOT` declares `CRefine` as a child session of `CBaseRefine`. Thus the safe resumable boundary is a **fully completed Isabelle session**, not an individual in-progress theory.

[PR #13](https://github.com/alexalxandrov/HIOS/pull/13) was merged into `main` on 2026-12-21 as commit [`9aa9d1e`](https://github.com/alexalxandrov/HIOS/commit/9aa9d1e5bc5dfd4ab0844df31dfa397ce8f0a727). PR lint run [#26](https://github.com/alexalxandrov/HIOS/actions/runs/50807847646) passed actionlint; the proof and collector jobs were skipped on the pull request as intended.

1. **Stage `cbase`:** restore the previously populated pinned Isabelle/HOL baseline cache (`...-v1`) and run the normal dependency chain through `CBaseRefine`. To avoid duplicating the entire HOL cache under two immutable cache keys, do not write a separate intermediate HOL cache from this workflow. Only after `CBaseRefine` returns success, record the exact `CBaseRefine` session heap file (the `Proofs` label in Isabelle's log is its chapter, not a directory prefix) and SHA-256. Resolve `ISABELLE_HOME_USER`, `ISABELLE_HEAPS`, `ISABELLE_BROWSER_INFO` and `ISABELLE_COMPONENTS_BASE` from the pinned Isabelle executable with `isabelle getenv`; install the l4v settings into that exact user directory, then save the full resolved component, heap and browser-info directories once under a key bound to the exact verification manifest, l4v commit, kernel commit, Isabelle build and X64 configuration.
2. **Stage `crefine`:** manually dispatch the workflow with stage `crefine` only after a successful `cbase` checkpoint. The second stage requires an exact cache hit, validates the marker and heap SHA-256, then runs `CRefine` with regression dependencies disabled. Isabelle still validates and resolves the session's own parent dependencies from the pinned session database.
3. A cache miss, missing marker, mismatched configuration or heap hash fails closed; the workflow must not silently start a full dependency rebuild and call it a resumed proof.

The merged workflow has a short `workflow-lint` job on pull requests. It runs actionlint only; both the multi-hour proof job and the diagnostic collector are explicitly skipped on pull requests.

### Run #27 — first staged CBaseRefine attempt

[Run #27](https://github.com/alexalxandrov/HIOS/actions/runs/50808085847) started on merge commit `9aa9d1e5bc5dfd4ab0844df31dfa397ce8f0a727` at **2026-12-21 13:11:15 UTC**. The push event selected the default `cbase` stage. At the latest check (13:12 UTC), checkout and runner-capacity gate had passed; dependency installation was still running. Manifest sync, Isabelle cache restore and the `CBaseRefine` session had not yet started. No claim of proof progress or checkpoint success is made.

This design does **not** resume an unfinished Isabelle theory. If `CBaseRefine` is cancelled before session completion, that attempt cannot produce the checkpoint and the same stage must be rerun.

The staged workflow sets the job timeout to the GitHub-hosted maximum of **360 minutes**. That is a hard upper bound, not a guarantee: if either stage exceeds six hours, a suitably provisioned self-hosted runner will be required. The default Actions cache allowance is 10 GB per repository with seven-day unused-cache eviction; the full checkpoint size must be measured and the repository cache policy checked before relying on it. Expanded cache storage can incur charges. See [GitHub Actions job limits](https://docs.github.com/en/actions/reference/limits) and [cache usage and eviction policy](https://docs.github.com/en/actions/reference/workflows-and-actions/dependency-caching).

The proof inputs and security assumptions remain unchanged: seL4 kernel `62e345c240a15671484530b4e6e069ce266c28d7`, l4v `12c300e75bb0ca0c82f76496fafacd7e614c0aba`, verification manifest `769124de60692b1ad9f52596a1db439f4fccd8f6`, X64, fastpath OFF, IOMMU OFF, one node, and `nehalem`. No `QUICK_AND_DIRTY`, `skip_proofs`, modified upstream proof source or weakened configuration is permitted.

A completed `CBaseRefine` checkpoint is only an intermediate prerequisite; it is **not** a completed CRefine proof. Even a future CRefine pass applies only to this pinned X64 slowpath C-level refinement. It is not linked-kernel-ELF verification, fastpath proof, HIOS verification, boot-chain proof, IOMMU qualification or Target 001 hardware validation.

## 2A. HIOS bootstrap prototype 0

- Merged to `main` by [PR #8](https://github.com/alexalxandrov/HIOS/pull/8), squash commit `f35c954d43f505de7411df8552913f30db7ca5d3`.
- Source: `bootstrap/CMakeLists.txt`, `bootstrap/src/main.c`.
- Scope: runtime BootInfo pointer acquisition, basic bounds/topology checks, bounded untyped slot count and extra BootInfo mapped-capacity check, readiness marker, then yield loop.
- No object retype, CNode mutation, capability delegation, service creation, device access, or DMA/IRQ authority.
- Build uses seL4 tutorials manifest `c92a2da705bee6efd69e8a5a329bba44f58c312e`, tutorials repo `9fa3ebef81e84e77029373b80a32bb87f884a356`, and overrides the kernel to exact source-lock commit `62e345c240a15671484530b4e6e069ce266c28d7`.
- Build glue is recorded in `docs/components/sel4-tutorial-build-glue.md`. `bootstrap/CMakeLists.txt` now follows the pinned upstream root-task setup pattern (`sel4_tutorials_regenerate_tutorial` and `sel4_tutorials_setup_roottask_tutorial_environment`); no tutorial application source is copied into HIOS or linked as a HIOS runtime service.
- QEMU run [#25](https://github.com/alexalxandrov/HIOS/actions/runs/50677422023) passed the initial-task smoke test. A later [run #28](https://github.com/alexalxandrov/HIOS/actions/runs/50678294694) also passed and archived the generated profile: CMake cache and generated header both set untyped capacity to 230; Fastpath and IOMMU are OFF; max nodes is 1. The live BootInfo count is 95. Config artifact [17386887338](https://github.com/alexalxandrov/HIOS/actions/runs/50678294694/artifacts/17386887338), SHA-256 `978e967ceac0d67a332e7e924a0ad1dcfe1de02bcad6e07eb3ac8d53bcba446b`. Post-merge main QEMU [run #29](https://github.com/alexalxandrov/HIOS/actions/runs/50678974003) also passed native build, config evidence and readiness marker on merge commit `f35c954d43f505de7411df8552913f30db7ca5d3`; artifact [17387890547](https://github.com/alexalxandrov/HIOS/actions/runs/50678974003/artifacts/17387890547), SHA-256 `93956b9b137cdd269adbf7b63c48cbd634d7203d5953ba99dfc9e24033bf1011`. Post-merge host CI [run #30](https://github.com/alexalxandrov/HIOS/actions/runs/50678974004) passed all 53 tests. This validates only the initial task and bounded metadata checks, not a full bootstrap/two-service test or physical boot.

## 2B. HIOS one-object retype prototype 1

- Merged to `main` by [PR #9](https://github.com/alexalxandrov/HIOS/pull/9), squash commit `26e86106cd8ce29946c4ec1eb6d82fe3c71422af`.
- Source: `bootstrap/src/main.c`; evidence/limitations: [ONE-OBJECT-RETYPE-EXPERIMENT.md](research/ONE-OBJECT-RETYPE-EXPERIMENT.md).
- QEMU [run #40](https://github.com/alexalxandrov/HIOS/actions/runs/50680747218) passed native build, ELF checks, generated-config evidence and one successful `seL4_Untyped_Retype`. Repeat branch runs [#43](https://github.com/alexalxandrov/HIOS/actions/runs/50681276110) and [#44](https://github.com/alexalxandrov/HIOS/actions/runs/50681582429) passed too.
- Exactly one Endpoint was created: 16 bytes (`seL4_EndpointBits=4`), source CPtr 399 / descriptor 83 / `sizeBits=11`, destination CPtr 410. Live BootInfo had 94 untyped descriptors and 65,126 empty slots in this debug build.
- Negative cases passed: undersized Untyped (`seL4_InvalidArgument`), too-large CNode (`seL4_NotEnoughMemory`), device untyped (`seL4_InvalidArgument`) and occupied destination (`seL4_DeleteFirst`). Cap tags matched X64 values null=0, untyped=2, endpoint=4.
- Post-merge main QEMU [run #45](https://github.com/alexalxandrov/HIOS/actions/runs/50681856107) passed on merge commit `26e86106cd8ce29946c4ec1eb6d82fe3c71422af`, including native build, ELF/config checks, all four negative paths and both readiness markers. Evidence artifact [17388477515](https://github.com/alexalxandrov/HIOS/actions/runs/50681856107/artifacts/17388477515), SHA-256 `81da3e15ef7442175d7a6759255dbaf39164ecc20c45b0b1bbe01b3b0676cdd0`.
- The experiment does not expose `capFreeIndex`, object physical address or endpoint rights. It creates no child task/service and grants no device authority. No persistent allocator, IPC, revocation or physical boot is implemented.
- Evidence artifact [17388177650](https://github.com/alexalxandrov/HIOS/actions/runs/50680747218/artifacts/17388177650), SHA-256 `6824439d02ee61cba94c1af8fde9880be29a693bc19f838ce51d521844323683`.
## 2C. Child TCB and CSpace prototype 2 — nine QEMU passes

- Owner approved the bounded experiment on 2026-12-20. Implementation was merged from [feature/child-cspace-one-endpoint](https://github.com/alexalxandrov/HIOS/tree/feature/child-cspace-one-endpoint) by [PR #10](https://github.com/alexalxandrov/HIOS/pull/10); squash commit `62dcf5f431c75de27c3bfcf81f4c10c134728d89`.
- First end-to-end native build and QEMU pass: [run #50](https://github.com/alexalxandrov/HIOS/actions/runs/50683266072). Evidence artifact [17389201316](https://github.com/alexalxandrov/HIOS/actions/runs/50683266072/artifacts/17389201316), SHA-256 `ec04a4be2e9f1378952f011613a952739dc636f9f0f2fadde76b2b7aeac59cea`.
- Live BootInfo reported 92 untyped descriptors and 65,123 empty slots. Three physically distinct RAM untypeds were used: Endpoint source slot 402 / descriptor 81 / sizeBits 11; child CNode source slot 403 / descriptor 82 / sizeBits 12; child TCB source slot 404 / descriptor 83 / sizeBits 13.
- Created one 16-slot child CNode (radix 4, object exponent 9 / 512 bytes) in parent slot 414 and one TCB (generated exponent 11 / 2048 bytes) in parent slot 415.
- CSpace root guard is 60 zero bits; slot 0 is null and slot 1 contains the only minted Endpoint capability. Mint used `seL4_CanWrite`; debug tags were slot0=0, slot1=4. The child sent a zero-word message; parent received label `0x48494f53`, length 0, badge 0, child result 1.
- Negative paths passed: CNode radix zero, device untyped for CNode and TCB, wrong CSpace root, wrong VSpace root and misaligned IPC buffer. Error values matched `seL4_InvalidArgument`, `seL4_IllegalOperation` and `seL4_AlignmentError`.
- Cleanup passed: child suspended, child Endpoint cap deleted, TCB/CNode caps deleted, both source untypeds revoked through `seL4_CNode_Revoke`; both parent destination slots became null and original parent Endpoint remained valid.
- Hardened repeat [run #56](https://github.com/alexalxandrov/HIOS/actions/runs/50683655953) passed CNode insufficient-memory, occupied parent destination and full 16-slot inventory assertions. Evidence artifact [17389327245](https://github.com/alexalxandrov/HIOS/actions/runs/50683655953/artifacts/17389327245), SHA-256 `8b30ef53c2335b1e3d85b679ea12f1f24d95cf4f4e9122308417a91d0162c6dc`. Repeat [run #57](https://github.com/alexalxandrov/HIOS/actions/runs/50683898633) also passed the same hardened matrix. Evidence artifact [17390030247](https://github.com/alexalxandrov/HIOS/actions/runs/50683898633/artifacts/17390030247), SHA-256 `b2c372e078f26448ef9f9cb62f9f1c1961a4495bfd184534079fe0ec7ccdb9a0`. Third hardened repeat [run #58](https://github.com/alexalxandrov/HIOS/actions/runs/50684103223) also passed. Evidence artifact [17389601576](https://github.com/alexalxandrov/HIOS/actions/runs/50684103223/artifacts/17389601576), SHA-256 `6fa57ead7e316d42c2e281f3525b0b79e7a6393772b3723356891a754fab3f46`. Fourth hardened repeat [run #59](https://github.com/alexalxandrov/HIOS/actions/runs/50684325368) also passed. Evidence artifact [17389637791](https://github.com/alexalxandrov/HIOS/actions/runs/50684325368/artifacts/17389637791), SHA-256 `3b967dd03ec84ddf36b718b5c4ad3e18b535e981ed29fd580b85efbd14dfa41f`. Fifth hardened repeat [run #60](https://github.com/alexalxandrov/HIOS/actions/runs/50684508786) also passed. Evidence artifact [17389432503](https://github.com/alexalxandrov/HIOS/actions/runs/50684508786/artifacts/17389432503), SHA-256 `01689ee606da2471ec48e4b1fff8a89a5af5e057c6b41e10121db06acb294537`. Sixth hardened repeat [run #61](https://github.com/alexalxandrov/HIOS/actions/runs/50684702572) also passed. Evidence artifact [17389388900](https://github.com/alexalxandrov/HIOS/actions/runs/50684702572/artifacts/17389388900), SHA-256 `5b8cc1d8dfd0571986b61c0b45e1c305e2d1e07c1f79ee2c50558158496c4f66`. Final PR-head validation [run #63](https://github.com/alexalxandrov/HIOS/actions/runs/50685154973) passed. Evidence artifact [17389069500](https://github.com/alexalxandrov/HIOS/actions/runs/50685154973/artifacts/17389069500), SHA-256 `a50783a0c79ea6a852b0d69057b91bb682eae843c2bfa8a9ff16c53434ded6cd`. Further repeat [run #64](https://github.com/alexalxandrov/HIOS/actions/runs/50685378032) also passed on the same bootstrap source: native build, generated-config checks, Endpoint retype, child IPC, cleanup/revoke, one-capability CSpace invariant and readiness markers all succeeded. Evidence artifact [17389912269](https://github.com/alexalxandrov/HIOS/actions/runs/50685378032/artifacts/17389912269). Post-merge `main` validation [run #66](https://github.com/alexalxandrov/HIOS/actions/runs/50686654407), attempt 2, passed on merge commit `62dcf5f431c75de27c3bfcf81f4c10c134728d89`: native build, generated configuration, ELF checks, QEMU and all Prototype 2 readiness/IPC/cleanup markers succeeded. Artifact [17390671441](https://github.com/alexalxandrov/HIOS/actions/runs/50686654407/artifacts/17390671441). QEMU exited with the workflow's expected 30-second timeout code 124 after the markers were observed; the workflow verified the markers and concluded success.
- Scope boundary: child shares initial VSpace and IPC-buffer mapping; no memory isolation, independent TLS, process model, service manager, stable IPC ABI, device capability, DMA, IOMMU, SMP, UEFI or physical boot is validated. Child entry avoids libc/TLS and uses TLS-independent zero-word IPC.
- TCB-specific insufficient-memory rejection cannot currently be tested: smallest live RAM untyped is 11 bits, equal to the generated TCB object exponent. The CNode path exercises the insufficient-memory error class. Endpoint rights are configured with `seL4_CanWrite`, but the debug cap tag does not introspect rights bits; no separate negative receive-rights syscall test exists.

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

The source audit itself was research-only and predates the root-task prototype. The host-side metadata decoder is still not integrated into the initial task and has not been tested against a captured live BootInfo frame. Prototype 0 reads BootInfo through the seL4 runtime and reports a bounded subset, but does not call the host decoder. No physical boot, EFI/TPM/firmware action or disk modification has been performed.

## 5. Host-side BootInfo decoder

Implemented:
- `tools/hios_bootinfo.py` decodes the classic, non-MCS seL4 17.0.0 x86_64 base BootInfo frame, slot regions, untyped descriptors and extra-data chunk headers. It also parses the x86 MBMMAP payload's byte length and up to 50 fixed 24-byte entries, validates the 20-byte entry payload-size field and rejects 64-bit physical-range overflow.
- The default profile uses the pinned x86_64 4 KiB page layout and the upstream `KernelMaxNumBootinfoUntypedCaps=230` default. A different kernel build must provide a separately reviewed profile.
- `tests/test_hios_bootinfo.py` contains 53 deterministic synthetic positive/negative and property/mutation tests covering frame size, slot ranges, overlaps, untyped descriptor bounds/flags/alignment, malformed extra chunks, x86 memory-map payloads and the host-only untyped inventory model.
- Host Python workflow [run #4](https://github.com/alexalxandrov/HIOS/actions/runs/50672120855) passed after the memory-map parser was added. Host CI [run #31](https://github.com/alexalxandrov/HIOS/actions/runs/50678650004) passed compilation and all 53 tests, including deterministic property/mutation tests and non-mutating untyped inventory policy tests (0.735 seconds). Earlier host run #1 also passed.

Limitations:
- The decoder handles metadata only. It parses the pinned x86 MBMMAP payload; other extra-chunk payloads (ACPI, framebuffer and VBE) remain raw bytes. It does not authenticate or interpret ACPI tables or framebuffer state.
- Synthetic fixtures are not captured from a running seL4 initial task.
- It does not authenticate the boot chain, verify actual CNode slot contents/object types/rights, or delegate capabilities.
- It is not linked into a HIOS root task; no ABI or service authority policy was approved.

The generated profile is now cross-checked in [run #28](https://github.com/alexalxandrov/HIOS/actions/runs/50678294694): `KernelMaxNumBootinfoUntypedCaps=230` and `CONFIG_MAX_NUM_BOOTINFO_UNTYPED_CAPS=230` match, while the live descriptor count is 95. The host-only inventory model in `tools/hios_untyped_inventory.py` is covered by CI [run #31](https://github.com/alexalxandrov/HIOS/actions/runs/50678650004) and post-merge main run [#30](https://github.com/alexalxandrov/HIOS/actions/runs/50678974004); it is not an allocator and never calls a seL4 capability operation. Next, review pinned untyped freeIndex/retype semantics and design a one-object experiment only after the policy is approved.

## 6. Architecture and security guardrails

- HIOS owns its ABI, service manager, driver model, desktop and security policy. Do not wholesale adopt Linux/BSD/NT/QNX/Redox/Genode ABI or subsystems.
- No Docker anywhere in HIOS development or architecture.
- QEMU is allowed only as a disposable development/test emulator, not a runtime/architectural layer.
- Keep ordinary services free of root CNode, untyped, IRQ-control, I/O-port, IOSpace, I/O-page-table, PCI configuration, MMIO and DMA authority.
- Do not assign DMA-capable devices to untrusted drivers. The pinned seL4 release lacks VT-d MSI/MSI-X interrupt remapping; target IOMMU/SMP paths are not qualified.
- UEFI GOP is the initial display direction; no early i915/GPU acceleration.
- Do not touch the owner's Kali installation, disk partitions, EFI variables, bootloader, Secure Boot keys, firmware or TPM without explicit approval and a reviewed recovery path.
- Do not claim hardware validation without an actual, explicitly authorized target-hardware test.

## 7. Next tasks for the next agent

1. **Validate the diagnostic pipeline in run #24** ([Actions](https://github.com/alexalxandrov/HIOS/actions/runs/50748270157)). At 2026-12-21 07:06 UTC it had passed the capacity gate and was installing proof host dependencies. Confirm the pre-proof artifact is uploaded before CRefine starts, then confirm the independent collector uploads run metadata, check annotations and completed-job logs after the proof job ends. Do not claim the instrumentation is complete until both artifacts exist and are inspected. Historical runs #22/#23 remain unexplained.
2. **Prepare a design-only child VSpace/ASID isolation proposal** against the exact pinned seL4 17.0.0 source. Cover x86_64 page-table object hierarchy, ASID pool/control lifecycle, mapping and rights, child code/data/stack/IPC-buffer mapping, fault endpoint, unmap/revoke order, teardown, and rollback after every partial failure. Include explicit source references and avoid assuming that CSpace separation implies memory isolation.
3. Keep `tools/hios_untyped_inventory.py` explicitly host-only. It ranks BootInfo descriptors but cannot inspect the live Untyped free index and is not an allocator.
4. Add a separately reviewed negative syscall test proving the child cannot receive through the `seL4_CanWrite`-only Endpoint cap; `DebugCapIdentify` reports cap type, not rights bits. TCB-specific insufficient-memory rejection remains unavailable in the current BootInfo source-size profile.
5. Define a Prototype 3 acceptance matrix before implementation: parent/child private-page isolation, explicit shared-page allowlist, page permissions/W^X, unmapped-address fault handling, unique ASID, no residual mappings/caps after teardown, frame reuse only after unmap/revoke, and fault-injected rollback at every allocation/map step. Do not start coding until the owner approves the design.
6. Keep ADR-0002 PROPOSED until the design and a later two-service prototype demonstrate independent address spaces, typed IPC, bounded resource usage, fault containment, restart generations and capability revocation.

## 8. Workflow editing caution

The proof workflow's push filter includes both the workflow file and `tools/verify-sel4-source-lock.sh`. A change to either path triggers a new 5-hour workflow run. The workflow uses `cancel-in-progress: true` within its concurrency group. Check active run groups before editing either path. Documentation-only updates do not trigger this workflow.

Update this status file whenever any active run changes state, a major validation gate changes, or an agent completes a task that materially changes the handoff.
