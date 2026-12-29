"""Run the ending 114C9 itself against play_ending.

tools/ending_probe.c gives DNVGA.HSQ and every HSQ resource up to 145,
the world words 10F13's pair reads (DS:2, DS:10h, DS:F4h; stage 200 at
DS:2Ah, as check_mirror.py sets them), then a court page and palette.
DNCDPRG runs 114C9 with that page on DBD6 and DBD8 and that DAC until it
returns through 1178E. 1C13E finds each selected sheet resident, loaded
once into its own segment.

No input arrives. 11566 sets 227Dh, so each 1E353 step polls 1DD63,
which runs the timer list through 1D9D2: 10F13's portrait timer 199BE
moves the paired faces during the landscape fade. A simulated IRQ 0
moves CE7Ah by one where 1E353 finds it short (the JB at 1E382), where
1E387 spins on it (1E393) and wherever DNVGA finds it short while 3921h
rolls the epilogue in (1C124): the JB at 2DA4h, six ticks a strip, and
the step waits 2572h and 2564h (2582h, 256Ch). The music driver, voice stream and the int 33h
mouse (2942h bit 40h) are stubbed. The random words at D824h-D828h
start from the probe's game_init(42).

At each 11556 fade step (40 darkening the court, 48 lighting the
landscape, 32 lighting the title), at the 300-tick wait 1152D and on
return the front page DBD8 and the DAC must equal the probe's page and
palette."""
from io import BytesIO
from hashlib import sha256
from pathlib import Path
from struct import pack, unpack, unpack_from
from subprocess import run as spawn
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE, UC_HOOK_INTR
from unicorn import x86_const as r
from check_save import DIGEST, EXE

