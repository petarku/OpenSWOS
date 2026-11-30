# SWOS achievements – graphics pack

These are graphics only. Give this folder to your coding agent.
`manifest.json` describes every file, its screen position and where text is drawn.

- **Format:** 320×256 PAL lowres, using exactly the menu's own 16 colours in the menu's order (`palette.json`), so index n = menu colour n.
- **File types:** indexed PNGs, plus the same images as 4-bitplane uncompressed IFF ILBM in `iff/`.
- **Colour 0:** see-through everywhere: in the background, row parts and icons. The menu's own blue background shows through.
- **Outlines and text shadows:** colour 3 ($102).

| Folder | Contents |
|---|---|
| `icons/` | 32×32 badges, unlocked and `_locked`, plus 320×256 icon sheets |
| `screens/achievements_list_background_320x256.png` | the empty list screen |
| `screens/achievements_list_example_pageN_320x256.png` | **the approved template**, finished pages (5 per page) |
| `components/` | row parts: unlocked, locked and NEW (blue bar, orange NEW!) |
| `font/` | 5×7 bitmap font sheet (normal and bold); layout is in `manifest.json` |
| `screens/main_menu_mockup_320x256.png` | preview only: where the Achievements button sits in the main menu |

## Drawing a list page
Background + row parts + icons + text at the `manifest.json` coordinates
reproduces the example pages pixel for pixel.

- **5 rows per page.**
- **Bottom of the screen:** "UNLOCKED n/total" and "PAGE n/m".
- **NEXT PAGE:** goes to the next page and wraps back to page 1 after the last.
- **Only one page:** hide NEXT PAGE and the page text.
