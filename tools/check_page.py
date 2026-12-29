"""Compare the page transfers of tools/page_probe.c with CD 3.7 and DNVGA.

The DOS routines run unmodified with their DNVGA calls through the 38B5
vector table: 1C43E, 1C443 and 1C446 restore from the DBDE backdrop,
1C46F copies from the DC32 scratch page, 1C474 and 1C477 save into the
backdrop, 1C412 saves the DBDA screen, 1C4ED and 1C4DD (with 1DBB2)
present the back page and 1C7D4 copies a front intersection. 1C1F4
returns the ES:SI header of every ICONES sprite the C finds. 1C370
tiles an ICONES sprite over a rectangle of the back page through the
DNVGA clip (38D9), draw (38C9) and copy (3931) entries, and 18FD1 fills
rect 1BE2 two rows higher in colour 18F2 on the DBDA page (its 1BEA and
1BEE caption item writes are made by the text.c 18F28 setup in C, so
only the page and the restored 1BE4 are compared here). 11797,
the panel overlay of 1C517, must not be reached: the probe opens the
panel (227D) whenever its bounds would draw it."""
from hashlib import sha256
from io import BytesIO
from pathlib import Path
from struct import pack, unpack
from subprocess import check_output
import sys

from unicorn import Uc, UC_ARCH_X86, UC_HOOK_CODE, UC_MODE_16
from unicorn import x86_const as reg
from check_save import EXE, DIGEST

CS, DS, VGA = 0x10000, 0x20000, 0x40000
PAGE = 64000
# DBD6 back, DBD8 front, DBDE backdrop, DC32 scratch and DBDA screen.
SEGMENTS = (0x5000, 0x6000, 0x7000, 0x8000, 0x9000)
CLIP, RECT, PANEL, SHEET = 0xd834, 0xf000, 0x11797, 0xa0000
NAMES = ("1C43E", "1C443", "1C446", "1C46F", "1C474", "1C477", "1C412",
         "1C4ED", "1C4DD", "1C7D4", "1C1F4", "1C370", "18FD1")


