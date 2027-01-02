# Tahoe 26 Dark visual comparison

This tool compares a real macOS Tahoe 26 Dark capture with a HIOS capture.
It intentionally does **not** resize, crop, register or otherwise align images:
a dimension mismatch is an error, and equal dimensions still require matching
display scale, wallpaper, accessibility settings and UI state.

## Install

Use a disposable Python environment (Python 3.12+):

```sh
python3 -m venv .venv
. .venv/bin/activate
python -m pip install -r tools/graphics/requirements-visual-compare.txt
```

## Compare

```sh
python tools/graphics/compare_screenshots.py \
  --reference evidence/tahoe26-dark/desktop/reference.png \
  --actual evidence/tahoe26-dark/desktop/hios.png \
  --output-dir build/visual-comparison/desktop \
  --label desktop-idle
```

Outputs: `overlay.png`, `difference.png`, `metrics.json`, and `report.md`.
Metrics include RGB MAE, changed-pixel fraction and global luminance SSIM.
Global SSIM is intentionally labelled coarse; it is not a windowed/perceptual
acceptance metric. Always inspect the images and relevant interaction recordings.

## Reference capture protocol

Record the exact macOS version/build, Mac model, display model, native resolution,
effective resolution/scaling, refresh rate, Dark appearance, wallpaper, menu-bar
settings, accessibility settings (including Reduce Motion/Increase Contrast),
Dock settings, app/window state, pointer location and capture method. Record the
HIOS commit, GOP mode, effective resolution, UI state and input sequence too.

Keep original captures immutable. Use a distinct directory per state and do not
mix reference sets from different builds or configurations. Do not redistribute
Apple-owned screenshots/assets publicly without confirming rights.

A comparison result is **MEASURED / DEVIATIONS OPEN**, never automatically
**FIDELITY-ACCEPTED**. Acceptance still requires matched reference metadata,
region-level review, state/transition tests, OVMF validation where applicable,
accessibility/performance review and explicit disposition of remaining differences.
