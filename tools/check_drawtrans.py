"""Compare 1C108 draw_with_transition and 1C102 with drawtrans_probe
(requires Unicorn 2).

Each case starts from the probe's old page on the back, front and DBDE
pages with its DAC. 1C108 runs whole from a caller at CS:F500 (AL the
transition, DX FFFFh for 0 as 1B8DB, 0 for 2 as 15A50, BP at CS:F580):
DCE6 80h, 1C097 with BP drawing the new page and DAC into the draw
buffer and the driver palette (all entries marked for 3935h), DNVGA 3921h from DBDE, 1C4CD, 3935h and
DCE6 0. The 10h and 36h cases call 3959h first, as 105AB does (38h runs as
12D04, without it, and its BP installs no palette); 1C102 makes
that call itself before 3Ah. Replaced: DNVGA 0B68 (the DAC output, kept
in a model DAC) and the pass waits 2572h and 253Dh, where the front page
and DAC are sampled, as at 2AC9h before 2A68's spin on CE7A (which
moves one tick per read). Every distinct sample must equal the native's at
its waits, DCE6 must be 80h during BP and 0 after, and the front page,
back page and DAC after must equal the native page and palette."""
from io import BytesIO
from pathlib import Path
from struct import pack, unpack
from subprocess import check_output
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE, UC_HOOK_MEM_READ
from unicorn import x86_const as reg
from check_save import EXE
from check_viewfx import BACK, CS, DS, FRONT, SAVED, VGA, chunk, diff

TYPES = (0, 2, 0x10, 0x36, 0x38, 0x3a)
NAMES = ("1C108 0 (2CFE)", "1C108 2 (2A68)", "1C108 10h", "1C108 36h", "1C108 38h",
         "1C102 3Ah")
CALLER, BP, STOP = 0xf500, 0xf580, 0xf5f0


def caller(kind):
    code = bytearray()
    if kind in (2, 3):
        code += b"\xff\x1e\x59\x39"                 # lcall [3959]
    code += b"\xbd" + pack("<H", BP)                # mov bp, F580
    if kind == 5:
        target = 0xc102
    else:
        code += b"\xb0" + bytes((TYPES[kind],))     # mov al, type
        code += b"\xba" + pack("<H", 0xffff if kind == 0 else 0)
        target = 0xc108
    code += b"\xe8" + pack("<h", target - (CALLER + len(code) + 3))
    code += b"\xe9" + pack("<h", STOP - (CALLER + len(code) + 3))
    return bytes(code)


