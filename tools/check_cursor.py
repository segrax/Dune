"""Replay keyboard pointer motion with DOS hardware cursor writes disabled."""
from hashlib import sha256
from pathlib import Path
from struct import pack, unpack
from subprocess import check_output
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, x86_const as reg
from check_attack import CS, DS, EXE_HASH


def compare(native):
    exe = Path("data/DNCDPRG.EXE").read_bytes()
    if sha256(exe).hexdigest() != EXE_HASH:
        raise ValueError("Expected supplied CD 3.7")
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    write, read = cpu.mem_write, cpu.mem_read
    write(CS, exe[0x200:])
    cpu.reg_write(reg.UC_X86_REG_CS, CS >> 4)
    cpu.reg_write(reg.UC_X86_REG_DS, DS >> 4)
    cpu.reg_write(reg.UC_X86_REG_SS, DS >> 4)
    cpu.reg_write(reg.UC_X86_REG_SP, 0xfffc)
    write(DS+0x2942, b"\x40")
    trace = check_output([Path(native).resolve(), "--dos"]).splitlines()
    if len(trace) != 8192:
        raise ValueError("Incomplete cursor trace")
    for row, line in enumerate(trace):
        i, tick, *actual = map(int, line.split())
        if row % 32 == 0:
            write(DS+0xdc36, pack("<6H", i, i%200, 0, 319, 0, 199))
            write(DS+0xdc4a, pack("<BBHH", 251, 100, 319-i, 199-i%200))
        write(DS+0xce7a, pack("<H", tick))
        write(DS+0xdc34, b"\x01")
        if read(DS+0xdc4b, 1)[0]:
            cpu.emu_start(0x1d962, 0x1d9cf, count=128)
            if cpu.reg_read(reg.UC_X86_REG_IP) != 0xd9cf:
                raise ValueError("Cursor routine failed to return")
        expected = [*unpack("<HH", read(DS+0xdc36,4)), *read(DS+0xdc4a,2),
                    1-read(DS+0xdc34,1)[0]]
        if actual != expected:
            raise ValueError(f"row {row}: DOS {expected}, C {actual}")
    print(f"Matched {len(trace)} DOS pointer samples across 256 trajectories")


if __name__ == "__main__":
    compare(sys.argv[1])
