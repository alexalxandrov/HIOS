# HIOS UI font assets

HIOS bundles the Inter variable font from the Google Fonts repository:

- Upstream: https://github.com/google/fonts/tree/main/ofl/inter
- File: `Inter[opsz,wght].ttf`
- Upstream Git blob SHA-1: `047c92f6e2212473dc436020afed689527076d44`
- License: SIL Open Font License 1.1; see [OFL-Inter.txt](OFL-Inter.txt).

The build generates two grayscale A8 glyph faces:

- UI: 14 px, weight 400, optical size 14.
- Display: 22 px, weight 600, optical size 22.

The generated glyph tables are derived font software and remain under OFL-1.1. The HIOS interface code and font-pack generator are separately licensed as marked in their source files. Apple system fonts, SF Symbols and Apple artwork are not included.

To regenerate manually, install Pillow (see `tools/requirements-font-generation.txt`) and run:

```sh
python3 tools/generate_hios_inter_font.py \
  --font assets/fonts/InterVariable.ttf \
  --output /tmp/hios_gfx_font_inter_generated.c
```
