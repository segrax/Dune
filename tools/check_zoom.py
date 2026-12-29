"""Compare all three portrait close-ups with 1C868 and the CD VGA driver."""
from hashlib import sha256
from io import BytesIO
from pathlib import Path
from struct import pack, unpack
from subprocess import check_output
import argparse

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
from unicorn import x86_const as reg
from check_attack import CS, DS, SHEET, SCREEN, VGA, PIXELS, EXE_HASH, resource


def check(native):
    exe = Path("data/DNCDPRG.EXE").read_bytes()
    if sha256(exe).hexdigest() != EXE_HASH:
        raise ValueError("unsupported DNCDPRG.EXE")
    trace = BytesIO(check_output([native.resolve(), "--dos"]))
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    read, write = cpu.mem_read, cpu.mem_write
    write(CS, exe[0x200:])
    write(VGA+0x100, resource(trace))
    write(VGA+0x1a1, bytes(1))
    write(DS+0x3949, pack("<HH", 0x16f, VGA//16))
    write(DS+0xdbd6, pack("<HH", SHEET//16, SCREEN//16))
    write(DS+0xdbe6, bytes([6]))
    write(DS+0xdc2b, bytes(1))
    write(DS+0xfffc, pack("<H", 0xf400))
    source = bytes((31*i+17*(i//320)) & 255 for i in range(64000))
    write(SHEET, source)
    cpu.reg_write(reg.UC_X86_REG_SS, DS//16)
    cpu.reg_write(reg.UC_X86_REG_DS, DS//16)
    cpu.reg_write(reg.UC_X86_REG_CS, CS//16)

    def ticks():
        return unpack("<H", read(DS+0xce7a, 2))[0]

    def advance(uc, addr, size, data):
        write(DS+0xce7a, pack("<H", ticks()+1))

    frames = {}

    def capture(uc, addr, size, data):
        frames[5*ticks()] = bytes(read(SCREEN,PIXELS))

    # Advance the 200 Hz clock at each spin in wait_ticks and 1C8C1.
    # Stop before restoring the back page at the end of the strip.
    for addr in (0x1e393, 0x1c8ed):
        cpu.hook_add(UC_HOOK_CODE, advance, begin=addr, end=addr)
    cpu.hook_add(UC_HOOK_CODE, capture, begin=0x1c8eb, end=0x1c8eb)
    write(0x1c8bd, b"\xc3")
    count = 0
    for sequence, duration in enumerate((1590,1560,1680)):
        for actor in range(18):
            write(SCREEN,source)
            write(DS+0x22a6, pack("<H",actor))
            write(DS+0x227d, bytes([sequence==2]))
            # Seeds 0 and 1 exercise the two outcomes of random_masked.
            write(DS+0xd824, pack("<H", sequence))
            write(DS+0xce7a, bytes(2))
            frames.clear()
            cpu.reg_write(reg.UC_X86_REG_SP, 0xfffc)
            cpu.emu_start(0x1c868, 0x1f400, count=3000000)
            if cpu.reg_read(reg.UC_X86_REG_IP)!=0xf400 or (frames and 5*ticks()!=duration):
                raise ValueError(f"sequence {sequence}, actor {actor}, DOS elapsed {ticks()} ticks")
            for t in range(duration+1):
                if t%30 not in (0,29) or 30<t<1529:
                    continue
                if trace.read(1) != bytes([t<5*ticks()]):
                    raise ValueError(f"sequence {sequence}, actor {actor}, unexpected state at {t} ms")
                if t>=5*ticks():
                    continue
                expected = frames[max(age for age in frames if age<=t)]
                actual = trace.read(PIXELS)
                if actual != expected:
                    i = next(i for i,v in enumerate(expected) if actual[i]!=v)
                    raise ValueError(f"sequence {sequence}, actor {actor}, {t} ms, "
                                     f"pixel {i%320},{i//320}: DOS {expected[i]}, native {actual[i]}")
                count += 1
    if not count or trace.read(1):
        raise ValueError("incomplete portrait zoom trace")
    print(f"Matched {count} portrait zoom views, both idle sequences and the Chani opening")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("test", type=Path, nargs="?", default=Path("build/Release/zoom_test.exe"))
    check(parser.parse_args().test)
