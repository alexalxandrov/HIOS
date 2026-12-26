# Font rendering donor review

- Date: 2026-12-26
- Status: research decision; no third-party font code vendored
- Scope: antialiased font rasterization and complex text shaping for the HIOS desktop

## Decision summary

Evaluate **FreeType 2 + HarfBuzz** as the preferred font pipeline, with parsing and shaping isolated behind a HIOS Font Service boundary. Do not integrate stb_truetype as an in-process parser of untrusted font data in its current upstream form.

## Candidates

### stb_truetype

- Upstream: https://github.com/nothings/stb
- File reviewed: https://github.com/nothings/stb/blob/master/stb_truetype.h
- Version reviewed: v1.28
- License: public domain, alternatively MIT; retain the selected notice if code is copied.
- Strengths: single-header C implementation, compact integration model, caller-buffer rasterization APIs, grayscale antialiased glyph bitmaps.
- Blocking security finding: the upstream header explicitly states that it does not range-check offsets found in font files and that a malicious font can cause arbitrary memory reads.
- Decision: **do not parse untrusted font files with this code in the normal desktop address space**. A hardened fork would require a complete offset/range audit and fuzzing, not a superficial wrapper. A separate seL4 service could reduce impact, but isolation does not replace bounds checking.

### FreeType 2

- Upstream: https://gitlab.freedesktop.org/freetype/freetype
- Documentation: https://freetype.org/freetype2/docs/
- Version reviewed: 2.15.0 (upstream README at review time)
- License choices: FreeType License (FTL) or GPLv2-or-later. For a non-GPL HIOS distribution, the FTL is the practical candidate; it has an attribution/advertising condition that must be fulfilled. Do not assume the FTL is equivalent to plain MIT/BSD.
- Strengths: mature C font engine, broad TrueType/OpenType support, modular drivers, customizable build, caller-controlled memory manager and memory-face APIs.
- Integration concerns: requires a deliberately configured module set, memory management, build glue, and security review. Do not enable unnecessary font drivers or compression/image modules.
- Decision: preferred rasterizer candidate, pending a minimal freestanding/isolated build proof and security review of the selected modules.

### HarfBuzz

- Upstream: https://github.com/harfbuzz/harfbuzz
- License: Old MIT for core; generated Unicode data and individual subdirectories carry additional notices that must be preserved.
- Strengths: OpenType shaping, glyph substitution/positioning, complex scripts and language-aware text layout; optional FreeType integration.
- Role: shaping engine, not a replacement for the rasterizer.
- Decision: preferred shaping candidate, pending minimal static-build and dependency review.

## Proposed HIOS boundary

1. Keep the graphics core independent of FreeType/HarfBuzz. Its 8-bit coverage-mask API is the raster output contract.
2. Run font parsing and shaping in a dedicated HIOS Font Service with no display framebuffer, GPU, input-device, storage-write, or arbitrary physical-memory authority.
3. Supply font bytes through a bounded read-only buffer capability. Validate file length before mapping and cap per-font memory, glyph count, output dimensions, and work.
4. Give the service a fixed memory arena and explicit allocation budget; do not let font parsing allocate from kernel or Bootstrap memory.
5. Return bounded glyph-run metadata and coverage bitmaps through a versioned IPC/shared-buffer contract. The graphics/compositor side independently validates all dimensions, strides, lengths, and glyph positions.
6. Fuzz the font service with malformed SFNT/TrueType/OpenType inputs under ASan/UBSan on the host before considering seL4 integration.
7. Preserve a known-good built-in fallback font and the current simple glyph path for recovery.

## Not yet decided

- Exact FreeType module list and build configuration.
- HarfBuzz subset/configuration and Unicode-data notices.
- Font file format policy and whether user-installed fonts are supported in the first release.
- Font Service memory budget and IPC buffer sizes.
- Font hinting policy and grayscale rasterization settings.
- Whether a font service restart invalidates all glyph cache generations.

## Acceptance gates

- License/provenance manifest checked into HIOS.
- Reproducible static build with pinned upstream commit hashes.
- No hidden libc, filesystem, threading, or host OS dependency in the service build.
- Malformed-font fuzz corpus passes without out-of-bounds access, crash, or unbounded resource use.
- Coverage bitmap output passes HIOS surface and buffer validators.
- Russian and English text shaping, fallback, combining marks, ligatures, and mixed-direction text have explicit tests.