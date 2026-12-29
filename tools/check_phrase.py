"""Compare DOS phrase erasing with the native composed portrait page.

Each case draws a dialogue phrase over a face (troop 3 for the ticks,
otherwise the merchant) on a random room page with a separate backdrop
page: DOS 191A0, 18B11 and 1978E against native portrait_load,
portrait_phrase and portrait_present. It then erases it through one
of three paths. The first runs 48 portrait ticks with 1908C live,
then 18C8A, then 198AF. The second runs 198AF alone. The third runs
1A0F1 on a record with a random 28E7 and bit 10h, then 198AF. After
each step the full 320x200 page, D824 and the DS words 479E, 47C8,
47C3, 1BEA, 1BF8, 1C06 and 28E7 are compared. Only hardware is
stubbed (the screen clear, the DNVGA copy at 1C537 of the presents,
whose 1C517 panel animation runs, the mouse cursor, voice DMA and music
fades), and those DOS calls are counted.
"""
from collections import Counter
from hashlib import sha256
from pathlib import Path
from struct import pack, unpack
from subprocess import PIPE, Popen
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
from unicorn.x86_const import (UC_X86_REG_CS as CS, UC_X86_REG_DS as DS,
    UC_X86_REG_SS as SS, UC_X86_REG_SP as SP, UC_X86_REG_IP as IP, UC_X86_REG_SI as SI, UC_X86_REG_AX as AX)
from check_save import DIGEST, EXE
from check_caption import select_font


CODE, TABLES, VGA, SCREEN, BACKDROP = 0x10000, 0x1f4b0, 0x40000, 0x50000, 0xa0000
FACE, ICONS, RECORD = 0x60000, 0x80000, 0xfe00
# Hardware only: display clear (1C0AD, 1C0F4), the mouse cursor (1DB67,
# 1DB74, 1DBB2) and voice DMA and music fades (1A8BC, 1A9B9, 1ADE0,
# 1ADED). The timer list, 14ACA and the presents 1C4DD/1C4F0 with their
# 1C517 panel animation run; only their DNVGA copy (1C537) is skipped.
STUBS = (0x1db67, 0x1db74, 0x1dbb2, 0x1c0ad, 0x1c0f4,
         0x1a8bc, 0x1a9b9, 0x1ade0, 0x1aded)
STEPS = 48
# Branches each case set must reach: 1908C's strip blit, 18C8A's balloon
# backdrop and face redraw, the three 1A0F1 exits and 198B2's 19B8B.
BRANCHES = {0x190b8: '1908C blit', 0x18c9f: '18C8A balloon', 0x18cb5: '18C8A restore',
            0x18cc0: '18C8A face', 0x1a0fe: '1A0F1 balloon', 0x1a104: '1A0F1 erase',
            0x1a103: '1A0F1 keep', 0x19b8b: '198B2 stop'}
LABELS = ('phrase', 'tick', '18C8A', '198AF', '1A0F1')


def read_file(stream):
    return stream.read(unpack('<I', stream.read(4))[0])


