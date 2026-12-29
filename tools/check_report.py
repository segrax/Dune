"""Compare the report closes of tools/report_probe.c with the CD code.

Each native case brings DS:0000..3CBB, DCE4..DCE8, the drawn rows and the
session fields 46D8..47BA. DOS runs the whole entry: 18770 (1878C, 1D338
unwinding into 18751, 169A3 and 17B58 with 11EBE and 1121F), 18763 with
46F3 clear, 17B36 (18770, 15F79, 179DE) and 186CC with [28] clear, which
reaches 186B8. draw_command_row (1D48A, which keeps only its
command row rect flag 1B50+0Eh*row: 1D4B9..1D4CC), the hover 1D50F, the side panel
slide (1D239, 1D23D, 1C0D5, 1A7C2), the cursor 1C13B, the sprite and rect
leaves C58A, C6AD, C07C, C08E, the panel effect C0E8, the voice stop
A7A5 after its timer removal DA5F and the plain talk command 1D61D
(A7B4) and the presentation leaves 12FFB and 11774 are stubbed; CE7A
advances on every read. The condition scripts lie at 3000:0000 for the
reminders of 1B17A. DS:0000..3CBB, DCE4..DCE8, the drawn rows, whether
the slide 1D239 stayed unreached (the port's DCE6 is
consumed by a later play_menu_transition), the session fields and the reminder state CS:00AA and
DS:AA76 must match. 168EB returns in AL the troop chief() names, from
DS, 46EB, 4758..4769 and 476C. 18256 runs with the prospector inset
2136 (BP) and its close 824D (BX) on the menu stack and the inset redraw
1542F and the wait E3A0 stubbed and recorded: the carry against the
port's result, 4718..471D and 4738, 2136..2145 (180AC), the menu stack
21BE..21DB and DCE4..DCE8 and drawn rows (1D33A), whether 1542F ran
(the port's route changed) and E3A0's AX (32h when the route is sent)
must match."""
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

IMAGE = 0x3cbc
DRAW_ROW, HOVER, OPEN_PANELS, CURSOR = 0x1d48a, 0x1d50f, 0x1d239, 0x1c13b
STUBS = (0x1d23d, 0x1c0d5, 0x1a7c2, 0x1dbb2, 0x1dbec, 0x1c58a, 0x1c6ad, 0x1c07c,
         0x1c08e, 0x1c0e8, 0x1a7b4, 0x12ffb, 0x11774)
ENTRIES = (0x18770, 0x18763, 0x17b36, 0x186cc)
NAMES = ("18770", "18763", "17B36", "186CC")
FIELDS = ((0x46d8, "B"), (0x46eb, "B"), (0x46ef, "H"), (0x46f1, "H"), (0x46f3, "B"),
          (0x46f4, "B"), (0x46f5, "B"), (0x46f7, "B"), (0x46f8, "H"), (0x4718, "H"),
          (0x471a, "H"), (0x471c, "H"), (0x4738, "B"), (0x47ba, "H"))
