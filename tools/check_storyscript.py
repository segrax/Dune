"""Compare the story script's opcodes with the CD code.

tools/storyscript_probe.c runs every scene of 128F..1391 click by click
through finale.c's advance_story_scene and writes the state before and
after each click and the events. From the same 477A, 4778, 47C4, 47A4,
DS:4, 46E0, 4776, 4774, 2220, DS:2, FB, 2A, E8, 1152, 479E, CE9D and
2788, the CD code runs 11707 advance_story_scene with the jump table at
CS:1475: 113C8, 113DB, 113E4, 1140B, 11422, 11442, 113A0, 113AA, 1148D
(1C108 runs its BP 11498 at once, then a marker records the dissolve)
and 11736 with 19901 and 1B2BE. Stubbed and recorded: 1D6FE (CF is the
probe's repeat row), 19ED5 repeat_last_voice, 12DB1 enter_location and
1C097 with BP 12DB1 (47A4 cleared, as 12DC7 does), 18C8A
erase_previous_phrase (479E cleared, as 18C8C does), 19761 with the
actor (47C4, as 19761 stores it; the scan is the dialogue's), 1978E with
47C4, 137B2 (the room without figures), 10F13 (the pair), 10FD9 per
slot (DS:2 incremented, as 10FF6 does), 1DA5F with SI and 1ADBE (the
music fade). Stubbed: the drawing and 158FA, 1C551, 19EFD, 19B8B, 1D763
and the restore's 10FA7, 1AD5E, 168EB and 1780A, which finale.c's
callers do. After a click that found a line 47A4 and 479E are the
page's, and 46E0 after 12DB1 is the room's, so neither is compared
then; 46EB bit 6 from 113A3 is not compared (finale.c passes it to
report_speech). The state and the event list must equal the probe's."""
from hashlib import sha256
from io import BytesIO
from pathlib import Path
from struct import pack, unpack
from subprocess import run as spawn
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
from unicorn import x86_const as r
from check_save import DIGEST, EXE

CS, SEG = 0x10000, 0x1f4b
DS = SEG << 4
RETURN = 0x1ff00
MARKER = 0x1ff10
FAR = 0x1ff20
SEED = 7
FIELDS = (0x477a, 0x4778, 0x47c4, 0x47a4, 0x0004, 0x46e0, 0x4776, 0x4774, 0x2220,
          0x0002, 0x00fb, 0x002a, 0x00e8, 0x1152, 0x479e, 0xce9d, 0x2788)
BYTES = {0x47a4, 0x0004, 0x46e0, 0x4774, 0x00fb, 0x002a, 0x00e8, 0xce9d, 0x2788}
DRAWN = (0x1390a, 0x1c412, 0x1c13e, 0x1c21b, 0x1c0f4, 0x1c4dd, 0x1c43e, 0x1c08e,
         0x1c07c, 0x1c551, 0x158fa, 0x19efd, 0x19b8b, 0x1d763, 0x10fa7, 0x1ad5e,
         0x168eb, 0x1780a)
STOPPED = (0x114c9, 0x1167c)


