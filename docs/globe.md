# Globe and results

The screen is built from FRESK, ONMAP and ICONES in the supplied DUNE.DAT. The planetary surface is the same mutable MAP as in the detailed view. GLOBDATA supplies a projection table for the 320 by 200 VGA page. Each of 55 rows gives the complemented column count followed by angle indices. At offset 0xCDA the 64 column tables give doubled latitudes and longitude deltas, each with 100 slots. TABLAT supplies the width and starting position of each world ring.

| DOS address | Role |
| --- | --- |
| 1B827, 1B84A, 1B87E | Background and side panels |
| 1B8A7, 1B8C6 | Load GLOBDATA and enter globe view |
| 1B8F3, 1B915, 1B930, 1B941 | Results transitions, timers and commands |
| 1B977, 1B98B, 1B9AE | Display and redraw with player flag |
| 1B9E0, 1B9F6, 1BA15, 1BA2D, 1BA75 | Meridian table and tilt folding |
| 1BA9E, 1BAF2, 1BC0C | Recenter, project the player and display ICONES 54 |
| 1BC4E, 1BC64, 1BC81, 1BC99, 1BD25 | Mouse bounds, map transitions and coordinate lookup |
| 1BDBB, 1BDFA, 1BE1D, 1BE57 | Results layout, day, charisma and bar display |
| 1BED7, 1BF26, 1BFA7 | Bar heights, numbers and ordinal suffixes |
| DNVGA file 1BB6, 1D4C, 1DC9 | Render symmetric scanlines and switch control colours |

The caller supplies longitude in turns of 65536 and signed latitude from -98 to 98. The original advances by one of 398 equatorial cells per completed redraw. The direction buttons change the longitude by 32 cells or the tilt by eight. The opening tilt adjustment in 1BA75 belongs to the caller. The two view functions share a projection and maintain the last frame for mouse input. Globe clicks use the original asymmetric horizontal origin. A click opens the detailed map at the projected longitude and latitude, including empty desert. The centre button takes the shorter route to the player in steps of at most 32 equatorial cells and 24 latitude units. The Windows timer presents one step per update.

[The globe comparison](../tools/check_globe_pick.py) runs 161,664 clicks through the original hit test, including 88,056 valid coordinates. It compares indexed rows 0 through 133 for 312 initial, timed and manual views and 131 frames returning to the player. This comparison excludes the HUD, cursor and DAC.

[The zoom comparison](../tools/check_globe_zoom.py) exercises the eight expanding outlines at nine positions. The 710 indexed frames use one pass of the DOS pixel effect per simulated 5 ms tick. Original pass frequency depends on CPU speed.

Commands 194 and 195 supply the day and charisma in the selected language.
The two-byte day suffix comes from DS 251A. The results table uses the
small font, including glyphs 1 through 3 for the trends. Opening results
recalculates population, territory and the running daily spice gain.
Every 12 ticks, each bar moves one step toward its byte target. Its visible
height stops at 30. At a phase boundary, the game retains the current
heights and repeats the last step for bars already at their targets.

[The DOS comparison](../tools/check_results.py) tests seven dates in each
language and updates charisma, production and stock while results remain
open. It checks 98 complete indexed pages and saved world records, then
40 timer callbacks per page. Each frame includes all 256 VGA colours. It uses the initial campaign map and troop
population and invokes callbacks directly. Cursor interactions, live
callback scheduling and real display timing remain unverified.
The globe comparison checks seven opening and seven closing panel
frames. Opening restores the backdrop between frames. Closing draws
over the previous frame. Native presentation uses 15 ms per step.
The projection test walks every latitude, checks the longitude seam,
validates projection bounds and tests the initial player site and results
toggle.
