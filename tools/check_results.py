"""Execute the CD results page and its six animated bars with DNVGA."""
from hashlib import sha256
from pathlib import Path
from struct import pack
from subprocess import PIPE, Popen
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
from unicorn.x86_const import UC_X86_REG_CS as CS, UC_X86_REG_DS as DS
from unicorn.x86_const import UC_X86_REG_SS as SS, UC_X86_REG_SP as SP, UC_X86_REG_IP as IP
from check_attack import resource, SCREEN, VGA
from check_caption import select_font
from check_save import EXE, DIGEST


def check(trace):
    exe = EXE.read_bytes()
    if sha256(exe).hexdigest() != DIGEST:
        raise ValueError("Expected the supplied CD 3.7 executable")
    driver, frame, icons = (resource(trace) for _ in range(3))
    fonts = {name: resource(trace) for name in (b"DNCHAR.BIN", b"DNCHAR2.BIN")}
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    write, read = cpu.mem_write, cpu.mem_read
    data = 0x1f4b0
    write(0x10000, exe[512:])
    write(VGA+0x100, driver)
    write(VGA+0x1a1, bytes(1))
    for i in range(48):
        write(data+0x38b5+4*i, pack("<HH", 0x100+3*i, VGA//16))
    for i, sheet in enumerate((icons,frame)):
        write((7+i)*65536, sheet)
        write(data+0xd844+4*i, sheet[:2]+pack("<H", (7+i)*4096))
    write(0x90000, trace.read(0xc5f9))
    write(data+0xdd00, pack("<H",0x9000))
    write(data+0xdbd6, pack("<5H", *([SCREEN//16]*5)))
    write(data+0xd834, pack("<4H", 0, 0, 320, 200))
    write(data+0x2514, pack("<2H", 0xcfec, 0xd46c))
    write(data+0x47ac, pack("<2H", 0, 0x6000))
    write(0x1bdf6, bytes([0x90])*3)  # skip cursor restoration
    write(0x1db74, bytes([0xc3]))  # no hardware cursor in the fixture
    cpu.reg_write(CS, 0x1000)
    cpu.reg_write(SS, data//16)
    cpu.reg_write(DS, data//16)

    def execute(start, stop):
        cpu.reg_write(SP, 0xfffc)
        cpu.emu_start(start, stop, count=2000000)
        if cpu.reg_read(IP)!=stop-0x10000:
            raise ValueError(f"{start:x} did not finish at {stop:x}")

    for lang in range(1,8):
        select_font(cpu, fonts, lang)
        command = resource(trace)
        for case in range(7):
            write(0x60000, command)
            write(data, trace.read(0x1261))
            write(SCREEN, bytes([240])*64000)
            write(data+0x2784, bytes([255,255]))
            write(data+0xdbb4, bytes([255]))
            write(VGA+0x5bf, bytes(768))
            # 1BE54 installs the 1BE57 timer and falls into its first step.
            execute(0x1be1d, 0x1be54)
            execute(0x1be57, 0x1bed4)
            for refresh in range(2):
                if refresh:
                    write(data, trace.read(0x1261))
                    execute(0x1bdc8, 0x1bdf9)
                expected = read(data, 0x1261)
                actual = trace.read(len(expected))
                if expected!=actual:
                    i = next(i for i,v in enumerate(expected) if v!=actual[i])
                    raise ValueError(f"case {case} world {i:x} DOS {expected[i]} C {actual[i]}")
                for tick in range(41):
                    if tick:
                        execute(0x1be57, 0x1bed4)
                    expected = read(SCREEN, 64000) + read(VGA+0x5bf, 768)
                    actual = trace.read(len(expected))
                    if len(actual)!=len(expected):
                        raise ValueError("Truncated globe frame")
                    if expected!=actual:
                        i = next(i for i,v in enumerate(expected) if v!=actual[i])
                        raise ValueError(f"lang {lang} case {case} tick {tick}, page or DAC byte {i} "
                                         f"DOS {expected[i]} C {actual[i]}")
    if trace.read(1):
        raise ValueError("Unexpected trailing results frames")
    print("Matched 98 DOS results pages and saved states, 3,920 bar animation frames")


if __name__ == "__main__":
    probe = Path(sys.argv[1] if len(sys.argv)>1 else "build/Release/globe_test.exe")
    with Popen([probe.resolve(), "--dos"], cwd=EXE.parents[1], stdout=PIPE) as process:
        check(process.stdout)
    if process.returncode:
        raise SystemExit(process.returncode)
