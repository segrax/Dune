# Portrait animation

## Frame selection

191EC reads the rectangle from the last table entry in each portrait
sheet. A sequence contains zero-terminated lists of part numbers and ends
with FF. A part is a sequence of triples giving sprite number and location.
19BEE expands those triples in order. Drawing the eyes before an opaque
face part is what hides the middle of the eye strip.

19908 schedules the callback every 16 ticks of the 200 Hz clock. 1994F
uses the masked random stream to select an expression. Forced poses
instead start at frame 32 under 1996C. The [troop number](actors.md)
selects both the Fremen face and the four mouth parts. Paul uses his age
and desert exposure. 199DA runs a strip to its terminator and uses four
frames per spoken word to determine whether to start another long strip.

19A7B selects short eight-frame sections. On most calls the high byte of
the random result holds the current frame. 19F1C forces the first short
section during speech. Type 5 VOC cues select the mouth every 882 PCM
samples. FREQ.HSQ contains 28,224 samples at 22,050 Hz. The calibration
at 1A87E divides its 256 timer ticks by 32, giving eight ticks or 40 ms
per cue. The native renderer processes intervening cues after delayed
paint events. 19C2D compares the lists of sprite parts in both directions
and 19C79 clips the body update above the animated mouth. Caption and
map overlays are preserved during frame changes.

1A7C2 follows type 5 cues to their FF marker even when the PCM block
ends sooner. The native player pads a short recording with unsigned
8-bit silence and preserves the PCM tail of the final recording.
For action 13, 1A789 starts a place name from bank PO at the first
line's marker. This replaces any overlapping tail and resets the
mouth shape cache. PO001I has 61,932 samples but only 70 cues, so
the next recording starts at sample 61,740.

## Dialogue actions 4, 5 and 10

1A25B searches the sorted 10-byte records at DS:1984. The native table
is `gestures`. The selected row is held as an index in
`session.action_detail`. DOS held a pointer to the command inside that
row at DS:47E4. The action word retains its DOS encoding.

19AB4 begins the raise sequence at a short-strip boundary. The low byte
changes from 01 to 81 while the 20 gesture frames play. At 80 the
localized command is visible, and 19CA6 clips subsequent motion at row
76 to preserve the panel. 19B49 lowers it using the next sequence at
12 ticks per frame. The Windows loop waits for the sequence to finish
before asking for another dialogue line.

The supplied dialogue inventory reaches nine distinct action 10 phrases,
all for Duncan and the Emperor. Their labels use the COMMAND table.
At 1A258 actions 4 and 5 also fall through to 1A25B after selecting the
reply menu. These account for the other 19 records. Command 56 displays
the total debt, command 57 the current price. 19B09 substitutes digit
sprites in the first five sheet slots. Leading zeros are blank. Each of
the six merchants has a separate pair of gesture strips. A raised panel
stays up during the reply menu and lowers after the player answers.

## Verification

Run `python tools/check_dos.py build/Release/dos_probe.exe` from the
source root with Python 3 and Unicorn 2. The executable digest is checked
before execution. For Leto, Jessica, troop 4 and Paul, the script calls
19908, advances 199DA manually and uses 19BEE and the DOS VGA blitter
to render each list. All 384 silent frames matched every indexed pixel
and masked random state. Timer registration, dirty rectangles and screen
presentation are bypassed. These checks cover the single-speaker path.

The text test exercises all troop variants, consecutive voice clips,
caption preservation, timing and label placement of the nine action 10
phrases, the twelve shipment choices and changes of price and debt.
The Windows audio test injects a Duncan offer and checks that the first
reply survives a second click during the closing gesture.
The [speech comparison](../tools/check_speech.py) checks 121 frames per
face at 40 ms intervals for six merchants and all 49 distinct Fremen
appearances. It also checks 161 frames of troop 4 chaining PO001I to
PO2D1O, and 281 frames of Chani speaking PH00CO. In the latter case
the mouth still changes after the PCM ends. Eight extra runs vary the offset
before replay. All 7,161 indexed frames and masked random states matched.
The comparison calls 19985 directly on 65 poses. It checks the frame
boundary, pixels and random state after completing the current group
of eight frames without advancing the voice. The text test also covers the first
cue of each of two captive recordings.

The comparison supplies VOC cue blocks at the stream boundary and
invokes the DOS timers manually. Panel lettering, DMA playback, Windows
audio scheduling and live presentation remain outside this comparison.

## Portrait zoom

The local actor panel at 11AE7 checks for a closeup every 6,000 ticks.
1C85B resets the deadline even on a skipped zoom. 1C868 skips an active
voice or an appearance without a centre. Otherwise the low random bit
selects one of two strips at DS:2789 and 278E. A negative strip entry
holds the previous image for 300 ticks. Chani's montage uses a separate
strip at 2792 lasting 1,680 ms before the recording and mouth cues start.

The driver uses different rounding on rows and columns. Scale 3 preserves
the bottom two lines from scale 4. The native renderer reconstructs those
lines even when Windows skips past the earlier frame. check_zoom.py
compares a patterned source against the original driver. The Windows
audio test also checks the actor menu at the 30-second threshold with
speech active and silent.
