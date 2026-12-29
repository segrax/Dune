# Digital effects

The driver entry play_sound_effect at 1AB15 checks whether effects are enabled and reuses the last loaded file. At 1ABE9 it loads resource AEh plus a one-based number. The filenames in DS 376D have a ten-byte stride. Some are HSQ-compressed VOC files and the others are bare VOC. 1AC14 stops digital audio and 1AC30 calls the next digital driver entry.

| Resource | DOS call sites | Use |
| --- | --- | --- |
| SN1 | 12638 | Spice shipment |
| SN2 | 1B031 | Turn Book page |
| SN3 | 10B1E | Attack animation |
| SN4 | 1C0D1 | Panel transition when CX is 24 |
| SN5 | 14D45 | Outdoor animation for approach frames selected by DS 4733 |
| SN6 | 147F6 | Ornithopter departure |
| SN7 | 14904 | Ornithopter arrival |
| SN8 | 1071F, 14924 | Worm sequence |
| SN9 | 1277B | Transmission disconnect |
| SNA | 12557, 128BD | Transmission connection |

effects.c reads the supplied audio and resamples each block using its VOC time constant. The output is unsigned mono PCM at 22050 Hz. SN7 contains Creative 4-bit ADPCM. The native decoder starts each block at its reference sample and adapts the step as it unpacks the high and low nibbles. Its output has not been compared against physical Sound Blaster hardware.

The decoder expands timed silence and retains each repeat section.
SN6 includes two adjacent loops. Pose 13 (1483C) breaks the first
and pose 26 (14813) breaks the second. Departure stops digital playback
at 1478C. On landing SN7 releases at pose 13 on the way down.
The shipment releases SN1 after the craft record at 161E (12653).
The silent Windows device test checks both SN6 releases and SN1's tail.
The [DOS control probe](../tools/check_music.py) runs the animation
loops with graphics, waits and device I/O replaced to record release
positions. The host test checks the launch crossings on either side
of both deadlines.

Speech and effects use one digital output with shared gain and pan.
A line replaces an effect. A new effect or an effect stop request is
ignored while a line is queued. Mixer changes apply when the next
buffer is submitted. The music output operates independently.

SN8 retains a 13,958-sample loop followed by a 94,980-sample tail. Its
VOC count of ten repeats permits eleven passes. At 14937 the game checks
the VER.HNM frame counter and calls 1AC30 on frame 11. The Windows
handler uses waveOutBreakLoop when the frame counter reaches or crosses
11. The device can finish the current pass and continue into the tail.
Leaving the boarding film stops the effect at 147CA. The Windows audio
test checks these commands with a simulated device.

SN1, SN3, SN5 and SNA have indefinite repeats. Each loop ends at an exclusive sample index. A caller can release the loop and continue to the tail, which matters for the shipment sound. The native test checks every file, loop bounds, silence, ADPCM and repeated loads. The output device and the selection of individual events are separate from the decoder.

## Harvesters on foot

14E12 finds the site under the player and 14DED inspects its troop list.
The high byte of the walking coordinate measures distance from the site.
14D06 requires both coordinates to line up with the last site and enough
harvesters to cover that distance. A single parked harvester appears
even when no troop is working. 14D3F starts SN5 and the 16-tick timer
only within the range covered by troops mining with harvesters. The
animation draws sequence 1 from MOIS.HSQ once, then restores that
rectangle beneath each of the 36 frames in sequence 0.
