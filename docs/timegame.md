# Clock and simulation schedule

The original IRQ handler at 1EF6A has a PIT divisor of 1745h, programmed at
1E8A5. This gives roughly 200.3 interrupts per second. The Windows host passes
elapsed ticks to `time_tick`. Calling `time_reset` initializes a full countdown
and clears the native timer list after startup or load.

| Address | Behavior |
| --- | --- |
| 1EF6A | When signed DS CEEA is positive, suspend the timebase. Otherwise increment the 32-bit timer at CE7A. |
| 1EF84 | A nonzero pause byte at 2788 freezes game time. When the 46DB countdown becomes negative, reload 12000 from 146E, advance DS 0002 and increment the pending byte at 46DD. |
| 11B0D | The event loop handles pending updates when gameplay is active. Multiple pending periods coalesce. |
| 10FD9 | Explicit waits run each slot individually and reset the countdown. |
| 14B3B | Travel increments 472B and charges one time slot every sixteen steps. Ordinary palace moves have no explicit time charge. |
| 10F48, 10F67 | Wait for phase 12 from phases 0–11, or for phase 0 of the next day from phases 11–15. |
| 11AD1 | Display day 1 through 365, using the time word plus three, shifted right four. |
| 11AC5 | Simulation days start at phase 0. The display changes at phase 13. |
| 1395C | Low four bits index the table at 2280. Bits 4–6 select the group of four palettes. |
| 1D9D2 | The real-time callback list allows twenty entries, one call per dispatch, retaining elapsed ticks modulo the period. Callbacks may remove themselves. |

The 16-entry table at CS 1DB3 has four active phases. At phase 3 it checks
the spice demand deadline. Phase 4 checks eligibility for an attack on even
days. Phase 8 queues a reminder. Phase 15 rotates the event word and can
increase troop sizes. Daily work at 11C46 updates story-day counters, actor
room validity, production deltas, counts of map flags, troop totals and
trends. The terrain pass at 163F0 updates locations and samples 70 columns
with the original shift-register sequence, seeded with 1 at CS 65B4.

Outdoor views install a sky callback through time_sky_handler. Each
16-tick interval runs one step of 13916. The renderer interpolates the
six-bit DAC channels over 64 steps, including the separate 240–255 range.
Room 5 in a type 16 sietch uses SKY. Other outdoor views use SKYDN.

10F48 and 10F67 preview the sky two phases ahead at dawn or dusk. 1390A
drains any pending fade before advancing the clock. The DOS comparison
in tools/check_wait.py uses 1,024 cases and records each requested bank
and step. It skips display calls, so the exact pacing of the preview
during a long wait remains unverified.

The clock calls the combat module for 12017 attack selection.
The Windows message loop supplies the elapsed time. The [story tests](story.md) cover daily progression through the final assault.
The original event loop also draws a random word each iteration at 1D84B.
The native host may poll at a different frequency.

The standalone test exercises timer removal, countdown and pause behavior,
travel, waiting, reminder queuing, troop growth, daily accounting and wrap.
A separate isolated Unicorn run starting from the initial resources matched
the C map and game variables across 63 explicit steps. The comparison
stubbed UI calls, the 1331E location summary and statistics text formatting,
excluding the six display values and indicators at 115E through 116F.
