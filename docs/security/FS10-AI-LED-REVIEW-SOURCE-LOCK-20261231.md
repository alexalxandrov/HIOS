# FS-10 source-lock provenance review — 2026-12-31

**File reviewed:** `docs/research/SEL4-17.0.0-SOURCE-LOCK.md`  
**Blob SHA:** `452988fbd0cea3732bf7dbcb222d241ac5e4c9e1`  
**Length:** 118 lines, complete-file read  
**Supporting validator:** `tools/verify-sel4-source-lock.sh`, SHA `fc5832d1bd85b4d03db2e535015019e086b3496d` (129 lines; exact blob carried forward from the previous review ledger).

## Review result

The source-lock document is appropriately explicit that the pinned seL4 17.0.0 and l4v commits provide source identity and reproducibility, but do not authenticate the upstream publisher. It records that the API inspection on 2026-12-20 returned `unknown_key` for both annotated release-tag signatures, and that the verification-manifest commit was reported unsigned (document line 52). The document itself says that the local checkout has not yet been created or built (line 3).

The validator is read-only and checks expected repository HEADs, the manifest XML blob and absence of local manifest overrides. It checks tracked-file changes only (`git diff --quiet HEAD --`, source lines 61-63). It does not authenticate release signatures, inspect untracked/ignored files, validate compiler/toolchain or build outputs, or establish proof/test success; this limitation is explicitly stated in its final diagnostic (line 128) and in source-lock document lines 98–99.

## Finding

**HIOS-AUDIT-SOURCE-001 — P2 — upstream publisher authenticity and complete build-input provenance remain unverified — OPEN.**

No evidence in these files demonstrates malicious upstream content. The issue is the missing trust chain: exact immutable commits are reproducible identifiers, not proof that a trusted maintainer published them. The checker also does not establish that a clean build consumed only the pinned tracked inputs.

## Required closure evidence

1. Obtain a separately trusted seL4 maintainer signing key/fingerprint and verify both signed annotated release tags offline; preserve the tag object, target commit, trust root and verifier output.
2. Decide and enforce treatment of untracked/ignored build inputs; enumerate all compiler, linker, generator and dependency inputs.
3. Run the validator on an actual immutable checkout and retain the complete source-lock report. The current source-lock document states that such a checkout/build has not yet happened.

## Disposition

The 118-line source-lock document received a complete manual read in this review. The validator code review is carried forward only because its exact Git blob is identical to the earlier reviewed blob. The trust finding remains open. This is an AI-led source review, not independent third-party assurance or certification.
