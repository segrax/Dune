# Ornithopter flight

The renderer follows the game state held by travel.c. It does not advance
the world clock or mutate the destination. Call flight_draw while travelling
and flight_close when leaving flight mode. For a named destination, 12FD7 builds the menu with
169 (Skip to Destination) and 88 (Change Destination). During exploration,
172 (Back to Starting Point) replaces Skip and stage 50 adds 170 (Towards
Nearest Place) before Change Destination. The handler at 1497A opens the
cockpit map on the current aircraft position. Cancel returns to the old
course. Confirming a new course bypasses ground departure at 1472E,
preserving the trail, aircraft inventory and travel clock. The route map starts visible in the upper right. The switch
at 19436 calls 14AAD to invert bit 7 of DS:4728. The trail records world
positions even when hidden and recentres when the map is restored.

New IDA names, in hexadecimal address order, are listed below.

| Address | Name |
| --- | --- |
| 13A95 | get_ornithopter_origin |
| 13AA9 | draw_ornithopter_parts |
| 140E6 | dismiss_temporary_companion |
| 147FB | animate_ornithopter_poses |
| 14821 | draw_ornithopter_launch_frame |
| 1488A | play_destination_approach |
| 14988 | init_flight_map |
| 149A0 | render_flight_map |
| 149EA | clear_flight_trail |
| 14A00 | record_flight_position |
| 14A1A | draw_last_flight_marker |
| 14A5A | draw_flight_trail |
| 14AAD | toggle_flight_map |
| 14AC4 | clear_flight_panel_lock |
| 14EC6 | choose_flight_clip |
| 15344 | nearest_known_site |
| 1CE4B | schedule_hnm_transition |
| 1CE53 | cache_flight_loops |

The original in-flight view at 137F4h uses a full-width movie and
an inset map. ORNYCAB.HSQ appears behind conversations at 136AEh.
ORNYPAN.HSQ belongs to the navigation panel at 143D6h. The departure
screen uses the sprite list at DS:14B4 and the 160 by 89 map at DS:149C.
1445D places ICONES sprite 76 thirteen pixels left and ten pixels above
the departure point. 14586 accepts sites within eight pixels Manhattan
distance. Other points select a heading, with north at zero. 144AB swaps
the aircraft with the underlying map every 300 ticks. The dotted bearing
guide is a keyboard option activated by pressing an arrow key.
13644 uses the panel with command 191 to show a
warning when no companion is speaking. Parked
ornithopters use the component positions at 13AA9h in location.c.

The HNM directory contains relative 32-bit frame positions. The C player
seeks to an independent frame, decompresses it via movie_next, and fills
the sky using SKY.HSQ strips and the current SKYDN.HSQ palette. The
navigation map draws MAP.HSQ at one pixel per cell using the viewport
at DS 148Ah. It stores the path in world coordinates and reprojects it
after recentring.

## Course controls

12FFB uses the empty 1D1E panel when flying towards a named location,
during battle or with the panel locked. Exploration selects the three
controls from 1D72. The side buttons call 14AD0 and 14AD7. They set
manual heading, turn by four units and reset the fractional latitude
to 128. Left and Right are Windows shortcuts. The centre calls 14F09
to resume flight updates. The actor comparison checks all 512 left and
right turns, 16 panel states and the steering hit areas. Button repeat
rates on a held pointer have not been compared.

## Timing and direction

The game uses a clock of about 200 ticks per second. The Windows host
advances the following timers from elapsed milliseconds.

| Routine | Interval | Action |
| --- | --- | --- |
| 117E6 and 1181E | 8 ticks | Raise or retract the instrument panel by one frame |
| 147CE and 14821 | 20 ticks | Advance one of 33 ORNYTK takeoff poses |
| 1CAD4 | 16 ticks | Advance one HNM frame |
| 14F2E | 768 ticks | Advance the flight by one world step |

