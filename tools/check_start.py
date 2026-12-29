"""Compare native set_start_location with CD 108F0 over the world image."""
from hashlib import sha256
from io import BytesIO
from struct import pack, unpack
from subprocess import check_output
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
from unicorn import x86_const as reg
from check_attack import CS, DS
from check_save import EXE, DIGEST

START = 0x108f0
LAYOUT = 0x12d74  # load_room_layout, the tail jump; stubbed with retn
RETURN = 0xf400


def check(native):
    exe = EXE.read_bytes()
    if sha256(exe).hexdigest() != DIGEST:
        raise ValueError("Expected supplied DNCDPRG.EXE CD 3.7")
    trace = BytesIO(check_output([native.resolve()], cwd=EXE.parents[1]))
    size, = unpack("<H", trace.read(2))
    if size != 0x1261:
        raise ValueError(f"Native world is {size:#x} bytes, DOS DS image 1261h")
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    write, read = cpu.mem_write, cpu.mem_read
    write(CS, exe[0x200:])
    write(CS + LAYOUT - 0x10000, b"\xc3")
    for r, value in ((reg.UC_X86_REG_CS, CS//16), (reg.UC_X86_REG_DS, DS//16),
                     (reg.UC_X86_REG_SS, DS//16)):
        cpu.reg_write(r, value)
    cases = 0
    while header := trace.read(4):
        dx, bx = unpack("<2H", header)
        before, after = trace.read(size), trace.read(size)
        write(DS, before)
        write(DS + 0x47a4, b"\xff")
        write(DS + 0x46df, b"\xff")
        write(DS + 0xfffc, pack("<H", RETURN))
        cpu.reg_write(reg.UC_X86_REG_SP, 0xfffc)
        cpu.reg_write(reg.UC_X86_REG_DX, dx)
        cpu.reg_write(reg.UC_X86_REG_BX, bx)
        cpu.emu_start(START, CS + RETURN, count=100)
        if cpu.reg_read(reg.UC_X86_REG_IP) != RETURN:
            raise ValueError(f"108F0 stopped at {cpu.reg_read(reg.UC_X86_REG_IP):x}")
        dos = bytes(read(DS, size))
        if dos != after:
            diff = [i for i in range(size) if dos[i] != after[i]]
            raise ValueError(f"Case {cases} dx {dx:04x} bx {bx:04x} differs at "
                             + " ".join(f"{i:x}" for i in diff[:8]))
        if read(DS + 0x47a4, 1) != b"\0" or read(DS + 0x46df, 1) != b"\0":
            raise ValueError("108F0 left 47A4h or 46DFh set")
        cases += 1
    if cases != 256:
        raise ValueError(f"Expected 256 cases, got {cases}")
    print(f"Matched {cases} start locations against CD 108F0, "
          "including every montage and credit room")


if __name__ == "__main__":
    from pathlib import Path
    check(Path(sys.argv[1]))
