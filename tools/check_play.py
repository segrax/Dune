"""Compare small play.c routines of tools/play_probe.c with the CD code.

1456C destination_voice_id runs with DI at the site (or FFFFh for none)
and the site's region and name bytes written there; AX must match. 14AB8
enable_flight_updates must leave 4727 as the port does. 1DE54
consume_escape_key must leave CEE8 and CEE9 as the port does, with ZF set
exactly when the port reports Escape."""
from hashlib import sha256
from io import BytesIO
from pathlib import Path
from struct import pack, unpack
from subprocess import check_output
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
from unicorn import x86_const as reg
from check_attack import CS, DS
from check_save import EXE, DIGEST


def check(native):
    exe = EXE.read_bytes()
    if sha256(exe).hexdigest() != DIGEST:
        raise ValueError("Expected supplied DNCDPRG.EXE CD 3.7")
    trace = BytesIO(check_output([native.resolve()], cwd=EXE.parents[1]))
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    write, read = cpu.mem_write, cpu.mem_read
    write(CS, exe[0x200:])
    write(DS, exe[0xf6b0:0x1336c])
    for r, value in ((reg.UC_X86_REG_CS, CS//16), (reg.UC_X86_REG_DS, DS//16),
                     (reg.UC_X86_REG_SS, DS//16), (reg.UC_X86_REG_ES, DS//16)):
        cpu.reg_write(r, value)

    def take(n):
        data = trace.read(n)
        if len(data) != n:
            raise ValueError("incomplete native trace")
        return data

    def call(entry, **regs):
        for name, value in regs.items():
            cpu.reg_write(getattr(reg, "UC_X86_REG_" + name.upper()), value & 0xffff)
        write(DS + 0xfffc, pack("<H", 0xf400))
        cpu.reg_write(reg.UC_X86_REG_SP, 0xfffc)
        cpu.emu_start(CS + entry, CS + 0xf400, count=10000)
        if cpu.reg_read(reg.UC_X86_REG_IP) != 0xf400:
            raise ValueError(f"{entry:x} did not return")

    counts = {"1456C": 0, "14AB8": 0, "1DE54": 0}
    while (tag := take(1)[0]):
        if tag == 1:
            di, = unpack("<H", take(2))
            names = take(2)
            voice, = unpack("<H", take(2))
            if di != 0xffff:
                write(DS + di, names)
            call(0x1456c, di=di)
            got = cpu.reg_read(reg.UC_X86_REG_AX)
            if got != voice:
                raise ValueError(f"1456C site {di:x} {names.hex()}: DOS {got:x} C {voice:x}")
            counts["1456C"] += 1
        elif tag == 2:
            before, after = take(2)
            write(DS + 0x4727, bytes((before,)))
            call(0x14ab8)
            if read(DS + 0x4727, 1)[0] != after:
                raise ValueError("14AB8 4727 differs")
            counts["14AB8"] += 1
        elif tag == 3:
            scan, escape, scan_after, escape_after, result = take(5)
            write(DS + 0xcee8, bytes((scan, escape)))
            call(0x1de54)
            zf = bool(cpu.reg_read(reg.UC_X86_REG_EFLAGS) & 0x40)
            if (bytes(read(DS + 0xcee8, 2)), zf) != (bytes((scan_after, escape_after)), bool(result)):
                raise ValueError(f"1DE54 scan {scan:x}: DOS {read(DS + 0xcee8, 2).hex()} ZF {zf}")
            counts["1DE54"] += 1
        else:
            raise ValueError(f"unknown record {tag}")
    print("Matched the play routines: " + ", ".join(f"{n} {k}" for k, n in counts.items()))


if __name__ == "__main__":
    check(Path(sys.argv[1]) if len(sys.argv) > 1 else Path("build/Release/play_probe.exe"))
