"""Compare CD 3.7 report lookup, insertion and retirement with messages.c."""
from hashlib import sha256
from io import BytesIO
from pathlib import Path
from struct import pack
from subprocess import check_output
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
from unicorn.x86_const import (UC_X86_REG_CS as CS, UC_X86_REG_DS as DS,
    UC_X86_REG_ES as ES, UC_X86_REG_SS as SS, UC_X86_REG_SP as SP,
    UC_X86_REG_IP as IP, UC_X86_REG_AX as AX, UC_X86_REG_DI as DI,
    UC_X86_REG_EFLAGS as FLAGS)
from check_save import EXE, DIGEST


def compare(probe):
    exe = EXE.read_bytes()
    if sha256(exe).hexdigest() != DIGEST:
        raise ValueError("Expected the supplied CD 3.7 executable")
    trace = BytesIO(check_output([probe.resolve(), "--queue"], cwd=EXE.parents[1]))
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    cpu.mem_write(0x10000, exe[512:0xf6b0])
    cpu.reg_write(CS, 0x1000)
    for reg in DS, SS, ES:
        cpu.reg_write(reg, 0x2000)
    cpu.mem_write(0x2000a, b"\1")
    cpu.mem_write(0x2114e, pack("<H", 0x100))

    def run(start, stop=0x1f400):
        cpu.reg_write(SP, 0xfff0)
        cpu.mem_write(0x2fff0, pack("<H", 0xf400))
        cpu.emu_start(start, stop, count=1000)
        if cpu.reg_read(IP) != stop-0x10000:
            raise ValueError(f"Case {case}, {start:x} did not reach {stop:x}")

    def check(label):
        native = trace.read(42)
        dos = cpu.mem_read(0x2118f, 42)
        if dos != native:
            raise ValueError(f"Case {case}, {label}: DOS {dos.hex()} C {native.hex()}")

    for case in range(11*32):
        initial = trace.read(42)
        for entry in 0x12a34, 0x12a7f, 0x129f0:
            cpu.mem_write(0x2118f, initial)
            cpu.reg_write(AX, 0xf08)
            cpu.reg_write(DI, 0x100)
            if entry != 0x12a34 or initial[1]:
                run(entry)
            check(f"{entry:x}")

        for actor in 0, 15:
            cpu.mem_write(0x2118f, initial)
            cpu.mem_write(0x247c4, pack("<H", actor))
            # After check_actor_event fails, 13533 loads actor and site.
            # Test carry at 1353D, bypass the speech display at 12B00.
            run(0x13533, 0x1353d)
            event = 0
            if cpu.reg_read(FLAGS) & 1:
                event = cpu.reg_read(AX) & 255
                run(0x13542, 0x1354c)
            if trace.read(1) != bytes([event]):
                raise ValueError(f"Case {case}, actor {actor}: expected report {event}")
            check(f"actor {actor}")
    if trace.read(1):
        raise ValueError("Unexpected queue data")
    print("Matched 352 queues, 704 speaker searches and all 42 queue bytes after each operation")


if __name__ == "__main__":
    compare(Path(sys.argv[1] if len(sys.argv)>1 else "build/Release/messages_test.exe"))
