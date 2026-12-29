# Entering and navigating the palace

These notes trace the supplied CD executable in the same IDA database as [the executable map](ida.md). Addresses are hexadecimal. Room numbers, sprite indices and pixel positions in the tables are decimal unless marked otherwise. The observations describe the DOS game. Check the C implementations separately for coverage.

## From the intro to the input loop

* At `10292`, the common path after the introductory sequence clears the front buffer and resets intro flags. At `102B8` it selects DX = 200Ah, BX = 0180h.
* `108F0` stores those words at DS:0004 and DS:0006. DH selects the room table, DL is a one-based room number, BL = 80h indicates an interior, and BH indexes a location record. DS:114E receives E4h + 1Ch × BH, initially 0100h.
* `12D74` looks up the location type at record offset 8. The initial value 20h selects PALACE.SAL, resource A2h. The layout at DS:BC6E has a table of little-endian offsets. `10098` converts the offsets into segment-relative pointers.
* The entry code at `10019` sets the time word DS:0002 to 2. It builds the panel, calls the save writer with CL = FFh, then enters `11860`. `1189A` selects transition 34h and a callback to `12DB1`. The scene includes the room, menu, direction pad and companions.
* `1D815` runs the event loop. It polls the pointer, updates cursor state, hit-tests controls and dispatches through the callback at item offset 12. Each item has four coordinate words, flags, a sprite number and a callback word. The ordinary hit test requires flag 80h, left < x < right and top < y ≤ bottom. Directional cursor shapes also dispatch directly to the four arrow records.

## Palace exits

`13EFE` uses the pointer at DS:[13C4h + 2 × DH]. For DH = 20h, DS:1404 holds 1225h. The five-byte record at DS:[1225h + 5 × (DL − 1)] contains the SAL scene code and four exits in the following order.

| Room | Scene code | Up | Right | Down | Left |
| ---: | ---: | ---: | ---: | ---: | ---: |
| 1 | 4Ch | 2 | 0 | −3 | 0 |
| 2 | 3Ah | 7 | 0 | 1 | −116 |
| 3 | CFh | 0 | 0 | 0 | 11 |
| 4 | 62h | 10 | 0 | 7 | 0 |
| 5 | 4Bh | 0 | 0 | 0 | 10 |
| 6 | 15h | 11 | 0 | 0 | 0 |
| 7 | 5Dh | 4 | −117 | 2 | −120 |
| 8 | 26h | 0 | −121 | 12 | 0 |
| 9 | 63h | 0 | 0 | 10 | 0 |
| 10 | 61h | 9 | 5 | 4 | 0 |
| 11 | 64h | 0 | −125 | 6 | 7 |
| 12 | 5Eh | 8 | 2 | 0 | 0 |

The initial view is room 10. `13B59` subtracts 1 from 61h. The high nibble selects resource 13h + 6 = 19h, **POR.HSQ**. The low nibble selects SAL entry 0. Other examples include scene 4Bh (BALCON.HSQ, entry 10) and scene 3Ah (EQUI.HSQ, entry 9).

At `12FFB` the normal interior path enables arrows with a nonzero signed destination of at least −5. Values below −5 are unavailable in this initial data. The high bit encodes unavailable links such as 8Ch, so treating every negative value as a world exit would incorrectly expose blocked routes.

`13F27` reads the selected direction. A positive destination runs departure and script checks before `14057` stores the new position. A negative exit at `13FD2` restores world coordinates from the current location record and applies the movement vector at DS:[1454h + 2 × (−exit)]. Entering a new location involves world data and further state changes. A minimal indoor traversal can test 10 → 4 → 7 → 2 → 1 and reverse it, leaving the exterior and story-controlled links to later implementation.

## Characters and menu

`136EE` scans sixteen 16-byte records at DS:0FD8, matching the two position words exactly. Offset 4 gives a callback, offset 14 gives the character ID and offset 15 contains flags. `130B9` appends command 120 + ID and sets that bit in DS:0012. It skips flag 40h on the first pass. The initial room contains actor 0, Duke Leto. Room 4 contains actor 1, Jessica.

