"""Compare the save slots of tools/saves_probe.c with the CD code.

The probe writes its logs to a temporary folder; DOS gets its own files
through an INT 21h hook (3Ch create, 3Dh open, 3Fh read, 40h write, 42h
seek, 3Eh close). Each case loads the native world into DS, the script
at AA76, the history at CS:00AA and the map at segment 4000h (DCFE),
with the command bank at 47AC kept from case to case like DOS keeps its
labels. draw_command_row (1D48A) records its rows; the hover, the panel
slide, the direction panel pixels (1D741, 1D1F2, matched by check_hud.py),
the cursor (1DBB2), the wait (1DDB0), the clock (11A0F, compared by
check_clock.py), the music fade (1ADBE) and enter_location (12DB1)
are stubbed. 1F11C ensure_arena_space runs with arena 5000h.

1B28C show_save_menu and 1B29E show_load_menu (1B30F read_save_header,
1B2C4 label_save_slot): the menu tables and stack, DCE4..DCE8, the
drawn rows, 2788 and the row labels. 1B35A save_slot (1B2CD, 1B389
write_save_slot): the same plus the rows it draws and the bytes written
against the native log. 1B389 alone for logs 3 and 4. 1B3B0
load_save_slot: DS:0000..3CBB, the script, the history and the map."""
from hashlib import sha256
from io import BytesIO
from pathlib import Path
from struct import pack, unpack
from subprocess import check_output
from tempfile import TemporaryDirectory
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE, UC_HOOK_MEM_READ, UC_HOOK_INTR
from unicorn import x86_const as reg
from check_attack import CS, DS
from check_save import EXE, DIGEST

MAP, ARENA, BANK = 0x40000, 0x50000, 0x60000
MAP_BYTES = 0xc5f9
MENUS, MENUS_END = 0x1f0e, 0x21dc
DRAW_ROW, HOVER, OPEN_PANELS = 0x1d48a, 0x1d50f, 0x1d239
STUBS = (0x1d23d, 0x1c0d5, 0x1a7c2, 0x1dbb2, 0x1dbec, 0x1ad5e,
         0x1ddb0, 0x11a0f, 0x1adbe, 0x12db1, 0x1d741, 0x1d1f2)
NAMES = ("1B28C", "1B28C", "1B29E", "1B35A", "1B35A", "1B35A", "1B389",
         "1B3B0", "1B3B0", "1B3B0")


