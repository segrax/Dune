"""Compare 12997 closing a transmission with tools/commroom_probe.c on
the check_r3map machine (the CD loader, DNVGA, COMM and the palace
resources and DUNE.DAT resident, IRQ 0 on the spins).

Each case enters the palace communications room (site 1, room 8) from a
new game through 11860, compared as check_toggle.py compares it, which
leaves the room's resources loaded. The native state with the sender's
line up (after 1283A, 1290B and 128A1) is then written over DS, the
session, the pages and the DAC, and 12997 runs whole with IRQ 0: 12999's
C9 snapshot and 47A9 test, 197CF, 198F5, 1C08E, 128B5 (effect 0Ah and
the sender), 128E1 (1215F for type 0Ch, 1C49A, 47A6 FFh, the 1C108
transition 8 to 12DD3, 47A9 0, the 12773 disconnect frames through
1E353 and 1274E), [24] 0, [23] the event, 1D316, 12EB2, 12DD3, the 47A7
test and 1D280. The front page, DAC, DS:0000..3CBB, the session
46D6..487F and the random states D824..D829 are compared with the
native after transmission_disconnect(0). Only sender 11 has lines for
the types, 1..12, so the cases are his."""
from io import BytesIO
from pathlib import Path
from subprocess import check_output
import sys

from check_save import EXE
import check_picker
from check_picker import STATE, SESSION, KEEP, put_state, compare
from check_r3map import DS, VGA, Machine, BACK, FRONT, SAVED, take

# Compared as the native leaves them: 13BE9 room_polygon's scratch words
# 22D9..22E0 (as check_toggle.py) and 47E8..47F5 (13BF4..13EF2), locals
# in room.c, and the portrait sheet 22A6, which portrait.c keeps in a
# static (as check_cabin.py).
check_picker.UNMODELLED += ((0x22d9, 8), (0x22a6, 2))
check_picker.SESSION_UNMODELLED += ((0x47e8, 14),)


def restore(m, state):
    """The native state over the machine as 11860 left it, with the
    room's resources in place: put_state without the memory reset."""
    m.load(state[:0x3cbc])
    session = bytearray(state[0x3cbc:0x3cbc + SESSION])
    for at, n in KEEP:
        session[at - 0x46d6:at - 0x46d6 + n] = m.read(DS + at, n)
    m.write(DS + 0x46d6, bytes(session))
    page = state[0x3cbc + SESSION:-768]
    for at in (BACK, FRONT, SAVED):
        m.write(at, page)
    m.write(VGA + 0x5bf, state[-768:])


def check(probe):
    trace = BytesIO(check_output([Path(probe).resolve()], cwd=EXE.parents[1]))
    m = Machine()
    counts = {}
    while (actor := take(trace, 1)[0]):
        kind = take(trace, 1)[0]
        label = f'sender {actor} type {kind}'
        start, entered, before = (take(trace, STATE) for _ in range(3))
        seeds = take(trace, 6)
        after, after_seeds = take(trace, STATE), take(trace, 6)
        put_state(m, start)
        m.call(0x11860)
        # check_toggle.py's comparison: 46D6..4725 of the session.
        at = 0x3cbc + 0x50
        tail = bytes(m.read(DS + 0x46d6 + 0x50, SESSION - 0x50))
        compare(m, '11860 ' + label, entered[:at] + tail + entered[at + len(tail):])
        restore(m, before)
        m.write(DS + 0xd824, seeds)
        m.clock = True
        m.call(0x12997)
        m.clock = False
        compare(m, '12997 ' + label, after)
        if bytes(m.read(DS + 0xd824, 6)) != after_seeds:
            raise ValueError(f'12997 {label}: random states')
        counts[actor] = counts.get(actor, 0) + 1
    print(f'  Matched {sum(counts.values())} 12997 transmission closes in the communications room: '
          'front page, DAC, DS, session and random states')


if __name__ == '__main__':
    check(sys.argv[1] if len(sys.argv) > 1 else 'build/Release/commroom_probe.exe')
