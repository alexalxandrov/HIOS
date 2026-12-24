# HIOS bounded software graphics core

**Status:** host-testable software renderer prototype. It is not yet a display service, window manager, desktop shell, or physical scanout driver.

## Scope

The component provides caller-owned off-screen surfaces with validated dimensions, stride, format and buffer size; a logical `0xAARRGGBB` premultiplied-alpha contract; clipped rectangle fills; a fixed 16-layer compositor with stable z ordering; bounded source-over alpha blending; and rejection of invalid premultiplied colors and source/target memory aliasing. Buffers are borrowed, not allocated or freed by this component.

## Architecture boundary

This component is not linked into bootstrap, does not map or write the GOP framebuffer, and does not accept physical addresses or grant framebuffer authority to clients. The existing GOP banner remains an early-boot diagnostic. A future display service must own scanout and translate validated, capability-backed surfaces to the platform's output format.

The selected primary visual reference is macOS Tahoe 26 (Liquid Glass era); macOS Big Sur 11 through Monterey 12 are secondary behavioral references and fallback patterns where Tahoe-specific effects are too costly or unsuitable. HIOS will use original assets, typography and branding. No Apple source, fonts, artwork or logo are imported. This increment does not draw the full desktop.

## Host validation

`services/graphics/CMakeLists.txt` builds a standalone static library and regression test. Tests cover surface geometry and bounds, format rejection, clipping, invalid colors, z order, alpha blending, layer identity and source/target aliasing. CI is configured to run the test under AddressSanitizer and UndefinedBehaviorSanitizer. These are host-only component tests: no physical panel, touch, keyboard, GPU, EDID, display IPC or hardware scanout is exercised.

## Next gates

1. Add font rasterization and text layout as separately bounded components, without Apple fonts/assets.
2. Define display-service surface capabilities and lifecycle after native IPC/session contracts are approved.
3. Add damage tracking, frame scheduling, clipping and resource accounting.
4. Implement an isolated display server that owns GOP mapping and preserves serial/headless recovery.
5. Add keyboard and pointer input brokerage; touch/pen are separate services.
6. Evaluate GPU acceleration only after DMA and interrupt-isolation gates. Software rendering remains the fallback.

No physical display mode, firmware, EFI variable or storage device is modified by this component.
