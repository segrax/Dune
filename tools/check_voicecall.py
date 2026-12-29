"""Call the dialogue voice streams of the CD code in lockstep with portrait.c.

voicecall_probe calls 1A6CC prepare_actor_voice on random speakers and
phrase words (and its FFFFh obituary form with the CS:1A6D3 immediate),
1A75C, the 1A7C2 timed callback as the device drains, 1A789, 1A7A5 and
1A553 up to its 1ABA9 tail jump, with the real 1A8BC, 19123, 1D617,
1D61D, 1A83F, 1A90B, 1A93F, 1A9B9, 1A9A1, 1AC14, 1ADE0 and 1ADED.
F1FB try_open_resource looks up the 37DA name in DUNE.DAT (handle 1, the
member at offset 0 in AX:DX and its size in BP:CX, or carry), and INT 21h
seeks, reads and closes that member. The far entries 396D+4j record as in
check_soundcall.py, and 19DE3, the mouth draw, returns at once. The name,
DC26h..DC31h, 3811..3823, DBC0, the faders, the first two blocks of the
buffer, 1F80, the CS:1A6D3 byte and the driver log are compared after
every call, with the check_simcall.py state blocks.
"""
import sys
from struct import pack, unpack

from unicorn import UC_HOOK_CODE, UC_HOOK_INTR
import unicorn.x86_const as reg
from check_save import EXE
from check_simcall import check
from check_soundcall import STUB, stub


def members():
    """DUNE.DAT: a count, then 25-byte records of a 16-byte name, the
    size and the offset."""
    dat = (EXE.parent / "DUNE.DAT").read_bytes()
    count, = unpack("<H", dat[:2])
    index = {}
    for i in range(count):
        record = dat[2 + 25 * i:27 + 25 * i]
        size, offset = unpack("<II", record[16:24])
        index[record[:16].split(b"\0")[0].upper()] = (offset, size)
    return dat, index


def setup(cpu):
    for j in range(15):
        cpu.mem_write(STUB + 0x20 * j, stub(j))
        cpu.mem_write(0x2396d + 4 * j, pack("<HH", (STUB + 0x20 * j) & 0xffff, 0x1000))
    cpu.mem_write(0x1ae32, pack("<H", 0x2000))  # test_voice_device's DS
    cpu.mem_write(0x19de3, b"\xc3")  # the mouth draw
    cpu.mem_write(0x1f1fb, b"\xc3")
    dat, index = members()
    member = [0, 0]  # offset, size
    position = 0

    def open_resource(cpu, address, size, _):
        nonlocal position
        at = (cpu.reg_read(reg.UC_X86_REG_DS) << 4) + cpu.reg_read(reg.UC_X86_REG_DX)
        name = bytes(cpu.mem_read(at, 16)).split(b"\0")[0].replace(b" ", b"").upper()
        flags = cpu.reg_read(reg.UC_X86_REG_FLAGS)
        if name not in index:
            cpu.reg_write(reg.UC_X86_REG_FLAGS, flags | 1)
            return
        member[:] = index[name]
        position = 0
        cpu.reg_write(reg.UC_X86_REG_BX, 1)
        cpu.reg_write(reg.UC_X86_REG_AX, 0)
        cpu.reg_write(reg.UC_X86_REG_DX, 0)
        cpu.reg_write(reg.UC_X86_REG_CX, member[1] & 0xffff)
        cpu.reg_write(reg.UC_X86_REG_BP, member[1] >> 16)
        cpu.reg_write(reg.UC_X86_REG_FLAGS, flags & ~1)

    cpu.hook_add(UC_HOOK_CODE, open_resource, begin=0x1f1fb, end=0x1f1fb)

    def dos(cpu, number, _):
        nonlocal position
        if number != 0x21:
            raise RuntimeError(f"INT {number:02X}")
        function = cpu.reg_read(reg.UC_X86_REG_AX) >> 8
        if function == 0x42:
            position = cpu.reg_read(reg.UC_X86_REG_CX) << 16 | cpu.reg_read(reg.UC_X86_REG_DX)
        elif function == 0x3f:
            count = max(0, min(cpu.reg_read(reg.UC_X86_REG_CX), member[1] - position))
            target = (cpu.reg_read(reg.UC_X86_REG_DS) << 4) + cpu.reg_read(reg.UC_X86_REG_DX)
            start = member[0] + position
            cpu.mem_write(target, dat[start:start + count])
            position += count
            cpu.reg_write(reg.UC_X86_REG_AX, count)
        elif function != 0x3e:
            raise RuntimeError(f"INT 21h AH={function:02X}")
        cpu.reg_write(reg.UC_X86_REG_FLAGS, cpu.reg_read(reg.UC_X86_REG_FLAGS) & ~1)

    cpu.hook_add(UC_HOOK_INTR, dos)


# 1A553 stops at its 1ABA9 tail jump.
PATCHES = {0x1a553: ((0x1aba9, b"\xc3"),)}

if __name__ == "__main__":
    check(sys.argv[1] if len(sys.argv) > 1 else "build/Release/voicecall_probe.exe",
          patches=PATCHES, setup=setup, what="dialogue voice streams")
