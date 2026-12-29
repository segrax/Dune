# CD 3.7 save slots

As in DOS (1E54D without `WRI`), the Windows port writes the five fixed
files beside `DUNE.DAT`. The host passes the path of `DUNE.DAT` to
`slots_open`. That folder must already exist, and a link or junction in its
place is rejected. The slot API takes a numeric ID and generates the filename
internally. Calls before opening or after closing cannot write a file.
The codec uses a temporary file and replaces a slot only after a full
write and close. See [the CD save format](state.md).

| File | Source | When written |
| --- | --- | --- |
| dune37s0.sav | 10027, 10029 | New game after the prologue and initial preparation. |
| dune37s1.sav | 1B28C, 1B35A | Manual log 1. |
| dune37s2.sav | 1B28C, 1B35A | Manual log 2. |
| dune37s3.sav | 13F72–13F81 | A positive room exit from entrance room 1, before changing the site's visited bit. |
| dune37s4.sav | 13F84–13FA7 | First positive room exit at an unvisited location, after marking the site visited. |

At 1B389, CL is a zero-based row. Adding ASCII 1 wraps FFh to the
character 0 for the initial slot. The native IDs use the resulting digits.
The DOS restart command at 10E47 selects FFh. The save menu at DS 207Ah
has two log rows. The load menu at DS 208Ah has those rows followed by
the two automatic snapshots. The four command strings are 271–274.
Command 163 follows the last slot on row three or five. Existing logs
are selected on the save screen. Missing files are disabled on load.
Cancelling restores the parent commands and releases the clock pause.
Saving displays 275 or 276 for up to 300 ticks. Windows still asks
before overwriting a log. On failure the menu reads the current header
again, so its label describes the file that remains on disk.

Both movement writes precede the exit veto at 13FAE. No snapshot is
taken for an absent exit, walking outdoors or a negative world exit.
Despite the wording of command 274, the first-visit write applies to
all types. Only types below 32 increment the visited sietch count.
The native movement path follows DOS in continuing after a failed
automatic write.

1B30F checks availability by reading two bytes. A present header does
not guarantee a valid saved world. `slot_load` runs the full decoder.
1B2C4 changes only the two log labels. It locates the second decimal
field, inserts the day (one plus the 16-bit sum of ticks and three
shifted right four places, capped at 999), then copies the ten characters
for that phase from command 279. The port formats a copy in the caller's
buffer so each language keeps its own labels.

The slot test uses a fresh, uniquely numbered folder under `build`.
It checks both log labels, initial restore, entry and first-visit flag
ordering, and the timestamps on a return visit. It removes only the
five test files and the two directories it created.
