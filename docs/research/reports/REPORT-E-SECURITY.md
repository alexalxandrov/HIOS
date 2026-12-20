# Report E — platform security, boot chain, DMA and file trust

Status: **INITIAL RESEARCH SYNTHESIS — PARTIAL**. Checked 2026-12-20. This report does not change firmware, keys, disks or host configuration; it does not claim HIOS is secure or validated.

## 1. Executive conclusion

1. **The first hard security gate for HIOS device drivers is DMA containment, not antivirus.** Initialize and validate Intel VT-d from firmware-provided ACPI DMAR information before granting bus-mastering devices access to memory. The OS must control device-to-domain mappings, invalidation completion, interrupt remapping and reset/restart.
2. **A Linux-observed IOMMU group is not the same as a HIOS capability boundary.** Target 001's xHCI controller shares a group with an Intel shared-SRAM function. HIOS should initially treat the pair as one assignment/isolation unit, unless the actual platform topology and supported ACS features justify a narrower boundary.
3. **The collected boot already demonstrates useful hardware support, but not HIOS readiness.** Linux observed VT-d units, translated default DMA domains, queued invalidation and interrupt remapping. Secure Boot was disabled at collection time; a TPM 2.0 device was exposed. TPM presence does not prove provisioning, ownership, secure firmware state, or measured-boot validation.
4. **Secure Boot and measured boot solve different problems.** UEFI Secure Boot authenticates EFI images according to PK/KEK/db/dbx policy; TPM measured boot records measurements in PCRs and an event log. Measurements do not block an image by themselves. HIOS must verify the measurements against an owner-controlled policy if it wants to act on them.
5. **HIOS should use owner-controlled signing keys and an explicit recovery path.** Keep boot-image signing, package/release signing and TPM-sealing policy separate. Keep root/recovery private keys offline. A key-loss or bad firmware-key update must not permanently brick the owner's system.
6. **Never turn on unrestricted DMA to make a driver work.** Unknown or non-isolatable DMA devices remain disabled or quarantined; Thunderbolt PCIe tunnelling stays off until the device authorization and IOMMU lifecycle are tested.
7. **File scanning is one admission signal, not a safety proof.** Quarantine untrusted input, compute content identity, parse it in isolated services with resource limits, verify provenance/signatures, and enforce execution policy separately. A scanner or policy-service crash must not convert “unknown” into “allowed”.
8. **The secure boot chain is part of the TCB.** seL4 verification does not cover kernel startup/boot code; L4Re SSK certification has its own exact assumptions. HIOS must measure/verify its own EFI loader, kernel, initial policy and system services.
9. **Fail closed, but preserve recovery.** When the policy, IOMMU or signature service cannot establish trust, block new device authority or execution and keep a recovery environment. Do not make routine boot depend on a network verifier.
10. **No irreversible firmware action now.** Target 001 currently has Secure Boot disabled. Do not enrol keys, change UEFI mode, toggle VT-d/Thunderbolt policy, or write EFI variables until a verified recovery method and explicit owner approval exist.

## 2. Scope and target facts

Target 001 observations from `docs/PLATFORM_TARGET_001.md`:

| Feature | Collected observation | Interpretation |
|---|---|---|
| Boot | UEFI | A native x86-64 EFI loader is feasible in principle; exact HIOS boot is untested |
| Secure Boot | Disabled at collection time | Firmware was not verifying EFI boot images via Secure Boot on this boot |
| TPM | TPM 2.0 device exposed as `tpm0` | Does not establish provisioning, PCR policy, firmware correctness or key ownership |
| VT-d / IOMMU | Linux DMAR init logs, two remapping units observed, translated default domain | Hardware/firmware path worked on this Linux boot; HIOS must re-discover and configure it |
| Queued invalidation | Enabled by Linux | Useful capability; HIOS must implement and verify its own invalidation and completion ordering |
| Interrupt remapping | Enabled by Linux in x2APIC mode | HIOS should use it if validated; Linux observation is not HIOS enforcement |
| IOMMU grouping | 23 groups (0–22) | A Linux driver-assignment view, not proof of ACS or exact hardware isolation |
| xHCI group | 00:14.0 + 00:14.2 shared SRAM | Initially treat as one device group |
| Group 12 | LPC, HDA, SMBus and SPI functions | Do not assign these functions independently based on this report |

