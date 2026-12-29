# Clock, input and flight follow-up, 28 December 2026

This batch follows [the event loop review](event-loop-review.md). Three agents worked on separate copies of the same snapshot for the clock, launch and landing. I changed event dispatch and input, combined the changes and compiled the Release game.

## Changes by DOS routine

| DOS code | C implementation | Change |
|---|---|---|
| 1D815, 1D893, 12B5A, 12E55 | `dispatch.c` dispatch_event_input, `play.c` enter_clock_location, `finale.c` finish_location_entry, `world.h` Runtime | Clicks and room entry update the same DC5A timestamp that gates messages. Window messages on routed screens no longer reset the timer before the event pass. |
| 1DC20, 1DC6A, 1D694 | `dispatch.c` update_cursor, `hud.c` hud_cursor_shape and get_cursor_arrow, `win32.c` paint | Save the selected mask at 2582, compare it and DC42/DC44 with the preceding sample, and request a repaint on change or reveal. Rendering and arrow hit detection share the sampled shape. |
| 1DD63, 1DE54 | `play.c` check_skip_input and consume_escape_key, `input_win.c` input_stick_press, `win32.c` wait_tick | Consume Escape and record CEE9, preserve other make codes for the next branch, check mouse and joystick presses before advancing the random word and callbacks. |
| 10F48, 10F67, 10F95, 10FC5, 11B23 | `timegame.c` wait_until and run_pending_time_update, `play.c` redraw_after_wait and enter_clock_location, `transition.c` spiral | Separate ordinary battle refresh from liberation. Use 10FA7 for the room redraw. Transition 2Ah follows the DNVGA 2EEA order with 65 erasures, a palette switch, then 65 writes. |
| 14795, 147FB, 14821 | `play.c` animate_ornithopter_poses, `location.c` location_launch, `room.c` aircraft_frame | Process all elapsed launch poses at 20 ticks each. Release takeoff audio at poses 13 and 26, use the 46FF equipment count, restore the background and advance the sky fade per pose. |
| 14A00, 14A1A, 14F0C, 1488A | `travel.c` advance, `flight.c` record_flight_position, draw_last_flight_marker, flight_approach and land_aircraft | Draw the previous marker and record movement before arrival checks. Hide the inset for the approach, close the film on skip or non-aircraft arrival, and restore the bare landing background for each descending pose. |

## Verification boundary

Release target `dune` compiled and linked with zero warnings. The routine index lists 1,094 starts and 1,094 manual entries. No tests, DOS comparisons or campaign sweeps were run for this batch. Previous results apply only to the earlier code.

The [ledger](review.tsv) now lists 333 matched, 411 translated, 297 partial and 53 platform routines. Five previously partial entries became translated (10F95, 10FC5, 1DC20, 1DC6A, 1DE54). Four previously matched entries moved to translated because their implementations changed (10F48, 10F67, 14A00, 14A1A).

The window still presents transitions asynchronously and may combine several poses in one paint. Live palette and audio synchronization, disk read-ahead, device input, campaign timing and the new map trail need verification. A render without movement no longer adds a trail point.