The cockpit confirmation path waits for the destination flashes and
voice before 14745 retracts the instrument panel. The first decrement
is immediate. The last of ten steps is followed by the same 40 ms wait
as the others. Midflight redirects and worm departures skip the rewind.
The Windows smoke test checks the pose at 0, 359 and 399 ms and launch
at 400 ms. Direct world map and bearing shortcuts currently jump to the
retracted position.

The origin retains its aircraft during companion dialogue and takeoff.
The parked row excludes the launching aircraft and those assigned
to troops. At 14789 the first world step removes one from stock.
After lift-off, 14760 advances the aircraft once without testing for
arrival, sightings or danger. Subsequent moves use the 768-tick gate at
14F27 independently of HNM redraws. The first check subtracts zero
from the low word of the running IRQ clock (14769). It usually moves
on the first cruise poll, except just after startup or a clock wrap.
Each gate stores the current tick on success. A stalled poll advances
at most one frame and one world step. Windows uses five milliseconds
per tick from process startup, excluding explicit pauses. The initial MNT1
clip plays forward. At each clip boundary, 14E8E samples terrain six
and seven steps ahead. MNT2 and MNT4 connect the MNT1 and MNT3 loops.
The endpoint used for a scouting trip initially points to its origin.
During exploration the port keeps the terrain loop running until actual
arrival. This prevents a receding view of the departure site.

At 1401F the site entry code refreshes the battle state, clears the
previous losses, reveals the location and marks sites of type 32 or
above as visited. 12170 then moves any of the nine main characters
who are away from the party. The palace uses a home room table at
144D and a stage-dependent set of available rooms. Outdoor characters
return to the nearest known site. The [arrival test](../tools/check_arrival.py)
runs the original through 14057 for 24 setups per site and compares
world and session bytes and the next random value. The test stops before
follower relocation, rendering and dialogue. The discovery that advances
the story is exercised outside this fixture.

At 1488A the inset disappears. The approach joins MNT1 at frame 60 for
SIET or 22 for PALACE. The native renderer uses the displayed frame
index to schedule this cut. The CD program uses its read-ahead counter.
At 148DD ordinary forts play FORT.HNM immediately. At 148E5 villages and
the enemy palace use the same ORNYTK timer as launch, running poses 31
through 0 from the right. Worm rides, battles and skipped flights bypass
the approach. The destination command rows replace the flight commands
and input stays suspended through the approach. When no arrival speech
is pending the centrepiece rises on the destination background. The flight test checks all 39 fort frames against the CD movie
outside the sky mask and runs both descending aircraft sequences.

## Sightings and danger

The displayed flight loop at 14F2E tests arrival before calling 135FC.
Companions scan a nine by nine area of the map at 140F9. An eligible
sighting redirects the flight immediately at 1416B. The event 3 menu at
1F92h offers Go Towards This Place and What? The event 4 menu at 1F9Eh
offers Change Destination and Ignore Warning. What? is disabled when
there is no companion to repeat the warning.

The Skip loop at 14FFB advances up to 200 steps without the companion
search. A hostile tile interrupts it. The counter is restored at 15031
before the displayed warning check. During danger, 141CC sets bit 40h
in the high byte of command 169 at DS:21FD and in the active copy at
DS:1F11 if its handler is 4FFBh. Leaving danger clears the lock.

Run `python tools/check_travel.py` with Unicorn and a Release build.
The script checks 2,304 movement vectors across nine latitudes at 15206,
256 nearest-site lookups crossing the longitude seam at 15344 and 32
companion cases at 140E6 against the supplied executable. These are
routine comparisons. The movement inputs include the native latitude
reciprocal and the dismissal check stops before icon rendering.

The travel test advances a simulated clock through both directions
between the palace and Carthag-Tuek. It checks the 80 ms frame boundary,
the first two movements and the final approach. The Windows test checks
map toggling during launch, timer boundaries and skipping the trip.

## Choosing a destination

