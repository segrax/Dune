"""Compare the strategy map and chief menus of tools/mapflow_probe.c with
the CD code.

Each native case brings DS:0000..3CBB, DCE4..DCE8, the drawn rows and the
fields beyond the image (4738, 46F3, 47BA, DD02, 4705..470B, 4880 and
3CBE 0). DOS runs the routine with draw_command_row (1D48A) recording its
row and text, the hover 1D50F, the side panel slide (1D239, 1D23D, 1C0D5,
1A7C2) and the cursor 1C13B stubbed; CE7A advances on every read. The
tables and stack 1F0E..21DB, DCE4..DCE8, the drawn rows, whether 1D280
slid, 47BA, CX, 4705..470B and the troop's gear [si+19] must match: 180AC,
17EFB, 17F11, 1780A (17C63, 17847, 17F27, 1D323), 1878C (17F27, 16906,
1D338) and 1B941."""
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
DRAW_ROW, HOVER, OPEN_PANELS, CURSOR = 0x1d48a, 0x1d50f, 0x1d239, 0x1c13b
STUBS = (0x1d23d, 0x1c0d5, 0x1a7c2, 0x1dbb2, 0x1dbec)
ENTRIES = (0x180ac, 0x17efb, 0x17f11, 0x1780a, 0x1878c, 0x1b941)
NAMES = ("180AC", "17EFB", "17F11", "1780A", "1878C", "1B941")


def check(native):
    exe = EXE.read_bytes()
    if sha256(exe).hexdigest() != DIGEST:
        raise ValueError("Expected supplied DNCDPRG.EXE CD 3.7")
    trace = BytesIO(check_output([native.resolve()], cwd=EXE.parents[1]))
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    write, read = cpu.mem_write, cpu.mem_read
    write(CS, exe[0x200:])
    for stub in STUBS + (DRAW_ROW, HOVER, OPEN_PANELS, CURSOR):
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
        else:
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

    if take(1) != b"\2":
        raise ValueError("expected the 4880 reciprocals")
    reciprocals = take(99*2)
    counts = [0]*len(NAMES)
    cases = 0
    while (tag := take(1)) == b"\1":
        op = take(1)[0]
        write(DS, exe[0xf6b0:0x1336c])
        write(DS, take(0x3cbc))
        write(DS + 0xdce4, take(5))
        rows[:] = unpack("<5H", take(10))
        slides[0] = 0
        write(DS + 0x4880, reciprocals)
        put(0xdc36, "2H", 0, 0)
        put(0x3cbe, "H", 0)
        troop = word()
        put(0x46f3, "B", take(1)[0])
        put(0x4738, "B", take(1)[0])
        put(0x47ba, "H", word())
        put(0xdd02, "B", take(1)[0])
        write(DS + 0x4705, take(7))
        cpu.reg_write(reg.UC_X86_REG_CX, 0x5a5a)
        call(ENTRIES[op], si=troop)
        dos = (bytes(read(DS + MENUS, MENUS_END - MENUS)), bytes(read(DS + 0xdce4, 5)),
               tuple(rows), min(slides[0], 1), unpack("<H", read(DS + 0x47ba, 2))[0],
               r("cx") if op == 0 else 0, bytes(read(DS + 0x4705, 7)),
               read(DS + troop + 0x19, 1)[0])
        native = (take(MENUS_END - MENUS), take(5), unpack("<5H", take(10)), take(1)[0],
                  word(), take(1)[0], take(7), take(1)[0])
        for what, d, c in zip(("tables and stack", "DCE4..DCE8", "rows", "slide", "47BA",
                               "CX", "4705..470B", "gear"), dos, native):
            if d != c:
                if isinstance(d, bytes):
                    i = next(i for i in range(len(d)) if d[i] != c[i])
                    base = {5: 0xdce4, 7: 0x4705}.get(len(d), MENUS)
                    raise ValueError(f"case {cases} {NAMES[op]} troop {troop:x}: {what} "
                                     f"first differs at {base + i:x}: DOS {d[i]:02x} C {c[i]:02x}")
                raise ValueError(f"case {cases} {NAMES[op]} troop {troop:x}: {what} "
                                 f"DOS {d} C {c}")
        counts[op] += 1
        cases += 1
    if tag != b"\0" or trace.read(1):
        raise ValueError("Unexpected native output")
    print(f"Matched the strategy and chief menus in {cases} cases: " +
          ", ".join(f"{n} {k}" for k, n in zip(NAMES, counts)))


if __name__ == "__main__":
    check(Path(sys.argv[1]) if len(sys.argv) > 1 else Path("build/Release/mapflow_probe.exe"))
