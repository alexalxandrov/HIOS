# ADR-0002: Native ABI and IPC

- Status: PROPOSED
- Date: 2026-12-20
- Decision owner: HIOS project owner

## Context

HIOS may selectively port components from Linux, FreeBSD, NetBSD, OpenBSD, ReactOS, and other approved sources. These systems have different kernel APIs, object models, memory assumptions, driver frameworks, and security semantics.

HIOS must not become a collection of incompatible operating-system ABIs stitched together. It needs one native contract for communication between HIOS services and applications.

## Proposed principles

1. Define HIOS-owned interfaces before porting donor code.
2. Use explicit IPC messages or typed request/reply protocols for service boundaries.
3. Treat shared memory as an explicit capability with defined ownership, lifetime, bounds, and synchronization.
4. Use object capabilities or an equivalently explicit authority model for access to devices, files, processes, and services.
5. Separate naming/discovery from authority: knowing a service name must not grant access.
6. Define versioning, error codes, cancellation, timeout, and resource limits for every public interface.
7. Avoid exposing a complete Linux, BSD, QNX, or NT kernel ABI as the internal HIOS ABI.
8. Keep donor compatibility adapters narrow and outside the trusted core where possible.
9. Define a native application ABI separately from internal driver/service IPC.
10. Avoid allowing the desktop shell to hold authority to alter security policy.

## Candidate interfaces to specify

- Process and thread lifecycle.
- Memory objects, mappings, and shared memory.
- Capability/object transfer and revocation.
- Device discovery and ownership.
- Block and storage operations.
- VFS and file handles.
- Network device and socket interfaces.
- Display surfaces, input events, and audio streams.
- Logging, audit, and update operations.

## Decision

No final ABI or IPC wire format is selected. The principles above are design constraints for prototypes and interface proposals.

## Evaluation requirements

- Specify a minimal IPC message format and object-capability transfer semantics.
- Demonstrate backpressure, cancellation, timeout, and malformed-message handling.
- Define service restart and stale-handle behaviour.
- Fuzz parsers and message decoders.
- Measure context-switch and IPC costs on the target CPU.
- Demonstrate that a compromised client cannot forge another client's authority.

## Security consequences

IPC is part of the attack surface. Every message must be validated, size-bounded, and checked against the sender's granted authority. Shared memory reduces copying but creates lifetime, TOCTOU, and synchronization risks.

## Licensing consequences

The HIOS ABI specification should be original project documentation. Donor code must be adapted to the HIOS interfaces under its own license terms.

## Reversal / migration

Before public application ABI stability, interfaces may evolve through versioned specifications. After ABI stabilization, incompatible changes require a migration plan and compatibility policy.
