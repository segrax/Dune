"""Replay cardinal, diagonal and Ctrl motion via CD 3.7 DNCDPRG."""
import argparse
import hashlib
import io
from pathlib import Path
from struct import pack, unpack
import subprocess

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
from unicorn import x86_const as reg

from check_attack import CS, DS, EXE_HASH


def check(native):
    exe = Path("data/DNCDPRG.EXE").read_bytes()
    if hashlib.sha256(exe).hexdigest() != EXE_HASH:
        raise ValueError("unsupported DNCDPRG.EXE")
    trace = io.BytesIO(subprocess.check_output([str(Path(native).resolve()), "--trace"]))
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    read, write = cpu.mem_read, cpu.mem_write
    write(CS, exe[0x200:])
    cpu.reg_write(reg.UC_X86_REG_SS, DS//16)
    cpu.reg_write(reg.UC_X86_REG_CS, CS//16)
    cpu.reg_write(reg.UC_X86_REG_DS, DS//16)

    def put(addr, fmt, *values):
        write(DS+addr, pack("<"+fmt, *values))

    def run(dx, dy):
        cpu.reg_write(reg.UC_X86_REG_DX, dx & 65535)
        cpu.reg_write(reg.UC_X86_REG_BX, dy & 65535)
        cpu.reg_write(reg.UC_X86_REG_SP, 0xfffc)
        cpu.emu_start(0x1df97, 0x1f400, count=30000)
        if cpu.reg_read(reg.UC_X86_REG_IP) != 0xf400:
            raise ValueError("cursor poll failed to return")

    put(0xfffc, "H", 0xf400)
    put(0x21da, "H", 0x21dc)
    # The map and cockpit contain only one visible settlement.
    # Feed DOS the troop rectangle from the independent map hit test.
    write(DS+0x3cc0, trace.read(8))
    # Command row flags after the native menus were drawn by 1D48A.
    for i in range(5):
        write(DS+0x1b50+14*i, trace.read(2))
    for scene in range(7):
        strategy, cockpit = scene == 2, scene in (3,4)
        room = scene in (0,1,3,4)
        put(0x21dc, "H", 0x201a if scene == 1 else 0x1f0e)
        put(0x46eb, "B", 128 if strategy else int(cockpit))
        put(0x4749, "H", 148 if scene == 3 else 0)
        put(0x3cbe, "H", 1)
        put(0xa5c0, "4H", 0x100, 161 if cockpit else 160, 89 if cockpit else 76, 0)
        # Active layout copies at 1D72B and 1D795.
        panel = (0x1c76,0x1c76,0x1cca,0x1cca,0x1cca,0x1e1a,0x1dc6)[scene]
        write(DS+0x1b8e, bytes(read(DS+panel,84)))
        controls = (0x1c36,0x1c36,0x1c66,0x1c36,0x1c36,0x1c56,0x1c46)[scene]
        for i in range(4):
            write(DS+0x1aee+14*i, bytes(read(DS+controls+4*i,4)))
        put(0x1c14, "H", 128 if room else 0)
        put(0x1c22, "H", 128 if room else 0)
        put(0x1c30, "H", 128 if scene == 5 else 0)
        for i in range(256):
            x, y = i*41%320, i*73%200
            put(0xdc36, "HH", x, y)
            for dy in (-1,0,1):
                for dx in (-1,0,1):
                    if dx == dy == 0:
                        continue
                    put(0xdc4b, "Bhh", 0, -1, -1)
                    run(dx, dy)
                    dos = unpack("<hh", read(DS+0xdc4c,4))
                    result = unpack("<hh",trace.read(4))
                    if result != dos:
                        raise ValueError(f"scene {scene} ({x},{y}) {dx},{dy}: DOS {dos}, C {result}")
    print("Matched 14336 DOS directional targets across seven views")

    put(0x2942, "B", 0x40)  # no INT 33h position synchronization
    put(0xce9e, "B", 255)
    put(0xdc36, "6H", 160,100,0,319,0,199)
    for i in range(768):
        put(0xce7a, "B", (i*7+i//8)%256)
        run(i//53%3-1, i//41%3-1)
        x,y = unpack("<2h", read(DS+0xdc36,4))
        tick,h,v,fx,fy = unpack("<BhhBB", read(DS+0xdc50,7))
        dos = x,y,h,v,fx,fy,tick
        result = unpack("<7h", trace.read(14))
        if result != dos:
            raise ValueError(f"Ctrl sample {i}: DOS {dos}, C {result}")
    if trace.read(1):
        raise ValueError("trailing pointer trace")
    print("Matched 768 DOS free-motion samples, including fractional carries")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("native")
    check(parser.parse_args().native)
