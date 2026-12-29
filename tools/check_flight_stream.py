"""Compare the flight film stream with the CD code, IRQ by IRQ.

The CD code runs with the HNMs streamed from DUNE.DAT through INT 21h
after 1CE6C has cached the loop ranges and 1CE53 has loaded the
resident MNT frames. Only the compositors 14AFD/14AEB/1C4CD, the mouse
1DBB2/1DBCA/1DBE3, the inset routines 14988/14A5A and the screen
routines 1C07C/1C0F4/1C412/1C4DD/1ACE6 return at once.

Cruise: 137FF opens 487E through 1CA1B. Each IRQ advances CE7A by the
period DBFF, then 14F0C (with 4729 at CE7A, so only its 1CA60 runs)
is polled until a poll changes nothing; the stream state, 4728 and the
DBD6 page must then equal flight_stream_probe after advance_film.
14EC6 sees the scenario's terrain after every IRQ. 150A5..150A8
restarts DC00, and 137F4..13802 reopens 487E.

Approach: 1488A runs whole from its entry to the jmp 12D74 (the SAL
cache, which room_draw_sal reloads on each redraw). 1488D/14891 15E4F
reads the type byte of the location 114E, set to the probe's
current_type: SIET (AX 6) and PALACE (AX 7) run 14898 through the 148A2
join loop, 1CE4B and the 148C9 drain, with an IRQ each time its 1CA60
poll changes nothing. Every IRQ must equal a flight_approach call, the
last the one that returns 0, and 46E0 the native room state after
148D1. FORT (AX 9) jumps to 148DD: 1C8FB opens 9 at once and 1C90B polls
until 1CC85 reports its end; its first 1CA60 matches the flight_approach
call that opens the film. 148E9 (AX 8 and 10, the landing poses) is
check_flightdraw's."""
from hashlib import sha256
from io import BytesIO
from struct import pack, unpack
from subprocess import run as spawn
from pathlib import Path
from zlib import crc32
import sys

from unicorn import UC_HOOK_CODE
import check_film
from check_film import Machine, DS, CS, BACK
from check_save import DIGEST, EXE
from check_stream import archive_member

RETURN = check_film.RETURN = 0xf4b0   # 0xF400 lies in the F3D3 loader 1CE53 runs
# A location record for 15E4F, and the type bytes of the probe's
# world.current_type for each approach kind.
SITE = 0x100
TYPE = {'s': 1, 'p': 32, 'f': 40}
ARGS = (
    # kind, 487E, cruise IRQs, events
    ('c', 2, 900, '1T0,60T8,140T9,180R,230T0,300M,340T8,560T0,700R,760T8'),
    ('c', 1, 1230, '600R,1100M'),
    ('s', 2, 40, '1T0'),
    ('p', 2, 120, '1T8,70T0'),
    ('f', 2, 30, '1T0'),
)


def events(text):
    out = {}
    for item in text.split(','):
        i = next(n for n, c in enumerate(item) if not c.isdigit())
        out.setdefault(int(item[:i]), []).append((item[i], int(item[i + 1:] or 0)))
    return out