FIELD_BYTES = sum(2 if f == "H" else 1 for _, f in FIELDS)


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

    def r(name):
        return cpu.reg_read(getattr(reg, "UC_X86_REG_" + name.upper()))

    rows = [0]*5
    slides = [0]

    def on_code(uc, address, size, data):
        if address == DRAW_ROW:
            row, text = r("cx") & 0xff, r("ax")
            rows[row] = text
            flags = DS + 0x1b48 + 14*row + 8
            enabled = 0x80 if text & 0x3fff and not text & 0x4000 else 0
            uc.mem_write(flags, bytes([uc.mem_read(flags, 1)[0] & 0x7f | enabled]))
        else:
            slides[0] += 1

    cpu.hook_add(UC_HOOK_CODE, on_code, begin=DRAW_ROW, end=DRAW_ROW)
    cpu.hook_add(UC_HOOK_CODE, on_code, begin=OPEN_PANELS, end=OPEN_PANELS)

    def tick(uc, access, address, size, value, data):
        t = unpack("<H", uc.mem_read(DS + 0xce7a, 2))[0]
        uc.mem_write(DS + 0xce7a, pack("<H", (t + 1) & 0xffff))

    cpu.hook_add(UC_HOOK_MEM_READ, tick, begin=DS + 0xce7a, end=DS + 0xce7b)

    def call(entry):
        put(0xfffc, "H", 0xf400)
        cpu.reg_write(reg.UC_X86_REG_SP, 0xfffc)
        cpu.emu_start(CS + entry, CS + 0xf400, count=2000000)
        if cpu.reg_read(reg.UC_X86_REG_IP) != 0xf400:
            raise ValueError(f"{entry:x} stopped at {cpu.reg_read(reg.UC_X86_REG_IP):04x}")

    def state():
        return (bytes(read(DS, IMAGE)), bytes(read(DS + 0xdce4, 5)), tuple(rows),
                b"".join(bytes(read(DS + a, 2 if f == "H" else 1)) for a, f in FIELDS),
                bytes(read(CS + 0xaa, 0xa2)), bytes(read(DS + 0xaa76, 0x11f8)))

    def native_state():
        return (take(IMAGE), take(5), unpack("<5H", take(10)), take(FIELD_BYTES),
                take(0xa2), take(0x11f8))

    def load(image, dce4, drawn, fields, history, scripts):
        write(DS, exe[0xf6b0:0x1336c])
        write(DS, image)
        write(DS + 0xdce4, dce4)
        rows[:] = drawn
        i = 0
        for a, f in FIELDS:
            n = 2 if f == "H" else 1
            write(DS + a, fields[i:i + n])
            i += n
        write(CS + 0xaa, history)
        write(DS + 0xaa76, scripts)
        put(0xaa72, "2H", 0, 0x3000)

    write(0x30000, take(unpack("<H", take(2))[0]))
    counts = [0]*len(NAMES)
    cases = 0
    while (tag := take(1)) == b"\1":
        op = take(1)[0]
        load(*native_state())
        slides[0] = 0
        put(0xdc36, "2H", 0, 0)
        put(0x3cbe, "H", 0)
        put(0x46fa, "H", 0)
        put(0x4752, "H", 0)
        put(0xdbe0, "2H", 0, 0)
        call(ENTRIES[op])
        dos = state() + (slides[0],)
        native = native_state() + (0,)
        result = take(1)[0]
        if op == 3 and result:
            raise ValueError(f"case {cases}: play_contact found a report without recruits")
        for what, d, c in zip(("DS:0000..3CBB", "DCE4..DCE8", "rows", "session fields",
                               "CS:00AA", "DS:AA76", "1D239 calls"), dos, native):
            if d != c:
                if isinstance(d, bytes):
                    i = next(i for i in range(len(d)) if d[i] != c[i])
                    where = {5: f"{0xdce4 + i:x}", FIELD_BYTES: f"field byte {i}",
                             0xa2: f"{0xaa + i:x}", 0x11f8: f"{0xaa76 + i:x}"}.get(len(d), f"{i:x}")
                    raise ValueError(f"case {cases} {NAMES[op]}: {what} first differs at "
                                     f"{where}: DOS {d[i]:02x} C {c[i]:02x}")
                raise ValueError(f"case {cases} {NAMES[op]}: {what} DOS {d} C {c}")
        counts[op] += 1
        cases += 1
    chiefs = 0
    while tag == b"\2":
        write(DS, exe[0xf6b0:0x1336c])
        write(DS, take(IMAGE))
        write(DS + 0x46eb, take(1))
        write(DS + 0x4758, take(18))
        write(DS + 0x476c, take(1))
        call(0x168eb)
        dos, native = r("al"), take(1)[0]
        if dos != native:
            raise ValueError(f"168EB case {chiefs}: DOS {dos:02x} C {native:02x}")
        chiefs += 1
        tag = take(1)
    # 18256 with the inset redraw 1542F and the wait E3A0 recorded and
    # stubbed; 180AC and 1D33A run (BP 2136, BX 824D as 181EC leaves them).
    reached = {}

    def leaf(uc, address, size, data):
        reached[address] = r("ax")

    saved = bytes(read(0x1542f, 1)), bytes(read(0x1e3a0, 1))
    write(0x1542f, b"\xc3")
    write(0x1e3a0, b"\xc3")
    hooks = [cpu.hook_add(UC_HOOK_CODE, leaf, begin=a, end=a) for a in (0x1542f, 0x1e3a0)]
    routes = [0, 0, 0]
    while tag == b"\3":
        before = native_state()
        load(*before)
        site = unpack("<H", take(2))[0]
        reached.clear()
        put(0xdc36, "2H", 0, 0)
        put(0x3cbe, "H", 0)
        put(0x46fa, "H", 0)
        put(0x4752, "H", 0)
        put(0xdbe0, "2H", 0, 0)
        cpu.reg_write(reg.UC_X86_REG_DI, site)
        cpu.reg_write(reg.UC_X86_REG_BP, 0x2136)
        cpu.reg_write(reg.UC_X86_REG_BX, 0x824d)
        call(0x18256)
        carry = r("eflags") & 1
        image, dce4, drawn, fields = state()[:4]
        n_image, n_dce4, n_drawn, n_fields = native_state()[:4]
        result = take(1)[0]
        if result == 0xff:
            raise ValueError(f"18256 case {sum(routes)}: the native inset redraw failed")
        dos = (carry, fields[12:19], image[0x2136:0x2146], image[0x21be:0x21dc], dce4, tuple(drawn),
               0x1542f in reached, reached.get(0x1e3a0))
        redrawn = n_fields[12:19] != before[3][12:19]
        native = (result, n_fields[12:19], n_image[0x2136:0x2146], n_image[0x21be:0x21dc], n_dce4,
                  tuple(n_drawn), redrawn, 0x32 if redrawn and not result else None)
        for what, d, c in zip(("carry", "4718..4738", "2136", "21BE..21DB", "DCE4..DCE8", "rows",
                               "1542F", "E3A0 AX"), dos, native):
            if d != c:
                raise ValueError(f"18256 case {sum(routes)}: {what} DOS {d} C {c}")
        routes[0 if not redrawn else 1 if carry else 2] += 1
        tag = take(1)
    for hook in hooks:
        cpu.hook_del(hook)
    write(0x1542f, saved[0])
    write(0x1e3a0, saved[1])
    if tag != b"\0" or trace.read(1):
        raise ValueError("Unexpected native output")
    print(f"Matched the report closes in {cases} cases: " +
          ", ".join(f"{n} {k}" for k, n in zip(NAMES, counts)) + f"; {chiefs} 168EB chiefs; 18256 {routes[0]} ignored, "
          f"{routes[1]} stops kept, {routes[2]} routes sent")


if __name__ == "__main__":
    check(Path(sys.argv[1]) if len(sys.argv) > 1 else Path("build/Release/report_probe.exe"))
