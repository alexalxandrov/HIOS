# HIOS operating-system implementation plan

Status: **LIVING ENGINEERING ROADMAP — proposed work breakdown, not a claim of implementation or validation**.

This plan covers the operating system itself: from the current HIOS initial task to a repeatable first boot, isolated native services, storage, networking, input, graphics, desktop, applications and hardware qualification. The formal seL4 proof pipeline is a parallel qualification track, not a prerequisite for all HIOS development.

## 0. Milestones: what counts as a boot and a complete OS

- **F0 — kernel handoff:** pinned seL4 kernel and HIOS initial task load in disposable QEMU; serial output proves HIOS code reached its entry point. Existing prototype 0 demonstrates a limited version.
- **F1 — first meaningful HIOS boot:** HIOS validates its boot contract, creates required objects, starts a supervisor and isolated services, reports structured readiness, and fails/shuts down in a controlled way.
- **F2 — multi-service system:** at least two services have distinct CSpaces and VSpaces, communicate through bounded IPC, and one can fail/restart without corrupting the other.
- **F3 — text-mode system:** native console/terminal, logging, service control, persistent read-only system image and basic command interface.
- **F4 — graphical system:** framebuffer, input, compositor/window manager, terminal, file manager and settings as isolated services.
- **F5 — general-purpose OS:** reliable storage, network, USB/HID, audio, package/application runtime, signed updates/recovery and supported hardware profile.
- **F6 — hardware-qualified release:** repeatable installation and recovery on the selected physical target, documented device support and no unqualified DMA/bus-mastering path.

A QEMU first boot is not a physical laptop boot. A boot marker is not a usable OS. A working driver is not automatically isolated or safe.

## 1. Current verified baseline

- [x] ADR-0001 selects standalone upstream seL4 as the kernel foundation.
- [x] Initial-task prototype 0 reaches its readiness marker in disposable x86_64 PC99 QEMU; it reads bounded BootInfo metadata and creates no services.
- [x] Host-side BootInfo decoder and untyped inventory model exist with 53 tests.
- [x] Prototype 1 creates exactly one Endpoint from a RAM untyped and checks selected negative cases.
- [x] Prototype 2 creates a child TCB and separate CSpace, delegates an attenuated Endpoint and verifies zero-word IPC and cleanup.
- [ ] Distinct VSpaces and private mappings for child services.
- [ ] Production bootstrap, supervisor, service registry or stable ABI.
- [ ] Storage, network, USB, graphics, desktop, package manager, applications or physical boot.

Evidence and precise limits: ROADMAP.md; research/HIOS-BOOTSTRAP-PROTOTYPE-PLAN.md; research/CHILD-TCB-CSPACE-ISOLATION-PLAN.md.

## 2. Execution rules and architecture boundaries

1. **Two parallel tracks.** Continue seL4 source/proof/configuration qualification while implementing HIOS-owned code. Do not block safe host tests, QEMU bootstrap work, service protocols or software-only services on final CRefine.
2. **No unsupported trust claims.** X64 C-level refinement is not binary verification, HIOS verification, SMP proof, IOMMU qualification or hardware qualification.
3. **No device DMA before isolation.** Physical bus mastering and untrusted DMA-capable drivers remain disabled until DMA translation, interrupt routing/remapping, invalidation and fault containment are demonstrated for the actual platform.
4. **No authority by names or integers.** Capabilities convey authority. A service name, PID, slot number, pointer, pathname or device ID is never itself permission.
5. **Least authority by construction.** Ordinary services receive no untyped, root CNode, IRQ-control, device, PCI configuration, MMIO or I/O-page-table authority unless a reviewed contract requires it.
6. **No monolithic root process.** Bootstrap starts small and hands work to separate services. Its authority and eventual decomposition into bootstrap, resource manager and policy manager must be documented.
7. **No premature public ABI.** Keep ADR-0002 proposed until process isolation, IPC, revocation, restart and failure tests pass and the owner reviews the result.
8. **Reproducible, non-Docker build.** Pin source commits, toolchains and dependencies. Use GitHub-hosted CI for ordinary jobs; any larger runner must be explicitly provisioned as a disposable, isolated machine. Never use the owner's local AI machine as a runner.
9. **Evidence per milestone.** Preserve commit, configuration, build logs, serial output, test report and hashes. Negative tests must verify no unintended state change.
10. **Incremental merges.** One architectural boundary or testable feature per PR. A failed security gate blocks dependent features.

