"""Compare the CD 3.7 story handlers, including their reminder side effects."""
from hashlib import sha256
from io import BytesIO
from pathlib import Path
from struct import pack, unpack
from subprocess import check_output
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
from unicorn.x86_const import (UC_X86_REG_AX as AX, UC_X86_REG_CS as CS,
    UC_X86_REG_DS as DS, UC_X86_REG_ES as ES, UC_X86_REG_IP as IP,
    UC_X86_REG_SI as SI, UC_X86_REG_SP as SP, UC_X86_REG_SS as SS)
from check_save import DIGEST, EXE


def check(probe):
    exe = EXE.read_bytes()
    if sha256(exe).hexdigest() != DIGEST:
        raise ValueError("Expected DNCDPRG.EXE CD 3.7")
    data = BytesIO(check_output([Path(probe).resolve(), "--dos"], cwd=EXE.parents[1]))
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    write, reg = cpu.mem_write, cpu.reg_write
    write(0x10000, exe[512:0xf6b0])
    write(0x20000, exe[0xf6b0:0x1336c])
    write(0x2aa72, pack('<HH', 0, 0x3000))
    write(0x30000, data.read(unpack('<H', data.read(2))[0]))
    # Stop at the presentation boundary after the requested scene is stored.
    write(0x11774, b'\xc3')
    write(0x12ffb, b'\xc3')
    blocks = ((0x20000, 0x1261), (0x100aa, 0xa2), (0x2aa76, 0x11f8), (0x2477a, 2))

    def compare(label, entry, ax=0, si=0x5200):
        for address, size in blocks:
            write(address, data.read(size))
        for r, value in [(CS, 0x1000), (DS, 0x2000), (SS, 0x2000), (ES, 0x2000),
                         (SP, 0xfff0), (AX, ax), (SI, si)]:
            reg(r, value)
        write(0x2fff0, pack('<H', 0xf400))
        cpu.emu_start(entry, 0x1f400, count=200000)
        if cpu.reg_read(IP) != 0xf400 or cpu.reg_read(CS) != 0x1000:
            raise RuntimeError(f'{label} stopped at IP={cpu.reg_read(IP):04x}')
        for address, size in blocks:
            actual = data.read(size)
            expected = cpu.mem_read(address, size)
            if actual != expected:
                k = next(i for i in range(size) if actual[i] != expected[i])
                raise ValueError(f'{label} {address+k:05x} C={actual[k:k+8].hex()} DOS={expected[k:k+8].hex()}')

    compare("first stage", 0x1a219)
    for stage in range(4, 109, 4):
        compare(f"stage {stage}", 0x1121f, stage)
    compare("outbreak", 0x11e43)
    for tick in range(32):
        compare(f"treatment {tick}", 0x11d9f)
    compare("contact", 0x11ebe, si=0x8aa)
    for population in range(199, 202):
        compare(f"assault strength {800+population}", 0x11243)
    for old in range(256):
        compare(f"outbreak task {old}", 0x11e43)
        compare(f"charisma {old}", 0x16f78, 1)
    for i in range(256):
        compare(f"prison fort {i}", 0x11f13)
    if data.read(1):
        raise ValueError("unused probe data")
    print("833 story comparisons matched (world, history, dialogue and queued scene)")


if __name__ == "__main__":
    check(sys.argv[1] if len(sys.argv) > 1 else "build/Release/story_test.exe")
