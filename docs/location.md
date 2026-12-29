# Rendering a location

The renderer reads 70 original 28-byte records at DS 0100h. Record
offset 8 gives the site type. Function 13EFE indexes DS 13C4h by twice
that type and then indexes five-byte records by one-based room number.
The first byte selects the scene. The remaining bytes are exits handled
by actors.c. The first room is the exterior, including at the palace.

| Type, hex | Scene stream | Backdrop or indoor sheet |
| --- | --- | --- |
| 00–1F | SIET.SAL | DS0, SIET1 and the botanical room BOTA |
| 20 | PALACE.SAL | DP1 and the palace sheets |
| 21 | VILG.SAL | Regional VIL artwork with character slots |
| 28–2F | HARK.SAL | DF1 and BUNK |
| 30 | HARK.SAL | DH0 and BUNK |

The supplied village graph has one room. It does not lead to a second
indoor scene. The graph also determines which shared sietch rooms appear
at each site. The room count comes from the next physical table address.

The IDA database uses these names. Addresses are hexadecimal.

| Address | Name |
| --- | --- |
| 137B5 | draw_location_view |
| 137EB | draw_exterior_scene |
| 1380C | select_exterior_backdrop |
| 1388D | update_outdoor_lighting |
| 138B4 | tile_sky_strips |
| 1398C | apply_sky_palette |
| 139B9 | set_sky_fade_target |
| 139E6 | stop_pool_ripple |
| 139EC | draw_location_room |
| 13A7C | update_pool_callback |
| 1C0B6 | animate_pool_ripple |
| 19123 | resolve_actor_appearance |
| 1127C | check_gurn_story_pose |

1395C selects the daylight bank using the low byte of the clock and
DS 2280h. Tile sheets are found through the resource table at DS 31FFh.
13BE9 uses signed colour slopes and calls DNVGA offset 38E9h for each
span. The two edge chains use the integer error accumulator at 13E80.
Each sloped edge emits the previous X immediately before stepping down.
Horizontal edges emit one X at the lesser endpoint. Vertical edges
include both endpoints. The two chains are paired in order starting
at the first Y, and the final Y is excluded from the fill. The dither
register advances across rows, even when the command reverses the span.

[The polygon check](../tools/check_room.py) renders each command over
a known fill byte and compares the entire 320 by 152 page against
13BE9 and DNVGA. All 38 palace, 55 sietch and two Harkonnen polygons
match. VILG.SAL has no polygon commands. The prior interpolation
differed on 24 palace and 53 sietch commands.

Actors use the original rotated slot assignment and paired PERS sprites. Passing actor -1 hides them
for a conversation, while -2 uses the current actor records.

At 13D3C the game stores the original figure anchor in DS 47F8 before
applying costume or story offsets. The picker at 19285 tests all 23 slots
in ascending order using a 32 by 80 rectangle beginning one pixel below
and to the right of each anchor. The cockpit rectangle at 192AB begins
13 pixels right and 8 pixels below the first aircraft's origin and spans
78 by 60 pixels. The native view also accepts clicks on visible wing and
fuselage pixels of the parked ORNY sprites. Character slots take priority.
The room clears both sets of targets before drawing the next view.

When conversation starts, 13AF9 saves the speaker's slot position and
redraws the location without the cast or aircraft. DNVGA 3A46 and DN386
3A52 enlarge an 80 by 38 region from that position to fill the 320 by 152
playfield. The top left corner is limited to (240, 113). The view stays
in place through the speaker's command panel. Clicking the playfield
there performs Stop Talking and restores the room.

## Full room comparison

[The location probe](../tools/check_location.py) starts at 137B5 with
decompressed sheets resident, a known page fill and a cleared DAC. DOS
looks up the room, clears its viewport, selects the background, executes
the SAL commands and installs the pool timer where applicable. The input
includes the native roster and parked aircraft count. The check stops
outdoor processing after the backdrop, before harvesting and machinery.

For each of 201 site and room pairs across the 70 sites, the comparison
covers four states. These use the initial roster, a conversation
background with no actors, rotated slots at stage 24 with extra aircraft,
and three chiefs. Each of the 804 comparisons checks the 320 by 152
playfield, all 256 palette entries, 23 anchors and the chief slot.
The test also checks the DOS timer table. The original SAL resources and
graphs are the supplied CD revision. Other game states, live transitions
and the HUD need separate coverage.

Three details affect the comparison.

* DNVGA draws the first pixel of horizontal and vertical lines. A
  diagonal takes one step before plotting. Twelve palace lines exposed
  this distinction.
* SAL sprites use a linear page address. A figure at X 292 in room two
  at site 26 extends into the first column of subsequent rows. The
  native renderer bounds the linear write to the 64,000-byte page.
* At 13D7F the game switches from PERS back to the room sheet. In
  SIET1 this restores palette entries 225 through 232 even when the
  figure is the final command. Omitting the switch affected 27 renders
  in the initial three-state comparison.

## Sietch pool

13A7C registers 1C0B6 with period 12 in room four of a site below
type 20h. The driver at 276C restores the previous ring from the back
page, then draws a new one around (176,91). The horizontal radius grows
by eight per invocation. The upper half uses half the vertical distance.
Only blocks with the high bit set across all sixteen pixels can change.
When the next radius is 24, the callback requests sound effect four.

[The ripple comparison](../tools/check_ripple.py) checks all 64,000
bytes after each of 70 calls on a real pool page and two patterned
pages. It captures the DOS sound request before device playback. It
checks the native timer delay and removal on room exit. The Windows
loop presents changes during normal room play. The two DOS menu guards
and actual speaker output are outside the comparison.

## Walking and commands

The exterior trace enters 137B5 with current type FFh and runs through
1380C, 14E12 and 14D06. The fixture supplies the map, latitude table
and the decompressed resource selected by the DOS routine at 1C2F2.
It mutes the device call at 1AB15. Eight positions per site cover the
approach, a lateral offset and the vegetation override. The 560 cases
compare the 320×152 playfield, all 256 DAC entries, machine visibility
and both harvester counts. They include 70 running machines with a
16-tick callback and 140 idle machines. Subsequent animation frames
are checked separately by check_harvester.py.

The command trace calls 12EFB for 512 states. It compares command IDs,
order and disabled flags before the cast is appended. In particular
the ride action remains visible before stage 79 and Take an Orni stays
on the list when no aircraft is available. A room with transmissions
shows both lists and disables the empty one. The DOS write at 1248h
sets the variant of palace room eight to 38 when read, 39 with unread
messages and 40 during an interruption. The trace checks that byte.
Action addresses and actor pagination are excluded.
