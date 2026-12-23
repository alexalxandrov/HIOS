## 2026-12-23 — Second physical attempt reaches GRUB handoff; post-handoff remains unobservable

- Owner-reported output now reaches `HIOS_GRUB_SERIAL_UNAVAILABLE_USING_CONSOLE`, `HIOS_GRUB_ROOT_FOUND`, `HIOS_GRUB_KERNEL_LOADED`, `HIOS_GRUB_MODULE_LOADED` and `HIOS_GRUB_BOOT_HANDOFF_BEGIN`. This confirms GRUB's search and both file-load stages; the previous COM0 warning is followed by a successful console fallback.
- The display then appeared stalled. Owner also reported that the USB flash drive disconnected/stopped being detected; the exact observation is not yet specified.
- **Do not claim seL4 entry or HIOS boot.** The last physical marker is immediately before GRUB's `boot` command. The current root task writes its framebuffer banner only after BootInfo validation and runtime experiments; earlier progress is emitted through the kernel debug port (hosted log: `0x3f8`) and root-task stdout, which may not be visible on a laptop with no usable COM port.
- The first-boot profile intentionally has no xHCI/USB-storage driver. GRUB loads kernel and root-task module into memory before handoff, so the flash is not needed after `boot`; loss of USB activity/detection alone is not proof of a crash.
- Next implementation task: add a bounded, distinct early framebuffer progress marker after safe root-task BootInfo/framebuffer validation, preserve `HIOS_PC_BOOTED` as the final acceptance marker, and add visual stage checkpoints. Re-run matching QEMU + 10× OVMF tests before considering another physical boot.
- No repeat physical attempt is authorized by this observation. Keep internal BC511/Kali, EFI NVRAM/BootOrder, Secure Boot keys/settings and firmware untouched. See [full physical observations and diagnostic limits](research/HIOS-FIRST-BOOT-OBSERVATIONS.md).

## 2026-12-23 — Corrected UEFI boot-chain candidate passes hosted validation

