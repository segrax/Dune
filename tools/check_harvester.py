"""Compare the exterior harvester with Dune CD 3.7 and its VGA driver."""

import argparse
import hashlib
import io
from pathlib import Path
from struct import pack
import subprocess

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
from unicorn import x86_const as reg

from check_attack import CS, DS, EXE_HASH, SHEET, VGA, SCREEN, resource


def machine(trace):
    exe = Path("data/DNCDPRG.EXE").read_bytes()
    if hashlib.sha256(exe).hexdigest() != EXE_HASH:
        raise ValueError("unsupported DNCDPRG.EXE")
    driver, sheet = resource(trace), resource(trace)
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    write, read = cpu.mem_write, cpu.mem_read
    write(CS, exe[0x200:])
    write(VGA + 0x100, driver)
    write(VGA + 0x1a1, b"\0")
    for i in range(48):
        write(DS + 0x38b5 + 4*i, pack("<HH", 0x100 + 3*i, VGA // 16))
    write(SHEET, sheet)
    write(DS + 0x2784, pack("<H", 49))
    write(DS + 0xdbb0, sheet[:2] + pack("<H", SHEET // 16))
    write(DS + 0xdbd6, pack("<5H", SCREEN // 16, SCREEN // 16, SCREEN // 16, 0, 0x6000))
    write(DS + 0xd834, pack("<4H", 0, 0, 320, 152))
    write(DS + 0x21da, pack("<H", 0x21be))
    write(DS + 0x21be, pack("<H", 0x1f0e))
    write(DS + 0x47c6, bytes(2))
    write(DS + 0xfffc, pack("<H", 0xf400))
    cpu.reg_write(reg.UC_X86_REG_CS, CS // 16)
    cpu.reg_write(reg.UC_X86_REG_DS, DS // 16)
    cpu.reg_write(reg.UC_X86_REG_SS, DS // 16)

    # Start at 14D06 after the site and its harvesters are counted.
    # Stub audio and timer scheduling. Run the room callback through
    # the original restore, animation interpreter and clipped VGA blit.
    write(0x1ab15, b"\xc3")
    write(0x1da25, b"\xc3")
    write(DS + 0x1150, pack("<H", 0x100))
    write(DS + 0x102, pack("<Hh", 0x4321, -7))

    def run(address, end=CS + 0xf400):
        cpu.reg_write(reg.UC_X86_REG_SP, 0xfffc)
        cpu.emu_start(address, end, count=1000000)
        if cpu.reg_read(reg.UC_X86_REG_IP) != end-CS:
            raise RuntimeError(f"DOS {address:X} did not return")

    return cpu, run


BACKDROP = bytes((i*31 + i//320) & 255 for i in range(64000))


def check(native):
    trace = io.BytesIO(subprocess.check_output([native, "--dos"]))
    cpu, run = machine(trace)
    write, read = cpu.mem_write, cpu.mem_read
    backdrop = bytes((i*31 + i//320) & 255 for i in range(64000))
    comparisons = 0
    for distance in (0, 1, 2, 3, 6, 37):
        for active in (True, False):
            if not distance and not active:
                continue  # At zero the DOS unsigned comparison always passes.
            write(SCREEN, backdrop)
            write(DS + 4, pack("<HbB", 0x4321, -7, distance))
            write(DS + 0x4733, bytes([distance if active else 0, max(distance, 1)]))
            run(0x14d06)
            if read(SCREEN, 64000) == backdrop:
                raise ValueError("DOS did not draw the parked harvester")
            if active and (cpu.reg_read(reg.UC_X86_REG_SI) != 0x4bb9 or
                           cpu.reg_read(reg.UC_X86_REG_BP) != 16):
                raise ValueError("DOS did not schedule the harvester timer")
            parked = read(SCREEN, 64000)
            moved = False
            # Include a full animation cycle, restart and delayed polling.
            for frame, callbacks in enumerate([0, 0] + [1]*38 + [4]):
                if active:
                    for _ in range(callbacks):
                        run(0x14bb9, 0x14bd2)  # stop before cursor and presentation
                dos = read(SCREEN, 64000)
                moved |= dos != parked
                actual = trace.read(len(dos))
                if len(actual) != len(dos):
                    raise ValueError("Truncated harvester trace")
                if actual != dos:
                    i = next(i for i, v in enumerate(dos) if v != actual[i])
                    raise ValueError(f"distance {distance} active {active} sample {frame} "
                                     f"pixel {i%320},{i//320} DOS {dos[i]} native {actual[i]}")
                comparisons += 1
            if active != moved:
                raise ValueError(f"Unexpected DOS activity at distance {distance}")
    if trace.read(1):
        raise ValueError("Extra harvester trace")
    print(f"Matched {comparisons} parked and operating harvester pages against DNVGA")


def check_callback(probe):
    """Run the whole 14BB9 callback against advance_harvester. The probe
    scripts the 47C6 word and the 21BE menu; 1C4F0 records the 4860
    bounds it presents and the cursor hide/show 1DB74/1DB67 return."""
    trace = io.BytesIO(subprocess.check_output([probe]))
    cpu, run = machine(trace)
    write, read = cpu.mem_write, cpu.mem_read
    presented = []

    def ret(uc):
        sp = uc.reg_read(reg.UC_X86_REG_SP)
        uc.reg_write(reg.UC_X86_REG_IP, int.from_bytes(uc.mem_read(DS + sp, 2), "little"))
        uc.reg_write(reg.UC_X86_REG_SP, sp + 2)

    def present(uc, address, size, data):
        presented.append(bytes(uc.mem_read(DS + uc.reg_read(reg.UC_X86_REG_SI), 8)))
        ret(uc)

    def cursor(uc, address, size, data):
        ret(uc)

    cpu.hook_add(UC_HOOK_CODE, present, begin=CS + 0xc4f0, end=CS + 0xc4f0)
    for stub in (0xdb74, 0xdb67):
        cpu.hook_add(UC_HOOK_CODE, cursor, begin=CS + stub, end=CS + stub)

    def page(what):
        dos, actual = read(SCREEN, 64000), trace.read(64000)
        if len(actual) != 64000:
            raise ValueError("Truncated harvester callback trace")
        if actual != dos:
            i = next(i for i, v in enumerate(dos) if v != actual[i])
            raise ValueError(f"{what} pixel {i%320},{i//320} DOS {dos[i]} native {actual[i]}")

    calls = presents = 0
    for distance in (1, 2, 3, 6, 37):
        write(SCREEN, BACKDROP)
        write(DS + 4, pack("<HbB", 0x4321, -7, distance))
        write(DS + 0x4733, bytes([distance, distance]))
        run(0x14d06)
        page(f"distance {distance} parked")
        for n in range(48):
            gate, menu = trace.read(2), trace.read(2)
            write(DS + 0x47c6, gate)
            write(DS + 0x21be, menu)
            presented.clear()
            run(0x14bb9)
            count, bounds = trace.read(1)[0], trace.read(8)
            dos = (len(presented), presented[-1] if presented else bytes(8))
            if dos != (count, bounds):
                raise ValueError(f"distance {distance} callback {n} presents DOS "
                                 f"{dos[0]} {dos[1].hex()} native {count} {bounds.hex()}")
            presents += count
            page(f"distance {distance} callback {n}")
            calls += 1
    if trace.read(1):
        raise ValueError("Extra harvester callback trace")
    print(f"Matched {calls} 14BB9 callbacks ({presents} presented) against advance_harvester")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("test", type=Path, nargs="?", default=Path("build/Release/harvester_test.exe"))
    parser.add_argument("--callback", action="store_true", help="test is harvester_probe")
    args = parser.parse_args()
    (check_callback if args.callback else check)(args.test.resolve())