Raw host reports remain local and should not be committed. The profile does not establish every UEFI setup setting, active TPM hierarchy, key state, ACPI DMAR contents, PCIe ACS capability, or whether firmware performed DMA before OS control.

## 3. Boot-chain model

Proposed HIOS chain:

```
CPU reset / platform firmware
    |
    +-- Secure Boot policy (if enabled): authenticate EFI image
    |
    +-- TPM measurements + firmware event log (if enabled/supported)
            |
            v
HIOS EFI boot manager
    |  verify signed boot manifest, kernel and required early modules
    |  extend HIOS stage measurements into TPM PCRs
    v
HIOS kernel entry
    |  validate CPU features / memory map / EFI handoff
    |  establish page tables, APIC/timer and minimal console
    v
ACPI + PCI discovery
    |  parse DMAR, device scopes, reserved memory regions,
    |  root-port topology and interrupt-remapping capabilities
    v
IOMMU + interrupt-remapping initialization
    |  no untrusted bus-master device enabled before a safe domain exists
    v
Initial authority manager / device manager
    |  assign whole isolation groups; grant bounded DMA/MMIO/IRQ resources
    v
Native services and drivers
    |  verify signed service manifests and record provenance
    v
User session / desktop
```

Secure Boot authenticates boot applications and drivers under the UEFI image-validation policy and databases. It does not by itself measure every HIOS service loaded later, police runtime memory, establish DMA mappings, validate application data, or prove that an allowed binary is vulnerability-free.

The TPM event log describes measurements that were extended into PCRs. PCR values alone do not identify the files or events that produced them; the log must be replayed and checked against PCR values, with careful handling of algorithm banks, event types, missing records and log truncation. A valid quote can prove a TPM signed selected PCR state, not that HIOS policy correctly interprets that state.

## 4. Secure Boot and key ownership

### UEFI key roles

UEFI 2.10 describes:
- **PK (Platform Key):** establishes platform-owner trust and authorizes management of the key hierarchy.
- **KEK (Key Exchange Key):** authorizes updates to signature databases.
- **db:** authorized image signers and/or hashes.
- **dbx:** forbidden/revoked signatures and hashes.

The Secure Boot variables are authenticated UEFI variables. Changes are policy-controlled; in user mode, updates require signatures from the appropriate enrolled key. HIOS must preserve and understand the platform's existing recovery/default variables before proposing any change.

### HIOS key separation

Proposed, not accepted:
- A platform/firmware ownership key remains owner-controlled and should be stored offline.
- A dedicated HIOS EFI image signing key authorizes only boot-manager/kernel artifacts needed by UEFI.
- A separate release/manifest signing key authorizes kernel versions, system services, package manifests and update metadata.
- A separate recovery key authorizes recovery images and emergency rollback.
- TPM sealing keys are generated/protected by TPM policy and do not replace the offline signing keys.

Do not use a single key for every purpose. Do not let the running OS freely add itself to firmware `db` or rotate PK/KEK without an authenticated owner operation and rollback/recovery design. Publish revocation updates for compromised boot images and preserve a recovery path if an update is malformed.

### Measured boot and TPM use

TPM 2.0 PCRs are extended, not assigned: each measurement is combined with the previous PCR value. The firmware event log records the measured events and is available for later interpretation. The TCG PC Client Firmware Integrity Measurement specification describes a chain beginning with the platform's S-CRTM and proceeding through measured firmware modules to the OS bootloader; the bootloader then has to continue the chain for its own stages.

HIOS should:
1. read TPM capabilities and active algorithm banks; do not assume SHA-256 PCRs are available until confirmed;
2. collect and preserve the firmware event log before it is overwritten or discarded;
3. replay the log and compare calculated PCR values to TPM reads/quotes;
4. add measurements for the HIOS EFI loader, kernel, init manifest, policy version and critical early services;
5. maintain signed reference manifests for known-good releases;
6. define an explicit policy for unknown measurements: block sensitive key unsealing and report the cause, but keep a documented recovery procedure;
7. test firmware updates and HIOS updates for predictable PCR changes.

