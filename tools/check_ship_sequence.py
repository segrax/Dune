"""Run the CD shipment from its console handshake through disconnect."""
from hashlib import sha256
from io import BytesIO
from pathlib import Path
from struct import pack, unpack
from subprocess import check_output
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
from unicorn import x86_const as reg
from check_attack import CS, DS, SHEET, SCREEN, VGA, resource
from check_save import DIGEST, EXE


def check(native):
    exe = EXE.read_bytes()
    if sha256(exe).hexdigest() != DIGEST:
        raise ValueError("Expected supplied DNCDPRG.EXE CD 3.7")
    trace = BytesIO(check_output([Path(native).resolve(), "--dos"], cwd=EXE.parents[1]))
    driver, comm, stars, icons = (resource(trace) for _ in range(4))
    room, dac = trace.read(64000), bytearray(trace.read(768))
    resume, room_palette = trace.read(64000), trace.read(768)
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    write, read = cpu.mem_write, cpu.mem_read
    write(CS, exe[0x200:])
    write(VGA + 0x100, driver)
    write(VGA + 0x1a1, bytes(4))
    write(VGA + 0x2bf, bytes(dac) * 2)
    for sheet, data, addr in ((21, comm, SHEET), (44, stars, 0x80000), (0, icons, 0x90000)):
        write(addr, data)
        write(DS + 0xd844 + 4 * sheet, data[:2] + pack("<H", addr >> 4))
    back, saved = 0x60000, 0x70000
    write(DS + 0x2784, b"\xff\xff")
    write(DS + 0xdbb4, b"\xff")
    write(DS + 0xdbd6, pack("<5H", back >> 4, SCREEN >> 4, back >> 4, 0, saved >> 4))
    write(DS + 0xd824, pack("<H", 42))
    write(DS + 0xe8, b"\x04")
    write(DS + 0x227d, b"\0")
    write(DS + 0x2570, bytes(2))
    write(DS + 0xdc38, pack("<H", 200))
    write(DS + 0xce7a, bytes(2))
    write(DS + 0xfffc, pack("<H", 0xf400))
    write(SCREEN, room)
    write(back, room)
    for i in range(48):
        write(DS + 0x38b5 + 4*i, pack("<HH", 0x100 + 3*i, VGA >> 4))
    cpu.reg_write(reg.UC_X86_REG_CS, CS >> 4)
    cpu.reg_write(reg.UC_X86_REG_DS, DS >> 4)
    cpu.reg_write(reg.UC_X86_REG_SS, DS >> 4)
    cpu.reg_write(reg.UC_X86_REG_SP, 0xfffc)
    samples, ticks = 0, 0
    cues = []

    def compare(label):
        nonlocal samples
        count, seed = unpack("<HH", trace.read(4))
        if count != len(cues) or seed != unpack("<H", read(DS + 0xd824, 2))[0]:
            raise ValueError(f"Sample {samples} cue count or RNG differs at {label}")
        for field, dos in (("page", read(SCREEN, 64000)), ("DAC", dac)):
            actual = trace.read(len(dos))
            if len(actual) != len(dos):
                raise ValueError(f"Short sample {samples}")
            if actual != dos:
                i = next(i for i in range(len(dos)) if actual[i] != dos[i])
                pos = f"({i%320},{i//320})" if field == "page" else i
                raise ValueError(f"{label} sample {samples} tick {ticks} {field} {pos} DOS {dos[i]} C {actual[i]}")
        samples += 1

    def observe(cpu, address, size, data):
        nonlocal ticks
        if address == VGA + 0xb68:
            start = 3 * cpu.reg_read(reg.UC_X86_REG_BX)
            n = 3 * cpu.reg_read(reg.UC_X86_REG_CX)
            dac[start:start+n] = read(VGA + cpu.reg_read(reg.UC_X86_REG_DX), n)
            return
        if address == 0x12db1:
            if read(DS + 0x47a9, 1) != b"\x01":
                raise ValueError("Expected interrupted room redraw")
            write(back, resume)
            write(saved, resume)
            write(VGA + 0x5bf, room_palette)
            # The replacement room also replaces the sheet palette loads.
            # Mark the injected DAC dirty for DNVGA's next presentation.
            write(VGA + 0x1be, b"\x01" * 257)
            write(DS + 0x2784, b"\xff\xff")
            write(DS + 0xdbb4, b"\xff")
            return
        if address in (0x1ab15, 0x1ac30, 0x1ab4f):
            cues.append(0x100 if address == 0x1ac30 else cpu.reg_read(reg.UC_X86_REG_AL))
            return
        if address == 0x1e35a:
            delay, = unpack("<H", read(DS + cpu.reg_read(reg.UC_X86_REG_SP) + 2, 2))
        elif address >= VGA:
            delay = 1
        else:
            delay = cpu.reg_read(reg.UC_X86_REG_AX)
        compare(f"{address:05X}")
        ticks += delay
        write(DS + 0xce7a, pack("<H", ticks))

    # Room generation is injected from the two SAL captures. The original
    # code runs all console loops, transitions, pan and saved-rectangle blits.
    for address in (0x1ab15, 0x1ab4f, 0x1aba9, 0x1ac30, 0x1e3a0, 0x1de7b,
                    0x1ddb0, 0x12db1, VGA + 0xb68):
        write(address, b"\xc3")
    for address in (0x1ab15, 0x1ab4f, 0x1ac30, 0x1e3a0, 0x1e35a, 0x1ddb0,
                    0x12db1, VGA + 0xb68, VGA + 0x2a5a, VGA + 0x3082):
        cpu.hook_add(UC_HOOK_CODE, observe, begin=address, end=address)
    cpu.emu_start(0x125dd, CS + 0xf400, count=150000000)
    if cpu.reg_read(reg.UC_X86_REG_IP) != 0xf400:
        raise ValueError(f"Stopped at {cpu.reg_read(reg.UC_X86_REG_IP):04X}")
    compare("idle")
    if ticks != 2458 or trace.read(1) or cues != [10, 39, 1, 256, 10, 9]:
        raise ValueError(f"Unexpected elapsed time, sample count or audio cues: {ticks}, {samples}, {cues}")
    print(f"Matched {samples} shipment frames with palettes, RNG states and audio cues")


if __name__ == "__main__":
    check(sys.argv[1])
