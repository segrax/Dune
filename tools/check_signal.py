"""Compare 12CC7, the six-tick report signal that 12C9A installs, with
tools/signal_probe.c (transition.c's draw_report_signal) on the
check_r3map machine.

The back page (DBD6, 1C0D5's DS) holds VIS as 1C2F2 23h draws it and
the front page (DBD8, its ES) a pattern. 12CC7 runs whole 320 times: AL 0Ah and SI 1478 into
1C0D5, DNVGA's 392D effect 0Ah with its row counter cs:34FC and last
row offset cs:34FE as the driver loads them (0 and 5, so the first
restore at 3537 covers row 0 from x 0), wrapping at 3521 after row 148.
Rows 0..151 of the front page are compared with the native after each
call, across two wraps."""
from pathlib import Path
from subprocess import check_output
import sys

from check_save import EXE
from check_r3map import Machine, BACK, FRONT


def check(probe):
    trace = check_output([Path(probe).resolve()], cwd=EXE.parents[1])
    back, front = trace[:64000], trace[64000:128000]
    m = Machine()
    m.write(BACK, back)
    m.write(FRONT, front)
    at = 128000
    for phase in range(320):
        m.call(0x12cc7)
        native = trace[at:at + 320 * 152]
        at += 320 * 152
        dos = bytes(m.read(FRONT, 320 * 152))
        if dos != native:
            i = next(i for i in range(len(dos)) if dos[i] != native[i])
            raise ValueError(f'12CC7 phase {phase}: front page ({i % 320},{i // 320}) '
                             f'DOS {dos[i]:02X} C {native[i]:02X}')
    print('  Matched 320 12CC7 report signal frames over VIS: front page rows 0..151')


if __name__ == '__main__':
    check(sys.argv[1] if len(sys.argv) > 1 else 'build/Release/signal_probe.exe')
