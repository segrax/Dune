"""Call the DOS VGA page routines directly against their C translations.

devcall_probe records, in the check_simcall.py protocol, 1C07C and 1C08E
(drawing target), 1C0AD (clear), 1C49A and 1C4CD (full page copies) and
1C0F4 (DAC publication). DNVGA runs unmodified at 9000:0100 behind the
38B5 vector table. Port writes to 3C8h and 3C9h land in a DAC image at
B000:0000 that the probe compares as a memory block.
"""
from pathlib import Path
from struct import pack
from subprocess import check_output
import sys

from unicorn import UC_HOOK_INSN
from unicorn.x86_const import UC_X86_INS_OUT
from check_save import EXE
from check_simcall import check

DNVGA, DAC = 0x90000, 0xb0000


def main(probe):
    driver = check_output([Path(probe).resolve(), "driver"], cwd=EXE.parents[1])
    dac = {"index": 0, "component": 0}

    def out(uc, port, size, value, user):
        if port == 0x3c8:
            dac["index"], dac["component"] = value & 255, 0
        elif port == 0x3c9:
            uc.mem_write(DAC + 3 * dac["index"] + dac["component"], bytes([value & 63]))
            dac["component"] += 1
            if dac["component"] == 3:
                dac["index"], dac["component"] = (dac["index"] + 1) & 255, 0

    def setup(cpu):
        cpu.mem_write(DNVGA + 0x100, driver)
        cpu.mem_write(DNVGA + 0x1a1, bytes(3))  # no retrace wait
        for i in range(48):
            cpu.mem_write(0x20000 + 0x38b5 + 4 * i, pack("<HH", 0x100 + 3 * i, DNVGA // 16))
        cpu.hook_add(UC_HOOK_INSN, out, None, 1, 0, UC_X86_INS_OUT)

    check(probe, setup=setup, what="VGA pages with DNVGA")


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else "build/Release/devcall_probe.exe")
