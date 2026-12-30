# FS-10 current-baseline CI and artifact evidence

**Baseline:** 39baddd5285347d0528154bbf57c82c2f459ec24  
**Date:** 2026-12-30 UTC  
**Nature of evidence:** previously completed GitHub Actions results inspected by the audit reviewer; not re-run locally in this environment.

## Exact-baseline runs

- Storage Host Core run [#52832797274](https://github.com/alexalxandrov/HIOS/actions/runs/52832797274) — PASS. CTest 29/29, ASan/UBSan and storage parser fuzz smoke 5,000 iterations. The fuzz target covers GPT/ext2/ext4/JBD2/VFS parsing; it is not an ext4 writer fuzz campaign.
- Python run [#52832797651](https://github.com/alexalxandrov/HIOS/actions/runs/52832797651) — PASS; 121 tests.
- Bootstrap/QEMU run [#52832797280](https://github.com/alexalxandrov/HIOS/actions/runs/52832797280) — PASS; ten cold-run logs and Supervisor timeout/rollback scenarios are included in the artifact. Emulator evidence only.

## Downloaded bootstrap artifact

- Actions artifact [#18275345871](https://github.com/alexalxandrov/HIOS/actions/runs/52832797280/artifacts/18275345871)
- ZIP SHA-256: 0b1ca715757318b693346f58a163015bdcf88c2ad1044ae8b379c20e8a342fe7
- kernel.elf SHA-256: 457a77cc462cf11cb11333255667bc61c76c0d66ef1969d14383fefb479d02d1
- hios-bootstrap.elf SHA-256: ccaa16f263e2c422be20e015d9d5044e5e632af2ac607b5627f8cea240ca2363
- hios-child-payload.elf SHA-256: 25e3b90d7ea6f2b2bd9a0facfe4613cd35ff316601acc57a07414e32b411c5ef

Child and bootstrap ELF reports show separate RX/RO/RW segments and non-executable stack policy. The kernel ELF report shows three PT_LOAD entries all marked RWE; see HIOS-AUDIT-WX-001. This evidence alone does not prove effective runtime page-table permissions.

## Not established by these runs

- No fresh exact-baseline OVMF result was confirmed in this audit. PR #130 implementation-head OVMF evidence is not relabelled as a merge-commit run.
- No physical Target 001 validation, device DMA/interrupt remapping, real NVMe/USB/I2C controller operation, Secure Boot, firmware/EFI write or physical recovery test.
- No formal theorem result or proof of the linked kernel binary.
- No local rebuild, test, sanitizer, fuzz or fault-injection run by this auditor; the container could not resolve github.com for a clone.