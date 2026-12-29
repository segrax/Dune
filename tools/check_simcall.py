"""Call single DOS game routines in lockstep with their C translations.

simcall_probe takes the mid-game states of sim_probe, varies the troop or
site a routine works on and records, per call, the DOS entry with its
registers, the state before and after the C routine and the registers or
flags the routine returns. Each call loads the C state into DOS memory,
runs the routine with the presentation stubs of check_sim.py and compares
the same memory blocks and the returned registers.
"""
from hashlib import sha256
from struct import pack, unpack
from subprocess import Popen, PIPE
from pathlib import Path
import sys

from unicorn import Uc, UcError, UC_ARCH_X86, UC_MODE_16
import unicorn.x86_const as reg
from check_save import DIGEST, EXE
from check_sim import BLOCKS, MAP, STUBS, describe

REGS = ("AX", "BX", "CX", "DX", "SI", "DI", "BP")
SEGMENTS = ("DS", "ES")  # codes 7 and 8 set a segment
FLAGS = {0x20: 0, 0x21: 6}  # carry, zero bit in FLAGS
MEM = 0x40  # a DS word, its offset first
DATA = 0x41  # a block of memory: its length, linear address and bytes
# 17317 returns at its 11B8D tail jump, the twenty DDB0 waits return at once.
# 1CFA0 reads DBC8 through test_voice_device with DS relocated as in
# check_mixer.py.
PATCHES = {0x17317: ((0x1ddb0, b"\xc3"), (0x17396, b"\xc3")),
           0x1cfa0: ((0x1ae32, pack("<H", 0x2000)),),
           # 1388D: the sky resource is resident (1C1F4); 1398C and 139B9
           # write the palette and here mark DS:F604 and DS:F605.
           0x1388d: ((0x1c1f4, b"\xc3"), (0x1398c, bytes.fromhex("c60604f601c3")),
                     (0x139b9, bytes.fromhex("c60605f601c3"))),
           # The attack sheet is resident at DBB0 (1C13B). 10ACD's page,
           # tile, sprite, backdrop and effect calls are check_attack.py's.
           0x10c3b: ((0x1c13b, b"\xc3"),),
           0x10acd: tuple((a, b"\xc3") for a in (0x1c13b, 0x1c07c, 0x1c370, 0x1c21b,
                                                  0x1c412, 0x1ab15))}
# The mixer cases point the driver entries at this stub: it stores AX at
# DS:F600 and BX at DS:F602, then returns far.
DRIVER = (0x1f500, bytes.fromhex("a300f6891e02f6cb"))


