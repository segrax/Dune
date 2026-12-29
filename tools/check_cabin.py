"""Compare the flight companion openings of tools/cabin_probe.c with the CD code.

Each case loads the native state before the call into DOS memory, runs
13615..13621 with AX the companion: 1DBB2, the whole 1368B (136A3 the
ORNYCAB sheet 34h through 1C2F2, 1C0F4, 1C412 and the face of 47C4
through 1978E and 1C4DD for the ornithopter, 136CB the 14AEB worm frame
and 1C474 for the worm) and the 75-tick wait 1361C with its IRQs. It
compares DS:0000..3CBB, the session 46D6..487F, the front page and the
DAC with the native state after show_flight_companion."""
from io import BytesIO
from pathlib import Path
from struct import pack
from subprocess import check_output
import sys

from check_picker import SESSION, STATE, put_state, compare
from check_r3map import Machine, DS, take
from check_save import EXE

TYPE = {1: 'ornithopter', 2: 'worm'}
# Portrait fields portrait.c keeps in statics: 191D4 copies the sheet's
# 22A8 margin to the balloon layouts 2224, 222C and 2234, and 22A6 is the
# sheet held in memory. 47C6..47D3 hold offsets into the sheet in DOS
# memory: the next frame, the sequence, part and mouth tables.
STATICS = ((0x2224, 2), (0x222c, 2), (0x2234, 2), (0x22a6, 2))
SESSION_STATICS = ((0x47c6, 14),)
# The map scratch DC32 that 14B2B copies through 1C46F: the inset as the
# native page shows it before the call.
SCRATCH = 0xa0000


def check(probe):
    trace = BytesIO(check_output([Path(probe).resolve()], cwd=EXE.parents[1]))
    m = Machine()
    counts = {}
    while (kind := take(trace, 1)[0]):
        actor, seed = take(trace, 1)[0], take(trace, 2)
        before, after, after_seed = take(trace, STATE), take(trace, STATE), take(trace, 2)
        label = f'1368B {TYPE[kind]} actor {actor} case {counts.get(kind, 0)}'
        put_state(m, before)
        m.write(DS + 0xd824, seed)
        m.write(DS + 0xdc32, pack('<H', SCRATCH >> 4))
        m.write(SCRATCH, before[0x3cbc + SESSION:-768])
        m.clock = True
        m.call(0x13615, until=0x13622, ax=actor)
        m.clock = False
        for at, n in STATICS:
            m.write(DS + at, after[at:at + n])
        for at, n in SESSION_STATICS:
            m.write(DS + at, after[at - 0x46d6 + 0x3cbc:at - 0x46d6 + 0x3cbc + n])
        compare(m, label, after)
        if bytes(m.read(DS + 0xd824, 2)) != after_seed:
            raise ValueError(f'{label}: seed D824')
        counts[kind] = counts.get(kind, 0) + 1
    print(f'  Matched the flight companion openings: {counts.get(1, 0)} ornithopter, '
          f'{counts.get(2, 0)} worm')


if __name__ == '__main__':
    check(sys.argv[1] if len(sys.argv) > 1 else 'build/Release/cabin_probe.exe')
