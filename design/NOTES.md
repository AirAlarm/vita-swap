# VitaSwap 0.1 — dark theme

Both themes are current. `light/` holds the alternative. Run `draw.py` for dark and `draw.py --light` for light. Main menu: SELECT switches themes without moving the selection. Remember the last choice on this console across launches; default to dark on first use. Persistence belongs to the app, not these previews.

The two arrows carry the same 3–4–3 layout between handhelds. The gold bubble stays in the same slot. `overview.png` shows the circular crop at 128 px and the four action icons at 40 px. The five screen files are full-size references, not backgrounds to put text on.

## Artwork

- `icon0.png` 128×128, `bg.png` 840×500, `startup.png` 280×158: opaque 8-bit indexed PNGs (type 3). Keep the white LiveArea title and tagline in the system template. The background leaves the upper left clear.
- `restore.png`, `save.png`, `undo.png`, `report_icon.png`: transparent 40×40 RGBA in menu order. Use unchanged on both row colours. `report.png` is the saved screen.
- For a C renderer, the header emblem can be copied from `menu.png` at (833,7), 80×80, against the solid header. `draw.py` includes the separate `emblem` and `handheld` drawing functions for transparent bitmap export. The handhelds are illustrations, not identification by case colour.

## Type and colour

M PLUS Rounded 1c, Medium and Bold, SIL Open Font License 1.1. Sizes in pixels: 36 Bold for titles and Saved; 24 Bold for actions, results and the first confirmation line, 24 Medium for body and paths; 20 Medium for details and 20 Bold for controls.

Page #081927, header #092D45, title #FFFFFF, body #EFF7FC, secondary text #B0C7D8. Focus #104953 with a 3 px inset border and right chevron in #62E8CF. Use body colour for both selected lines. Icons and success #62E8CF, failure #FF958C. Dividers #254155, footer and inactive console row #10293B. Restart notice #392F20 with gold text #FFD266. LiveArea sky #103B57, waves #124C65, #105D70, #0E7180, #10848A.

## Placement at 960×544

- Header height 94. Title left 46, vertical centre 44. Footer starts at 480, controls centred at 512, first button left 46.
- Status symbol centre (60,125), text left 86. Keep the row positions fixed if there is no previous result.
- Menu row centres y=193,271,349,427. Focus rectangle x=28, width 904, height 76, radius 18. Icons centred at x=70. Text left 112, centres 17 above and 13 below row centre. Chevron tip x=892.
- Console rows: PCH-1000 “Fat”, PCH-2000 “Slim”. Same insets and radius, height 124, centres y=240,376. Illustrations centred at x=154, text left 288.
- `fat.png` and `slim.png` are 208×104 transparent sprites for both themes. Draw at (50,188) and (50,324). Fat: charcoal with silver trim and oval buttons. Slim: white with round buttons and softer corners.
- Confirmation text left 48, first centre y=144, line step 46. Restart notice at (28,333), 904×114. Keep the actual counts and path dynamic. Report check centre (480,208), radius 60; Saved and path centred at y=308 and 375.

Run `design/draw.py` with the existing Pillow environment and fonts to regenerate the PNGs. It reads `app/menu.h` and writes only beside the script.
