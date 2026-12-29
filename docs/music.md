# Music playback

The supplied D.BAT selects ADP220. The default Windows player reads the HSQ music resources and DNADP tables from DUNE.DAT. The C driver sends the original register writes to [Nuked OPL3](https://github.com/nukeykt/Nuked-OPL3) 1.8 in OPL2 compatibility mode. The [source and LGPL licence](../third_party/nuked-opl3) are included. The music queue uses a separate waveOut device from speech and effects.

## Sound Blaster Pro

Each 200 Hz tick corresponds to 240 stereo frames at 48 kHz. The queue holds up to six 15 ms buffers. Speech, normal music and music during speech have independent gain and pan values. DNSBP:006A and DNADP:020B convert these controls to the same packed register format. The high nibble is the left level and the low nibble is the right level.

DNADP:025B selects a rotating bit pattern. At 0397 the high bit triggers a step at 082D. Each side moves independently by one level on the first tick and then every second tick for speech, every fourth tick during a scene fade or every eighth tick on restore. The normal CD level EE therefore reaches zero at tick 53 of a scene fade. Starting a pending cue waits until speech ends.

The native mixer converts these four-bit values linearly to PCM amplitude. That conversion approximates the analogue hardware. The comparison below checks the register values, independently of Windows output latency or the characteristics of a particular sound card.

DNADP file offsets include 02B2 for startup, 0313 for stream setup, 0373 for the timer, 03D3 for events, 0453 for repeats, 04AA for instrument selection, 05A8 and 0640 for expression and velocity, 06EF for pitch, 07E1 for delays, 081B for release, 08AB for patch programming and 09A2 for hardware output. Add 100h for runtime CS offsets. The adlib test checks aggregate register and timing traces for all ten supplied tracks. The fm test checks synthesised output and scene changes.

The mixer uses the command tables at DS 201A, 206A and 20B6. Game Relative follows the scene. CD-Style opens the standard order and shuffle choices. Both modes use the same audio hardware.

Launch with `--midi` to use the supplied Roland MT-32 resources. This is also the fallback if the FM output device cannot open. Instruments on a General MIDI device can differ from the MT-32.

## Executable entry points

| Address | Role |
| --- | --- |
| 1A650 | Set initial music gain |
| 1AA96, 1AD5E | Choose scene cue |
| 1ACBF, 1ACE6 | Shuffle and advance playlist |
| 1AD95, 1ADBE, 1ADED | Play, fade and restore volume |
| 1AE62, 1AEB7, 1AEC6 | Load, stop and check enabled state |
| 1E85C, 1EFBA | Set 200 Hz interrupt rate and call driver |

The Windows default is game-relative playback. CD-style playback uses the ordered list from 37FA. Once the driver is idle, the first poll outside speech and the opening
starts a 200-tick wait. Later speech inhibits playback while the low
word of the IRQ clock keeps advancing. The player checks the elapsed
time again when speech finishes. The timebase is simulated at 5 ms per
tick. The [DOS comparison](../tools/check_music.py) covers wraparound
and the zero-timestamp sentinel. A missing music endpoint disables
the first three rows of the options panel. Muting leaves them usable. Shuffle uses eighteen swaps. Between index draws 1ACD2 adds the low clock word XOR the remaining swap count to DS:D828. The native test checks the order from running 1ACBF with the timer held at 9377 and seed 42. The comparison also runs 128 consecutive shuffles with different timer samples. Actual timer samples can differ across runs. Context selection follows 1AA96 and the table at DS 375C. A high bit on the selected cue requests an early fade. Other cues finish before the requested change.

## Unpacked DNMID offsets

| Offset | Role |
| --- | --- |
| 0150, 01AE | Load the song and start up to nine streams |
| 020F, 026F | Accumulate timer fractions and advance the sequence |
| 02C7 | Save and restore stream positions and delays at repeat points |
| 0332, 035D, 039B | Scale volume, handle end and read variable delays |
| 00EE, 03D7 | Select the fade pattern and step the MIDI master gain |
| 042F, 0492, 04A6 | Release channels, output two- or three-byte messages |

The player reads offsets relative to byte two of the unpacked resource. Header words at bytes 44 through 50 hold repeat boundaries, repeat count and the timer interval in 8.8 fixed point. Each supplied resource uses a single interleaved stream. Music and speech run independently. The callback is synchronous and runs on the same thread as music_tick. Call music_stop before releasing the output device or closing the archive.

DNMID uses the same rotating fade pattern as DNADP. Each step changes the master gain by up to three units and resends channel volume from the stored unscaled levels. The default level 230 fades to zero on tick 305. MIDI pan events pass through unchanged.

The test consumes all ten original streams without an audio device. It checks message bounds, completion, playlist continuity, shuffle ordering, scene changes, title and logo cues, and cancellation. Listening tests with a physical MT-32 are still outstanding.

## Reproducing the driver comparison

With Python 3 and Unicorn 2 installed, run `python tools/check_mixer.py build/Release/mixer_test.exe` from the project root. The test streams the unpacked drivers and synthetic control values. The checker executes both original gain routines for all 61,696 valid combinations of level and pan. It then compares 3,840 timer updates per driver across twelve fade duration values, including every threshold. All comparisons matched. This isolates the control path by keeping sequence events idle and bypassing MIDI hardware writes.


## Scene entry points

1AC6E, 1AC90, 1AC97 and 1AEAF select game-relative, shuffled, sequential and disabled playback. 1061C and 1CF42 call 1AD57 to select track 6 for the Virgin logo and title. 1064D selects track 10 for the Cryo logo. 116A1 calls 1AD50 to select track 3 for the credits. These IDs refer to the supplied resource table. The gameplay playlist excludes the logo cue.
