"""Compare the native pause notice with CD 1DE7B up to its key wait."""
from hashlib import sha256
from io import BytesIO
from pathlib import Path
from struct import pack
from subprocess import check_output
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
from unicorn import x86_const as reg
from check_attack import CS, DS, SCREEN, VGA, resource
from check_caption import select_font
from check_save import EXE, DIGEST

WAIT = 0x1ded6  # first poll of the scan 19h state after both phrases


def check(native):
    exe = EXE.read_bytes()
    if sha256(exe).hexdigest() != DIGEST:
        raise ValueError("Expected supplied DNCDPRG.EXE CD 3.7")
    trace = BytesIO(check_output([native.resolve()], cwd=EXE.parents[1]))
    driver = resource(trace)
    fonts = {key: resource(trace) for key in (b"DNCHAR.BIN", b"DNCHAR2.BIN")}
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    write, read = cpu.mem_write, cpu.mem_read

    def put(offset, fmt, *values):
        write(DS + offset, pack("<" + fmt, *values))

    write(CS, exe[0x200:])
    write(VGA + 0x100, driver)
    write(VGA + 0x1a1, b"\0")
    put(0x2514, "2H", 0xcfec, 0xd46c)
    put(0xd834, "4H", 0, 0, 320, 200)
    # 38B9 returns A000h. The front buffer DBD8h is the same VGA page.
    put(0xdbd6, "3H", SCREEN//16, 0xa000, SCREEN//16)
    put(0x47ac, "2H", 0, 0x6000)
    put(0xfffc, "H", 0xf400)
    for i in range(48):
        put(0x38b5 + 4*i, "2H", 0x100 + 3*i, VGA//16)
    for r, value in ((reg.UC_X86_REG_CS, CS//16), (reg.UC_X86_REG_DS, DS//16),
                     (reg.UC_X86_REG_SS, DS//16)):
        cpu.reg_write(r, value)
    pattern = bytes((i*7 + i//320) & 255 for i in range(64000))
    for language in range(1, 8):
        select_font(cpu, fonts, language)
        write(0x60000, resource(trace))
        write(0xa0000, pattern)
        put(0xce9a, "B", 1)       # P held
        put(0xce80, "B", 0xff)    # pause allowed
        put(0xdc46, "B", 0xff)    # cursor already hidden
        cpu.reg_write(reg.UC_X86_REG_SP, 0xfffc)
        cpu.emu_start(0x1de7b, WAIT, count=2000000)
        if cpu.reg_read(reg.UC_X86_REG_IP) != WAIT - CS:
            raise ValueError(f"1DE7B stopped at {cpu.reg_read(reg.UC_X86_REG_IP):04x}")
        if read(DS + 0xdbd6, 2) != b"\0\xa0":
            raise ValueError("1DE7B did not select the VGA page")
        dos = bytes(read(0xa0000, 64000))
        actual = trace.read(64000)
        if len(actual) != 64000:
            raise ValueError("Incomplete pause trace")
        if dos != actual:
            diff = [i for i in range(64000) if dos[i] != actual[i]]
            i = diff[0]
            raise ValueError(f"Language {language}: {len(diff)} differences, first at "
                             f"({i%320},{i//320}) DOS {dos[i]} C {actual[i]}")
    if trace.read(1):
        raise ValueError("Unexpected native output")
    print("Matched 7 CD pause notices against 1DE7B")


if __name__ == "__main__":
    check(Path(sys.argv[1]) if len(sys.argv) > 1 else Path("build/Release/pause_probe.exe"))
