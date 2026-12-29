"""Advance game time through DOS 10FD9 in lockstep with time_advance.

sim_probe builds varied mid-game states (orders, stock, marches, attacks,
story stages) and records the state before and after each advance. Each
step loads the C state into DOS memory, runs 10FD9 for the same number of
phases and compares the world, session, script, story history, random
seeds, the ecology column seed, timed callbacks and the terrain map.
"""
from hashlib import sha256
from struct import pack
from subprocess import Popen, PIPE
from pathlib import Path
import sys

from unicorn import Uc, UcError, UC_ARCH_X86, UC_MODE_16
import unicorn.x86_const as reg
from check_save import DIGEST, EXE

MAP = 0xc5f9
# (address, size) in the order sim_probe writes them.
BLOCKS = (("world", 0x20000, 0x1261), ("session", 0x246d6, 0x188),
          ("script", 0x2aa76, 0x11f8), ("history", 0x100aa, 0xa2),
          ("seeds", 0x2d824, 6), ("ecology seed", 0x165b4, 2),
          ("target", 0x2d816, 4), ("callbacks", 0x2dc66, 0x7e),
          ("selected troop", 0x21954, 1), ("time pause", 0x22788, 1))
# Presentation the C runs only with a display: sky fade target, clock panel, map or globe
# refresh, troop markers and the attack animation. Story scenes stop at
# their presentation boundary as in check_story.py.
STUBS = (0x139b9, 0x11a0f, 0x11c18, 0x18461, 0x1846c, 0x18326, 0x10b21,
         0x11774, 0x12ffb)


def describe(k, before, dos, native):
    """The site or troop record around a world mismatch."""
    for base, size, count, kind in ((0x100, 28, 70, "site"), (0x8aa, 27, 67, "troop")):
        if base <= k < base + size * count:
            i = (k - base) // size
            start = base + i * size
            return (f"{kind} {i + 1} field +{k - start:02x}: before "
                    f"{before[start:start+size].hex()}\n  DOS {dos[start:start+size].hex()}"
                    f"\n    C {native[start:start+size].hex()}")
    return f"world +{k:04x} before {before[k:k+8].hex()}"


def check(probe):
    exe = EXE.read_bytes()
    if sha256(exe).hexdigest() != DIGEST:
        raise ValueError("Expected DNCDPRG.EXE CD 3.7")
    process = Popen([Path(probe).resolve()], cwd=EXE.parents[1], stdout=PIPE)
    data = process.stdout

    def read(n):
        b = data.read(n)
        if len(b) != n:
            raise ValueError("Truncated sim_probe trace")
        return b

    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    write = cpu.mem_write
    write(0x10000, exe[512:0xf6b0])
    write(0x20000, exe[0xf6b0:0x1336c])
    for address in STUBS:
        write(address, b"\xc3")
    # 13971 loads the sky palette around storing the bank in 46D6.
    write(0x13971, bytes.fromhex("88d830e4a2d646c3"))
    write(0x30000, read(int.from_bytes(read(2), "little")))
    write(0x2aa72, pack("<HH", 0, 0x3000))
    write(0x50000, read(int.from_bytes(read(2), "little")))
    write(0x24948, read(99 * 8))
    write(0x24880, read(99 * 2))
    write(0x2dcfe, pack("<HH", 0x62fc, 0x4000))
    terrain = None

    def load():
        nonlocal terrain
        values = [read(size) for _, _, size in BLOCKS]
        if read(1)[0]:
            terrain = read(MAP)
        return values

    steps = phases = 0
    while True:
        count = read(1)[0]
        if not count:
            break
        before = load()
        for (_, address, _), value in zip(BLOCKS, before):
            write(address, value)
        write(0x40000, terrain)
        # The far pointer to the COMMAND1 bank lives inside the session.
        native_bank = bytes(cpu.mem_read(0x247ac, 4))
        write(0x247ac, pack("<HH", 0, 0x5000))
        for name, value in (("CS", 0x1000), ("DS", 0x2000), ("SS", 0x2000),
                            ("ES", 0x2000), ("SP", 0xfff0), ("CX", count)):
            cpu.reg_write(getattr(reg, "UC_X86_REG_" + name), value)
        write(0x2fff0, pack("<H", 0xf400))
        try:
            cpu.emu_start(0x10fd9, 0x1f400, count=20000000)
        except UcError:
            pass
        if cpu.reg_read(reg.UC_X86_REG_IP) != 0xf400:
            raise RuntimeError(f"step {steps} stopped at "
                               f"{cpu.reg_read(reg.UC_X86_REG_CS):04x}:"
                               f"{cpu.reg_read(reg.UC_X86_REG_IP):04x}")
        write(0x247ac, native_bank)
        expected = load() + [terrain]
        layout = BLOCKS + (("map", 0x40000, MAP),)
        for (name, address, size), native in zip(layout, expected):
            dos = bytes(cpu.mem_read(address, size))
            if dos != native:
                k = next(i for i in range(size) if dos[i] != native[i])
                if name == "world":
                    print(describe(k, before[0], dos, native), file=sys.stderr)
                raise ValueError(f"step {steps} ({count} phases) {name} +{k:04x} "
                                 f"DOS {dos[k:k+8].hex()} C {native[k:k+8].hex()}")
        steps += 1
        phases += count
    if data.read(1) or process.wait():
        raise ValueError("sim_probe failed")
    print(f"Matched {steps} DOS 10FD9 advances ({phases} phases) of mixed mid-game states")


if __name__ == "__main__":
    check(sys.argv[1] if len(sys.argv) > 1 else "build/Release/sim_probe.exe")
