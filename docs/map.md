# Dune map

The detail view uses the original MAP.HSQ and TABLAT.BIN from game_init,
the 28-byte location records in DS at 0100h prepared by state_init, and
the English COMMAND1 bank and font from text_init. Location numbers start
at 1. Bit 7 of record byte 10 hides an undiscovered site. The initial
visible set in this build is 1, 2, 12, 13 and 14.

The IDA names below identify DOS routines in the supplied DNCDPRG image.
Addresses in the DNVGA paragraph are file offsets after HSQ decompression.

| Address | Name | Purpose |
| --- | --- | --- |
| 15A1A | enter_dune_map | Begin panel transition |
| 15A56 | init_dune_map_frame | Set the viewport from DS 1482h |
| 15A9A | redraw_dune_map | Compose terrain and markers |
| 15B5D | center_map_on_player | Copy world position to DS 197Ch |
| 15B69 | draw_map_border | Four nested outlines |
| 15BB0 | show_map_instructions | Command 226 and rallied troop count |
| 15DCE | draw_visible_map_locations | Filter records and cache marker coordinates |
| 15E42 | map_location_sprite | Select ONMAP art by location kind |
| 15E6B | find_nearest_map_sietch | Compare Manhattan distances |
| 15ED0 | lookup_map_marker | Find cached marker by record |
| 162C9 | project_map_location | Read location coordinates |
| 162D6 | project_and_clip_map_point | Check viewport bounds |
| 1B647 | world_to_map_screen | Scale longitude by latitude ring width |
| 1B6C3 | draw_map_terrain | Select detail or overview mode |
| 1B7D2 | copy_wrapped_map_row | Copy overview cells across the seam |
| 1C343 | draw_sprite_centered | Centre the sprite on a projected point |

The detail branch dispatches through DS 3929h to the DNVGA jump at 0057h.
1E4Ch sets up 36 groups of four scanlines. 1F25h interpolates four
horizontal samples per cell. 2023h and 2053h interpolate from the smaller
ring towards the larger one on either side of the equator. 2243h uses
the upper nibble plus 16 to index the map palette.

At 1FA7h the first interpolation sample comes from the byte immediately
before the starting address, even when a polar ring begins at the seam.
21A0h shades the outer scanlines using the distinct north and south
widths stored at driver offsets 07F7h and 082Fh. Short rings retain
samples from the previous render beyond their endpoints. Clearing the
scratch rows on every redraw changed pixels around latitude âˆ’75.

The port centres on the selected site. Clicking selects a marker within
19 Manhattan pixels, including palaces. Previous and next cycle discovered
records in table order. These interaction choices and the compact name
panel are provisional. The globe, map help,
animated markers and troop orders are separate from this detail view.
The test checks selection, wrapping, hidden sites and a second visible
marker east of the initial palace.

## Dialogue action 13

1A28E dispatches two effects independently. For troop voices 1456C
computes the place recording as 2BCh plus the zero-based region times
16 plus the suffix. 1A789 chains it to the spoken report. The map is
suppressed for speech balloons and for reports on the current location.
The same map also appears during the epidemic dialogue.

The PALPLAN frame at 22E4h encloses a 112 by 56 viewport at 22F4h.
1B714 centres the terrain at (232,59) and clamps latitude. The overview
path in DNVGA at 22EBh wraps each row, uses the low terrain nibble and
shades polar edges. ICONES supplies the site markers and flag 54 at
162FE. The portrait animator protects the frame from subsequent updates.
The test checks the frame bounds, suppression and recording 2D1h for
Carthag-Tuek. These checks do not establish pixel or audio parity.

## Strategy view

The strategy view uses HUD layout 10 with the command order at DS 20F4.
Hovering over a marker opens a 106-pixel-wide information window.
Visibility, location type and battle state select its height from 11D0h.
The window contains a name, equipment stacks or combat gauge, and
vegetation where unlocked. Stock icons come from ONMAP via 192Fh.
Both horizontal and vertical stacks compress to a minimum two-pixel step.

The player uses ICONES 76. Each troop animation advances through triples
of sprite number and signed coordinate changes. 15A66 schedules 16B34
every 15 ticks. Every fourth callback advances the common list, giving a
300 ms interval at 200 Hz. The native view redraws the popup over the
updated landscape. 16946 tests troop bounds in reverse draw order.
Selecting a troop creates a separate focus ring using sequence 18FDh.
16B34 advances it every 75 ms, including the common list pass. Clicking a marker enters its report directly at 18685. Before telepathy
unlocks, 1872C only accepts troops at Paul's location. With a range of
two or more, a distant marker can open the limited menu (81, 82).
17C24 replaces both ring sequence pointers with DS:1916, which holds
each sprite for two frames. Command 81 cycles through displayed troops
in wrapping ID order. Order replies stay in the same 59-pixel portrait
panel while markers continue animating outside its frame. Tests check
gauge positions, popup restoration, timing and HUD preservation.

| Address | Purpose |
| --- | --- |
| 153F1, 15406 | Toggle the 170 by 108 region overview |
| 1563E, 15728 | Draw legend and collect occupation counts |
| 157E5, 1586E, 158E4 | Encode the region palette, rotate the occupation bands |
| 15B1E | Find the prospectors at troop offset 08E0 |
| 15EE4, 1600E, 16252 | Position and populate the information window |
| 160D6, 1617A, 161D3, 17E3D | Battle balance, vegetation and equipment stacks |
| 16314, 16715, 16770, 16827, 1686E | Project the player and troop markers |
| 16946, 1872C, 1697C, 169A3 | Hit-test troops, choose a troop, add or remove its focus ring |
| 1C5CF, 16B34, 16B4B | Initialise and advance troop sequences |
| 17C63, 17C8F | Telepathy distance for troops and sites |

