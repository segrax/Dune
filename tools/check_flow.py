"""Compare the command menu stack of tools/flow_probe.c with the CD code.

Each native case brings DS:0000..3CBB with DCE4..DCE8 and the drawn rows;
DOS then runs the listed routine with draw_command_row (1D48A) recording
its row and text, 1D50F (the hover, tools/check_hover.py), the side panel
slide (1D239, 1D23D, 1C0D5, 1A7C2) and the cursor stubbed. CE7A advances
on every read so the 1D280 slide ends. The tables and stack 1F0E..21DB,
DCE4..DCE8, the drawn rows, AX/BX (BP for 1D41B) and whether 1D280 slid
2943, 3810 and 2788 must match: 1D2BD, 1D2E2, 1D2EA, 1D2FD, 1D316, 1D280, 1D323, 1D32F,
1D338/1D33A, 1D36D, 1D397, 1D41B, 1D423, 1D429, 1D454, 1D617, 1D61D,
1AC7E, 1AC6E (1AD5E stubbed), 1AEAF (the driver call a RETF), 1B2B3, 1B2AA.
Then 199B2 swaps two random word spans (SI into DI, CX words)."""
from hashlib import sha256
from io import BytesIO
from pathlib import Path
from struct import pack, unpack
from subprocess import check_output
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE, UC_HOOK_MEM_READ
from unicorn import x86_const as reg
from check_attack import CS, DS
from check_save import EXE, DIGEST

MENUS, MENUS_END = 0x1f0e, 0x21dc
DRAW_ROW, HOVER, OPEN_PANELS = 0x1d48a, 0x1d50f, 0x1d239
STUBS = (0x1d23d, 0x1c0d5, 0x1a7c2, 0x1dbb2, 0x1dbec, 0x1ad5e)
DRIVER = 0xf410  # RETF for the music driver call at 1AEBD
NAMES = ("1D33A", "1D36D", "1D397", "1D2EA", "1D2E2", "1D2BD", "1D323", "1D32F",
         "1D454", "1D41B", "1D617", "1D61D", "1D316+1D280", "1D423/1D429", "1D2FD",
         "1AC7E", "1AC6E", "1AEAF", "1B2B3", "1B2AA")


