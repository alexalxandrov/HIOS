# Report B — native component OS and service architecture

Status: **INITIAL RESEARCH SYNTHESIS — PARTIAL**. Checked 2026-12-20. This is not an independent-agent report, a final HIOS ABI specification, or authorization to import code.

## 1. Executive conclusion

1. **HIOS should separate authority from naming.** A pathname, service name or device ID locates a resource; it must not by itself grant rights. The service manager should resolve names into explicitly delegated object capabilities.
2. **Keep the kernel API smaller than the OS service API.** Kernel objects should cover address spaces, threads, scheduling, endpoints/notifications, memory frames, interrupt objects, I/O authority and capability transfer/revocation. Filesystems, storage, networking, audio, display and policy belong in user-space services.
3. **Use one native, typed, versioned IPC contract.** Do not make Linux ioctls, BSD kernel interfaces, QNX message structures, L4Re IPC wrappers or Redox scheme packets the HIOS ABI. Build small adapters around approved donors.
4. **Support both request/reply IPC and asynchronous events.** L4Re demonstrates simple synchronous capability IPC; HelenOS demonstrates asynchronous messages and reply management; Microkit demonstrates fixed one-to-one channels and notifications. HIOS should choose a core primitive that can express both, with bounded waits, cancellation and explicit backpressure.
5. **Use capabilities for security and names for discoverability.** Redox's scheme/namespace model demonstrates filesystem-shaped service routing; its current capability migration also shows why names and namespaces alone should not be confused with unforgeable, per-object authority.
6. **A file descriptor/path facade can be a compatibility layer, not the kernel's entire authority model.** A path such as `/dev/nvme0n1` should resolve to a block-service object only after authorization. The resulting handle carries rights; possession of a device pathname must not imply raw hardware access.
7. **Drivers should be managed as first-class services with explicit lifecycle.** Device manager discovers hardware and assigns resources; bus drivers expose class/device services; service manager starts/stops/restarts processes; IOMMU manager controls DMA separately. A driver crash must not automatically return the device to an untrusted pool.
8. **Shared memory is essential for bulk data but must be capability-bounded.** Use it for audio, video, storage and network rings. Define ownership, mapping rights, offsets, lengths, cache coherency, lifetime, cancellation, and revocation; small messages remain copied/validated.
9. **Microkit's static model is useful for fixed-security subsystems, not a full dynamic desktop.** Its protection domains and channels are declared up front, with limited PD/channel counts and constrained PP call graphs. HIOS's desktop requires dynamic processes, devices and user sessions.
10. **The best immediate design is an original HIOS service contract inspired by L4Re/HelenOS/QNX/Redox, not a wholesale framework copy.** Keep ADR-0002 PROPOSED until a small two-service prototype proves capability transfer, cancellation, backpressure, crash/restart and fuzzable messages.

## 2. Comparison matrix