The maximum of the two axis distances is compared to the word at DS 1176. The wrapped longitude difference is divided by the reciprocal stored for Paul's latitude. Out-of-range sietches use ONMAP 127 or ICONES 63. The site menu checks range before contact. Direct marker selection can also show an out-of-range report.

The overview uses MAP2 region identifiers and the same wrapped rows as 1B7D2. DNVGA at 2341 dispatches to 23AD for spice density and 23E9 for occupation. A pixel that differs from its right or lower neighbour is a boundary. Discovered and prospected regions use the high nibble of their spice byte. Occupation encodes up to three groups as four repeating two-bit rows. The native site picker uses a second cache of projected points for this overlay. Tests exercise both layers, the prospectors, contact range, and all 70 sites.

## Equipment

17CBB opens the menu at 2012h, whose only command is Done. The
equipment report comes from the chief's dialogue list. Conditions
532 through 538 select phrases 294 through 300 using the three skill
history bits and the map flag. The native port falls back to that
skill mask if the introductory dialogue takes over all three requests.
179EE and 17DD9 position the portrait and two equipment panels based
on the projected marker. The panel uses the 59 by 59 crop at 22B9h.

17EFB unpacks the current troop's gear. 17F27 copies the site stock
and subtracts each local troop's assigned items. 17E3D builds the
seven clickable column ranges from sprite widths. 17E97 returns one
assigned item and 17EB8 assigns one available item, skipping duplicates.
The changes remain in the two lists until Done. 17F11 packs the new
gear and 17D68 reports the additions and removals separately.

## DOS comparison

After building map_test, run `python tools/check_map.py` with Unicorn 2.
The script loads the supplied DOS executable and unpacked DNVGA and
ONMAP data from `map_test --dos`. It compares each visible pixel of
288 notification mosaic frames with the 16-bit driver, plus 112 idle
frames with the source pattern. It also runs 16994, 16B34 and 1C30D
for the focus ring at spawn and for 16 callbacks on a shared native
background. 179FA, 17DD9, 17B1B and 17E3D supply the DOS equipment
stack pixels and the column boundaries used to check hit areas.
The test also compares all 312 by 144 terrain pixels at 45 longitude
and latitude pairs, including both polar extremes and the longitude
seam. It runs the original 1B6C3 and DNVGA without clearing scratch
between redraws. For the same 45 views, 1633B renders single trees
and pairs on synthetic vegetation strips. The test compares those
pixels separately on an empty page, including the cell beyond the
seam after rounding. The comparison supplies the clock, bypasses dirty
rectangle handling and excludes DOS input dispatch, portrait crops,
equipment text and palette setup.

The native map test checks the 15BB0 opening panel, its recruited
count and the 15C03 deadline after 1,000 ticks. These checks use
native renderings and elapsed time, without DOS pointer events.


## Settlement transitions and troop routes

The site popup is drawn on the back page. The displayed map uses DNVGA
effects 6 and 8 to draw the outline of the opening or closing panel.
The driver XORs the border with 15 and waits three ticks before erasing
it. The native renderer composes each step on a copy of the map, leaving
the site text and the troop markers intact. The DOS comparison covers
30 outlines at the central marker. Quick changes between sites can
interrupt a transition. The chief report uses separate effects 2 and 4. In each direction,
the VGA driver draws two eight-step outline passes and two eight-step
corner passes. The comparison checks all 64 visible frames against the
driver with a stationary harvester at the centre site. Presentation
timing and rapid input are outside this check.

## Troop information

Right-click a troop marker inside telepathy range to inspect its job, skill,
current status and assigned equipment. Right-click the marker again or
the summary to dismiss it. The input table at DS 1A9E routes the secondary
button to 15CE4. The range comparison at 178C6 is strict. The summary
uses the marker's upper left corner, a 106 by 100 panel, and a different
job label bank from normal dialogue. The DOS test runs 178BC with a
resident troop marker and compares 12 states per language, including
captive, moving and disrupted groups. It skips the animated outline.

The clock continues on the strategy map, globe and statistics screen.
At a phase boundary the native game rebuilds the map and restores the
focused troop and summary when still visible. This can restart a marker
or popup animation. DOS selectively redraws parts of the display at 11C18
and 15D6D.

At 17A6A a captive (task bit 20h) reports through the Harkonnen
portrait when site flag 02h is set or the fort is still occupied.
The fourth coordinate pair at DS:22C5 supplies this crop. The first
three pairs belong to FRM1 through FRM3. The inset uses the first
frame of the selected sequence, before the ordinary idle loop.
`python tools/check_reports.py build/Release/map_test.exe` runs
17A6A through 17B05 on all 67 troop numbers and six combinations of
task, site type and flags. It checks the sheet, 59×59 pixels and all
768 DAC components. The same tool compares 390 additional mouth updates
and random generator states during reports. Only speech cues advance
the inset. The full-screen body timer is inactive. Physical playback
timing remains unverified.

For a troop route, 1813E compares wrapped longitude with projected
screen position. When the signs differ and the horizontal distance is
at least 80 pixels, it moves one endpoint by 400 pixels before clipping.
DNVGA 1A07 advances before rotating the dot pattern on a sloping segment.
Horizontal and vertical lines start at the lesser coordinate instead.
The comparison checks 96 three-leg routes, including the longitude seam.

## Region overview controls

The top seven rows of the overview form a grip. The first ten columns of
the grip close the overlay. Dragging moves an outline until release and
stores the new origin in the saved world. Crossing into the HUD releases
the grip. [The map comparison](../tools/check_map.py) checks 16 pointer
events including the outline and clamping. The redraw after moving the
overlay is tested separately in C. The comparison also checks 756 legend
and location strips across seven languages using controlled marker
positions and spice values.
