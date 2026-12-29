# Dune CD for Windows

**[Download dune.zip for Windows (64-bit)](../../releases/download/windows-latest/dune.zip)**

![Paul talking to Duke Leto in the palace](screenshots/palace.png)

| | |
| --- | --- |
| ![The strategy map with Fremen troops and sietches](screenshots/map.png) | ![An ornithopter taking off from a sietch](screenshots/takeoff.png) |
| ![Choosing a destination from the cockpit](screenshots/cockpit.png) | ![The whole planet on the zoomed-out map, an optional enhancement](screenshots/planet.png) |

A native Windows port of Cryo Interactive's *Dune* (Virgin Games, 1992),
written in C17 from the DOS CD release, version 3.7.

The C code is reconstructed from the DOS program `DNCDPRG.EXE`, routine by
routine, and keeps the original's structure, data layouts and behaviour.
Five-digit hexadecimal addresses such as `1D338` in comments are linear
addresses in the IDA database of the original program, where the code segment
starts at `10000`, so every function can be checked against the disassembly.
The port does not run the DOS program and does not need IDA.

## What you need

The ZIP holds `dune.exe` and the Nuked OPL3 licence. The original program's
code tables are built into `dune.exe`, so the only game file you need is
`DUNE.DAT` from your own copy of the Dune CD:

| File | Size | SHA-256 |
| --- | --- | --- |
| `DUNE.DAT` | 397,794,384 bytes | `60060efa7fb0bd49447dcc7327549a554808aa0e9f11ccbc4866a30895960623` |

## Set up the game

`dune.exe` is a drop-in replacement for the DOS program.

1. Extract `dune.zip` into the folder that holds `DUNE.DAT`, such as an
   installed DOS game folder or a folder you copied `DUNE.DAT` into.
2. Double-click `dune.exe` to play.

```text
dune.exe
DUNE.DAT
DUNE37S0.SAV    saved games, written by the game
dune.cfg        sound and language settings, written by the game
...
```

The game looks for `DUNE.DAT` beside `dune.exe`, then in the current folder.
Like the DOS game, it writes its saved games `DUNE37S0.SAV` to `DUNE37S4.SAV`
beside `DUNE.DAT`, in the DOS save format.

The DOS game forgets its settings when it exits. The port keeps the
options panel's volumes, balance, language and speech mode, and the music
choice, in `dune.cfg` beside `DUNE.DAT`, writing it each time the panel
closes. A DOS language switch such as `FRA` on the command line takes
precedence. Delete the file to return to the defaults.

## Options

Without options the game plays as the original, starting with the Virgin logo.

| Option | Effect |
| --- | --- |
| `--title` | Start at the title screen |
| `--palace` | Start in the palace, skipping the opening |
| `--midi` | Play the Roland MT-32 tracks through the Windows MIDI mapper in place of the Sound Blaster Pro music |
| `--enhanced` or `/enhanced` | Turn on the optional enhancements (below) for this run |

Only one option can be given at a time.

The default music is the Sound Blaster Pro (ADP220) driver selected by the
CD's `D.BAT`, played through an OPL3 emulator.

## Enhancements (optional)

A few conveniences the DOS game does not have. They are off by default, and
with them off the game plays exactly as the original. **F2** turns them on
or off (saved in `dune.cfg`); `--enhanced` turns them on for one run. The
window title ends in `[enhanced]` while they are on.

| Enhancement | What it does |
| --- | --- |
| Map zoom | The mouse wheel zooms the strategy map from the whole planet to 4x. Right or middle drag, or the cursor-block arrow keys, pan it. The frame, panels and popups stay at their usual size. The ornithopter's destination map and a troop's route map zoom the same way, each keeping its own zoom |
| Troop groups | On the strategy map, drag a box with the left button to select your troops, then click a site to send them all there. Esc or a right click clears the group |

## Controls

The keys are the DOS game's. Press **F1** in the game for a short list.

| Input | Action |
| --- | --- |
| Mouse | Point. The left button acts: choose a command, talk, pick a site |
| Right button | As in DOS: on the strategy map it shows a troop's summary |
| Space or Enter | The left button at the pointer, held while the key is held |
| Keypad or arrow keys | Move the pointer to the next control or site. Home, End, Page Up and Page Down move it diagonally |
| Ctrl with the keypad or arrows | Move the pointer freely |
| P | Pause. Any key but Esc resumes |
| Esc | Skip the rest of the introduction |
| Any key | Skip a film, a part of the introduction or a timed wait |
| Ctrl+V | Add the game's films to the Book, once per run (a hidden DOS key) |
| Joystick | Moves the pointer as the keypad does; a button clicks |
| F1 | List the controls |
| F2 | Turn the enhancements on or off (port addition, not in DOS) |
| Wheel, drags, arrow keys, Esc | With enhancements on, zoom, pan and group troops on the maps (see above) |
| F11 or Alt+Enter | Fullscreen |

