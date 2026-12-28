# Dune CD for Windows

**[Download dune.exe for Windows (64-bit)](../../releases/download/windows-latest/dune.exe)**

A native Windows port of Cryo Interactive's *Dune* (Virgin Games, 1992),
written in C17 from the DOS CD release, version 3.7.

The C code is reconstructed from the DOS program `DNCDPRG.EXE`, routine by
routine, and keeps the original's structure, data layouts and behaviour.
Five-digit hexadecimal addresses such as `1D338` in comments are linear
addresses in the IDA database of the original program, where the code segment
starts at `10000`, so every function can be checked against the disassembly.
The port does not run the DOS program and does not need IDA.

## What you need

**The game files.** No game files are included. You need two files from your
own copy of the Dune CD. The game itself needs only `DUNE.DAT`;
`DNCDPRG.EXE` is used by the tools and tests:

| File | Size | SHA-256 |
| --- | --- | --- |
| `DUNE.DAT` | 397,794,384 bytes | `60060efa7fb0bd49447dcc7327549a554808aa0e9f11ccbc4866a30895960623` |
| `DNCDPRG.EXE` | 78,700 bytes | `5f30aeb84d67cf2e053a83c09c2890f010f2e25ee877ebec58ea15c5b30cfff9` |

`DUNE.DAT` holds the pictures, movies, speech, music and text. The startup
tables and scene scripts that the original keeps inside `DNCDPRG.EXE` are
compiled into the port as typed C initialisers (`src/tables.c`, `src/startup.c`,
`src/dos_image.c` and `src/code_tables.c`, written by `tools/gen_tables.py`). Other versions of the
game are not supported.

## Set up the game

1. Save `dune.exe` in its own folder.
2. Create an `data` folder beside it.
3. Copy `DUNE.DAT` into `data`.
4. Double-click `dune.exe` to play.

```text
dune.exe
data/
  DUNE.DAT
saves/          created by the game
```

The game looks for `data` beside `dune.exe` and in up to three folders above
it, so a build in `build/Release` finds the repository's `data` folder.
Saved games go in a `saves` folder beside `data`.

## Options

Without options the game plays as the original, starting with the Virgin logo.

| Option | Effect |
| --- | --- |
| `--title` | Start at the title screen |
| `--palace` | Start in the palace, skipping the opening |
| `--midi` | Play the Roland MT-32 tracks through the Windows MIDI mapper in place of the Sound Blaster Pro music |

Only one option can be given at a time.

The default music is the Sound Blaster Pro (ADP220) driver selected by the
CD's `D.BAT`, played through an OPL3 emulator.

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
| F11 | Fullscreen |
| A | Switch between 4:3 and square pixels |
| T / I | Show the title, or replay the opening |
| Page Up / Page Down | Browse the scenes |

Drag the window borders to resize. The picture keeps its aspect ratio.

## Build from source

Install CMake and Visual Studio 2022 or later with **Desktop development
with C++**. Put `DUNE.DAT` and `DNCDPRG.EXE` in `data/`, then from the
repository root run

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release --parallel
.\build\Release\dune.exe
```

## Tests

The tests read the original files in `data/`, so they only run locally.
`check_dos` also emulates `DNCDPRG.EXE` to compare against the DOS code, and
checks that the generated tables are up to date. `data_image` compares them
byte for byte with `DNCDPRG.EXE`.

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

Each push to `main` builds `dune.exe` on GitHub Actions and publishes it as
the `windows-latest` release.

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
| `data` | Your copy of `DUNE.DAT` and `DNCDPRG.EXE` (not included) |
| `src` | The game and the Windows host |
| `tests` | Tests, run with CTest |
| `tools` | DOS comparison checks, probes and the audit checker |
| `docs` | Reconstruction notes and the routine audit |
| `third_party` | Nuked OPL3 |
| `build` | Build output |
