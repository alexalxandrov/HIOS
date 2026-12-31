# FS-09 PM-0 — Process Manager control-plane inventory

**Checkpoint:** 2026-12-31 UTC  
**Repository baseline:** `7ffb23e9353e85c948f7fedd2711d2634071d62e` (post-PR-#135 merge)  
**Result:** PM-0 inventory deliverable COMPLETE. PM-1 through PM-5 remain OPEN. FS-09 remains PARTIAL / NOT COMPLETE.

PM-0 is an inventory and ownership map only. It does not add an application launcher, create a process, mint a per-application capability or prove a child application lifecycle.

## 1. Existing trusted control plane

| Responsibility | Current implementation | Evidence / limitations |
|---|---|---|
| Root task / initial authority | `bootstrap/src/main.c` | Root task owns BootInfo, initial CNode/VSpace, Untyped inventory and all current service construction. The file describes itself as a disposable single-core QEMU service/supervisor prototype, not a permanent service manager. |
| Child image validation | `bootstrap/src/hios_elf.c`, `bootstrap/include/hios_elf.h`, `tools/verify_hios_child_elf.py` | Bounded ELF64 validator checks x86-64 ET_EXEC, page layout, load segments, RX/RO/RW metadata, NX stack and forbidden dynamic metadata. The validator is specialized to one embedded child image address layout, not a registry of independent app images. Effective kernel mapping/W^X remains a separate FS-10 concern. |
| Child image build / embedding | `bootstrap/child/CMakeLists.txt`, `bootstrap/CMakeLists.txt`, `bootstrap/embed_binary_asm.py` | Builds one `hios-child-payload.elf` and embeds that exact blob in the root task. The payload entrypoint dispatches fixed service roles (Display, VFS, FS, Block, Supervisor, test server/client), not a general application ID. |
| TCB / CSpace / VSpace construction | `bootstrap/src/main.c`, principally `hios_service_context_t` and `prepare_service_vspace()` | Fixed slot layout and one `hios_service_context_t` per statically named service role. The helper retypes PML4/PDPT/PD/PT, frames and TCB/CSpace objects, loads the embedded ELF, maps service pages and journals rollback. This is not yet a reusable process-create API for an arbitrary catalog entry. |
| Capability and endpoint authority | `bootstrap/src/main.c`, `bootstrap/child/hios_vfs_service.c` | Root creates the receive-only VFS endpoint and hard-coded client endpoint caps. VFS reads identity from kernel badge metadata, maps two preassigned client pages and binds two hard-coded badges. No trusted dynamic join/grant operation from a Process Manager exists. |
| VFS client/session policy | `services/vfs/src/hios_vfs_rpc.c`, `bootstrap/child/hios_vfs_service.c` | Server library supports session grant/revoke, generation/sequence checks and rights. Runtime service grants fixed badges `0xb22` and `0xc44`; request loop waits for exactly two READY messages and processes a finite compile-time request budget before revocation/unmount/terminal state. It is a bounded integration harness, not a persistent app-facing service. |
| Resource accounting | `bootstrap/child/hios_resource_accounting.c`, `bootstrap/include/hios_resource_accounting.h` | Fixed ledger tracks service-level quotas for TCB, CSpace slots, frames, Untyped bytes, page tables, endpoints and notifications. It is metadata only; caller must establish the real capability/allocation authority. No per-app quota identity or process reservation transaction is present. |
| Supervisor service state | `bootstrap/child/hios_supervisor_state.c`, `bootstrap/include/hios_supervisor_state.h` | Fixed service identities and monotonic service generations; fixed service state/event lifecycle. This does not allocate application IDs or hold process records. |
| Construction rollback | `bootstrap/src/hios_rollback.c`, `bootstrap/include/hios_rollback.h`, `bootstrap/src/main.c` | Fixed-capacity dependency-aware rollback journal, retryable unmap/delete actions and retained reservations when object state is uncertain. Root fail-closed cleanup retries service teardown and revokes endpoint/control Untyped sources before resource release. This is service construction rollback, not yet an app-instance lifecycle transaction. |
| Desktop launch request | `services/graphics/src/hios_gfx_desktop_shell.c` | Launcher selection emits `HIOS_GFX_DESKTOP_EVENT_APP_LAUNCH_REQUESTED` with an app ID (mouse path around lines 684–698; keyboard path around 1259–1268). This is an event only: the reviewed bootstrap has no handler that resolves an app registry ID to a distinct application ELF and starts a process. |

## 2. Existing fixed service construction sequence

1. Root task discovers non-device Untyped sources and excludes already selected sources before creating fixed system service objects.
2. It creates fixed service contexts for VFS, FS (when storage is enabled), server/client and other supervised services.
3. `prepare_service_vspace()` constructs each service's CSpace/VSpace and maps the embedded child payload plus private service memory.
4. Root maps client/VFS shared pages and the VFS/FS RPC page at fixed slots and virtual addresses. The two VFS client pages are separately created and mapped, but both correspond to fixed static client contexts.
5. VFS service publishes READY for both sessions; root observes startup state through a temporary read-only mapping, removes that mapping, then resumes test clients.
6. The finite runtime test completes, VFS revokes both sessions and unmounts. Root suspends/tears down clients and services, revokes source caps and verifies that the Untyped sources are restored.

This proves useful service isolation and rollback primitives. It does not prove that the same machinery can safely launch/stop arbitrary registered applications over repeated lifetimes.

## 3. Required new abstractions for PM-1…PM-5

The following entities do not exist as application-level control-plane objects yet:

- Immutable application registry with stable IDs, exact embedded image identity/digest/provenance, enabled state, rights/mount scope and resource budget.
- Generation-tagged process-instance table separate from the fixed Supervisor *service* registry.
- Transactional app resource reservation tied to an actual TCB/CSpace/VSpace/endpoint/frame creation journal.
- One launched app image per distinct TCB/CSpace/VSpace, with only minimal rights.
- Trusted VFS join/grant/revoke keyed by kernel-derived endpoint badge and per-instance shared page; no caller-supplied badge/token is authoritative.
- READY and STOP/QUIESCED handshake that proves no outstanding IPC/backend operation can still use child-owned memory.
- A real File Manager app entrypoint and event consumer for `APP_LAUNCH_REQUESTED`, with VFS operations on its own session.

## 4. PM-0 exit checklist

- [x] Trace the actual child ELF build/validation/embedding path.
- [x] Trace root-task ownership of BootInfo, Untyped, CSpace, TCB and VSpace creation.
- [x] Identify the fixed service role/context and slot model.
- [x] Map current VFS endpoint badges, pages, grant/revoke lifecycle and finite request loop.
- [x] Map Supervisor records, resource ledger, and rollback journal.
- [x] Locate desktop launch event production and determine whether a process-creation consumer exists.
- [x] Record the boundary between tested service prototypes and the missing per-app runtime.

**PM-0: COMPLETE as an inventory deliverable.** No code launch path is implied.

## 5. Remaining acceptance gates

- **PM-1 — OPEN:** add a trusted static app registry and generation-tagged process table with resource budgets and host adversarial tests.
- **PM-2 — OPEN:** launch one minimal registry image into a separate TCB/CSpace/VSpace, with READY/stop/fault/rollback evidence; no VFS grant initially.
- **PM-3 — OPEN:** add trusted VFS join/grant/revoke and private per-app page, kernel-derived badge binding, server-owned handle retirement and restart invalidation.
- **PM-4 — OPEN:** register and launch an actual graphical File Manager app; bind launcher event to the Process Manager; perform bounded file operations through its own VFS session.
- **PM-5 — OPEN:** two or more real app instances, restart/stale session/peer isolation, resource exhaustion, child/VFS faults and every relevant rollback edge, then exact-head QEMU/OVMF and applicable formal proof.

FS-09 additionally retains the ADR-0006 package/install gaps: HPM recipe/repository trust, isolated source build, multi-file generation staging/atomic switch/rollback and a complete installed ext4 root plus FAT32 ESP. PM-0 does not close those requirements.