| System | Service discovery / naming | IPC model | Driver and service lifecycle | Security model / caveat | Useful HIOS lesson |
|---|---|---|---|---|---|
| **L4Re / Fiasco** | Local capability selectors; namespace objects exchange named capabilities; initial capabilities define process authority | Synchronous, blocking IPC with optional per-phase timeouts; object-oriented RPC stubs can be generated from interface definitions | Moe/Ned launch applications; Io brokers device resources; services can create per-client objects and pass capabilities | Authority comes from capabilities, not globally visible object names; synchronous calls can block and need timeout/deadlock control | Capability-first object model, explicit initial capability sets, generated typed service APIs |
| **HelenOS** | Location Service registers uniquely named services and categories; DevMan/DDf maintains discovered device tree | Asynchronous calls/replies via answerboxes; large data can be copied/shared; user-space async framework uses fibrils | DevMan starts drivers, attaches devices, restarts tasks; DDF separates bus drivers, inner functions and exposed leaves | Drivers are user processes, but trusted driver roles receive elevated access; centralized DevMan is a high-value service | Device tree, bus-to-class layering, async IPC, service registry, generic restarter |
| **QNX Neutrino** | Resource managers register pathname prefixes with process manager; direct channel IPC also possible | Message passing; connect messages create per-open context, followed by I/O messages | Resource managers are user-space programs; device drivers and filesystems use this model | QNX itself warns that widely exposed resource managers are attractive attack targets | Stable open/read/write API mapped to isolated services; authenticate every open and every handle |
| **Redox OS** | Schemes provide filesystem-shaped services; namespaces determine which schemes/resources are visible; file descriptors provide handles | Mostly file-operation-based IPC, request/response packets to userspace scheme daemons; shared memory/other IPC schemes also exist | User-space drivers and services run as daemons; current book says automatic daemon restart is not yet implemented | Current docs describe namespace-based permission and a gradual move toward capability-based security; daemon privilege is a concern | Unified resource namespace and simple service adapter API, but keep unforgeable capabilities as HIOS's actual authority |
| **seL4 + Microkit** | Statically described protection domains, channels and object capabilities | Protected procedure calls and notifications over configured one-to-one channels | PDs and channels assembled into static image; event-triggered lifecycle, not a general process manager | Strong explicit isolation, but static system shape, max 63 PDs and channel limits in manual; MCS proof caveat separate | Use declarative capability manifests for a trusted boot/service graph, but add dynamic process/service management elsewhere |
| **NOVA / NRE** | Capability-based native multi-server model | Message passing and shared-memory communication mechanisms | Intended user-mode OS services; NRE remains work-in-progress | Experimental status and incomplete service coverage | Capability-oriented multi-server ideas; lower-priority implementation base |

## 3. L4Re: capability-first service model

L4Re documentation describes capabilities as references to kernel or user-level objects. A task can access an object only when a capability is present in its local object space. Applications receive a predetermined initial set of capabilities; those capabilities define their initial execution environment. A namespace object can be used to exchange named capabilities at runtime.

L4 IPC is synchronous and blocking. A call transfers input/output message data and invokes the target object; send and receive phases can be skipped individually and timeouts can be supplied. L4Re's C++ IPC framework generates marshalling/unmarshalling code and client stubs/server dispatchers from annotated interfaces.

The runtime has three early components in a minimal configuration: Fiasco, Sigma0 as initial root pager, and Moe as root task. Moe provides initial program loading, virtual-memory region mapping and memory/data-space allocation. Ned provides default program and system management. The framework includes per-service client objects and capability passing.

**Strengths:** clear object authority; explicit service interfaces; service implementation can move between a kernel object and user-level server without changing client-facing abstractions; capability transfer is an appropriate security primitive.

**Risks for HIOS:** synchronous IPC can deadlock or create head-of-line blocking if service dependencies form cycles; timeout is not cancellation of underlying device I/O; capability revocation and service restart must invalidate stale references. Generated RPC is not a substitute for schema fuzzing or strict input validation.

## 4. HelenOS: device tree, bus drivers and asynchronous IPC

HelenOS's Device Driver Framework uses a central DevMan service to start drivers, attach them to devices, and maintain a device tree. It distinguishes plain servers from DDF drivers. Drivers can export services via the Location Service, which uses service names and categories. For buses such as PCI and USB, a bus driver creates inner device nodes for a downstream driver; the leaf device functions are exposed to clients.

The published USB driver architecture describes the exact kind of chain HIOS needs: a PCI service exposes an xHCI controller function; the xHCI driver takes that function as a device, and then exposes USB device functions; USB class drivers consume those interfaces. This creates a replaceable bus-to-class boundary, rather than one monolithic USB driver.

HelenOS IPC uses asynchronous calls and answerboxes. A caller can issue a call and continue, then wait for its reply. Its user-space async framework uses manager/worker fibrils to handle requests without forcing a thread per pending operation. The networking architecture likewise decomposes functions into processes/modules and has common NIC handling in a library.

**Strengths:** clean bus/device/class decomposition; asynchronous request handling; central devman can own matching, startup and device tree; restartable user-space drivers.

**Risks for HIOS:** a central device manager is a high-value policy service; if it owns global authority, its compromise is system-wide. Service names/categories are discovery metadata, not capability grants. Driver restart does not solve DMA or hardware-reset safety.

## 5. QNX: resource managers and pathname namespaces

