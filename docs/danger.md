# Flight warnings

14182 checks ornithopter trips with mode bits 01. Exploratory flight
always samples the map. A direct flight samples it only when heading
for an occupied fort (15D36, type at least 28h with flag 08h clear).
The destination cell is handled separately on arrival.

Harkonnen territory has both terrain bits 30h set. The first dangerous
sample selects event 4 and sets the command flag at 21FDh. Each dangerous
sample subtracts 32 from byte 4726h. Leaving hostile territory clears the
counter and the flag. The eighth consecutive sample wraps the byte to zero
and sets defeat cause 2 at 46D9h.

1366F chooses a companion from 1152h using bit 7 of the clock. 196D8 uses
that actor's voice and portrait with the shared narrator event list at
index 132. The special voice offset in 1A6F1 gives 3F7h and 3F8h for
discovery, and 3F9h for danger. When Paul flies alone, the warning is
command text 191 instead.

The native tests cover safe destinations, exploration, travel by worm,
captured forts, warning phrases, companion selection, recovery and defeat.
An isolated run of the supplied DOS routine at 14182 under Unicorn
confirmed the sequence from 224 down to zero and defeat on sample eight.
Fast-forward uses the same per-step helper as normal flight. DOS 15031
rewinds the first warning sample before rechecking it during presentation.

## Walking in the desert

13F49 counts steps after leaving a site. A pending step sets bit 7 of the
journey count. The entry handler at 13723 clears the bit and displays
SUN.HSQ at counts 20, 36, 52 and 68. The holds last 256, 512, 768 and
1,024 ticks respectively. A companion's arrival line has priority.

At the fourth warning, 10E77 opens DEAD3.HNM. The first frame is visible
immediately. Five changes use transition 3Ch. 1375A advances the clock by
five phases and restores the last settlement. The destination is room 2
for a sietch, room 10 for the palace or the entrance for types above 32.
The rescue flag is available to the room reaction and clears on dialogue.

## Defeat

10D45 installs sky bank 40 and fades toward the current sky three times.
The first two flashes run 17 updates each and the last runs 32. Only the
main DAC range changes. 10D8E then sets the clock to 16C5h and starts
DEAD.HNM. The reverse movie DEAD2.HNM belongs to restoring a saved game.

DEAD and DEAD2 have 25 frames each. Their frame periods are 66 and 10
ticks respectively. The first frame appears immediately. The remaining
24 changes take 7,920 and 1,200 ms when no panel rewind delays them.

10DCA draws the localized caption over the last frame even in speech-only
mode. 10DE8 adds a 61-by-61 bordered panel at (20,3) and draws the last
two portrait sprites before the animation descriptor. At 1A6D1 the voice
number alternates between 0FFFh and 1FFFh. The high nibble selects the B
recording on alternate requests. The four commands at 20A2 are available
while this recording plays. Restart selects slot zero. 10E47 plays the
reverse movie before loading that slot or a selected log.

The recovery sequence still needs a full DOS recording to verify the
moving panel, the music switch and the elapsed time between frames.
The defeat screen comparison covers caption and portrait pixels. It
does not yet include menu colors, the movie backdrop or audio timing.
