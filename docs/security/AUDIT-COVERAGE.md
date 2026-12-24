# HIOS security audit coverage ledger

Status: **AUDIT OPEN — no file has received final security sign-off**.
Baseline: `main` at merge commit `8629ecf2180567fa6b29f3b68477a88057b7cf85` (PR #40).
Ledger created: 2026-12-24.

This ledger tracks code, tests, build logic, CI and other executable/configuration inputs. A "PASS 1" means only that an initial manual read was completed; it is **not** a security approval. "PARTIAL" is not complete line coverage. Every changed file or line range must be re-reviewed. Third-party seL4 sources and external toolchain inputs are tracked separately by their immutable source-lock/provenance records and must also be included in the broader supply-chain audit.

## Status definitions

- **NOT REVIEWED** — no audit work recorded.
- **PARTIAL** — only the listed portions have been inspected.
- **PASS 1 — manual read; no sign-off** — initial code reading completed; independent review, threat-driven tests, static analysis and finding disposition remain.
- **AUDIT COMPLETE** — may be assigned only after line coverage, methods/tools/versions, findings, remediation commits, regression evidence and residual risks are recorded. No entry currently has this status.

## Initial findings

| ID | Severity | Location | Finding | Disposition |
|---|---|---|---|---|
| HIOS-AUDIT-CONFIG-001 | Policy gap / P2 | `bootstrap/child/CMakeLists.txt:13-20` | On `main`, the child still uses `NDEBUG`, `-Os`, omits frame pointers and has no explicit target debug-symbol option. Draft PR #52 changes the profile to `-Og -g3`, removes `NDEBUG`, enables frame pointers and disables sibling-call optimization; exact-head CI verifies `.debug_info` and `.debug_frame`. Stack protection and runtime unwind tables remain disabled as explicit freestanding exceptions pending a trusted canary seed and unwinder. | OPEN on `main`; PR #52 pending. Not classified as an exploitable vulnerability. Review the debug profile and exceptions before merge; separately design a trusted canary seed and runtime unwinder. |
| HIOS-AUDIT-ARCH-001 | Architecture risk / P2 | `bootstrap/src/main.c` (4,656 lines) | The root task is a very large monolithic translation unit combining ELF loading, CSpace/TCB/VSpace operations, resource accounting, supervisor orchestration and framebuffer mapping. This increases review complexity and makes line-level assurance difficult. | OPEN. No vulnerability asserted. Map authority boundaries and propose safe extraction into separately testable modules without changing behavior until tests exist. |
| HIOS-AUDIT-IMPL-001 | Requirements gap / P1 | Installer/package architecture (not implemented) | Compile-everything-during-installation, source-built compiler bootstrap, isolated builds and audit gates are requirements but are not yet implemented in the current repository. | OPEN. Track as architecture/implementation work; do not claim install-time compilation exists. |

## Initial manual-read pass (not security sign-off)

The following files received an initial manual read in this audit kickoff. No confirmed vulnerability is recorded from this limited pass; independent review and adversarial testing remain required:
- `bootstrap/child/hios_deadline_queue.c`
- `bootstrap/child/hios_guardian_policy.c`
- `bootstrap/child/hios_resource_accounting.c`
- `bootstrap/child/hios_supervisor_state.c`
- `bootstrap/child/hios_supervisor_wire.c`
- `bootstrap/src/hios_framebuffer.c`
- `bootstrap/include/hios_deadline_queue.h`
- `bootstrap/include/hios_framebuffer.h`
- `bootstrap/include/hios_guardian_policy.h`
- `bootstrap/include/hios_resource_accounting.h`
- `bootstrap/include/hios_supervisor_protocol.h`
- `bootstrap/include/hios_supervisor_state.h`
- `bootstrap/include/hios_supervisor_wire.h`

The review is not complete for `bootstrap/src/main.c` or `bootstrap/child/payload.c`.

## Repository executable/configuration inventory

Baseline tree contains 122 tracked files (62 executable, source, build, test, patch or CI candidates below). Blob SHA and size pin the exact reviewed baseline file. The line-level review record must add exact line ranges and the commit/hash after review.

| Group | Path | Bytes | Blob SHA | Status |
| CI and workflow | `.github/actionlint.yaml` | 123 | `adce7590c0b65c6aca1ee7a4a5a944cb0887efa6` | NOT REVIEWED |
| CI and workflow | `.github/workflows/hios-bootstrap-qemu.yml` | 27579 | `6e45fb9812aa0486ed901e25ed50c4f80d35f99d` | NOT REVIEWED |
| CI and workflow | `.github/workflows/hios-uefi-grub-ovmf.yml` | 36985 | `a1368fae47dfb13c3f55d1ae6d02cc9a122aeed8` | NOT REVIEWED |
| CI and workflow | `.github/workflows/python-tests.yml` | 3137 | `9c665b3ab7ab96b46c43812ccf9cb219aca9417c` | NOT REVIEWED |
| CI and workflow | `.github/workflows/sel4-17.0.0-smoke.yml` | 4312 | `8b1aef01d9931ddcc28cf121a687bda37ad008a7` | NOT REVIEWED |
| CI and workflow | `.github/workflows/sel4-17.0.0-x64-crefine.yml` | 34294 | `744b41b74245c618276fe60227a11e37ec3e77a2` | NOT REVIEWED |
| CI and workflow | `.github/workflows/sel4-17.0.0-x64-full-verification.yml` | 1817 | `2c9914379c3e5cd6898fa07c9ce311dc880b01d9` | NOT REVIEWED |
| CI and workflow | `.github/workflows/sel4-17.0.0-x64-hosted-calibration.yml` | 18363 | `c85782240ff38742dacaae3c9d9c744aff0515e6` | NOT REVIEWED |
| CI and workflow | `.github/workflows/sel4-17.0.0-x64-hosted-refinement.yml` | 39731 | `df2621ce6be7e656f4bfffc06b2fbfb51c7ca7fa` | NOT REVIEWED |
| CI and workflow | `.github/workflows/sel4-17.0.0-x64-proof-scope.yml` | 6501 | `7eaf6bfda52ebf4543ccab1f5bab028bea26b343` | NOT REVIEWED |
| Other build/config | `.gitignore` | 527 | `4a78aa4bb22cf057dd472a711c5202fd54c7f13b` | NOT REVIEWED |
| Bootstrap / C / headers / linker / embed | `bootstrap/CMakeLists.txt` | 2184 | `20402ea03f0481d6503f8ac22e38c6b9daa61042` | TRIAGE — build-policy finding |
| Bootstrap / C / headers / linker / embed | `bootstrap/child/CMakeLists.txt` | 1497 | `b67be8b92960c2539b9bd9d96d8b2ba923fc7cbc` | TRIAGE — build-policy finding |
| Bootstrap / C / headers / linker / embed | `bootstrap/child/child.ld` | 1319 | `122d27709476b6d40bab81114cbc4cdba0e8f458` | NOT REVIEWED |
| Bootstrap / C / headers / linker / embed | `bootstrap/child/hios_deadline_queue.c` | 5156 | `949a13a2dc5ad8e828df81b38f95743e9cb8d74e` | PASS 1 — manual read; no sign-off |
| Bootstrap / C / headers / linker / embed | `bootstrap/child/hios_guardian_policy.c` | 1354 | `8d8cd395455c05c7b47f045571e1e5c1eeadf139` | PASS 1 — manual read; no sign-off |
| Bootstrap / C / headers / linker / embed | `bootstrap/child/hios_resource_accounting.c` | 4231 | `53bc8323ba53849d438eaa885c094b01fae6e3ad` | PASS 1 — manual read; no sign-off |
| Bootstrap / C / headers / linker / embed | `bootstrap/child/hios_supervisor_state.c` | 10907 | `9b41fc4de34820c4136a441f88fe850d804d9b3f` | PASS 1 — manual read; no sign-off |
| Bootstrap / C / headers / linker / embed | `bootstrap/child/hios_supervisor_wire.c` | 2355 | `5da75352b135aa1192c2b1ab32faebf135d14ad9` | PASS 1 — manual read; no sign-off |
| Bootstrap / C / headers / linker / embed | `bootstrap/child/payload.c` | 19632 | `6cf4919ac197ce6838641ecc265f0ac73a72de90` | PARTIAL — 1–90 and 278–433; 91–277 not reviewed |
| Bootstrap / C / headers / linker / embed | `bootstrap/embed_binary_asm.py` | 1427 | `75c2d685b6612159bb0109e84e525d7a66da32ed` | NOT REVIEWED |
| Bootstrap / C / headers / linker / embed | `bootstrap/include/hios_deadline_queue.h` | 2437 | `1a24e95dcbd6dea2073587622b6cffbf5021f01b` | PASS 1 — manual read; no sign-off |
| Bootstrap / C / headers / linker / embed | `bootstrap/include/hios_framebuffer.h` | 1837 | `4f0d7486ceea1e8cec97f841be71b43c9aaa632a` | PASS 1 — manual read; no sign-off |
| Bootstrap / C / headers / linker / embed | `bootstrap/include/hios_guardian_policy.h` | 1031 | `ac063486d35377a59bef051a38879598f158f1a0` | PASS 1 — manual read; no sign-off |
| Bootstrap / C / headers / linker / embed | `bootstrap/include/hios_resource_accounting.h` | 2183 | `3af6e3f57409420021785ad1a4e7b4732d42b564` | PASS 1 — manual read; no sign-off |
| Bootstrap / C / headers / linker / embed | `bootstrap/include/hios_supervisor_protocol.h` | 803 | `e40811afb223d252f697d7d411941969583ecb20` | PASS 1 — manual read; no sign-off |
| Bootstrap / C / headers / linker / embed | `bootstrap/include/hios_supervisor_state.h` | 3209 | `18e7519f9c2bf4735a42b7ada4f617553e0d0093` | PASS 1 — manual read; no sign-off |
| Bootstrap / C / headers / linker / embed | `bootstrap/include/hios_supervisor_wire.h` | 2350 | `103bf5c96b8f45d86c52d5d9a2dcce29e0ece953` | PASS 1 — manual read; no sign-off |
| Bootstrap / C / headers / linker / embed | `bootstrap/src/hios_framebuffer.c` | 2427 | `1277ca871c06967059ce1689b4eba6b109f5f5ff` | PASS 1 — manual read; no sign-off |
| Bootstrap / C / headers / linker / embed | `bootstrap/src/main.c` | 225000 | `604526ab09883a071c74ec0c2e28a069d800518c` | PARTIAL — 175–753, 757–814, 996–1425, 1460–1567, 1616–1874, 1970–2078, 2298–2352, 2750–2820, 2960–3025, 3630–3725, 4483–4656 |
| Upstream patches | `patches/sel4-17.0.0/0001-x86-64-require-nx-and-enable-nxe.patch` | 1804 | `0f73c16adfcfd53fd122f1f1a055fbbd7f98c9b4` | NOT REVIEWED |
| Upstream patches | `patches/sel4-17.0.0/0002-multiboot2-request-framebuffer.patch` | 741 | `88525bcea87d982b711ea8487e2134b610c4ab37` | NOT REVIEWED |
| Tests | `tests/c/hios_deadline_queue_test.c` | 14964 | `0a6aa7a93c2f0f2695e0da965bd975e445968b84` | NOT REVIEWED |
| Tests | `tests/c/hios_framebuffer_test.c` | 3308 | `f6c7988c4e7534199fe7d13c662a4dd3c6f50269` | NOT REVIEWED |
| Tests | `tests/c/hios_guardian_policy_test.c` | 2264 | `7924477ec758b9c7421b0099f11b374f94f18d06` | NOT REVIEWED |
| Tests | `tests/c/hios_resource_accounting_test.c` | 17198 | `3287a0f7f4962d814d331ad186a38cc90546a1b0` | NOT REVIEWED |
| Tests | `tests/c/hios_supervisor_state_test.c` | 8070 | `48e653041e0c84734a0ca609d434fe2b75a14aaa` | NOT REVIEWED |
| Tests | `tests/c/hios_supervisor_wire_test.c` | 8001 | `394852291580ef293f35b23a167c340438d6d9d9` | NOT REVIEWED |
| Tests | `tests/test_capture_sel4_x64_build_evidence.py` | 3686 | `5ea307b07c8980c59a6098df7356a5ff961bf851` | NOT REVIEWED |
| Tests | `tests/test_hios_bootinfo.py` | 20441 | `6f182286c7cf87d56d0d15f750d23744fe19c76d` | NOT REVIEWED |
| Tests | `tests/test_hios_build_manifest.py` | 6247 | `a6a7efb38c3453cf7a803b57a8d7f7662df96d10` | NOT REVIEWED |
| Tests | `tests/test_hios_child_elf.py` | 2939 | `8a549e035d459e58b41141fe7e37d9360064baa3` | NOT REVIEWED |
| Tests | `tests/test_hios_framebuffer.py` | 14139 | `7ef40da4baf9f499c61f4c271006ac0bdd280664` | NOT REVIEWED |
| Tests | `tests/test_hios_supervisor_state.py` | 1400 | `233a23ce5c3a924d6a58c4965b91cfadd8bb1ff0` | NOT REVIEWED |
| Tests | `tests/test_run_sel4test_qemu.py` | 3687 | `ed78070c10bebd245b89e0d53613b3dcb8d4036a` | NOT REVIEWED |
| Tests | `tests/test_verify_uefi_image.py` | 5312 | `c8d9d9854faf8d1208db8cf2d1e97f139dfd7345` | NOT REVIEWED |
| Build and verification tools | `tools/apply_sel4_x64_execute_patch.py` | 13142 | `80b959d3d59d7510f9c876bd7ee415b504ea2f0f` | NOT REVIEWED |
| Build and verification tools | `tools/capture-sel4-x64-build-evidence.sh` | 3625 | `f61f5e6c563097ab811671bd736358b8b3851f02` | NOT REVIEWED |
| Build and verification tools | `tools/collect-dev-environment.sh` | 5764 | `5300bca156ae5770379ae8b0325708ff7e310c9d` | NOT REVIEWED |
| Build and verification tools | `tools/collect-hardware.sh` | 5741 | `1a398557a21657fda4db048072f83cee260d8b3e` | NOT REVIEWED |
| Build and verification tools | `tools/hios_bootinfo.py` | 14881 | `5e5df75a8dd7e2430aa0a1ca43dd98f4a12d2d08` | NOT REVIEWED |
| Build and verification tools | `tools/hios_build_manifest.py` | 9906 | `41a0e93b89de5e573d71db7d25cd2b654f1e3219` | NOT REVIEWED |
| Build and verification tools | `tools/hios_framebuffer.py` | 9265 | `488c2aab440e4ca32a2c1133f0017be64c946616` | NOT REVIEWED |
| Build and verification tools | `tools/hios_untyped_inventory.py` | 7058 | `31e259a96b3fe266a9723311650c56b3d61d72ab` | NOT REVIEWED |
| Build and verification tools | `tools/prepare_multiboot_module.py` | 5289 | `6b2c623c52dd0d8df4636add76b57f931d312daf` | NOT REVIEWED |
| Build and verification tools | `tools/provision-sel4-proof-host.sh` | 1527 | `f5d91e543bc438ea370e6f7f56d9915f7f79fa75` | NOT REVIEWED |
| Build and verification tools | `tools/record-source-lock.sh` | 2863 | `93e2729bd8ec04aee104c7ba3cb9e09c9a57b83b` | NOT REVIEWED |
| Build and verification tools | `tools/run-sel4test-qemu.py` | 6459 | `2a52e2cc3decc31c91e7c1f0f0a442f3a2ea49d8` | NOT REVIEWED |
| Build and verification tools | `tools/verify-sel4-source-lock.sh` | 4682 | `fc5832d1bd85b4d03db2e535015019e086b3496d` | NOT REVIEWED |
| Build and verification tools | `tools/verify_hios_child_elf.py` | 5496 | `a1bb23bbae0925549fadc0f4dbea9bb63f5d5296` | NOT REVIEWED |
| Build and verification tools | `tools/verify_multiboot2_framebuffer_header.py` | 3860 | `ef14f66cb7b2f7215895589ce6708233f4546727` | NOT REVIEWED |
| Build and verification tools | `tools/verify_uefi_image.py` | 10675 | `48ed48ad226848651282737c08434ee50fcf9556` | NOT REVIEWED |

## Required review record for each file

For each file, record:
1. Exact baseline commit, blob SHA, line count and reviewed line ranges (no unexplained gaps).
2. Reviewer(s), date, method, tool names/versions and relevant configuration.
3. Threat surfaces, trust boundary, inputs, authority and invariants.
4. Findings with severity, exploitability, exact line range and reproducer.
5. Fix commit, regression tests and re-review evidence, or an explicit owner-approved risk disposition.
6. Residual unreviewed code, conditional compilation paths, generated content and external dependencies.

## First audit order

1. Build and source provenance: `bootstrap/CMakeLists.txt`, `bootstrap/child/CMakeLists.txt`, toolchain settings and workflows.
2. ELF validation/loading and VSpace construction: `bootstrap/src/main.c` (especially lines 175–753 and 1616–1875), `bootstrap/child/child.ld`, `tools/verify_hios_child_elf.py`.
3. Capability creation/delegation and lifecycle cleanup: root-task CSpace, TCB configuration, Untyped retype/revoke and all cleanup paths.
4. Supervisor IPC parsing/state machine, Guardian decision logic and resource accounting.
5. Framebuffer/device-untyped parsing and mapping.
6. Python and shell build/verification tools; CI workflow permissions, pinned actions, downloaded sources and artifact provenance.
7. Test harnesses, fuzz/property coverage and negative/failure-path tests.

A successful existing test suite is regression evidence, not a substitute for source review. The first implementation priority is the most privileged code and parsers, not the easiest files.

## Bootstrap / ELF / VSpace audit — pass 1 (2026-12-24)

Reviewed selected ranges in `bootstrap/src/main.c` (see the exact line ranges in the inventory row). This is partial coverage of a 4,656-line translation unit; no final security sign-off is granted.

### Confirmed observations from inspected ranges

- On `main`, the embedded ELF parser bounds the ELF header and program-header table against the embedded blob, caps the program-header count, rejects dynamic/interpreter/TLS segments and writable+executable load segments, and requires exactly one single-page RX, one R and one RW segment. Draft PR #52 extends the RX contract to one-to-eight 4-KiB pages while keeping R/RW single-page, with page-level overlap checks in both validators. These checks are useful but are not proof that the parser is complete.
- The ELF parser does not visibly enforce an explicit alignment check on `e_phoff` or pairwise non-overlap of PT_LOAD virtual ranges. Record these as hardening questions for dedicated malformed-ELF tests; no exploitable issue is confirmed because the payload is currently an embedded build artifact and the current mapping path has further kernel map checks.
- The BootInfo validation checks region ordering/count limits and bounds `extraLen` by the mapped extra-BI page capacity. The framebuffer extra-BI parser validates chunk lengths and framebuffer arithmetic/ranges before retaining metadata. Add malformed chunk alignment/sequence tests; the BootInfo producer is the trusted seL4 boot chain, but parser hardening remains appropriate.
- The inspected service teardown paths suspend the affected TCB(s) before VSpace cleanup; the isolated-child fault path suspends after the expected fault before deleting its TCB and cleaning the VSpace. This is a positive lifecycle invariant observed in the current call paths, not a general proof for all error paths.
- `prepare_service_vspace` reuses the embedded ELF program-header table after the validation stage. Keep this call ordering explicit if code is refactored; consider passing a validated parsed-image object rather than reparsing global bytes.

### No confirmed vulnerability from this pass

No exploitable vulnerability is asserted from these selected ranges. Remaining review includes complete error-path resource cleanup, all callers and invariants, fuzzing malformed ELF/BootInfo, independent review, and actual compile/test evidence. The initial build-profile policy gap remains open.

## ELF loader/parser findings and remediation work (2026-12-24)

The following issues were found while comparing the privileged runtime parser with the host-side ELF verifier. They were hardening/consistency defects; no code-execution exploit was demonstrated.

| ID | Severity | Location at audit baseline | Finding | Remediation in current PR |
|---|---|---|---|---|
| HIOS-AUDIT-ELF-001 | Hardening / P2 | bootstrap/src/main.c:175-260 at baseline 911fa20 | The C parser bounded each PT_LOAD to one aligned page but did not reject two PT_LOAD headers naming the same virtual page. The Python verifier rejected page overlap. A duplicate mapping would be expected to fail during seL4 mapping and abort child setup; no W+X or privilege escalation was demonstrated. | Extracted a shared host-testable C validator; it rejects duplicate load pages before mapping. Added a C regression case. |
| HIOS-AUDIT-ELF-002 | Validator consistency / P2 | tools/verify_hios_child_elf.py:57-93 at baseline | The Python verifier retained only the last PT_GNU_STACK entry, so an executable stack header followed by a non-executable one could pass. The C parser rejected an executable entry. | Both validators now require exactly one non-executable GNU_STACK entry; added a duplicate-header regression case. |
| HIOS-AUDIT-ELF-003 | Validator consistency / P2 | Python verifier vs. validate_embedded_child_elf | The main-branch contract is three single-page PT_LOAD segments; the runtime loader previously mapped one RX frame only. | Draft PR #52 keeps exactly three PT_LOAD segments, allows one-to-eight RX pages, retains single-page R/RW segments, checks page-level overlap and enforces the same bound in both Python and C validators. Exact-head host tests pass; keep the finding open on main until merge. |
| HIOS-AUDIT-BUILD-001 | Build-gate gap / P2 | bootstrap/CMakeLists.txt at baseline | The host ELF verifier ran in CI after the build but was not a dependency of the local CMake embed step. A local build could embed an ELF without running that verifier. | Added the verifier as a command and dependency before the ELF is embedded. |

### ELF validator implementation merged in PR #43

| File | Blob SHA | Lines | Review status |
|---|---|---:|---|
| bootstrap/include/hios_elf.h | 248e9356716a1e973d9f44de413550c7939f4ffc | 39 | PASS 1 — API reviewed; CI passed, no final sign-off |
| bootstrap/src/hios_elf.c | 7b0eec22e041deec6ed379a1382b609a5a45b81b | 211 | PASS 1 — manual implementation review; 15 host C checks passed, no final sign-off |
| bootstrap/src/main.c | 7fbbb76184b67934325d08d09c4b68be4c6ff33f | 4590 | PARTIAL — validator integrated; VSpace lifecycle and cleanup remain under review |
| bootstrap/CMakeLists.txt | 8fb8688005ddb4ed453ebcb76507c812fada5302 | 65 | PASS 1 — CMake pre-embed verifier passed in QEMU/UEFI CI |
| tools/verify_hios_child_elf.py | 233d67e85ed51b91601f31a172686f06dd227021 | 141 | PASS 1 — manual review; Python tests passed, no final sign-off |
| tests/c/hios_elf_test.c | 9ea601d183c0ab0c52dcd1198f31ba7f88e03c56 | 168 | PASS 1 — regression cases added; 15 C host checks passed, no final sign-off |
| tests/test_hios_child_elf.py | 60ecc820139ecddbdefbea85805472d3fcaab004 | 104 | PASS 1 — regression cases added; Python suite passed, no final sign-off |
| .github/workflows/python-tests.yml | d2760fd6f05c80458bfb4ec8c9dc1e7faa54baee | 104 | PASS 1 — 15 C validator checks and 103 Python tests passed |
| .github/workflows/hios-bootstrap-qemu.yml | e0b691328e267ed12134ef5e838573a51f15af87 | 516 | PASS 1 — staging fix, QEMU and UEFI/OVMF workflows passed |

The new C validator uses bounded range arithmetic, memcpy for potentially unaligned on-disk structures, compile-time ELF structure-size assertions, fixed x86-64/4 KiB constraints, duplicate-page rejection, a single non-executable GNU_STACK entry, exact segment layout and relocation-section rejection. The same contract is enforced by the Python verifier.

**Validation status — PR #43 merged as `7c6f85ae45f346964a59198dc16e0ea73559fa3a`:**
- Host-side CI: GCC 13.3 compiled and ran 15 C validator checks; Python unittest discovery passed 103 tests.
- Native x86_64/QEMU: PASS. CMake ran the verifier before embedding; the built child ELF was accepted; root task linked with the extracted validator and reached the required bootstrap marker.
- UEFI/GRUB2/OVMF: PASS on the final PR head.
- Hosted workflow lint: PASS.
- X64 one-session proof checkpoint: SKIPPED; no formal proof claim.
- No local test/build execution is claimed. These CI results validate the tested paths only; they are not a full security sign-off.

## VSpace and service lifecycle rollback audit — pass 2 (2026-12-24)

Baseline: main commit `7c6f85ae45f346964a59198dc16e0ea73559fa3a`; `bootstrap/src/main.c` blob `7fbbb76184b67934325d08d09c4b68be4c6ff33f`, 4,590 lines. Method: manual control-flow review of the complete VSpace construction and teardown functions and their call sites. No local execution or fault injection was performed in this pass.

### Findings

| ID | Severity | Exact range | Finding | Evidence / impact |
|---|---|---|---|---|
| HIOS-AUDIT-VSPACE-001 | P2 | `bootstrap/src/main.c` child VSpace construction | Baseline child VSpace construction could return after partial retype/map without invoking cleanup. PR #46 (merged to main) integrates the rollback journal, reserves inverse actions before retype/map, and invokes rollback on failed setup. | PARTIAL. PR #46 closes the basic partial-construction leak path. Remaining assurance gaps: failure injection at each actual seL4 retype/map/configure step, plus review of failures that occur before the transaction is initialized. No exploit is demonstrated. |
| HIOS-AUDIT-VSPACE-002 | P2 | `bootstrap/src/main.c` child VSpace rollback | Baseline cleanup had no per-resource retry state. PR #46 replaces the child teardown sequence with a dependency-ordered rollback journal, retrying pending actions and preserving completed actions. | PARTIAL. Host tests cover ordering and a modeled suspend failure, but actual seL4 syscall failure injection across every unmap/delete/revoke stage remains outstanding. |
| HIOS-AUDIT-SERVICE-001 | P2 | `bootstrap/src/main.c` service VSpace construction | Baseline service construction returned on partial retype/map/configuration failure without a transaction. PR #47 (open, non-draft) reserves rollback actions before service retypes/maps and routes failures after transaction initialization through fail-closed cleanup of services and owned untyped sources. | PARTIAL / PR #47 pending merge. Early source selection/root-object failures before transaction initialization remain outside the journal; actual seL4 syscall fault injection is not yet exhaustive. No privilege escalation is demonstrated. |
| HIOS-AUDIT-SERVICE-002 | P2 | `bootstrap/src/main.c` service teardown | Baseline teardown lacked progress tracking. PR #47 adds dependency-ordered service VSpace rollback, suspend-before-unmap, per-cap delete tracking and source revoke after owned caps are gone. | PARTIAL / PR #47 pending merge. Host tests model rollback order and suspend retry; exhaustive injected failures at actual service unmap/delete/revoke syscalls remain required. |

### Additional TCB lifecycle finding

| ID | Severity | Exact ranges | Finding | Disposition |
|---|---|---|---|---|
| HIOS-AUDIT-TCB-001 | P2 | Child, service and resident-supervisor TCB lifecycle | PR #46 (merged) journals child TCB suspension/deletion and makes child VSpace cleanup depend on successful suspension. PR #47 (open, non-draft) adds service TCB suspend/delete actions and routes post-initialization service failures through rollback. | PARTIAL. Service lifecycle coverage is proposed in PR #47; resident-supervisor startup/invalid READY-handshake paths remain outside the service transaction. Actual TCB syscall failure injection and exhaustive post-resume path coverage remain outstanding. No privilege escalation is demonstrated. |

### Positive invariants observed

- Normal service teardown call sites suspend the client/server TCBs before calling `cleanup_service_vspace` (lines 2731-2737 and 2932-2942).
- Child VSpace teardown now suspends and deletes the child TCB through the journal before unmapping frames/page tables; the CNode/endpoints are deleted after VSpace rollback. This is implemented in PR #46 and awaits CI/fault-path validation.
- Service page tables are unmapped before their capability slots are deleted (cleanup function, lines 2247-2284).

### Remediation status — partial child VSpace integration in PR #46

- Child VSpace now reserves a delete action before each retype/copy and an unmap action before each frame/page-table map.
- Temporary parent staging mappings are journaled and marked complete only after successful immediate unmap; the intentionally retained shared-parent mapping remains pending until teardown.
- Child page-table hierarchy is unwound in dependency order: frame mappings, child PT, PD, PDPT; parent PT unmap is independent after frame unmaps.
- TCB suspension is itself a journal action. TCB deletion itself depends on successful suspension. Every child frame/page-table unmap depends on TCB deletion, and every VSpace capability deletion depends on completed unmaps; if suspension or TCB deletion fails, dependent cleanup remains pending.
- The source Untyped revoke is last and depends on deletion of all created/copy capabilities.
- The context has static lifetime in the caller, so failed rollback state is not lost when setup returns. Cleanup retries transient failures up to three times.
- Reused framebuffer parent page-table capability is deliberately not deleted; its presence is checked after rollback.
- Host tests model a one-shot TCB-suspend failure and assert the order suspend → delete TCB → unmap frames → unmap tables → delete VSpace caps → revoke source. Latest host job `159545701047` PASS: `HIOS_ROLLBACK_TEST checks=136 failures=0`; ASan/UBSan PASS; Python unittest discovery PASS (103 tests).

**Still not implemented:** service VSpace journaling, supervisor/service post-resume containment, syscall-level fault injection after every real seL4 operation, and exhaustive cleanup failure injection. Latest host job `159547743398` PASS: 136 rollback assertions, ASan/UBSan PASS, 103 Python tests PASS. Native QEMU job `159547871292` PASS: 10 independent cold runs, full Bootstrap/service/supervisor/isolation/W^X/cleanup markers, and NX-disabled fail-closed test. Workflow lint PASS; UEFI/GRUB2/OVMF remains in progress. Do not mark any lifecycle finding closed until those checks pass.

These are lifecycle/reliability/security-hardening findings, not evidence of an exploitable remote vulnerability.


## Rollback journal core — PR #45 (2026-12-24)

| File | Blob SHA | Lines | Review status |
|---|---|---:|---|
| `bootstrap/include/hios_rollback.h` | `4a4a6a2cc51a69325fb42d9eb3eaf0e18afdc84e` | 89 | PASS 1 — API review and host/sanitizer tests passed; no integration sign-off |
| `bootstrap/src/hios_rollback.c` | `47ecc0745a50fb8c3d2439926becb7a5c13fb2ec` | 215 | PASS 1 — dependency DAG, retries and completion markers passed host/sanitizer tests; no integration sign-off |
| `tests/c/hios_rollback_test.c` | `ed0d65372800695e3c75ad6117b5b69c9bfd0e4f` | 194 | PASS 1 — 118 host assertions and ASan/UBSan run passed |
| `bootstrap/CMakeLists.txt` | `026691ce7364adfb73e41df29aee5ad87c880bb1` | 66 | PARTIAL — journal added to target; QEMU/UEFI CI pending |
| `.github/workflows/python-tests.yml` | `e77eedf44c4aa34c55ca62b7ae13126a818082c9` | 125 | PASS 1 — GCC strict build, 111 host assertions, ASan/UBSan and 103 Python tests passed |

The journal uses fixed storage (64 actions, no heap allocation), reverse-order execution, explicit single-action dependency edges, retry retention for failed actions, independent-action continuation, and a clear operation that refuses to discard pending work. Dependency tokens must resolve to a later-registered action, ensuring a rollback dependency is visited earlier in reverse order.

**Scope limitation:** this is a tested generic primitive only. It is not yet called by child/service VSpace construction or cleanup. Findings HIOS-AUDIT-VSPACE-001/002 and HIOS-AUDIT-SERVICE-001/002 remain OPEN. No lifecycle defect is closed by this PR until integration and fault-injection tests exist.

**Validation history:** the initial single-edge journal head passed host CI with 95 assertions. Intermediate multi-edge revisions exposed two issues (a missing `<stdbool.h>` include and an escaped newline in the test source); both were corrected before the current successful run. Latest PR #45 final-head checks: host rollback tests, ASan/UBSan, Python suite (103 tests), native x86_64/QEMU, UEFI/GRUB2/OVMF, and workflow lint PASS. X64 one-session proof checkpoint SKIPPED.


## Child VSpace rollback integration — PR #46 (2026-12-24)

| File | Blob SHA | Lines | Review status |
|---|---|---:|---|
| \`bootstrap/src/main.c\` | \`44237a3f24ef6026c515ee7648ff8ae8d474cd71\` | 4971 | NOT REVIEWED — CI and runtime validation pending |
| \`tests/c/hios_rollback_test.c\` | \`d79b87ad92667c49b8cc85404ac29883926a73aa\` | 238 | PASS 1 — 136 host assertions and ASan/UBSan pass; source integration pending QEMU/OVMF |

Source ranges: child rollback context and callbacks \`203-590\`; child VSpace setup \`628-929\`; journal cleanup and retry wrapper \`931-1000\`; caller error and normal teardown \`3942-4005\`.

The journal is integrated only into the isolated child VSpace path. Service VSpace still uses the prior non-journaled path. Host dependency tests model suspension failure/retry ordering, but they do not inject failures into seL4 syscalls or prove kernel syscall atomicity. Runtime validation must confirm that the successful path retains the existing prototype behavior and that the new teardown order does not disturb the reused framebuffer page table.



## 2026-12-24 — current-main synchronization and additional findings

Current repository baseline: `main` at `7d6edf11b903fc5a682065bba693afb9c9e9397c`. The inventory table above remains a historical inventory for baseline `8629ecf2180567fa6b29f3b68477a88057b7cf85`; its 122-file count and recorded blob hashes must not be treated as current. The current main tree contains 129 tracked file blobs (148 tree entries including directories). A new exact-HEAD inventory and complete line coverage still need to be generated.

### Additional findings observed during this session

| ID | Severity | Location | Finding | Disposition |
|---|---|---|---|---|
| HIOS-AUDIT-BOOTINFO-001 | Input validation / P2 | `tools/hios_untyped_inventory.py` | The inventory builder accepted manually constructed `BootInfo` objects whose untyped CNode slot interval extended beyond root CNode capacity or overlapped fixed initial capability slots. The normal binary parser rejected these cases, but the inventory helper advertised independent validation of synthetic/future objects. | OPEN on main. Draft PR #51 validates CNode size bits, slot interval bounds and fixed-slot overlap; host Python tests, C tests and rollback ASan/UBSan passed on exact head. Keep open until reviewed and merged. No allocator or retype action is performed by this helper. |
| HIOS-AUDIT-MANIFEST-001 | P2 | `tools/hios_build_manifest.py:44-84, 180-208` | Provenance inputs `SHA256SUMS` and `bootstrap-run-identity.json` were read without rejecting symlinks; output paths `BUILD-MANIFEST.json` and `BUILD-MANIFEST.sha256` were written with APIs that follow pre-existing symlinks. A crafted artifact directory could redirect a write after input hashes were checked, or substitute an external identity/checksum file. | OPEN on main. Draft PR #48 adds regular-file checks for these inputs, atomic temporary-file replacement for outputs and symlink regression tests. Exact-head host tests (106 Python tests), native QEMU and UEFI/OVMF (ten cold boots) passed on `5402a749`; keep OPEN on main until the PR is reviewed and merged. |
| HIOS-AUDIT-CI-001 | Supply-chain hardening / P2 | `.github/workflows/*.yml` | GitHub Actions on main are referenced by mutable major tags (examples: `actions/checkout@v4`, `actions/upload-artifact@v4`, `actions/setup-python@v5`, `actions/cache/restore@v4`). A tag can move independently of the repository commit, so workflow behavior is not fully pinned to immutable action commits. | OPEN on main. Draft PR #50 pins all external actions in seven workflow files to full commit SHAs whose GitHub commit metadata reports valid signatures; host tests, QEMU, UEFI/OVMF and workflow lint jobs passed on its exact head. Keep open until reviewed and merged. No compromised action is asserted. |
| HIOS-AUDIT-GOV-001 | Repository governance / P2 | GitHub `main` branch settings | The GitHub branch metadata reports `protected=false`; required status checks and a protected merge gate are therefore not enforced by branch protection. | OPEN. Recommend owner review of branch protection, required CI checks and review policy. No settings were changed. |
| HIOS-AUDIT-DOC-001 | Documentation integrity / P2 | `docs/STATUS.md`, this ledger | The previous status chronology ended by identifying `main` as `ef25f615...`, while current main is `7d6edf11...`. This ledger's top-level inventory is also based on an older 122-file snapshot. | OPEN on main. Draft documentation update PR adds the current status snapshot and a requirements coverage matrix; the historical inventory still requires a fresh current-HEAD inventory. |

### Service rollback integration status — PR #47

PR [#47](https://github.com/alexalxandrov/HIOS/pull/47) now integrates the journal into server/client service VSpace lifecycle on branch commit `8d7f23319e85b021b3b308b7d10996672c924e83`. Exact-head host tests, native QEMU and UEFI/GRUB2/OVMF all passed; the UEFI run completed ten cold OVMF boots with GOP write/readback.

This is a material remediation of the earlier service rollback findings, but it is not merged into `main` and is not a final closure:
- Host tests model the dependency graph; they do not inject failures into actual seL4 syscalls.
- The resident Supervisor's own startup/READY-handshake containment remains outside the service transaction.
- Failures before service transaction initialization (early source selection/root-object creation) remain outside the journal.
- Exhaustive failure injection at each real retype, map, unmap, delete, suspend and revoke operation remains outstanding.

Therefore HIOS-AUDIT-SERVICE-001/002 and the service-related portion of HIOS-AUDIT-TCB-001 remain OPEN pending review, syscall-level fault injection, regression evidence and merge. No lifecycle finding is closed solely by happy-path CI.

### Child VSpace rollback integration status — PR #46

The child VSpace rollback work from PR #46 is present in current main. Current-main host tests, QEMU and UEFI workflows passed on `7d6edf11...`. The old PR #46 "validation pending" note above is historical and superseded by these exact-main workflow results. However, the generic rollback test still does not establish correctness under failure of every actual seL4 syscall; complete syscall-level fault injection remains open.

### Scope remains open

No file has `AUDIT COMPLETE`. The manual review of `main.c` is still partial; the new service lifecycle changes require a fresh line-level review. The inventory must be regenerated against current main before any file-level status is upgraded. CI success, source hashes and boot markers are supporting evidence only, not a security sign-off.


### Debug-profile finding clarification from exact build evidence

The initial wording of HIOS-AUDIT-CONFIG-001 should not be read as evidence that the child ELF contains no debug information. Inspection of the exact PR #47 QEMU evidence artifact from run `51622388065` showed:

- `CMAKE_BUILD_TYPE=Debug` and `KernelDebugBuild=ON` in the captured `CMakeCache.txt`.
- The child ELF contains `.debug_info`, `.debug_abbrev`, `.debug_line`, `.debug_frame` and symbol/string tables.
- The loadable RX `.text` section is `0x0fe4` bytes (4,068 bytes) inside the single 4-KiB page enforced by `bootstrap/child/child.ld`, leaving only 28 bytes.
- The child target still explicitly defines `NDEBUG`, uses `-Os`, uses `-fomit-frame-pointer`, disables runtime unwind tables and disables stack protector. The ELF's `.debug_frame` is present, so the absence of runtime `.eh_frame` must not be described as absence of all unwind/debug metadata.

The original finding was a policy gap, not a confirmed vulnerability. The one-page RX constraint was subsequently raised as an explicit architecture decision and the owner approved expansion. Draft PR #52 implements up to eight RX pages, per-page frames and service mappings, `-Og -g3`, assertions and frame pointers. Exact-head host tests, ten cold QEMU runs and ten cold UEFI/OVMF boots pass; OVMF read back all 588 GOP banner pixels. The remaining debug-profile exceptions are stack protection (no trusted canary seed yet) and runtime unwind tables (no unwinder); `.debug_frame` is retained for debugger backtraces. The finding remains OPEN on main until PR #52 is reviewed and merged.


### GitHub Actions immutable pinning — PR #50

Draft PR [#50](https://github.com/alexalxandrov/HIOS/pull/50) pins all external GitHub Actions in the repository's nine workflow files to full commit SHAs. The upstream tag references were resolved and the commit metadata reports valid signatures for each pinned action. Exact-head host tests, QEMU, UEFI/OVMF (ten cold boots), and the applicable workflow lint/actionlint jobs passed. Formal l4v proof jobs were skipped by their explicit pull-request policy. The finding remains OPEN on main until review and merge; branch protection is a separate owner decision.


### Untyped inventory CNode bounds — PR #51

Draft PR [#51](https://github.com/alexalxandrov/HIOS/pull/51) hardens `build_untyped_inventory()` for manually constructed/future `BootInfo` objects by checking root CNode size bits, untyped slot region end against CNode capacity, and overlap with fixed initial capability slots. Exact-head Python tests, C tests and rollback ASan/UBSan passed. The helper remains a non-mutating metadata inventory; no allocator or retype behavior was added. Finding HIOS-AUDIT-BOOTINFO-001 remains OPEN on main until reviewed and merged.
