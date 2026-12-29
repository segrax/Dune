# Event loop, clock and flight review, 28 December 2026

This pass started with the 307 partial routines recorded in [the preceding review](port-review-2026-12-28.md). Three agents worked in separate copies on clock callbacks, departure and terrain. I worked on the event loop, merged each copy against the same snapshot, and integrated the launch input changes.

## What changed

| Files and functions | DOS evidence and player-visible effect |
|---|---|
| `src/dispatch.c` · `game_event_loop`, `sample_event_input`, `aim_pointer`. `src/input_win.c` · `navigate`. `src/cursor.c` · `cursor_step` | At 1D820–1D851 the loop handles Ctrl+V, checks defeat, blinks portraits, polls the clock, runs callbacks, presents defeat, updates the random word and advances flight before sampling input. At 1D854 a pending keyboard glide takes 1D962 in place of a mouse poll. Movement clears the low button byte at 1D9CA. Both paths read changes at 1DB4C. The press, drag and repeat paths hide the cursor at 1D8A8, 1D8CE, 1D8EF and 1D8F4. |
| `src/dispatch.c` · `poll_game_clock`. `src/timegame.c` · `run_pending_time_update`, `refresh_battle`. `src/hud.c` · `hud_refresh_clock` | 11B0D checks voice, blocking and stage before 12B2A. A notification can start speech without repeating that check before 11B23. The clock redraw at 11B40 precedes sky updates. Map or globe refresh at 11B82 precedes location reporting. 11BEC remaps military defeat to 6 and stops the animation when battle ends. 11B90 checks defeat before changing the display. |
| `src/play.c` · `play_launch`, `end_launch`, `play_skip_flight`. `src/flight.c` · `flight_preload`. `src/location.c` · `location_launch` | 1479A bypasses films from the map. 147CE calls 1CE53 for descriptor-controlled caching. 147D3 consumes the signed animation flag set at 14564. Only the negative path repeats the panel rewind at 147DB and draws the backdrop at 147E9. The first travel step at 14760, command installation at 14776 and update enable at 14779 now follow takeoff. A click during lift cannot force Skip. |
| `src/play.c` · `update_flight_view`, `play_flight_tick`, `approach_frame`. `src/win32.c` · `timer_pass`, `run_event_loop`. `src/travel.c` · `advance` | 14F0C checks 4727 and the panel lock. 14F24 updates film before the 14F2E travel deadline, using the low word of CE7A. 14FBB retains the aircraft bit before 14FCB disables updates. 12DDA suppresses aircraft animation in battle, 12DFB tests that bit and 148D5 clears it. The window keeps mouse state current during blocking animations. |
| `src/travel.c` · `travel_harvesters`, `sample_terrain`. `src/flight.c` · `flight_next_clip`, `flight_approach` | 14E1F schedules the raw exterior tile before filtering sites. The 14E8E forecast and 148A8 approach feed 14EC6, including the base reset at 14EE9. Current and queued clips use DC00 and DC02. |

## Evidence and limits

The [routine ledger](review.tsv) records 337 matched, 402 translated, 302 partial and 53 platform routines. The five changes from partial are 11A0F, 14E12 and 14EC6 to matched, and 11B0D and 11BEC to translated. The 1CE53 platform classification is unchanged. Its note now describes the cache.

The clock comparison covers 1,008 full panels and 16 inset clipping cases. The terrain checks cover 12,800 film selections, 6,720 forecasts and 16,800 exterior samples. The cursor test runs the input branch alongside the interpolation routine for 8,192 samples. The window tests exercise the takeoff click at pose 13, both sound releases, and movement on either side of the 768-tick deadline. These checks cover individual paths. They do not establish a complete DOS trace of 1D815.

* **1D815 and 14F0C** remain partial. Some screens use window-specific input and presentation paths. A scene change can return to the window before the next sample.
* **11B23** remains partial. The room refresh lacks transition 2A at 10FA7. Headless and fast-forward paths omit some display work.
* **14795 and 1488A** remain partial. A late window update can combine poses. Film playback uses resident clips and does not simulate DOS disk read-ahead or the 1CE6C memory-size adjustments.

## Fort 6 and the campaign route

At 34 idle passes in the window run, the force left site 46 at game time 643, reached site 14 at 675 and uncovered fort 6 at 676. The scout left four troops exposed to the phase-4 raid at 11F64. Withdrawing the third fighter triggered 184D8 and 174B6, making the remaining chief unavailable. Keeping all four at 14 instead led to their capture by time 680.

In `tests/journey.inc`, the route uses the expected travel time and the two-day raid cycle to decide whether to send just the scout through 14. When the discovery would coincide with the raid check, the remaining troops stay at 46 until fort 6 is visible, then march there directly. If a raid is already in progress, the route waits before withdrawing. These are normal map orders and room waits. The route does not branch on the test setting. The estimate assumes a roughly 32-phase march with the current force. Other timings remain unverified.

Full gates were run on the integrated tree, with focused tests during development.

## Integrated verification

Visual Studio 18 2026 Release built with zero warnings. All 57 CTest cases passed, including waveout. The routine index has 1,094 starts and 1,094 manual entries. The generated tables are up to date.

The check_dos target exited 0, including matches for all 14,701 HNM pages and palettes across 36 descriptors. The DOS campaign comparison used the rebuilt probe and retained its original expectations. It matched 1,572,165 condition results over 2,205 actions, 4,991 scans across 90 groups, and 1,749 selected lines and history updates.

| Idle passes | Campaign | Window campaign | Window actions | Spoken pages | Sightings |
|---:|---|---|---:|---:|---:|
| 0 | Pass | Pass | 2,288 | 762 | 7 |
| 13 | Pass | Pass | 2,220 | 731 | 7 |
| 34 | Pass | Pass | 2,299 | 759 | 7 |
| 42 | Pass | Pass | 2,237 | 734 | 7 |
| 55 | Pass | Pass | 2,221 | 732 | 7 |