TPM presence is not equivalent to measured-boot assurance. Firmware implementation, S-CRTM assumptions, event-log completeness, TPM provisioning, PCR selection and reference values all matter. Remote attestation is a later project; HIOS does not need a cloud verifier to boot a personal workstation.

### Rollback and recovery

Secure Boot authenticates images but does not alone stop an attacker from booting an older, still-signed vulnerable release. HIOS needs a monotonic release/rollback policy that works with available TPM NV storage or another trusted monotonic mechanism, plus an owner-controlled recovery path. TPM NV indices and PCR policies need careful provisioning and backup; do not bind all recovery to one mutable firmware state.

Never test key enrolment, TPM clearing, NV index writes or EFI-variable changes on the primary machine as part of a routine development test. Use a disposable emulator first and require explicit owner approval for a physical change.

## 5. Intel VT-d / DMA security model

### Discovery and initialization

Intel VT-d is a DMA-remapping architecture, not a property that can be inferred from “IOMMU enabled” alone. The ACPI DMAR table describes remapping hardware units and device scopes; HIOS must parse the exact topology the firmware reports.

Minimum HIOS steps:
1. Preserve the EFI memory map and firmware-reserved regions.
2. Parse DMAR and its DRHD units, include-all flags, device scopes, relevant reserved-memory regions (RMRR), and interrupt-remapping capability.
3. Enumerate PCI segments, buses, devices, functions, bridges, root ports and requester IDs.
4. Resolve which remapping unit covers each requester and whether aliases or shared functions alter isolation.
5. Determine peer-to-peer paths and ACS capabilities; do not infer isolation solely from separate IOMMU groups in a Linux report.
6. Create default-deny domains with no broad identity mappings except narrowly justified firmware/platform reservations.
7. Install context and translation tables, perform required context-cache/IOTLB invalidations and wait for completion before trusting the new mapping state.
8. Enable interrupt remapping where supported and validate MSI/MSI-X routing and fault handling.
9. Only after the domain is valid, grant a device a bounded DMA aperture and enable bus mastering.
10. Log IOMMU faults and fail closed on unknown requesters, malformed tables, invalidation timeout or unsupported topology.

The IOMMU cannot correct malicious firmware or CPU/chipset defects. It also does not make a device safe to parse: device firmware, PCI configuration, DMA engines and interrupts remain part of the attack surface.

### Device assignment and service lifecycle

The IOMMU manager is privileged. Ordinary drivers request DMA buffers and mappings through a narrow HIOS API; they do not write global VT-d tables, choose arbitrary domains or map arbitrary physical memory.

A driver process crash is not permission to immediately reuse its DMA buffers. Safe recovery requires:
- stop new requests and mask device interrupts;
- command the device to quiesce where possible;
- disable bus mastering or isolate/reset the device through a trusted platform service;
- drain outstanding transactions and wait for the required remapping invalidations;
- revoke mappings and shared buffers;
- clear pending interrupt state;
- only then restart the driver or reassign the device.

If the device cannot be proven quiescent or reset, keep it isolated/disabled and reboot rather than reuse possibly DMA-reachable memory.

### IOMMU isolation groups and ACS

PCIe topology matters. Access Control Services can restrict peer-to-peer routing and help establish isolation between downstream devices. If ACS is missing or not enabled, two devices behind the same bridge/root port may be able to communicate without the expected isolation boundary. HIOS must understand the exact topology and ACS controls instead of trusting group labels copied from Linux.

Target-specific first-pass policy:
- NVMe (6f:00.0) and AX200 (6e:00.0) appeared in separate Linux IOMMU groups; they are candidates for individual domains, subject to HIOS discovery and ACS validation.
- xHCI (00:14.0) shares group 5 with shared SRAM (00:14.2); treat both as a group initially.
- group 12 (LPC/HDA/SMBus/SPI) must be treated as a shared group until platform-specific isolation is proven.
- Thunderbolt PCIe tunnelling and hotplug remain disabled until hotplug authorization, ACS, IOMMU reconfiguration and device-reset recovery have been implemented and tested.

