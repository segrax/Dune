"""Exercise both CD credits callbacks with HNM blocks already available."""
import argparse
from hashlib import sha256
from pathlib import Path
from struct import pack, unpack_from
from subprocess import check_output

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
from unicorn import x86_const as reg

from check_save import DIGEST, EXE


def check(native):
    exe = EXE.read_bytes()
    if sha256(exe).hexdigest() != DIGEST:
        raise ValueError("Expected DNCDPRG.EXE CD 3.7")
    trace = check_output([native.resolve(), "--credits"], cwd=EXE.parents[1], text=True)
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x40000)
    cpu.mem_write(0x10000, exe[0x200:0xf6b0])
    data = exe[0xf6b0:]
    desc, = unpack_from("<H", data, 0x33a3+2*20)
    cpu.mem_write(0x2dbfe, data[desc:desc+2])
    cpu.mem_write(0x235a6, pack("<H", 1))  # open file
    cpu.mem_write(0x2dc1c, b"\xff\xff")    # no SD chunk
    cpu.mem_write(0x2dbd6, pack("<3H", 0x5000, 0x6000, 0x7000))
    cpu.mem_write(0x2fffc, pack("<H", 0xf400))
    cpu.reg_write(reg.UC_X86_REG_CS, 0x1000)
    cpu.reg_write(reg.UC_X86_REG_DS, 0x2000)
    cpu.reg_write(reg.UC_X86_REG_SS, 0x2000)

    # Replace process_hnm_frame with CLC and the update after the real
    # 1CAD4 timer check with a record of the target segment and frame++.
    # Record present_view_rect requests, exclude cursor and disk access.
    cpu.mem_write(0x1ca71, b"\xf8\x90\x90")
    cpu.mem_write(0x1ca80, bytes.fromhex("a1 da db a3 00 f0 ff 06 e8 db c3"))
    cpu.mem_write(0x1ca8f, b"\xc3")
    cpu.mem_write(0x1c4dd, bytes.fromhex("ff 06 02 f0 c3"))
    cpu.mem_write(0x1dbec, b"\xc3")
    counts = [0, 0]
    for row in trace.splitlines():
        opening, tick, frame, early, due = map(int, row.split())
        if frame == 2:
            cpu.mem_write(0x2227d, bytes([opening]))
            cpu.mem_write(0x2dbe8, pack("<H", 1))
            cpu.mem_write(0x2dc22, pack("<H", 65000))
        for t in (tick-1, tick):
            # During transition 3A the opening hasn't called 10A16 yet.
            if opening and frame == 2 and t < tick:
                if early:
                    raise ValueError("Opening advanced inside transition 3A")
                continue
            cpu.mem_write(0x2ce7a, pack("<H", (65000+t) & 65535))
            cpu.mem_write(0x2f000, bytes(4))
            cpu.reg_write(reg.UC_X86_REG_SP, 0xfffc)
            cpu.emu_start(0x10a16, 0x1f400, count=200)
            if cpu.reg_read(reg.UC_X86_REG_IP) != 0xf400:
                raise ValueError("10A16 did not return")
            changed = early if t < tick else due
            result = (*unpack_from("<HH", cpu.mem_read(0x2f000, 4)),
                      *unpack_from("<H", cpu.mem_read(0x2dbe8, 2)),
                      *unpack_from("<H", cpu.mem_read(0x2dbda, 2)))
            target = 0x6000 if opening else 0x5000
            expected = (target*changed, (1-opening)*changed, frame-1+changed, 0x7000)
            if result != expected:
                raise ValueError(f"{row} tick {t}: DOS {result}, native {expected}")
        counts[opening] += 1
    if counts != [3323,3323]:
        raise ValueError(f"Incomplete credits trace {counts}")
    print("Matched 6,646 DOS credits deadlines and both viewport paths, including timer wrap")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("test", type=Path, nargs="?", default=Path("build/Release/scenes_test.exe"))
    check(parser.parse_args().test)

