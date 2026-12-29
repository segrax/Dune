"""Compare the course routines of tools/course_probe.c with the CD code.

15198 travel_vector gives DX/BX for every bearing. 1B58B flight_cell runs
with the TABLAT rows the probe loaded written at 4948 and DCFE at offset 0,
so DI must equal the native cell less the 62FC map origin. 1407E
get_world_position runs on the native DS:0000..3CBB (DX and BL, or the full
BX of a site). 1409A site_on_tile must stop on the same site (ZF and SI) or
reach the FFFF end. 14AC4/14ACA must leave the same DS. The flight trail
runs 149EA and 14A00 on the CS ring E40C..E85B with the pointer at 149A:
the valid native positions must sit in the ring at the rotation fixed by
the last clear (149EA keeps 149A, the port restarts at 0) and every other entry must be 0800h, 0800h."""
from hashlib import sha256
from io import BytesIO
from pathlib import Path
from struct import pack, unpack
from subprocess import check_output
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
from unicorn import x86_const as reg
from check_attack import CS, DS
from check_save import EXE, DIGEST

RING, RING_END, TRAIL = 0xe40c, 0xe85c, 276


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
    for r, value in ((reg.UC_X86_REG_CS, CS//16), (reg.UC_X86_REG_DS, DS//16),
                     (reg.UC_X86_REG_SS, DS//16), (reg.UC_X86_REG_ES, DS//16)):
        cpu.reg_write(r, value)

    def take(n):
        data = trace.read(n)
        if len(data) != n:
            raise ValueError("incomplete native trace")
        return data

    def word():
        return unpack("<H", take(2))[0]

    def r(name):
        return cpu.reg_read(getattr(reg, "UC_X86_REG_" + name.upper()))

    def call(entry, **regs):
        for name, value in regs.items():
            cpu.reg_write(getattr(reg, "UC_X86_REG_" + name.upper()), value & 0xffff)
        cpu.reg_write(reg.UC_X86_REG_ES, DS//16)
        write(DS + 0xfffc, pack("<H", 0xf400))
        cpu.reg_write(reg.UC_X86_REG_SP, 0xfffc)
        cpu.emu_start(CS + entry, CS + 0xf400, count=100000)
        if r("ip") != 0xf400:
            raise ValueError(f"{entry:x} stopped at {r('ip'):04x}")

    def fail(what, dos, ours):
        raise ValueError(f"{what}: DOS {dos} native {ours}")

    counts = dict.fromkeys(("15198", "1B58B", "1407E", "1409A", "14AC4", "14ACA",
                            "149EA", "14A00"), 0)
    rotation = None
    while (tag := take(1)[0]):
        if tag == 1:
            bearing, x, y = take(1)[0], word(), word()
            call(0x15198, ax=bearing)
            if (r("dx"), r("bx")) != (x, y):
                fail(f"15198 bearing {bearing}", (r("dx"), r("bx")), (x, y))
            counts["15198"] += 1
        elif tag == 2:
            write(DS + 0x4948, take(99*8))
            write(DS + 0xdcfe, pack("<HH", 0, 0x3000))
        elif tag == 3:
            x, y, cell = word(), word(), word()
            call(0x1b58b, dx=x, bx=y)
            if r("di") != cell:
                fail(f"1B58B {x:04x},{y:04x}", hex(r("di")), hex(cell))
            counts["1B58B"] += 1
        elif tag == 4:
            write(DS, take(0x3cbc))
            x, y = word(), word()
            call(0x1407e)
            site = read(DS + 6, 1)[0] == 0x80
            got = (r("dx"), r("bx") if site else r("bx") & 0xff)
            if got != (x, y if site else y & 0xff):
                fail("1407E", got, (x, y))
            counts["1407E"] += 1
        elif tag == 5:
            write(DS, take(0x3cbc))
            while take(1)[0]:
                cell, site = word(), word()
                call(0x1409a, di=cell)
                got = r("si") if r("eflags") & 0x40 else 0
                if got != site:
                    fail(f"1409A cell {cell:04x}", hex(got), hex(site))
                counts["1409A"] += 1
        elif tag == 6:
            write(DS, take(0x3cbc))
            op = take(1)[0]
            call(0x14aca if op else 0x14ac4)
            after = take(0x3cbc)
            if read(DS, 0x3cbc) != after:
                fail("14ACA" if op else "14AC4", "DS", "DS")
            counts["14ACA" if op else "14AC4"] += 1
        elif tag == 7:
            op, flight_map, x, mode = take(1)[0], take(1)[0], word(), take(1)[0]
            write(DS + 0x4728, bytes((flight_map,)))
            if rotation is None:
                write(DS + 0x149a, pack("<H", RING + 4*137))
                write(CS + RING, bytes(range(256))*4 + bytes(RING_END - RING - 1024))
            if op:
                call(0x14a00, dx=x, bx=mode | 0x5a00)
            else:
                call(0x149ea)
            flight_map_after, count, next_ = take(1)[0], word(), word()
            track = unpack(f"<{2*TRAIL}H", take(4*TRAIL))
            if read(DS + 0x4728, 1)[0] != flight_map_after:
                fail("4728", read(DS + 0x4728, 1)[0], flight_map_after)
            pointer = (unpack("<H", read(DS + 0x149a, 2))[0] - RING)//4
            if not op:
                rotation = (pointer - next_) % TRAIL
            elif (pointer - next_) % TRAIL != rotation:
                fail("149A", pointer, next_)
            ring = unpack(f"<{2*TRAIL}H", read(CS + RING, 4*TRAIL))
            valid = {(next_ - count + i) % TRAIL for i in range(count)}
            for j in range(TRAIL):
                k = (j + rotation) % TRAIL
                dx, bx = ring[2*k], ring[2*k + 1]
                if j in valid:
                    good = dx == track[2*j] and (bx & 0xff) == track[2*j + 1] & 0xff
                else:
                    good = dx == 0x800 and bx == 0x800
                if not good:
                    fail(f"trail entry {j}", (hex(dx), hex(bx)),
                         (hex(track[2*j]), hex(track[2*j + 1])) if j in valid else "unused")
            counts["14A00" if op else "149EA"] += 1
        else:
            raise ValueError(f"unknown record {tag}")
    print("Matched the course routines: " +
          ", ".join(f"{n} {name}" for name, n in counts.items()))


if __name__ == "__main__":
    check(Path(sys.argv[1]) if len(sys.argv) > 1 else Path("build/Release/course_probe.exe"))
