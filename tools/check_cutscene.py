"""Compare the montage rows and credit pictures that draw rooms and faces
with the CD code.

Each probe names its rows. They run in order on one DOS image, so the
page, the DAC, the saved backdrop at DBDE and the portrait state carry
from row to row as they do in the game. tools/cutscene_probe.c gives the
montage rows 1077C, 10788, 107C6, 107E0, 107A3, 107EE, 10886, 10972,
10978 (DX 2003h), 1098A, 10771, 10995 and 109AD; tools/credit_probe.c
gives the 165Ah credit pictures 115B7, 1095D, 115C9 through 1164C and
109AD. Each row is called through 1C097 with BP, as 105B4 and 116C9
do, and the front page at DBD8 must stay untouched. They reach 1097E,
10981, 108F0, 137B2/137B5 with its 13A7C ripple tail, 1C412,
1099D/109C7, 10960, 191A0 and 1978E. After the credits the first story
scene starts through 11771 and runs 520 simulated ticks: each advances
CE7A and runs 1D9D2, which calls 1176B and the 199BE portrait timer;
the C steps dispatch_timed_callbacks and portrait_step the same way.
12D74 is stubbed; the hook at 137B5 supplies the SAL layout the way
check_location.py does. 1C13E finds each selected sheet resident.
Display copies, flight view, the voice stream and the music driver are
stubbed. After each row or tick the 320x200 page, the DAC, both random
words, the world, Session, the timer list at DC66 and the pause count
at 2788 must equal the probe."""
from hashlib import sha256
from io import BytesIO
from pathlib import Path
from struct import pack, unpack, unpack_from
from subprocess import run as spawn
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
from unicorn import x86_const as r
from check_save import DIGEST, EXE

CS, SEG = 0x10000, 0x1f4b
DS = SEG << 4
VGA, PAGE, SHEET, FRONT = 0x40000, 0x50000, 0x60000, 0xc0000
RETURN = 0x1ff00                  # CS:FF00 lies in DS data, never code
WORLD, SESSION = 0x1261, 0x188
# Session bytes the port keeps elsewhere (reserved_* in world.h).
RESERVED = ((0x46e3, 8), (0x46fa, 4), (0x4705, 7), (0x4710, 8), (0x471e, 8),
            (0x473f, 23), (0x477e, 2), (0x478c, 1), (0x479c, 2), (0x47a0, 2),
            (0x47ac, 10), (0x47b8, 2), (0x47c0, 2), (0x47c6, 2), (0x47ca, 18),
            (0x47e3, 1), (0x47e8, 16), (0x4854, 9))
TIMERS = 0x7e                     # DC66 through DCE3
# Layout load, flight view, palette flush, display copies, subtitles,
# the voice stream and the music driver (1ACE6 playlist, 1AD5E scene
# music). 1DA25 and 1DA5F run, so the timer list is compared.
STUBS = (0x12d74, 0x14aca, 0x1c0f4, 0x1c4dd, 0x1c4f0, 0x1908c, 0x1db74,
         0x1db67, 0x1a9b9, 0x1d61d, 0x1d617, 0x1aded, 0x1ade0, 0x1a8bc,
         0x1ace6, 0x1ad5e)


