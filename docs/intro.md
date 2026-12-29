# Intro and prologue

The CD executable has two distinct sequences. Uninterrupted playback of the
intro goes back to the publisher logo at 105A1. Entering a new game starts
the 3324-frame CREDITS.HNM at 10309, then the separately skippable narrated prologue at 1021C. A key or click during credits advances to the prologue. Escape skips the whole opening. The DOS prologue ends
with DX=200A, BX=0180, the palace starting location. The Windows caller
handles both destinations. The opening flag stays set until the palace
is entered. At that point 102B4 adds the first ornithopter and the game
writes its restart slot. Restoring a save via F9 bypasses that setup.

## Montage

The interpreter at 10599 reads six little-endian words per row beginning at
CS:0337. Startup loads the table into [IntroScript](../src/intro.h) once.
The sizes of both the complete table and the six-word IntroShot record
are checked at compile time. The gallery plays the early rows, including the subtitle cues of
IRULAN.HNM. At frame 86 of TITLE.HNM the native player takes over using the
38 remaining rows at CS:03AF through 056B. The MZ header occupies 200h bytes.
The fields are the preparation cue, drawing procedure, presentation cue,
transition, callback and a duration fallback. 1DE0C compares a song position
against the cue. The native clock starts at 16 and advances six driver steps per cue unit. The Sound Blaster Pro periods are 1033/256 ticks for Cryo and 1117/256 for the title. MIDI uses 1067/256 for both. The two Cryo clips share one music track through PRESENT. Title animation begins at cue 144.

The initial callback resumes TITLE at cue 268. The first poll consumes
frame 87 immediately because the previous frame deadline has passed.
With music disabled the initial title fade takes 7,680 ms, followed by
a 400-tick wait, 4,200 ms to frame 86 and a second 400-tick wait.
During the montage, 1DDF0 uses the voice end marker when available,
otherwise the duration field in the script. After the remaining 51 title frames
the SUNRS skyline changes palette under callback 10826. The two sunrise and
sunset runs use the six RGB blocks in sprite slots 8 through 13. MTG1, MTG2,
MTG3, PLANT and VER play from DUNE.DAT. Room compositions use the same
location code as gameplay. 10798 selects the seven cast voice clips numbered
190h. The effects are attack (3), stop (255 in the native interface) and
worm (8). The montage has no extra caption calls for those voices.
10727 checks the worm frame counter and releases the sound loop at
frame 11. The test includes a delayed poll from frame 10 to frame 12.

The VER.HNM check feeds the supplied blocks to 1CAA0 and 1CCF4 in
memory. It calls 1CC96 to draw the decoded frame and 14B16 to copy
the 152-line viewport to row 24. Frames 2 through 53 match the native
montage after the fade. The surrounding bars are initialized with the
native black index. This checks indexed pixels and placement. Disk
refill, the DAC, frame 1 during the fade and the last handoff are
outside this comparison.

Transition 10h is the 4 by 4 dissolve at DNVGA:2DC3 with the pixel order at
driver CS:2FD7 and three 200 Hz ticks per step. Transition 30h is a copy.
Transition 36h brightens bands of 32 VGA entries, 38h darkens bands
of 64, and 3Ah fades out and back in with bands of 85. The timer
path takes 512, 128 and 132 passes respectively. The [driver comparison](../tools/check_transition.py)
checks the indexed page and DAC after each write using synthetic pages,
including both vertical offsets for 10h. Physical retrace timing is
outside this test. The attack uses
the [shared battle animation](battle.md). Its private random streams start
at the current game seeds. The 15 ms callback, including the sky flashes,
has a separate comparison against the DOS executable.
Portrait placement uses the shared portrait renderer. The timer approximates
the original MIDI synchronization and omits DOS resource loading stalls.

## Prologue

102C1 dispatches eight slides through CS:020C. Each has a phrase in bank 0
(118h through 11Fh), an indoor PZ voice clip (001 through 008) and a wait of
4000 ticks following a 396-tick fade. The planet is projected by the globe renderer without the
strategy controls. The final XPLAIN9 image holds for 200 plus 1200 ticks.
The caption renderer uses the large DNCHAR glyphs and DS:2275 placement.
The [prologue comparison](../tools/check_prologue.py) runs 4,000 DOS globe
callbacks and checks the initial disc and every publication at 110-tick
intervals. It also checks all 64 lighting steps after the initial final
slide, plus the 60 sunrise and 40 sunset steps and their initial states.
Only palette entries used by the visible pixels are checked for the
globe and final slide. The skyline check covers VGA entries 128–207.

For slide three, 1094A calls 138B4 to draw four strips of SKY over the
SKYDN lighting, then draws INTDS sprite 0 at (0,60). At startup the sky
bank is 9. Running 1094A with the CD DNVGA driver produces FNV-1a hashes
`99b6688b` for the 320 by 152 indices and `83c5ba21` for the RGB triplets
in six-bit VGA units. The intro test checks both and checks the transparent
dune crests for black gaps.
Run `python tools/check_dos.py build/Release/dos_probe.exe` to compare
every displayed index and colour directly to 1094A using the supplied
executable, DNVGA and three scene resources.

The intro test checks all 38 montage rows, nine prologue slides, fifteen
voice buffers, three sound commands and a complete timed run after the
title freeze. The Windows audio test holds each queued recording until
the game stops it, including at the automatic slide change. This checks
when buffers are released without requiring a particular audio device.

## Resident movie comparison

Run python tools/check_hnm.py --scenes build/Release/scenes_test.exe after
a Release build. The probe reads descriptors 1 through 36 from the CD
executable. Some descriptors reuse the same file. Each block passes
through the original 1CAA0, 1CCF4 and 1CC96 code in Unicorn. The comparison
starts from a patterned page and palette, checks all 64,000 indices and
768 DAC components, and retains the previous image for delta frames.
Timed presentation, audio decoding, file refill and flight overlays are
outside that comparison. Use --ids 25 for Irulan alone.

For descriptor 25 and above, 1CCE3 calls driver offset 0133. The sample
at column x and row y lands at the frame origin plus (2x,2y). Gaps retain
their previous colour. Irulan starts at row 5. DS:35A8 contains 30 pairs
of caption deadlines and a terminator. The caption sheet follows the
text language at resource 105 plus the zero-based language index.
