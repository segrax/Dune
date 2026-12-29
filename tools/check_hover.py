"""Compare native command hover with CD 1D397, 1D50F, 19285 and 192C9.

Each native case brings the DS state it ran on. DOS draws the rows with
1D397 (whose tail 1D410 is 1D50F at DC36/DC38), then 1D50F runs at each
pointer position the native probe listed (1D64E at (0,0)); DCE7, the redraw and the rows
152..199 must match."""
from hashlib import sha256
from io import BytesIO
from pathlib import Path
from struct import pack, unpack
from subprocess import check_output
from zlib import crc32
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
from unicorn import x86_const as reg
from check_attack import CS, DS, SCREEN, VGA, resource
from check_caption import select_font
from check_save import EXE, DIGEST

BANK = 0x60000
WORLD, SESSION, TABLES, TABLES_END = 0x1261, 0x188, 0x1b48, 0x2200
ROWS, ROWS_SIZE = 152*320, 48*320
HIDE_CURSOR, SHOW_CURSOR = 0x1dbb2, 0x1dbec


def pattern():
    return bytes((i*7 + i//320) & 255 for i in range(64000))


def check(native):
    exe = EXE.read_bytes()
    if sha256(exe).hexdigest() != DIGEST:
        raise ValueError("Expected supplied DNCDPRG.EXE CD 3.7")
    trace = BytesIO(check_output([native.resolve()], cwd=EXE.parents[1]))
    driver = resource(trace)
    fonts = {key: resource(trace) for key in (b"DNCHAR.BIN", b"DNCHAR2.BIN")}
    bank = resource(trace)
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    write, read = cpu.mem_write, cpu.mem_read

    def put(offset, fmt, *values):
        write(DS + offset, pack("<" + fmt, *values))

    def take(n):
        data = trace.read(n)
        if len(data) != n:
            raise ValueError("incomplete native trace")
        return data

    def word():
        return unpack("<H", take(2))[0]

    write(CS, exe[0x200:])
    # The pointer is drawn by the driver; the port draws it on the display copy.
    write(HIDE_CURSOR, b"\xc3")
    write(SHOW_CURSOR, b"\xc3")
    write(VGA + 0x100, driver)
    write(VGA + 0x1a1, b"\0")
    write(BANK, bank)
    for r, value in ((reg.UC_X86_REG_CS, CS//16), (reg.UC_X86_REG_DS, DS//16),
                     (reg.UC_X86_REG_SS, DS//16), (reg.UC_X86_REG_ES, DS//16)):
        cpu.reg_write(r, value)

    def setup():
        put(0x2514, "2H", 0xcfec, 0xd46c)
        put(0xd834, "4H", 0, 0, 320, 200)
        put(0xdbd6, "3H", SCREEN//16, SCREEN//16, SCREEN//16)
        put(0xdbda, "H", SCREEN//16)
        put(0xdce6, "B", 0)
        put(0x47ac, "2H", 0, BANK//16)
        put(0xfffc, "H", 0xf400)
        for i in range(48):
            put(0x38b5 + 4*i, "2H", 0x100 + 3*i, VGA//16)
        select_font(cpu, fonts, 1)

    def call(entry, **regs):
        for name, value in regs.items():
            cpu.reg_write(getattr(reg, "UC_X86_REG_" + name.upper()), value & 0xffff)
        cpu.reg_write(reg.UC_X86_REG_SP, 0xfffc)
        cpu.emu_start(CS + entry, CS + 0xf400, count=2000000)
        if cpu.reg_read(reg.UC_X86_REG_IP) != 0xf400:
            raise ValueError(f"{entry:x} stopped at {cpu.reg_read(reg.UC_X86_REG_IP):04x}")

    def rows():
        return bytes(read(SCREEN + ROWS, ROWS_SIZE))

    def flags():
        return b"".join(bytes(read(DS + 0x1b50 + 14*i, 2)) for i in range(5))

    def compare(what, dos, actual, width=320):
        if dos != actual:
            diff = [i for i in range(len(dos)) if dos[i] != actual[i]]
            i = diff[0]
            raise ValueError(f"{what}: {len(diff)} differences, first at "
                             f"({i % width},{152 + i//width}) DOS {dos[i]} C {actual[i]}")

    cases = points = redraws = full = clears = 0
    hovered = set()
    while take(1) == b"\1":
        case = cases
        write(DS, take(WORLD))
        write(DS + 0x46d6, take(SESSION))
        write(DS + TABLES, take(TABLES_END - TABLES))
        x, y = word(), word()
        setup()
        put(0xdc36, "2H", x, y)
        write(SCREEN, pattern())
        call(0x1d397)
        state = bytes(read(DS + 0xdce4, 5))
        native = take(4)
        dos = bytes((state[0], state[1], state[3], state[4]))
        if dos != native:
            raise ValueError(f"case {case}: 1D397 DCE4/DCE5/DCE7/DCE8 DOS {dos.hex()} C {native.hex()}")
        compare(f"case {case}: 1D397 rows", rows(), take(ROWS_SIZE))
        compare(f"case {case}: 1D397 row flags", flags(), take(10), 10)
        for _ in range(word()):
            x, y = word(), word()
            blink, listed = take(2)
            changed, row = take(2)
            checksum, = unpack("<I", take(4))
            put(0x4775, "B", blink)
            before = read(DS + 0xdce7, 1)[0]
            if x or y:
                call(0x1d50f, dx=x, bx=y)
            else:
                call(0x1d64e, dx=0x1234, bx=0x5678)
                if (cpu.reg_read(reg.UC_X86_REG_DX), cpu.reg_read(reg.UC_X86_REG_BX)) != (0x1234, 0x5678):
                    raise ValueError(f"case {case}: 1D64E did not keep DX and BX")
            clears += not (x or y)
            after = read(DS + 0xdce7, 1)[0]
            where = f"case {case} at ({x},{y})"
            if after != row or (after != before) != bool(changed):
                raise ValueError(f"{where}: DCE7 DOS {before:02x}->{after:02x} C {row:02x} "
                                 f"changed {changed}")
            screen = rows()
            if listed:
                compare(f"{where}: rows", screen, take(ROWS_SIZE))
                compare(f"{where}: row flags", flags(), take(10), 10)
                full += 1
            elif crc32(screen) != checksum:
                raise ValueError(f"{where}: rows differ (CRC)")
            points += 1
            redraws += bool(changed)
            hovered.add((case, row))
        cases += 1
    if trace.read(1):
        raise ValueError("Unexpected native output")
    print(f"Matched 1D397 and 1D50F in {cases} cases at {points} pointer positions "
          f"({full} with the rows compared byte for byte), {redraws} redraws, "
          f"{len(hovered)} case/row states, {clears} through 1D64E")


if __name__ == "__main__":
    check(Path(sys.argv[1]) if len(sys.argv) > 1 else Path("build/Release/hover_probe.exe"))
