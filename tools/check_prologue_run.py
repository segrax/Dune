"""Run the CD prologue 1021C itself against intro_prologue.

tools/prologue_probe.c gives DNVGA.HSQ, MAP.HSQ, TABLAT.BIN,
GLOBDATA.HSQ, both fonts, the COMMAND1 phrase bank and every HSQ
resource up to 145, then the native pages. DNCDPRG runs from 1021C with
the caller's flags clear (no Escape at 10226) to 1029D, where the game
start begins; intro_prologue leaves that to its caller. 1C13E finds each
selected sheet resident, loaded once into its own segment. GLOBDATA and
MAP are resident as check_prologue.py loads them, so 1B8AF's disk read
is skipped. 102C1 prints each caption through 188AF with the DOS font
check_caption.py selects and the phrase bank at 47ACh.

No input arrives, so each 1DDB0 wait runs its full count of polls of
1DD63, and each poll runs the timer list through 1D9D2: the globe
(1B9AE), the portrait timer and the sky (13916). The random words at
D824h-D828h start from the probe's game_init(42). A simulated IRQ 0
moves CE7Ah by one where 1DDB0 spins on it (1DDDA, as check_waits.py
does) and wherever DNVGA's step waits 2572h and 2564h find it short
(the JB at 2582h and 256Ch) while 3921h dissolves the scene in (1C124)
and 3959h fades it out (1C102). The music driver, voice stream (1AB4F,
1ADE0, 1AC14, 1ADED, 1AC30), credits music (1AD50) and the int 33h
mouse (2942h bit 40h) are stubbed.

At each 1AB4F narrator cue, after each slide's 4,000-tick wait (10251),
at the 1DDB0 waits of 1026F (XPLAIN9 shown) and 1027F (138F1 has
started the sky), at 10282's 13950 (the sky's last step) and at 1029D
the scene page DBD6, the front page DBD8 and the DAC must
equal the probe's scene page, page and palette."""
from hashlib import sha256
from io import BytesIO
from pathlib import Path
from struct import pack, unpack, unpack_from
from subprocess import run as spawn
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE, UC_HOOK_INTR
from unicorn import x86_const as r
from check_save import DIGEST, EXE
from check_caption import select_font

