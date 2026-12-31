# FS-10 AI-led review checkpoint — Process Manager PM-1

**Review date:** 2026-12-31 UTC  
**Reviewer:** ChatGPT GPT-6, owner-assigned AI-assisted technical self-review.  
**Assurance limitation:** This is not an independent third-party audit, certification, formal verification, or guarantee of safety. The project owner retains final acceptance authority.  
**Immutable baseline:** `b79d382154677981e5ee42853df8c84082500dd1`  
**Baseline tree:** `856c7c63f1d97b1a408d3aa3662e6da2a1398b0c`

## Scope and coverage

Six complete files were manually read at the immutable baseline, with the resource-accounting interface included as a cross-boundary dependency. Total recorded coverage: **1,073 source lines**.

| File | Blob SHA | Lines | Coverage |
|---|---|---:|---|
| `bootstrap/include/hios_process_manager.h` | `067adbc0a9c985b30bac17d2ca6f99e5ad525af1` | 153 | Complete file |
| `bootstrap/src/hios_process_manager.c` | `dece476127829b1de847bda5a0d72e4aa3f61a88` | 400 | Complete file |
| `tests/c/hios_process_manager_test.c` | `485935380e4bec8d811155102d3daa303d792a90` | 308 | Complete file |
| `.github/workflows/hios-process-manager.yml` | `8ad4fd0a6af4f2fcf0db009c472a125bb01d3215` | 49 | Complete file |
| `bootstrap/CMakeLists.txt` | `57e170596261fddb5de61ab609e57856b2a5f3a8` | 119 | Complete file |
| `bootstrap/include/hios_resource_accounting.h` | `684daebe8234b49c965b9c29d3f94b417ddbabcc` | 44 | Complete file |

**Method:** complete-file manual source reading; cross-reference of the Process Manager API and the existing resource-accounting contract; inspection of negative and lifecycle test cases; inspection of the exact-source host CI workflow. This is an initial review pass only. No static analyzer, fuzz campaign, live kernel IPC test, adversarial runtime test, or physical-target test was performed as part of this checkpoint. Tool versions were not independently captured here and are not claimed.

The Process Manager record is explicitly metadata-only: it stores no kernel capability, CSpace slot, endpoint badge, virtual address, or kernel-object handle. The separate resource-accounting header also states that its ledger is metadata only and that callers must retain and validate real allocation authority. Thus these APIs do not themselves create, constrain, revoke, or prove ownership of seL4 objects.

## Findings — open, no exploit demonstrated

### HIOS-FS10-PM-001 — P2 — Registry immutability is a convention, not an enforced property

**Location:** `bootstrap/include/hios_process_manager.h:68-72`; `bootstrap/src/hios_process_manager.c:114-120, 147-155`.

The registry exposes its manifest array, count, and `sealed` byte in a public writable struct. `manager_valid()` trusts the flag and count; it does not prove the catalog has remained unchanged since initialization. A caller with write access to the registry can change an app's image pointer, rights or quotas after initialization. No untrusted write path is established in this bounded Bootstrap prototype, so this is an architectural trust-boundary gap rather than a demonstrated remote exploit.

**Required remediation:** make registry storage private to the trusted manager; publish read-only data after initialization or retain a canonical immutable snapshot and validate it at every privileged use. Do not describe the current `sealed` flag as hardware-enforced sealing.

### HIOS-FS10-PM-002 — P2 — Image digest is only checked for nonzero bytes

**Location:** `bootstrap/src/hios_process_manager.c:56-77`; API contract in `bootstrap/include/hios_process_manager.h` (registry initialization comment).

`manifest_valid()` checks that at least one byte of `image_sha256` is nonzero. It does not calculate SHA-256 over `image_bytes`, compare the digest, parse the ELF, or bind the image to a signed/source-build manifest. The header delegates image immutability and digest/provenance establishment to its caller. The current static compile-time catalog can be supplied by trusted build logic, but the PM-1 API does not enforce this premise itself.

**Required remediation:** have the trusted loader verify the exact byte range and ELF policy before a launch, compare a cryptographic digest calculated over those bytes to the pinned manifest digest, and bind the digest to the source/build provenance. The PM-2 branch's build-time digest generation is an incremental mitigation, not proof that the PM-1 API itself verifies image integrity.

### HIOS-FS10-PM-003 — P2 — Resource quotas are declarative metadata, not allocation enforcement

**Location:** `bootstrap/include/hios_process_manager.h:35-43, 54-65, 91-101`; `bootstrap/include/hios_resource_accounting.h:31-40`; manifest validation in `bootstrap/src/hios_process_manager.c:79-85`.