The window opens centred, with the picture's 4:3 shape, as large as fits
in half the screen each way. Drag its borders to resize. The picture keeps
its aspect ratio. Alt+Enter (or F11) switches to borderless fullscreen and
back; the picture is letterboxed with black bars.

## Build from source

Install Visual Studio 2022 or later with **Desktop development with C++**.
From the repository root, run `.\build.cmd`. It configures CMake, builds
`build/Release/dune.exe` and uses Windows `tar.exe` to create
`build/dune.zip` with the executable and the Nuked OPL3 licence. The build
does not need any game files.

To build and package with CMake instead, run

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release --parallel
.\package.cmd
```

To play a build, copy `build/Release/dune.exe` beside `DUNE.DAT`, or run it
from the folder that holds `DUNE.DAT`.

## Tests

The tests read the original files in `data/`, so they only run locally. Put
`DUNE.DAT` and the CD's `DNCDPRG.EXE` there. `data_image` compares the
generated tables byte for byte with `DNCDPRG.EXE`. `check_dos` also emulates
it to compare against the DOS code, and checks that the generated tables are
up to date.

```powershell
.\test.cmd             # build, run CTest and package
.\test.cmd --compare   # the same, then check_dos
```

The same with CMake:

```powershell
ctest --test-dir build -C Release --output-on-failure
cmake --build build --config Release --target check_dos
```

- The `campaign` test starts a fresh game, takes the 21 forts, assembles
  the council, wins the final assault and plays all 16 credit slides.
- The `window_campaign` test plays [the same route](tests/journey.inc)
  through Windows keyboard and mouse input in a hidden window.
- Both use seed 42. Normal play seeds the game from the clock.
- `check_dos` needs Python and Unicorn. It runs selected routines of the
  original executable and drivers under emulation and compares them with
  the port.

Each push to `main` builds and packages `dune.zip` on GitHub Actions and
publishes it as the `windows-latest` release.

## Reconstruction notes

- [docs/review.tsv](docs/review.tsv) records, for each of the 1,094 IDA
  function starts, the C routine that ports it and whether it matches DOS
  exactly, is translated, is partial or is a platform service.
  `python tools/routines.py` checks it.
- [Fidelity audit](docs/fidelity.md): the comparisons with CD 3.7 and their
  limits.
- [Executable map](docs/ida.md), [IDA symbol index](docs/symbols.tsv) and
  [original input loop](docs/gameplay.md): the IDA work. The symbol names
  are inferred; the original source and its names are unknown.
- [src/world.h](src/world.h): the saved world, startup tables, session and
  timers as packed records at their original offsets.

| System | Code and notes |
| --- | --- |
| Loading and saving | archive.c, init.c, [state.c](docs/state.md), [slots](docs/slots.md) |
| Places and characters | room.c, sprite.c, [location](docs/location.md), [actors](docs/actors.md), [mirror](docs/mirror.md) |
| Story and speech | [dialogue](docs/dialogue.md), [text](docs/text.md), [story](docs/story.md), portrait.c, events.c, [finale](docs/finale.md) |
| Travel | travel.c, [flight](docs/flight.md), [map](docs/map.md), [globe](docs/globe.md) |
| Strategy | [time](docs/timegame.md), [orders](docs/troops.md), [economy](docs/economy.md), [combat](docs/combat.md), [messages](docs/messages.md), [ecology](docs/ecology.md), [trade](docs/trade.md), [final assault](docs/assault.md) |
| Menus and input | dispatch.c, hud.c, play.c, input_win.c |
| Presentation | [intro](docs/intro.md), [battle](docs/battle.md), hnm.c, [music](docs/music.md), [effects](docs/effects.md), [Windows](docs/windows.md) |

The Windows layer uses GDI for the picture and waveOut for speech, effects
and music. Keep backups of saved games: the port writes the DOS save format,
but not every original save state has been checked.

## Thanks

- **Cryo Interactive** and **Virgin Games**, for the game.
- **Nuke.YKT**, for the [Nuked OPL3](third_party/nuked-opl3) emulator,
  distributed under the [LGPL 2.1 or later](third_party/nuked-opl3/LICENSE).

## Layout

| Folder | Contents |
| --- | --- |
| `data` | Your copy of `DUNE.DAT` and `DNCDPRG.EXE` for the tests (not included) |
| `screenshots` | The pictures in this README |
| `src` | The game and the Windows host |
| `tests` | Tests, run with CTest |
| `tools` | DOS comparison checks, probes, the audit checker and the screenshot script |
| `docs` | Reconstruction notes and the routine audit |
| `third_party` | Nuked OPL3 |
| `build` | Build output |
