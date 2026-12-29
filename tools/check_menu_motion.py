"""Compare native command motion to CD 1D316, 1D280 and DNVGA 3382."""
from hashlib import sha256
from io import BytesIO
from pathlib import Path
from struct import pack, unpack
from subprocess import check_output
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
from unicorn import x86_const as reg
from check_attack import CS, DS, SHEET, VGA, SCREEN, EXE_HASH, resource
from check_caption import select_font


def check(native):
    exe = Path("data/DNCDPRG.EXE").read_bytes()
    if sha256(exe).hexdigest() != EXE_HASH:
        raise ValueError("Expected supplied DNCDPRG.EXE CD 3.7")
    trace = BytesIO(check_output([Path(native).resolve(), "--dos"]))
    driver = resource(trace)
    fonts = {name: resource(trace) for name in (b"DNCHAR.BIN", b"DNCHAR2.BIN")}
    icons = resource(trace)
    back, scratch = 0x60000, 0x70000
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    read, write = cpu.mem_read, cpu.mem_write
    write(CS, exe[0x200:])
    write(VGA + 0x100, driver)
    write(VGA + 0x1a1, b"\0")
    write(SHEET, icons)
    write(DS + 0xdbb0, icons[:2] + pack("<H", SHEET >> 4))
    write(DS + 0x2784, b"\0\0")  # ICONES is already selected
    write(DS + 0xdbd6, pack("<5H", back >> 4, SCREEN >> 4, SCREEN >> 4, 0, scratch >> 4))
    write(DS + 0x2514, pack("<HH", 0xcfec, 0xd46c))
    write(DS + 0xd834, pack("<4H", 0, 0, 320, 200))
    write(DS + 0xfffc, pack("<H", 0xf400))
    for i in range(48):
        write(DS + 0x38b5 + 4*i, pack("<HH", 0x100 + 3*i, VGA >> 4))
    for name, value in dict(CS=CS >> 4, DS=DS >> 4, SS=DS >> 4).items():
        cpu.reg_write(getattr(reg, "UC_X86_REG_" + name), value)

    def run(entry):
        cpu.reg_write(reg.UC_X86_REG_SP, 0xfffc)
        cpu.emu_start(entry, 0x1f400, count=2000000)
        if cpu.reg_read(reg.UC_X86_REG_IP) != 0xf400:
            raise ValueError(f"{entry:x} stopped at {cpu.reg_read(reg.UC_X86_REG_IP):04x}")

    def compare(actual):
        dos = read(SCREEN + 320*152, 320*48)
        if dos != actual:
            i = next(i for i, v in enumerate(dos) if actual[i] != v)
            raise ValueError(f"lang {language} tick {tick} at ({i%320},{152+i//320}) "
                             f"DOS {dos[i]} C {actual[i]}")

    # Tick the DOS counter at each timer poll or speech update. Sampling
    # every boundary uses the DOS loop deadlines, including tick wrap.
    def timer(cpu, address, size, data):
        nonlocal tick
        if tick in deadlines:
            compare(trace.read(320*48))
        if (10 <= tick < 112) != (address == 0x1a7c2):
            raise ValueError(f"unexpected wait routine {address:x} on tick {tick}")
        tick += 1
        write(DS + 0xce7a, pack("<H", (65500 + tick) & 65535))

    deadlines = {0, *range(10, 113, 6)}
    write(0x1a7c2, b"\xc3")
    for address in (0x1e393, 0x1a7c2):
        cpu.hook_add(UC_HOOK_CODE, timer, begin=address, end=address)
    tick = 0
    for movie, pending in [(1, 0), (0, 128)]:
        write(DS + 0x35a6, pack("<H", movie))
        write(DS + 0xdce6, bytes([pending]))
        run(0x1d316)
        run(0x1d280)
        if tick or read(DS + 0xdce6, 1)[0] != (pending | (not movie)):
            raise ValueError("unexpected animation when inhibited")
    for language in range(1, 8):
        select_font(cpu, fonts, language)
        write(DS + 2, pack("<H", (language-1)*299))
        write(DS + 0xdce6, b"\0")
        write(DS + 0xce7a, pack("<H", 65500))
        tick = 0
        write(SCREEN + 320*152, trace.read(320*48))
        incoming = trace.read(320*48)
        write(back + 320*152, incoming)
        run(0x1d316)
        run(0x1d280)
        if tick != 122 or read(DS + 0xdce6, 1)[0]:
            raise ValueError("incomplete DOS animation")
        compare(incoming)
    if trace.read(1):
        raise ValueError("unused menu samples")
    print("Matched 140 menu HUD frames in seven languages and 122 ticks per transition")


if __name__ == "__main__":
    check(sys.argv[1])
