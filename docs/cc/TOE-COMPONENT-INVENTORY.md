# HIOS Common Criteria — preliminary TOE component inventory

- Status: **PRELIMINARY / NOT COMPLETE / NOT EVALUATOR-APPROVED**
- Repository: `alexalxandrov/HIOS`
- Exact source baseline: `main` commit `7d6edf11b903fc5a682065bba693afb9c9e9397c`
- Tree observation: 129 tracked blob files at this commit.
- Target: whole HIOS software stack; first intended operational environment: HP EliteBook x360 1030 G4, x86_64, UEFI.
- Created: 2026-12-24.
- This is an inventory of what exists in the repository plus a separate description of planned TOE elements. It is not a declaration that every listed element is mature or that the whole OS currently exists.

## 1. Boundary model

The intended TOE is the complete HIOS operating-system product and its security-relevant software delivered as one evaluated configuration. The intended boundary includes, when implemented and delivered as part of HIOS:

1. HIOS boot-chain software and configuration, including the HIOS-controlled loader and handoff components.
2. The selected standalone seL4 kernel, exact build configuration and HIOS-required kernel/API patches.
3. HIOS bootstrap/initial task, system manager, service lifecycle and capability policy.
4. All HIOS privileged and unprivileged system services, IPC contracts, libraries and runtimes.
5. Device manager, drivers, storage/filesystem, network, graphics/input, audio, power and platform services included in the product.
6. Security policy, identity/authentication, audit/logging, cryptographic/key-management, quarantine/content handling and integrity enforcement services.
7. Installer, package manager, update/rollback and recovery software when delivered as part of the HIOS product.
8. Desktop shell and included applications that are security-relevant or receive elevated authority. Ordinary user applications may be outside the TOE only if the ST defines that boundary and the scheme/lab accepts it.
9. Security-relevant configuration, policy files, generated metadata and default settings needed to reproduce the evaluated configuration.

The build host, source repository hosting service, CI provider, development compiler/toolchain and evaluator tools are not runtime TOE components by default. They remain important development/configuration-management and supply-chain assurance subjects. If HIOS installer compiles the installed system on the target, the compiler/bootstrap chain and build sandbox may become part of the evaluated delivery/install process and must be explicitly scoped.

## 2. Operational environment (OE), not silently trusted

The following are external to the HIOS software TOE in this preliminary model, but their assumptions must be stated and tested:

- HP EliteBook x360 1030 G4 hardware: CPU, chipset/PCH, RAM, NVMe, GPU, Wi-Fi, LTE, Thunderbolt, USB, audio, sensors and peripherals.
- System firmware/UEFI, option ROMs, embedded controller and vendor firmware, unless a later scheme-specific boundary deliberately includes an independently evaluated component.
- TPM 2.0 and hardware security features, if actually used.
- Physical environment, user/admin, external network, removable media and external update/repository infrastructure.
- Hardware/firmware trust, availability, correctness and physical attack assumptions.

The Target 001 inventory is a sanitized Linux/Kali observation, not proof of HIOS hardware support. In particular, Secure Boot was reported disabled at inventory time; the current HIOS UEFI image is described in project records as unsigned/not Secure Boot qualified; seL4 17.0.0's documented x86 VT-d/IOMMU and MSI/MSI-X interrupt-remapping limitations are material blockers. Do not assert TPM measured boot, IOMMU isolation, Secure Boot, DMA safety, SMP assurance or firmware integrity without target-specific HIOS evidence.

## 3. Implemented repository elements (inventory, not readiness endorsement)