## 3. Phase A — finish the native service prototype (immediate priority)

**Goal:** prove HIOS can create genuinely isolated services and manage their authority.

### A1. Bootstrap hardening and boot contract
- [ ] Document exact entry contract: seL4 BootInfo fields used, initial CNode layout, untyped descriptor mapping, reserved slots and unsupported extras.
- [ ] Compare host decoder against captured live QEMU BootInfo fields; trace every claimed field to pinned kernel ABI.
- [ ] Define versioned boot-result record and deterministic serial log format with build ID and failure code.
- [ ] Replace ad-hoc slot arithmetic with bounded slot allocator; reserve ranges by object class and fail closed on exhaustion.
- [ ] Keep device untypeds excluded from general RAM allocation.
- [ ] Add property tests for slot exhaustion, integer overflow, overlap, duplicate descriptors and invalid object sizes.

**Exit gate:** clean hosted build and QEMU run; malformed BootInfo and exhausted-slot tests fail closed; no device authority is delegated.

### A2. Real address-space isolation
- [ ] Create independent VSpace roots for bootstrap, Service A and Service B using pinned seL4 17.0.0 APIs.
- [ ] Create/map independent page tables, code/data frames and IPC buffers; do not inherit a shared root VSpace as a shortcut.
- [ ] Define virtual layout, guard regions, stack bounds, IPC-buffer mapping and mapping ownership.
- [ ] Map one explicitly designated shared frame only for the shared-memory experiment; keep all other frames private.
- [ ] Add canary tests: Service A private writes are invisible to B and vice versa; shared page is visible only where granted.
- [ ] Attempt unauthorized frame mapping and cross-service TCB/VSpace/CSpace access; verify failure and unchanged state.
- [ ] Test teardown ordering so frames are not reused while mappings or derived capabilities remain.

**Exit gate:** two services have distinct CSpace and VSpace roots; private-memory isolation and explicit shared-page tests pass in repeated QEMU cold boots.

### A3. Typed IPC and asynchronous events
- [ ] Specify versioned internal envelope: protocol version, operation, request ID, service generation, flags, bounded payload length and result code.
- [ ] Implement synchronous request/reply over Endpoint with sender identity/badge checks.
- [ ] Implement notification-based asynchronous events separately from request/reply.
- [ ] Validate message label, length, operation, reserved bits, capability count/type and generation before side effects.
- [ ] Define maximum payload, in-flight requests, queue depth, overload response and timeout semantics.
- [ ] Define cancellation as an explicit state transition; timeout alone does not imply cancellation.
- [ ] Add malformed, truncated, oversized, unknown-version, unknown-operation, stale-generation and unexpected-capability tests.

**Exit gate:** protocol tests pass; malformed messages are rejected before side effects; overload is deterministic and bounded.

### A4. Capability lifecycle and service supervisor
- [ ] Define service descriptors as configuration, not authority; bootstrap mints exact capabilities required by each service.
- [ ] Implement capability copy/mint with minimum rights and distinct badges.
- [ ] Test capability transfer over IPC and receiver-side type/count validation.
- [ ] Implement revocation of derived capabilities and prove old handles become unusable.
- [ ] Add service states: created, starting, ready, stopping, failed, restarting, stopped.
- [ ] Assign monotonically increasing service generations; reject stale messages and handles after restart.
- [ ] Add heartbeat/death detection, bounded restart policy and crash-loop backoff.
- [ ] On failure, revoke authority, quiesce owned resources, clean mappings and only then reuse slots/frames.
- [ ] Test server/client crash, bootstrap refusal, repeated crash and restart while peer remains alive.

**Exit gate:** Service A can be terminated and replaced with a newer generation; Service B remains correct; stale capabilities cannot reach the replacement.

### A5. Shared memory and resource bounds
- [ ] Implement one page-sized shared buffer with explicit ownership transfer, sequence number and generation.
- [ ] Validate offset/length arithmetic, alignment, bounds and stale sequence.
- [ ] Clear shared contents before reuse where confidentiality requires it.
- [ ] Define scheduling parameters and service priorities for single-core baseline; make no real-time claims.
- [ ] Add CPU-time and memory/object quotas or explicit per-service budgets where supported.
- [ ] Document resources that cannot be limited and how exhaustion is handled.

