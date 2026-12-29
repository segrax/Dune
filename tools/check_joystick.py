"""Run the CD joystick routines with simulated game port pulses."""
from hashlib import sha256
from itertools import product
from pathlib import Path
from struct import pack, unpack
from subprocess import check_output
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_INSN
from unicorn import x86_const as reg

from check_save import DIGEST, EXE


def cases():
    empty = (0, 0, 0, 0)
    for x, y in product((0, 3, 4, 1027, 1028), repeat=2):
        yield (*empty, x, y, 5, 5, 0)
    # Test below, on and above both limits on each axis.
    for x, y, buttons in product((49, 50, 51, 150, 151, 152),
                                 (29, 30, 31, 89, 90, 91), (0, 16, 32, 48, 192)):
        yield (*empty, 101, 60, x, y, buttons)
    for i in range(4):
        preset = list(empty)
        preset[i] = 123
        yield (*preset, 512, 512, 123, 123, 16)
    yield (0, 0, 0, 0, 512, 512, 2047, 0, 48)


def check(native):
    image = EXE.read_bytes()
    if sha256(image).hexdigest() != DIGEST:
        raise ValueError("Expected DNCDPRG.EXE CD 3.7")
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    cpu.mem_write(0x10000, image[0x200:])
    ds = 0x1f4b0
    cpu.reg_write(reg.UC_X86_REG_CS, 0x1000)
    cpu.reg_write(reg.UC_X86_REG_DS, ds >> 4)
    cpu.reg_write(reg.UC_X86_REG_SS, ds >> 4)
    cpu.mem_write(ds + 0xfffc, pack("<H", 0xf400))
    elapsed = 0

    def charge(cpu, port, size, value, data):
        nonlocal elapsed
        if port != 0x201 or size != 1:
            raise ValueError("Unexpected port access")
        elapsed = 0

    def read(cpu, port, size, data):
        nonlocal elapsed
        elapsed += 1
        return (elapsed <= x) | ((elapsed <= y) << 1) | (0xf0 ^ buttons)

    cpu.hook_add(UC_HOOK_INSN, charge, None, 1, 0, reg.UC_X86_INS_OUT)
    cpu.hook_add(UC_HOOK_INSN, read, None, 1, 0, reg.UC_X86_INS_IN)

    def call(entry):
        cpu.reg_write(reg.UC_X86_REG_SP, 0xfffc)
        cpu.emu_start(entry, 0x1f400, count=50000)
        if cpu.reg_read(reg.UC_X86_REG_IP) != 0xf400:
            raise ValueError(f"{entry:05X} did not return")

    samples = list(cases())
    lines = "".join(" ".join(map(str, row)) + "\n" for row in samples)
    output = check_output([Path(native).resolve(), "--trace"], text=True, input=lines)
    rows = output.splitlines()
    if len(rows) != len(samples):
        raise ValueError("Incomplete joystick trace")
    for sample, line in zip(samples, rows):
        cpu.mem_write(ds + 0x39ab, pack("<4H", *sample[:4]))
        x, y, buttons = sample[4], sample[5], 0
        call(0x1ea32)
        x, y, buttons = sample[6:]
        call(0x1dd10)
        limits = unpack("<4H", cpu.mem_read(ds + 0x39ab, 8))
        keys = tuple(cpu.mem_read(ds + i, 1)[0]
                     for i in (0xcedf, 0xcee1, 0xcedc, 0xcee4, 0xcee6))
        actual = tuple(map(int, line.split()))
        if actual != limits + keys:
            raise ValueError(f"Sample {sample} DOS {limits + keys} C {actual}")
    print(f"Matched {len(samples)} joystick samples against CD 1EA32, 1DD10 and 1DCE0")


if __name__ == "__main__":
    check(sys.argv[1])
