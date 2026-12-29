# Pass 33 verification

The [previous run](pass32-tests.md) had 16 CTest failures and all ten campaign runs failed. The starting snapshot for these changes is in `build/scratch/prestagePass33`. Logs for the merged build are under `build/scratch/gates33/verify*`.

| Gate | Result |
| --- | --- |
| MSVC Release build | Passed, zero warnings |
| CTest, four workers | 57 passed, including waveout, zero skipped |
| check_dos | Passed, exit 0, including 14,701 movie pages and palettes across 36 descriptors |
| routines.py | 1,094 function starts, 1,094 manual entries |
| gen_tables.py --check | Up to date |
| Additional caption comparison | 7,191 balloon pages and 105 obituaries passed |

## Campaign sweep

Each process started in the project root with DUNE_IDLE_PASSES set before launch. Both campaigns use [the shared route](../tests/journey.inc). All ten exited with code zero.

| Idle passes | Direct | Window | Window actions | Spoken pages | Sightings |
| ---: | --- | --- | ---: | ---: | ---: |
| 0 | Pass | Pass | 2,383 | 746 | 7 |
| 13 | Pass | Pass | 2,285 | 735 | 7 |
| 34 | Pass | Pass | 2,276 | 753 | 7 |
| 42 | Pass | Pass | 2,268 | 725 | 7 |
| 55 | Pass | Pass | 2,219 | 716 | 7 |

## Runtime changes and DOS evidence

Addresses below refer to the supplied DOS CD executable unless a driver is named. The [review inventory](review.tsv) records the routine mapping.

| File and function | Evidence and change |
| --- | --- |
| timegame.c time_sky_handler, play.c enable_outdoor_sky | 138B0 draws the palette when the delay is zero. Installing a timer handler no longer triggers a second draw. |
| events.c event_defeat, check_worm_movie_status | 10D8E handles a map defeat only with a map present. Startup also has FB=FF. At 14937 the driver requests one SN8 release on entry to the cue. |
| dispatch.c commit_dialogue_reply, play.c play_answer, continue_dialogue_line, start_travel | 12496 commits once before 1949F. Restore the base phrase after 194E8 supplies the section to 1A03F. Clear the departure lock after the deferred 1978E farewell at 140DD. |
| play.c play_speak, finish_transmission, win32.c wait_voice | 194C0 closes through 12997. An explicit disconnect enters 12993 with event 6. Restore Hawat's commands at 135A6 after his reaction. At 1AB5F protect the dialogue voice while allowing a new narrator cue. |
| play.c play_globe, globe.c label, slots.c insert_slot_date_and_time | 1B8C6 keeps the source screen for 1B401. Read raw label data at 1BF61 and fixed-width time records at 1B2CD to retain leading spaces. |
| intro.c update, portrait.c restore_caption_strip, text.c paragraph, text_subtitles, append_book_text | 105CE skips negative transitions. Preserve layout dimensions from 18F28, position the subtitle strip at 1903D and restore its clipped pixels at 1908C. Skip empty book text. |
| play.c enter_current_location, show_game_view, ripple.c ripple_start | 13A7C starts the pool after the 117E6 panel rise. Reset the empty timer list so panel time does not advance the pool. |
| map.c draw_map_vegetation, spawn_sprite_sequence, map_instructions, overview_hover, flight.c record_flight_position | Keep the 1633B vegetation clip local to the view. 1C5CF allows a zero first sprite. Preserve label spacing and expire instructions at 15C03 even with a stationary pointer. Record missing inset trail samples at 14A00. |
| troops.c troop_move, combat.c combat_flash, battle.c battle_tick, timegame.c refresh_battle | 1848F removes the current prospector stop. Separate 11BEC and 17317 simulation from detached 10ACD and 10B45 playback. Reuse the twenty 17373 draws without advancing the game random stream a second time. |

## What changed in verification

- tests/window_campaign.c acknowledges Hawat's 12993 reactions and queued reports through normal input. In tests/journey.inc the force waits at site 14 for one phase when troop 55 lacks a laser and the raid schedule permits it (11F64). If it lacks a knife too, the player reads the lead chief's report. Paul stays away from the battle under 12FFB and 174B6.
- src/dialogue.c, tools/campaign_probe.c, tests/trade.c and tools/check_campaign.py trace the 19F9E scan start and selection separately and compare unfinished pages at 1A042. The updated route totals cover 2,112 actions, 1,505,856 condition results, 4,980 scans across 86 groups and 1,742 selections. There were 1,735 completed lines and 34 pending pages including seven interrupted lines. The interrupted lines must preserve history and cursor state.
- tests/transmission.c checks reminders through the 12814 voice wait and clearing at 12851. tests/events.c observes the first tick outside the movie and measures the 80-tick rise separately.
- tests/window_audio.c samples synchronous zoom frames via a test-only tick hook in win32.c. It checks that the image changes and remains visible for 312 or 318 ticks at 1C868. tools/check_panel.py also checks modes 1 and 2 against 11803. Nonzero modes retain frame 10. Subtitle mode retracts the panel.
- The win32.c book smoke test checks completion after synchronous waits at 1AEE1 and 1AEFA. Window checks account for 80 ticks at 1BC90 and 74 driver waits at DNVGA 2A68. The map input closes the inset at 15CD0 before selecting a site.

## Coverage limits

The shared route stops at stage 104. A continuous campaign through the ending, other idle timings and complete frame-by-frame DOS equivalence remain unverified. The DOS probes compare selected routines against native snapshots. See [fidelity notes](fidelity.md) for remaining hardware and capture gaps.
