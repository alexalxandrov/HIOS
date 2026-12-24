# seL4 tutorials manifest pin for HIOS bootstrap CI

**Status:** Reproducible CI input recorded on 2026-12-24. This is a build-workflow lock, not a seL4 release lock, source-import approval, or verification claim.

## Purpose and separation

The HIOS native/QEMU bootstrap workflow needs the upstream seL4 tutorials workspace because it uses the tutorials' build scripts and support projects. This is distinct from:

- the versioned seL4Test 17.0.0 manifest documented in [SEL4-17.0.0-SOURCE-LOCK.md](SEL4-17.0.0-SOURCE-LOCK.md);
- the separate formal-proof manifest and its matching l4v sources;
- the seL4 kernel source commit itself.

Do not treat these manifest repositories as interchangeable.

## Exact tutorials-manifest input

- Repository: https://github.com/seL4/sel4-tutorials-manifest
- Pinned manifest commit: `368a9eb5e33e92c37f833a29ffc49709d83805ea`
- File: `default.xml`
- Git blob SHA-1: `3e2b4c7bcaf37c398e0e170bbe7b0f935dbc7472`
- The manifest pins the tutorials project to `9fa3ebef81e84e77029373b80a32bb87f884a356`.
- HIOS then explicitly checks out the seL4 kernel at the seL4 17.0.0 source commit `62e345c240a15671484530b4e6e069ce266c28d7` before applying the HIOS-specific kernel patches.

The exact commit's upstream diff changes the manifest's `kernel` project revision from `2ff0b4bd975475270bd677b83b14c8612407d688` to `8ba0f98b6fd20a74b8eae9cf8ce9eee3d91c291d`. The HIOS workflow deliberately overrides that manifest kernel checkout with the pinned 17.0.0 commit above before configuring or compiling HIOS. The rest of the manifest is held by the exact commit/blob identity.

## CI enforcement

The workflow must use the immutable commit, not `master`:

```sh
repo init -u https://github.com/seL4/sel4-tutorials-manifest.git \
  -b 368a9eb5e33e92c37f833a29ffc49709d83805ea

test "$(git -C .repo/manifests rev-parse HEAD)" = \
  "368a9eb5e33e92c37f833a29ffc49709d83805ea"
test "$(git -C .repo/manifests hash-object default.xml)" = \
  "3e2b4c7bcaf37c398e0e170bbe7b0f935dbc7472"
```

After `repo sync`, CI separately checks the tutorials project revision, then fetches and checks out the exact seL4 17.0.0 kernel commit. Any manifest update must be reviewed as a source-set change and must update this record and the workflow lock together.

## Integrity limits

A commit and blob hash make the selected content reproducible; they do not authenticate the publisher or prove that upstream source is benign. Release tag/signature verification remains governed by the seL4 17.0.0 source-qualification plan. This CI lock does not establish formal proof coverage, successful HIOS execution, or physical Target 001 compatibility.