def check(native):
    exe = EXE.read_bytes()
    if sha256(exe).hexdigest() != DIGEST:
        raise ValueError("Expected supplied DNCDPRG.EXE CD 3.7")
    with TemporaryDirectory() as folder:
        trace = BytesIO(check_output([native.resolve(), folder], cwd=EXE.parents[1]))
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    write, read = cpu.mem_write, cpu.mem_read
    write(CS, exe[0x200:])
    for stub in STUBS + (DRAW_ROW, HOVER, OPEN_PANELS):
        write(stub, b"\xc3")

    def put(offset, fmt, *values):
        write(DS + offset, pack("<" + fmt, *values))

    def take(n):
        data = trace.read(n)
        if len(data) != n:
            raise ValueError("incomplete native trace")
        return data

    def word():
        return unpack("<H", take(2))[0]

    def block():
        low, high = word(), word()
        return take(low | high << 16)

    def r(name):
        return cpu.reg_read(getattr(reg, "UC_X86_REG_" + name.upper()))

    def w(name, value):
        cpu.reg_write(getattr(reg, "UC_X86_REG_" + name.upper()), value)

    bank = block()
    write(BANK, bank)
    write(MAP, take(MAP_BYTES))

    rows = [0]*5
    drawn = []

    def on_row(uc, address, size, data):
        rows[r("cx") & 0xff] = r("ax")
        drawn.append((r("cx") & 0xff, r("ax")))

    cpu.hook_add(UC_HOOK_CODE, on_row, begin=DRAW_ROW, end=DRAW_ROW)

    def tick(uc, access, address, size, value, data):
        t = unpack("<H", uc.mem_read(DS + 0xce7a, 2))[0]
        uc.mem_write(DS + 0xce7a, pack("<H", (t + 1) & 0xffff))

    cpu.hook_add(UC_HOOK_MEM_READ, tick, begin=DS + 0xce7a, end=DS + 0xce7b)

    files, handles = {}, {}

    def name_at(segment, offset):
        at = segment*16 + offset
        text = bytes(read(at, 80))
        return text[:text.index(0)].decode("ascii").lower()

    def dos(uc, number, data):
        if number != 0x21:
            raise ValueError(f"INT {number:02x}")
        ax, bx, cx, dx = r("ax"), r("bx"), r("cx"), r("dx")
        ah, carry, result = ax >> 8, 0, ax
        if ah == 0x3c:
            files[name_at(r("ds"), dx)] = bytearray()
            handle = 5 + len(handles)
            handles[handle] = [name_at(r("ds"), dx), 0]
            result = handle
        elif ah == 0x3d:
            name = name_at(r("ds"), dx)
            if name in files:
                handle = 5 + len(handles)
                handles[handle] = [name, 0]
                result = handle
            else:
                carry, result = 1, 2
        elif ah in (0x3f, 0x40):
            name, position = handles[bx]
            at = r("ds")*16 + dx
            if ah == 0x3f:
                chunk = files[name][position:position + cx]
                write(at, bytes(chunk))
            else:
                chunk = read(at, cx)
                files[name][position:position + cx] = chunk
            handles[bx][1] += len(chunk)
            result = len(chunk)
        elif ah == 0x42:
            name, position = handles[bx]
            base = (0, position, len(files[name]))[ax & 0xff]
            position = base + (cx << 16 | dx)
            handles[bx][1] = position
            result = position & 0xffff
            w("dx", position >> 16)
        elif ah == 0x3e:
            del handles[bx]
        else:
            raise ValueError(f"INT 21h function {ah:02x}")
        w("ax", result)
        w("eflags", r("eflags") & ~1 | carry)

    cpu.hook_add(UC_HOOK_INTR, dos)

    def call(entry, **regs):
        for name, value in (("cs", CS//16), ("ds", DS//16), ("ss", DS//16), ("es", DS//16)):
            w(name, value)
        for name, value in regs.items():
            w(name, value & 0xffff)
        put(0xfffc, "H", 0xf400)
        w("sp", 0xfffc)
        cpu.emu_start(CS + entry, CS + 0xf400, count=20000000)
        if r("ip") != 0xf400:
            raise ValueError(f"{entry:x} stopped at {r('ip'):04x}")

    def world():
        return (take(0x3cbc), take(5), unpack("<5H", take(10)), take(0x11f8), take(0xa2))

    def labels():
        found = []
        count = unpack("<H", bank[:2])[0] // 2
        for phrase in (0x10f, 0x110, 0x111, 0x112):
            start = unpack("<H", bank[2*(phrase-1):2*phrase])[0] if phrase <= count else 0
            text = bytes(read(BANK + start, 128))
            found.append(text[:text.index(0xff)])
        return found

    def compare(case, what, d, c, base=0):
        if d != c:
            if isinstance(d, (bytes, bytearray)) and len(d) == len(c):
                i = next(i for i in range(len(d)) if d[i] != c[i])
                raise ValueError(f"case {case} {what} differs at {base + i:x}: "
                                 f"DOS {d[i]:02x} C {c[i]:02x}")
            raise ValueError(f"case {case} {what}: DOS {d!r} C {c!r}")

    counts = [0]*len(NAMES)
    cases = changed = 0
    while (tag := take(1)) == b"\1":
        for _ in range(word()):
            cell = word()
            write(MAP + cell, take(1))
        ds, runtime, menu, script, history = world()
        write(DS, exe[0xf6b0:0x1336c])
        write(DS, ds)
        write(DS + 0xdce4, runtime)
        write(DS + 0xaa76, script)
        write(CS + 0xaa, history)
        rows[:] = menu
        put(0xdc36, "2H", 0, 0)
        put(0x47ac, "2H", 0, BANK//16)
        put(0xdcfe, "2H", 0x62fc, MAP//16)
        put(0x39b7, "2H", 0, ARENA//16)
        put(0xce68, "H", 0xffff)
        op, row = take(1)[0], take(1)[0]
        drawn.clear()
        if op < 2:
            call(0x1b28c)
        elif op == 2:
            call(0x1b29e)
        elif op < 6:
            call(0x1b28c)
            text = unpack("<H", read(DS + 0x207c + 4*row, 2))[0]
            del drawn[:]
            call(0x1b35a, ax=text, cx=row)
            saved, row_text = take(1)[0], word()
            compare(cases, "row text", text, row_text)
            compare(cases, "rows drawn", drawn[:2], [(row, row_text), (4, 0x113 if saved else 0x114)])
        elif op == 6:
            call(0x1b389, cx=row)
            compare(cases, "1B389 carry", r("eflags") & 1, int(not take(1)[0]))
        else:
            call(0x1b29e)
            call(0x1b3b0, cx=row)
        write(DS + 0x39b7, ds[0x39b7:0x39bb])
        native = (take(MENUS_END - MENUS), take(5), unpack("<5H", take(10)), take(1))
        dos_menu = (bytes(read(DS + MENUS, MENUS_END - MENUS)), bytes(read(DS + 0xdce4, 5)),
                    tuple(rows), bytes(read(DS + 0x2788, 1)))
        for what, d, c in zip(("tables and stack", "DCE4..DCE8", "rows", "2788"), dos_menu, native):
            compare(f"{cases} {NAMES[op]} row {row}", what, d, c, MENUS if what[0] == "t" else 0)
        read_flag = take(1)[0]
        native_labels = [take(take(1)[0]) for _ in range(4)]
        if read_flag:
            # Rows 3 and 4 are read only once a load menu has been shown.
            for i, (d, c) in enumerate(zip(labels(), native_labels)):
                if not c:
                    continue
                compare(f"{cases} {NAMES[op]} row {row}", f"label {i + 1}", d, c)
        if 3 <= op < 7:
            log = block()
            if len(log) < 6:
                raise ValueError(f"case {cases}: no native log")
            compare(f"{cases} {NAMES[op]} row {row}", "log", bytes(files.get(f"dune37s{row + 1}.sav", b"")), log)
        if op >= 7:
            after = world()
            changed += after[0][:0x1261] != ds[:0x1261] or after[3] != script
            # The path 1F2FC builds at 3826 from 38A8 (digit 38AF) is native.
            write(DS + 0x3826, ds[0x3826:0x3836])
            write(DS + 0x38af, ds[0x38af:0x38b0])
            # The command row flags (1B48..1B8D) belong to the stubbed 1D48A.
            write(DS + 0x1b48, after[0][0x1b48:0x1b8e])
            dos_after = (bytes(read(DS, 0x3cbc)), bytes(read(DS + 0xdce4, 5)), tuple(rows),
                         bytes(read(DS + 0xaa76, 0x11f8)), bytes(read(CS + 0xaa, 0xa2)))
            for what, d, c in zip(("DS", "DCE4..DCE8", "rows", "script", "history"), dos_after, after):
                compare(f"{cases} {NAMES[op]} row {row}", what, d, c,
                        {"script": 0xaa76, "history": 0xaa}.get(what, 0))
            compare(f"{cases} {NAMES[op]} row {row}", "map", bytes(read(MAP, MAP_BYTES)), take(MAP_BYTES))
        counts[op] += 1
        cases += 1
    sightings = found = 0
    if tag == b"\2":
        tablat = take(99*8)
        write(MAP, take(MAP_BYTES))
        while take(1) == b"\1":
            ds, runtime, menu, script, history = world()
            write(DS, exe[0xf6b0:0x1336c])
            write(DS, ds)
            write(DS + 0xdce4, runtime)
            write(DS + 0xaa76, script)
            write(CS + 0xaa, history)
            write(DS + 0x4948, tablat)
            rows[:] = menu
            put(0xdc36, "2H", 0, 0)
            put(0xdcfe, "2H", 0x62fc, MAP//16)
            call(0x140f9)
            found += take(1)[0]
            after = world()
            write(DS + 0x1b48, after[0][0x1b48:0x1b8e])
            dos_after = (bytes(read(DS, 0x3cbc)), bytes(read(DS + 0xdce4, 5)), tuple(rows))
            for what, d, c in zip(("DS", "DCE4..DCE8", "rows"), dos_after, after):
                compare(f"{sightings} 140F9", what, d, c)
            sightings += 1
        tag = take(1)
    if tag != b"\0" or trace.read(1):
        raise ValueError("Unexpected native output")
    total = {}
    for name, n in zip(NAMES, counts):
        total[name] = total.get(name, 0) + n
    print(f"Matched the save slots in {cases} cases: " +
          ", ".join(f"{n} {k}" for k, n in total.items()) + f"; {len(files)} logs, {changed} loads changed the world; "
          f"{sightings} 140F9 scans, {found} sightings")


if __name__ == "__main__":
    check(Path(sys.argv[1]) if len(sys.argv) > 1 else Path("build/Release/saves_probe.exe"))