| Group | Repository path | Bytes | Blob SHA-1 | Audit status at exact baseline |
|---|---|---:|---|---|
| CI/workflows | `.github/actionlint.yaml` | 123 | `adce7590c0b65c6aca1ee7a4a5a944cb0887efa6` | NOT REVIEWED / not mapped in audit ledger |
| CI/workflows | `.github/workflows/hios-bootstrap-qemu.yml` | 27852 | `e0b691328e267ed12134ef5e838573a51f15af87` | NOT REVIEWED / not mapped in audit ledger |
| CI/workflows | `.github/workflows/hios-uefi-grub-ovmf.yml` | 36985 | `a1368fae47dfb13c3f55d1ae6d02cc9a122aeed8` | NOT REVIEWED / not mapped in audit ledger |
| CI/workflows | `.github/workflows/python-tests.yml` | 4398 | `e77eedf44c4aa34c55ca62b7ae13126a818082c9` | NOT REVIEWED / not mapped in audit ledger |
| CI/workflows | `.github/workflows/sel4-17.0.0-smoke.yml` | 4312 | `8b1aef01d9931ddcc28cf121a687bda37ad008a7` | NOT REVIEWED / not mapped in audit ledger |
| CI/workflows | `.github/workflows/sel4-17.0.0-x64-crefine.yml` | 34294 | `744b41b74245c618276fe60227a11e37ec3e77a2` | NOT REVIEWED / not mapped in audit ledger |
| CI/workflows | `.github/workflows/sel4-17.0.0-x64-full-verification.yml` | 1817 | `2c9914379c3e5cd6898fa07c9ce311dc880b01d9` | NOT REVIEWED / not mapped in audit ledger |
| CI/workflows | `.github/workflows/sel4-17.0.0-x64-hosted-calibration.yml` | 18363 | `c85782240ff38742dacaae3c9d9c744aff0515e6` | NOT REVIEWED / not mapped in audit ledger |
| CI/workflows | `.github/workflows/sel4-17.0.0-x64-hosted-refinement.yml` | 39731 | `df2621ce6be7e656f4bfffc06b2fbfb51c7ca7fa` | NOT REVIEWED / not mapped in audit ledger |
| CI/workflows | `.github/workflows/sel4-17.0.0-x64-proof-scope.yml` | 6501 | `7eaf6bfda52ebf4543ccab1f5bab028bea26b343` | NOT REVIEWED / not mapped in audit ledger |
| Repository root | `.gitignore` | 527 | `4a78aa4bb22cf057dd472a711c5202fd54c7f13b` | NOT REVIEWED / not mapped in audit ledger |
| Repository root | `AGENTS.md` | 9753 | `8b6eb5e50d7db75c4ef30d677fdd5b4a5534aa14` | NOT REVIEWED / not mapped in audit ledger |
| Repository root | `README.md` | 16123 | `56a075a143777bcae3aa0ac1764783e1bf5d2e7f` | NOT REVIEWED / not mapped in audit ledger |
| Bootstrap/privileged code | `bootstrap/CMakeLists.txt` | 2441 | `026691ce7364adfb73e41df29aee5ad87c880bb1` | REVIEW REQUIRED — blob changed since audit ledger |
| Bootstrap/privileged code | `bootstrap/child/CMakeLists.txt` | 1497 | `b67be8b92960c2539b9bd9d96d8b2ba923fc7cbc` | TRIAGE — open build-policy gap |
| Bootstrap/privileged code | `bootstrap/child/child.ld` | 1319 | `122d27709476b6d40bab81114cbc4cdba0e8f458` | NOT REVIEWED / not mapped in audit ledger |
| Bootstrap/privileged code | `bootstrap/child/hios_deadline_queue.c` | 5156 | `949a13a2dc5ad8e828df81b38f95743e9cb8d74e` | PASS 1 — manual read only; no sign-off |
| Bootstrap/privileged code | `bootstrap/child/hios_guardian_policy.c` | 1354 | `8d8cd395455c05c7b47f045571e1e5c1eeadf139` | PASS 1 — manual read only; no sign-off |
| Bootstrap/privileged code | `bootstrap/child/hios_resource_accounting.c` | 4231 | `53bc8323ba53849d438eaa885c094b01fae6e3ad` | PASS 1 — manual read only; no sign-off |
| Bootstrap/privileged code | `bootstrap/child/hios_supervisor_state.c` | 10907 | `9b41fc4de34820c4136a441f88fe850d804d9b3f` | PASS 1 — manual read only; no sign-off |
| Bootstrap/privileged code | `bootstrap/child/hios_supervisor_wire.c` | 2355 | `5da75352b135aa1192c2b1ab32faebf135d14ad9` | PASS 1 — manual read only; no sign-off |
| Bootstrap/privileged code | `bootstrap/child/payload.c` | 19632 | `6cf4919ac197ce6838641ecc265f0ac73a72de90` | PARTIAL — old ledger range only |
| Bootstrap/privileged code | `bootstrap/embed_binary_asm.py` | 1427 | `75c2d685b6612159bb0109e84e525d7a66da32ed` | NOT REVIEWED / not mapped in audit ledger |
| Bootstrap/privileged code | `bootstrap/include/hios_deadline_queue.h` | 2437 | `1a24e95dcbd6dea2073587622b6cffbf5021f01b` | PASS 1 — manual read only; no sign-off |
| Bootstrap/privileged code | `bootstrap/include/hios_elf.h` | 953 | `248e9356716a1e973d9f44de413550c7939f4ffc` | NOT REVIEWED / not mapped in audit ledger |
| Bootstrap/privileged code | `bootstrap/include/hios_framebuffer.h` | 1837 | `4f0d7486ceea1e8cec97f841be71b43c9aaa632a` | PASS 1 — manual read only; no sign-off |
| Bootstrap/privileged code | `bootstrap/include/hios_guardian_policy.h` | 1031 | `ac063486d35377a59bef051a38879598f158f1a0` | PASS 1 — manual read only; no sign-off |
| Bootstrap/privileged code | `bootstrap/include/hios_resource_accounting.h` | 2183 | `3af6e3f57409420021785ad1a4e7b4732d42b564` | PASS 1 — manual read only; no sign-off |
| Bootstrap/privileged code | `bootstrap/include/hios_rollback.h` | 3179 | `4a4a6a2cc51a69325fb42d9eb3eaf0e18afdc84e` | NOT REVIEWED / not mapped in audit ledger |
| Bootstrap/privileged code | `bootstrap/include/hios_supervisor_protocol.h` | 803 | `e40811afb223d252f697d7d411941969583ecb20` | PASS 1 — manual read only; no sign-off |
| Bootstrap/privileged code | `bootstrap/include/hios_supervisor_state.h` | 3209 | `18e7519f9c2bf4735a42b7ada4f617553e0d0093` | PASS 1 — manual read only; no sign-off |
| Bootstrap/privileged code | `bootstrap/include/hios_supervisor_wire.h` | 2350 | `103bf5c96b8f45d86c52d5d9a2dcce29e0ece953` | PASS 1 — manual read only; no sign-off |
| Bootstrap/privileged code | `bootstrap/src/hios_elf.c` | 7254 | `7b0eec22e041deec6ed379a1382b609a5a45b81b` | NOT REVIEWED / not mapped in audit ledger |
| Bootstrap/privileged code | `bootstrap/src/hios_framebuffer.c` | 2427 | `1277ca871c06967059ce1689b4eba6b109f5f5ff` | PASS 1 — manual read only; no sign-off |
| Bootstrap/privileged code | `bootstrap/src/hios_rollback.c` | 6635 | `47ecc0745a50fb8c3d2439926becb7a5c13fb2ec` | NOT REVIEWED / not mapped in audit ledger |
| Bootstrap/privileged code | `bootstrap/src/main.c` | 236128 | `44237a3f24ef6026c515ee7648ff8ae8d474cd71` | REVIEW REQUIRED — blob changed since audit ledger |
| Project and architecture docs | `docs/ARCHITECTURE.md` | 11222 | `a384aeb36fd3bd975d683f05410089aae69845c9` | NOT REVIEWED / not mapped in audit ledger |
| Project and architecture docs | `docs/DONOR_POLICY.md` | 3663 | `de83c4db65e3cc9cc001754574ae62cd1d597c81` | NOT REVIEWED / not mapped in audit ledger |
| Project and architecture docs | `docs/PLATFORM_TARGET_001.md` | 12673 | `06644c5ed050ac1a5b06ea3b8cd7f5d80df726a5` | NOT REVIEWED / not mapped in audit ledger |
| Project and architecture docs | `docs/PROJECT_CHARTER.md` | 5529 | `e8e933403e2e7d686f10bc628a24e1af16be1d4d` | NOT REVIEWED / not mapped in audit ledger |
| Project and architecture docs | `docs/ROADMAP.md` | 33045 | `71cc4a2a68d46f6ab9b36d28a27270f5141cde3c` | NOT REVIEWED / not mapped in audit ledger |
| Project and architecture docs | `docs/SEL4-PROOF-RUNNER.md` | 5770 | `8e5bdd725a43572a99b47bfa650ee8fa340dc6f3` | NOT REVIEWED / not mapped in audit ledger |
| Project and architecture docs | `docs/STATUS.md` | 125477 | `37c597879744d453c29680cff8a1efe7b30f5dcf` | NOT REVIEWED / not mapped in audit ledger |
| Project and architecture docs | `docs/THREAT_MODEL.md` | 11085 | `0f05f27d63c6fae5750862f8521754d8a871666d` | NOT REVIEWED / not mapped in audit ledger |
| Project and architecture docs | `docs/UNIVERSAL-DONOR-SECURITY-AND-SOURCE-BUILD-POLICY.md` | 12001 | `cd828ddf4456d51f6b8fde9fa6f5ece75a288d7c` | NOT REVIEWED / not mapped in audit ledger |
| Architecture decisions | `docs/adr/0001-kernel-foundation.md` | 16148 | `d8ed0cddc73fe6cdd6f4f4c7758eeb16d295a789` | NOT REVIEWED / not mapped in audit ledger |
| Architecture decisions | `docs/adr/0002-native-abi-ipc.md` | 16696 | `0ea34333b71d8e95dd6b5ba35601ce509567b273` | NOT REVIEWED / not mapped in audit ledger |
| Architecture decisions | `docs/adr/0003-driver-model.md` | 5155 | `6abc81b09295e0ec93770393212f54331b60064d` | NOT REVIEWED / not mapped in audit ledger |
| Architecture decisions | `docs/adr/0004-dma-iommu-policy.md` | 6955 | `24dfa8952daa66a849516f6970d43eecd36b2653` | NOT REVIEWED / not mapped in audit ledger |
| Architecture decisions | `docs/adr/0005-graphics-and-input.md` | 4674 | `3306d0adec95442e8fc930204adf4e9433affba7` | NOT REVIEWED / not mapped in audit ledger |
| Architecture decisions | `docs/adr/0006-application-runtime-and-packages.md` | 12605 | `cece5121d1ad126c933044ab5dd747b3b1280d50` | NOT REVIEWED / not mapped in audit ledger |
| Architecture decisions | `docs/adr/0007-vspace-asid-isolation.md` | 6206 | `12064567d04c50dc9fd9190ac827cf0414e680eb` | NOT REVIEWED / not mapped in audit ledger |
| Architecture decisions | `docs/adr/README.md` | 1348 | `b7a1a76b9e0dd8d62c4eb8d1f6a8c2f6f34be2fe` | NOT REVIEWED / not mapped in audit ledger |
| External component records | `docs/components/sel4-tutorial-build-glue.md` | 1414 | `7218023ca9407900f74170e535fe5b74358e1c84` | NOT REVIEWED / not mapped in audit ledger |
| Research/evidence | `docs/research/CHILD-TCB-CSPACE-ISOLATION-PLAN.md` | 11836 | `f881166054e8a6370e512b52cc967cceb56ddd8d` | NOT REVIEWED / not mapped in audit ledger |
| Research/evidence | `docs/research/HIOS-BOOTSTRAP-PROTOTYPE-PLAN.md` | 25428 | `078411c3bd6b6f68c81392ebe217b838d29206b7` | NOT REVIEWED / not mapped in audit ledger |
| Research/evidence | `docs/research/HIOS-DEADLINE-QUEUE-PROTOTYPE.md` | 4623 | `321a7eb3f4e3be754b63e517026f18a204ef9f5c` | NOT REVIEWED / not mapped in audit ledger |
| Research/evidence | `docs/research/HIOS-FIRST-PC-BOOT-PLAN.md` | 14576 | `853cae64825cf47a9aad4301b1f6800ff7087932` | NOT REVIEWED / not mapped in audit ledger |
| Research/evidence | `docs/research/HIOS-FRAMEBUFFER-HANDOFF.md` | 13407 | `d928efc3eb70eab3f5aadeee8c616d208267f6db` | NOT REVIEWED / not mapped in audit ledger |
| Research/evidence | `docs/research/HIOS-GOP-DISPLAY-MODE-POLICY.md` | 4162 | `85bfee04b293a135ca5e1fd486845aba2651c361` | NOT REVIEWED / not mapped in audit ledger |
| Research/evidence | `docs/research/HIOS-GUARDIAN-FAULT-POLICY-PROTOTYPE.md` | 4562 | `8a76d7eb1df1a27c49cbba6885ad0a0fa37477be` | NOT REVIEWED / not mapped in audit ledger |
| Research/evidence | `docs/research/HIOS-PHYSICAL-DIAGNOSTICS.md` | 20516 | `956f3491d12cb265643d5ba7a7f05c5b5a08e9ab` | NOT REVIEWED / not mapped in audit ledger |
| Research/evidence | `docs/research/HIOS-RESOURCE-ACCOUNTING-PROTOTYPE.md` | 8617 | `22e080b406d79b1bc35504228c55881cfce49171` | NOT REVIEWED / not mapped in audit ledger |
| Research/evidence | `docs/research/HIOS-SUPERVISOR-STATE-LEDGER-DESIGN.md` | 12134 | `3c3e8d40324c7c42816b507a2ff8f71f236f7c54` | NOT REVIEWED / not mapped in audit ledger |
| Research/evidence | `docs/research/HIOS-VSPACE-ASID-ISOLATION-DESIGN.md` | 24581 | `7c9e9643ba0df9fdb312ee66724947b007d7bf9c` | NOT REVIEWED / not mapped in audit ledger |
| Research/evidence | `docs/research/HIOS-X86-TIMER-IRQ-OWNERSHIP.md` | 6006 | `09085601894c75556dc9040fb4a54e1fa17002d1` | NOT REVIEWED / not mapped in audit ledger |
| Research/evidence | `docs/research/ONE-OBJECT-RETYPE-EXPERIMENT.md` | 5823 | `969eadb2ef6ad33d0984faa82a1fe9a3e4cbc420` | NOT REVIEWED / not mapped in audit ledger |
| Research/evidence | `docs/research/PRELIMINARY-COMPARISON.md` | 21431 | `057a317626e57ebe9ffc90c937a7c36be9d892b6` | NOT REVIEWED / not mapped in audit ledger |
| Research/evidence | `docs/research/PROTOTYPE-COMPARISON-PLAN.md` | 15590 | `e6632656289cef7a31c5286451f843e22a65cc8c` | NOT REVIEWED / not mapped in audit ledger |
| Research/evidence | `docs/research/README.md` | 17913 | `298b0535c39629b8c7d2f7cf12576213d39e7a1e` | NOT REVIEWED / not mapped in audit ledger |
| Research/evidence | `docs/research/SEL4-17.0.0-BOOTINFO-AUDIT.md` | 17601 | `ae82a098f90215b12789d7bc09eb611571816ba8` | NOT REVIEWED / not mapped in audit ledger |
| Research/evidence | `docs/research/SEL4-17.0.0-SOURCE-LOCK.md` | 7461 | `452988fbd0cea3732bf7dbcb222d241ac5e4c9e1` | NOT REVIEWED / not mapped in audit ledger |
| Research/evidence | `docs/research/SEL4-17.0.0-UNTYPED-RETYPE-AUDIT.md` | 8219 | `ece0bf0695ea6edfbf039a3503205480915ad815` | NOT REVIEWED / not mapped in audit ledger |
| Research/evidence | `docs/research/SEL4-17.0.0-X64-EXECUTE-PERMISSIONS.md` | 3295 | `3d5edbf33a6514bab1993818822e9a36e2e827b8` | NOT REVIEWED / not mapped in audit ledger |
| Research/evidence | `docs/research/SEL4-17.0.0-X64-PROOF-MAP.md` | 26915 | `ecb41023fdca9ba12048dd07d344f3e3fd3fb539` | NOT REVIEWED / not mapped in audit ledger |
| Research/evidence | `docs/research/SEL4-BOOT-CHAIN-PLAN.md` | 13970 | `d54b90e8b16ef73f236f175c58bd35319949ed7f` | NOT REVIEWED / not mapped in audit ledger |
| Research/evidence | `docs/research/SEL4-QUALIFICATION-PLAN.md` | 31893 | `b320266c6b1b987c86731d954b672ff87e4d2225` | NOT REVIEWED / not mapped in audit ledger |
| Research/evidence | `docs/research/SEL4-SYSTEM-CONSTRUCTION.md` | 28116 | `73a6324b3b5e2c12d3d34bead78e4b4e9d6ada8c` | NOT REVIEWED / not mapped in audit ledger |
| Research/evidence | `docs/research/SEL4-TUTORIALS-MANIFEST-CI-PIN.md` | 2652 | `c1576022aa30fa36f1f7c6b1b210d5de8b104ced` | NOT REVIEWED / not mapped in audit ledger |
| Research/evidence | `docs/research/SEL4-X86-64-WX-KERNEL-API-EXTENSION-DESIGN.md` | 46780 | `31f433809e8a1c8f93566e95c9b31b656742b531` | NOT REVIEWED / not mapped in audit ledger |
| Research/evidence | `docs/research/UNTYPED-INVENTORY-POLICY.md` | 4438 | `d45bef31bc60ee3a52363f4697145b4bba61fefb` | NOT REVIEWED / not mapped in audit ledger |
| Research/evidence | `docs/research/agent-briefs/AGENT-A-KERNELS.md` | 7798 | `07c657d5ac7bfba98ce54e97031dd6b3cbbf9193` | NOT REVIEWED / not mapped in audit ledger |
| Research/evidence | `docs/research/agent-briefs/AGENT-B-COMPONENT-OS.md` | 3480 | `738d5c5a7120b72e966f04245fc41bd88c75cccb` | NOT REVIEWED / not mapped in audit ledger |
| Research/evidence | `docs/research/agent-briefs/AGENT-C-DRIVERS.md` | 3524 | `b304787780dc88720b0e04a6352320bb9924a4fb` | NOT REVIEWED / not mapped in audit ledger |
| Research/evidence | `docs/research/agent-briefs/AGENT-D-REACTOS.md` | 3113 | `084cc55217589487b9203262d6b55eeae408bb29` | NOT REVIEWED / not mapped in audit ledger |
| Research/evidence | `docs/research/agent-briefs/AGENT-E-SECURITY.md` | 5952 | `3908e3059b8c41393d659bc06921d6a5a055dc42` | NOT REVIEWED / not mapped in audit ledger |
| Research/evidence | `docs/research/agent-briefs/AGENT-F-RED-TEAM.md` | 4789 | `cd4e31f357e0434a168d13829975e61ffa00d9df` | NOT REVIEWED / not mapped in audit ledger |
| Research/evidence | `docs/research/reports/REPORT-A-KERNELS.md` | 33984 | `3eccc15d32d116ea6863ffbdf8da28299e9e652e` | NOT REVIEWED / not mapped in audit ledger |
| Research/evidence | `docs/research/reports/REPORT-B-COMPONENT-OS.md` | 24513 | `3e82b40859398403b6f23f24ae0e5234b0289ac0` | NOT REVIEWED / not mapped in audit ledger |
| Research/evidence | `docs/research/reports/REPORT-C-DRIVERS.md` | 32868 | `7714ed28d1bd256a3b94177ccba22d59a9ff2fe1` | NOT REVIEWED / not mapped in audit ledger |
| Research/evidence | `docs/research/reports/REPORT-D-REACTOS.md` | 20499 | `cc8477c0923df9005f7204d9ce1662042a81c615` | NOT REVIEWED / not mapped in audit ledger |
| Research/evidence | `docs/research/reports/REPORT-E-SECURITY.md` | 26194 | `7c36829b30d12e127271e915c590285aa430a151` | NOT REVIEWED / not mapped in audit ledger |
| Research/evidence | `docs/research/reports/REPORT-F-CRITICAL-REVIEW.md` | 16300 | `7bfdde4be2225bc3616cbaa7b1654f0515518369` | NOT REVIEWED / not mapped in audit ledger |
| Security assurance | `docs/security/AUDIT-COVERAGE.md` | 31059 | `9a5309249527a217daad1a51415e47299cc9e84e` | NOT REVIEWED / not mapped in audit ledger |
| Hardware/development inventory | `inventory/README.md` | 3783 | `0ca5642d02c5d131e80a1ad7d0fa4bca041e60b4` | NOT REVIEWED / not mapped in audit ledger |
| seL4 source patches | `patches/sel4-17.0.0/0001-x86-64-require-nx-and-enable-nxe.patch` | 1804 | `0f73c16adfcfd53fd122f1f1a055fbbd7f98c9b4` | NOT REVIEWED / not mapped in audit ledger |
| seL4 source patches | `patches/sel4-17.0.0/0002-multiboot2-request-framebuffer.patch` | 741 | `88525bcea87d982b711ea8487e2134b610c4ab37` | NOT REVIEWED / not mapped in audit ledger |
| Tests | `tests/c/hios_deadline_queue_test.c` | 14964 | `0a6aa7a93c2f0f2695e0da965bd975e445968b84` | NOT REVIEWED / not mapped in audit ledger |
| Tests | `tests/c/hios_elf_test.c` | 5306 | `9ea601d183c0ab0c52dcd1198f31ba7f88e03c56` | NOT REVIEWED / not mapped in audit ledger |
| Tests | `tests/c/hios_framebuffer_test.c` | 3308 | `f6c7988c4e7534199fe7d13c662a4dd3c6f50269` | NOT REVIEWED / not mapped in audit ledger |
| Tests | `tests/c/hios_guardian_policy_test.c` | 2264 | `7924477ec758b9c7421b0099f11b374f94f18d06` | NOT REVIEWED / not mapped in audit ledger |
| Tests | `tests/c/hios_resource_accounting_test.c` | 17198 | `3287a0f7f4962d814d331ad186a38cc90546a1b0` | NOT REVIEWED / not mapped in audit ledger |
| Tests | `tests/c/hios_rollback_test.c` | 9728 | `d79b87ad92667c49b8cc85404ac29883926a73aa` | NOT REVIEWED / not mapped in audit ledger |
| Tests | `tests/c/hios_supervisor_state_test.c` | 8070 | `48e653041e0c84734a0ca609d434fe2b75a14aaa` | NOT REVIEWED / not mapped in audit ledger |
| Tests | `tests/c/hios_supervisor_wire_test.c` | 8001 | `394852291580ef293f35b23a167c340438d6d9d9` | NOT REVIEWED / not mapped in audit ledger |
| Tests | `tests/test_capture_sel4_x64_build_evidence.py` | 3686 | `5ea307b07c8980c59a6098df7356a5ff961bf851` | NOT REVIEWED / not mapped in audit ledger |
| Tests | `tests/test_hios_bootinfo.py` | 20441 | `6f182286c7cf87d56d0d15f750d23744fe19c76d` | NOT REVIEWED / not mapped in audit ledger |
| Tests | `tests/test_hios_build_manifest.py` | 6247 | `a6a7efb38c3453cf7a803b57a8d7f7662df96d10` | NOT REVIEWED / not mapped in audit ledger |
| Tests | `tests/test_hios_child_elf.py` | 4393 | `60ecc820139ecddbdefbea85805472d3fcaab004` | NOT REVIEWED / not mapped in audit ledger |
| Tests | `tests/test_hios_framebuffer.py` | 14139 | `7ef40da4baf9f499c61f4c271006ac0bdd280664` | NOT REVIEWED / not mapped in audit ledger |
| Tests | `tests/test_hios_supervisor_state.py` | 1400 | `233a23ce5c3a924d6a58c4965b91cfadd8bb1ff0` | NOT REVIEWED / not mapped in audit ledger |
| Tests | `tests/test_run_sel4test_qemu.py` | 3687 | `ed78070c10bebd245b89e0d53613b3dcb8d4036a` | NOT REVIEWED / not mapped in audit ledger |
| Tests | `tests/test_verify_uefi_image.py` | 5312 | `c8d9d9854faf8d1208db8cf2d1e97f139dfd7345` | NOT REVIEWED / not mapped in audit ledger |
| Build, inventory and verification tools | `tools/apply_sel4_x64_execute_patch.py` | 13142 | `80b959d3d59d7510f9c876bd7ee415b504ea2f0f` | NOT REVIEWED / not mapped in audit ledger |
| Build, inventory and verification tools | `tools/capture-sel4-x64-build-evidence.sh` | 3625 | `f61f5e6c563097ab811671bd736358b8b3851f02` | NOT REVIEWED / not mapped in audit ledger |
| Build, inventory and verification tools | `tools/collect-dev-environment.sh` | 5764 | `5300bca156ae5770379ae8b0325708ff7e310c9d` | NOT REVIEWED / not mapped in audit ledger |
| Build, inventory and verification tools | `tools/collect-hardware.sh` | 5741 | `1a398557a21657fda4db048072f83cee260d8b3e` | NOT REVIEWED / not mapped in audit ledger |
| Build, inventory and verification tools | `tools/hios_bootinfo.py` | 14881 | `5e5df75a8dd7e2430aa0a1ca43dd98f4a12d2d08` | NOT REVIEWED / not mapped in audit ledger |
| Build, inventory and verification tools | `tools/hios_build_manifest.py` | 9906 | `41a0e93b89de5e573d71db7d25cd2b654f1e3219` | NOT REVIEWED / not mapped in audit ledger |
| Build, inventory and verification tools | `tools/hios_framebuffer.py` | 9265 | `488c2aab440e4ca32a2c1133f0017be64c946616` | NOT REVIEWED / not mapped in audit ledger |
| Build, inventory and verification tools | `tools/hios_untyped_inventory.py` | 7058 | `31e259a96b3fe266a9723311650c56b3d61d72ab` | NOT REVIEWED / not mapped in audit ledger |
| Build, inventory and verification tools | `tools/prepare_multiboot_module.py` | 5289 | `6b2c623c52dd0d8df4636add76b57f931d312daf` | NOT REVIEWED / not mapped in audit ledger |
| Build, inventory and verification tools | `tools/provision-sel4-proof-host.sh` | 1527 | `f5d91e543bc438ea370e6f7f56d9915f7f79fa75` | NOT REVIEWED / not mapped in audit ledger |
| Build, inventory and verification tools | `tools/record-source-lock.sh` | 2863 | `93e2729bd8ec04aee104c7ba3cb9e09c9a57b83b` | NOT REVIEWED / not mapped in audit ledger |
| Build, inventory and verification tools | `tools/run-sel4test-qemu.py` | 6459 | `2a52e2cc3decc31c91e7c1f0f0a442f3a2ea49d8` | NOT REVIEWED / not mapped in audit ledger |
| Build, inventory and verification tools | `tools/verify-sel4-source-lock.sh` | 4682 | `fc5832d1bd85b4d03db2e535015019e086b3496d` | NOT REVIEWED / not mapped in audit ledger |
| Build, inventory and verification tools | `tools/verify_hios_child_elf.py` | 6014 | `233d67e85ed51b91601f31a172686f06dd227021` | NOT REVIEWED / not mapped in audit ledger |
| Build, inventory and verification tools | `tools/verify_multiboot2_framebuffer_header.py` | 3860 | `ef14f66cb7b2f7215895589ce6708233f4546727` | NOT REVIEWED / not mapped in audit ledger |
| Build, inventory and verification tools | `tools/verify_uefi_image.py` | 10675 | `48ed48ad226848651282737c08434ee50fcf9556` | NOT REVIEWED / not mapped in audit ledger |