`13D83` reads one slot-count byte before the first scene command. For ordinary room rendering it considers the set bits of DS:0012 XOR DS:0010 in ascending order. `13DF4` tries (actor + (DS:00C5 & 15)) modulo slot count, then the first free slot. Placeholder sprite 1 consumes slots in reverse order. `13D2F` uses PERS.HSQ and draws two consecutive sprites for the actor. Some actors have special handling.

`12EFB` constructs command and handler pairs. The opening menu uses command IDs 152, 158 and 120, which resolve in COMMAND1.HSQ to the map, mixer and Duke Leto. Command IDs are one-based. `1CF70` subtracts 1 before indexing offsets. `1D48A` starts text at x = 93, y = 160 + 8 × row, emits a space and renders small text in FAh on F3h. Disabled text uses F5h. `1D397` presents at most five rows and reserves a continuation command if needed.

`1D50F` resolves the hovered room figure, companion or parked ornithopter to a visible command row. `1D4D6` exchanges FAh and F3h when the row is active. The Windows renderer makes that exchange on the display copy so moving the pointer away restores the original row. A click selects the same target. The selected chief changes only on a click or keyboard command.

## Controls and time

| Control | Sprite | Left | Top | Right | Bottom |
| --- | ---: | ---: | ---: | ---: | ---: |
| Pad | 33 | 255 | 162 | 295 | 192 |
| Up | 29 | 269 | 162 | 279 | 172 |
| Right | 30 | 284 | 172 | 294 | 182 |
| Down | 31 | 269 | 181 | 279 | 191 |
| Left | 32 | 255 | 172 | 265 | 182 |
| Center | 36 | 269 | 173 | 280 | 181 |

The template at DS:1C76 copies to DS:1B8E. Room 1 uses pad 34 and disables the center button. `11797` draws sprite 15 at (126, 148), then sprite 16 + DS:00E8 at (150, 137). `117E6` advances the latter frame to 10 at eight timer ticks per step. `11A34` indexes DS:1E7E with the low four bits of the time word and draws clock sprites 74 and 75 if their X coordinates are nonzero. At time 2, only sprite 74 is shown at (6, 185). The day number is 1 + (((time + 3) >> 4) % 365).

## Irulan subtitles

`1CEFC` selects sheet 69h + language, sets DS:3622 to 35A8h and starts movie 19h. `1CF1B` compares the next cue word with the frame counter at DS:DBE8 before advancing playback. `1CF4B` increments the cue pointer by two. Odd events draw sprite (pointer − 35A8h) >> 2 at (0, 190). Even events clear 0B40h words at offset ED80h. A native port must clip the latter operation to the visible ten rows. The first pair of cues is 119 and 137. The table ends in FFFFh.

## Additional function names