def check(stream):
    exe = EXE.read_bytes()
    if sha256(exe).hexdigest() != DIGEST:
        raise ValueError("Expected DNCDPRG.EXE CD 3.7")
    driver = read_file(stream)
    fonts = {b'DNCHAR.BIN': read_file(stream), b'DNCHAR2.BIN': read_file(stream)}
    icons, merchant, troop = read_file(stream), read_file(stream), read_file(stream)
    counts = Counter()
    calls = Counter()
    while head := stream.read(1):
        case = head[0]
        mode, scenario = case & 1, case // 2 % 3
        phrase = stream.read(unpack('<H', stream.read(2))[0])
        room = stream.read(64000)
        cpu = Uc(UC_ARCH_X86, UC_MODE_16)
        cpu.mem_map(0, 0x100000)
        write, read, reg = cpu.mem_write, cpu.mem_read, cpu.reg_write

        def put(offset, fmt, *values):
            write(TABLES + offset, pack('<' + fmt, *values))

        write(CODE, exe[0x200:])
        write(VGA + 0x100, driver)
        write(VGA + 0x1a1, bytes(1))
        for i in range(48):
            put(0x38b5 + i*4, 'HH', 0x100 + i*3, VGA//16)
        # Troop 3 has appearance 14 (FRM1), the merchant 13 (SMUG).
        sheet, actor, appearance = (troop, 14, 14) if scenario == 0 else (merchant, 13, 13)
        write(FACE, sheet)
        put(0xd844 + 4*(appearance + 2), '2s H', sheet[:2], FACE//16)
        write(ICONS, icons)
        put(0xd844, '2s H', icons[:2], ICONS//16)
        put(0xdbd6, '5H', *([SCREEN//16]*4), BACKDROP//16)
        put(0xdc32, 'H', (TABLES + 0x4c60)//16)
        put(0x2514, '2H', 0xcfec, 0xd46c)
        put(0xd834, '4H', 0, 0, 320, 200)
        put(0xd824, 'H', 42)
        put(0x2784, 'H', 0xffff)
        put(0x114e, 'H', 0x100)
        put(0x100, 'B', 1)
        put(0x4756, 'H', 0x8aa)
        put(0x8aa, 'B', 3 if actor == 14 else 0)
        put(0x22a6, 'H', 0xffff)
        put(0x47c4, 'H', actor)
        for offset in (0x46eb, 0xfb, 0x227d, 0x46d9, 0xc6, 0xea):
            put(offset, 'B', 0)
        for offset in (0x1bea, 0x1bee, 0x1c06, 0x479e):
            put(offset, 'H', 0)
        put(0x46ef, 'H', 1)
        put(0x28e7, 'B', mode)
        put(0x4784, '4H', *((40, 16, 16, 16) if mode else (0, 5, 0, 1)))
        write(SCREEN, room)
        write(BACKDROP, room)
        write(TABLES + 0xa6b0, phrase.replace(b'\n', b'\r') + b'\xff')
        for addr in STUBS:
            write(addr, b'\xc3')
        write(0x1c537, b'\x90'*5)  # the DNVGA copy of 1C51E

        def count(cpu, address, size, user_data):
            calls[address] += 1
        for addr in STUBS + tuple(BRANCHES):
            cpu.hook_add(UC_HOOK_CODE, count, begin=addr, end=addr)
        reg(CS, CODE//16)
        reg(DS, TABLES//16)
        reg(SS, TABLES//16)
        select_font(cpu, fonts, 1)

        def run(addr, si=0xa6b0, ax=0):
            reg(SP, 0xfffc)
            reg(AX, ax)
            reg(SI, si)
            write(TABLES + 0xfffc, pack('<H', 0xf400))
            cpu.emu_start(addr, 0x1f400, count=3000000)
            if cpu.reg_read(IP) != 0xf400 or cpu.reg_read(CS) != CODE//16:
                raise ValueError(f'DOS {addr:x} failed to return, IP={cpu.reg_read(IP):x}')

        def compare(tag, detail=''):
            if stream.read(1) != bytes([tag]):
                raise ValueError(f'case {case}: expected {LABELS[tag]} record')
            native = stream.read(64000)
            state = stream.read(14)
            dos = bytes(read(SCREEN, 64000))
            if native != dos:
                pos = next(i for i, (a, b) in enumerate(zip(dos, native)) if a != b)
                raise ValueError(f'case {case} {LABELS[tag]}{detail} pixel {pos%320},{pos//320} '
                                 f'DOS {dos[pos]} native {native[pos]}')
            frame = unpack('<H', read(TABLES + 0x47c8, 2))[0]
            mine = (read(TABLES + 0xd824, 2) + read(TABLES + 0x479e, 2) + pack('<H', frame != 0)
                    + read(TABLES + 0x47c3, 1) + read(TABLES + 0x1bea, 2)
                    + read(TABLES + 0x1bf8, 2) + read(TABLES + 0x1c06, 2) + read(TABLES + 0x28e7, 1))
            if state != mine:
                raise ValueError(f'case {case} {LABELS[tag]}{detail} state DOS {mine.hex()} '
                                 f'native {state.hex()} (D824 479E 47C8 47C3 1BEA 1BF8 1C06 28E7)')
            counts[LABELS[tag]] += 1

        run(0x1d068)                   # large font
        run(0x191a0, ax=actor)                 # 19FF3: the speaker's sheet and margins
        run(0x18b11)
        run(0x1978e)
        compare(0)
        if scenario == 0:
            for i in range(1, STEPS + 1):
                put(0xce7a, 'H', 8*i)
                if not i % 2:
                    run(0x199be)
                compare(1, f' {i}')
            run(0x18c8a)
            compare(2)
        elif scenario == 2:
            captions, flags = stream.read(2)
            put(0x28e7, 'B', captions)
            write(TABLES + RECORD, bytes([0, 0, flags, 0]))
            run(0x1a0f1, RECORD)
            compare(4, f' 28E7={captions} flags={flags:02x}')
        run(0x198af)
        compare(3)
    if counts != Counter({'phrase': 72, 'tick': 24*STEPS, '18C8A': 24, '198AF': 72, '1A0F1': 24}):
        raise ValueError(f'incomplete phrase trace {dict(counts)}')
    if not all(calls[a] for a in BRANCHES):
        raise ValueError('missing DOS branches ' + ', '.join(n for a, n in BRANCHES.items() if not calls[a]))
    print(f"Matched {sum(counts.values())} DOS phrase pages and DS state: {counts['phrase']} phrases, "
          f"{counts['tick']} ticks through 1908C, {counts['18C8A']} 18C8A, {counts['1A0F1']} 1A0F1, "
          f"{counts['198AF']} 198AF")
    print('DOS branches: ' + ', '.join(f'{n} {calls[a]}' for a, n in BRANCHES.items()))
    print('Stubbed DOS calls: ' + ', '.join(f'{a:X} {calls[a]}' for a in sorted(STUBS) if calls[a]))


if __name__ == '__main__':
    exe = Path(sys.argv[1] if len(sys.argv) > 1 else 'build/Release/phrase_probe.exe')
    with Popen([exe.resolve()], cwd=EXE.parents[1], stdout=PIPE) as probe:
        check(probe.stdout)
    if probe.returncode:
        raise SystemExit(probe.returncode)