def check(probe):
    exe = EXE.read_bytes()
    if sha256(exe).hexdigest() != DIGEST:
        raise ValueError('Expected DNCDPRG.EXE CD 3.7')
    dat = (EXE.parent / 'DUNE.DAT').read_bytes()
    args = [str(v) for scenario in ARGS for v in scenario]
    result = spawn([Path(probe).resolve(), *args], cwd=EXE.parents[1], capture_output=True)
    if result.returncode:
        raise RuntimeError(f'probe exited {result.returncode}')
    trace = BytesIO(result.stdout)
    m = Machine(exe, dat, archive_member(dat, b'DNVGA.HSQ'))
    icons = archive_member(dat, b'ICONES.HSQ')
    w = m.word

    def put(offset, fmt, *v):
        m.write(DS + offset, pack(fmt, *v))

    def call(addr, until=None, **regs):
        m.call(addr, until=until or CS + RETURN, **regs)

    def signature():
        return m.read(DS + 0xdbe7, 0x3a) + m.read(DS + 0xdc00, 4)

    def state():
        finished = m.read(DS + 0xdbe7, 1)[0] not in (0, 1)
        return (pack('<4HBB', w(0xdc00), w(0xdc02), w(0xdbe8), w(0xdbea), finished,
                     m.read(DS + 0x4728, 1)[0]) + pack('<I', drawn['crc']))

    counts = {'irqs': 0}
    drawn = {'crc': 0}

    def draw(uc, address, size, user):
        # 1CC96 with DC16 set: DBD6 holds the frame 1CC4E releases. The
        # polls that follow may decode the next block into it at 1CAA0.
        if w(0xdc16):
            drawn['crc'] = crc32(m.read(w(0xdbd6) << 4, 64000))

    def compare(label):
        tag = trace.read(1)
        if tag != b'\1':
            raise ValueError(f'{label}: C has no IRQ here ({tag!r})')
        native, dos = trace.read(14), state()
        if native != dos:
            n, d = unpack('<4HBBI', native), unpack('<4HBBI', dos)
            raise ValueError(f'{label}: DC00 DC02 DBE8 DBEA end 4728 page '
                             f'DOS {d} C {n}')
        counts['irqs'] += 1

    def tick():
        put(0xce7a, '<H', (w(0xce7a) + m.read(DS + 0xdbff, 1)[0]) & 0xffff)

    approach = {'label': None, 'last': None, 'irq': 0, 'open': False}

    def poll(uc, address, size, user):
        # 148A3/148C9 call 1CA60: an IRQ once the previous poll did nothing.
        if approach['label'] is None:
            return
        now = signature()
        if approach['open']:
            # 1C90B's first 1CA60 follows 1C8FF 1CA1B: the C call that opens 9.
            approach['open'] = False
            compare(f'{approach["label"]} 1C8FF')
        if now == approach['last']:
            if approach['irq']:
                compare(f'{approach["label"]} IRQ {approach["irq"]}')
            approach['irq'] += 1
            tick()
            now = signature()
        approach['last'] = now

    m.cpu.hook_add(UC_HOOK_CODE, poll, begin=0x1ca60, end=0x1ca60)
    m.cpu.hook_add(UC_HOOK_CODE, draw, begin=0x1cc96, end=0x1cc96)
    for kind, base, irqs, text in ARGS:
        label = f'{kind} 487E={base}'
        m.reset(icons)
        for stub in (0x1dbb2, 0x1dbca, 0x1dbe3, 0x14afd, 0x14aeb, 0x14988, 0x14a5a,
                     0x1c07c, 0x1c4cd, 0x1c4dd, 0x1c0f4, 0x1c412, 0x1ace6):
            m.write(stub, b'\xc3')
        m.write(BACK, bytes(64000))
        put(0xce68, '<H', 0xb000)
        put(0x39b7, '<HH', 0, 0xa000)
        call(0x1ce9f)                                  # 1CE6C loop ranges
        call(0x1ce53)                                  # resident MNT frames
        put(0x487e, '<H', base)
        put(0x4728, '<B', 0)
        put(0x46e0, '<B', 5)
        put(0xce7a, '<H', 0x1000)
        call(0x1ca1b, ax=base)                         # 137FF
        terrain, plan = 0, events(text)
        for irq in range(1, irqs + 1):
            tick()
            while True:
                before = signature()
                put(0x4727, '<B', 1)
                put(0x11ca, '<B', 0)
                put(0x4729, '<H', w(0xce7a))
                call(0x14f0c)
                if signature() == before:
                    break
            compare(f'{label} cruise IRQ {irq}')
            for op, value in plan.get(irq, ()):
                if op == 'T':
                    terrain = value
                elif op == 'R':
                    call(0x150a5, until=CS + 0x50ab)   # 150A5 1CA1B DC00
                elif op == 'M':
                    call(0x137f4, until=0x13805)             # 137F4..13802
            call(0x14ec6, ax=terrain)
        if kind != 'c':
            approach.update(label=f'{label} 1488A', last=None, irq=0, open=kind == 'f')
            # 1488A whole to its jmp 12D74: 15E4F selects the approach from
            # the type byte of the location 114E, the probe's current_type.
            put(0x114e, '<H', SITE)
            put(SITE + 8, '<B', TYPE[kind])
            call(0x1488a, until=CS + 0x2d74)
            approach['label'] = None
            compare(f'{label} 1488A end')
        if trace.read(1) != b'\0':
            raise ValueError(f'{label}: C has more IRQs than DOS')
        if trace.read(1) != m.read(DS + 0x46e0, 1):
            raise ValueError(f'{label}: 46E0')
    if trace.read(1):
        raise ValueError('probe wrote extra bytes')
    print(f'Matched {len(ARGS)} flight film scenarios at {counts["irqs"]} IRQs through '
          f'14F0C, 150A5, 137F4 and 1488A')


if __name__ == '__main__':
    check(sys.argv[1] if len(sys.argv) > 1 else 'build/Release/flight_stream_probe.exe')
