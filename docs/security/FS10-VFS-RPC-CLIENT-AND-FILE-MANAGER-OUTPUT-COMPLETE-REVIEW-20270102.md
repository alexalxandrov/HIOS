# FS-10 baseline source review — VFS RPC client and File Manager output publication

**Review date:** 2027-01-02 UTC  
**Reviewer:** ChatGPT GPT-6, owner-directed AI-assisted self-review  
**Immutable baseline:** `b79d382154677981e5ee42853df8c84082500dd1`

## Files read completely

- `services/vfs/src/hios_vfs_rpc_client.c`: 535 lines, blob `884e96a4bbd81360a91e2da8e2dec7f1b9f791a8`.
- `services/vfs/include/hios_vfs_rpc_client.h`: 149 lines, blob `68dab1ddf771338e87dda18d38eb2034c136c71d`.
- `tests/c/hios_vfs_rpc_client_test.c`: 477 lines, blob `9c3a32bd6477aad164f73caf653f538fa055344d`.
- `services/vfs/src/hios_vfs_file_manager.c`: 461 lines, blob `f7de5ca600ee1d8f1532ce55ff52f5ffe5996475`.
- `services/vfs/include/hios_vfs_file_manager.h`: 89 lines, blob `7e8fabc9fe134209d871b562f0f545b681165d03`.
- `tests/c/hios_vfs_file_manager_test.c`: 569 lines, blob `3f13ad9026b509bbb41cf860df86ad985d01045e`.

This is PASS-1 owner-directed AI-assisted review. It is not a security sign-off, independent third-party audit, certification or formal verification.

## Finding HIOS-AUDIT-RPC-CLIENT-001 — P3 (provisional) — operation status is published before semantic response validation

**Status:** OPEN.

### Evidence

1. `invoke()` validates the generic response envelope, then immediately writes `*operation_status_out = response->status` and returns `HIOS_VFS_RPC_OK`.
2. Callers such as `hios_vfs_rpc_client_stat()`, `open()`, `read()`, `opendir()`, `readdir()` and `file_data_operation()` perform further opcode-specific semantic validation after `invoke()` returns.
3. If those checks reject the payload, the public operation returns `HIOS_VFS_RPC_BAD_ENVELOPE` and deactivates the client, but `operation_status_out` has already been changed. For example, a valid STAT wire envelope with filesystem status `HIOS_VFS_OK` and an invalid `node_type` causes `stat()` to return `BAD_ENVELOPE` while publishing `HIOS_VFS_OK` to the caller.
4. The public header says outputs are published only after the RPC and operation result have been validated. The current test harness corrupts the generic response magic, but did not test a valid outer envelope with an invalid operation-specific payload.

### Impact and preconditions

A malformed or inconsistent VFS response can leave a false successful filesystem status in caller memory even though the API returns `BAD_ENVELOPE` and poisons the client. A caller that logs or branches on `operation_status_out` despite the RPC error may misclassify the failure. This is a correctness and fail-closed contract defect at the trusted transport boundary; no application-controlled memory write, code execution or privilege escalation is demonstrated. P3 is provisional.

### Required remediation

- Stage `operation_status_out` in a local variable for every operation that performs semantic payload checks after `invoke()`.
- Publish the filesystem status only after all operation-specific response checks succeed. On a malformed payload, preserve every caller output, except the documented `read` rule that pre-clears `bytes_read_out` to zero.
- Add a regression returning a valid generic envelope with an invalid STAT node type; require `BAD_ENVELOPE`, unchanged status sentinel and unchanged node output.

**Remediation PR:** #190 implements staged publication for STAT/OPEN/READ/OPENDIR/READDIR/WRITE/APPEND and adds the malformed-STAT regression. Exact HEAD `f93abdfc8136840f56196a42feb1e8361702cbd4` passed Storage Host Core (RPC client 72 checks, File Manager 138 checks, CTest 29/29, ASan/UBSan and 5,000-run fuzz smoke) and Python; QEMU/OVMF are still running.

## Finding HIOS-AUDIT-FILE-MANAGER-OUTPUT-001 — P3 (provisional) — read outputs can overlap the borrowed RPC client

**Status:** OPEN.

### Evidence

1. `hios_vfs_file_manager_read_selected()` validates `manager`, `destination`, and `bytes_read_out`, rejects overlap with the `hios_vfs_file_manager_t` object and rejects destination/count overlap.
2. The manager's `client` is a separately borrowed `hios_vfs_rpc_client_t` object holding the exchange callback, context, session token, sequence and active state. The output checks do not reject `destination` or `bytes_read_out` overlap with that client object.
3. `read_selected()` sets `*bytes_read_out = 0` before the first RPC. If the count pointer aliases the client, this write can corrupt the client before OPEN.
4. File data is first read into a local stack chunk and then copied into `destination` inside the multi-chunk loop. If destination aliases the client, the first successful chunk can overwrite client state before the subsequent READ/CLOSE operations.
5. The File Manager header documents the client/transport as borrowed but does not state that read output buffers must be disjoint from the borrowed client. Existing tests reject output overlap with the manager and overlap between the two outputs, but not overlap with the client.

### Impact and preconditions

A trusted caller can corrupt the File Manager's borrowed RPC client by passing the client's memory as an output buffer. The count-output case can invalidate the transport before the first RPC; the destination case can corrupt it during a read and prevent later chunks or CLOSE. This is a trusted API memory-contract defect; no untrusted application-controlled pointer path or privilege escalation is demonstrated. P3 is provisional.

### Required remediation

- Reject `destination` overlap with `manager->client`.
- Reject `bytes_read_out` overlap with `manager->client` before writing the initial zero count.
- Document that both outputs are disjoint from the manager, borrowed RPC client and each other.
- Add negative tests for both aliases and verify the RPC client remains byte-for-byte unchanged.

**Remediation PR:** #191 implements the overlap checks, public contract update and both regressions. Host-side Python has passed; Storage Host Core, QEMU and UEFI/OVMF workflows are still running.

## Validation boundaries

- All six files above were read in full at their exact immutable-baseline blob SHAs.
- Tests were read in full as corroborating context.
- PR validation is evidence for exact remediation commits only; it does not change immutable-baseline findings automatically.
- FS-10 remains OPEN. Neither finding is owner-dispositioned.
