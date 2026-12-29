"""Call the game's side of the digital driver in lockstep with speech.c.

soundcall_probe constructs the block headers 3811/3819, the stream 3821
with DBC0/DBC4, the effect 376A, the devices DBC8, the dialogue flag DC2B,
the faders 288E..28B6 and the timed callbacks, and calls 1ABA3, 1AC30,
1AC14, 1AE54, 1A9B9, 1AB92, 1AB15, 1ABDB, 1ABE9, 1A553 (up to its 1ABA9 tail jump) and
the driver loader 1E76A, 1AB4F and 1AB45 on PZ lines and 1A9E7.
The far entries 396D+4j of the separately loaded drivers point at
recording stubs: each appends {j, 0, word, word} to the log at DS:F610
(count at F60E); the opens 396D and 3989 return the device bits at
DS:F6E0 and F6E2. E57B load_driver, F131 exit, 1A8BC and 1A83F record
too, F0B9 load_resource returns the size at F606 and records SI at F608,
and 1A87E's device is scripted: from 1A894 the block 3811 is in state 3
and each 1A898 poll advances CE7Ah until the DS:F6E8th clears 3817 and
381F, as the probe's SpeechClock does. INT 21h
seeks, reads and closes the 3821 stream (F1FB opens it) from the recording the probe puts
at 9000:0000 (size at DS:F6F8). The probe's drivers and SoundPlatform log
the same records from speech.c, and check_simcall.py compares the log
with the state.
"""
import sys
from struct import pack, unpack

from unicorn import UC_HOOK_CODE, UC_HOOK_INTR
import unicorn.x86_const as reg
from check_simcall import check

STUB = 0x1f540  # past the end of the code image
FILE = 0x90000
LOG = bytes.fromhex("57 8b3e0ef6 c68510f6")  # mov byte [F610+[F60E]], j
NEXT = bytes.fromhex("8306 0ef6 06")  # add word [F60E], 6


def stub(j):
    """Record far entry j at DS:F610+[F60E]."""
    code = LOG + bytes((j,))
    if j in (0, 6, 7, 14):  # opens: AX the port; volumes: AL level, AH pan
        code += bytes.fromhex("898512f6")
    elif j == 4:  # 397D fade: AX duration, BX level and pan
        code += bytes.fromhex("898512f6 899d14f6")
    elif j in (9, 13):  # 3991 play, 39A1 queue: SI the header
        code += bytes.fromhex("89b512f6")
    code += NEXT
    if j in (0, 7):  # BX the device bits
        code += bytes.fromhex("8b1e") + pack("<H", 0xf6e0 if j == 0 else 0xf6e2)
    return code + bytes.fromhex("5f cb")


def near(k, stores=b"", tail=bytes.fromhex("5f c3")):
    return LOG + bytes((k,)) + stores + NEXT + tail


def setup(cpu):
    for j in range(15):
        cpu.mem_write(STUB + 0x20 * j, stub(j))
        cpu.mem_write(0x2396d + 4 * j, pack("<HH", (STUB + 0x20 * j) & 0xffff, 0x1000))
    cpu.mem_write(0x1ae32, pack("<H", 0x2000))  # test_voice_device's DS
    # F0B9 load_resource: CX the size at F606, SI recorded at F608.
    cpu.mem_write(0x1f0b9, bytes.fromhex("8b0e06f6 893608f6 c3"))
    # E57B load_driver records AX and SI, then sets the CX segments to 1000h.
    cpu.mem_write(0x1e57b, near(15, bytes.fromhex("898512f6 89b514f6"),
                                bytes.fromhex("5f c7040010 83c604 e2f7 c3")))
    # F131 records the exit and returns from the call.
    cpu.mem_write(0x1f131, near(16, tail=bytes.fromhex("5f bcf0ff c3")))
    # 1A8BC records AX and BX, except for 1AB4F and 1AB45 (DS:F6FD set),
    # which compare the PZ line the C opened: the probe serves the file it
    # names from the id. The name itself is matched on its own.
    cpu.mem_write(0x1a8bc, bytes.fromhex("803efdf600 7401 c3")
                  + near(17, bytes.fromhex("898512f6 899d14f6")))
    # F1FB try_open_resource finds the 37DA name when DS:F6FC is set:
    # handle 1 (the port's), offset 0 in AX:DX and the size at F6F8 in
    # BP:CX.
    cpu.mem_write(0x1f1fb, bytes.fromhex(
        "803efcf600 7411 8b0ef8f6 8b2efaf6 31c0 31d2 bb0100 f8 c3 f9 c3"))
    cpu.mem_write(0x1a83f, near(18))
    position = 0
    left = 0

    def device(cpu, address, size, _):
        nonlocal left
        if address == 0x1a894:
            cpu.mem_write(0x23817, b"\x03")
            left = unpack("<H", cpu.mem_read(0x2f6e8, 2))[0]
        elif left:
            ticks = unpack("<H", cpu.mem_read(0x2ce7a, 2))[0]
            cpu.mem_write(0x2ce7a, pack("<H", (ticks + 1) & 0xffff))
            left -= 1
            if not left:
                cpu.mem_write(0x23817, b"\x00")
                cpu.mem_write(0x2381f, b"\x00")

    cpu.hook_add(UC_HOOK_CODE, device, begin=0x1a894, end=0x1a898)

    def dos(cpu, number, _):
        nonlocal position
        if number != 0x21:
            raise RuntimeError(f"INT {number:02X}")
        ax = cpu.reg_read(reg.UC_X86_REG_AX)
        function = ax >> 8
        if function == 0x42:
            position = cpu.reg_read(reg.UC_X86_REG_CX) << 16 | cpu.reg_read(reg.UC_X86_REG_DX)
        elif function == 0x3f:
            size = unpack("<I", cpu.mem_read(0x2f6f8, 4))[0]
            count = max(0, min(cpu.reg_read(reg.UC_X86_REG_CX), size - position))
            target = (cpu.reg_read(reg.UC_X86_REG_DS) << 4) + cpu.reg_read(reg.UC_X86_REG_DX)
            cpu.mem_write(target, bytes(cpu.mem_read(FILE + position, count)))
            position += count
            cpu.reg_write(reg.UC_X86_REG_AX, count)
        elif function != 0x3e:
            raise RuntimeError(f"INT 21h AH={function:02X}")
        cpu.reg_write(reg.UC_X86_REG_FLAGS, cpu.reg_read(reg.UC_X86_REG_FLAGS) & ~1)

    cpu.hook_add(UC_HOOK_INTR, dos)


# 1A553 stops at its 1ABA9 tail jump.
PATCHES = {0x1a553: ((0x1aba9, b"\xc3"),)}

if __name__ == "__main__":
    check(sys.argv[1] if len(sys.argv) > 1 else "build/Release/soundcall_probe.exe",
          patches=PATCHES, setup=setup, what="constructed digital driver states")
