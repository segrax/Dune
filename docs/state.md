# CD 3.7 world state and saves

Call `archive_open`, `game_init`, then `state_init("data/DNCDPRG.EXE")`. The
Windows host chooses the save directory. The original naming template at
DS 38A8 is `dune37s0.sav`. The initial slot uses index FFh, which becomes
the character 0 when added to ASCII 1. The two manual saves use 1 and 2.

## Initial state

The MZ header spans 0200h bytes. DS begins F4Bh paragraphs into the image.
The next 3CBCh bytes at file offset F6B0h match DUNEDAT.DAT byte for byte.
The loader reads the saved world and the startup tables separately.
No x86 instructions execute in the port. The original reuses CS 00AA through
014B for a history list after the initialization code there finishes.

## Native C records

[world.h](../src/world.h) defines the data shared across game modules.

| Record | Role |
| --- | --- |
| `World` | The 1261h bytes saved with the map, history and dialogue. Includes 70 sites, 67 troops, 16 actors and 6 merchants. |
| `Interface` (`ui`) | The parts of DS:14C8..3811 the game changes: menus, HUD items, console lamps, mixer, captions and playlist. Starts from `ui_image`. |
| [tables.h](../src/tables.h) | The tables DOS never writes (resources, rooms, sprites, dialogue gestures), as `const` objects. |
| `Session` | Transient state including actor positions, menus, speech and travel. |
| `Runtime` | Native clock, timers and other temporary values. |
| `script_data` | Dialogue bytecode with mutable flags that track spoken lines. |

The packed records preserve the CD layout on little-endian Windows.
Compile-time assertions check record sizes and the offsets of the site,
troop and actor arrays. Reserved fields preserve bytes whose meaning is
still unknown. The loader resolves 210 resource and 37 movie directory
entries into names and frame periods at startup. Dialogue operands index
the first 256 bytes of the saved world, with one extra byte accessible
for a word read at FFh. Only the DOS test fixtures use a generic address
lookup to compare byte ranges across blocks.

The routine at 10169 counts MAP2 region sizes with a bias of seven and
processes 70 location records, each 28 bytes, starting at DS 0100. The
latitude table gives each row's displacement and half-width. The map origin
is 62FCh. Longitude is rounded to a column, then divided by the row width
to recover its aligned 16-bit angular value. Bit 6 marks a location in MAP.
The routine at 16603 follows the troop list beginning at location byte 9.
Troop IDs are one-based. Records span 27 bytes starting at DS 08AA. The
callback at 101E0 copies location, coordinates and terrain type to each troop.

## File format

The first word is game time. The compressed stream begins with an escape
byte F7h, the final run length left in DH, then a little-endian word giving
the stream length including these four bytes. An escape introduces a count
and value. Runs of one or two ordinary bytes are literal. Longer runs are
split at 255. The total expanded size is 567Ah.

| Expanded offset | Size in hex | Data |
| --- | --- | --- |
| 0000 | 317F | Bits 4 and 5 of four map cells per byte, high pair first |
| 317F | 00A2 | CS 00AA history buffer |
| 3221 | 11F8 | DS AA76 relocated dialogue and padding |
| 4419 | 1261 | DS 0000 game variables, locations, troops and characters |

The original packs C5FCh cells. MAP has C5F9h cells, so the C port uses
zero for the last three padding cells. Loading preserves other terrain bits.
The original loader restores the previous view flag at DS 00FB and clears
transient cache and timer state. Native loading checks run boundaries and
expanded length before touching live state. A successful decode does not
establish that every gameplay record in an external save is valid.

## Verification

The state test uses a temporary file in build. A separate comparison ran
the supplied 16-bit routines at 10098, 10169, 108F0, 1B427, 1B4EA, 1B4BB
and 1B473 under Unicorn with DOS resource pointers set up in memory. Before
story events, all 4,705 variable bytes, 4,600 dialogue bytes and 50,681
terrain bytes matched the C implementation. The compressed save matched
all 9,742 bytes. The restore comparison also matched after accounting for
the view flag copied back by 1B401.

### Campaign checkpoints

A temporary build of the campaign test saved at stages 8, 21, 50, 76, 85,
92, 93, 96, 100 and 104. Each checkpoint loaded in a fresh process and
saved again without a byte changing. The same ten files also matched when
unpacked and repacked using the supplied CD executable. They ranged from
9,931 to 10,739 bytes.

The scripted route through battles at sites 6, 42 and 41 still completed
from stages 76, 92, 96, 100 and 104. The other five runs diverged at stage
104 during combat or a spice shipment. The DOS save image excludes the
three random number seeds at DS D824, D826 and D828. In a separate test,
restoring just those seeds alongside the saves let all ten runs complete
the same route. A normal reload can legitimately produce different rolls.

To check a local save with Python and the Unicorn package, run
`python tools/check_save.py path/to/dune37s1.sav` from the repository root.
Additional save paths may follow. This optional tool reads the local
`data/DNCDPRG.EXE` and checks its revision, then runs the DOS load code
from 1B3CD up to 1B3F1, the image builder at 1B42D and the compressor at
1B4EA in memory. It compares the rebuilt file including the time word.
It does not modify saves, require a DOS installation or exercise gameplay.
This checks byte equality with the original encoder. A different encoding
of the same game state can fail this comparison.