14305 opens the picker with Cancel (command 163) in the first row.
The ground picker uses flag 4 for an aircraft and 8 for a worm. Once
moving, flags 1 and 10 both pass the low-bit test for command 88.
The worm picker at 143A9 retains the scene and draws nested borders.
Its caption starts at y=34 on colour 245. The cockpit uses y=38 on 32.
The prompt uses recording 2BCh and command 87. At 14658 and 146B5
the small font advances one non-space character every 24 ticks, including the delay before the first letter.
Leaving the map restarts the prompt. The site class command already
includes the separator before the region.
145DE replaces the prompt with the site name or the desert heading.
The compass at 1CCA pans by 4098 longitude units or 12 latitude rows.
The centre eagle calls 15B05 to return to the player.

1450E ignores the current site. Selecting another location flashes its
name nine times while the narrator speaks. The port waits for both the
flashes and the recording to finish before committing the trip.
1456C computes the narrator clip ID from the region and suffix.
Carthag-Tuek uses 2D1h in the PZ bank. For a desert click, 1B5F9
converts the selected cell to world coordinates before 15133 computes
the course. Exploration by bearing uses 2BBh. The CD directory
contains 69 of the 70 site recordings. Habbanya-Harg (site 26) maps
to PZ2F2I.VOC, which is absent.

The cockpit and flight inset use the DNVGA palette at file offset 04BFh
as a starting point. ICONES contains no palette. The aircraft, palace
and compass emblem inherit registers 1 through 15 from PERS before
ORNYPAN installs its own blocks. The desert sky palette leaves slots
224 through 239 available for distant sietch markers. The
strategy map has its own brighter terrain ramp in ONMAP.

Run `python tools/check_cockpit.py` with Unicorn 2 and a Release build.
The script compares the initial Arrakeen destination picker against
16-bit execution. `flight_test --dos` supplies the unpacked CD resources,
site table and initial sky bank. 1C1B7 and 1398C install palette ranges
through DNVGA. The comparison checks all 768 VGA component bytes. It
then checks the 320 by 152 panel before HUD and text, including the
terrain at 1B6C3, visible sites at 15DCE and marker position at 14463.
1D72B supplies the separate 42 by 31 direction panel and emblem.
The test runs 14586 through the distance lookup for every one of the
14,240 map cells and compares the selected site with `flight_pick`.
Twenty additional panel comparisons cover five pans in each direction,
including both polar edges and markers clipped at the map border.
The harness supplies the sky tile placements and sheet selections.
A second panel comparison checks the worm borders against a patterned
background. In seven languages the test compares 602 seven-row caption
strips, including the first 36 timer callbacks, hover and restart. It
compares 56 complete 320×48 instrument panels and 448 pointer redraws
through 12EFB, 1D397 and 1D50F. The retracted centrepiece and both
edge markers are included. Cursor blitting, blink timing and the motion
of the panel on takeoff and landing are excluded.

The DOS comparison in check_ride.py checks 4,096 paired movie and
movement polls for aircraft and worm rides. It includes long stalls,
the initial zero movement timestamp and low-word wraparound.
The native flight_clock test compares 20 ms and frame-by-frame polls
at steps five and eight. It checks the decoded MNT2 and MNT4 images,
position, inset and palette. Reopening the map 61 ms into a frame
restarts the movie timer while preserving the next movement deadline.
Back to Starting Point (150A2) restarts the current movie, even mid-way
through MNT2. Towards Nearest Place (150C4) keeps the current frame
and timer. Both paths leave a hidden inset hidden. The selector at
14EC6 is checked across three base films, ten current film IDs and
all 256 map bytes. This verifies film choice only.

## Forward scan and worm ride

The comparison in `tools/check_ride.py` checks the site offset, sprite,
cooldown and terrain across 6,720 forward samples, including 152 sightings.
The DOS path records the landmark without drawing it. The worm foreground
uses VER.BIN and VER.HSQ over DFL2.HNM at 18 timer ticks per frame.
All 238 poses and the restart match the VGA driver on a blank page.
The navigation check compares 987 visible panels across 1,174 steps on five routes,
including hidden updates and trail wraparound. Another 3,888 samples
compare hover labels and course selection after panning. The phase of
the first global tick and real-time presentation still need DOS captures.
