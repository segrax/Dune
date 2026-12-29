# Windows integration

## Starting the game

The x64 executable looks for the two CD files relative to its own directory,
then in the current working directory. Running from build/Release therefore
works from Explorer. No emulated CPU, IDA connection, Python runtime or DOS
installation is needed for play. Use the supplied CD 3.7 build. The offsets
and script tables in this port are specific to that version.

The original 320 by 200 indexed image is the shared page. The software
cursor is composed into the converted RGB buffer at paint time so it cannot
overwrite a sprite or become part of a saved image. A GDI stretch blit
presents the page with letterboxing. Hit testing maps back through the same
viewport, windowed or fullscreen, always at 4:3.

## Simulation

The game logic lives in dune_core. The Windows host dispatches menu IDs,
cursor hits and keys to play.c. The HUD handles hit testing and highlights
in game coordinates. Saved records and script operands retain 16-bit offsets
where required by the CD format. World, Interface, Session and Runtime
hold the saved world, mutable interface state, session state and host timers;
the fixed program tables are `const` in tables.h. Resource
buffers and callbacks use host pointers. The archive reader obtains the
original speech, music, effects, text, scenes and art from the CD data.

The host samples the monotonic Windows clock every 15 ms and accumulates
5 ms simulation ticks. The W shortcut consumes exactly the remaining ticks
to the next phase. Waiting in Options goes to morning or evening. Neither
shortcut edits the story stage. A directed attack resolves the simulation
once and then plays the palette sequence. Skipping that sequence cannot
apply casualties a second time.

[The save file adapter](../src/save_files.c) owns directory checks and
file replacement. It creates a sibling temporary file exclusively and
replaces the slot only after a successful write and close. The Windows
implementation requests write-through on replacement. The slot tests
cover an occupied temporary path and a blocked save directory.

The mirror and globe open the original slot menus. F5 and F9 use system
file dialogs for additional saves. The DOS codec omits the random seeds.
Loading a save can therefore give a different battle or harvest on replay.

## Verification

* The campaign test uses the shared action list in tests/journey.inc.
  It validates available choices, companionship, movement, equipment,
  dispatch, combat and the story counters against the original resources.
* The window_campaign test registers the Windows class, creates an actual
  hidden window and presses Escape at the Virgin logo to reach the palace. It
  uses WM_KEYDOWN, including numbered rows which run the mouse hit test,
  and clicks the inventory columns through the scaled client area.
  It checks the assault counter and stage 200 before entering the ending,
  counts the 16 credits, and checks that the title returns with fresh state.
  It supplies elapsed time for the wait outdoors, scripted scenes and
  directed attacks. It uses the W shortcut for individual phases.
* The short window test separately resizes the client area and clicks a
  compass direction, tests both map states during flight, and injects
  stage 200 for a short ending regression check.
* Both hidden-window tests use seed 42, disable audio device output and
  leave player saves alone. The intro, decoder, text, music, effects,
  mixer and save tests exercise those systems separately.

The full route demonstrates one successful campaign. It does not cover
every possible order, conversation branch or timing of the world clock.
The machine used for the Release check accepted 22,050 Hz mono and stereo
and 11,025 Hz stereo unsigned 8-bit PCM via WAVE_FORMAT_QUERY. The Windows
MIDI mapper opened successfully. Sound quality and timing have not been
checked by ear.

## Speech playback

At 1D617 the talk command becomes 144 during a recording. At 1D61D
the game replaces it with 159 and awaits input. V is a Windows shortcut
to replay the same recording without moving the dialogue cursor.

The host keeps a waveOut device open for consecutive lines, releases
each completed buffer and reopens the device on sample rate changes.
The waveout test submits silent buffers to the real device, interrupts
two of them, changes sample rates and checks completion after each
restart. It also checks the priority of speech over sound effects and
the loop releases during takeoff and shipment. It skips on hosts without
a playback device. The window_audio test keeps a simulated recording
queued while cycling through the seven languages and three caption
settings. It also checks that all three music rows are disabled if
there is no music device. The Windows
campaign test also checks that each dialogue page supplies decoded PCM
with speech enabled. Neither test evaluates how a line sounds.