### seL4/L4Re implications

seL4's verified-configuration documentation explicitly says that current verified configurations do not account for IOMMU/SMMU address translation or kernel startup. The existence of x86 `KernelIOMMU` code is not equivalent to verified DMA isolation.

L4Re has IOMMU/DMA-space mechanisms and a certified SSK product, but the exact evaluated SSK has its own configuration assumptions: PCI reassignment only after reboot and strong side-channel isolation constraints not straightforwardly met by a single-socket laptop. HIOS must evaluate its open framework configuration separately from SSK certification.

## 6. File-ingestion and execution-trust lifecycle

HIOS's goal of inspecting files from USB, network, removable media and local downloads needs a controlled object lifecycle rather than a promise to scan every byte perfectly.

Proposed object states:

```
UNTRUSTED_INPUT
    -> QUARANTINED
    -> IDENTIFIED (hash, size, type, source, metadata)
    -> PARSED_IN_SANDBOX (if parsing is necessary)
    -> SCANNED / SIGNATURE_CHECKED / POLICY_EVALUATED
    -> ALLOWED_FOR_SPECIFIC_USE | DENIED | UNKNOWN
    -> EXECUTION_AUTHORIZED (separate policy decision)
```

Key rules:
- Ingest untrusted objects into a quarantine namespace that ordinary applications cannot execute from.
- Bind scan results and policy decisions to a cryptographic object identity and version, not a filename or path.
- Never trust a filename extension or MIME string as authoritative type information.
- Parse archives and documents only in isolated low-authority services; enforce nesting, total expanded size, per-file size, decompression ratio, CPU, memory and time limits.
- Handle path traversal, symlink/hardlink escapes, duplicate paths, sparse files, alternate streams/extended attributes, embedded executables and recursive container formats.
- Keep the original object immutable; derived/extracted files receive new object IDs and provenance edges.
- Record signer identity, certificate chain, signature verification result, source origin, hashes, scanner engines/versions, policy version and timestamps.
- A valid signature proves an identity/integrity claim under a trust policy; it does not prove the content is benign.
- A clean scan is not permission to execute. Execution requires a separate policy decision based on provenance, signer, object identity, requested capability set, sandbox profile and owner policy.
- If a scanner crashes, reports malformed output, times out or becomes unavailable, result is UNKNOWN. Do not interpret UNKNOWN as ALLOW.
- On mutation, recompute identity and invalidate previous analysis decisions unless the storage layer can prove the exact content is unchanged.
- Memory-mapped files and content already in memory require execution-time integrity/control; scanning only at download time leaves a time-of-check/time-of-use gap.
- Encrypted archives cannot be inspected without keys. Mark contents unknown; never promise full inspection of encrypted data.
- Firmware, package-manager objects, shared libraries and system updates need signed provenance and immutable/verified storage, not just malware scanning.

## 7. Failure and abuse cases

| Event | Unsafe response | Required HIOS response |
|---|---|---|
| DMAR malformed or unknown device scope | Identity-map all RAM so the device works | Keep affected DMA device disabled; log reason and continue only with safe devices |
| IOMMU invalidation timeout | Free/reuse DMA memory immediately | Retain memory, isolate/reset device or reboot; report unrecoverable state |
| Device sends DMA outside aperture | Ignore fault or grant larger mapping automatically | Contain fault, quarantine requester, preserve evidence |
| xHCI driver crashes during transfer | Restart and reuse old DMA buffers | Mask IRQ, quiesce/reset, invalidate, revoke, then restart |
| ACS absent between devices | Assume separate PCI functions are isolated | Treat bridge/root-port group as one trust domain |
| TPM present but event log inconsistent | Ignore mismatch | Mark measured state unknown/untrusted; do not unseal sensitive keys |
| Secure Boot disabled | Claim image authentication anyway | Report policy state honestly; use HIOS's own verification stage and recovery policy |
| Firmware update changes PCRs | Permanently lock user out | Verify signed update; staged recovery/reference update; keep offline recovery key |
| Archive bomb / parser exploit | Parse in file manager with user authority | Sandboxed parser with hard resource limits and no execution/network/host write access |
| Scanner or policy service unavailable | Allow file to preserve usability | Quarantine/deny new execution; keep read-only access where policy permits |
| Clean scan but unsigned executable | Allow execution automatically | Separate provenance and execution policy; run in least-privilege sandbox or deny |

