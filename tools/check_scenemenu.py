"""Compare 12EBF set_scripted_scene_menu with tools/scenemenu_probe.c on
the check_r3map machine (the CD loader, DNVGA, COMM and the palace
resources and DUNE.DAT resident, no IRQ 0).

Each case enters the palace communications room (site 1, room 8) from a
new game through 11860, compared as check_commroom.py compares it. The
native state with 4774 set, the table in 2220 (1FBA or 1FAE), the menu
below it (the room's 1F0E or the other scene table) and the pointer
DC36/DC38 is then written over DS, the session, the pages and the DAC,
and 12EBF runs whole: [2220] and 0F66 into 1D338 (CL FFh), the level
walk of 1D33A (1F0E is pushed, a table of level FCh replaced), 1D36D
clearing the rows' 8000h bits, 1D397 drawing the rows and 1D410's
1D50F hover. The front page, DAC, DS:0000..3CBB and the session
46D6..487F are compared with the native after set_scripted_scene_menu."""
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
        start, entered, before, after = (take(trace, STATE) for _ in range(4))
        put_state(m, start)
        m.call(0x11860)
        # check_toggle.py's comparison: 46D6..4725 of the session.
        at = 0x3cbc + 0x50
        tail = bytes(m.read(DS + 0x46d6 + 0x50, SESSION - 0x50))
        compare(m, '11860 ' + label, entered[:at] + tail + entered[at + len(tail):])
        restore(m, before)
        m.call(0x12ebf)
        compare(m, '12EBF ' + label, after)
        count += 1
    print(f'  Matched {count} 12EBF scripted scene menus in the communications room: '
          'front page, DAC, DS and session')


if __name__ == '__main__':
    check(sys.argv[1] if len(sys.argv) > 1 else 'build/Release/scenemenu_probe.exe')
