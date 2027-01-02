# FS-10 partial review — Bootstrap child isolation, framebuffer mapping and entry path

**Review date:** 2027-01-02 UTC  
**Reviewer:** ChatGPT GPT-6, owner-directed AI-assisted self-review  
**Immutable baseline:** `b79d382154677981e5ee42853df8c84082500dd1`  
**Baseline tree:** `856c7c63f1d97b1a408d3aa3662e6da2a1398b0c`  
**Path:** `bootstrap/src/main.c`  
**Git blob SHA:** `4a839d62f2e57f07312b64bb8b1f6eb4aada20ac`  
**File size:** 436,648 bytes / 9,510 lines  
**Coverage added:** lines `7601-9510` inclusive; 1,910 lines.

This is exact-range manual review against the immutable baseline. It extends partial coverage of `bootstrap/src/main.c`; it does not complete the file and is not final security sign-off, independent assurance, certification or formal verification.

## Trust boundaries and reviewed components

The range covers the resident Supervisor lifecycle orchestration; the initial child CSpace/TCB and private IPC setup; negative seL4 capability/execute-rights probes; the child separate-VSpace exercise and teardown; framebuffer capability-slot reservation, device-Untyped carving, frame retype and UC/NX mapping; bounded debug-console rendering/readback; desktop Stage 1 entry; and the root task's top-level validation and final idle loop.

## Review observations

- Supervisor lifecycle orchestration checks both services return to STOPPED with the expected generation values after each test cycle. It runs the Block TCB experiment and Display service experiment before final source revocation and resource-ledger invariants.
- The initial child CSpace exercise selects distinct non-device RAM Untyped sources for CNode, TCB and frames, then verifies physical base separation and destination NULL tags before retype. Negative tests exercise zero CNode radix, insufficient memory, occupied destinations, and attempts to create CNode/TCB objects from device Untyped. The child uses a separately allocated IPC frame rather than borrowing the root's IPC buffer.
- The initial child test's READY and expected VM-fault notifications use blocking `seL4_Recv` calls without a local deadline. This is a liveness limitation of the early static prototype harness: the embedded, build-bound child is trusted test code, but a child failure before the expected message can stall the bootstrap test sequence. It is not generalized process-manager timeout/cancellation evidence.
- Execute-rights probes test sealing only after unmapping, rejection while a duplicate writable capability exists, W^X rejection, write denial through a post-seal alias, and NX instruction-fetch fault after execute-rights attenuation. Cleanup suspends the faulted child, unmaps aliases, deletes caps and revokes the frame source.
- Framebuffer metadata is not used for rendering until a dedicated mapping planner succeeds. The debug planner checks minimum width/height, pitch alignment, framebuffer extent arithmetic, physical-address overflow, maximum mapped span and page-count limits; the scanout planner applies its own bounded supported-mode limits. This prevents the debug row-count subtraction from underflowing on a too-short reported framebuffer.
- Device Untyped selection validates device status, size-bit bounds, base alignment, physical-end overflow and complete coverage of the required framebuffer range. The prefix-carve planner advances the source in aligned power-of-two children, bounds the number of carve steps, retains prefix caps until frame retype is complete and checks that the planned prefix sum exactly reaches the framebuffer address.
- Frame retype is batched in fixed groups of eight and destination slots are checked NULL before use. The resulting device frames are mapped RW/UC; explicit Execute mapping is first tested and must be rejected. The debug surface is read back pixel-for-pixel before its readiness marker is emitted.
- The framebuffer CSpace reservation leaves the fixed service-owned tail block unused by the graphics allocation path. `find_framebuffer_root_slot_range` checks the available BootInfo empty-slot extent before scanning; later users recheck destination tags, so a conflicting reservation fails closed.
- The root task emits serial evidence independently from GOP availability, validates BootInfo and the embedded ELF before runtime tests, treats unavailable framebuffer setup as nonfatal diagnostic-only operation, and enters an explicit idle/input-poll loop only after the bounded startup tests complete.

## Findings

No new standalone finding is opened from these ranges at PASS-1 manual-triage depth. The blocking initial child `seL4_Recv` calls are recorded as a prototype liveness limitation, not generalized into a production service guarantee.

## Validation limits

- Manual review: complete for lines `7601-9510` of the exact immutable baseline blob listed above.
- The linked framebuffer mapping planner was read as contextual helper evidence; its source-file lines are not included in the `main.c` range count.
- No new compiler, static-analysis, sanitizer, fuzz, QEMU, OVMF or physical Target 001 run was performed as part of this source review.
- The framebuffer path is a bootstrap diagnostic/Stage 1 prototype. This review does not qualify GPU acceleration, a production display service, or physical hardware mapping.
- `bootstrap/src/main.c` remains PARTIAL because lines `1-819` and `1161-1380` are not yet recorded as reviewed. No `AUDIT COMPLETE` designation is made. FS-10 remains OPEN.
- This is owner-directed AI-assisted self-review, not independent third-party assurance. No owner risk disposition is implied.