## 8. Security acceptance tests

### Boot and TPM
- Verify UEFI Secure Boot state and key database read-only; do not change it during inventory.
- Retrieve TPM capabilities, PCR banks, event log and firmware version without clearing or provisioning TPM.
- Replay event log and compare PCR values; test malformed/truncated event logs in a sandbox.
- Confirm HIOS loader measures all later HIOS stages and that update/rollback causes expected PCR differences.
- Test recovery boot with missing, revoked, malformed and older signed artifacts in an emulator before any physical deployment.

### DMA and device lifecycle
- Parse ACPI DMAR with malformed tables, duplicate scopes, missing DRHD coverage, reserved-region overlaps and unknown units.
- Reject devices not covered by a safe remapping domain.
- Confirm default-deny mappings, context/IOTLB invalidation completion and interrupt remapping.
- Use a disposable DMA test device or emulator to provoke unmapped-DMA faults and confirm containment.
- Test device reset while DMA is active, driver crash/restart, outstanding MSI/MSI-X and memory reuse.
- Verify group/ACS constraints and P2P isolation on actual hardware before enabling bus mastering.

### File trust
- Fuzz file-type detection, archive parsers, metadata and signature parser.
- Test ZIP/TAR path traversal, symlink/hardlink, nested compression, malformed central directories, zip bombs, encrypted archives and decompression limits.
- Replace an object after scan and confirm its prior decision is invalidated.
- Kill or stall the scanner/policy service and confirm UNKNOWN is not allowed to execute.
- Attempt path, hardlink, memory-map and TOCTOU bypasses.
- Confirm untrusted content cannot execute through desktop shell, file preview, shell script, browser download or package install without policy authorization.

## 9. Current security decisions vs unresolved decisions

**Proposed required properties:**
- IOMMU default-deny and explicit device/group ownership before enabling DMA.
- No device reassignment/restart until DMA quiescence and invalidation are proven.
- DMA-capable devices must not be assigned to untrusted drivers or allowed to bus-master unless both DMA translation and interrupt delivery are isolated and demonstrated.
- Secure Boot using HIOS-owned keys only after a recovery plan exists.
- Measured boot/event-log validation for the HIOS boot chain.
- Quarantine, object identity, parser sandboxing and independent execution policy.
- Fail-closed handling of unknown trust state, with a documented recovery route.

**Not decided:**
- Whether Secure Boot keys will replace OEM keys or coexist with them.
- Whether TPM-sealed keys are mandatory, optional or disabled in a recovery mode.
- Exact PCR selection, event types, signed reference-manifest format and rollback counter design.
- Whether HIOS will support a remote attestation service.
- Exact file scanners, sandbox syscall/capability profile and file-type registry.
- Whether unsupported devices are permanently disabled or conditionally allowed in a reduced-security profile.

ADR-0004 remains PROPOSED. This report does not authorize firmware changes or driver implementation.

## 10. seL4 17.0.0 release-specific qualification blocker (checked 2026-12-20)

The selected HIOS kernel baseline is standalone seL4 17.0.0 (ADR-0001 ACCEPTED). Its pinned release `CAVEATS.md` says VT-d was tested only on Intel Q35 Express and Intel 5500; on other chipsets seL4 may disable IOMMU support, hang during bootstrap or behave incorrectly. The same release does **not** provide VT-d IOMMU interrupt remapping for MSI/MSI-X. The X64 verified configuration excludes VT-d, and x86 `KernelIOMMU` remains unverified. Target 001's Linux log showing VT-d and interrupt remapping says nothing about whether seL4 17.0.0 can configure and enforce those controls.