def check(trace):
    exe = EXE.read_bytes()
    driver = trace.read(unpack("<I", trace.read(4))[0])
    cases = samples = 0
    while (kind := trace.read(1)[0]) != 255:
        label = f"case {cases} {NAMES[kind]}"
        old, old_dac = chunk(trace, 64000, label), chunk(trace, 768, label)
        new, new_dac = chunk(trace, 64000, label), chunk(trace, 768, label)
        cpu = Uc(UC_ARCH_X86, UC_MODE_16)
        cpu.mem_map(0, 0x100000)
        write, read = cpu.mem_write, cpu.mem_read
        write(CS, exe[0x200:])
        write(CS+CALLER, caller(kind))
        write(CS+BP, b"\xc3")
        write(CS+STOP, b"\x90")
        write(VGA+0x100, driver)
        write(VGA+0x1a1, b"\0")
        write(VGA+0x5bf, old_dac)
        for i in range(48):
            write(DS+0x38b5+4*i, pack("<HH", 0x100+3*i, VGA//16))
        write(DS+0xdbd6, pack("<5H", BACK//16, FRONT//16, BACK//16, 0, SAVED//16))
        for at in (BACK, FRONT, SAVED):
            write(at, old)
        write(VGA+0xb68, b"\xc3")
        for at in (0x2572, 0x253d):
            write(VGA+at, b"\xc3")
        for r, v in ((reg.UC_X86_REG_CS, CS), (reg.UC_X86_REG_DS, DS), (reg.UC_X86_REG_SS, DS),
                     (reg.UC_X86_REG_ES, DS)):
            cpu.reg_write(r, v//16)
        dac = bytearray(old_dac)
        shown = []
        hold = [None]

        def output(cpu, address, size, user):
            first = 3*cpu.reg_read(reg.UC_X86_REG_BX)
            n = 3*cpu.reg_read(reg.UC_X86_REG_CX)
            dac[first:first+n] = read(VGA+cpu.reg_read(reg.UC_X86_REG_DX), n)

        def compose(cpu, address, size, user):
            hold[0] = read(DS+0xdce6, 1)[0]
            at = unpack("<H", read(DS+0xdbda, 2))[0] << 4
            write(at, new)
            if kind != 4:
                # A palette load marks every entry for 3935h's output.
                write(VGA+0x5bf, new_dac)
                write(VGA+0x1be, b"\1"*257)

        def sample(cpu, address, size, user):
            frame = bytes(read(FRONT, 64000)) + bytes(dac)
            if not shown or shown[-1] != frame:
                shown.append(frame)

        def tick(uc, access, address, size, value, user):
            t = unpack("<H", uc.mem_read(DS+0xce7a, 2))[0]
            uc.mem_write(DS+0xce7a, pack("<H", (t+1) & 0xffff))

        cpu.hook_add(UC_HOOK_CODE, output, begin=VGA+0xb68, end=VGA+0xb68)
        cpu.hook_add(UC_HOOK_CODE, compose, begin=CS+BP, end=CS+BP)
        for at in (0x2572, 0x253d, 0x2ac9):
            cpu.hook_add(UC_HOOK_CODE, sample, begin=VGA+at, end=VGA+at)
        cpu.hook_add(UC_HOOK_MEM_READ, tick, begin=DS+0xce7a, end=DS+0xce7b)
        cpu.reg_write(reg.UC_X86_REG_SP, 0xfffc)
        cpu.emu_start(CS+CALLER, CS+STOP, count=50000000)
        if cpu.reg_read(reg.UC_X86_REG_IP) != STOP:
            raise ValueError(f"{label}: stopped at {cpu.reg_read(reg.UC_X86_REG_IP):x}")
        native = []
        while (mark := chunk(trace, 1, label)) == b"\2":
            native.append(chunk(trace, 64768, label))
        if mark != b"\0":
            raise ValueError(f"{label}: bad marker {mark!r}")
        # The native's first wait can come before the effect's first pass
        # (and DOS's after its last); compare the passes both show.
        if native and native[0] == old+old_dac and (not shown or shown[0] != native[0]):
            native = native[1:]
        if len(native) != len(shown):
            raise ValueError(f"{label}: DOS shows {len(shown)} frames, C {len(native)}")
        for i, (dos, c) in enumerate(zip(shown, native)):
            diff(f"{label} frame {i}", dos, c)
        c_hold = chunk(trace, 1, label)[0]
        page, colours = chunk(trace, 64000, label), chunk(trace, 768, label)
        after = chunk(trace, 1, label)[0]
        if hold[0] != 0x80 or c_hold != 0x80:
            raise ValueError(f"{label}: DCE6 while composing DOS {hold[0]} C {c_hold}")
        if read(DS+0xdce6, 1)[0] or after:
            raise ValueError(f"{label}: DCE6 after")
        diff(f"{label} front", bytes(read(FRONT, 64000)), page)
        diff(f"{label} back", bytes(read(BACK, 64000)), page)
        diff(f"{label} DAC", bytes(dac), colours)
        cases += 1
        samples += len(shown)
    print(f"Matched {cases} 1C108/1C102 transitions (0, 2, 10h, 36h, 38h and 3Ah): "
          f"{samples} distinct pass frames with DAC, DCE6, then both pages and DAC")


if __name__ == "__main__":
    probe = Path(sys.argv[1]) if len(sys.argv) > 1 else Path("build/Release/drawtrans_probe.exe")
    check(BytesIO(check_output([probe.resolve()], cwd=EXE.parents[1])))
