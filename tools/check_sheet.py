"""Compare 1C13E select_sprite_sheet of tools/sheet_probe.c with CD 3.7.

Each record runs DOS 1C13E (with 1C1AA apply_sheet_palette and 1C1BA)
by direct call. 2784, DBB4, the DA8C stamps of the eight sheets, their
D844 far pointers (table offset and a segment holding the native sheet)
and CE7B come from the native state before the call. Stubbed are the
disk callee 1F0B9 load_resource (SI logged; it returns the native sheet
at ES:0000 with its size in CX) and the DNVGA vectors 3905 (AX logged)
and 38BD (the DAC blocks at ES:DX, BX and CX in bytes, applied to a
6-bit DAC copied from the native palette). Afterwards 2784, DBB4, the
stamps, the resident offsets, DBB0/DBB2 for the selected sheet, the DAC
and the loads (1F0B9 and 3905 both once per native archive load) must
equal the C."""
from hashlib import sha256
from io import BytesIO
from pathlib import Path
from struct import pack, unpack
from subprocess import check_output
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
from unicorn import x86_const as reg
from check_save import EXE, DIGEST

CS, DS, POOL = 0x10000, 0x20000, 8
NOTIFY, DAC = 0x1f500, 0x1f510      # RETF stubs for 3905 and 38BD


def segment(id):
    return 0x3000 + 0x100*id


def check(native):
    exe = EXE.read_bytes()
    if sha256(exe).hexdigest() != DIGEST:
        raise ValueError("Expected supplied DNCDPRG.EXE CD 3.7")
    trace = BytesIO(check_output([native.resolve()], cwd=EXE.parents[1]))
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    write, read = cpu.mem_write, cpu.mem_read
    write(CS, exe[0x200:])
    write(DS, exe[0xf6b0:0x1336c])
    write(0x1f0b9, b"\xc3")
    write(NOTIFY, b"\xcb")
    write(DAC, b"\xcb")
    sheets, loads, notified, dac = [b""]*POOL, [], [], bytearray(768)

    def hook(uc, address, size, data):
        if address == 0x1f0b9:
            id = cpu.reg_read(reg.UC_X86_REG_SI)
            loads.append(id)
            write(16*segment(id), sheets[id])
            cpu.reg_write(reg.UC_X86_REG_ES, segment(id))
            cpu.reg_write(reg.UC_X86_REG_DI, 0)
            cpu.reg_write(reg.UC_X86_REG_CX, len(sheets[id]))
        elif address == NOTIFY:
            notified.append(cpu.reg_read(reg.UC_X86_REG_AX))
        else:
            at, n = cpu.reg_read(reg.UC_X86_REG_BX), cpu.reg_read(reg.UC_X86_REG_CX)
            src = 16*cpu.reg_read(reg.UC_X86_REG_ES) + cpu.reg_read(reg.UC_X86_REG_DX)
            dac[at:at+n] = read(src, n)
    for a in (0x1f0b9, NOTIFY, DAC):
        cpu.hook_add(UC_HOOK_CODE, hook, begin=a, end=a)

    def take(n):
        data = trace.read(n)
        if len(data) != n:
            raise ValueError("incomplete native trace")
        return data

    def word():
        return unpack("<H", take(2))[0]

    def put(offset, fmt, *values):
        write(DS + offset, pack("<" + fmt, *values))

    def state():
        selected, palette_sheet = word(), take(1)[0]
        sheet = [unpack("<3H", take(6)) for _ in range(POOL)]
        return selected, palette_sheet, sheet, take(768)

    cases = {"negative": 0, "same": 0, "resident": 0, "loaded": 0, "palette": 0}
    tag = take(1)
    while tag:
        if tag == b"\0":
            break
        if tag == b"\x01":
            for id in range(POOL):
                sheets[id] = take(word())
            for id in range(POOL):
                put(0xd844 + 4*id, "2H", 0, 0)
            tag = take(1)
            continue
        id, stamp = word(), word()
        selected, palette_sheet, sheet, colours = state()
        put(0x2784, "H", selected)
        put(0xdbb4, "B", palette_sheet)
        put(0xce7b, "H", stamp)
        put(0xdbb0, "2H", 0xbeef, 0xcafe)
        for i, (offset, size, used) in enumerate(sheet):
            put(0xda8c + 2*i, "H", used)
            put(0xd844 + 4*i, "2H", offset, segment(i) if size else 0)
        put(0x3905, "2H", NOTIFY & 0xffff, NOTIFY >> 4 & 0xf000)
        put(0x38bd, "2H", DAC & 0xffff, DAC >> 4 & 0xf000)
        dac[:] = colours
        loads.clear()
        notified.clear()
        for r, value in ((reg.UC_X86_REG_CS, CS//16), (reg.UC_X86_REG_DS, DS//16),
                         (reg.UC_X86_REG_SS, DS//16), (reg.UC_X86_REG_ES, DS//16),
                         (reg.UC_X86_REG_AX, id), (reg.UC_X86_REG_SP, 0xfffc)):
            cpu.reg_write(r, value)
        put(0xfffc, "H", 0xf400)
        label = f"1C13E case {sum(cases.values())} AX={id:x}"
        cpu.emu_start(0x1c13e, CS + 0xf400, count=200000)
        if cpu.reg_read(reg.UC_X86_REG_IP) != 0xf400 or cpu.reg_read(reg.UC_X86_REG_SP) != 0xfffe:
            raise ValueError(f"{label} stopped at {cpu.reg_read(reg.UC_X86_REG_IP):04x}")
        after = state()
        native_loads = list(take(take(1)[0]))
        returned, consistent = take(2)
        dos = (unpack("<H", read(DS + 0x2784, 2))[0], read(DS + 0xdbb4, 1)[0],
               [(unpack("<H", read(DS + 0xd844 + 4*i, 2))[0],
                 unpack("<H", read(DS + 0xda8c + 2*i, 2))[0]) for i in range(POOL)], bytes(dac))
        native = (after[0], after[1], [(o if s else 0, u) for o, s, u in after[2]], after[3])
        for what, a, b in zip(("2784", "DBB4", "D844/DA8C", "DAC"), dos, native):
            if a != b:
                raise ValueError(f"{label} {what} DOS {a} C {b}")
        if loads != native_loads or notified != native_loads:
            raise ValueError(f"{label} loads DOS {loads}/{notified} C {native_loads}")
        far = unpack("<2H", read(DS + 0xdbb0, 4))
        if id >= 0x8000 or id == selected:
            kind = "negative" if id >= 0x8000 else "same"
            if far != (0xbeef, 0xcafe):
                raise ValueError(f"{label} DBB0 changed to {far}")
            if id == selected and not (returned and consistent):
                raise ValueError(f"{label} native result")
        else:
            kind = "loaded" if loads else "resident"
            if far != (after[2][id][0], segment(id)) or not (returned and consistent):
                raise ValueError(f"{label} DBB0 {far} C offset {after[2][id][0]}")
        cases[kind] += 1
        cases["palette"] += colours != after[3]
        tag = take(1)
    if trace.read(1):
        raise ValueError("Unexpected native output")
    total = sum(v for k, v in cases.items() if k != "palette")
    print(f"Matched 1C13E on {total} direct calls: " +
          ", ".join(f"{v} {k}" for k, v in cases.items() if k != "palette") +
          f"; {cases['palette']} changed the DAC")


if __name__ == "__main__":
    check(Path(sys.argv[1]) if len(sys.argv) > 1 else Path("build/Release/sheet_probe.exe"))
