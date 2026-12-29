"""Compare 1C0E8 effects 2 and 4, the chief report's corner and outline
passes, with reportfx_probe (requires Unicorn 2).

Each case puts the probe's map rows 0..151 on the front page, the marker
corner at DS:F000 and the report rect 18E9 (5, top, 232, top+67) as
179EE leaves them. A caller at CS:F500 runs 1C0E8 whole with SI the
marker and DI 18E9 and AL 2 (as 17B0F after 17B15's exchange), then
1C0E8 with AL 4 (as 17B2B from 17B9D), so 3841 closes from the corners
3602 left in the driver. Only DNVGA's pass wait 2572h is replaced; at
each wait the front page rows 0..151 must equal the native frame:
map_report_frame or play_equipment_frame for the 32 opening passes and
map_popup_frame for the 32 closing ones."""
from io import BytesIO
from pathlib import Path
from struct import pack, unpack
from subprocess import check_output
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
from unicorn import x86_const as reg
from check_save import EXE
from check_viewfx import BACK, CS, DS, FRONT, SAVED, VGA, chunk, diff

CALLER, STOP, MARKER, RECT = 0xf500, 0xf5f0, 0xf000, 0x18e9
ROWS = 320 * 152


def caller():
    code = bytearray(b"\xbe" + pack("<H", MARKER) + b"\xbf" + pack("<H", RECT))
    for effect in (2, 4):
        code += b"\xb0" + bytes((effect,))
        code += b"\xe8" + pack("<h", 0xc0e8 - (CALLER + len(code) + 3))
    code += b"\xe9" + pack("<h", STOP - (CALLER + len(code) + 3))
    return bytes(code)


def check(trace):
    exe = EXE.read_bytes()
    driver = trace.read(unpack("<I", trace.read(4))[0])
    cases = frames = 0
    while (head := trace.read(1)) != b"\xff":
        x, y, top = unpack("<3H", head + chunk(trace, 5, "case"))
        label = f"case {cases} marker ({x},{y}) top {top}"
        below = chunk(trace, ROWS, label)
        cpu = Uc(UC_ARCH_X86, UC_MODE_16)
        cpu.mem_map(0, 0x100000)
        write, read = cpu.mem_write, cpu.mem_read
        write(CS, exe[0x200:])
        write(CS+CALLER, caller())
        write(CS+STOP, b"\x90")
        write(VGA+0x100, driver)
        for i in range(48):
            write(DS+0x38b5+4*i, pack("<HH", 0x100+3*i, VGA//16))
        write(DS+0xdbd6, pack("<5H", BACK//16, FRONT//16, BACK//16, 0, SAVED//16))
        write(DS+MARKER, pack("<2H", x, y))
        write(DS+RECT, pack("<4H", 5, top, 232, top+67))
        write(FRONT, below)
        write(VGA+0x2572, b"\xc3")
        shown = []
        cpu.hook_add(UC_HOOK_CODE, lambda uc, a, s, u: shown.append(bytes(read(FRONT, ROWS))),
                     begin=VGA+0x2572, end=VGA+0x2572)
        for r, v in ((reg.UC_X86_REG_CS, CS), (reg.UC_X86_REG_DS, DS), (reg.UC_X86_REG_SS, DS),
                     (reg.UC_X86_REG_ES, DS)):
            cpu.reg_write(r, v//16)
        cpu.reg_write(reg.UC_X86_REG_SP, 0xfffc)
        cpu.emu_start(CS+CALLER, CS+STOP, count=20000000)
        if cpu.reg_read(reg.UC_X86_REG_IP) != STOP:
            raise ValueError(f"{label}: stopped at {cpu.reg_read(reg.UC_X86_REG_IP):x}")
        if len(shown) != 64:
            raise ValueError(f"{label}: DOS waits {len(shown)} times, not 64")
        for i, dos in enumerate(shown):
            what = ("play_equipment_frame" if cases % 2 else "map_report_frame") if i < 32 \
                else "map_popup_frame"
            diff(f"{label} {'effect 2' if i < 32 else 'effect 4'} pass {i % 32} ({what})",
                 dos, chunk(trace, ROWS, label))
        if bytes(read(FRONT, ROWS)) != below:
            raise ValueError(f"{label}: effect 4 leaves the front page changed")
        cases += 1
        frames += len(shown)
    print(f"Matched {cases} 1C0E8 report effects 2 and 4 (DNVGA 3602, 3841): "
          f"{frames} pass frames against map_report_frame, play_equipment_frame and map_popup_frame")


if __name__ == "__main__":
    probe = Path(sys.argv[1]) if len(sys.argv) > 1 else Path("build/Release/reportfx_probe.exe")
    check(BytesIO(check_output([probe.resolve()], cwd=EXE.parents[1])))
