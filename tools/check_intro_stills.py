"""Compare the montage stills with the CD code.

Rows 10737..1076A draw INT02..INT15 and 109A5 PALAIS at the origin
through 1C2F2 (1C13E selection and palette, 1C22F), three of them and
PALAIS after 1C0AD clears the buffer. With the DNVGA driver, each row
runs over a known page and DAC, and the 320x200 page and the 768 DAC
components must equal the frame and palette that tools/intro_probe.c
draws through intro.c draw().

The sprite lists then run through 1C21B (SUNRS 1500h, BACK 1526h,
153Ah, 154Eh) and 1C32F (BACK 155Ch, clipped to the 320x152 view)
with SI on the DS table, against draw_sprite_list and
draw_clipped_sprite_list on the typed tables."""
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
VGA, PAGE, SHEET = 0x40000, 0x50000, 0x70000
RETURN = 0x1ff00                  # CS:FF00 lies in DS data, never code
LISTS = ((0x2e, 0x1500, 0x1c21b), (0x30, 0x1526, 0x1c21b), (0x30, 0x153a, 0x1c21b),
         (0x30, 0x154e, 0x1c21b), (0x30, 0x155c, 0x1c32f))
ROWS = (0x10737, 0x1073c, 0x10740, 0x10747, 0x1074b, 0x10752, 0x10756,
        0x1075a, 0x1075e, 0x10762, 0x10766, 0x1076a, 0x109a5)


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
    sheets = {id: resource() for id in (0x2e, 0x30)}
    sheets.update({id: resource() for id in range(0x56, 0x63)})
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    write, read, reg, get = cpu.mem_write, cpu.mem_read, cpu.reg_write, cpu.reg_read
    write(CS, exe[512:])
    write(VGA + 0x100, driver)
    write(VGA + 0x1a1, bytes(4))      # no retrace wait
    for i in range(48):
        write(DS + 0x38b5 + 4 * i, pack('<HH', 0x100 + 3 * i, VGA >> 4))
    write(DS + 0xdbd6, pack('<3H', *[PAGE >> 4] * 3))
    write(DS + 0xd834, pack('<4H', 0, 0, 320, 200))
    write(DS + 0x227d, b'\0')
    chosen = []

    # 1C13E finds the selected sheet resident at 7000:0000.
    def install(uc, address, size, user):
        id = get(r.UC_X86_REG_AL)
        chosen.append(id)
        write(SHEET, sheets[id] + bytes(3))
        write(DS + 0xd844 + 4 * id, sheets[id][:2] + pack('<H', SHEET >> 4))
    cpu.hook_add(UC_HOOK_CODE, install, begin=0x1c2f2, end=0x1c2f2)

    def call(address, **regs):
        reg(r.UC_X86_REG_CS, CS >> 4)
        for name in ('DS', 'ES', 'SS'):
            reg(getattr(r, 'UC_X86_REG_' + name), SEG)
        for name, value in regs.items():
            reg(getattr(r, 'UC_X86_REG_' + name), value)
        reg(r.UC_X86_REG_SP, 0xfff0)
        write(DS + 0xfff0, pack('<H', RETURN - CS))
        cpu.emu_start(address, RETURN, count=20000000)
        if (get(r.UC_X86_REG_CS) << 4) + get(r.UC_X86_REG_IP) != RETURN:
            raise RuntimeError(f'{address:X} did not return')
    for n, row in enumerate(ROWS):
        write(PAGE, bytes((i * 7 + n) & 255 for i in range(64000)))
        write(VGA + 0x5bf, bytes(v for i in range(256)
                                 for v in ((i + n) & 63, (255 - i) & 63, (i * 3) & 63)))
        write(DS + 0x2784, b'\xff\xff')
        call(row)
        if take(1) != b'\1':
            raise ValueError(f'{row:X}: draw failed in C')
        for part, dos in (('pixel', read(PAGE, 64000)), ('DAC', read(VGA + 0x5bf, 768))):
            native = take(len(dos))
            if native != dos:
                i = next(i for i, v in enumerate(dos) if native[i] != v)
                raise ValueError(f'{row:X} {part} {i}: DOS {dos[i]} C {native[i]}')
    for n, (id, table, walk) in enumerate(LISTS):
        write(SHEET, sheets[id] + bytes(3))
        write(DS + 0xd844 + 4 * id, sheets[id][:2] + pack('<H', SHEET >> 4))
        write(DS + 0x2784, b'\xff\xff')
        call(0x1c13e, AX=id)
        write(PAGE, bytes((i * 5 + n) & 255 for i in range(64000)))
        write(DS + 0xd834, pack('<4H', 0, 0, 320, 152 if walk == 0x1c32f else 200))
        call(walk, SI=table)
        if take(1) != b'\1':
            raise ValueError(f'list {table:X}: draw failed in C')
        dos, native = read(PAGE, 64000), take(64000)
        if native != dos:
            i = next(i for i, v in enumerate(dos) if native[i] != v)
            raise ValueError(f'list {table:X} pixel {i}: DOS {dos[i]} C {native[i]}')
        if dos == bytes((i * 5 + n) & 255 for i in range(64000)):
            raise ValueError(f'list {table:X} drew nothing')
    if trace.read(1):
        raise ValueError('probe wrote extra bytes')
    if chosen != list(range(0x56, 0x63)):
        raise ValueError(f'rows selected sheets {chosen}')
    print(f'Matched {len(ROWS)} montage stills with their palettes and {len(LISTS)} sprite lists')


if __name__ == '__main__':
    check(sys.argv[1] if len(sys.argv) > 1 else 'build/Release/intro_probe.exe')