def check(probe):
    exe = EXE.read_bytes()
    if sha256(exe).hexdigest() != DIGEST:
        raise ValueError('Expected DNCDPRG.EXE CD 3.7')
    result = spawn([Path(probe).resolve(), str(SEED)], cwd=EXE.parents[1], capture_output=True)
    if result.returncode:
        raise RuntimeError(f'probe exited {result.returncode}')
    trace = BytesIO(result.stdout)

    def take(n):
        data = trace.read(n)
        if len(data) != n:
            raise ValueError('incomplete native trace')
        return data

    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    write, read, reg, get = cpu.mem_write, cpu.mem_read, cpu.reg_write, cpu.reg_read
    write(CS, exe[512:])
    write(MARKER, b'\xc3')
    write(FAR, b'\xcb')
    write(DS + 0x3949, pack('<HH', FAR - CS, CS >> 4))
    sim = {}

    def word(at):
        return unpack('<H', read(DS + at, 2))[0]

    def put(at, value):
        if at in BYTES:
            write(DS + at, bytes([value & 0xff]))
        else:
            write(DS + at, pack('<H', value))

    def event(kind, value=0):
        sim['events'].append((ord(kind), value))

    def hook(addr, action):
        cpu.hook_add(UC_HOOK_CODE, lambda uc, a, s, d: action(), begin=addr, end=addr)

    def stub(addr, action=None):
        write(addr, b'\xc3')
        if action:
            hook(addr, action)

    def stopped():
        raise RuntimeError(f'reached {(get(r.UC_X86_REG_CS) << 4) + get(r.UC_X86_REG_IP):X}')

    def in_rect():
        flags = get(r.UC_X86_REG_EFLAGS) & ~1
        reg(r.UC_X86_REG_EFLAGS, flags | sim['row'])

    def enter():
        event('L')
        put(0x47a4, 0)

    def redraw():
        if get(r.UC_X86_REG_BP) != 0x2db1:
            raise ValueError(f'1C097 with BP {get(r.UC_X86_REG_BP):X}')
        enter()

    def erase():
        event('e')
        put(0x479e, 0)

    def scan():
        actor = get(r.UC_X86_REG_AX)
        event('D', actor)
        put(0x47c4, actor)

    def time_slot():
        if get(r.UC_X86_REG_CX) != 1:
            raise ValueError(f'10FD9 with CX {get(r.UC_X86_REG_CX)}')
        event('T')
        put(0x0002, word(0x0002) + 1)

    def dissolve():
        # 1C108 draws BP into the back buffer, then dissolves to it.
        al, bp = get(r.UC_X86_REG_AX) & 0xff, get(r.UC_X86_REG_BP)
        if bp != 0x1498:
            raise ValueError(f'1C108 with BP {bp:X}')
        sim['dissolve'] = al
        sp = get(r.UC_X86_REG_SP) - 2
        write(DS + sp, pack('<H', MARKER - CS))
        reg(r.UC_X86_REG_SP, sp)
        reg(r.UC_X86_REG_IP, bp)

    stub(0x1d6fe, in_rect)
    stub(0x19ed5, lambda: event('R'))
    stub(0x12db1, enter)
    stub(0x1c097, redraw)
    stub(0x18c8a, erase)
    stub(0x19761, scan)
    stub(0x1978e, lambda: event('F', word(0x47c4)))
    stub(0x137b2, lambda: event('K'))
    stub(0x10f13, lambda: event('Q'))
    stub(0x10fd9, time_slot)
    stub(0x1da5f, lambda: event('X', get(r.UC_X86_REG_SI)))
    stub(0x1adbe, lambda: event('M'))
    hook(0x1c108, dissolve)
    hook(MARKER, lambda: event('W', sim['dissolve']))
    for addr in DRAWN:
        stub(addr)
    for addr in STOPPED:
        hook(addr, stopped)

    def state():
        return unpack(f'<{len(FIELDS)}H', take(2 * len(FIELDS)))

    def dump():
        return tuple(read(DS + at, 1)[0] if at in BYTES else word(at) for at in FIELDS)

    clicks = lines = 0
    seen = set()
    while take(1)[0]:
        before = state()
        for at, value in zip(FIELDS, before):
            put(at, value)
        sim.update(row=take(1)[0], events=[])
        found = take(1)[0]
        after = state()
        events = [unpack('<BH', take(3)) for _ in range(take(1)[0])]
        seen.add(read(CS + before[0], 1)[0])
        reg(r.UC_X86_REG_CS, CS >> 4)
        for name in ('DS', 'ES', 'SS'):
            reg(getattr(r, 'UC_X86_REG_' + name), SEG)
        reg(r.UC_X86_REG_SP, 0xfff0)
        write(DS + 0xfff0, pack('<H', RETURN - CS))
        cpu.emu_start(0x11707, RETURN, count=200000)
        if (get(r.UC_X86_REG_CS) << 4) + get(r.UC_X86_REG_IP) != RETURN:
            raise RuntimeError(f'click {clicks}: 11707 did not return')
        dos = list(dump())
        native = list(after)
        skip = {0x47a4, 0x479e} if found else set()
        if any(kind == ord('L') for kind, _ in events):
            skip.add(0x46e0)
        for i, at in enumerate(FIELDS):
            if at in skip:
                dos[i] = native[i] = None
        where = f'click {clicks} (477A {before[0]:X})'
        if dos != native:
            raise ValueError(f'{where}: DOS {[f"{v:X}" if v is not None else "-" for v in dos]} '
                             f'C {[f"{v:X}" if v is not None else "-" for v in native]}')
        if sim['events'] != events:
            raise ValueError(f'{where}: DOS events {sim["events"]} C {events}')
        clicks += 1
        lines += found
    if trace.read(1):
        raise ValueError('probe wrote extra bytes')
    print(f'Matched DOS 11707 in {clicks} story script clicks ({lines} with a line, '
          f'opcodes {" ".join(f"{op:02X}" for op in sorted(seen))}) against advance_story_scene')


if __name__ == '__main__':
    check(sys.argv[1] if len(sys.argv) > 1 else 'build/Release/storyscript_probe.exe')
