"""Compare the native map, book and globe HUDs with the CD panel routines."""
from hashlib import sha256
from io import BytesIO
from pathlib import Path
from struct import pack, unpack
from subprocess import check_output
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
from unicorn import x86_const as reg
from check_attack import CS, DS, SHEET, SCREEN, VGA, resource
from check_caption import select_font
from check_save import EXE, DIGEST

# 1D1EF draws the 24 records from 1AE4. Restore the tables from the
# executable before each case because 1D795 rewrites them.
TABLES = (0x1ae4, 0x1e6e)
LAYOUTS = ("map", "book", "globe")


def check(native):
    exe = EXE.read_bytes()
    if sha256(exe).hexdigest() != DIGEST:
        raise ValueError("Expected supplied DNCDPRG.EXE CD 3.7")
    trace = BytesIO(check_output([native.resolve()], cwd=EXE.parents[1]))
    driver = resource(trace)
    fonts = {key: resource(trace) for key in (b"DNCHAR.BIN", b"DNCHAR2.BIN")}
    icons = resource(trace)
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    write, read = cpu.mem_write, cpu.mem_read

    def put(offset, fmt, *values):
        write(DS + offset, pack("<" + fmt, *values))

    write(CS, exe[0x200:])
    write(VGA + 0x100, driver)
    write(VGA + 0x1a1, b"\0")
    put(0x2514, "2H", 0xcfec, 0xd46c)
    put(0xd834, "4H", 0, 0, 320, 200)
    put(0xdbd6, "3H", SCREEN//16, SCREEN//16, SCREEN//16)
    put(0xfffc, "H", 0xf400)
    for i in range(48):
        put(0x38b5 + 4*i, "2H", 0x100 + 3*i, VGA//16)
    for r, value in ((reg.UC_X86_REG_CS, CS//16), (reg.UC_X86_REG_DS, DS//16),
                     (reg.UC_X86_REG_SS, DS//16), (reg.UC_X86_REG_ES, DS//16)):
        cpu.reg_write(r, value)
    tables = exe[0x200 + DS - CS + TABLES[0]:0x200 + DS - CS + TABLES[1]]

    def call(entry, end=CS + 0xf400, **regs):
        for name, value in regs.items():
            cpu.reg_write(getattr(reg, "UC_X86_REG_" + name.upper()), value & 0xffff)
        cpu.reg_write(reg.UC_X86_REG_SP, 0xfffc)
        cpu.emu_start(entry, end, count=3000000)
        if cpu.reg_read(reg.UC_X86_REG_IP) != end - CS:
            raise ValueError(f"{entry:x} stopped at {cpu.reg_read(reg.UC_X86_REG_IP):04x}")

    # Supply ICONES in place of the resource manager at 1C137.
    write(SHEET, icons)
    put(0xdbb0, "2H", unpack("<H", icons[:2])[0], SHEET//16)
    if icons[:2] != b"\x02\x00":
        call(0x1c1b7, es=SHEET//16)
    write(CS + 0xc137, b"\xc3")
    select_font(cpu, fonts, 1)

    def compare(what, dos, actual, width):
        if len(actual) != len(dos):
            raise ValueError(f"{what}: incomplete native trace")
        if dos != actual:
            diff = [i for i in range(len(dos)) if dos[i] != actual[i]]
            i = diff[0]
            raise ValueError(f"{what}: {len(diff)} differences, first at "
                             f"({i % width},{i // width}) DOS {dos[i]} C {actual[i]}")

    count = 0
    while True:
        head = trace.read(6)
        if not head:
            break
        ticks, = unpack("<H", head[:2])
        layout = LAYOUTS[head[5]]
        what = f"{layout} ticks {ticks:04x} companions {head[2]},{head[3]} frame {head[4]}"
        write(DS + TABLES[0], tables)
        put(2, "H", ticks)
        write(DS + 0x1152, head[2:4])
        write(DS + 0xe8, head[4:5])
        put(0x2222, "H", 0)
        # The room HUD, as left on screen before each view opens.
        write(SCREEN, bytes(64000))
        call(0x1d1ef, si=0x1ae4)
        call(0x1d75a)
        call(0x11797, 0x117bb)
        if layout == "map":
            # 15A7B, 15A94 and 15A97.
            call(0x11797, 0x117bb)
            call(0x1d792)
            call(0x1d712)
        elif layout == "book":
            # 1AF26, 1AF29 and 1AF55.
            call(0x1d7ad)
            call(0x1d72b, si=0x1e1a)
            call(0x11797, 0x117bb)
        else:
            # 1B838, 1B83E and 1B841.
            call(0x11797, 0x117bb)
            call(0x1d7b2)
            call(0x1d72b, si=0x1dc6)
        compare(what, bytes(read(SCREEN + 152*320, 48*320)), trace.read(48*320), 320)
        compare(what + " records 1AE6", bytes(read(DS + 0x1ae6, 56)), trace.read(56), 14)
        compare(what + " direction panel 1B8E", bytes(read(DS + 0x1b8e, 84)), trace.read(84), 14)
        count += 1
    print(f"Matched {count} DOS map, book and globe HUDs including panel records")


if __name__ == "__main__":
    check(Path(sys.argv[1]) if len(sys.argv) > 1 else Path("build/Release/hud_probe.exe"))
