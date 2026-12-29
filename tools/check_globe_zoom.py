"""Run 1BC99 and DNVGA effect zero, advancing one timer tick per pass."""
from hashlib import sha256
from io import BytesIO
from pathlib import Path
from struct import pack
from subprocess import check_output
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
from unicorn.x86_const import (UC_X86_REG_CS as CS, UC_X86_REG_DS as DS,
    UC_X86_REG_SS as SS, UC_X86_REG_SP as SP, UC_X86_REG_IP as IP,
    UC_X86_REG_BX as BX, UC_X86_REG_DX as DX)
from check_save import DIGEST, EXE
from check_attack import resource


def check(probe):
    exe = EXE.read_bytes()
    if sha256(exe).hexdigest() != DIGEST:
        raise ValueError("Expected the supplied CD 3.7 executable")
    trace = BytesIO(check_output([probe.resolve(), "--dos"], cwd=EXE.parents[1]))
    driver = resource(trace)
    source = trace.read(320*152)
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    write, read = cpu.mem_write, cpu.mem_read
    write(0x10000, exe[512:0xf6b0])
    write(0x20000, exe[0xf6b0:0x1336c])
    write(0x40100, driver)
    write(0x401a1, bytes(1))
    for i in range(48):
        write(0x238b5+4*i, pack("<HH", 0x100+3*i, 0x4000))
    write(0x2dbd6, pack("<HH", 0x5000, 0x6000))
    write(0x2fffc, pack("<H", 0xf400))
    write(0x50000, source)
    cpu.reg_write(CS, 0x1000)
    cpu.reg_write(SS, 0x2000)
    cpu.reg_write(DS, 0x2000)
    tick = total = 0

    def compare(uc, address, size, data):
        nonlocal tick
        expected = read(0x60000, len(source))
        actual = trace.read(len(source))
        if len(actual)!=len(source):
            raise ValueError("Short globe zoom frame")
        if expected != actual:
            i = next(i for i, v in enumerate(expected) if actual[i]!=v)
            raise ValueError(f"Click {x},{y}, pass {tick}, pixel {i%320},{i//320}: "
                             f"DOS {expected[i]} native {actual[i]}")
        tick += 1
        write(0x2ce7a, pack("<H", (65531+tick)&65535))

    cpu.hook_add(UC_HOOK_CODE, compare, begin=0x435bb, end=0x435bb)
    for case in range(9):
        x, y, duration = trace.read(3)
        tick = 0
        write(0x2ce7a, pack("<H", 65531))
        write(0x60000, source)
        cpu.reg_write(SP, 0xfffc)
        cpu.reg_write(DX, x)
        cpu.reg_write(BX, y)
        cpu.emu_start(0x1bc99, 0x1f400, count=2000000)
        if cpu.reg_read(IP)!=0xf400 or tick!=duration:
            raise ValueError(f"Click {x},{y}, DOS passes {tick}, native {duration}")
        total += tick
    if trace.read(1):
        raise ValueError("Trailing globe zoom data")
    print(f"Matched {total} DOS globe zoom frames with one timer tick per VGA pass")


if __name__ == "__main__":
    check(Path(sys.argv[1] if len(sys.argv)>1 else "build/Release/globe_zoom_test.exe"))
