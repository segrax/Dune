"""Compare the destination picker openings of tools/picker_probe.c with the CD code.

Each case loads the native state before the call into DOS memory, runs
the whole DOS entry (142E9 for the ornithopter, 142D1 for the worm,
142D9 for the map's shortcut) to its return and compares DS:0000..3CBB,
the session 46D6..487F, the front page and the DAC with the native state
after play_destination, play_worm or take_ornithopter.

Op 4 opens the picker through 142E9 and clicks a visible site: 1450E
(the nine flashes on E3A0), 14564 and the whole 14703 departure, 14795's
launch and its 33 poses on 1E353 included, run unstubbed with the IRQ
clock, against play_destination and play_choose_destination with the
launch run out on play_flight_tick. The front page is compared outside
the film area of the view.

Op 5 continues the machine after each departure: with 11CA set (the
state must still match), 14ABE runs whole: 137F4 (4728, 14988, 14A5A,
13802 1CA1B, 13805 lcall [3959], 1388D), 14AC1 1C4DD and 14AC4,
against resume_flight_view. DS, session, front page outside the film,
DAC, and the stream DC00, DC02, DBE8, DBEA and its end must match.

Op 6 then runs three movement steps: with 11CA clear and 4729 the clock
less 300h, 14F0C runs whole (the 1CA60 film update, 14B3B 472B 10FD9
1407E 15206 140C3, 14A1A, 14A00, 1B58B, the 11C5 arrival test, 12E52,
47A7, 4728, 162D6 and the 14F9E marker on DC32, 14E8E), followed by the
next frame's 14AFD inset copy, against update_flight_view. DS (less
the 149A ring pointer), session, front page outside the film and DAC
must match."""
from io import BytesIO
from pathlib import Path
from struct import pack, unpack
from subprocess import check_output
import sys

from check_r3map import Machine, MASK, CS, DS, FRONT, BACK, SAVED, VGA, take
from check_save import EXE

SESSION = 0x188 + 0x22  # 46D6..485D and the tail 485E..487F
STATE = 0x3cbc + SESSION + 64000 + 768
ENTRY = {1: 0x142e9, 2: 0x142d1, 3: 0x142d9, 4: 0x1450e, 5: 0x14abe, 6: 0x14f0c}
# 4729, the last step, is the clock less 300h: CE7A and the native
# tick count differ.
STEP = ((0x4729, 2),)
# 149A, the CS ring pointer 14A00 advances: flight.c keeps the trail
# in its own ring, whose rotation check_course.py compares.
TRAIL = ((0x149a, 2),)
# The departure's view outside the inset 200..319 x 0..63 is the flight
# film, which flight.c streams and the machine does not play.
FILM = ((0, 0, 200, 152), (200, 64, 320, 152))
# 14776 runs 12DBF in flight, whose 137F4 restarts the film: 13802
# 1CA1B opens the HNM (1C92B 1F229) and keeps its DOS file handle in
# 35A6. The native streams the film without a handle, so the check only
# requires DOS to have opened it.
FILM_HANDLE = 0x35a6
DEPARTURE_OPEN = ((FILM_HANDLE, 2),)
# DOS-only session fields: the map frame 46E3..46EA and the far pointer
# 47AC to the command phrase bank the loader read.
KEEP = ((0x46e3, 8), (0x47ac, 4))
# Compared as the native leaves them: the voice file name 1AB4F builds
# at 37DB, the SAL layout 12D74 caches at 144C (room_draw_sal loads it on
# each redraw), the picker's marker and panel state 473F..4755 and the
# word 47A0, which flight.c and text.c keep in statics.
UNMODELLED = ((0x37db, 8), (0x144c, 1))
# The phase countdown 46DB, which the timer interrupt 1EF6A moves during
# 142D9's view frames (the machine raises no interrupt), and 47F6, where
# the room draw 13B59 keeps a pointer into its stack frame.
SESSION_UNMODELLED = ((0x46db, 2), (0x473f, 0x17), (0x47a0, 2), (0x47f6, 2))


def put_state(m, state):
    m.write(0, m.memory)
    # The rewrite restores code the previous case patched (1C21A and the
    # timer chain): drop the translations made from the old bytes.
    m.cpu.ctl_flush_tb()
    m.load(state[:0x3cbc])
    session = bytearray(state[0x3cbc:0x3cbc + SESSION])
    for at, n in KEEP:
        session[at - 0x46d6:at - 0x46d6 + n] = m.read(DS + at, n)
    m.write(DS + 0x46d6, bytes(session))
    page = state[0x3cbc + SESSION:-768]
    for at in (BACK, FRONT, SAVED):
        m.write(at, page)
    m.write(VGA + 0x5bf, state[-768:])