QNX Neutrino resource managers are ordinary user-space servers that accept messages from other processes and optionally operate hardware. They register a pathname prefix with the process manager; a client can open a path and subsequent file-descriptor I/O is routed to the resource manager. QNX also allows direct channel IPC without pathname lookup.

The resource-manager model distinguishes connection/open messages from later I/O messages. The open handler may create per-client state and perform access checks once, rather than requiring a full path on every read/write.

This is a strong model for exposing devices and filesystems through one consistent client API. However, QNX's security documentation explicitly notes that resource managers are available to many processes and therefore are attractive attack targets. The path is a routing mechanism; it is not a sufficient access-control mechanism.

**HIOS lesson:** use a resource-manager-style facade for POSIX-like applications, but resolve the path through a policy broker and issue a capability with exact rights. Every open must check caller authority, object policy and resource limits.

## 6. Redox: schemes, namespaces and capability direction

Redox schemes expose services using filesystem operations. A userspace scheme provider registers a scheme and receives messages for open/read/write/close-like requests. Namespaces restrict the schemes and resources visible to a process. Redox documentation describes a newer namespace/capability direction in which an application gets a namespace file descriptor and thereafter operates relative to that capability; the kernel need not parse global scheme names for every operation.

This is useful because it separates a process's resource view from global names. A directory/file descriptor can act as a constrained namespace root, and a child process can inherit a restricted namespace.

**Important limitation:** Redox's public documentation says its security was historically based mainly on namespaces and user/group IDs, with a gradual move toward capabilities. Do not assume that every current scheme has full object-capability isolation. HIOS should make capabilities the authority primitive from the beginning.

**HIOS lesson:** support per-process namespace roots and file-descriptor-relative operations, but ensure the handle is an unforgeable capability and that the kernel does not route based solely on attacker-controlled strings.

## 7. Microkit: static composition and useful boundaries

Microkit systems are described declaratively: protection domains, memory regions, channels, interrupts and priorities are configured before boot. Its channels connect exactly two protection domains. Notifications are semaphore-like and can coalesce if a receiver is not scheduled between sends. Protected procedure calls are synchronous, block the caller, have priority restrictions, and the configured call graph must be acyclic. The current manual documents limits on PDs and channels and a fixed-entrypoint process model (`init`, `notified`, `protected`, `fault`).

These constraints may be beneficial for an appliance or fixed safety subsystem because the full authority graph is known before boot. They are not a natural general process ABI for a desktop with dynamic apps, device hotplug and user sessions.

**HIOS lesson:** use declarative manifests for the initial trusted service graph and for security-sensitive fixed subsystems. Do not force all later user applications or drivers into a static Microkit-like graph.

## 8. Recommended HIOS architecture — proposal only

### 8.1 Separate four planes

1. **Kernel mechanism plane:** address spaces, threads, scheduling, IPC endpoints, notification/wait objects, memory frames, I/O-port/MMIO authority, interrupt objects, and capability transfer/revocation. No filesystem, network stack, USB class logic, package manager or GUI policy in kernel.
2. **Authority and resource plane:** root authority manager, capability broker, device manager, IOMMU/DMA manager, interrupt service, memory-object manager and audit log. These services mint/delegate the rights that the kernel enforces.
3. **OS service plane:** VFS/filesystem servers, block service, USB service, network stack, audio service, display/compositor, time/crypto/update services, file-ingestion pipeline and package service.
4. **Application/session plane:** per-session process manager, shell/desktop, user applications and compatibility adapters. The desktop must not possess kernel/IOMMU or package-signing authority.

### 8.2 Kernel object model

The prototype should test the following object types without prematurely committing to final syscall numbers or ABI:

- **Task/address-space object:** owns mappings and process-level resources.
- **Thread object:** execution, scheduling parameters, affinity and fault state.
- **Endpoint object:** synchronous call/reply channel with caller identity and bounded message length.
- **Notification/event object:** asynchronous wakeup/interrupt delivery with explicit coalescing semantics.
- **Memory object:** frame or region authority with map rights (read/write/execute), sharing, pinning and revocation rules.
- **Device capability:** limited to one device or hardware isolation group, never global PCI/DMA access.
- **Interrupt capability:** specific source, mask/acknowledge rights and endpoint.
- **DMA capability:** bounded mapping operations within one domain, not raw IOMMU table authority.
- **Namespace capability:** restricted set of name-to-object mappings; name lookup returns a capability only after policy authorization.
- **Service capability:** a client handle to a typed service interface with method rights and quotas.