- On exact feature SHA `0bc468001df18cc713411c9b8877dccf3e678219`, bootstrap/QEMU [#239](https://github.com/alexalxandrov/HIOS/actions/runs/51378466228) and GRUB2 UEFI/OVMF [#54](https://github.com/alexalxandrov/HIOS/actions/runs/51378466234) both completed **success** on the same commit. QEMU: **10/10** independent cold runs passed ADR-0007 runtime checks. OVMF: **10/10** cold runs passed UEFI → GRUB2 → Multiboot2 → seL4 → HIOS and GOP banner readback.
- The OVMF artifact [17681942333](https://github.com/alexalxandrov/HIOS/actions/runs/51378466234/artifacts/17681942333) was downloaded and independently checked. ZIP SHA-256: `e22dd9d09cd5d43da8ad5abc9c6fc35a6027006756fd5c10fd31185959ab6f57`. All ten retained serial logs contain `HIOS_GRUB_UEFI_ENTRY`, `HIOS_BOOTSTRAP_READY` and `HIOS_PC_BOOTED`; all ten report GOP banner pixel readback.
- Candidate disk image: 128 MiB; SHA-256 `a1c802725b7fed378e7d21dfb6c5dd5a179b9204a2f45666f83594a3882a35a4`. GPT header and partition-entry CRCs validate; the image contains an EFI System Partition named `HIOSBOOT` with FAT32.
- **Physical HIOS boot remains NOT YET VERIFIED.** The earlier laptop test stopped at `HIOS_GRUB_UEFI_ENTRY`, after which Kali booted successfully. The new hosted image has not been written to USB.
- Next physical gate: refresh the read-only Target 001 hardware inventory on the actual HP EliteBook, review the recovery path, re-identify the external Transcend device, then use only the one-time Boot Menu. No changes to internal storage, EFI NVRAM/BootOrder, Secure Boot settings/keys or firmware.
- The generated candidate is unsigned developer-mode test media, not a Secure Boot installer. Detailed evidence and limits: [first-boot observations](research/HIOS-FIRST-BOOT-OBSERVATIONS.md).

## 2026-12-23 — GRUB early/normal configuration split

- Run [#51](https://github.com/alexalxandrov/HIOS/actions/runs/51377622775) showed that embedding normal.mod alone does not make if/else/fi available inside the grub-mkimage -c early configuration. It is executed before normal mode; the serial and branch markers in that run are not valid branch evidence because the parser reported unknown control-flow commands.
- Corrected architecture now keeps the embedded grub-early.cfg to filesystem search plus prefix assignment, then places the full conditional script at ESP path /boot/grub/grub.cfg, which is loaded by GRUB normal mode. The change is on the feature branch; implementation commits: [5a5bc89](https://github.com/alexalxandrov/HIOS/commit/5a5bc89df62295c00a84d66b666b32c06073a926), [08c2246](https://github.com/alexalxandrov/HIOS/commit/08c2246f62d399ce59b0daa816ec3a14fe5dd099), [0bc4680](https://github.com/alexalxandrov/HIOS/commit/0bc468001df18cc713411c9b8877dccf3e678219).
- Matching bootstrap/QEMU [#239](https://github.com/alexalxandrov/HIOS/actions/runs/51378466228) and UEFI/OVMF [#54](https://github.com/alexalxandrov/HIOS/actions/runs/51378466234) were in progress at this update. No green OVMF result or physical-boot authorization is claimed.
- Transcend retains the previous image. No new image has been written, and no internal disk, UEFI NVRAM/BootOrder, Secure Boot setting/key or firmware has been changed.
- Details and evidence boundaries: [HIOS-FIRST-BOOT-OBSERVATIONS.md](research/HIOS-FIRST-BOOT-OBSERVATIONS.md).

## 2026-12-23 — GRUB embedded-script parser correction

- Hosted diagnostic run #49 exposed that the embedded GRUB EFI image did not accept comment lines in the initial configuration and fell into rescue without embedded `normal.mod`. Run #50 then showed that the script's `if/else/fi` statements were not registered, so branch bodies executed unconditionally; the OVMF test did not reach `HIOS_PC_BOOTED`.
- The feature branch now has commit [6279927](https://github.com/alexalxandrov/HIOS/commit/6279927eeab0db00948635311f4b7d8e2cbf9009), which checks and embeds GRUB's `normal.mod` module to provide script control-flow commands. QEMU [#236](https://github.com/alexalxandrov/HIOS/actions/runs/51377622522) and OVMF [#51](https://github.com/alexalxandrov/HIOS/actions/runs/51377622775) were still running when this update was recorded.
- **No new image has been approved for physical use or written to USB.** The Transcend retains the earlier test image. Do not repeat the physical attempt until matching QEMU and OVMF runs pass and a fresh image is verified.
- Detailed evidence and exact log conclusions: [HIOS-FIRST-BOOT-OBSERVATIONS.md](research/HIOS-FIRST-BOOT-OBSERVATIONS.md).

## 2026-12-23 — Physical HIOS stall and Kali recovery

- Follow-up to the first physical attempt: the owner reports the screen remained stuck at `HIOS_GRUB_UEFI_ENTRY`; afterward, Kali successfully booted on the laptop.
- This confirms that the existing Kali boot path remained usable after the HIOS test. It does **not** establish kernel handoff, seL4 entry, `HIOS_PC_BOOTED`, or full first-boot acceptance.
- No additional physical HIOS attempt is implied or authorized by this recovery result. Before another attempt, inspect the diagnostic candidate and its completed hosted checks, refresh the read-only target inventory, and preserve the existing recovery constraints.
- Verbatim sequence and evidence boundaries: [HIOS-FIRST-BOOT-OBSERVATIONS.md](research/HIOS-FIRST-BOOT-OBSERVATIONS.md).

## 2026-12-23 — hosted UEFI first-boot path reached (physical boot still gated)

- **First physical-device observation:** owner-reported boot output reached `HIOS_GRUB_UEFI_ENTRY`; GRUB also reported missing `com0` / `serial` terminal. This establishes UEFI → GRUB EFI entry only, not seL4/HIOS kernel entry or `HIOS_PC_BOOTED`. Verbatim output and diagnostic boundary: [HIOS-FIRST-BOOT-OBSERVATIONS.md](research/HIOS-FIRST-BOOT-OBSERVATIONS.md).
- Follow-up: the owner reports the screen remains stuck at `HIOS_GRUB_UEFI_ENTRY`. The embedded GRUB script next runs the `search` command, then `multiboot2`, `module2` and `boot`; the exact failing stage is not yet isolated. Diagnostic candidate commit `aec60e488e1ddfc6fee97bd2ff677cda01e3404e` passed bootstrap/QEMU run #233 but its UEFI image build failed because `exit.mod` is not present in the installed GRUB module set; OVMF was not run. Corrected candidate `75cc1c1af07028f0b900fd16d89721b289bf0f75` uses GRUB's `halt` module and adds `grub-script-check`; its bootstrap/QEMU run #234 and UEFI/OVMF run #49 are in progress. Do not use a rebuilt image until both workflows are checked.

- Current candidate branch: `feature/persistent-supervisor-tcb-prototype`, commit `fb77ccc450cb8dc8e46c44d81ade5d0a79c6d62e`. No changes from this branch have been merged to `main`.
- Native build, kernel/root-task evidence, freestanding child ELF validation and generated BootInfo configuration passed. Bootstrap/QEMU [run #51367425945](https://github.com/alexalxandrov/HIOS/actions/runs/51367425945) passed **10/10 independent cold boots**, including separate child VSpace/ASID, private-memory access fault, stack guard-page fault at `0x7ef000`, W^X/NX checks, cleanup/ASID release, the resident supervisor readiness marker and NX-disabled fail-closed validation. Evidence artifact [17677177078](https://github.com/alexalxandrov/HIOS/actions/runs/51367425945/artifacts/17677177078).
- The matching GRUB2 UEFI/Multiboot2 → seL4 → HIOS path passed in OVMF [run #51367425903](https://github.com/alexalxandrov/HIOS/actions/runs/51367425903), also **10/10 independent cold boots**, on the exact same commit and QEMU artifact. It validated ACPI RSDT/MADT, non-overlapping kernel/module placement, NX, the resident supervisor marker, GOP framebuffer mapping and 84×7 banner-pixel readback before `HIOS_PC_BOOTED`. Evidence artifact [17677597719](https://github.com/alexalxandrov/HIOS/actions/runs/51367425903/artifacts/17677597719).
- The generated removable GPT/FAT32 image is 128 MiB with SHA-256 `f8af50c1d37304060db355fa72ad7ae7213474dca896f8b2acac5f31484d659f`. This is an **unsigned developer-mode OVMF test image**. It does not qualify Secure Boot, signed boot, TPM measurement, anti-rollback or Target 001 firmware.
- The persistent supervisor prototype has a separate TCB/CSpace/VSpace/ASID and a resident request loop, but it has only the prototype endpoint protocol; service creation/lifecycle is still orchestrated by the bootstrap. The tested server/client workloads are not yet the final logging and system-control/health services required by the physical first-boot definition. Do not overstate this as a completed production service manager.
- **First physical attempt observed; HIOS first-boot acceptance remains NOT PASSED.** The owner-reported attempt reached `HIOS_GRUB_UEFI_ENTRY` only; no evidence yet confirms Multiboot2 handoff, seL4 entry, physical BootInfo validation or `HIOS_PC_BOOTED`. Before any further attempt: refresh the read-only Target 001 inventory; review current firmware/Secure Boot state; resolve the GRUB serial-console diagnostics; close the remaining service and recovery gates; and confirm the current recovery path. Do not change the internal BC511/Kali installation, EFI NVRAM/BootOrder, Secure Boot settings/keys or firmware.

# HIOS engineering status and agent handoff

## 2026-12-22 — VSpace/ASID design gate and hosted proof result

- Hosted full X64 verification run [#51075056706](https://github.com/alexalxandrov/HIOS/actions/runs/51075056706) is **completed / failure**. ASpec, AInvs, CorresK, BaseRefine, Refine and AutoCorres passed. CBaseRefine was stopped by the workflow memory guard; CRefine and final upstream regression were skipped. No CBaseRefine heap/checkpoint was produced. This is a resource/runtime stop, not a theorem failure. Evidence artifact: [17593117440](https://github.com/alexalxandrov/HIOS/actions/runs/51075056706/artifacts/17593117440).
- The next HIOS service-isolation gate is distinct VSpace/ASID construction. Prototype 2 remains CSpace-only; parent and child share VSpace and IPC buffer.
- Proposed ADR-0007 and its detailed design are on branch `feature/vspace-asid-design`: [ADR-0007](adr/0007-vspace-asid-isolation.md), [HIOS-VSPACE-ASID-ISOLATION-DESIGN.md](research/HIOS-VSPACE-ASID-ISOLATION-DESIGN.md).
- Pinned seL4 implementation audit confirms: reuse of the initial ASID pool (slot 6) is preferred for one child; Assign selects the first free ASID; final PML4-cap deletion clears one ASID, while final ASID-pool-cap deletion invalidates the entire pool; new PML4 objects automatically copy kernel-global high-half mappings; and PageTable unmap can require revocation of derived caps. Non-MCS fault delivery resolves the fault CPtr in the child CSpace and requires an Endpoint with CanSend plus CanGrant or CanGrantReply.
- The QEMU evidence workflow now retains exact linked root-task ELF, kernel ELF, boot-module image, readelf output and hashes. [Run #69](https://github.com/alexalxandrov/HIOS/actions/runs/51169826114) passed native build, artifact capture and existing Prototype 2 QEMU checks. Artifact [17595156488](https://github.com/alexalxandrov/HIOS/actions/runs/51169826114/artifacts/17595156488), ZIP SHA-256 `2d074d2aa4b4e6ba9d10a2d3d16642da73c48db7404c9760eed642197617dbe2`. The exact root-task ELF has TLS, a large BSS and an RWE GNU_STACK declaration; it is unsuitable as a child image. The design now recommends a separate freestanding child ELF without libc/TLS/relocations and with explicit R-X/R--/R-W segments. Run #70 passed QEMU but its checksum manifest contained runner-absolute paths; independent extraction verification caught this. Run #71 then failed during checksum capture because of shell escaping, before the QEMU step. Run #73 reruns the explicit relative-file checksum list with in-run verification.
- **Implementation is deliberately gated:** ADR-0007 remains PROPOSED. Remaining design work is fixed user virtual layout, dedicated child payload build, explicit fault endpoint/reply policy and complete cap-safe teardown. Owner must explicitly accept ADR-0007 before VSpace code changes. No implementation or memory-isolation claim is made yet.
- No local machine, Docker, physical hardware, firmware or disk was used or changed.



Last checked: **2026-12-21 14:52 UTC**  
Repository: [alexalxandrov/HIOS](https://github.com/alexalxandrov/HIOS)  
Current `main` HEAD: `052b8c6f58ec221f175e684e07de8c3a344158c4`.  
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

### Run #27 — staged CBaseRefine attempt: runner lost

[Run #27](https://github.com/alexalxandrov/HIOS/actions/runs/50808085847) started on merge commit `9aa9d1e5bc5dfd4ab0844df31dfa397ce8f0a727` at **2026-12-21 13:11:15 UTC**. The push event selected the default `cbase` stage.

Infrastructure and pre-proof stages passed:
- Runner capacity gate, host dependencies, pinned Python dependencies and exact manifest sync.
- Isabelle path resolution and restore of pinned Isabelle/HOL baseline cache.
- Isabelle 2025-2 initialization, C parser generation and proof-aligned X64 CSpec build/assertions.
- Pre-proof evidence artifact uploaded: `sel4-17.0.0-x64-crefine-preproof` (178,036 bytes).
- Exact CBaseRefine checkpoint restore/verification was skipped, as expected for the initial `cbase` run.

**Proof progress supplied from live runner telemetry at 2026-12-21 13:52:53 UTC:**
- Runner reported `23:40 elapsed time, 0:39:02 cpu time, factor 1.65`.
- `CKernel` completed successfully: 23:43 real, 40:13 CPU, `14.64GB`.
- `CSpec` was actively executing. `CSpec.Substitute` reached 100% (36.797s cumulated time), and `shared_types_defs`, `structures_defs`, and `shared_types_proofs` had begun.
- Repeated `local_setup` command durations around 28–32 seconds were followed by theory progress; the supplied snapshot shows work, not a deadlock.

**Final result at 2026-12-21 14:38:36 UTC: job failed because the GitHub-hosted runner lost communication with the server.** The check-run annotation states: “The hosted runner lost communication with the server.” It lists process termination, CPU/memory starvation and blocked network access as possible causes; it does not identify which one occurred. The proof-step logs and workflow log archive returned HTTP 404 after the runner loss, so no final Isabelle error, OOM-killer record or last-theory line is available.

**Memory finding:** `14.64GB` is not a heap-file size. In the pinned l4v regression runner, test memory is read from `memusage.process_poller` and formatted as bytes divided by `1024^3`; the pinned `memusage.py` samples proportional-set-size (PSS) for the test process and its children. Thus the `CKernel` test reached about **14.64 GiB peak process-tree PSS**. The pre-proof capacity snapshot shows 16,367,496 KiB total RAM and 15,465,492 KiB available (about 15.61 GiB total / 14.75 GiB available), with 88,943,100 KiB free filesystem space. This places the measured CKernel peak close to the runner's available-RAM budget and makes memory pressure the leading explanation for the later runner communication loss, but the unavailable final telemetry means an actual OOM kill is **not proven**.

No successful `CBaseRefine` session completion, no `.hios-cbase-refine-checkpoint` marker or heap checkpoint, and no `CRefine` run resulted. This is an infrastructure/runner failure, not evidence that a seL4 theorem failed. Do not retry this workload on the same 16-GiB hosted runner. The next attempt needs a runner with substantially more RAM (32 GiB is a practical minimum to test; 64 GiB provides safer headroom) and telemetry retained outside the proof runner if possible. A complete `CBaseRefine` session is still required before moving to `CRefine`.

### Next attempt — dedicated 64-GiB-class self-hosted runner

The self-hosted proof-runner change was merged by [PR #14](https://github.com/alexalxandrov/HIOS/pull/14) at commit `052b8c6f58ec221f175e684e07de8c3a344158c4`.

Validation:
- [PR lint run #50826565774](https://github.com/alexalxandrov/HIOS/actions/runs/50826565774): actionlint passed. The proof runner and diagnostic collector were skipped on the PR as intended.
- [PR host-side Python tests #50826566221](https://github.com/alexalxandrov/HIOS/actions/runs/50826566221): passed.
- `bash -n tools/provision-sel4-proof-host.sh`: passed locally.
- Post-merge host-side Python tests [run #50826742277](https://github.com/alexalxandrov/HIOS/actions/runs/50826742277): passed.

Merged workflow contract:
- Proof execution is manual-only and restricted to `workflow_dispatch` on `refs/heads/main`; workflow edits and pushes do not automatically queue a proof job.
- The proof job targets `[self-hosted, linux, x64, hios-proof-64gb]`.
- Job timeout is **1080 minutes (18 hours)**. GitHub's documented self-hosted job execution ceiling is five days; the selected timeout stays below the 24-hour `GITHUB_TOKEN` lifetime caveat.
- Capacity gate requires at least 58 GiB total RAM, 54 GiB initially available, 16 logical CPU threads and 80 GiB free workspace disk.
- Host dependencies are provisioned once via `tools/provision-sel4-proof-host.sh`; the workflow verifies them rather than running privileged package installation during proof execution.
- Per-minute telemetry records memory/CPU/I/O PSI, cgroup memory and CPU counters, RAM, disk, uptime and top processes.
- `.github/actionlint.yaml` declares the custom `hios-proof-64gb` runner label for workflow linting.

Security constraint: HIOS is a public repository. The proof job never runs for pull requests; PRs use only the standard hosted lint job. The runbook requires an ephemeral, disposable VM dedicated to HIOS, without personal credentials or private-network access. Do not use a persistent personal workstation as a public-repository runner.

Runbook: [`docs/SEL4-PROOF-RUNNER.md`](SEL4-PROOF-RUNNER.md). **The next proof has not been launched:** GitHub needs an online self-hosted runner registered with the exact custom label. Once registered, manually dispatch `cbase` on `main`; after a successful checkpoint, register another ephemeral runner and dispatch `crefine`.


## 5. Proof timeout policy — merged via PR #15

[PR #15](https://github.com/alexalxandrov/HIOS/pull/15) was merged on **2026-12-21** as commit [`841aacd`](https://github.com/alexalxandrov/HIOS/commit/841aacd2212c4d78dfeb0a583e6b4c0b6a5a7e3f). This fixes two independent timeout layers:

- GitHub Actions proof job wall timeout: **21 hours** (`timeout-minutes: 1260`).
- Pinned l4v regression invocation uses `--scale-timeouts 2.0`: the upstream `CBaseRefine` budget rises from 8 to **16 CPU-hours**, and `CRefine` from 10 to **20 CPU-hours**. The original pinned l4v source and theorem scope are unchanged.
- The 21-hour job limit remains below the 24-hour GitHub token lifetime caveat for post-job cache/artifact operations.
- The workflow remains manual-only on `main`; proof execution requires the dedicated 64-GiB-class ephemeral runner and will not fall back to a GitHub-hosted runner.

Validation: [PR workflow run #50827879958](https://github.com/alexalxandrov/HIOS/actions/runs/50827879958) passed actionlint; the updated proof invocation shell block passed `bash -n`.

**No proof was launched by this merge.** The remaining infrastructure step is to provision and register an ephemeral Ubuntu 24.04 x86_64 runner with labels `self-hosted, linux, x64, hios-proof-64gb`. Only then manually dispatch `cbase` on `main`.


## 6. Free GitHub-hosted X64 proof calibration — PR #16 merged

[PR #16](https://github.com/alexalxandrov/HIOS/pull/16) was merged on **2026-12-21** as commit [`345729a`](https://github.com/alexalxandrov/HIOS/commit/345729a75c969e1c5862e6ded0dc3d7bde014c79). It adds `.github/workflows/sel4-17.0.0-x64-hosted-calibration.yml` without changing the primary self-hosted proof workflow.

Purpose: test whether the standard public-repository GitHub-hosted runner can safely build pinned prerequisite sessions using reduced Isabelle parallelism. Public repositories can use standard GitHub-hosted runners without Actions compute charges; each hosted job is still capped at six hours. The calibration uses:
- `ubuntu-24.04`, `timeout-minutes: 360`.
- `ISABELLE_BUILD_OPTS="-j1 -o threads=2"`, including the initial HOL bootstrap command.
- Manual-only stages `ckernel` then `cspec`, each stopping at a completed Isabelle heap boundary.
- Exact seL4 17.0.0 manifest, l4v, kernel and Isabelle commits; X64, Fastpath OFF, IOMMU OFF, one node and nehalem remain unchanged.
- Per-minute memory, cgroup, PSI, CPU and disk telemetry.
- SHA-256 marker validation before restoring the CKernel heap for the CSpec stage.

Validation: PR check [run #50831307107](https://github.com/alexalxandrov/HIOS/actions/runs/50831307107) passed actionlint. The PR did not start a proof. Both manual calibration stages were subsequently completed: CKernel in Run #4 and CSpec in Run #5 (details in Section 7).

Important storage constraint: the default Actions cache allowance is 10 GB per repository and unused entries are removed after seven days. The current calibration saves complete Isabelle component/heap directories at each completed stage; it records their directory sizes, but cache upload/eviction is still a possible blocker. Do not increase cache storage beyond the included 10 GB; no paid storage is authorized.

The workflow remains available under **Actions → seL4 17.0.0 X64 hosted-runner calibration**. The prescribed `ckernel` → `cspec` sequence completed successfully in Runs #4 and #5. This is prerequisite-session evidence, not completion of the refinement proof.

**Safe split points:** complete Isabelle sessions only. In the pinned graph, `CBaseRefine` depends on `CSpec`, `Refine` and `AutoCorres`; splitting a theory mid-run is not a valid resume mechanism. The follow-on workflow in Section 7 stages these parent sessions separately and preserves their exact heaps/configuration.

## 7. Hosted X64 CRefine continuation — 2026-12-21

The free public-repository calibration has now completed both prerequisite stages on the exact pinned source/configuration:

- [Hosted calibration Run #4](https://github.com/alexalxandrov/HIOS/actions/runs/50832770034): the `CKernel` Isabelle session completed, its heap checkpoint was SHA-256 recorded, and the cache save succeeded.
- [Hosted calibration Run #5](https://github.com/alexalxandrov/HIOS/actions/runs/50849988793): the workflow restored and verified the exact `CKernel` parent heap, completed `CSpec`, and saved its heap/cache. The regression test reported 16:07 real, 31:06 CPU and 11.73 GiB peak process-tree memory.

These results establish that the split `CKernel` → `CSpec` checkpoint workflow works. **They do not establish completion of `CBaseRefine` or `CRefine`.** The original 16-GiB hosted-runner monolithic attempt remains unsuitable: Run #24 hit its five-hour wall limit while still working through the `Refine` dependency graph.

### Follow-on path — per-session hosted checkpoints

The separate manual-only workflow `.github/workflows/sel4-17.0.0-x64-hosted-refinement.yml` was added by [PR #18](https://github.com/alexalxandrov/HIOS/pull/18), merged on 2026-12-21 as commit [`49064a1`](https://github.com/alexalxandrov/HIOS/commit/49064a11874f669876e8c16032dd687304b5f863):

`CSpec → ASpec → AInvs → CorresK → BaseRefine → Refine → AutoCorres → CBaseRefine → CRefine`

Each dispatch requests one complete Isabelle session, saves its heap plus an exact source/configuration marker and SHA-256, and the next dispatch refuses to continue unless the parent cache and heap hash verify. `ASpec` keeps the upstream regression prerequisites for generated specification inputs; `CorresK` and `AutoCorres` are built as individual Isabelle sessions; `CBaseRefine` retains the upstream C parser/Haskell translator prerequisite chain. All previously completed parent sessions are expected to be restored from the rolling cache rather than rebuilt.

The merged workflow uses the standard `ubuntu-24.04` public hosted runner with the six-hour Actions job cap, the same pinned Isabelle 2025-2/l4v/kernel/manifest commits and X64 slowpath proof-aligned configuration, and `ISABELLE_BUILD_OPTS="-j1 -o threads=2"`. A memory guard stops the isolated proof process group if `MemAvailable` stays below 768 MiB for three consecutive one-minute samples. Such a stop is an infrastructure/resource stop, not a theorem failure; it saves no checkpoint.

Cache constraints remain strict: GitHub Actions cache is limited to 10 GB per repository and unused entries expire after seven days. The staged chain may fail closed if GitHub evicts the parent checkpoint or the heap set grows beyond the free quota. Do not enable paid storage or use a personal workstation as a public-repository runner.

The workflow is available under **Actions → seL4 17.0.0 X64 hosted refinement stages** and is manual-only on `main`; PR checks validate workflow syntax only and do not start a proof. No `ASpec`, `AInvs`, `CorresK`, `BaseRefine`, `Refine`, `AutoCorres`, `CBaseRefine` or `CRefine` result is claimed until an individual run finishes successfully and its checkpoint is verified. No local machine or running local AI process is part of this execution path.


### CorresK hosted stage — Run #6 diagnosis and CI correction

[Run #6](https://github.com/alexalxandrov/HIOS/actions/runs/50872486061) was manually dispatched for `corresk` on 2026-12-21 at 18:44:22 UTC. The exact AInvs parent cache was restored successfully and its marker/source/configuration/heap SHA-256 checks passed. Isabelle then failed while loading generated prerequisite theories, before the CorresK proof theories could be checked: `spec/design/API_H.thy`, `spec/design/X64/ArchIntermediate_H.thy`, `spec/machine/X64/MachineTypes.thy`, `spec/machine/X64/Kernel_Config.thy` and ASpec document inputs were absent from the fresh job workspace. The rolling Actions cache contains Isabelle components and heaps, not these generated working-tree files. The cgroup reported `oom_kill=0`; the memory guard did not trigger. This is a hosted-workflow preparation failure, **not a theorem failure**; no CorresK checkpoint was created.

The correction in [PR #19](https://github.com/alexalxandrov/HIOS/pull/19) adds a CorresK-only prerequisite step that runs the pinned upstream `make -C spec ASpec-files ExecSpec` target. `ExecSpec` depends on `design-spec`, which in turn regenerates `c-config`/Haskell-generated X64 design and machine inputs. The step asserts the formerly missing files and captures `corresk-prerequisites.log` as evidence. The CorresK target and exact AInvs parent checkpoint remain unchanged. The corrected workflow passed actionlint in [PR run #8](https://github.com/alexalxandrov/HIOS/actions/runs/50878300029); the proof job was skipped on the PR as intended. **CorresK has not yet been rerun with this correction.**


### Full X64 verification pipeline

A single end-to-end GitHub Actions workflow, `.github/workflows/sel4-17.0.0-x64-full-verification.yml`, now chains the per-stage runner as nine sequential jobs:

`ASpec → AInvs → CorresK → BaseRefine → Refine → AutoCorres → CBaseRefine → CRefine → upstream X64 regression suite`.

The CorresK job uses the upstream `make -C spec ASpec-files ExecSpec` preparation so generated Haskell/design/machine theories and the ExecSpec heap exist in the fresh job workspace. CRefine now saves a verified cache for the final regression job. The final job runs the upstream `L4V_ARCH=X64 ./run_tests` suite and uploads JUnit/log evidence. The upstream wrapper applies its X64 exclusions, so the report means all tests supported by that pinned X64 test configuration passed—not every proof session available on other architectures.

The full workflow is triggered manually or by a push to `main` that changes either of these workflow files. Each stage gets a separate standard `ubuntu-24.04` hosted job with a six-hour maximum, so the overall workflow can span multiple jobs and more than six hours. It does not use the local workstation, Docker, paid runners, or the local AI model. The cache remains subject to GitHub's free storage/eviction policy; a missing exact parent checkpoint fails closed.

A green end-to-end run will establish the selected seL4 17.0.0 X64 formal-proof and upstream regression scope only. It is not, by itself, a HIOS OS image build, hardware boot test, binary verification, or full-HIOS verification. Those remain distinct follow-on acceptance steps.


## ADR-0007 owner decision — 2026-12-22

The project owner explicitly accepted [ADR-0007](adr/0007-vspace-asid-isolation.md) on 2026-12-22. The accepted scope is the first isolated child process on the pinned seL4 17.0.0 X64 single-core classic non-MCS profile: distinct CSpace and VSpace/ASID, private code/data/stack/IPC-buffer frames, one explicitly shared test frame, constrained Endpoint delegation, fault-path tests, and capability-safe cleanup. No permanent ABI, allocator, service manager, SMP, DMA/IOMMU, driver, physical boot or hardware qualification is accepted by this decision.

The owner decision is reflected in the ADR status and ADR register on the VSpace design branch. The design PR's hosted validation run #73 passed, including native build, evidence capture, and disposable QEMU Prototype 2 regression: https://github.com/alexalxandrov/HIOS/actions/runs/51171272676. The regression still proves only the existing shared-VSpace/CSpace prototype, not the newly accepted memory-isolation experiment. Implementation starts after this design PR is merged.
