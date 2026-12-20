# Agent B — native component OS and service architecture survey

Status: OPEN RESEARCH TASK. Do not import code or select the HIOS architecture.

## Objective

Research how HIOS can implement a native multiserver/component OS with its own ABI and desktop, without using VMs and without adopting Genode as a base.

## Required systems

- HelenOS;
- Redox OS;
- L4Re user-level framework and Fiasco.OC service model;
- NOVA's native multi-server environment;
- QNX Neutrino / BlackBerry architecture from public documentation only;
- seL4 Microkit and CAmkES as design/tooling references, not as automatic HIOS bases.

Genode may be inspected for ideas but is reference-only and its code/subsystems must not be adopted.

## Questions

1. How does each system represent processes, threads, address spaces, services, names, and authority?
2. Is IPC synchronous/asynchronous? How are memory buffers shared and validated?
3. How are devices and resources named, discovered, assigned and revoked?
4. How are service failures, restarts, dependency failures and upgrades handled?
5. What is the filesystem/VFS model?
6. What user-space services already exist and how mature are they?
7. What GUI/display/input/audio components exist?
8. What language/runtime and toolchain are required?
9. Which components are portable, and which are inseparable from their own kernel ABI?
10. What can HIOS learn without importing an entire framework?

## Required output

Write `docs/research/reports/REPORT-B-COMPONENT-OS.md`.

Deliver:
- comparison of native service models;
- one suggested HIOS service topology;
- proposed IPC patterns and authority rules;
- lifecycle/restart/dependency model;
- native desktop implications;
- list of code candidates versus ideas-only;
- exact licensing and maintenance caveats;
- a "do not copy" section identifying attractive but tightly coupled subsystems.

Do not change ADR status or create implementation code.


## Additional requirements from current service-model survey — 2026-12-20

Read the current partial reports before completing the independent comparison:
- `docs/research/reports/REPORT-A-KERNELS.md`
- `docs/research/reports/REPORT-C-DRIVERS.md`
- `docs/research/reports/REPORT-E-SECURITY.md`

The service-model report must make an explicit distinction between discovery and authority. Compare capability handles, service registries, pathname namespaces, per-open session objects and inherited file-descriptor namespaces. Do not treat a path or globally registered service name as a permission grant.

For the IPC comparison, cover:
- synchronous calls, asynchronous calls, notifications and event coalescing;
- bounded timeouts versus actual cancellation of the underlying operation;
- shared-memory object authority, direction, lifetime, synchronization, cache coherency and revocation;
- malformed-message validation, queue/backpressure quotas and priority inversion/deadlock risks;
- generation numbers and stale-capability invalidation after service restart;
- device-driver restart as a distinct lifecycle requiring DMA and interrupt quiescence.

For Redox, describe the current capability-oriented namespace/file-descriptor evolution instead of treating older UID/GID namespace descriptions as the final model. For Microkit, explain the tradeoff between static declared channels/protection domains and a dynamic desktop process model.

The output remains research-only. Do not select an ABI, change ADR status or implement a runtime.