CS, SEG = 0x10000, 0x1f4b
DS = SEG << 4
VGA, PAGE, FRONT = 0x40000, 0x50000, 0xc0000
SHEETS, SHEETS_END = 0x60000, 0xa0000
SCRATCH = 0xf0000
RETURN = 0xf400
STUBS = (0x1ab4f, 0x1ade0, 0x1ac14, 0x1aded, 0x1ad50, 0x1ac30, 0x1ace6, 0x1db74, 0x1db67)
STATE = 64000 + 768
STEPS = 0x28 + 0x30 + 0x20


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
    sheets = {}
    while (id := take(1)[0]) != 255:
        sheets[id] = resource()
    ticks, followers, exposure = unpack('<3H', take(6))
    if take(1) != b'I':
        raise ValueError('the probe gave no starting state')
    start = take(STATE)

    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    write, read, reg, get = cpu.mem_write, cpu.mem_read, cpu.reg_write, cpu.reg_read
    write(CS, exe[512:])
    for a in STUBS:
        write(a, b'\xc3')

    def put(at, fmt, *values):
        write(DS + at, pack('<' + fmt, *values))

    def word(at):
        return unpack('<H', read(DS + at, 2))[0]

    write(VGA + 0x100, driver)
    write(VGA + 0x1a1, bytes(1))      # no retrace wait
    write(VGA + 0x5bf, start[64000:])
    for i in range(48):
        put(0x38b5 + 4 * i, '2H', 0x100 + 3 * i, VGA >> 4)
    put(0xdbd6, '5H', PAGE >> 4, FRONT >> 4, FRONT >> 4, 0xa000, 0xb000)
    put(0xdc32, 'H', SCRATCH >> 4)
    write(PAGE, start[:64000])
    write(FRONT, start[:64000])
    put(2, 'H', ticks)
    put(0x10, 'H', followers)
    put(0xf4, 'B', exposure)
    put(0x2a, 'B', 200)
    put(0x22a6, 'H', 0xffff)
    put(0xd824, '3H', 42, 42, 42)      # game_init(42) seeds 1E3B7, 1E3CC and 1E3DF
    put(0x2784, 'H', 0xffff)
    put(0xdc2b, 'B', 0)                # no voice: 19C79 keeps the whole rectangle
    put(0xdbb4, 'B', 0xff)
    write(DS + 0x2942, bytes(((read(DS + 0x2942, 1)[0] | 0x40) & 0x7f,)))
    put(0xdc66, 'H', 0)
    put(0xdc6a, 'H', 0)
    put(0xdc68, 'H', word(0xce7a))
    reg(r.UC_X86_REG_CS, CS >> 4)
    for seg in ('DS', 'ES', 'SS'):
        reg(getattr(r, 'UC_X86_REG_' + seg), SEG)

    # 1C13E: each sheet is loaded once into its own segment.
    free = [SHEETS]

    def select(uc, address, size, user):
        id = get(r.UC_X86_REG_AX)
        if id & 0x8000 or word(0xd846 + 4 * id):
            return
        if id not in sheets:
            raise ValueError(f'sheet {id} not supplied')
        data = sheets[id] + bytes(3)
        if free[0] + len(data) > SHEETS_END:
            raise ValueError(f'no room for sheet {id}')
        write(free[0], data)
        put(0xd844 + 4 * id, '2H', unpack_from('<H', data)[0], free[0] >> 4)
        free[0] = (free[0] + len(data) + 15) & ~15
    cpu.hook_add(UC_HOOK_CODE, select, begin=0x1c13e, end=0x1c13e)

    def tick():
        put(0xce7a, 'H', (word(0xce7a) + 1) & 0xffff)

    # CE7Ah moves while the driver's roll waits on it.
    dissolve = [0]

    def window(uc, address, size, user):
        dissolve[0] = address == 0x1c124
    for address in (0x1c124, 0x1c129):
        cpu.hook_add(UC_HOOK_CODE, window, begin=address, end=address)

    def spin(uc, address, size, user):
        if dissolve[0] and get(r.UC_X86_REG_EFLAGS) & 1:
            tick()
    for address in (0x2582, 0x256c, 0x2da4):
        cpu.hook_add(UC_HOOK_CODE, spin, begin=VGA + address, end=VGA + address)

    def short(uc, address, size, user):
        if get(r.UC_X86_REG_EFLAGS) & 1:
            tick()
    cpu.hook_add(UC_HOOK_CODE, short, begin=0x1e382, end=0x1e382)
    cpu.hook_add(UC_HOOK_CODE, lambda uc, a, s, u: tick(), begin=0x1e393, end=0x1e393)

    def interrupt(uc, number, user):
        failures.append(f'unexpected int {number:X} at {get(r.UC_X86_REG_CS):X}:{get(r.UC_X86_REG_IP):X}')
        uc.emu_stop()
    cpu.hook_add(UC_HOOK_INTR, interrupt)

    failures, points = [], []

    def compare(name, tag):
        if take(1) != tag:
            raise ValueError(f'{name}: the probe is at another point')
        native = take(STATE)
        for part, at, dos in (('front page', 0, read(FRONT, 64000)),
                              ('DAC', 64000, read(VGA + 0x5bf, 768))):
            c = native[at:at + len(dos)]
            if c != dos:
                i = next(i for i, v in enumerate(dos) if c[i] != v)
                where = f'({i % 320},{i // 320})' if part != 'DAC' else f'{i}'
                raise ValueError(f'{name} {part} {where}: DOS {dos[i]} C {c[i]}')
        points.append(name)

    def observe(uc, address, size, user):
        try:
            if address == 0x11556:
                compare(f'fade step {len(points) + 1}', b'S')
            elif get(r.UC_X86_REG_AX) == 0x12c:
                compare('roll', b'R')
        except ValueError as error:
            failures.append(str(error))
            uc.emu_stop()
    for address in (0x11556, 0x1e387):
        cpu.hook_add(UC_HOOK_CODE, observe, begin=address, end=address)

    reg(r.UC_X86_REG_SP, 0xfff0)
    put(0xfff0, 'H', RETURN)
    cpu.emu_start(0x114c9, CS + RETURN, count=2000000000)
    if failures:
        raise ValueError(failures[0])
    if (get(r.UC_X86_REG_CS) << 4) + get(r.UC_X86_REG_IP) != CS + RETURN:
        raise RuntimeError(f'114C9 stopped at {get(r.UC_X86_REG_CS):X}:{get(r.UC_X86_REG_IP):X}')
    if take(1) != b'\1':
        raise ValueError('play_ending failed')
    compare('return', b'F')
    if trace.read(1):
        raise ValueError('probe wrote extra bytes')
    if len(points) != STEPS + 2:
        raise ValueError(f'reached only {len(points)} points')
    return len(points)


if __name__ == '__main__':
    count = check(sys.argv[1] if len(sys.argv) > 1 else 'build/Release/ending_probe.exe')
    print(f'Matched DOS 114C9 through 1178E at {count} points: {STEPS} fade steps of 11566, '
          'the 1152D wait and the return, front page and DAC')