def check(probe):
    exe = EXE.read_bytes()
    if sha256(exe).hexdigest() != DIGEST:
        raise ValueError('Expected DNCDPRG.EXE CD 3.7')
    result = spawn([Path(probe).resolve()], cwd=EXE.parents[1], capture_output=True)
    if result.returncode:
        raise RuntimeError(f'probe exited {result.returncode}')
    trace = BytesIO(result.stdout)

    def take(n):
        data = trace.read(n)
        if len(data) != n:
            raise ValueError('incomplete native trace')
        return data

    def resource():
        return take(unpack('<I', take(4))[0])

    driver = resource()
    layouts = [resource() for _ in range(4)]
    sheets = {}
    while (id := take(1)[0]) != 255:
        sheets[id] = resource()
    count = unpack('<H', take(2))[0]
    rows = unpack(f'<{count}I', take(4 * count))
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    write, read, reg, get = cpu.mem_write, cpu.mem_read, cpu.reg_write, cpu.reg_read
    write(CS, exe[512:])
    for a in STUBS:
        write(a, b'\xc3')
    write(VGA + 0x100, driver)
    write(VGA + 0x1a1, bytes(4))      # no retrace wait
    for i in range(48):
        write(DS + 0x38b5 + 4 * i, pack('<HH', 0x100 + 3 * i, VGA >> 4))
    # Each row runs through 1C097 as 105B4 and 116C9 call it, so the
    # back buffer DBDA becomes the scene page DBD6 and the front page
    # DBD8 must come back untouched. The backdrop 1C412 saves has its
    # own segment.
    write(DS + 0xdbd6, pack('<5H', PAGE >> 4, FRONT >> 4, FRONT >> 4, 0xa000, 0xb000))
    write(DS + 0x227d, b'\0')
    write(DS + 0x2784, b'\xff\xff')
    seeds = take(4)
    write(DS + 0xd824, seeds)
    write(DS, take(WORLD))
    write(DS + 0x46d6, take(SESSION))
    write(DS + 0xdc66, take(TIMERS))
    write(DS + 0x2788, take(1))

    def session(data):
        data = bytearray(data)
        for at, n in RESERVED:
            data[at - 0x46d6:at - 0x46d6 + n] = bytes(n)
        return bytes(data)
    write(PAGE, bytes(64000))
    write(VGA + 0x5bf, bytes(768))

    # 1C13E finds the selected sheet resident at 6000:0000.
    def select(uc, address, size, user):
        id = get(r.UC_X86_REG_AX)
        if id & 0x8000 or id == unpack('<H', read(DS + 0x2784, 2))[0]:
            return
        if id not in sheets:
            raise ValueError(f'sheet {id} not supplied')
        for other in sheets:
            write(DS + 0xd844 + 4 * other, bytes(4))
        write(SHEET, sheets[id] + bytes(3))
        write(DS + 0xd844 + 4 * id, sheets[id][:2] + pack('<H', SHEET >> 4))
    cpu.hook_add(UC_HOOK_CODE, select, begin=0x1c13e, end=0x1c13e)

    # 12D74 would read the SAL layout for the location type.
    def layout(uc, address, size, user):
        kind = read(DS + 5, 1)[0]
        data = bytearray(layouts[0 if kind == 32 else 1 if kind < 32 else 2 if kind >= 40 else 3])
        for i in range(0, unpack_from('<H', data)[0], 2):
            data[i:i + 2] = pack('<H', 0xbc6e + unpack_from('<H', data, i)[0])
        write(DS + 0xbc6e, bytes(data))
    cpu.hook_add(UC_HOOK_CODE, layout, begin=0x137b5, end=0x137b5)

    def call(at, name, **regs):
        reg(r.UC_X86_REG_CS, CS >> 4)
        for seg in ('DS', 'ES', 'SS'):
            reg(getattr(r, 'UC_X86_REG_' + seg), SEG)
        for key, value in regs.items():
            reg(getattr(r, 'UC_X86_REG_' + key), value)
        reg(r.UC_X86_REG_SP, 0xfff0)
        write(DS + 0xfff0, pack('<H', RETURN - CS))
        cpu.emu_start(at, RETURN, count=50000000)
        if (get(r.UC_X86_REG_CS) << 4) + get(r.UC_X86_REG_IP) != RETURN:
            raise RuntimeError(f'{name} stopped at {get(r.UC_X86_REG_CS):X}:{get(r.UC_X86_REG_IP):X}')

    def compare(name, parts):
        for part, dos in parts + (('seed', read(DS + 0xd824, 4)), ('world', read(DS, WORLD)),
                                  ('session', session(read(DS + 0x46d6, SESSION))),
                                  ('timer list', read(DS + 0xdc66, TIMERS)),
                                  ('pause', read(DS + 0x2788, 1))):
            native = take(len(dos))
            if part == 'session':
                native = session(native)
            if part == 'timer list':
                # Entries past the count are stale.
                dos = bytes(dos[:6 + 6 * min(20, unpack_from('<H', dos, 4)[0])])
                native = native[:len(dos)]
            if native != dos:
                i = next(i for i, v in enumerate(dos) if native[i] != v)
                at = f'({i % 320},{i // 320})' if part == 'pixel' else f'{i:X}'
                raise ValueError(f'{name} {part} {at}: DOS {dos[i]} C {native[i]}')

    for row in rows:
        # 10978 takes DX from its caller.
        call(0x1c097, f'{row:X}', BP=row - CS, **({'DX': 0x2003} if row == 0x10978 else {}))
        if read(DS + 0xdbd8, 2) != pack('<H', FRONT >> 4) or any(read(FRONT, 64000)):
            raise ValueError(f'{row:X} drew into the front page')
        if take(1) != b'\1':
            raise ValueError(f'{row:X}: draw failed in C')
        compare(f'{row:X}', (('pixel', read(PAGE, 64000)), ('DAC', read(VGA + 0x5bf, 768))))
    ticks = 0
    if (mark := trace.read(1)) == b'S':
        # 11771 starts the scene, then each tick advances CE7A by one
        # and 1D9D2 runs the timer list, which calls 1176B every 64h.
        scene, ticks, clock = unpack('<3H', take(6))
        call(0x11771, 'scene start', AX=scene)
        if take(1) != b'\1':
            raise ValueError('C did not start the scene')
        compare('scene start', ())
        for tick in range(ticks):
            clock = (clock + 1) & 0xffff
            write(DS + 0xce7a, pack('<H', clock))
            call(0x1d9d2, f'tick {tick + 1}')
            compare(f'tick {tick + 1}', (('pixel', read(PAGE, 64000)), ('DAC', read(VGA + 0x5bf, 768))))
        mark = trace.read(1)
    if mark:
        raise ValueError('probe wrote extra bytes')
    return len(rows), ticks


if __name__ == '__main__':
    probes = sys.argv[1:] or ['build/Release/cutscene_probe.exe', 'build/Release/credit_probe.exe']
    counts = [check(probe) for probe in probes]
    print(f'Matched {sum(c[0] for c in counts)} montage rooms, credit pictures and faces '
          f'and {sum(c[1] for c in counts)} story scene ticks with pages, palettes, '
          'random state, world, Session and timer list')
