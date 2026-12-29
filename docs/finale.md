# Story scenes, ending and credits

state_init reads scene data at CS 128F through 1391 and the credit dispatch table at CS 165A from the supplied CD executable. Only data is read. The C interpreter checks the offsets and dispatches the known operations. No x86 code runs.

| CS | Scene |
| --- | --- |
| 128F | Final confrontation at the Harkonnen palace |
| 12DB, 12F8, 134F, 1370 | Dialogue action at 1A1F7, selected by story progress |
| 12FB | Stage 88 |
| 1313 | Stage 72 with the CHANKISS sunset and closeup |
| 1321 | Stage 12 |

The 11771 entry saves the room. The 11707 dispatcher consumes even byte offsets into the 11475 table. Room records carry a count and an explicit cast in SAL order, including empty slots and repeated extras. The renderer uses these at 13D95 in place of ordinary actor placement. Dialogue comes from actor list seven. Recorded voices and mouth cues use the same player as regular encounters.

The scene commands come from the two CD tables at DS 1FBA and 1FAE.
Row one blinks every 100 ticks. During dialogue the second row replays
the current section without advancing the script. The menu regression
checks both blink states in every command bank. The native replay test
compares the samples and the instruction cursor before and after replay.

The paired portraits at 10F13 use the same animation cursors as the
palace mirror. Chani moves down 15 pixels and Paul moves right 45 pixels.
The room scene at 11498 and the landscape at 114AC share this renderer.
The 114C9 sequence fades the court over 40 steps, then raises the
landscape palette over 48 steps. Each step lasts 16 timer ticks. The
22h transition rolls in FINAL sprite 3, holds for 300 ticks and reveals
sprite 4 over 32 palette steps. The native advance command can skip
these waits. See [palette checks](../tools/check_scene_fade.py) and
[transition checks](../tools/check_transition.py).

114AC and 114C9 assemble the last images from FINAL. The sixteen callbacks starting at 115B7 and referenced by 116A1 include the original castle and sietch backdrops, character portraits, credit labels, CREDITS.HNM and a closing landscape. The transition at 116D6 takes 1,980 ms. The 600-tick wait at 116E1 includes the final tick, for 3,005 ms per poll. Stills therefore advance after 4,985 ms. The first credits movie change is due immediately after the fade, then every 35 ms. The first completed wait after the last frame advances to the next slide. The last image waits for input. The combined labels, portraits and closeup filter still need DOS comparison. The native application decides what happens after the credits.

The test steps through all eight script entries, checks room restoration, counts voiced lines and credit slides, and advances the full credits movie without audio hardware.

