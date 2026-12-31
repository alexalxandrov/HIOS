# HIOS FS-11 implementation roadmap — first accepted HPM design

**Status:** IN PROGRESS — architecture accepted; host reference tools started.  
**Decision authority:** owner approval on 2026-12-31.  
**Controlling record:** ADR-0013.  
**Wire format:** HPM v1 source-bundle specification.
**Source policy:** every installed HIOS executable/component is built locally from pinned authenticated source; no prebuilt executable/bytecode is accepted in HPM payloads.
**Boot/UI order:** source-built GRUB → source-built seL4/Bootstrap → graphical terminal with live console output → terminal READY → desktop; see ADR-0014 and the terminal-first plan.

## Milestones

| Milestone | Scope | Current state | Exit evidence |
|---|---|---|---|
| FS11-0 | Select package format, trust protocol, recipe model, Build Worker boundary and transaction publication | **COMPLETE — design only** | ADR-0013 accepted by owner authorization |
| FS11-1 | Host recipe validator and generation-commit reference model | **IMPLEMENTED — host only** | Python unit tests; no target or filesystem claim |
| FS11-2 | HPM1 parser/writer, deterministic CBOR validation, TUF root/targets/snapshot/timestamp verification and Ed25519 provider | **HOST-ONLY FORMAT LAYER IMPLEMENTED; TUF/Ed25519 OPEN** | Host malformed-input suite on exact revision; then authenticated TUF chain, crypto provider, target parser and FS-10 review |
| FS11-3 | Stage-0 bootstrap, source-built Stage-1 toolchain, source-built GRUB/seL4/Bootstrap and all HIOS components; source/recipe/dependency verification and max-debug provenance | OPEN | Reproducible native non-Docker bootstrap; complete source/toolchain closure; no prebuilt HIOS executable in install inputs |
| FS11-4 | Real Build Worker TCB and enforced resource/network/filesystem boundaries | BLOCKED BY FS-09/FS-10 | Actual seL4 TCB/CSpace/VSpace creation, PM resource enforcement, VFS grant/revoke, quiescence and fault rollback |
| FS11-5 | Real generation staging, active-pointer COW commit, restart recovery and rollback | BLOCKED BY STORAGE/VFS PROFILE | Larger files, nested directory trees, durable SYNC, exact JBD2 failure matrix and live VFS generation resolution |
| FS11-6 | Complete disposable GPT/FAT32 ESP + ext4 root system image | OPEN | Source-bound manifest, deterministic image check, clean install/upgrade/rollback and QEMU/OVMF evidence |
| FS11-7 | Release qualification | OPEN | FS-10 disposition, supply-chain review, release signing, trusted time, boot-chain/TPM/Secure Boot decisions and separate physical Target 001 gate |

## Source-only and terminal-first constraints

HPM v1 is a source-bundle format, not a prebuilt-binary distribution. It transports source inputs, patches, build metadata, notices and reviewed non-executable data assets only. Installation must locally build GRUB, seL4, HIOS Bootstrap and every installed HIOS component. Stage-0 is a temporary authenticated seed; Stage-1 is source-built and rebuilds the complete HIOS toolchain.

FS-09 PM-4T must deliver a live graphical terminal and boot-log output before the desktop shell/File Manager. It is independent of PM-3 VFS because the first terminal receives no VFS rights. PM-4 File Manager remains later; see [terminal-first boot plan](HIOS-TERMINAL-FIRST-BOOT-AND-SOURCE-BUILD-PLAN-20261231.md).

The UEFI OVMF workflow now downloads the pinned GRUB 2.16 source archive (SHA-256 checked), builds GRUB tools/modules from source, creates the GPT/FAT32 EFI image and records source provenance. On PR head `ed9820f76995c5d8fa5533f83ce9213369635746`, source compilation, image and provenance steps passed; OVMF cold-boot qualification was still running at the latest check. This validates the GRUB stage only, not complete source bootstrap or an installed source-built HIOS system.

## Implemented host-only foundation

tools/hpm_recipe.py validates the strict TOML recipe envelope, immutable source revision and source tree digest, explicit license files, exact dependency versions, fixed CMake/Meson adapters, max-debug-only profile, relative output paths and capability request syntax. It rejects arbitrary hooks and shell/install scripts. It does not fetch, build, verify cryptographic signatures or install anything.

tools/hpm_package.py implements a bounded host-only HPM1 header/manifest/payload parser and deterministic writer with a deliberately constrained RFC 8949 CBOR subset, exact schema validation, source-path and mode policy, contiguous offsets, SHA-256 checks, and executable/archive signature rejection. It does not authenticate the package: no TUF/Ed25519 validation, trusted root state, extraction, build or installation is implemented. Its unit tests reject malformed headers, non-deterministic CBOR, path/offset/hash violations and executable signatures.\n\ntools/hpm_generation.py is a disposable-directory reference model. It writes a complete immutable generation and its digest manifest, then atomically replaces one active-generation pointer file. Fault injection verifies old-generation retention before the pointer switch and new-generation activation after the switch. This validates the protocol model on the host filesystem only; it does not call HIOS ext4, JBD2, seL4, VFS or a physical disk.

## Critical dependencies and blockers

- FS-09 PM-3/PM-5 must provide a real per-worker capability/session lifecycle, revocation, quiescence and failure rollback. The current fixed VFS harness cannot host a general Build Worker safely.
- The current Process Manager resource ledger is metadata-only; actual frame/TCB/CSpace allocation enforcement is required before an untrusted compiler can be run.
- The accepted ext4/JBD2 profile currently limits files to 4 KiB and has a bounded namespace. It cannot store a useful compiler/toolchain or full system generation. Expand and re-qualify the filesystem profile before target install code.
- A TUF metadata verifier and Ed25519 implementation are not present. Select and import a vetted crypto provider only after exact revision, license, dependency, architecture and security review; until then, verification must fail closed.
- HIOS does not yet have a qualified Secure Boot/measured-boot trust chain or trusted clock. Full-disk rollback and TUF expiry/freeze resistance cannot be claimed until those trust inputs are addressed.
- FS-10 must review every HPM parser, crypto provider, builder adapter, worker authority path, transaction/recovery path and release workflow at exact blobs.

## Safety boundary

All current tools/tests operate on temporary directories and source text only. They do not touch the active owner NVMe, EFI System Partition, UEFI variables, firmware, Secure Boot keys or physical storage. A future physical installation step requires its own explicit authorization for the exact target and operation.
