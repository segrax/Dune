"""Compare COMM animation, sender anchors and RNG with the supplied CD."""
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
    driver, comm = resource(trace), resource(trace)
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    write, read = cpu.mem_write, cpu.mem_read
    write(CS, exe[0x200:])
    write(VGA + 0x100, driver)
    write(VGA + 0x1a1, b"\0")
    write(SHEET, comm)
    write(DS + 0xd844 + 4 * 0x15, comm[:2] + pack("<H", SHEET >> 4))
    write(DS + 0x2784, b"\xff\xff")
    write(DS + 0xdbb4, b"\xff")
    write(DS + 0xdbd6, pack("<3H", *([SCREEN >> 4] * 3)))
    write(DS + 0xd824, pack("<H", 42))
    write(DS + 0x47f8 + 4*9, bytes(12))
    write(DS + 0x227d, b"\0")
    write(DS + 0xfffc, pack("<H", 0xf400))
    write(SCREEN, bytes((i * 13 + i // 320) & 255 for i in range(64000)))
    for i in range(48):
        write(DS + 0x38b5 + 4*i, pack("<HH", 0x100 + 3*i, VGA >> 4))
    cpu.reg_write(reg.UC_X86_REG_CS, CS >> 4)
    cpu.reg_write(reg.UC_X86_REG_DS, DS >> 4)
    cpu.reg_write(reg.UC_X86_REG_SS, DS >> 4)

    def call(entry):
        cpu.reg_write(reg.UC_X86_REG_SP, 0xfffc)
        cpu.emu_start(entry, CS + 0xf400, count=2000000)
        if cpu.reg_read(reg.UC_X86_REG_IP) != 0xf400:
            raise ValueError(f"{entry:05X} failed to return")

    samples = 0

    def compare(label):
        nonlocal samples
        for name, address, size in (("page", SCREEN, 64000), ("DAC", VGA + 0x5bf, 768),
                                    ("seed", DS + 0xd824, 2), ("anchor", DS + 0x47f8 + 4*9, 12)):
            dos = read(address, size)
            actual = trace.read(size)
            if len(actual) != size:
                raise ValueError(f"Truncated {label} {name}")
            if dos != actual:
                i = next(i for i in range(size) if actual[i] != dos[i])
                pos = f"({i%320},{i//320})" if name == "page" else i
                raise ValueError(f"{label} sample {samples} {name} {pos} DOS {dos[i]} C {actual[i]}")
        samples += 1

    def observe(cpu, address, size, data):
        if address == 0x1e35a:
            ticks, = unpack("<H", read(DS + cpu.reg_read(reg.UC_X86_REG_SP) + 2, 2))
            if ticks != 9:
                raise ValueError(f"Unexpected connection wait {ticks}")
            tick, = unpack("<H", read(DS + 0xce7a, 2))
            write(DS + 0xce7a, pack("<H", tick + ticks))
        if address == 0x1e3a0 and cpu.reg_read(reg.UC_X86_REG_AX) != 9:
            raise ValueError("Unexpected signal wait")
        compare(f"{address:05X}")

    # Bypass audio, timer waits and input polling only. Run the original
    # frame loops, sprite dispatcher, DNVGA blits and random_masked.
    for address in (0x1ab15, 0x1aba9, 0x1e3a0, 0x1de7b):
        write(address, b"\xc3")
    for address in (0x12809, 0x1280e, 0x1e3a0, 0x1e35a):
        cpu.hook_add(UC_HOOK_CODE, observe, begin=address, end=address)
    call(0x12806)
    compare("idle")
    for actor in (9, 10, 11):
        call(0x12795)
        write(DS + 0x47a9, bytes([actor]))
        call(0x128b5)
        compare(f"sender {actor}")
        call(0x12773)
        compare("disconnect")
    if samples != 83 or trace.read(1):
        raise ValueError(f"Unexpected COMM trace length after {samples} frames")
    print(f"Matched {samples} COMM pages, palettes, anchors and RNG states")


if __name__ == "__main__":
    check(sys.argv[1])
