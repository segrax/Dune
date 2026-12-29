# Dune CD for Windows

**[Download dune.zip for Windows (64-bit)](../../releases/download/windows-latest/dune.zip)**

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

The port can add a few conveniences that the DOS game does not have. They
are off by default, and with them off the game plays exactly as the DOS
original. Press **F2** in the game to turn them all on or off; the window
title ends in `[enhanced]` while they are on, and turning them off puts the
map back to 1x. F2's choice is saved as `enhancements=1` or `0` in
`dune.cfg` and applies to later runs. `--enhanced` on the command line turns
them on for that run only and does not change `dune.cfg`; only F2 does. The
tests always run without them, and there F2 does nothing.

| Enhancement | Effect |
| --- | --- |
| Map zoom | On the strategy map, the mouse wheel zooms around the pointer: up zooms in to 1.5x, 2x, 3x and 4x, down zooms out past 1x to 0.75x, 0.5x, 0.35x, 0.25x and finally the whole planet at once. The map's border and the head at the bottom stay fixed at their usual size; the planet inside is drawn whole, with the game's own picture where it has one, the sites, the vegetation and the visible troops and Fremen at every site, and the inset (spice density, legend), the popups and the instructions shown at their usual size on top, kept inside the border. Below 1x, click anywhere on the planet outside the game's own map to move the map there (as the scroll arrows do), keeping the zoom. Drag with the right button (past a few pixels) or the middle button to pan: zoomed in this moves the view, at 1x and below it moves the map itself as the scroll does, following the pointer. A right click that does not drag acts as normal. The cursor-block arrow keys pan the same way and repeat smoothly while held; the keypad arrows and Ctrl+arrows still move the pointer as in DOS. The arrows do not scroll while the spice inset is open. The panel below the map keeps its size, and clicks land on the map spot under the pointer. Clicking a troop marker keeps the zoom: its report (and the equipment panel beside it) appears at its usual size on top, and clicking another marker or an empty spot works as in DOS; at 1x and below, panning the map closes the report, as the DOS arrows do. Talking to a troop, the globe or leaving the map shows the usual 1x screen, and the zoom and view come back when you return to the map. The ornithopter's (and the worm's) destination map zooms the same way, with its own zoom and view: the wheel zooms from the whole planet to 4x, right or middle drags and the cursor-block arrows pan, and clicks land on the spot under the pointer, while the cockpit, the head and the labels stay at their usual size; the site markers and the blinking ornithopter keep their usual size too. The route map of a send (the prospector's, or a chief's dispatch inset) zooms the same way over the body of the inset, with its own zoom and view, while the map behind stays as zoomed as it was and the report, the inset's frame and legend and the march prompt stay at their usual size: the wheel zooms from the whole planet to 4x, right or middle drags and the cursor-block arrows move the inset's centre, the sites, the detail map's outline, the chief's target and the route are drawn at the zoom, and clicks land on the site under the pointer. Zoomed in, the site a click would pick is ringed. Troop markers away from the game's own map animate with the same frames and timing as those on it (each starts from its own frame rather than a random one), route lines are not drawn on the strategy map, and off the planet's band the zoomed route map is black |
| Troop groups | On the strategy map, at any zoom, hold the left button on an empty spot of the map (not on a troop) and drag past a few pixels: a box follows the pointer, and on the release the troops of yours whose markers lie inside it become a group, each ringed while the group lasts. With a group, a left click on a site sends every troop of it there, one after another, exactly as sending each from its report would: the same chief's consent, march, travel time and arrival. A troop that may not go (one out of reach, a prisoner, in a fight or a job its chief will not leave) stays where it is, and the window title tells how many were sent and how many stayed. The prospectors' route becomes that one site. A left click that does not drag acts as normal, on its release; clicking a troop still opens its report. Esc, a right click that does not drag, leaving the map or F2 clears the group. The dispatch inset does not take groups |

## Controls

The keys follow the DOS game. Press **F1** in the game for this list.

| Input | Action |
| --- | --- |
| Left click, Space or Enter | Act at the pointer: choose a command, talk, advance speech, pick a site |
| Right click or Esc | Back out of a panel or conversation. Esc in a room leaves the game |
| 1 to 5 | Choose a command in the lower panel |
| Arrow keys | Move between rooms, or point on a map |
| D | Talk or advance dialogue |
| V | Replay the current spoken line |
| M | Open the map, or toggle the route map during a flight |
| G | Globe and results |
| E | Explore from an ornithopter |
| B | Open the Book |
| W / Shift+W | Wait one phase, or wait until evening or morning |
| P | Pause. Press any key to resume |
| S | Toggle music |
| F5 / F9 | Save or load |
| F2 | Turn the enhancements on or off (port addition, not in DOS) |
| F11 / Alt+Enter | Fullscreen |
| T / I | Show the title, or replay the opening |
| Page Up / Page Down | Browse the scenes |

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
| `src` | The game and the Windows host |
| `tests` | Tests, run with CTest |
| `tools` | DOS comparison checks, probes and the audit checker |
| `docs` | Reconstruction notes and the routine audit |
| `third_party` | Nuked OPL3 |
| `build` | Build output |
