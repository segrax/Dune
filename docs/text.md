# Dialogue lettering

The phrase path at 188AF expands the selected language bank and hands the
result to 18B11. The native text reader keeps the game-specific accented
glyph indices, embedded command references and page breaks. At 1CFE4 the
seventh language selects DNCHAR2.BIN (C7h). The six other banks use
DNCHAR.BIN (BBh). Both glyphs and widths change on selection. Each file
has two 128-byte width tables followed by 128 nine-row characters and 128
seven-row characters. Controls 06 and 08 change the font during both
measurement and drawing.

18E16 wraps at words with six-pixel spaces. 18E9E distributes leftover
pixels across the gaps in a full line, leaving the last line and explicit
line breaks ragged. 18DF0 disables justification if a computed gap would
reach 30 pixels. Rows advance by ten pixels.

- With speech and subtitles, DS:223C and 18D62 leave 16 pixels on both
  sides. The bottom of the scratch image is aligned at row 146 by 19025.
  19046 expands each ink pixel into its four immediate neighbours, using
  palette index F0 or 08 as the outline. Mouth updates restore the overlay.
- In Balloons mode, 191D4 picks the horizontal position from the speaker
  table at DS:22A8. 18D8A selects a rectangle at DS:2224 through 2234.
  ICONES.HSQ tile 28 supplies the texture. If one of the two smaller
  rectangles fits, 18DCD takes one bit from the masked generator. A set bit
  selects the next size and rewraps the text. Repainting a phrase reuses
  the choice. A map order response at 18CCD uses the fixed chief panel
  and consumes no balloon draw.
- No Subtitles hides ordinary captions. Defeat messages and certain reports still show text. Speech and replay work in all three modes.
- Prologue captions use DS:2275 below the 152-line artwork. For excess
  lines the native version retains the compact lower panel layout.

191EC reads the screen rectangle from the portrait animation descriptor.
The body and mouth use that origin in all three speech modes. At 109C7
the cutscenes move the Baron 82 pixels right and Feyd 58 pixels right.
The balloon texture sits behind the speaker and the lettering stays in
front. The native renderer uses transparent indexed layers in place of
the original scratch blits and dirty-region restoration. Control 01 swaps the foreground and background ink.

The [portrait callback](portraits.md) advances idle strips independently
of subtitle mode. During action 10 the speaker raises a panel and prints
the localized COMMAND entry selected by DS:1984 using the small font.
Movement above row 76 can continue while the panel is visible. Actions
4 and 5 share the gesture lookup for reply menus and can substitute
numeric sprites for a trade price or outstanding debt. A troop
naming a destination can play a second recording with its own mouth cues.

The reader resolves numeric controls 91 and 92 against the corresponding
byte and word fields in World. Controls 81 through 8C insert command
strings. The last two slots at DS:1201 and 1203 select the player and
equipment names. The palace overlay table starts at DS:120B.

The text test checks all phrase pages in seven language slots, both
subtitle and textured panel placement, and preservation of lettering
through portrait animation.
