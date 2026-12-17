# WriterOS punctuation glyphs

The shell uses LVGL's Montserrat fonts. These small supplemental glyph tables supply punctuation missing from LVGL's default Montserrat ranges, including the em dash in the sample chapter titles. The model keeps the original UTF-8 strings.

The glyph tables use the DejaVu Sans font in the pinned LVGL 9.6.0 archive at `scripts/generators/built_in_font/DejaVuSans.ttf`, SHA-256 `3fdf69cabf06049ea70a00b5919340e2ce1e6d02b0cc3c4b44fb6801bd1e0d22`. The `Opts` comment in each table records the arguments for `lv_font_conv` 1.5.3. The bundled C tables let the image build without a font converter. See [DejaVu-LICENSE.txt](DejaVu-LICENSE.txt) for the font terms.

The page editor and preview default to `writeros_editor_18`, generated from the same font. The full DejaVu Sans TTF and the two serif fonts are rendered offline by LVGL's Tiny TTF renderer. Page files preserve UTF-8 even when the selected font and fallback lack a glyph. The three TTF hashes are in `versions.lock`.

- DejaVu Sans comes from the pinned LVGL archive specified above.
- Literata Regular is from release 3.103. [Upstream release](https://github.com/googlefonts/literata/releases/tag/3.103)
- Source Serif 4 Regular is from release 4.005R. [Upstream release](https://github.com/adobe-fonts/source-serif/releases/tag/4.005R)
