"""Compare Duncan's dialogue, spice deductions and deadlines with CD 3.7."""
from hashlib import sha256
from io import BytesIO
from pathlib import Path
from struct import pack
from subprocess import check_output
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
from unicorn.x86_const import (UC_X86_REG_CS as CS, UC_X86_REG_DS as DS,
    UC_X86_REG_ES as ES, UC_X86_REG_SS as SS, UC_X86_REG_SP as SP,
    UC_X86_REG_IP as IP)
from check_save import EXE, DIGEST


def compare(probe):
    exe = EXE.read_bytes()
    if sha256(exe).hexdigest() != DIGEST:
        raise ValueError("Expected the supplied CD 3.7 executable")
    trace = BytesIO(check_output([probe.resolve(), "--dos"], cwd=EXE.parents[1]))
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    cpu.mem_write(0x10000, exe[512:0xf6b0])
    cpu.mem_write(0x20000, exe[0xf6b0:0x1336c])
    cpu.reg_write(CS, 0x1000)
    for reg in DS, SS, ES:
        cpu.reg_write(reg, 0x2000)
    # Save record, masked random generator, dialogue choice, stop and defeat flags.
    fields = [(0, 0x1261), (0xd824, 2), (0x476d, 1), (0x47a8, 1), (0x46d9, 1)]
    for case in range(512):
        for entry in 0x12239, 0x124ee, 0x135c8, 0x124a3, 0x120a4:
            for offset, size in fields:
                cpu.mem_write(0x20000+offset, trace.read(size))
            cpu.reg_write(SP, 0xfff0)
            cpu.mem_write(0x2fff0, pack("<H", 0xf400))
            # 125DD starts the connection animation after bookkeeping.
            stop = 0x125dd if entry == 0x135c8 else 0x1f400
            cpu.emu_start(entry, stop, count=100000)
            if cpu.reg_read(IP) != stop-0x10000:
                raise ValueError(f"Case {case}, {entry:x} failed to reach {stop:x}")
            for offset, size in fields:
                native = trace.read(size)
                dos = cpu.mem_read(0x20000+offset, size)
                if len(native) != size:
                    raise ValueError("Truncated payment record")
                if native != dos:
                    i = next(i for i, v in enumerate(native) if v != dos[i])
                    raise ValueError(f"Case {case}, {entry:x}, DS {offset+i:04x}, "
                                     f"DOS {dos[i]} C {native[i]}")
    if trace.read(1):
        raise ValueError("Unexpected payment record")
    print("Matched 512 DOS quotes, choices, shipment deductions, responses and deadline checks")


if __name__ == "__main__":
    compare(Path(sys.argv[1] if len(sys.argv)>1 else "build/Release/messages_test.exe"))