## 4. Planned or missing TOE components

The current repository is an early bootstrap/kernel integration prototype, not a complete desktop OS. The following intended TOE elements are absent, skeletal, or not established as complete at the baseline and must not be represented as implemented:

| Component area | Current evidence/status | Required inventory expansion |
|---|---|---|
| Boot chain | UEFI/GRUB2/OVMF prototype; current image unsigned and not Secure Boot qualified | Exact loader version/config, GRUB modules, EFI binaries, handoff, measured/verified chain, recovery and rollback |
| Kernel | seL4 17.0.0 source lock and patch set; local checkout/build/proof/config qualification incomplete | Every source repo/revision, patch, generated config, binary hash, proof correspondence and compiler input |
| Bootstrap/system manager | Large C root task and child-service experiment; main translation unit is 236 KB | Function/module inventory, CSpace/TCB/VSpace/Untyped authority, IPC endpoints, lifecycle state machine and failure paths |
| Guardian/Supervisor | Prototype policy/state/wire components | Runtime authority split, event queue ownership, persistence, fault executor, audit trail and recovery |
| Drivers/device services | No complete native driver stack | Per-device component records, privilege, MMIO, IRQ, DMA, reset, firmware and IOMMU boundaries |
| Storage/filesystem/VFS | No complete implementation established | Filesystems, parsers, mount policy, encryption, integrity, crash consistency and recovery |
| Networking | No complete native network stack/service established | Protocol stack, NIC drivers, firewall/policy, TLS/crypto, name resolution and remote attack surface |
| Graphics/input/audio/power | GOP/framebuffer prototype only; no full desktop stack | Compositor/window manager, GPU path, HID/touch/pen, audio, suspend/resume and power management |
| Identity/authentication | No complete user/session authentication implementation established | Identity lifecycle, secrets, credential storage, login/session boundary, recovery and lockout |
| Cryptographic services | No complete HIOS crypto/key service established | Algorithms, validated implementation claims (if any), entropy, key lifecycle, trust anchors and rotation |
| Audit/logging | No persistent tamper-evident security audit subsystem established | Event taxonomy, ordering, integrity, storage limits, export, privacy and failure behaviour |
| Quarantine/content security | No complete quarantine/parser/execute-control subsystem established | Object identity, parser isolation, archive limits, scanner/policy failure and execution authorization |
| Installer/package manager | Not implemented as a full system | Resolver, signed metadata, transaction engine, source recipe, sandbox, rollback and permissions |
| Source-built compiler bootstrap | Requirement recorded, not implemented | Trust bootstrap, compiler stages, independent rebuild/comparison and toolchain provenance |
| Update/recovery | No complete authenticated update/recovery chain established | Signing, freshness, anti-rollback, A/B or transactional update, recovery media and key revocation |
| Desktop/included apps | Not implemented as a general-purpose desktop | App inventory, privileges, security-relevant applications and included app boundary |