CS, SEG = 0x10000, 0x1f4b
DS = SEG << 4
VGA, PAGE, FRONT = 0x40000, 0x50000, 0xc0000
SHEETS, SHEETS_END = 0x60000, 0xa0000
TERRAIN, BANK, SCRATCH = 0xd0000, 0xe0000, 0xf0000
END = 0x1029d
STUBS = (0x1ab4f, 0x1ade0, 0x1ac14, 0x1aded, 0x1ad50, 0x1ac30, 0x1ace6, 0x1db74, 0x1db67)
STATE = 2 * 64000 + 768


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

    driver, terrain, latitude, globe, font, font2, bank = (resource() for _ in range(7))
    sheets = {}
    while (id := take(1)[0]) != 255:
        sheets[id] = resource()

    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    write, read, reg, get = cpu.mem_write, cpu.mem_read, cpu.reg_write, cpu.reg_read
    write(CS, exe[512:])
    for a in STUBS:
        write(a, b'\xc3')
    write(0x1b8af, b'\x90' * 3)       # GLOBDATA is resident

    def put(at, fmt, *values):
        write(DS + at, pack('<' + fmt, *values))

    def word(at):
        return unpack('<H', read(DS + at, 2))[0]

    write(VGA + 0x100, driver)
    write(VGA + 0x1a1, bytes(1))      # no retrace wait
    for i in range(48):
        put(0x38b5 + 4 * i, '2H', 0x100 + 3 * i, VGA >> 4)
    put(0xdbd6, '5H', PAGE >> 4, FRONT >> 4, FRONT >> 4, 0xa000, 0xb000)
    put(0xdc32, 'H', SCRATCH >> 4)
    write(PAGE, bytes(64000))
    write(FRONT, bytes(64000))
    write(TERRAIN, terrain)
    put(0xdcfe, '2H', 0x62fc, TERRAIN >> 4)
    put(0x4948, '396H', *unpack('>396H', latitude))
    write(DS + 0x4c60, globe)
    put(0x2514, '2H', 0xcfec, 0xd46c)
    put(0x47ac, '2H', 0, BANK >> 4)
    write(BANK, bank)
    put(0xd824, '3H', 42, 42, 42)      # game_init(42) seeds 1E3B7, 1E3CC and 1E3DF
    put(0x2784, 'H', 0xffff)
    put(0xdbb4, 'B', 0xff)
    put(0x227d, 'B', 1)               # the credits hold 227Dh
    write(DS + 0x2942, bytes(((read(DS + 0x2942, 1)[0] | 0x40) & 0x7f,)))
    put(0xdc66, 'H', 0)
    put(0xdc6a, 'H', 0)
    put(0xdc68, 'H', word(0xce7a))
    reg(r.UC_X86_REG_CS, CS >> 4)
    for seg in ('DS', 'ES', 'SS'):
        reg(getattr(r, 'UC_X86_REG_' + seg), SEG)
    select_font(cpu, {b'DNCHAR.BIN': font, b'DNCHAR2.BIN': font2}, 1)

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

    # CE7Ah moves while the driver's dissolve or fade waits on it.
    dissolve = [0]

    def window(uc, address, size, user):
        dissolve[0] = address in (0x1c124, 0x1c102)
    for address in (0x1c124, 0x1c129, 0x1c102, 0x1c106):
        cpu.hook_add(UC_HOOK_CODE, window, begin=address, end=address)

    def spin(uc, address, size, user):
        if dissolve[0] and get(r.UC_X86_REG_EFLAGS) & 1:
            put(0xce7a, 'H', (word(0xce7a) + 1) & 0xffff)
    for address in (0x2582, 0x256c):
        cpu.hook_add(UC_HOOK_CODE, spin, begin=VGA + address, end=VGA + address)

    def pending(uc, address, size, user):
        if word(0xce7a) == get(r.UC_X86_REG_BX):
            put(0xce7a, 'H', (word(0xce7a) + 1) & 0xffff)
    cpu.hook_add(UC_HOOK_CODE, pending, begin=0x1ddda, end=0x1ddda)

    def interrupt(uc, number, user):
        failures.append(f'unexpected int {number:X} at {get(r.UC_X86_REG_CS):X}:{get(r.UC_X86_REG_IP):X}')
        uc.emu_stop()
    cpu.hook_add(UC_HOOK_INTR, interrupt)

    failures, points = [], []

    def compare(name, tag, scene=True):
        got = take(1)
        if got != tag:
            raise ValueError(f'{name}: the probe is at another point')
        native = take(STATE)
        for part, at, dos in (('scene page', 0, read(PAGE, 64000) if scene else native[:64000]),
                              ('front page', 64000, read(FRONT, 64000)),
                              ('DAC', 128000, read(VGA + 0x5bf, 768))):
            c = native[at:at + len(dos)]
            if c != dos:
                i = next(i for i, v in enumerate(dos) if c[i] != v)
                where = f'({i % 320},{i // 320})' if part != 'DAC' else f'{i}'
                raise ValueError(f'{name} {part} {where}: DOS {dos[i]} C {c[i]}')
        points.append(name)

    def observe(uc, address, size, user):
        try:
            if address == 0x1ab4f:
                compare(f'narrator cue {sum(p.startswith("narrator") for p in points) + 1}', b'V')
            elif address == 0x10251:
                # DNVGA 3915h builds the next disc in DBD6 over 110 calls;
                # the port draws it whole at the 110th (1B98E). The
                # Baron's face is drawn in DBD6 and copied to DBD8; the
                # port composites it on the front page only. The next
                # slide redraws DBD6 either way.
                n = sum(p.startswith('slide') for p in points) + 1
                compare(f'slide {n} wait', b'W', n not in (2, 5, 6))
            elif address == 0x1ddb0 and get(r.UC_X86_REG_AX) in (0xc8, 0x4b0):
                compare('XPLAIN9' if get(r.UC_X86_REG_AX) == 0xc8 else 'sky start',
                        b'P' if get(r.UC_X86_REG_AX) == 0xc8 else b'S')
            elif address == 0x13950 and unpack('<H', read(DS + get(r.UC_X86_REG_SP), 2))[0] == 0x285:
                # 10282, not the jump from 13916's last step
                compare('sky end', b'E')
        except ValueError as error:
            failures.append(str(error))
            uc.emu_stop()
    for address in (0x1ab4f, 0x10251, 0x1ddb0, 0x13950):
        cpu.hook_add(UC_HOOK_CODE, observe, begin=address, end=address)

    reg(r.UC_X86_REG_SP, 0xfff0)
    reg(r.UC_X86_REG_EFLAGS, 0x202)   # ZF clear: no Escape at 10226
    cpu.emu_start(0x1021c, END, count=4000000000)
    if failures:
        raise ValueError(failures[0])
    if (get(r.UC_X86_REG_CS) << 4) + get(r.UC_X86_REG_IP) != END:
        raise RuntimeError(f'1021C stopped at {get(r.UC_X86_REG_CS):X}:{get(r.UC_X86_REG_IP):X}')
    if take(1) != b'\1':
        raise ValueError('intro_prologue failed')
    compare('10292', b'F')
    if trace.read(1):
        raise ValueError('probe wrote extra bytes')
    if len(points) != 20:
        raise ValueError(f'reached only {points}')
    return len(points)


if __name__ == '__main__':
    count = check(sys.argv[1] if len(sys.argv) > 1 else 'build/Release/prologue_probe.exe')
    print(f'Matched DOS 1021C through 1029D at {count} points: 8 narrator cues, the state after 8 '
          '4,000-tick waits, XPLAIN9, the sky start and end and 10292, scene page, front page and DAC')
