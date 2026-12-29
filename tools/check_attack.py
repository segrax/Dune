"""Check battle_test frames against isolated 16-bit DOS routines using Unicorn.

Run from the source root with Python 3 and unicorn 2 installed. The native
trace supplies decompressed resources, so no extracted game files are needed.
"""
import argparse
import hashlib
import io
from pathlib import Path
from struct import pack, unpack
import subprocess

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
from unicorn.x86_const import (UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_SS,
                               UC_X86_REG_ES, UC_X86_REG_SP, UC_X86_REG_IP,
                               UC_X86_REG_AX, UC_X86_REG_BX, UC_X86_REG_DX)

EXE_HASH = "5f30aeb84d67cf2e053a83c09c2890f010f2e25ee877ebec58ea15c5b30cfff9"
CS, DS, SHEET, VGA, SCREEN = 0x10000, 0x1f4b0, 0x30000, 0x40000, 0x50000
PIXELS = 320 * 152
DAC = VGA + 0x5bf + 128 * 3


def resource(stream):
    size, = unpack("<H", stream.read(2))
    return stream.read(size)


def check(exe, native, seed, cycle, ticks):
    trace = io.BytesIO(subprocess.check_output(
        [native, "--trace", str(seed), str(cycle), str(ticks)]))
    attack, driver = resource(trace), resource(trace)

    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    cpu.mem_write(CS, exe[0x200:])
    # The sheet is already active. Skip dirty-rectangle tracking and
    # presentation. Redraw all moving records after each timer callback.
    cpu.mem_write(0x1c13b, b"\xc3")
    cpu.mem_write(0x1c6ad, b"\xc3")
    cpu.mem_write(0x10d34, b"\x90" * 3)
    cpu.mem_write(DS, pack("<H", cycle))
    cpu.mem_write(DS + 0xd824, pack("<HH", seed, seed))
    cpu.mem_write(DS + 0x46eb, b"\0")
    cpu.mem_write(DS + 0xea, b"\0")
    cpu.mem_write(SHEET, attack)
    cpu.mem_write(DS + 0xdbb0, attack[:2] + pack("<H", SHEET // 16))
    cpu.mem_write(VGA + 0x100, driver)
    cpu.mem_write(VGA + 0x1a1, b"\0")  # no retrace wait
    for i in range(48):
        cpu.mem_write(DS + 0x38b5 + i * 4, pack("<HH", 0x100 + 3 * i, VGA // 16))
    for address in (DAC, DAC - 0x300):
        cpu.mem_write(address, attack[9:93])
    cpu.mem_write(DS + 0xdbda, pack("<H", SCREEN // 16))
    cpu.mem_write(DS + 0xd834, pack("<HHHH", 0, 0, 320, 152))
    cpu.reg_write(UC_X86_REG_CS, CS // 16)
    cpu.reg_write(UC_X86_REG_DS, DS // 16)
    cpu.reg_write(UC_X86_REG_SS, DS // 16)
    cpu.reg_write(UC_X86_REG_SP, 0xfffe)
    # Original backdrop tiling and sprite list, before timer installation.
    cpu.emu_start(0x10adf, 0x10afb, count=5000000)
    if cpu.reg_read(UC_X86_REG_IP) != 0xafb:
        raise RuntimeError("DOS backdrop did not finish")
    background = bytes(cpu.mem_read(SCREEN, PIXELS))
    cpu.mem_write(DS + 0xfffc, pack("<H", 0xf400))

    def call(address):
        cpu.reg_write(UC_X86_REG_SP, 0xfffc)
        cpu.emu_start(address, CS + 0xf400, count=200000)
        if cpu.reg_read(UC_X86_REG_IP) != 0xf400:
            raise RuntimeError(f"DOS routine {address:X} did not finish")

    for tick in range(1, ticks + 1):
        cpu.mem_write(SCREEN, background)
        call(0x10b45)
        count, = unpack("<H", cpu.mem_read(DS + 0x3cbe, 2))
        for i in range(count):
            x, y, sprite = unpack("<HH4xH", cpu.mem_read(DS + 0x3cc0 + i * 17, 10))
            cpu.reg_write(UC_X86_REG_AX, sprite)
            cpu.reg_write(UC_X86_REG_DX, x)
            cpu.reg_write(UC_X86_REG_BX, y)
            cpu.reg_write(UC_X86_REG_ES, SCREEN // 16)
            call(0x1c30d)

        dos = cpu.mem_read(SCREEN, PIXELS) + cpu.mem_read(DAC, 84)
        frame = trace.read(len(dos))
        if len(frame) != len(dos):
            raise ValueError("Truncated native trace")
        if dos != frame:
            pos = next(i for i, (a, b) in enumerate(zip(dos, frame)) if a != b)
            where = (f"pixel ({pos%320},{pos//320})" if pos < PIXELS
                     else f"DAC byte {pos - PIXELS}")
            raise ValueError(f"seed {seed} cycle {cycle} tick {tick} {where} "
                             f"DOS {dos[pos]} native {frame[pos]}")
    print(f"Matched {ticks} frames and sky palettes, seed {seed}, cycle {cycle}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("native", type=Path, nargs="?",
                        default=Path("build/Release/battle_test.exe"))
    args = parser.parse_args()
    original = Path("data/DNCDPRG.EXE").read_bytes()
    if hashlib.sha256(original).hexdigest() != EXE_HASH:
        raise SystemExit("Unsupported DNCDPRG.EXE")
    for initial_seed in (42, 0, 9377, 1):
        for rotation in (0, 33159):
            check(original, args.native.resolve(), initial_seed, rotation, 400)
