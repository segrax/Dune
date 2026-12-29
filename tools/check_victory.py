"""Compare remote combat victories against the CD 3.7 executable."""
from hashlib import sha256
from io import BytesIO
from pathlib import Path
from struct import pack, unpack
from subprocess import check_output
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
import unicorn.x86_const as reg
from check_save import DIGEST, EXE


def check(probe):
    exe = EXE.read_bytes()
    if sha256(exe).hexdigest() != DIGEST:
        raise ValueError("Expected DNCDPRG.EXE CD 3.7")
    data = BytesIO(check_output([Path(probe).resolve()], cwd=EXE.parents[1]))
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    write, read, put = cpu.mem_write, cpu.mem_read, cpu.reg_write
    write(0x10000, exe[512:0xf6b0])
    write(0x20000, exe[0xf6b0:0x1336c])
    write(0x2d824, pack("<3H", 42, 42, 42))
    size, = unpack("<I", data.read(4))
    write(0x60000, data.read(size))
    write(0x2dcfe, pack("<HH", 0x62fc, 0x6000))
    write(0x24948, data.read(99*8))

    def run(addr):
        put(reg.UC_X86_REG_CS, 0x1000)
        put(reg.UC_X86_REG_SS, 0x2000)
        put(reg.UC_X86_REG_DS, 0x2000)
        put(reg.UC_X86_REG_ES, 0x3000)
        put(reg.UC_X86_REG_SP, 0xfff0)
        write(0x2fff0, pack("<H", 0xf400))
        cpu.emu_start(addr, 0x1f400, count=1000000)
        if cpu.reg_read(reg.UC_X86_REG_IP) != 0xf400:
            raise RuntimeError(f"{addr:X} failed to return at {cpu.reg_read(reg.UC_X86_REG_IP):X}")

    def compare(label, expected):
        actual = data.read(len(expected))
        if actual != expected:
            k = next((j for j, (a, b) in enumerate(zip(actual, expected)) if a != b), len(actual))
            raise ValueError(f"case {i} {label} offset {k:X}: C={actual[k:k+8].hex()} DOS={expected[k:k+8].hex()}")

    defenses = captures = losses = assaults = chains = 0
    i = 0
    previous = None
    while True:
        offset, = unpack("<H", data.read(2))
        if offset == 0:
            break
        initial = data.read(0x1261)
        # The first 400 independent fixtures precede 64 linked engagements.
        # A unit with order 6 keeps fighting in the next iteration.
        if i >= 400:
            if previous is None or previous[0x8ad] != 6:
                chains += 1
            elif previous != initial:
                raise ValueError(f"round {i} failed to resume DOS troop state")
        write(0x20000, initial)
        write(0x246d9, bytes(1))
        put(reg.UC_X86_REG_SI, 0x8aa)
        put(reg.UC_X86_REG_DI, offset)
        run(0x1739e)
        world = read(0x20000, 0x1261)
        compare("world", world)
        if offset == 0x11c and world[0xc2] == 7:
            assaults += 1
        elif world[0x8ad] & 32 and not world[offset+10] & 2:
            losses += 1
        elif world[0x8ad] == 4:
            if world[offset+10] & 8:
                captures += 1
            else:
                defenses += 1
        put(reg.UC_X86_REG_BX, 65535)
        run(0x1e3df)
        next_range = pack("<H", cpu.reg_read(reg.UC_X86_REG_AX))
        compare("seeds and next range value", read(0x2d824, 4) + next_range)
        compare("defeat", read(0x246d9, 1))
        compare("terrain", read(0x60000, size))
        previous = world if i >= 400 else None
        i += 1
    if chains != 64 or i <= 464 or data.read() or not all((defenses, captures, losses, assaults)):
        raise ValueError("Incomplete remote victory comparison")
    print(f"Matched {i} rounds including {defenses} remote defenses, "
          f"{captures} captures, {losses} losses and {assaults} palace assaults")


if __name__ == "__main__":
    check(sys.argv[1])


