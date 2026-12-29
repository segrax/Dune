"""Compare 1D717 select_room_panel of tools/room_panel_probe.c with CD 3.7.

Each record runs DOS 1D717 by direct call on the native DS image and
Session: 1D712 or the 1C76/1D72 choice, 1D72B's copy to 1B8E, 1D741's
inset clear and 1D1F2's six 1D200 items. Stubbed in DOS are the drawing
callees: 1C137 select_icons, 1C08E select_front_buffer, 1C22F
draw_sprite (AX sprite, DX x and BX y logged) and the DNVGA fills 38DD
and 38D9, which fill the exclusive rectangle at DS:SI with AL or 0 on a
page of 55h. Afterwards DS:0000..3CBB, Session, the sprites drawn in
order and the page must equal the C."""
from hashlib import sha256
from io import BytesIO
from pathlib import Path
from struct import pack, unpack
from subprocess import check_output
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
from unicorn import x86_const as reg
from check_save import EXE, DIGEST

CS, DS, SESSION = 0x10000, 0x20000, 0x188
STUBS = (0x1c137, 0x1c08e, 0x1c22f)
FILL, CLEAR = 0x1f500, 0x1f510      # RETF stubs for 38DD and 38D9


def check(native):
    exe = EXE.read_bytes()
    if sha256(exe).hexdigest() != DIGEST:
        raise ValueError("Expected supplied DNCDPRG.EXE CD 3.7")
    trace = BytesIO(check_output([native.resolve()], cwd=EXE.parents[1]))
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    write, read = cpu.mem_write, cpu.mem_read
    write(CS, exe[0x200:])
    for a in STUBS:
        write(a, b"\xc3")
    write(FILL, b"\xcb")
    write(CLEAR, b"\xcb")
    base = exe[0xf6b0:0x1336c]
    sprites, page = [], bytearray(64000)

    def word_at(offset):
        return unpack("<H", read(DS + offset, 2))[0]

    def fill(colour):
        si = cpu.reg_read(reg.UC_X86_REG_SI)
        left, top, right, bottom = unpack("<4H", read(DS + si, 8))
        if right <= left:
            return
        for y in range(min(top, 199), bottom):
            for x in range(left, right):
                at = (320*y + x) & 0xffff
                if at < 64000:
                    page[at] = colour

    def hook(uc, address, size, data):
        if address == 0x1c22f:
            sprites.append((cpu.reg_read(reg.UC_X86_REG_AX), cpu.reg_read(reg.UC_X86_REG_DX),
                            cpu.reg_read(reg.UC_X86_REG_BX)))
        elif address == FILL:
            fill(cpu.reg_read(reg.UC_X86_REG_AX) & 0xff)
        else:
            fill(0)
    for a in (0x1c22f, FILL, CLEAR):
        cpu.hook_add(UC_HOOK_CODE, hook, begin=a, end=a)

    def take(n):
        data = trace.read(n)
        if len(data) != n:
            raise ValueError("incomplete native trace")
        return data

    cases = [0, 0, 0]                # map panel, room template, steering
    while take(1) == b"\x01":
        ds, session = take(0x3cbc), take(SESSION)
        write(DS, base)
        write(DS, ds)
        write(DS + 0x46d6, session)
        write(DS + 0x38dd, pack("<2H", FILL & 0xffff, FILL >> 4 & 0xf000))
        write(DS + 0x38d9, pack("<2H", CLEAR & 0xffff, CLEAR >> 4 & 0xf000))
        for r, value in ((reg.UC_X86_REG_CS, CS//16), (reg.UC_X86_REG_DS, DS//16),
                         (reg.UC_X86_REG_SS, DS//16), (reg.UC_X86_REG_ES, DS//16),
                         (reg.UC_X86_REG_SP, 0xfffc)):
            cpu.reg_write(r, value)
        write(DS + 0xfffc, pack("<H", 0xf400))
        sprites.clear()
        page[:] = bytes([0x55])*64000
        kind = 0 if session[0x46eb-0x46d6] else 2 if ds[0x11c9] & 3 else 1
        label = f"1D717 case {sum(cases)}"
        cpu.emu_start(0x1d717, CS + 0xf400, count=100000)
        if cpu.reg_read(reg.UC_X86_REG_IP) != 0xf400 or cpu.reg_read(reg.UC_X86_REG_SP) != 0xfffe:
            raise ValueError(f"{label} stopped at {cpu.reg_read(reg.UC_X86_REG_IP):04x}")
        native_ds, native_session = take(0x3cbc), take(SESSION)
        ok, count = take(2)
        drawn = [unpack("<3H", take(6)) for _ in range(count)]
        native_page = take(64000)
        write(DS + 0x38d9, ds[0x38d9:0x38e1])
        for what, a, b, at in (("DS", bytes(read(DS, 0x3cbc)), native_ds, 0),
                               ("Session", bytes(read(DS + 0x46d6, SESSION)), native_session, 0x46d6),
                               ("page", bytes(page), native_page, 0)):
            if a != b:
                i = next(i for i in range(len(a)) if a[i] != b[i])
                raise ValueError(f"{label} {what}:{at+i:04x} DOS {a[i]:02x} C {b[i]:02x}")
        if not ok or drawn != sprites:
            raise ValueError(f"{label} sprites DOS {sprites} C {drawn}")
        cases[kind] += 1
    if trace.read(1):
        raise ValueError("Unexpected native output")
    print(f"Matched 1D717 on {sum(cases)} direct calls: {cases[0]} map panel 1CCA, "
          f"{cases[1]} room template 1C76, {cases[2]} steering 1D72")


if __name__ == "__main__":
    check(Path(sys.argv[1]) if len(sys.argv) > 1 else Path("build/Release/room_panel_probe.exe"))