Whether these are kernel-native objects or user-space managers backed by a smaller set of kernel primitives is a kernel comparison question. HIOS should keep the public service ABI independent of that implementation.

### 8.3 IPC protocol

Initial contract:
- fixed-width, versioned message header: interface ID, major/minor version, method ID, flags, request ID, payload length;
- explicit bounded payload; reject unknown flags, length overflow, unaligned/out-of-range offsets and unsupported versions;
- explicit caller capability checks on every privileged method;
- request/reply for bounded operations, plus notifications/events for async completions;
- cancellation token and deadline for operations that can outlive the request;
- per-client quotas, queue limits and backpressure;
- shared-memory descriptors as separate capabilities with exact read/write/map rights, offsets, lengths, lifetime and revocation;
- stable error codes that distinguish permission, invalid request, unavailable, timeout, cancellation, device fault and policy denial;
- no pointers or raw virtual addresses in IPC wire messages;
- fuzz message parsers and service handlers independently of the driver.

Do not let a timeout imply that the hardware operation stopped. Completion and cancellation state must be explicit.

### 8.4 Naming and authority

Use a service registry and per-process namespaces for discovery, but treat lookup as a request for authority:
1. A service registers a typed descriptor (name, version, class, policy labels, health).
2. A client asks the service broker for an object.
3. The broker validates caller identity, session policy, requested rights and resource quota.
4. The broker transfers a capability for that object.
5. The service enforces the delegated rights and reports a structured audit event.

Paths such as `/dev/block/nvme0n1`, `/dev/input/event...`, `/net/wlan0` and `/media/usb...` can be compatibility aliases for service lookup. A process with no block capability must not gain raw block access by guessing a path.

### 8.5 Driver and service topology

Example path:
- PCI/device manager enumerates a PCI function and records BARs, requester ID, group, ACS and IOMMU unit.
- DMA/interrupt manager creates the bounded hardware resources.
- A driver service receives only its device/group capability, DMA buffer capabilities and interrupt endpoint.
- A bus driver such as xHCI exports class-device capabilities.
- HID, mass-storage, UVC and Bluetooth drivers are separate class services with least privilege.
- Storage driver exports a block service; VFS/filesystem service consumes it; file manager only gets file-object capabilities.
- AX200 driver exports bounded RX/TX queues; network service owns IP protocols and firewall; apps receive socket capabilities rather than PCI authority.

### 8.6 Lifecycle and restart

Service states: `DECLARED -> STARTING -> READY -> DEGRADED -> QUIESCING -> STOPPED/FAILED -> RESTARTING`.

- Each launch gets a generation number; old handles fail closed when a generation is revoked.
- A generic supervisor restarts ordinary stateless services with explicit restart limits/backoff.
- Stateful services must checkpoint or be reconstructed from authoritative services; never replay arbitrary stale IPC.
- Device drivers require hardware quiescence, reset/interrupt handling and IOMMU revocation before restart.
- The service registry must remove stale endpoints before publishing a replacement.
- A restarted process receives only its original approved capabilities; it must not inherit accidental authority accumulated by the old instance.
- Critical authority services (root capability broker, IOMMU manager, update verifier) should not be casually auto-restarted into an unverified state; use a minimal recovery supervisor and a known-good configuration.

### 8.7 ABI and compatibility

Keep two layers separate:
- **HIOS Native ABI:** stable processes, memory, files, sockets, graphics, input, audio, capabilities and service contracts.
- **Compatibility layer:** optional POSIX user library translating a narrow subset to HIOS capabilities and services.

Driver ports are separate from application ABI. A FreeBSD NVMe controller implementation should talk to HIOS's block-device interface; it should not require HIOS to implement all FreeBSD `bus_dma`, `device_t`, or kernel APIs. A Linux networking port should not require a LinuxKPI tree inside the kernel.

## 9. What to learn, what not to copy