**Exit gate:** bounded IPC/shared memory, crash handling and restart tests pass; ADR-0002 can be submitted for owner review, not auto-accepted.

## 4. Phase B — first meaningful HIOS boot (F1)

**Goal:** complete, repeatable HIOS bootstrap sequence in disposable QEMU.

- [ ] Define boot artifact contract: kernel ELF, initial task/rootserver, configuration, build ID and manifest.
- [ ] Select/document first development boot path; keep UEFI/physical installer separate. GRUB2 UEFI + Multiboot remains a candidate, not an accepted choice.
- [ ] Build reproducible PC99/QEMU boot image without Docker.
- [ ] Build a small HIOS boot supervisor that validates configuration and starts the minimum service set.
- [ ] Start at least logging and service-control/health services in separate protection domains.
- [ ] Add structured serial logging with severity, component, event ID and sequence.
- [ ] Define boot phases and bounded startup dependencies; failed required service yields explicit failed-boot result.
- [ ] Add orderly shutdown/reboot semantics for QEMU; no firmware or disk writes.
- [ ] Test cold boots, corrupted manifest, missing service image, object exhaustion and startup timeout.
- [ ] Publish boot image and evidence bundle as CI artifacts with checksums.

**F1 acceptance:** from clean checkout, CI builds image and QEMU reaches HIOS_SYSTEM_READY; at least two isolated services are ready; deliberate required-service failure produces HIOS_BOOT_FAILED with reason; no interactive host action is needed.

## 5. Phase C — usable text-mode base system (F3)

### C1. Console and diagnostics
- [ ] Define serial console service and generic console API.
- [ ] Implement bounded log transport, severity filtering, rate limiting and crash-log capture.
- [ ] Add terminal service with line editing, history and safe output handling.
- [ ] Add minimal command interpreter: help, status, service list, logs, reboot and diagnostics.
- [ ] Ensure terminal/logging services cannot change security policy or obtain arbitrary device authority.

### C2. Configuration and service management
- [ ] Define validated declarative boot/service configuration and schema version.
- [ ] Implement service discovery and dependency ordering without treating names as capabilities.
- [ ] Expose start/stop/restart/status through brokered management API.
- [ ] Add configuration validation, safe defaults and rollback to last known-good configuration.
- [ ] Add resource accounting and per-service health status.

### C3. Time and platform discovery
- [ ] Parse ACPI tables with strict length/checksum bounds; initially read-only.
- [ ] Discover CPU topology and timers; retain single-core baseline until SMP is separately qualified.
- [ ] Discover PCI devices read-only; do not enable bus mastering or assign device capabilities.
- [ ] Implement monotonic clock and wall-clock service with explicit trust/accuracy limits.
- [ ] Inventory entropy sources and define reviewed random-number service; timestamps are not cryptographic entropy.

**Exit gate:** user can boot to text console, inspect system/services/logs and request controlled reboot in QEMU.

## 6. Phase D — storage and filesystem

### D1. Block layer and device boundary
- [ ] Define block IPC: geometry, block size, alignment, bounded queue, completion, timeout and cancellation.
- [ ] Implement QEMU-only virtual block backend first; no physical DMA driver yet.
- [ ] Separate device discovery, device policy and block service authority.
- [ ] Validate range overflow, out-of-range I/O, queue saturation and device failure.

### D2. Read-only filesystem, then writable storage
- [ ] Choose initial filesystem after code, license, complexity and recovery review.
- [ ] Implement read-only filesystem service and path/metadata API.
- [ ] Add path canonicalization, symlink/mount policy and file-handle lifetime rules.
- [ ] Add writable filesystem only after crash-consistency and power-loss tests are designed.
- [ ] Implement journaling or copy-on-write/transactional semantics; test interrupted writes and recovery.
- [ ] Add file identity, hashes, ownership, permissions/capability policy and quotas.
- [ ] Add temporary filesystem and log rotation.

### D3. Storage security
- [ ] Separate filesystem parsing from privileged block-device control.
- [ ] Run parsers with bounded memory/CPU and no raw device authority.
- [ ] Add mount policy, read-only fallback and corruption quarantine.
- [ ] Define encryption-at-rest scope and key ownership before claiming encrypted storage.

**Exit gate:** QEMU system image mounts read-only; files can be listed/read through IPC. Writable storage is enabled only after power-loss and corruption tests pass.

## 7. Phase E — networking

