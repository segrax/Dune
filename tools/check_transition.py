"""Run the CD VGA transition dispatcher and sample every timer wait."""
import io
from pathlib import Path
from struct import pack
import subprocess
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
from unicorn import x86_const as reg
from check_attack import DS, SHEET, VGA, SCREEN, resource


def check(native):
    stream = io.BytesIO(subprocess.check_output([Path(native).resolve(), "--dos"]))
    driver = resource(stream)
    old_page, old_dac = stream.read(64000), stream.read(768)
    new_page, new_dac = stream.read(64000), stream.read(768)
    total = 0
    for effect, top, count in [(16, 0, 32), (16, 24, 32), (54, 0, 512),
                               (56, 0, 128), (58, 0, 132), (0x34, 0, 32),
                               (0x3c, 0, 409), (0x08, 24, 218),
                               (0x22, 0, 153), (0x22, 24, 153),
                               (14, 0, 58), (14, 1, 58)]:
        cpu = Uc(UC_ARCH_X86, UC_MODE_16)
        cpu.mem_map(0, 0x100000)
        cpu.mem_write(VGA + 0x100, driver)
        cpu.mem_write(SHEET, new_page)
        cpu.mem_write(SCREEN, old_page)
        if effect == 14:
            reverse, top = top, 0
            cpu.reg_write(reg.UC_X86_REG_DX, 0xfffe if reverse else 2)
        cpu.mem_write(VGA + 0x1a3, pack("<H", top * 320))
        # The 38h callback draws a blank page without installing a palette.
        cpu.mem_write(VGA + 0x2bf, old_dac + (old_dac if effect == 0x38 else new_dac))
        cpu.mem_write(VGA + 0x1be, b"\x01" * 257)
        for name, value in dict(CS=VGA >> 4, SS=DS >> 4, DS=SHEET >> 4, ES=SCREEN >> 4,
                                AX=effect, SP=0xff00, BP=0xce7a, SI=0x6000).items():
            cpu.reg_write(getattr(reg, "UC_X86_REG_" + name), value)
        cpu.mem_write(DS + 0xff00, pack("<HH", 0xff00, VGA >> 4))
        dac = bytearray(old_dac)
        waits = 0

        def output(cpu, addr, size, data):
            start = 3 * cpu.reg_read(reg.UC_X86_REG_BX)
            n = 3 * cpu.reg_read(reg.UC_X86_REG_CX)
            dac[start:start+n] = cpu.mem_read(VGA + cpu.reg_read(reg.UC_X86_REG_DX), n)

        def compare(cpu, addr, size, data):
            nonlocal waits
            expected = bytes(cpu.mem_read(SCREEN, 64000)) + dac
            actual = stream.read(len(expected))
            if actual != expected:
                pos = next(i for i in range(len(expected)) if actual[i] != expected[i])
                field = f"pixel {pos}" if pos < 64000 else f"DAC byte {pos - 64000}"
                raise ValueError(f"{effect:02x} pass {waits} {field} DOS {expected[pos]} C {actual[pos]}")
            waits += 1

        # Replace only the physical DAC writes and timer spin loop.
        for offset, callback in [(0xb68, output), (0x2572, compare)]:
            cpu.mem_write(VGA + offset, b"\xc3")
            cpu.hook_add(UC_HOOK_CODE, callback, begin=VGA + offset, end=VGA + offset)
        if effect in (0x08, 0x3c):
            # 2A5A polls the game's 200 Hz counter directly.
            # Advance it once per full group of 150 or 80 offsets.
            def tick(cpu, addr, size, data):
                compare(cpu, addr, size, data)
                cpu.mem_write(DS + 0xce7a, pack("<H", waits))

            cpu.hook_add(UC_HOOK_CODE, tick, begin=VGA + 0x2a5a, end=VGA + 0x2a5a)
        if effect == 0x22:
            # 2596 saves the old screen in SI's scratch segment. Leave
            # the driver's own scroll and six-tick deadline intact.
            def roll_tick(cpu, addr, size, data):
                compare(cpu, addr, size, data)
                if cpu.reg_read(reg.UC_X86_REG_AX) != waits * 6:
                    raise ValueError(f"unexpected roll deadline at step {waits}")
                cpu.mem_write(DS + 0xce7a, pack("<H", waits * 6))

            cpu.hook_add(UC_HOOK_CODE, roll_tick, begin=VGA + 0x2d9d, end=VGA + 0x2d9d)
        if effect == 14 and not reverse:
            # 2AFA waits for the first timer edge before each forward fold.
            def edge(cpu, addr, size, data):
                cpu.mem_write(DS + 0xce7a, pack("<H", waits * 3 + 1))
            cpu.hook_add(UC_HOOK_CODE, edge, begin=VGA + 0x2afa, end=VGA + 0x2afa)
        cpu.emu_start(VGA + 0x25e7, VGA + 0xff00, count=20000000)
        if waits != count:
            raise ValueError(f"{effect:02x} saw {waits} of {count} waits")
        total += waits
    if stream.read(1):
        raise ValueError("unused native samples")
    print(f"Matched {total} DNVGA transition pages and palettes")


if __name__ == "__main__":
    check(sys.argv[1])
