# HIOS software scanout conversion

**Status:** host-testable conversion from an internal premultiplied ARGB8888 surface to caller-supplied scanout memory.

The presenter accepts validated off-screen surfaces and a bounded destination descriptor, composites source pixels over an explicit opaque premultiplied background, and converts to RGBX8888, BGRX8888 or little-endian RGB565. It validates exact dimensions, bytes-per-pixel, stride, total buffer size and memory non-overlap. Source pixels are preflighted for the premultiplied-alpha invariant before any output is written. The compositor likewise preflights every source layer before modifying its target, preventing partial output when a layer contains malformed pixel data.

The scanout descriptor stores only a borrowed memory pointer, never a physical address. The host tests use ordinary arrays. A future display service must obtain and map the GOP framebuffer, own its access, perform mode selection and pass only the mapped byte range to the presenter. None of those hardware operations are in this component.

Color output is an explicit byte-level contract: RGBX emits R,G,B,0; BGRX emits B,G,R,0; RGB565 emits a little-endian 5:6:5 value. Padding bytes at the end of each scanline are not touched. Alpha is composited over the caller-selected opaque background.

This does not implement GOP discovery, EDID, display mode setting, page flipping, VSync, damage tracking, GPU acceleration, multiple monitors or physical framebuffer mapping.