| Source | Learn / possibly reuse after audit | Do not copy wholesale |
|---|---|---|
| L4Re | capability delegation, generated typed IPC patterns, Io resource manager, initial environment, per-client service objects, VFS and NVMe server decomposition | Entire object ABI, internal C++ IPC stubs, Moe/Ned lifecycle assumptions, global resource mappings, Virtio as required HIOS device model |
| HelenOS | DDF bus/device tree, DevMan driver matching, Location Service categories, async answerbox/fibrils, class interfaces | Central DevMan as unquestioned global authority, HelenOS IPC ABI, platform-specific driver glue |
| QNX | resource-manager request/open/I/O split, pathname mapping, per-open context, documented messages | proprietary code, QNX ABI, pathname access without a separate HIOS capability check |
| Redox | schemes as user-space resource providers, namespace-relative handles, FD-based CWD/sandboxing | treating names/UIDs as sufficient authority, every kernel scheme/path parser, Rust crate dependency chain without file-level review |
| Microkit | declarative protection-domain graph, notification and fault routing, static initial authority | static PD/channels as the only process model, fixed limits and blocking PP as a universal application IPC |
| NOVA/NRE | capability-centric multi-server design and user-mode service isolation | experimental NRE lifecycle/services as an assumed production desktop baseline |

## 10. Prototype acceptance criteria

The first HIOS runtime prototype should be small:
1. boot two isolated native services;
2. issue a capability to one service and verify the other cannot forge it;
3. perform typed request/reply IPC with versioning and size checks;
4. perform asynchronous notification and a cancellable long-running request;
5. pass a shared-memory object with read-only then read/write rights and revoke it;
6. kill and restart one service; stale capabilities must fail and no device/DMA authority may leak;
7. resolve a service name under two different namespaces and prove that the name alone does not grant access;
8. fuzz the message decoder and capability-transfer paths;
9. record latency, context switches, throughput and memory cost on the target CPU after emulator validation;
10. test a device driver only after DMA/IOMMU gates in REPORT-E pass.

## 11. Primary sources

### L4Re
- Detailed introduction and framework components: https://www.l4re.org/detailed_introduction/index.html
- Architecture overview: https://l4re.org/overview/architecture.html
- Capabilities and naming: https://www.l4re.org/doc/l4re_concepts_naming.html
- IPC mechanism: https://www.l4re.org/doc/l4re_concepts_ipc.html
- Client/server IPC framework: https://www.l4re.org/tutorials/ipc-service.html
- Initial environment and capability transfer: https://l4re.org/doc/l4re_concepts_env_and_start.html

### HelenOS
- Device Driver Framework: https://www.helenos.org/wiki/DeviceDrivers
- IPC model: https://www.helenos.org/index.fcgi/wiki/IPC
- USB3 driver/device tree design: https://www.helenos.org/doc/helenos-usb3-doc.pdf
- Networking / asynchronous IPC: https://www.helenos.org/doc/helnet.pdf

### QNX
- Resource manager architecture: https://qnx.com/developers/docs/7.1/com.qnx.doc.neutrino.sys_arch/topic/resource_WHATISRESMGR.html
- Resource-manager vulnerabilities: https://www.qnx.com/developers/docs/7.1/com.qnx.doc.security.system/topic/manual/res_managers.html

### Redox
- Schemes and namespaces: https://github.com/redox-os/book/blob/master/src/scheme-operation.md
- Capability-based namespace update: https://github.com/redox-os/website/blob/master/content/news/nlnet-cap-nsmgr-cwd.md
- User-space service model: https://github.com/redox-os/book/blob/master/src/user-space.md
- Goals / security design: https://github.com/redox-os/book/blob/master/src/our-goals.md

### seL4 Microkit
- Microkit system and channels: https://github.com/seL4/microkit/blob/main/docs/manual.md

---

**Current recommendation:** prototype HIOS's own capability-first service contract rather than adopting a donor ABI. Use an L4Re-style service object / capability model, HelenOS-style driver tree and async operations, QNX-style open/session handling behind explicit authorization, and Redox-style per-process namespaces only as a naming mechanism. ADR-0002 remains PROPOSED.