"""Call the start-up routines in lockstep with startcall_probe.

1E4AD parses the PSP tail (DS:80h at segment 3000h) through 1E56B into
2942..2944, 39A9.. and the WRI path at 3826 with its end at 38A6; the
segment immediate F4Bh at 1E4E7 is relocated to the data segment.
10098 relocates tables at 4000:base. 100D1 loads TABLAT, MAP, DIALOGUE
and CONDIT: INT 60h replaces F0B9 and INT 61h F0A0 and write the probe's
bytes, F0FF advance_arena and 1CFB9 return at once, and the run stops at
the 1C137 tail jump. 1CE6C masks the descriptors with 1CEB0 returning
at once and stops at the 1CA01 tail jump.
"""
from hashlib import sha256
from io import BytesIO
from pathlib import Path
from struct import pack, unpack
from subprocess import check_output
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_INTR
import unicorn.x86_const as reg
from check_save import EXE, DIGEST

CODE, DATA, PSP, TABLE = 0x10000, 0x20000, 0x30000, 0x40000
RETURN = 0xf400
MAP_SEG, COND_SEG, COND_DI = 0x5000, 0x6000, 0x10


def machine(exe):
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    cpu.mem_write(CODE, exe[512:0xf6b0])
    cpu.mem_write(CODE + 0xe4e7, pack("<H", DATA >> 4))
    cpu.mem_write(0x1f0b9, bytes.fromhex("cd60c3"))
    cpu.mem_write(0x1f0a0, bytes.fromhex("cd61c3"))
    for stub in (0x1f0ff, 0x1cfb9, 0x1ceb0):
        cpu.mem_write(stub, b"\xc3")
    return cpu


def call(cpu, image, entry, stop=CODE + RETURN, regs=()):
    cpu.mem_write(DATA, image)
    cpu.reg_write(reg.UC_X86_REG_CS, CODE >> 4)
    for r in (reg.UC_X86_REG_DS, reg.UC_X86_REG_ES, reg.UC_X86_REG_SS):
        cpu.reg_write(r, DATA >> 4)
    cpu.reg_write(reg.UC_X86_REG_SP, 0xfff0)
    cpu.mem_write(DATA + 0xfff0, pack("<H", RETURN))
    for r, v in regs:
        cpu.reg_write(r, v)
    cpu.emu_start(entry, stop, count=5000000)
    if cpu.reg_read(reg.UC_X86_REG_IP) != stop - CODE:
        raise ValueError(f"{entry:x} stopped at {cpu.reg_read(reg.UC_X86_REG_IP):x}")