**HIOS consequence:** the earlier generic recommendation to use interrupt remapping must not be interpreted as a feature delivered by seL4 17.0.0. Until HIOS demonstrates a separate, protected solution for both DMA and interrupt-source isolation, DMA-capable devices must remain bus-master-disabled or be excluded from untrusted driver assignment. A trusted-driver exception is a separate owner decision: the driver/resource manager becomes part of the TCB and the residual risk must be recorded. Do not silently treat signed drivers, Linux firmware setup, or an enabled BIOS switch as a substitute for runtime interrupt isolation.

The release CAVEATS also say that SMP is supported but not formally verified; the X64 verified configuration is single-core. The fast-path source/config discrepancy (`KernelFastpath=ON` in `X64_verified.cmake` versus no x64 fast-path proof in CAVEATS) is a separate open assurance item. See ADR-0001 and [SEL4-QUALIFICATION-PLAN.md](../SEL4-QUALIFICATION-PLAN.md).

**Updated DMA acceptance tests:**
- Inspect DMAR/DRHD/RMRR and PCIe requester/root-port/ACS/P2P topology; preserve xHCI + shared SRAM grouping until disproven.
- In emulation, test DMA default-deny, map/unmap, invalidation completion, faults, revoke-before-reuse and device reset races.
- Explicitly determine whether a secure MSI/MSI-X source/destination isolation path exists without seL4 17.0.0 VT-d interrupt remapping. If not, mark untrusted DMA-device support blocked; no bus mastering.
- Do not claim Target 001 VT-d compatibility from QEMU or Linux logs. Hardware qualification requires a separately approved recovery path and owner-approved physical test.

## 11. Primary sources

- Intel VT-d Architecture Specification, revision 5.0: https://cdrdv2-public.intel.com/831418/vt-directed-io-spec.pdf
- Intel VT-d Architecture Specification, DMA remapping and cache invalidation: https://cdrdv2-public.intel.com/774206/vt-directed-io-spec%20.pdf
- UEFI 2.10 Secure Boot and Driver Signing: https://uefi.org/specs/UEFI/2.10/32_Secure_Boot_and_Driver_Signing.html
- UEFI 2.10 Boot Manager, SecureBoot/PK/KEK variables: https://uefi.org/specs/UEFI/2.10/03_Boot_Manager.html
- TCG PC Client Platform Firmware Profile (TPM 2.0): https://trustedcomputinggroup.org/resource/pc-client-specific-platform-firmware-profile-specification/
- TCG PC Client Firmware Integrity Measurement Specification: https://trustedcomputinggroup.org/resource/pc-client-firmware-integrity-measurement-specification/
- TCG PC Client Reference Integrity Manifest Specification: https://trustedcomputinggroup.org/resource/tcg-pc-client-reference-integrity-manifest-specification/
- seL4 verified configurations: https://docs.sel4.systems/projects/sel4/verified-configurations.html
- seL4 17.0.0 release-specific caveats: https://github.com/seL4/seL4/blob/17.0.0/CAVEATS.md
- seL4 17.0.0 X64 verified configuration: https://github.com/seL4/seL4/blob/17.0.0/configs/X64_verified.cmake
- HIOS accepted kernel decision: ../../adr/0001-kernel-foundation.md
- HIOS seL4 qualification plan: ../SEL4-QUALIFICATION-PLAN.md
- L4Re IOMMU / Io documentation: https://www.l4re.org/doc/io.html
- HIOS Target 001 hardware profile: ../../PLATFORM_TARGET_001.md

---

**Current recommendation:** for seL4 17.0.0, keep DMA-capable devices bus-master-disabled and outside untrusted driver assignment until HIOS demonstrates both safe DMA translation and a separate interrupt-isolation solution. In parallel, build HIOS boot trust as two layers (UEFI authentication plus HIOS-measured stages); treat all untrusted file content as quarantined until policy explicitly allows a narrowly defined use.