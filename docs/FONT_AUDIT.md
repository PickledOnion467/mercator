# Font audit

Rule: Mercator's interface uses only original fonts. These are the installed EU4 bitmap fonts
(`gfx/fonts/*.fnt`), plus Project Alice's original typefaces (`assets/fonts`, roles in
`assets/fonts/font.txt`) where those bitmap fonts cannot draw the text.

## Findings (2026-11-26)

| Where | Before | Now |
|---|---|---|
| Authored layout (`campaign.gui`) | `vic_18`, `vic_22`, `vic_29s` (installed) | unchanged |
| Text boxes with no font named | Windows Georgia | `vic_18`, EU4's default |
| Wrapped text (history, idea effects, mission titles, row bodies) | Windows Georgia | installed font, word-wrapped |
| Single-line text wider than its box | silently switched to Georgia | installed font, cut with an ellipsis as EU4 does |
| Curly quotes, dashes, the ellipsis and similar punctuation (U+2018, U+2013...) | no glyph, so Georgia | mapped to the fonts' Windows-1252 glyphs |
| Tooltips | Georgia body and title | `vic_18` body, `vic_22` title |
| Campaign clock status line | Georgia | `vic_18` |
| Campaign panel helper text and buttons | Georgia / Segoe UI | `vic_18`, headings `vic_22` |
| Native controls of the non-EU4 preview panel | Segoe UI | Libre Caslon Text (original) |
| Map labels when EU4's map font is unavailable | Segoe UI Semibold | Source Serif 4 Subhead (original map-label face) |
| Characters outside Windows-1252 (e.g. CJK, Arabic names) | Georgia / Segoe UI | Libre Caslon Text body, Source Serif 4 Subhead headings |

`assets/fonts/*.ttf` came with the original Project Alice 1.1.4 baseline and are unchanged.
`original_fonts_win.hpp` registers them for the Mercator process only (`AddFontResourceExW` with `FR_PRIVATE`).
They are found beside the executable or under the asset root.

## Not covered

- GDI font linking may still pick a system font for scripts the original faces lack. The original
  `STZhongsong`, `STXinwei` and `Noto Naskh Arabic` faces are registered but not selected by script.
- Windows draws the title bar and the native `MessageBox` error dialogs in its own fonts.
