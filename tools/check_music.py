"""Check music control decisions in the supplied CD code without a sound driver."""
from collections import Counter
from hashlib import sha256
from pathlib import Path
from struct import pack, unpack
from subprocess import check_output
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
from unicorn.x86_const import (UC_X86_REG_AX as AX, UC_X86_REG_CX as CX,
    UC_X86_REG_CS as CS, UC_X86_REG_DS as DS, UC_X86_REG_SS as SS,
    UC_X86_REG_SP as SP, UC_X86_REG_IP as IP)
from check_save import DIGEST, EXE


def check(probe):
    exe = EXE.read_bytes()
    if sha256(exe).hexdigest() != DIGEST:
        raise ValueError("Expected DNCDPRG.EXE CD 3.7")
    rows = check_output([probe.resolve(), "--dos"], cwd=EXE.parents[1], text=True)
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    write, read = cpu.mem_write, cpu.mem_read
    write(0x10000, exe[512:0xf6b0])
    write(0x20000, exe[0xf6b0:0x1336c])
    cpu.reg_write(CS, 0x1000)
    cpu.reg_write(DS, 0x2000)
    cpu.reg_write(SS, 0x2000)
    write(0x2fff0, pack("<H", 0xf400))
    write(0x2d828, pack("<H", 42))

    def run(address, end=0x1f400):
        cpu.reg_write(SP, 0xfff0)
        cpu.emu_start(address, end, count=100000)
        if cpu.reg_read(IP) != end - 0x10000:
            raise ValueError(f"DOS routine {address:X} failed to return")

    # Verify the reference deadlines used by tests/window_audio.c and
    # tests/intro.c. Keep the DOS animation counters and conditional
    # calls. Replace the graphics, polling delay and driver callbacks.
    released = []
    write(0x1ac30, b"\xc3")
    write(0x14801, bytes.fromhex("ff d5 90"))  # call bp instead of waiting
    write(0x14822, b"\x90" * (0x14834 - 0x14822))
    write(0x14840, bytes.fromhex("59 c3"))     # pop cx, ret
    write(0x14816, b"\x90" * 3)              # omit music changes
    hook = cpu.hook_add(UC_HOOK_CODE,
        lambda *_: released.append(read(0x24731, 1)[0]), begin=0x1ac30, end=0x1ac30)
    for start, direction, poses in ((0, 1, [13, 26]), (31, 255, [13])):
        released.clear()
        cpu.reg_write(CX, direction)
        write(0x24731, bytes([start]))
        run(0x147fb)
        if released != poses:
            raise ValueError(f"Unexpected aircraft release poses {released}")
    cpu.hook_del(hook)
    released.clear()
    drawn = []
    write(0x12649, b"\x90" * 3)
    frame_hook = cpu.hook_add(UC_HOOK_CODE, lambda *_: drawn.append(1),
                              begin=0x12649, end=0x12649)
    release_hook = cpu.hook_add(UC_HOOK_CODE, lambda *_: released.append(len(drawn)),
                                begin=0x1ac30, end=0x1ac30)
    run(0x1263b, 0x12661)
    cpu.hook_del(frame_hook)
    cpu.hook_del(release_hook)
    if released != [19] or len(drawn) != 30:
        raise ValueError(f"Shipment loop released at {released} across {len(drawn)} records")
    print("Verified DOS takeoff, landing and shipment loop release cues")

    counts = Counter()
    for row in rows.splitlines():
        kind, *fields = row.split()
        values = list(map(int, fields))
        if kind == "menu":
            flags, *actual = values
            write(0x2dbc8, pack("<H", (flags & 1) << 8))
            write(0x22943, bytes([16 if flags & 2 else 0]))
            write(0x23810, bytes([flags >> 2]))
            run(0x1ac3a)
            selected = cpu.reg_read(CX) & 255
            expected = [-1 if selected == 255 else selected]
            expected += [unpack("<H", read(0x2201c + 4*i, 2))[0] for i in range(5)]
        elif kind == "scene":
            offsets = [0x4774, 0x46d9, 0xdd03, 0xfb, 0xc6, 0xea, 0x2a, 4, 5, 6, 0x11c9]
            for offset, value in zip(offsets, values):
                write(0x20000 + offset, bytes([value]))
            run(0x1aa96)
            expected, actual = cpu.reg_read(AX) & 255, values[-1]
        elif kind == "gap":
            previous, tick, voice, opening, *actual = values
            write(0x2dbd2, pack("<H", previous))
            write(0x2ce7a, pack("<H", tick))
            write(0x2dc2b, bytes([voice]))
            write(0x2227d, bytes([opening]))
            write(0x23810, bytes([1]))
            write(0x2dbcd, bytes(1))
            # Stop on the next-track branch, before invoking a driver.
            write(0x2fff0, pack("<H", 0xad18))
            cpu.reg_write(SP, 0xfff0)
            cpu.emu_start(0x1ace6, 0x1ad18, count=100)
            ip = cpu.reg_read(IP)
            write(0x2fff0, pack("<H", 0xf400))
            if ip != 0xad18:
                raise ValueError(f"Unexpected gap return {ip:X}")
            expected = [int(cpu.reg_read(SP) == 0xfff0), unpack("<H", read(0x2dbd2, 2))[0]]
        elif kind == "shuffle":
            write(0x2ce7a, pack("<H", values[0]))
            run(0x1acbf)
            expected, actual = list(read(0x237fa, 9)), list(map(int, fields[1]))
        else:
            raise ValueError(row)
        if expected != actual:
            raise ValueError(f"{row} DOS {expected} native {actual}")
        counts[kind] += 1
    if counts != dict(menu=16, scene=4096, gap=4096, shuffle=128):
        raise ValueError(counts)
    print("Matched DOS music controls", dict(counts))


if __name__ == "__main__":
    check(Path(sys.argv[1] if len(sys.argv)>1 else "build/Release/music_test.exe"))