| Address | IDA name | Evidence |
| --- | --- | --- |
| `1021C` | `run_prologue` | Branches to shared post-intro initialization if skipped. |
| `108F0` | `set_start_location` | Sets location words and location pointer before loading SAL. |
| `11797` | `draw_panel_animation` | Draws ICONES sprites 15 and 16 plus frame index. |
| `117BE` | `refresh_panel_animation` | Restores background and redraws panel sprites. |
| `117E6` | `advance_panel_animation` | Advances to frame 10 with eight ticks per frame. |
| `1181E` | `rewind_panel_animation` | Decrements the frame to zero. |
| `11860` | `enter_game_view` | Builds HUD and draws the initial scene. |
| `1189A` | `show_initial_location` | Draws first location with transition 34h. |
| `11A34` | `draw_clock_and_day` | Selects celestial sprites and writes day of year. |
| `11A9B` | `draw_clock_sprite` | Draws a clipped icon if its X is nonzero. |
| `11AD1` | `elapsed_days` | Returns (DS:2 + 3) shifted right four. |
| `12DB1` | `enter_location` | Initializes controls then renders room and panel. |
| `12EB2` | `prepare_location_panel` | Builds room menu, arrows and companion icons. |
| `12EFB` | `build_location_commands` | Copies command and callback pairs for current location. |
| `12FFB` | `configure_room_arrows` | Tests exit bytes and updates enabled arrow flags. |
| `13090` | `append_room_characters` | Scans actors twice, populates menu and presence mask. |
| `137B2` | `refresh_location_view` | Prepares and draws current scene. |
| `137B5` | `draw_location_view` | Looks up room or dispatches exterior rendering. |
| `13DF4` | `place_character_slot` | Tries rotated slot, falling back to first free slot. |
| `13EFE` | `get_room_record` | Looks up 5-byte record via table at DS:13C4. |
| `14057` | `commit_location_change` | Stores location, previous room and redraws. |
| `1407E` | `get_world_position` | Resolves indoor position via current location record. |
| `1409A` | `find_location_by_map_offset` | Searches 28-byte location records by map offset. |
| `140AE` | `get_location_entrance` | Generates packed entrance position with room 1. |
| `15E4F` | `classify_location` | Tests location type against 20, 21, 28 and 30 hex. |
| `1CC85` | `check_hnm_status` | Tests movie state at DBE7. |
| `1CC96` | `draw_hnm_frame` | Dispatches prepared frame to graphics driver. |
| `1CE6C` | `init_hnm_descriptors` | Sets playback flags and probes background movies. |
| `1CF4B` | `update_irulan_subtitle` | Alternately draws localized sprites or clears subtitle band. |
| `1D1F2` | `draw_panel_items` | Draws CX records of 14 bytes from ICONES. |
| `1D200` | `draw_panel_item` | Handles item flags and draws selected icon. |
| `1D338` | `set_command_menu` | Changes active menu and clears selection bits. |
| `1D397` | `refresh_command_menu` | Builds up to five visible command rows. |
| `1D48A` | `draw_command_row` | Draws a menu item and sets enabled bit. |
| `1D694` | `get_cursor_arrow` | Maps four directional cursor shapes to panel records. |
| `1D6B7` | `hit_test_panel` | Returns selected enabled control in DI with carry. |
| `1D717` | `init_direction_panel` | Selects template and draws six navigation controls. |
| `1D72B` | `set_direction_panel` | Copies 84 bytes into active panel. |
| `1D763` | `draw_companion_icons` | Clears two portrait slots then draws corresponding sprites. |
| `1D815` | `game_event_loop` | Polls inputs, updates cursor, dispatches callbacks. |
| `1D95B` | `reset_input_handlers` | Installs table 2572. |
| `1D95E` | `set_input_handlers` | Stores handler table at DS:2570. |

## Additional labels

Some entry points are reached by indirect calls or share code with another function. These names preserve the database's existing boundaries.

| Address | IDA name | Evidence |
| --- | --- | --- |
| `10292` | `finish_prologue` | Common route after skip or completion. |
| `12DBF` | `redraw_location` | Loads SAL, prepares panel and refreshes scene. |
| `130B9` | `append_character_command` | Adds actor command and sets room mask bit. |
| `136EE` | `for_each_room_character` | Walks sixteen records matching both location words. |
| `139EC` | `draw_location_room` | Prepares background then invokes SAL drawing. |
| `13F15` | `move_up` | Sets direction 1. |
| `13F1A` | `move_right` | Sets direction 2. |
| `13F1F` | `move_down` | Sets direction 3. |
| `13F24` | `move_left` | Sets direction 4. |
| `13F27` | `move_in_direction` | Reads room exit or applies world movement. |
| `1CCF4` | `decode_hnm_frame` | Processes sd, pl, mm markers and optional HSQ data. |
| `1CEFC` | `start_irulan_movie` | Selects language sprite sheet and movie 19h. |
| `1CF1B` | `play_irulan_subtitles` | Checks frame numbers, updates playback and handles skip. |
| `1D75A` | `draw_game_panel` | Draws base panel, day and companion indicators. |
