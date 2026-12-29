"""Compare ending fades and story command rows against CD 3.7."""
from hashlib import sha256
from io import BytesIO
from pathlib import Path
from struct import pack
from subprocess import check_output
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
from unicorn import x86_const as reg

from check_attack import CS, DS, VGA, SCREEN, resource
from check_caption import select_font
from check_save import DIGEST, EXE


CASES = ((0x180, 0x150, 40, 1), (0x129, 0xe4, 48, 0), (0x1e0, 0x2d, 32, 0))


def check(native):
    exe = EXE.read_bytes()
    if sha256(exe).hexdigest() != DIGEST:
        raise ValueError("Expected supplied DNCDPRG.EXE CD 3.7")
    trace = BytesIO(check_output([Path(native).resolve(), "--fade"], cwd=EXE.parents[1]))
    driver = resource(trace)
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    cpu.mem_write(CS, exe[0x200:])
    cpu.mem_write(VGA + 0x100, driver)
    # Leave DNVGA's palette copies, interpolation and range conversion intact.
    # Only the final hardware DAC transfer is suppressed.
    cpu.mem_write(VGA + 0xb68, b"\xc3")
    for slot in range(48):
        cpu.mem_write(DS + 0x38b5 + 4 * slot, pack("<HH", 0x100 + 3 * slot, VGA >> 4))
    cpu.reg_write(reg.UC_X86_REG_CS, CS >> 4)
    cpu.reg_write(reg.UC_X86_REG_DS, DS >> 4)
    cpu.reg_write(reg.UC_X86_REG_SS, DS >> 4)
    cpu.mem_write(DS + 0xfffc, pack("<H", 0xf400))

    def call(entry):
        cpu.reg_write(reg.UC_X86_REG_SP, 0xfffc)
        cpu.emu_start(entry, CS + 0xf400, count=500000)
        if cpu.reg_read(reg.UC_X86_REG_IP) != 0xf400:
            raise ValueError(f"{entry:05X} did not return")

    def palette():
        data = trace.read(768)
        if len(data) != 768:
            raise ValueError("Truncated scene palette trace")
        return data

    total = 0
    for offset, size, steps, fade_out in CASES:
        initial = palette()
        cpu.mem_write(VGA + 0x2bf, initial)  # target
        cpu.mem_write(VGA + 0x5bf, initial)  # current
        cpu.reg_write(reg.UC_X86_REG_BX, offset)
        cpu.reg_write(reg.UC_X86_REG_CX, size)
        cpu.reg_write(reg.UC_X86_REG_AX, steps)
        cpu.reg_write(reg.UC_X86_REG_BP, fade_out)
        call(0x1157e)
        for step in range(steps + 1):
            if step:
                # 11566 waits between calls and decrements the counter after each.
                call(0x11556)
                cpu.mem_write(DS + 0x46d7, bytes([steps - step]))
            expected = cpu.mem_read(VGA + 0x5bf, 768)
            actual = palette()
            if actual != expected:
                i = next(i for i in range(768) if actual[i] != expected[i])
                raise ValueError(f"Fade {offset:03X} step {step} DAC byte {i} "
                                 f"DOS {expected[i]} C {actual[i]}")
            total += 1
    if trace.read(1):
        raise ValueError("Unused native scene fade samples")
    print(f"Matched {total} scene palettes against CD 1157E, 11556 and DNVGA")


    trace = BytesIO(check_output([Path(native).resolve(), "--scene-menu"], cwd=EXE.parents[1]))
    fonts = {name: resource(trace) for name in (b"DNCHAR.BIN", b"DNCHAR2.BIN")}
    write = cpu.mem_write
    write(DS+0x2514, pack("<HH", 0xcfec, 0xd46c))
    write(DS+0x47ac, pack("<HH", 0, 0x7000))
    write(DS+0x21da, pack("<H", 0x2220))
    write(DS+0x4774, b"\x01")
    write(DS+0xdbd6, pack("<HHH", *([SCREEN >> 4]*3)))
    write(DS+0xd834, pack("<4H", 0, 0, 320, 200))
    write(0x1dbb2, b"\xc3")
    write(0x1dbec, b"\xc3")
    for language in range(1,8):
        select_font(cpu, fonts, language)
        write(0x70000, resource(trace))
        write(DS+0x4775, bytes(1))
        for menu in (0x11392,0x11399):
            call(menu)
            call(0x1d397)
            for blink in range(2):
                expected = b"".join(cpu.mem_read(SCREEN+320*(160+8*i+y)+93,134)
                                    for i in range(5) for y in range(7))
                actual = trace.read(len(expected))
                if actual!=expected:
                    pos = next((i for i,(a,b) in enumerate(zip(expected,actual)) if a!=b),len(actual))
                    raise ValueError(f"Language {language} menu {menu:x} blink {blink} byte {pos} "
                                     f"DOS {expected[pos:pos+5].hex()} C {actual[pos:pos+5].hex()}")
                call(0x1176b)
                call(0x1d50f)
    if trace.read(1):
        raise ValueError("Unused native scene menu samples")
    print("Matched 28 story scene menus including blink phases in all seven languages")


if __name__ == "__main__":
    check(sys.argv[1])
