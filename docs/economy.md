# Location variables and spice production

The CD executable passes DS offsets to these routines. The first site is
0100h, with a stride of 28 bytes for each of 70 records. Troops start at
08AAh, with a stride of 27 bytes for each of 67 records.

## Location summary

`economy_location` implements 1331E. The site pointer goes to 11CEh. The
summary at 004Dh includes the type, name bytes, flags, spice density and
equipment. A second equipment list at 46FEh subtracts items assigned to
troops. The remaining nonzero counts form a bit mask at 0053h.

1342D weights combat experience, morale and troop size by equipment.
133D9 compares the two strengths and encodes their ratio at 009Ch. The
stationary list starts at byte 9 of the site. En route troops are found in
a separate pass over the troop array. 15274 builds five nearest-location
records at 00CAh through 00E7h. The distance is the larger of the absolute
latitude difference and the high byte of the wrapped longitude difference.
15133 converts coordinate deltas to a bearing and 15323 rounds it to one
of eight compass octants.

## Troop reports

131F6 exports the selected troop and its location. At 132C7 the game
subtracts the starting tick from the current tick. From 32 ticks onward,
command 115 displays the elapsed whole days in a three-character field.
DOS edits the command bank. The native formatter fills the field during
expansion, including references inside other phrases.

1329D calculates the production mean with ties rounded down. Reporting
a mining assignment also runs 1708A, which stores the new yield and
updates the trend bits when the yield changes. Other assignments clear
the trend bits and preserve the previous mean.

## Work schedule

16C15 tests assignment eligibility using the table at CS 6BF5h.
16CBA advances work using the different table at CS 6C26h.
Confusing the two would credit production immediately upon giving an order.

| Address | C implementation |
| --- | --- |
| 16B96 | Check spice reserves, prospecting status and blocked flags. |
| 16EFD | Adjust morale for the current task, location and story. |
| 16FE5 | Apply yield, experience, depletion and the stockpile carry. |
| 1708A | Multiply effective skill by troop size. Divide by four without a harvester. Multiply the high byte by one plus the upper nibble of density in place and shift right seven. |
| 170CC | Track elapsed prospecting time, completion and the order status. |
| 1714C | Check harvester risks during the phase that matches the troop ID. |

DS 00A0h is the stockpile. The remainder after division by ten stays at
46E1h. Depletion uses the region scale at site byte 17 and remainder at
byte 19. The per-troop yield and cumulative work counters occupy words
12 and 14 measured in bytes from the beginning of the troop.

The C test exercises prospecting, mining, equipment and depletion. A separate
Unicorn comparison matched the first 1261h bytes of DS after 1331E at all
70 initial locations and after 64 synthetic mining and prospecting scenarios
through 16C15 and 16C6F. These checks cover ordinary stationary work. Full
combat, troop movement and special story callbacks are outside that coverage.

[The economy comparison](../tools/check_economy.py) also runs 512 daily
updates through 16E20, checking world records and every terrain byte, and
512 mixed rosters through 16C6F. These exercise the special dispatch for
marching and imprisoned troops and the pause for a selected troop.
Marker redraws are outside the comparison.
