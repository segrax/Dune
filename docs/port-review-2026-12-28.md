# DOS port review, 28 December 2026

The starting tree is in `build/scratch/prestage1228`. The departure, dialogue and campaign copies were merged against that snapshot. The generated tables come from `tools/gen_tables.py` using the updated DS layout. No game data is included in this report.

## Behaviour and evidence

| DOS routine | C implementation | Change and verification |
|---|---|---|
| 140D5, 14703, 14795, 197CF | `play.c` — `start_travel`, `play_launch`, `end_launch` | Event 7 pushes 1F7E. On a worm, 147A0 erases the caption and portrait and stops speech before the film. The menu closes after the film. On the map, 1A0AA and 1479A bypass the face, voice and film. 1476F keeps 1F7E for aircraft. The worm still takes 1478F. The 150DB popup path has already left the map at 1510E. |
| 1A879, 1D2A5, 1E353 | `portrait.c` — `departure_voice`, `win32.c` — `wait_departure_voice` | `check_travel.py` runs the DOS slide and launch. Two initial 8 KiB blocks and one refill during the slide were available under modelled DMA. All 33 launch poses ran without a refill. Hardware timing remains unverified. |
| 1D815, 1D95B, 14709, 14FB0 | `play.c` — `play_routes_input`, `play_in_flight`, `flying` | Removed the global room/flight selector and its writes in play, rescue, transmission and the window driver. The input record, menu stack and low bits of 11C9 select input. The port still times 12E02 and 12E52 after DOS clears 11C9. |
| 14AC4, 14ACA | `flight.c` — `clear_flight_panel_lock`, `suspend_flight_view` | Verified the byte stores to 11CA. Defeat now uses the same suspension routine at 10DC5. |
| 14E12, 15E4F | `travel.c` — `travel_harvesters`, `classify_location` | Position, variant and sprite stores at 1960–196B. `check_travel.py` compares all 12 bytes across 16,800 cases. The 14E1F clip call still needs integration. |
| 1D323, 1D410, 1D6FE | `dispatch.c` — `show_command_menu`, `map.c` — `point_inside_panel_rectangle`, `actors.c` — `actor_command` | Refresh hover after the transition. Companion and panel hit tests use unsigned 16-bit coordinates and exclude all four edges. |
| 11B0D, 1ABCC | `dispatch.c` — `poll_game_clock`, `portrait.c` — `test_voice_active`, `timegame.c` — `time_poll_clock` | Check DC2B before 2788 and stage C8h. The strategy and room callbacks remain split. |
| 18F28, 18FD1 | `text.c` — `prepare_phrase_background` | Store phrase pointer, margins, origins, dimensions, caption bounds and handlers. `check_caption.py` compares state as well as pixels. |
| 17C5D, 17D06, 1813A, 17B58, 18782 | `map.c` — `map_equipment`, `present_march_phrase`, `troops.c` — `troop_end_contact`, `play.c` — `restore_strategy_menu_after_report` | Clear the report phrase and caption hit area at their DOS lifetime boundaries. The integrated window route exposed stale caption hits at stages 19 and 100. |
| 1342D, 17298, 16D19 | `tests/journey.inc` | When fewer than three veterans have 100 people each, bring the trained garrison freed at fort 6 to fort 33 and arm it before the assault on 36. Check that units remain available after mergers before giving later orders. |

## Scope

The review ledger remains authoritative. Five entries moved from partial to translated. The remaining 307 include the split clock callbacks, departure cache and rewind paths, and other incomplete routines. The Windows driver still contains game-specific presentation and input paths. Existing campaign helpers that select a map site directly also remain. Full DOS parity has not been established.


## Integrated verification

Visual Studio 18 2026 Release built with zero warnings. CTest passed 57 of 57, including waveout. The final check_dos target exited 0. The campaign comparison retained 2,205 actions, 4,991 scans, 90 groups and 1,749 selected lines. All 14,701 HNM pages and palettes matched. routines.py reported 1,094 starts and 1,094 manual entries. gen_tables.py --check reported up to date. The complete gates were run on the merged changes, not after every subsystem.

| Idle passes | Campaign | Window campaign | Window actions | Spoken pages |
|---:|---|---|---:|---:|
| 0 | Pass | Pass | 2,278 | 755 |
| 13 | Pass | Pass | 2,222 | 747 |
| 34 | Pass | Pass | 2,253 | 752 |
| 42 | Pass | Pass | 2,309 | 753 |
| 55 | Pass | Pass | 2,292 | 756 |