PM-1 validates minimum quota values but does not reserve per-instance resources or hold allocation authority. The separate resource-accounting API explicitly says it is metadata only and its caller must retain actual allocation authority. PM-1 must therefore not be treated as an enforced TCB/frame/CSpace quota boundary.

**Required remediation:** account actual allocations and releases at the trusted seL4 retype/map/unmap/delete/revoke call sites; bind each reservation to a specific instance generation; fail closed on every partial allocation and cleanup path; and test actual kernel-object counts against the ledger after success and failure.

### HIOS-FS10-PM-004 — P2 — Manager operations are not concurrency-safe

**Location:** `bootstrap/src/hios_process_manager.c:197-265, 315-349`.

Instance-slot selection, generation increments, and lifecycle transitions are plain reads and writes. There is no lock, atomic protocol, or API-enforced single-thread ownership. This is compatible only with a serialized trusted caller. Concurrent calls can race on slot allocation, IDs, generations, and state. No concurrent caller is established in PM-1, but PM-5's multi-client scope cannot assume this code is thread-safe.

**Required remediation:** state and enforce a single-thread owner/serialized RPC model, or add a reviewed synchronization scheme. Add adversarial concurrent tests before permitting concurrent access.

### HIOS-FS10-PM-005 — P3 — Output alias checks do not include manifest image ranges

**Location:** `bootstrap/src/hios_process_manager.c:207-215, 352-365`.

The manager checks output pointers against the manager and registry structs and checks output-to-output aliasing, but not against the memory range described by each manifest's `image_bytes/image_size`. A trusted caller could provide an output pointer into writable image storage, and a successful metadata write could mutate those bytes. No untrusted route to invoke these APIs with attacker-controlled pointers is established.

**Required remediation:** reject output ranges that overlap any registered image or other immutable manifest-backed region, or replace pointer-output APIs with value-returning/caller-owned result storage outside protected ranges.

## Incremental follow-up after PM-2 — not a baseline rewrite

PM-2 adds a build-bound image snapshot: the SHA-256 header is generated from the exact child ELF bytes that are embedded for the registered `VSpaceProbe`, and the launch path validates that registered image through the bounded ELF profile before loading. This mitigates accidental mismatch between the embedded bytes and the generated build identity for this fixed image. It does **not** make the PM-1 catalog API recompute/verify arbitrary manifest digests, and does not establish signed provenance or a general authenticated package loader. PM-002 therefore remains an architectural API limitation.

PM-2 also adds per-instance numeric reservations in the metadata ledger before the single probe launch and releases those reservations after successful cleanup/revoke. The ledger is still not automatically derived from or enforced at every seL4 retype/map/unmap/delete site. PM-003 remains open until actual object allocation and cleanup are bound to the ledger across all paths.

### PM-005 remediation — PR #151 MERGED / RETESTED

PR [#151](https://github.com/alexalxandrov/HIOS/pull/151) merged as `385b094c8cba0e085319fc2fa08c11eab3c346ad`. `hios_pm_manager_begin()` and `hios_pm_manager_query()` now reject output ranges overlapping every registered manifest image range. C regression tests cover both API paths. Exact-head checks on `190604dc665fbf42684d38507917936b1f463656` passed: Process Manager host #52964709304, Python #52964709448, QEMU #52964709452 and UEFI/OVMF #52964709334.

**Disposition:** HIOS-FS10-PM-005 is REMEDIATED / RETESTED for the bounded metadata API. This is not a general pointer-safety proof.


## Existing tests and limitations

The host test suite exercises catalog validation, duplicate/disabled IDs, path-scope validation, quotas, pointer overlap against registry/manager structs, state transitions, stale generations, and fixed table capacity. It uses small synthetic byte arrays and arbitrary nonzero digest bytes; it does not prove ELF validity, digest correctness, seL4 object allocation, endpoint authority, real rollback, or concurrent use.

The PM-1 host workflow compiles with strict C11 warnings-as-errors and includes ASan/UBSan. Passing host tests are supporting evidence for the tested metadata functions only; they do not close the findings above.

## Disposition

- All six files: **PASS 1 — complete manual read; no security sign-off**.
- Findings PM-001 through PM-004: **OPEN**. PM-005: **REMEDIATED / RETESTED** by PR #151.
- No file is marked `AUDIT COMPLETE`.
- The refreshed exact-baseline inventory has 273 executable/source/build/test/CI candidates, 3,802,800 bytes total. Only the six files listed above have a recorded complete-file review in this checkpoint. Remaining entries are `NOT REVIEWED`.
- FS-10 remains **OPEN**. This note is not an independent audit or release qualification.