- [ ] Define network-device contract and separate protocol-stack service.
- [ ] Start with QEMU user-mode networking to test without physical NIC DMA.
- [ ] Implement Ethernet framing, ARP/neighbor discovery, IPv4 and ICMP baseline.
- [ ] Add IPv6 and ICMPv6/ND before declaring modern network support.
- [ ] Implement UDP, TCP, DNS resolver and native HIOS socket-like API.
- [ ] Add TLS through reviewed crypto library/service; define certificate store and trust updates.
- [ ] Implement firewall/network policy outside ordinary application control.
- [ ] Add parser fuzzing, malformed-frame, retransmission/timeout and resource-bound tests.
- [ ] Keep physical NIC driver and bus mastering disabled until DMA/interrupt isolation is qualified.

**Exit gate:** QEMU guest has connectivity through virtual backend; DNS and TLS test endpoints work; policy and malformed-packet tests pass.

## 8. Phase F — input, USB and device services

- [ ] Define input-event ABI independent of USB controller.
- [ ] Add QEMU PS/2 or emulated input for early keyboard testing.
- [ ] Implement HID keyboard/pointer service with bounded event queues.
- [ ] Qualify xHCI support and actual target topology.
- [ ] Design IOMMU/DMAR, interrupt routing, invalidation and device reset/quiesce before assigning DMA-capable devices.
- [ ] Resolve seL4 17.0.0 MSI/MSI-X interrupt-remapping limitation or choose a separately reviewed supported strategy/release.
- [ ] Add USB enumeration only after controller isolation.
- [ ] Test hotplug, disconnect, malformed descriptors, reset and service restart.
- [ ] Add audio service after input/display and DMA boundaries are stable.

**Exit gate:** keyboard/pointer events reach unprivileged clients; no untrusted driver can DMA outside assigned memory; reset/revocation tests pass.

## 9. Phase G — graphics and desktop

### G1. Display foundation
- [ ] Define framebuffer/display API and pixel format/stride/size validation.
- [ ] Start with QEMU software framebuffer; no GPU acceleration.
- [ ] Add software renderer and bounded surface allocation.
- [ ] Implement damage tracking, clipping and compositing; validate client dimensions.
- [ ] Define font, clipboard, cursor and display-mode interfaces.

### G2. Window system
- [ ] Implement compositor/display server as separate service.
- [ ] Implement window manager: focus, stacking, geometry, workspaces and close/minimize.
- [ ] Route keyboard/pointer events through input broker to focused client.
- [ ] Define app surfaces and IPC lifecycle; clients cannot map arbitrary display/device memory.
- [ ] Add terminal window, file manager, settings and system monitor.
- [ ] Add keyboard navigation, focus visibility, scaling and readable contrast.

### G3. Graphics acceleration
- [ ] Inventory target GPU and firmware requirements.
- [ ] Evaluate driver only after DMA/IOMMU and interrupt isolation.
- [ ] Keep software framebuffer fallback.
- [ ] Review license/provenance and attack surface before importing foreign graphics code.

**Exit gate:** graphical session starts in QEMU; windows can be created, moved, focused and closed; terminal/file manager work; compositor failure does not compromise kernel or unrelated services.

## 10. Phase H — security, updates and recovery

- [ ] Maintain threat model per subsystem and update it when authority changes.
- [ ] Define secure boot chain and loader after candidate and recovery-path comparison.
- [ ] Define signing-key ownership, offline root, delegated release keys and rotation.
- [ ] Add measured boot/TPM only with a clear verifier and threat model; TPM presence alone is not trust.
- [ ] Build immutable system image or verified system partition with atomic slot switching.
- [ ] Implement signed update metadata, rollback protection and recovery environment.
- [ ] Verify installed executables/system objects against signed metadata.
- [ ] Add tamper-evident audit log with bounded storage.
- [ ] Add isolated quarantine/content-inspection service; keep it separate from execution policy.
- [ ] Test interrupted updates, invalid signatures, expired keys, rollback, corruption and recovery boot.

**Exit gate:** failed/interrupted updates recover to known-good boot; unsigned or altered system images are rejected by documented policy.

## 11. Phase I — native applications and package ecosystem

