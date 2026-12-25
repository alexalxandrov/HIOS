# FatFs R0.16 security patch notes

The pinned Zephyr mirror snapshot records:
- upstream patch-1 (2025-09-13): minimum FAT volume size lowered to 64 sectors;
- upstream patch-2 (2026-07-10): FAT-size bound protecting FAT32 BPB arithmetic, minimum exFAT cluster count, and bounded exFAT volume-label length;
- local fix for CVE-2026-6686: zeroes the region exposed when `f_lseek` extends a file, preventing a later read from disclosing residual sector data;
- readability-only clarification around CVE-2026-6685's cached-sector range check.

HIOS uses this patched source snapshot, compiles out write APIs and disables exFAT and LFN. This does not replace fuzzing, exact-source review or future upstream re-baselining.

Official patch page: https://elm-chan.org/fsw/ff/patches.html
Pinned mirror README: https://github.com/zephyrproject-rtos/fatfs/blob/4f60a12c58c3de4246857ad87c40239ecd93349b/README