def check(native):
    exe = EXE.read_bytes()
    if sha256(exe).hexdigest() != DIGEST:
        raise ValueError("Expected supplied DNCDPRG.EXE CD 3.7")
    trace = BytesIO(check_output([native.resolve()], cwd=EXE.parents[1]))
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    write, read = cpu.mem_write, cpu.mem_read
    write(CS, exe[0x200:])
    write(CS + DRIVER, b"\xcb")
    for stub in STUBS + (DRAW_ROW, HOVER, OPEN_PANELS):
        write(stub, b"\xc3")
    for r, value in ((reg.UC_X86_REG_CS, CS//16), (reg.UC_X86_REG_DS, DS//16),
                     (reg.UC_X86_REG_SS, DS//16), (reg.UC_X86_REG_ES, DS//16)):
        cpu.reg_write(r, value)

    def put(offset, fmt, *values):
        write(DS + offset, pack("<" + fmt, *values))

    def take(n):
        data = trace.read(n)
        if len(data) != n:
            raise ValueError("incomplete native trace")
        return data

    def word():
        return unpack("<H", take(2))[0]

    def r(name):
        return cpu.reg_read(getattr(reg, "UC_X86_REG_" + name.upper()))

    rows = [0]*5
    slides = [0]

    def on_code(uc, address, size, data):
        if address == DRAW_ROW:
            rows[r("cx") & 0xff] = r("ax")
        elif address == OPEN_PANELS:
            slides[0] += 1

    cpu.hook_add(UC_HOOK_CODE, on_code, begin=DRAW_ROW, end=DRAW_ROW)
    cpu.hook_add(UC_HOOK_CODE, on_code, begin=OPEN_PANELS, end=OPEN_PANELS)

    def tick(uc, access, address, size, value, data):
        t = unpack("<H", uc.mem_read(DS + 0xce7a, 2))[0]
        uc.mem_write(DS + 0xce7a, pack("<H", (t + 1) & 0xffff))

    cpu.hook_add(UC_HOOK_MEM_READ, tick, begin=DS + 0xce7a, end=DS + 0xce7b)

    def call(entry, **regs):
        for name, value in regs.items():
            cpu.reg_write(getattr(reg, "UC_X86_REG_" + name.upper()), value & 0xffff)
        put(0xfffc, "H", 0xf400)
        cpu.reg_write(reg.UC_X86_REG_SP, 0xfffc)
        cpu.emu_start(CS + entry, CS + 0xf400, count=2000000)
        if cpu.reg_read(reg.UC_X86_REG_IP) != 0xf400:
            raise ValueError(f"{entry:x} stopped at {cpu.reg_read(reg.UC_X86_REG_IP):04x}")

    counts = [0]*len(NAMES)
    cases = 0
    while (tag := take(1)) == b"\1":
        write(DS, exe[0xf6b0:0x1336c])
        write(DS, take(0x3cbc))
        write(DS + 0xdce4, take(5))
        rows[:] = unpack("<5H", take(10))
        slides[0] = 0
        put(0xdc36, "2H", 0, 0)
        op = take(1)[0]
        table, close = word(), word()
        row = take(1)[0]
        ax = bx = 0
        if op == 0:
            call(0x1d33a, bp=table, bx=close, cx=row)
        elif op == 1:
            call(0x1d36d, bp=unpack("<H", read(DS + unpack("<H", read(DS + 0x21da, 2))[0], 2))[0], cx=row)
        elif op == 2:
            call(0x1d397)
        elif op == 3:
            call(0x1d2ea)
        elif op == 4:
            call(0x1d2e2)
        elif op == 5:
            call(0x1d2bd)
        elif op == 6:
            call(0x1d323, bp=table, bx=close)
        elif op == 7:
            call(0x1d32f, bp=table, bx=close, cx=row)
        elif op == 8:
            call(0x1d454, cx=row)
            ax, bx = r("ax"), r("bx")
        elif op == 9:
            call(0x1d41b)
            ax = r("bp")
        elif op == 10:
            call(0x1d617)
        elif op == 11:
            call(0x1d61d)
        elif op == 12:
            call(0x1d316)
            call(0x1d280)
        elif op == 13:
            top = unpack("<H", read(DS + unpack("<H", read(DS + 0x21da, 2))[0], 2))[0]
            call(0x1d423 if row else 0x1d429, si=top + 1)
        elif op == 14:
            call(0x1d2fd)
        elif op == 15:
            call(0x1ac7e)
        elif op == 16:
            call(0x1ac6e)
        elif op == 17:
            put(0x3975, "2H", DRIVER, CS//16)
            call(0x1aeaf)
        elif op == 18:
            call(0x1b2b3)
        else:
            call(0x1b2aa, bp=table)
        flags = bytes(read(DS + 0x2943, 1) + read(DS + 0x3810, 1) + read(DS + 0x2788, 1))
        dos = (bytes(read(DS + MENUS, MENUS_END - MENUS)), bytes(read(DS + 0xdce4, 5)),
               tuple(rows), flags, ax, bx, min(slides[0], 1))
        native = (take(MENUS_END - MENUS), take(5), unpack("<5H", take(10)), take(3),
                  word(), word(), take(1)[0])
        for what, d, c in zip(("tables and stack", "DCE4..DCE8", "rows", "2943/3810/2788",
                               "AX", "BX", "slide"),
                              dos, native):
            if d != c:
                if isinstance(d, bytes):
                    i = next(i for i in range(len(d)) if d[i] != c[i])
                    raise ValueError(f"case {cases} {NAMES[op]} table {table:x} row {row:x}: "
                                     f"{what} first differs at {MENUS + i if len(d) > 5 else 0xdce4 + i:x}: "
                                     f"DOS {d[i]:02x} C {c[i]:02x}")
                raise ValueError(f"case {cases} {NAMES[op]} table {table:x} row {row:x}: "
                                 f"{what} DOS {d} C {c}")
        counts[op] += 1
        cases += 1
    exchanges = 0
    while tag == b"\2":
        count = take(1)[0]
        a, b = take(2*count), take(2*count)
        write(DS + 0xe000, a)
        write(DS + 0xe800, b)
        call(0x199b2, si=0xe000, di=0xe800, cx=count)
        if (bytes(read(DS + 0xe000, 2*count)), bytes(read(DS + 0xe800, 2*count))) != \
                (take(2*count), take(2*count)):
            raise ValueError(f"199B2 exchange of {count} words differs")
        exchanges += 1
        tag = take(1)
    if tag != b"\0" or trace.read(1):
        raise ValueError("Unexpected native output")
    print(f"Matched the command menu stack in {cases} cases: " +
          ", ".join(f"{n} {k}" for k, n in zip(NAMES, counts)) +
          f"; {exchanges} 199B2 exchanges")


if __name__ == "__main__":
    check(Path(sys.argv[1]) if len(sys.argv) > 1 else Path("build/Release/flow_probe.exe"))