def main(probe):
    exe = EXE.read_bytes()
    if sha256(exe).hexdigest() != DIGEST:
        raise ValueError("Expected the supplied CD 3.7 executable")
    image = exe[0xf6b0:0x1336c]
    cpu = machine(exe)
    out = BytesIO(check_output([probe.resolve()], cwd=EXE.parents[1]))
    read = cpu.mem_read

    def take(n):
        data = out.read(n)
        if len(data) != n:
            raise ValueError("Truncated probe record")
        return data

    def word():
        return unpack("<H", take(2))[0]

    def blob():
        return take(unpack("<I", take(4))[0])

    counts = {}
    loads = {}

    def loader(uc, number, _):
        si = uc.reg_read(reg.UC_X86_REG_SI)
        es, di = uc.reg_read(reg.UC_X86_REG_ES), uc.reg_read(reg.UC_X86_REG_DI)
        if (number, si) == (0x60, 0xba):
            uc.mem_write(es * 16 + di, loads["tablat"])
        elif (number, si) == (0x60, 0xbf):
            uc.reg_write(reg.UC_X86_REG_ES, MAP_SEG)
            uc.reg_write(reg.UC_X86_REG_DI, 0)
        elif (number, si) == (0x60, 0xbc):
            uc.reg_write(reg.UC_X86_REG_ES, COND_SEG)
            uc.reg_write(reg.UC_X86_REG_DI, COND_DI)
            uc.mem_write(COND_SEG * 16 + COND_DI, loads["condit"])
        elif (number, si) == (0x61, 0xbd):
            uc.mem_write(es * 16 + di, loads["dialogue"])
        else:
            raise ValueError(f"Unexpected load INT {number:x} SI {si:x}")
        loads.setdefault("order", []).append(si)

    cpu.hook_add(UC_HOOK_INTR, loader)

    while tag := out.read(1):
        counts[tag] = counts.get(tag, 0) + 1
        if tag == b"C":
            tail = take(take(1)[0])
            native = take(3 + 18)
            path = take(take(1)[0])
            image2 = bytearray(image)
            image2[0x2942:0x2945] = bytes(3)
            image2[0x39a9:0x39bb] = bytes(18)
            image2[0x3826:0x38a8] = bytes(0x82)
            cpu.mem_write(PSP + 0x80, bytes((len(tail),)) + tail + b"\r")
            call(cpu, bytes(image2), 0x1e4ad, regs=((reg.UC_X86_REG_DS, PSP >> 4),))
            dos = bytes(read(DATA + 0x2942, 3) + read(DATA + 0x39a9, 18))
            end, = unpack("<H", read(DATA + 0x38a6, 2))
            dos_path = bytes(read(DATA + 0x3826, end - 0x3826)) if end else b""
            if dos != native or dos_path != path:
                raise ValueError(f"1E4AD on {tail!r}: DOS {dos.hex()} {dos_path!r} "
                                 f"C {native.hex()} {path!r}")
        elif tag == b"R":
            base, length = word(), word()
            data, native = take(length), take(length)
            cpu.mem_write(TABLE + base, data)
            call(cpu, image, 0x10098, regs=((reg.UC_X86_REG_ES, TABLE >> 4),
                                            (reg.UC_X86_REG_DI, base)))
            if bytes(read(TABLE + base, length)) != native:
                raise ValueError(f"10098 at base {base:x}, {length} bytes")
        elif tag == b"T":
            loads.update(tablat=blob(), dialogue=blob(), condit=blob())
            map_size, origin = unpack("<IH", take(6))
            latitude, reciprocal = take(99 * 8), take(99 * 2)
            dialogue = [word() for _ in range(word())]
            condit = [word() for _ in range(word())]
            call(cpu, image, 0x100d1, stop=0x1c137)
            if loads["order"] != [0xba, 0xbf, 0xbd, 0xbc]:
                raise ValueError(f"100D1 loads {loads['order']}")
            if bytes(read(DATA + 0x4948, len(latitude))) != latitude:
                raise ValueError("100D1 latitude table 4948")
            if bytes(read(DATA + 0x4880, len(reciprocal))) != reciprocal:
                raise ValueError("100D1 reciprocals 4880")
            pointers = unpack("<4H", read(DATA + 0xdcfe, 4) + read(DATA + 0xaa72, 4))
            if pointers != (origin, MAP_SEG, COND_DI, COND_SEG) or map_size <= origin:
                raise ValueError(f"100D1 pointers {pointers} C origin {origin:x}")
            for name, base, di, table in (("DIALOGUE", DATA, 0xaa76, dialogue),
                                          ("CONDIT", COND_SEG * 16, COND_DI, condit)):
                dos = unpack(f"<{len(table)}H", read(base + di, 2 * len(table)))
                relocated = tuple((v + di) & 0xffff for v in table)
                if dos != relocated:
                    raise ValueError(f"100D1 {name} offsets")
        elif tag == b"M":
            flags, xms = take(1)[0], word()
            native = take(37)
            image2 = bytearray(image)
            image2[0x2943] = flags
            image2[0x39a9:0x39ab] = pack("<H", xms)
            call(cpu, bytes(image2), 0x1ce6c, stop=0x1ca01)
            dos = bytes(read(DATA + unpack("<H", read(DATA + 0x33a3 + 2 * i, 2))[0], 1)[0]
                        for i in range(37))
            if dos != native:
                i = next(i for i in range(37) if dos[i] != native[i])
                raise ValueError(f"1CE6C 2943={flags:x} 39A9={xms:x} descriptor {i} "
                                 f"DOS {dos[i]:x} C {native[i]:x}")
        else:
            raise ValueError(f"Unknown record {tag!r}")
    if counts != {b"T": 1, b"C": 1500, b"R": 400, b"M": 256}:
        raise ValueError(f"Unexpected records {counts}")
    print("Matched 1500 DOS command lines (1E4AD, 1E56B), 400 relocations (10098), "
          "the core tables (100D1) and 256 descriptor masks (1CE6C)")


if __name__ == "__main__":
    main(Path(sys.argv[1] if len(sys.argv) > 1 else "build/Release/startcall_probe.exe"))