def compare(m, label, state, fields=(), session_fields=(), rects=()):
    ds = bytearray(m.read(DS, 0x3cbc))
    native = state[:0x3cbc]
    for at, n in MASK + UNMODELLED + fields:
        ds[at:at + n] = native[at:at + n]
    c = state[0x3cbc:0x3cbc + SESSION]
    session = bytearray(m.read(DS + 0x46d6, SESSION))
    for at, n in KEEP + SESSION_UNMODELLED + session_fields:
        session[at - 0x46d6:at - 0x46d6 + n] = c[at - 0x46d6:at - 0x46d6 + n]
    front = bytearray(m.read(FRONT, 64000))
    page = state[0x3cbc + SESSION:-768]
    for x0, y0, x1, y1 in rects:
        for y in range(y0, y1):
            front[320 * y + x0:320 * y + x1] = page[320 * y + x0:320 * y + x1]
    parts = [('DS', ds, native), ('session', session, c),
             ('front page', front, page),
             ('DAC', m.read(VGA + 0x5bf, 768), state[-768:])]
    for name, dos, c in parts:
        if bytes(dos) != bytes(c):
            i = next(i for i in range(len(c)) if dos[i] != c[i])
            where = f'({i % 320},{i // 320})' if name == 'front page' else f'+{i:X}'
            raise ValueError(f'{label}: {name} {where} DOS {dos[i]:02X} C {c[i]:02X}')


def check(probe):
    trace = BytesIO(check_output([Path(probe).resolve()], cwd=EXE.parents[1]))
    m = Machine()
    counts = {}
    while (op := take(trace, 1)[0]):
        before = take(trace, STATE)
        click = take(trace, 2) if op == 4 else None
        after = take(trace, STATE)
        label = f'{ENTRY[op]:X} case {counts.get(op, 0)}'
        if op == 6:
            m.write(DS + 0x11ca, b'\0')
            m.write(DS + 0x4729, pack('<H', (m.word(0xce7a) - 0x300) & 0xffff))
            compare(m, label + ' before', before, DEPARTURE_OPEN + TRAIL, STEP, FILM)
            m.spins_only = True
            try:
                m.call(0x14f0c)
                # 14F9E marks the scratch DC32; the next frame's 14AFD
                # copies its inset 1492 to the page, which flight.c's
                # navigation does at once (14B35).
                m.call(0x14afd)
            finally:
                m.spins_only = False
            compare(m, label, after, DEPARTURE_OPEN + TRAIL, STEP, FILM)
            counts[op] = counts.get(op, 0) + 1
            continue
        if op == 5:
            m.write(DS + 0x11ca, b'\1')
            compare(m, label + ' before', before, DEPARTURE_OPEN, (), FILM)
            # The native clock stands still: CE7A moves on no read.
            m.spins_only = True
            try:
                m.call(0x14abe)
            finally:
                m.spins_only = False
            compare(m, label, after, DEPARTURE_OPEN, (), FILM)
            film = take(trace, 9)
            w = m.word
            dos = pack('<4HB', w(0xdc00), w(0xdc02), w(0xdbe8), w(0xdbea),
                       m.read(DS + 0xdbe7, 1)[0] not in (0, 1))
            if dos != film:
                raise ValueError(f'{label}: DC00 DC02 DBE8 DBEA end DOS '
                                 f'{unpack("<4HB", dos)} C {unpack("<4HB", film)}')
            counts[op] = counts.get(op, 0) + 1
            continue
        put_state(m, before)
        if op == 4:
            depart(m, *click)
            if not any(m.read(DS + FILM_HANDLE, 2)):
                raise ValueError(f'{label}: 13802 opened no film')
            compare(m, label, after, DEPARTURE_OPEN, (), FILM)
        else:
            m.call(ENTRY[op])
            compare(m, label, after)
        counts[op] = counts.get(op, 0) + 1
    print(f'  Matched the destination picker openings: {counts.get(1, 0)} 142E9, '
          f'{counts.get(2, 0)} 142D1, {counts.get(3, 0)} 142D9; {counts.get(4, 0)} 1450E '
          f'departures through 14703 and 12DBF; {counts.get(5, 0)} 14ABE resumes; '
          f'{counts.get(6, 0)} 14F0C steps')


def depart(m, x, y):
    """142E9 opens the picker, then 1450E takes the click at X,Y."""
    m.call(0x142e9)
    # The room entry left the SAL layout at BC6E, whose room pointers
    # 13B59 reads for 147E6's and 12E13's 137B2. The machine loads it
    # through 12D74 from the native location 114E.
    m.write(DS + 0x144c, b'\xff')
    m.call(0x12d74)
    # CE74, the HNM ring size 1CE1A copies to DC18: the 64000 bytes of
    # the DBDE page the loader allocates (hnm.c INPUT_SIZE).
    m.write(DS + 0xce74, pack('<H', 64000))
    # 1E353, the launch's pose wait, polls CE7A at 1E37B.
    m.spins = (CS + 0xe37b,)
    m.clock = m.spins_only = True
    try:
        m.call(0x1450e, dx=x, bx=y)
    finally:
        m.clock = m.spins_only = False
        m.spins = ()


if __name__ == '__main__':
    check(sys.argv[1] if len(sys.argv) > 1 else 'build/Release/picker_probe.exe')
