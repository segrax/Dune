"""Compare the departure marker blink and ornithopter frames with Dune CD 3.7.

1445D computes the aircraft marker rectangle, registers 144AB with the
timer list and falls into it. 144AB copies the rectangle from the back
page to the front page and draws ICONES 76 on odd periods. 14821 draws
the launch or landing pose through 13A95, 13AA9 and the 13A73 loop.
Only the cursor, sheet loader, page flip and voice leaves are stubbed.
"""

import argparse
import hashlib
import io
from pathlib import Path
from struct import pack, unpack_from
import subprocess

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
from unicorn import x86_const as reg

from check_attack import CS, DS, SHEET, SCREEN, VGA, PIXELS, EXE_HASH, resource

FRONT = 0x70000


def check(native):
    exe = Path("data/DNCDPRG.EXE").read_bytes()
    if hashlib.sha256(exe).hexdigest() != EXE_HASH:
        raise ValueError("unsupported DNCDPRG.EXE")
    trace = io.BytesIO(subprocess.check_output([native]))
    driver, terrain, sky, skydn, pers, panel, icons, ornytk = [resource(trace) for _ in range(8)]
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    cpu.mem_write(CS, exe[0x200:])
    cpu.mem_write(VGA + 0x100, driver)
    cpu.mem_write(VGA + 0x1a1, b"\0")
    cpu.mem_write(0x60000, terrain)
    cpu.mem_write(DS + 0xdcfe, pack("<HH", 0x62fc, 0x6000))
    cpu.mem_write(DS + 0x4948, trace.read(99 * 8))
    cpu.mem_write(DS + 0x4880, trace.read(99 * 2))
    cpu.mem_write(DS + 0x100, trace.read(70 * 28) + b"\xff\xff")
    bank = trace.read(1)[0]
    cpu.mem_write(DS + 0x1176, trace.read(2))
    cpu.mem_write(DS + 6, b"\x80")
    cpu.mem_write(DS + 0x114e, pack("<H", 0x100))
    cpu.mem_write(DS + 0x46eb, b"\x01")
    cpu.mem_write(DS + 0x46e3, bytes(cpu.mem_read(DS + 0x149c, 8)))
    cpu.mem_write(DS + 0x22e3, b"\x01")
    cpu.mem_write(DS + 0x227d, b"\0")
    cpu.mem_write(DS + 0x46d7, b"\0")
    cpu.mem_write(DS + 0xdc66, bytes(2))
    cpu.mem_write(DS + 0xdc6a, bytes(2))
    # 1C07C draws to DBD6, the back page. 1C4FB copies to DBD8.
    cpu.mem_write(DS + 0xdbd6, pack("<HHH", SCREEN // 16, FRONT // 16, SCREEN // 16))
    full = pack("<HHHH", 0, 0, 320, 200)
    cpu.mem_write(DS + 0xd834, full)
    cpu.mem_write(DS + 0xfffc, pack("<H", 0xf400))
    for i in range(48):
        cpu.mem_write(DS + 0x38b5 + i*4, pack("<HH", 0x100 + 3*i, VGA // 16))
    if unpack_from("<H", cpu.mem_read(DS + 0x2570, 2))[0] == 0x1ad6:
        raise ValueError("1C4FB would skip the copy")
    # Hardware cursor 1DB74/1DB67, sheet loader 1C137/1C13E, restore
    # from the HNM backdrop 1C43E, retrace 1C0F4, page flip 1C4DD and
    # the takeoff voice 1AC30. Sheets are selected explicitly below.
    for leaf in (0x1db74, 0x1db67, 0x1c137, 0x1c13e, 0x1c43e, 0x1c0f4, 0x1c4dd, 0x1ac30):
        cpu.mem_write(leaf, b"\xc3")
    cpu.reg_write(reg.UC_X86_REG_CS, CS // 16)
    cpu.reg_write(reg.UC_X86_REG_DS, DS // 16)
    cpu.reg_write(reg.UC_X86_REG_SS, DS // 16)

    def call(address, end=CS + 0xf400, **registers):
        for name, value in registers.items():
            cpu.reg_write(getattr(reg, "UC_X86_REG_" + name), value)
        cpu.reg_write(reg.UC_X86_REG_SP, 0xfffc)
        cpu.emu_start(address, end, count=3000000)
        if cpu.reg_read(reg.UC_X86_REG_IP) != end - CS:
            raise RuntimeError(f"DOS {address:X} did not return")

    def select(data):
        cpu.mem_write(SHEET, data)
        cpu.mem_write(DS + 0xdbb0, data[:2] + pack("<H", SHEET // 16))
        if data[:2] != b"\x02\x00":
            call(0x1c1b7, ES=SHEET // 16)

    def compare(page, expected, size, tag):
        dos = bytes(cpu.mem_read(page, size))
        if dos != expected:
            i = next(i for i in range(size) if dos[i] != expected[i])
            raise ValueError(f"{tag} ({i%320},{i//320}) DOS {dos[i]} native {expected[i]}")

    select(pers)
    select(skydn)
    offset, = unpack_from("<H", skydn, 2 + bank*2)
    call(0x1398c, ES=SHEET // 16, DX=offset+8)
    # 143CC: outside a battle 138B4 draws SKY sprites 0..3 in rows of 20.
    cpu.mem_write(SCREEN, bytes([128]) * PIXELS)
    select(sky)
    for row in range(4):
        for x in range(0, 320, 40):
            call(0x1c2fd, AX=row, DX=x, BX=20*row)
    select(panel)
    call(0x1c21b, SI=0x14b4)
    backdrop = bytes(cpu.mem_read(SCREEN, PIXELS))
    clip = bytes(cpu.mem_read(DS + 0x149c, 8))

    shown = 0
    def marker(tag):
        nonlocal shown
        # The departure panel on the back page, as check_cockpit.py draws it.
        cpu.mem_write(SCREEN, backdrop)
        call(0x1b6c3)
        select(icons)
        cpu.mem_write(DS + 0xd834, clip)
        call(0x15dce)
        cpu.mem_write(DS + 0xd834, full)
        select(panel)
        call(0x1c21b, SI=0x14c0)
        select(icons)
        cpu.mem_write(FRONT, bytes(cpu.mem_read(SCREEN, 64000)))
        call(0x1445d)
        compare(FRONT, trace.read(PIXELS), PIXELS, f"{tag} marker")
        timers, = unpack_from("<H", cpu.mem_read(DS + 0xdc6a, 2))
        visible = unpack_from("<H", cpu.mem_read(DS + 0x4749, 2))[0] != 0
        entry = unpack_from("<HHH", cpu.mem_read(DS + 0xdc6c, 6))
        if timers != visible or (visible and (entry != (300, 0, 0x44ab) or
                                              cpu.mem_read(DS + 0x4751, 1)[0] != 1)):
            raise ValueError(f"{tag} timer {timers} {entry}")
        shown += visible
        for period in range(3):
            swapped = trace.read(1)[0]
            if swapped != visible:
                raise ValueError(f"{tag} period {period} native swap {swapped} DOS {visible}")
            if visible:
                call(0x144ab)
            compare(FRONT, trace.read(PIXELS), PIXELS, f"{tag} period {period}")
        cpu.mem_write(DS + 0xd834, full)

    call(0x15b5d)
    marker("panel")
    for dx, dy in ((0, -12), (4098, 0), (0, 12), (-4098, 0)):
        call(0x15b5d)
        for step in range(5):
            lon, lat = unpack_from("<Hh", cpu.mem_read(DS + 0x197c, 4))
            cpu.mem_write(DS + 0x197c, pack("<Hh", (lon+dx)&65535, lat+dy))
            marker(f"pan {dx},{dy} step {step}")
    print(f"Matched 21 departure markers ({shown} on the map) and 63 blink periods through 1445D and 144AB")

    select(ornytk)
    pattern = bytes((i*7 >> 3) & 255 for i in range(64000))
    cases = 0
    for kind in (1, 32):
        cpu.mem_write(DS + 5, bytes([kind]))
        for cx in (1, 0xffff):
            for count in (0, 1, 2, 4):
                cpu.mem_write(DS + 0x46ff, bytes([count]))
                for frame in range(33):
                    cpu.mem_write(SCREEN, pattern)
                    cpu.mem_write(DS + 0x4731, bytes([frame]))
                    call(0x14821, CX=cx)
                    tag = f"type {kind} cl {cx & 255:02x} aircraft {count} frame {frame}"
                    compare(SCREEN, trace.read(64000), 64000, tag)
                    if cpu.mem_read(DS + 0x4731, 1)[0] != frame:
                        raise ValueError(f"{tag} pose changed")
                    cases += 1
    print(f"Matched {cases} launch and landing frames through 14821, 13AA9 and 13A73")

    # 14285 loads VER.BIN over CS:015F with 1F0B9 when CS:0161 is
    # zero, then copies its clip rectangle to AA66 and relocates the
    # sequence directory. Supply the file at the 1F0B9 disk leaf.
    script, worm = resource(trace), resource(trace)
    film, picker, flight = trace.read(3)
    loads = []

    def load(uc, address, size, user):
        es, di = uc.reg_read(reg.UC_X86_REG_ES), uc.reg_read(reg.UC_X86_REG_DI)
        uc.mem_write(es*16 + di, script)
        loads.append((es, di))

    cpu.mem_write(0x1f0b9, b"\xc3")
    cpu.hook_add(UC_HOOK_CODE, load, begin=0x1f0b9, end=0x1f0b9)
    cpu.mem_write(CS + 0x15f, bytes(4))
    cpu.mem_write(DS + 0x11c9, b"\0")
    cpu.mem_write(DS + 0x473e, b"\1")
    call(0x14285)
    state = (cpu.mem_read(DS + 0x487e, 2)[0], cpu.mem_read(DS + 0x473e, 1)[0],
             cpu.mem_read(DS + 0x11c9, 1)[0])
    if loads != [(CS // 16, 0x15f)] or state != (film, picker, flight):
        raise ValueError(f"worm preparation DOS {loads} {state} native {film} {picker} {flight}")
    if cpu.mem_read(DS + 0xaa66, 8) != script[:8]:
        raise ValueError("worm clip rectangle")
    call(0x14285)
    if len(loads) != 1:
        raise ValueError("14285 reloaded VER.BIN")
    # 14AEB with 4728 negative: 14D6C draws through the AA66 clip and
    # 14B2B skips the map copy. 1DBCA is the cursor update.
    select(worm)
    cpu.mem_write(0x1dbca, b"\xc3")
    cpu.mem_write(DS + 0x4728, b"\x80")
    cpu.mem_write(DS + 0xd834, full)
    for frame in range(500):
        cpu.mem_write(SCREEN, pattern)
        call(0x14aeb)
        compare(SCREEN, trace.read(PIXELS), PIXELS, f"worm frame {frame}")
    print("Matched worm preparation and 500 worm frames (two loops of 238) through 14285, 14AEB and 14D6C")
    if trace.read(1):
        raise ValueError("Extra trace data")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("probe", type=Path)
    check(parser.parse_args().probe.resolve())