def check(probe, patches=None, setup=None, what="mixed mid-game states"):
    """patches adds per-entry byte patches; setup(cpu) installs extra
    stubs or hooks (ports, driver recorders) once before the first call."""
    patches = {**PATCHES, **(patches or {})}
    exe = EXE.read_bytes()
    if sha256(exe).hexdigest() != DIGEST:
        raise ValueError("Expected DNCDPRG.EXE CD 3.7")
    process = Popen([Path(probe).resolve()], cwd=EXE.parents[1], stdout=PIPE)
    data = process.stdout

    def read(n):
        b = data.read(n)
        if len(b) != n:
            raise ValueError("Truncated simcall_probe trace")
        return b

    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    write = cpu.mem_write
    write(0x10000, exe[512:0xf6b0])
    write(0x20000, exe[0xf6b0:0x1336c])
    for address in STUBS:
        write(address, b"\xc3")
    write(0x13971, bytes.fromhex("88d830e4a2d646c3"))
    write(*DRIVER)
    if setup:
        setup(cpu)
    write(0x30000, read(int.from_bytes(read(2), "little")))
    write(0x2aa72, pack("<HH", 0, 0x3000))
    write(0x50000, read(int.from_bytes(read(2), "little")))
    write(0x24948, read(99 * 8))
    write(0x24880, read(99 * 2))
    write(0x2dcfe, pack("<HH", 0x62fc, 0x4000))
    # The MAP2.HSQ regions that 10169 reads through DBB0.
    write(0x60000, read(int.from_bytes(read(2), "little")))
    # 10169 loads MAP2 (1C13E); 1D9D2 first steps the music playlist (1ACE6).
    for address in (0x1c13e, 0x1ace6):
        write(address, b"\xc3")
    terrain = None

    def load():
        nonlocal terrain
        values = [read(size) for _, _, size in BLOCKS]
        if read(1)[0]:
            terrain = read(MAP)
        return values

    calls = {}
    while read(1)[0]:
        entry = unpack("<I", read(4))[0]
        regs = []
        for _ in range(read(1)[0]):
            code, value = unpack("<BH", read(3))
            if code == DATA:
                address = unpack("<I", read(4))[0]
                regs.append((code, read(value), address))
                continue
            regs.append((code, value, unpack("<H", read(2))[0] if code == MEM else 0))
        # DS words a call sets are put back after its comparison.
        restore = [(0x20000 + offset, bytes(cpu.mem_read(0x20000 + offset, 2)))
                   for code, _, offset in regs if code == MEM]
        before = load()
        for (_, address, _), value in zip(BLOCKS, before):
            write(address, value)
        write(0x40000, terrain)
        native_bank = bytes(cpu.mem_read(0x247ac, 4))
        write(0x247ac, pack("<HH", 0, 0x5000))
        for name, value in (("CS", 0x1000), ("DS", 0x2000), ("SS", 0x2000),
                            ("ES", 0x2000), ("SP", 0xfff0), ("FLAGS", 2)):
            cpu.reg_write(getattr(reg, "UC_X86_REG_" + name), value)
        for name in REGS:
            cpu.reg_write(getattr(reg, "UC_X86_REG_" + name), 0)
        for code, value, offset in regs:
            if code == MEM:
                write(0x20000 + offset, pack("<H", value))
            elif code == DATA:
                write(offset, value)
            elif code >= len(REGS):
                cpu.reg_write(getattr(reg, "UC_X86_REG_" + SEGMENTS[code - len(REGS)]), value)
            else:
                cpu.reg_write(getattr(reg, "UC_X86_REG_" + REGS[code]), value)
        write(0x2fff0, pack("<H", 0xf400))
        saved = [(a, bytes(cpu.mem_read(a, len(b)))) for a, b in patches.get(entry, ())]
        for address, code in patches.get(entry, ()):
            write(address, code)
        try:
            cpu.emu_start(entry, 0x1f400, count=5000000)
        except UcError:
            pass
        for address, code in saved:
            write(address, code)
        n = calls.get(entry, 0)
        if cpu.reg_read(reg.UC_X86_REG_IP) != 0xf400:
            raise RuntimeError(f"{entry:05X} call {n} stopped at "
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
                    diff = [i for i in range(size) if dos[i] != native[i]]
                    for i in sorted({describe(i, before[0], dos, native) for i in diff})[:6]:
                        print(i, file=sys.stderr)
                raise ValueError(f"{entry:05X} call {n} {name} +{k:04x} "
                                 f"DOS {dos[k:k+8].hex()} C {native[k:k+8].hex()}")
        flags = cpu.reg_read(reg.UC_X86_REG_FLAGS)
        for _ in range(read(1)[0]):
            code = read(1)[0]
            if code == DATA:
                length = unpack("<H", read(2))[0]
                address = unpack("<I", read(4))[0]
                native = read(length)
                dos = bytes(cpu.mem_read(address, length))
                if dos != native:
                    k = next(i for i in range(length) if dos[i] != native[i])
                    raise ValueError(f"{entry:05X} call {n} {address:05X}+{k:04x} "
                                     f"DOS {dos[k:k+8].hex()} C {native[k:k+8].hex()}")
                continue
            if code == MEM:
                offset = unpack("<H", read(2))[0]
            value, mask = unpack("<HH", read(4))
            if code == MEM:
                name = f"DS:{offset:04x}"
                dos = unpack("<H", cpu.mem_read(0x20000 + offset, 2))[0]
            elif code in FLAGS:
                name, dos = ("CF", "ZF")[code - 0x20], flags >> FLAGS[code] & 1
            else:
                name, dos = REGS[code], cpu.reg_read(getattr(reg, "UC_X86_REG_" + REGS[code]))
            if (dos ^ value) & mask:
                raise ValueError(f"{entry:05X} call {n} {name} DOS {dos & mask:04x} "
                                 f"C {value & mask:04x}")
        for address, value in reversed(restore):
            write(address, value)
        calls[entry] = n + 1
    if data.read(1) or process.wait():
        raise ValueError("simcall_probe failed")
    print(f"Matched {sum(calls.values())} direct DOS calls of "
          f"{len(calls)} routines on {what}")


if __name__ == "__main__":
    check(sys.argv[1] if len(sys.argv) > 1 else "build/Release/simcall_probe.exe")
