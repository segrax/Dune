"""Compare CD wait commands, including the sky callbacks before time advances."""
from hashlib import sha256
from pathlib import Path
from struct import pack
from subprocess import check_output
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
import unicorn.x86_const as reg
from check_save import DIGEST, EXE


def check(probe):
    exe = EXE.read_bytes()
    if sha256(exe).hexdigest() != DIGEST:
        raise ValueError("Expected DNCDPRG.EXE CD 3.7")
    lines = check_output([Path(probe).resolve(), "--dos"], cwd=EXE.parents[1]).splitlines()
    if len(lines) != 1024:
        raise ValueError(f"Expected 1024 waits, got {len(lines)}")
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x60000)
    cpu.mem_write(0x10000, exe[512:0xf6b0])
    cpu.mem_write(0x20000, exe[0xf6b0:0x1336c])
    cpu.reg_write(reg.UC_X86_REG_CS, 0x1000)
    cpu.reg_write(reg.UC_X86_REG_DS, 0x2000)
    cpu.reg_write(reg.UC_X86_REG_SS, 0x2000)

    # Keep the real timer registration and removal routines, phase loop,
    # sky lookup and message timing. Suppress HUD and gameplay callbacks.
    cpu.mem_write(0x11b40, b"\x90" * 3)
    for routine in (0x11b46, 0x1dbb2, 0x1c108, 0x1c07c, 0x1ae04, 0x117e6,
                    0x1d763, 0x1398c, 0x139b9, 0x14bb9):
        cpu.mem_write(routine, b"\xc3")
    # Store the requested bank instead of loading the sprite. Skip VGA
    # writes, recording bank and step at each direct apply or fade.
    cpu.mem_write(0x13971, b"\x88\x1e\xd6\x46\xc3")
    cpu.mem_write(0x1391d, b"\xeb\x2b")
    draws = []

    def record(cpu, address, size, data):
        bank, step = cpu.mem_read(0x246d6, 2)
        draws.extend((bank, step if address == 0x1391d else 0))

    for address in (0x1398c, 0x1391d):
        cpu.hook_add(UC_HOOK_CODE, record, begin=address, end=address)

    def run(address):
        cpu.reg_write(reg.UC_X86_REG_SP, 0xfff0)
        cpu.mem_write(0x2fff0, pack("<H", 0xf400))
        cpu.emu_start(address, 0x1f400, count=10000)
        if cpu.reg_read(reg.UC_X86_REG_IP) != 0xf400:
            raise RuntimeError(f"DOS {address:X} failed to return")

    for i, line in enumerate(lines):
        cpu.mem_write(0x20002, pack("<H", 0xff80 + (i & 127)))
        cpu.mem_write(0x2002a, bytes([20 if i & 512 else 21]))
        cpu.mem_write(0x246d6, bytes(10))
        cpu.mem_write(0x2ce7a, pack("<H", 321))
        cpu.mem_write(0x2dc5a, pack("<H", 123))
        cpu.mem_write(0x2dc66, bytes(6))
        if i & 1:  # idle 14BB9 harvester timer, removed by 14D00
            cpu.mem_write(0x2dc6a, pack("<4H", 1, 0x7fff, 321, 0x4bb9))
        run(0x1388d)  # install sky and enable outdoor lighting
        draws.clear()
        if i & 256:
            cpu.mem_write(0x246d6, b"\xff")
            run(0x138e1)
            cpu.mem_write(0x246d7, bytes([1 + (i & 63)]))
        run(0x10f67 if i & 128 else 0x10f48)
        expected = [int.from_bytes(cpu.mem_read(0x20002, 2), "little"),
                    *cpu.mem_read(0x246d6, 2),
                    int.from_bytes(cpu.mem_read(0x2dc5a, 2), "little"),
                    int.from_bytes(cpu.mem_read(0x2dc6a, 2), "little"), *draws]
        native = list(map(int, line.split()))
        if native != expected:
            raise ValueError(f"Wait {i} DOS {expected} C {native}")
    print("Matched 1,024 waits including sky banks, fade steps, timer counts and message time")


if __name__ == "__main__":
    check(sys.argv[1] if len(sys.argv) > 1 else "build/Release/timegame_test.exe")