- [ ] Finalize native HIOS application ABI only after ADR-0002 and service contracts are accepted.
- [ ] Define executable format, loader, relocations, dynamic linking policy and per-app capability manifest.
- [ ] Implement HPM repository metadata, signatures, dependency solver and transaction journal.
- [ ] Implement install/upgrade/remove with atomic rollback and file ownership tracking.
- [ ] Build minimal SDK: headers, libraries, IPC bindings, diagnostics and examples.
- [ ] Build first-party terminal, file manager, settings, text editor, system monitor and network utility.
- [ ] Add sandboxed declarative source recipes, resource limits, provenance and reproducibility checks.
- [ ] Evaluate WASM/WASI after native capability APIs exist.
- [ ] Treat POSIX/Linux user-space and PE/Win32 compatibility as optional isolated subsystems, not kernel requirements.
- [ ] Do not promise Linux kernel module, WDM driver, universal .exe or proprietary Apple framework compatibility.

**Exit gate:** signed packages install/upgrade/remove transactionally; sample third-party app runs with only declared capabilities.

## 12. Phase J — hardware qualification and release

- [ ] Reconcile sanitized Target 001 inventory with firmware, CPU, chipset, ACPI, PCI and IOMMU topology.
- [ ] Qualify exact x86_64 boot chain and recovery in QEMU before touching physical storage.
- [ ] Qualify single-core and SMP separately; no SMP claim from single-core tests.
- [ ] Qualify timer, APIC, TLB shootdown and CPU topology before enabling SMP.
- [ ] Qualify each physical device independently: storage, keyboard, touchpad, USB, Wi-Fi/Ethernet, audio, GPU, battery/power and sleep/resume.
- [ ] Keep unsupported devices disabled and document fallback.
- [ ] Verify DMA and interrupt isolation for every bus-mastering device before enabling it.
- [ ] Test installation to disposable external disk first; preserve known-good recovery medium.
- [ ] Require explicit owner approval before internal-disk or firmware-changing experiment.
- [ ] Test cold boot, warm reboot, suspend/resume, update rollback, filesystem recovery and long-duration stability.
- [ ] Publish hardware support matrix, limitations, reproducible build instructions and release checksums.

**F6 acceptance:** clean install and recovery are repeatable on named target; every enabled device has evidence-backed support/isolation status; no undocumented hardware writes or unsafe DMA exceptions exist.

## 13. Cross-cutting quality gates

- Unit tests for parsers, arithmetic, state machines and policy.
- Integration tests for IPC, capability rights, lifecycle and restart.
- Negative tests proving absence of side effects.
- Fuzzing for externally supplied binary formats and message parsers.
- Static analysis, compiler warnings-as-errors where practical, and code review.
- Resource limits and denial-of-service tests for every untrusted service.
- License/provenance record for every imported source file/dependency.
- Deterministic build inputs and SHA-256 evidence.
- Boot/restart repetition and failure injection.
- Security claims scoped to exact tested configuration.

## 14. Parallel work lanes and immediate order

| Lane | Work | Can proceed now? |
|---|---|---|
| A | Distinct VSpace + isolated two-service prototype | **Yes — first implementation priority** |
| B | IPC contract, validation and host tests | **Yes — alongside A** |
| C | Build/boot artifact and serial evidence pipeline | **Yes — alongside A** |
| D | Read-only ACPI/PCI research and target mapping | **Yes — research only** |
| E | seL4 proof qualification and runner/cache diagnostics | **Yes — separate track** |
| F | Physical drivers, DMA, GPU, internal disk writes | **No — blocked on platform/isolation gates** |

Immediate implementation sequence:
1. Inspect and extend existing prototype 2; do not rewrite working pieces blindly.
2. Implement separate VSpace roots and private frame mappings with negative isolation tests.
3. Make boot result and QEMU evidence machine-checkable.
4. Add typed IPC and protocol validation.
5. Add service generations, revocation, failure and restart.
6. On passing gates, merge prototype and submit ADR-0002 for review.
7. Turn proven prototype into minimal F1 boot supervisor and repeatable QEMU boot image.

The first meaningful HIOS boot is the next major product milestone, not something postponed until storage, network or graphics are complete.

## 15. Status update convention

- [ ] Not implemented.
- [~] In progress; include branch/PR.
- [x] Merged and validated; include CI run/evidence.
- [!] Blocked; state exact blocker and next action.

Do not mark design prose as implementation. Do not mark a feature complete because it compiles; require its acceptance tests. Update current stage, evidence, known failures and next single task in STATUS.md after each meaningful merge.
