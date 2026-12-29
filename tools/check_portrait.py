"""Compare the merchant's raised gesture panels with CD 19908..19B8B.

Each scenario queues a price row (command 57) as 1A25B leaves it, runs the silent timer at 199DA, lowers the panel through
19B49 and aligns to the eight-frame boundary with 19985. The frame lists
at 4608h are drawn through DNVGA, as in check_dos.py.
"""
from hashlib import sha256
from io import BytesIO
from pathlib import Path
from struct import pack, unpack
from subprocess import check_output
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
from unicorn.x86_const import (UC_X86_REG_AX as AX, UC_X86_REG_BX as BX,
    UC_X86_REG_DX as DX, UC_X86_REG_CS as CS, UC_X86_REG_DS as DS,
    UC_X86_REG_ES as ES, UC_X86_REG_SS as SS, UC_X86_REG_SP as SP,
    UC_X86_REG_IP as IP)
from check_save import DIGEST, EXE

GESTURES = 0x1984  # 10-byte rows: phrase, command, x, y, ink/paper
TICKS = 160


def check(probe):
    exe = EXE.read_bytes()
    if sha256(exe).hexdigest() != DIGEST:
        raise ValueError("Expected DNCDPRG.EXE CD 3.7")
    data = BytesIO(check_output([Path(probe).resolve()], cwd=EXE.parents[1]))
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    write, read, reg = cpu.mem_write, cpu.mem_read, cpu.reg_write
    write(0x10000, exe[512:0xf6b0])
    reg(SS, 0x2000)

    def run(addr, ds=0x2000, es=0x3000, limit=3000000):
        reg(CS, addr >> 16 << 12)
        reg(DS, ds)
        reg(ES, es)
        reg(SP, 0xfff0)
        write(0x2fff0, pack('<HH', 0xf400, 0x1000))
        cpu.emu_start(addr, 0x1f400, count=limit)
        if cpu.reg_read(IP) != 0xf400 or cpu.reg_read(CS) != 0x1000:
            raise RuntimeError(f'{addr:X} failed to return, IP={cpu.reg_read(IP):X}')

    def compare(label, expected):
        actual = data.read(len(expected))
        if actual != expected:
            k = next((i for i, (a, b) in enumerate(zip(actual, expected)) if a != b), len(actual))
            raise ValueError(f'{label} byte {k}: C={actual[k:k+8].hex()} DOS={expected[k:k+8].hex()}')

    def word():
        return unpack('<H', data.read(2))[0]

    driver = data.read(unpack('<I', data.read(4))[0])
    face = data.read(unpack('<I', data.read(4))[0])

    def fw(at):
        return int.from_bytes(face[at:at+2], 'little')

    table = fw(0)
    desc = table + fw(table + fw(table) - 2)
    x, y = unpack('<2H', face[desc+4:desc+8])
    sequences = desc + 12 + fw(desc+12)

    def snapshot():
        count, = unpack('<H', read(0x24608, 2))
        return bytes(read(0x24608, 2 + 3*count))

    def draw(parts):
        write(0x50000, bytes(64000))
        for i in range(unpack('<H', parts[:2])[0]):
            part, dx, dy = parts[2+3*i:5+3*i]
            reg(AX, part-1)
            reg(DX, x+dx)
            reg(BX, y+dy)
            run(0x1c30d, es=0x5000)
        return bytes(read(0x50000, 320*152))

    total = 0
    for _ in range(data.read(1)[0]):
        write(0x20000, exe[0xf6b0:0x1336c])
        # DNVGA at its COM origin, with the 38B5h jump table pointing at it.
        write(0x40100, driver)
        write(0x401a1, bytes(1))
        for i in range(48):
            write(0x238b5 + 4*i, pack('<HH', 0x100 + 3*i, 0x4000))
        write(0x2dbda, pack('<H', 0x5000))
        write(0x2d834, pack('<4H', 0, 0, 320, 152))
        # Bypass resource re-selection, dirty rectangles and presentation.
        write(0x19197, b'\xc3')
        write(0x19bb4, b'\xc3')
        write(0x19a05, b'\xc3')
        # 1E353 calls BP and then waits 12 ticks. Keep only the call.
        write(0x1e353, b'\xff\xd5\xc3')
        write(0x2d824, pack('<H', 42))
        write(0x200f0, bytes(2))
        write(0x2478c, bytes(1))
        write(0x247c3, bytes(1))
        write(0x60000, face)
        write(0x2dbb0, pack('<HH', table, 0x6000))
        row, variant = data.read(2)
        phrase, price, debt = word(), word(), word()
        at = GESTURES + 10*row
        if unpack('<H', read(0x20000+at, 2))[0] != phrase:
            raise ValueError(f'row {row} phrase {phrase:X} differs from DOS')
        command, = unpack('<H', read(0x20000+at+2, 2))
        write(0x2009d, bytes([price & 255]))
        write(0x20020, pack('<H', debt))
        # 1A25B with 47D0h=variant+1 already set by the merchant's face.
        high = (0x10 if command == 0x38 else 0x0a) + 4*variant + 2
        write(0x247e1, pack('<BBxH', 1, high, at+2))
        write(0x247c4, pack('<6HB', 13, 1, 0, sequences, desc+14, 0, variant+1))
        run(0x19908)
        screen = bytes(320*152)
        label = f'merchant {variant} row {row} command {command}'
        for tick in range(1, TICKS+1):
            run(0x199da)
            compare(f'{label} tick {tick} seed', bytes(read(0x2d824, 2)))
            compare(f'{label} tick {tick} gesture', bytes(read(0x247e1, 2)))
            # 19CA6 stops the dirty rectangle at line 76 under a raised panel.
            full = draw(snapshot())
            if read(0x247e1, 1)[0] == 0x80:
                screen = full[:320*76] + screen[320*76:]
            else:
                screen = full
            compare(f'{label} tick {tick}', screen)
        # 19B78 follows each 199F6 call in the lowering loop.
        lowered = []
        hook = cpu.hook_add(UC_HOOK_CODE, lambda uc, a, s, u: lowered.append(snapshot()),
                            begin=0x19b78, end=0x19b78)
        run(0x19b49)
        cpu.hook_del(hook)
        if not lowered:
            raise ValueError(f'{label} was not raised before 19B49')
        for k, parts in enumerate(lowered):
            if data.read(1) != b'\1':
                raise ValueError(f'{label} lowering ended after {k} of {len(lowered)} frames')
            compare(f'{label} lowering {k}', draw(parts))
        if data.read(1) != b'\0':
            raise ValueError(f'{label} lowering continued past {len(lowered)} frames')
        compare(f'{label} lowered gesture', bytes(read(0x247e1, 2)))
        for _ in range(5):
            run(0x199da)
        run(0x19985)
        compare(f'{label} aligned seed', bytes(read(0x2d824, 2)))
        compare(f'{label} aligned', draw(snapshot()))
        total += TICKS + len(lowered) + 1
        print(f'{label}: {TICKS} timer ticks, {len(lowered)} lowering frames, aligned')
    if data.read(1):
        raise ValueError('unread probe output')
    print(f'{total} merchant gesture frames with gesture and random states matched')


if __name__ == '__main__':
    check(sys.argv[1])