def check(probe):
    exe = EXE.read_bytes()
    if sha256(exe).hexdigest() != DIGEST:
        raise ValueError("Expected DNCDPRG.EXE CD 3.7")
    trace = BytesIO(check_output([Path(probe).resolve()], cwd=EXE.parents[1]))

    def take(n):
        data = trace.read(n)
        if len(data) != n:
            raise ValueError("Truncated page trace")
        return data

    def word():
        return unpack("<H", take(2))[0]

    driver = take(word())
    pages = [take(PAGE) for _ in SEGMENTS]
    icons = take(word())
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    write, read = cpu.mem_write, cpu.mem_read
    write(CS, exe[0x200:0xf6b0])
    write(DS, exe[0xf6b0:0x1336c])
    write(VGA + 0x100, driver)
    write(VGA + 0x1a1, bytes(3))
    for i in range(48):
        write(DS + 0x38b5 + 4*i, pack("<HH", 0x100 + 3*i, VGA // 16))
    for offset, segment in zip((0xdbd6, 0xdbd8, 0xdbde, 0xdc32, 0xdbda), SEGMENTS):
        write(DS + offset, pack("<H", segment))
    write(SHEET, icons)
    write(DS + 0xdbb0, icons[:2] + pack("<H", SHEET // 16))
    hidden = []

    def panel(uc, address, size, data):
        raise ValueError("1C517 reached the panel overlay")

    def cursor(uc, address, size, data):
        hidden.append(address)

    cpu.hook_add(UC_HOOK_CODE, panel, begin=PANEL, end=PANEL)
    cpu.hook_add(UC_HOOK_CODE, cursor, begin=0x1dbb2, end=0x1dbb2)

    def call(address, **regs):
        for r, segment in (("CS", CS), ("DS", DS), ("SS", DS), ("ES", DS)):
            cpu.reg_write(getattr(reg, f"UC_X86_REG_{r}"), segment // 16)
        for name, value in regs.items():
            cpu.reg_write(getattr(reg, f"UC_X86_REG_{name.upper()}"), value)
        cpu.reg_write(reg.UC_X86_REG_SP, 0xfffc)
        write(DS + 0xfffc, pack("<H", 0xf400))
        cpu.emu_start(address, CS + 0xf400, count=2000000)
        if cpu.reg_read(reg.UC_X86_REG_IP) != 0xf400:
            raise RuntimeError(f"DOS {address:X} did not return")

    counts = [0]*len(NAMES)
    shown = 0
    while op := trace.read(1):
        op = op[0]
        rect, clip = take(8), take(8)
        opening = take(1)
        handlers, pointer_y = word(), word()
        visible = take(1)
        for segment, page in zip(SEGMENTS, pages):
            write(segment*16, page)
        write(DS + RECT, rect)
        write(DS + 0xf010, clip)
        write(DS + CLIP, rect)
        write(DS + 0x227d, opening)
        write(DS + 0x2570, pack("<H", handlers))
        write(DS + 0xdc38, pack("<H", pointer_y))
        write(DS + 0xdc46, visible)
        hidden.clear()
        out = SEGMENTS[0]
        if op == 0:
            call(0x1c43e)
        elif op == 1:
            call(0x1c443)
        elif op == 2:
            call(0x1c446, si=RECT)
        elif op == 3:
            call(0x1c46f, si=RECT)
        elif op == 4:
            call(0x1c474)
            out = SEGMENTS[2]
        elif op == 5:
            call(0x1c477, si=RECT)
            out = SEGMENTS[2]
        elif op == 6:
            call(0x1c412)
            out = SEGMENTS[2]
        elif op == 7:
            call(0x1c4ed)
            out = SEGMENTS[1]
        elif op == 8:
            call(0x1c4dd)
            out = SEGMENTS[1]
            shown += bool(hidden)
        elif op == 9:
            call(0x1c7d4, si=RECT, di=0xf010)
        elif op == 11:
            index = word()
            tile = take(8)
            write(DS + RECT, tile)
            call(0x1c370, ax=index, si=RECT, es=SEGMENTS[0])
        elif op == 12:
            y, height = word(), word()
            write(DS + 0x1be2, pack("<4H", 78, y, 231, y + height))
            call(0x18fd1)
            if unpack("<H", read(DS + 0x1be4, 2))[0] != y:
                raise ValueError("18FD1 did not restore 1BE4")
            out = SEGMENTS[4]
        else:
            index, offset = word(), word()
            call(0x1c1f4, ax=index)
            si, es = cpu.reg_read(reg.UC_X86_REG_SI), cpu.reg_read(reg.UC_X86_REG_ES)
            if offset == 0xffff or (si, es) != (offset, SHEET // 16):
                raise ValueError(f"1C1F4 sprite {index}: DOS {es:x}:{si:x} C {offset:x}")
        dos = bytes(read(out*16, PAGE)) if op != 10 else pages[0]
        dos = dos + bytes(read(DS + 0xdc46, 1))
        native = take(PAGE) + take(1)
        if dos != native:
            i = next(i for i, (a, b) in enumerate(zip(dos, native)) if a != b)
            where = "cursor counter" if i == PAGE else f"pixel {i % 320},{i // 320}"
            raise ValueError(f"{NAMES[op]} rect {rect.hex()} clip {clip.hex()} {where}: "
                             f"DOS {dos[i]} C {native[i]}")
        counts[op] += 1
    if not all(counts) or not shown:
        raise ValueError(f"Incomplete page coverage {counts} {shown}")
    print(f"Matched {sum(counts)} page transfers over {len(NAMES)} routines "
          f"({shown} with 1DBB2 hiding the cursor)")


if __name__ == "__main__":
    check(sys.argv[1] if len(sys.argv) > 1 else "build/Release/page_probe.exe")
