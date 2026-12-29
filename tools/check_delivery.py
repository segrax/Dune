"""Compare 12566 send_shipment, run whole, with tools/shipment_probe.c
(shipment_commit, the room captures of capture_shipment and the stars.c
shot sequence through shipment_advance) on the check_r3map machine.

Each case enters the palace communications room (site 1, room 8) from a
new game through 11860, as check_poll.py enters it. The native state
with the quoted amount 1158, C0 FFFFh, the demand BC, the stockpile, the
demand count C3, the flags BF, last room 0B 8 and Duncan in 12 is then
written over DS, the session, the pages and the DAC, and 12566 runs with
AX the amount 135E0 passes and the IRQ clock raised: 140E6, 12524, the
ratio, days and reputation, 1E3B7, the signal 12806, the connection
12795, the 12555 display (transition 8), the stars 10A44 (transition 6),
the 24-frame pan, the narration hold, the craft records 126AC from 15B2,
the pan out, 12DB1's real redraw of the room for the return, transition
6 and 8 back and the disconnection 12773 with 1274E's console. Only the
DNVGA, sound and voice drivers' far entries and DOS are emulated leaves.
The front page, DAC, DS:0000..3CBB, the session 46D6..487F and the random
states D824..D829 are compared with the native's last frame."""
from io import BytesIO
from pathlib import Path
from subprocess import check_output
import sys

from check_save import EXE
from check_picker import STATE, SESSION, put_state, compare
from check_r3map import DS, Machine, take
from check_commroom import restore


def check(probe):
    trace = BytesIO(check_output([Path(probe).resolve()], cwd=EXE.parents[1]))
    m = Machine()
    count = 0
    while (case := take(trace, 1)[0]):
        label = f'case {case}'
        start, entered, before = (take(trace, STATE) for _ in range(3))
        seeds = take(trace, 6)
        after, after_seeds = take(trace, STATE), take(trace, 6)
        put_state(m, start)
        m.call(0x11860)
        at = 0x3cbc + 0x50
        tail = bytes(m.read(DS + 0x46d6 + 0x50, SESSION - 0x50))
        compare(m, '11860 ' + label, entered[:at] + tail + entered[at + len(tail):])
        restore(m, before)
        m.write(DS + 0xd824, seeds)
        amount = int.from_bytes(before[0xc0:0xc2], 'little') & \
            int.from_bytes(before[0x1158:0x115a], 'little')
        m.clock = True
        m.call(0x12566, ax=amount)
        m.clock = False
        # Each spin of 1E353 and 1DDB0 polls input (1DE7B), whose 1D84B
        # writes a random word to [0]: the count of spins per tick is the
        # emulator's speed, so [0] and the word state D826 are not compared.
        compare(m, '12566 ' + label, after, fields=((0, 2),))
        dos = bytes(m.read(DS + 0xd824, 6))
        if dos[:2] + dos[4:] != after_seeds[:2] + after_seeds[4:]:
            raise ValueError(f'12566 {label}: random states')
        count += 1
    print(f'  Matched {count} 12566 shipments from the communications room: '
          'front page, DAC, DS, session and random states')


if __name__ == '__main__':
    check(sys.argv[1] if len(sys.argv) > 1 else 'build/Release/shipment_probe.exe')