## 5. Current audit-ledger reconciliation

The existing `docs/security/AUDIT-COVERAGE.md` is dated 2026-12-24 but records an earlier baseline commit `8629ecf2180567fa6b29f3b68477a88057b7cf85` and 122 tracked files. The actual main tree used here is `7d6edf11b903fc5a682065bba693afb9c9e9397c` and contains 129 blobs. Several security-critical files have different blob hashes between that ledger and this baseline (including `bootstrap/src/main.c`); their old line-range coverage cannot be carried forward. The table above marks a file as reviewed only when the current blob hash exactly matches a listed audit-ledger hash. A matching PASS 1 is still not sign-off.

**No file is marked AUDIT COMPLETE.** The audit ledger must be refreshed against this exact baseline before line-level assurance can be claimed. Every later code change requires a new hash/line-range review.

## 6. Trust boundaries and interfaces to inventory

At minimum, the evaluator-facing design must describe:

- UEFI loader -> kernel -> initial task handoff; BootInfo, memory map, modules, framebuffer and ACPI data parsing.
- Kernel capability root -> bootstrap CSpace -> child/service CSpaces; derivation, attenuation, revoke/delete and untyped retype.
- TCB creation/configuration, fault endpoints, scheduling, suspend/resume and teardown.
- VSpace roots, ASIDs, page tables, frame mapping, W^X/NX policy, shared memory and IPC buffers.
- Guardian -> Supervisor event queue/wire protocol; single-writer property, event validation, replay/ack/backpressure and lifecycle authority.
- Service IPC parsing, quotas, deadlines, fault reporting, restart and rollback.
- MMIO/PIO, IRQ, DMA buffers, IOMMU domains, interrupt remapping, device reset and bus mastering.
- Package/build/update/recovery trust chains, signing keys and anti-rollback.
- Security logging, audit export and failure modes.

## 7. Inventory acceptance criteria

This inventory is ready for evaluator review only after:
1. Every software item in the intended distribution is classified TOE/OE/out-of-scope with rationale.
2. All source repositories, exact revisions, patches, licenses, dependencies, generated files, build inputs and output hashes are recorded.
3. Every service, driver, library, application and privileged configuration has a component record.
4. Every interface has input types, caller/callee authority, failure semantics and tests.
5. Every target hardware feature used by HIOS is supported by a Target 001 qualification record; unsupported devices/features are explicitly disabled.
6. The evaluator and certification body agree to the boundary and operational-environment assumptions.

**Conclusion:** this is a useful first-pass inventory of 129 repository blobs and the missing product areas, not a complete product bill of materials or a frozen TOE configuration.
