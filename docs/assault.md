# Final assault

The late-game fixture in `tests/assault.c` prepares five military groups
using atomics from the three northern forts. Each has a size byte of 200.
The test places Jessica, Gurney, Stilgar and Chani at the entrance of the
first fort and Hawat with Paul at the palace. It captures the final fort
through the ordinary victory callback. After that, the test uses movement,
conversation, scene playback and the simulation clock. It supplies the
affirmative reply for Stilgar's question.

| Assault phase at DS 00C2h | Trigger |
| --- | --- |
| 1 | 1749D finds at most one remaining occupied fortress. The Harkonnen palace itself counts. |
| 2 | Ask Hawat to follow. Phrase 188 in list 5 executes dialogue action 14. |
| 3 | Dismiss Hawat at a site with region and place word at most 0105h. Phrase 191 refuses other sites. Phrase 192 advances the plan. |
| 4 | Gather actors 1, 2, 4, 5 and 7 in one room. Condition 281 tests mask 00B6h. Gurney phrase 361 starts scene 12DBh, where Hawat phrase 198 increments the counter. |
| 5 | 19F48 calls 11243 while preparing Hawat's display. The next speaking turn can perform this check during the council itself. |
| 6 | Answer yes to Stilgar phrase 431. Phrase 433 runs action 9, dispatching up to seven groups at 12D2C. |
| 7 or higher | 173A9 clears the palace defenders and hostile territory. 11B5E suppresses later troop updates. |

11258 visits sites 3, 4 and 5. 11269 accepts job 4 and equipment bit 04h,
then adds each qualifying troop's size byte. Hawat needs a total of 1000.
There is no per-site minimum.

The counter can pass seven. An isolated Unicorn run of the supplied DOS
code at 12D2C and 16C6F used the test's prepared army. Troop 2 lowered the
shield. Troop 5 arrived afterwards in the same loop and re-engaged the
troops. Troop 6 reached 173A9 again, leaving phase eight. The emulation
skipped graphics, notifications and the daily morale callback. The native
test checks the actual effects on the palace garrison and the terrain.

Flight to site 2 and the north exit from its entrance reach room 3002h.
14072 branches to 116FC, selecting stage 200 and the scene at 128Fh. The
test plays the scene through all sixteen credit slides.
