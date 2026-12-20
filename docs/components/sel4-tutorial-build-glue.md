# seL4 tutorial build glue

Status: **build-tooling dependency only; not part of the HIOS runtime**.

- Upstream: https://github.com/seL4/sel4-tutorials
- Exact revision: `9fa3ebef81e84e77029373b80a32bb87f884a356`
- Manifest repository: https://github.com/seL4/sel4-tutorials-manifest
- Manifest branch tip observed by CI: `c92a2da705bee6efd69e8a5a329bba44f58c312e`.
- Exact `default.xml` Git blob: `cd48ebb9026cb44e528be5f20f8e22c4d3f51f86`; CI verifies this blob before syncing. The XML pins every project revision.
- License: BSD-2-Clause. No tutorial source files are copied into HIOS.
- Purpose: use upstream CMake package discovery and rootserver/elfloader integration in the disposable build workspace.
- HIOS-owned files: `bootstrap/CMakeLists.txt` and `bootstrap/src/main.c`.
- CI replaces the manifest kernel checkout with exact HIOS seL4 17.0.0 source-lock commit `62e345c240a15671484530b4e6e069ce266c28d7` before configuring.
- Runtime dependency: none. The tutorial repository is not linked into the root task or included as a HIOS runtime application.
- Security impact: build-time helpers only; the root task links seL4 runtime/libsel4 support libraries from the pinned workspace.
- Validation: pending first native build and disposable QEMU execution.
- Update policy: any revision change requires rechecking the complete manifest, license inventory, generated build graph and exact kernel commit.
