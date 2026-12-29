"""Compare map_test --dos with Dune CD notification and marker routines."""

import argparse
import hashlib
import io
from pathlib import Path
from struct import pack, unpack
import subprocess

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
from unicorn import x86_const as reg

from check_caption import select_font
from check_attack import CS, DS, SHEET, SCREEN, VGA, PIXELS, EXE_HASH, resource


def frame(trace, dos, tag):
    native = trace.read(PIXELS)
    if len(native) != PIXELS:
        raise ValueError("short native trace")
    if native != dos:
        i = next(i for i, b in enumerate(native) if dos[i] != b)
        raise ValueError(f"{tag} ({i%320},{i//320}) DOS {dos[i]} native {native[i]}")


def run(probe):
    exe = Path("data/DNCDPRG.EXE").read_bytes()
    if hashlib.sha256(exe).hexdigest() != EXE_HASH:
        raise ValueError("unsupported DNCDPRG.EXE")
    trace = io.BytesIO(subprocess.check_output([probe, "--dos"]))
    driver, sheet = resource(trace), resource(trace)
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    cpu.mem_write(CS, exe[0x200:])
    cpu.mem_write(VGA + 0x100, driver)
    cpu.mem_write(VGA + 0x1a3, bytes(2))
    cpu.reg_write(reg.UC_X86_REG_SS, DS // 16)
    cpu.reg_write(reg.UC_X86_REG_CS, VGA // 16)
    cpu.reg_write(reg.UC_X86_REG_DS, SHEET // 16)
    cpu.reg_write(reg.UC_X86_REG_ES, SCREEN // 16)
    cpu.reg_write(reg.UC_X86_REG_BP, 0xce7a)
    source = bytes(range(256)) * (PIXELS // 256)
    cpu.mem_write(SHEET, source)
    # Run each DNVGA pass from the original CALL, stopping after the
    # block writes and before the timer check. Supply one tick per frame.
    for age in range(50, 450):
        tick = age - (50 if age < 250 else 250)
        if tick >= 144:
            frame(trace, source, f"rest {age}")
            continue
        if tick % 36 == 0:
            calls = ((0x2ea5, 0x2ea8, 0x2eab, 0x2eb3) if age < 250 else
                     (0x2e8d, 0x2e90, 0x2e98, 0x2e9b))
            start = VGA + 0x100 + calls[tick // 36]
            cpu.reg_write(reg.UC_X86_REG_SP, 0xfffe)
            cpu.reg_write(reg.UC_X86_REG_CX, 152)
        else:
            start = VGA + 0x100 + 0x2f82
        cpu.mem_write(DS + 0xce7a, pack("<H", age))
        if tick % 36:
            # First execute the timer test because start == stop.
            cpu.emu_start(start, start + 3, count=1)
            start += 3
        cpu.emu_start(start, VGA + 0x100 + 0x2f82, count=200000)
        if cpu.reg_read(reg.UC_X86_REG_IP) != 0x3082:
            raise RuntimeError("mosaic pass failed to finish")
        frame(trace, cpu.mem_read(SCREEN, PIXELS), f"mosaic {age}")
    print("Matched 288 DNVGA mosaic frames and 112 unchanged frames")

    # The static troop is present in the shared background. Let DOS
    # spawn and advance only the focus ring. Skip dirty rectangle I/O.
    cpu.reg_write(reg.UC_X86_REG_CS, CS // 16)
    cpu.reg_write(reg.UC_X86_REG_DS, DS // 16)
    cpu.mem_write(SHEET, sheet)
    cpu.mem_write(DS + 0xdbb0, sheet[:2] + pack("<H", SHEET // 16))
    cpu.mem_write(DS + 0xdbda, pack("<H", SCREEN // 16))
    cpu.mem_write(DS + 0xd834, pack("<HHHH", 0, 0, 320, 152))
    cpu.mem_write(DS + 0xd828, pack("<H", 1))
    cpu.mem_write(DS + 0x3cbe, bytes(2))
    cpu.mem_write(DS + 0x46f6, bytes(1))
    cpu.mem_write(DS + 0xfffc, pack("<H", 0xf400))
    for i in range(48):
        cpu.mem_write(DS + 0x38b5 + i * 4, pack("<HH", 0x100 + 3*i, VGA // 16))
    cpu.mem_write(0x1c13b, b"\xc3")
    cpu.mem_write(0x1c6ad, b"\xc3")

    def call(address):
        cpu.reg_write(reg.UC_X86_REG_SP, 0xfffc)
        cpu.emu_start(address, CS + 0xf400, count=200000)
        if cpu.reg_read(reg.UC_X86_REG_IP) != 0xf400:
            raise RuntimeError(f"DOS {address:X} did not finish")

    x, y = trace.read(2)
    for distant in (True,False):
        background = trace.read(PIXELS)
        cpu.reg_write(reg.UC_X86_REG_DX, x)
        cpu.reg_write(reg.UC_X86_REG_BX, y)
        cpu.mem_write(DS + 0x3cbe,bytes(2))
        call(0x16994)
        if distant:
            # 17C17 installs the weak signal after the normal spawn.
            cpu.emu_start(0x17c17,0x17c2d,count=12)
        for tick in range(17):
            if tick:
                call(0x16b34)
            cpu.mem_write(SCREEN, background)
            left, top, sprite = unpack("<HH4xH", cpu.mem_read(DS + 0x3cc0, 10))
            cpu.reg_write(reg.UC_X86_REG_AX, sprite)
            cpu.reg_write(reg.UC_X86_REG_DX, left)
            cpu.reg_write(reg.UC_X86_REG_BX, top)
            cpu.reg_write(reg.UC_X86_REG_ES, SCREEN // 16)
            call(0x1c30d)
            frame(trace, cpu.mem_read(SCREEN, PIXELS), f"focus {tick} sprite {sprite}")
    print("Matched both DOS focus ring sequences through 16 callbacks each")

    # Spawn the stationary harvester and use the DOS panel placement
    # branch, including the vertical flip when the troop is above centre.
    cpu.reg_write(reg.UC_X86_REG_DX, x)
    cpu.reg_write(reg.UC_X86_REG_BX, y)
    cpu.reg_write(reg.UC_X86_REG_AX, 99)
    call(0x1c60b)
    marker = cpu.reg_read(reg.UC_X86_REG_DI)
    cpu.reg_write(reg.UC_X86_REG_SI, 0x18e9)
    cpu.emu_start(0x179fa, 0x17a1e, count=100)
    call(0x17dd9)
    cpu.mem_write(SCREEN, bytes(PIXELS))
    hits = bytearray(PIXELS)
    assigned = bytes([1, 0, 1, 0, 0, 0, 1])
    stock = bytes([2, 1, 1, 3, 12, 1, 1])
    native = trace.read(PIXELS)
    for panel, counts, data, dx, dy in [(0x1936, assigned, 0x4705, 3, 2),
                                        (0x1940, stock, 0x46fe, 80, 4)]:
        left, top, right, bottom = unpack("<4H", cpu.mem_read(DS + panel, 8))
        cpu.reg_write(reg.UC_X86_REG_SI, panel)
        call(0x17b1b)
        cpu.mem_write(DS + data, counts)
        cpu.reg_write(reg.UC_X86_REG_SI, data)
        cpu.reg_write(reg.UC_X86_REG_DX, left + dx)
        cpu.reg_write(reg.UC_X86_REG_BX, top + dy)
        cpu.reg_write(reg.UC_X86_REG_BP, bottom)
        call(0x17e3d)
        for item in range(7):
            start, end = unpack("<HH", cpu.mem_read(DS + 0x4c60 + 4*item, 4))
            if not start or (counts is stock and assigned[item]):
                continue
            for row in range(top + 1, bottom):
                for col in range(start, min(end, right)):
                    hits[320*row + col] = item + 1
        # The label to the left of the stock is rendered by the text engine.
        dos = cpu.mem_read(SCREEN, PIXELS)
        for row in range(top, bottom):
            for col in range(133, right):
                pos = 320*row + col
                if dos[pos] != native[pos]:
                    raise ValueError(f"equipment ({col},{row}) DOS {dos[pos]} native {native[pos]}")
    frame(trace, hits, "equipment hit area")
    print("Matched DOS equipment stack pixels and column hit areas")

    # 17B0F swaps SI and DI. Use the actual 1C60B bounds and 179FA
    # panel coordinates. Skip only the busy wait between XOR passes.
    cpu.mem_write(SCREEN, background)
    cpu.reg_write(reg.UC_X86_REG_CS, VGA // 16)
    cpu.reg_write(reg.UC_X86_REG_ES, SCREEN // 16)
    cpu.reg_write(reg.UC_X86_REG_SI, marker)
    cpu.reg_write(reg.UC_X86_REG_DI, 0x18e9)
    cpu.reg_write(reg.UC_X86_REG_BP, 0xce7a)
    for entry, waits, end in ((0x3602, (0x363d, 0x368b), 0x36af),
                              (0x3841, (0x386b, 0x38b3), 0x38bf)):
        cpu.reg_write(reg.UC_X86_REG_SP, 0xfff0)
        addr = entry
        for wait in waits:
            for step in range(16):
                cpu.emu_start(VGA + addr, VGA + wait, count=50000)
                if cpu.reg_read(reg.UC_X86_REG_IP) != wait:
                    raise RuntimeError('DOS chief panel did not reach timer wait')
                frame(trace, cpu.mem_read(SCREEN, PIXELS), f'chief {wait:x} step {step}')
                addr = wait + 3
        cpu.emu_start(VGA + addr, VGA + end, count=50000)
    cpu.reg_write(reg.UC_X86_REG_CS, CS // 16)
    print("Matched 64 DOS chief report transition frames")
    cpu.mem_write(DS + 0x4948, trace.read(99 * 8))
    terrain = resource(trace)
    cpu.mem_write(0x60000, terrain)
    cpu.mem_write(DS + 0xdcfe, pack("<HH", 0x62fc, 0x6000))
    cpu.mem_write(DS + 0x46eb, b"\x80")
    for lon in (0, 1, 65535, 32768, 47271):
        for lat in (0, 18, -18, 55, -55, 68, -68, 75, -75):
            cpu.mem_write(DS + 0x197c, pack("<Hh", lon, lat))
            cpu.mem_write(SCREEN, bytes(PIXELS))
            cpu.reg_write(reg.UC_X86_REG_SP, 0xfffc)
            cpu.emu_start(0x1b6c3, CS + 0xf400, count=3000000)
            if cpu.reg_read(reg.UC_X86_REG_IP) != 0xf400:
                raise RuntimeError("DOS terrain did not finish")
            frame(trace, cpu.mem_read(SCREEN, PIXELS), f"terrain ({lon},{lat})")
    print("Matched DOS terrain at 45 meridian and latitude pairs")
    cpu.mem_write(0x60000, bytes(16 if k % 13 < 2 or k % 23 == 4 else 0
                                 for k in range(len(terrain))))
    cpu.mem_write(DS + 0x46e3, pack("<4H", 4, 4, 316, 148))
    for lon in (0, 1, 65535, 32768, 47271):
        for lat in (0, 18, -18, 55, -55, 68, -68, 75, -75):
            cpu.mem_write(DS + 0x197c, pack("<Hh", lon, lat))
            cpu.mem_write(SCREEN, bytes(PIXELS))
            cpu.reg_write(reg.UC_X86_REG_SP, 0xfffc)
            cpu.emu_start(0x1633b, CS + 0xf400, count=3000000)
            if cpu.reg_read(reg.UC_X86_REG_IP) != 0xf400:
                raise RuntimeError("DOS vegetation did not finish")
            frame(trace, cpu.mem_read(SCREEN, PIXELS), f"vegetation ({lon},{lat})")
    print("Matched DOS vegetation at 45 meridian and latitude pairs")

    # 15F65 and 15F91. Supply the popup geometry, stop at each
    # three-tick wait and compare the visible XOR frame before erasure.
    cpu.mem_write(SCREEN, trace.read(PIXELS))
    height = trace.read(1)[0]
    cpu.mem_write(DS + 0xd816, pack("<HH", 150, 66))
    cpu.mem_write(DS + 0x1668, pack("<4H", 175, 76-height//2, 281, 76+height//2))
    cpu.reg_write(reg.UC_X86_REG_CS, VGA // 16)
    cpu.reg_write(reg.UC_X86_REG_ES, SCREEN // 16)
    for entry in (0x38d8,):
        cpu.reg_write(reg.UC_X86_REG_SI, 0xd816)
        cpu.reg_write(reg.UC_X86_REG_DI, 0x1668)
        cpu.reg_write(reg.UC_X86_REG_SP, 0xfff0)
        cpu.reg_write(reg.UC_X86_REG_BP, 0xce7a)
        for step in range(15):
            cpu.emu_start(VGA + (entry if not step else 0x39a1), VGA + 0x399e, count=50000)
            if cpu.reg_read(reg.UC_X86_REG_IP) != 0x399e:
                raise RuntimeError("DOS popup did not reach timer wait")
            frame(trace, cpu.mem_read(SCREEN, PIXELS), f"popup {entry:x} step {step}")
        cpu.emu_start(VGA + 0x39a1, VGA + 0x39ba, count=50000)
    # The closing effect 8 (39BB) runs from the SI and DI that 15F91's
    # 1C6AD leaves, not from D816 and 1668: check_mappopup.py runs 15F91
    # itself and compares its frames, so the native closing frames are
    # skipped here.
    trace.read(15 * PIXELS)
    print("Matched 15 DOS settlement popup outlines")
    cpu.reg_write(reg.UC_X86_REG_CS, CS // 16)
    cpu.mem_write(DS + 0x3901, pack("<HH", 0x139, VGA // 16))
    cpu.mem_write(DS + 0xdcf6, pack("<HH", 160, 76))
    cpu.mem_write(DS + 0x1954, bytes([3]))
    cpu.mem_write(DS + 0x4718, pack("<4H", 0x100, 0x11c, 0x138, 0))
    for n in range(96):
        cpu.mem_write(DS + 0x197c, pack("<Hh", n*1777 & 65535, 0))
        cpu.mem_write(DS + 0x8e6, pack("<Hh", n*733 & 65535, n%41-20))
        for i in range(1, 4):
            lon = n*733 + (0 if n%4 == 0 else i*17129)
            lat = n%41-20 if n%4 == 1 else (n+i*13)%51-25
            cpu.mem_write(DS + 0x102 + (i-1)*28, pack("<Hh", lon & 65535, lat))
        cpu.mem_write(SCREEN, bytes(PIXELS))
        cpu.reg_write(reg.UC_X86_REG_SP, 0xfffc)
        cpu.emu_start(0x1813e, CS + 0xf400, count=200000)
        if cpu.reg_read(reg.UC_X86_REG_IP) != 0xf400:
            raise RuntimeError("DOS route did not finish")
        frame(trace, cpu.mem_read(SCREEN, PIXELS), f"route {n}")
    print("Matched 96 DOS route overlays across the map seam")

    overview(probe, exe)
    liberation(probe, exe)
    arrows(probe, exe)


def arrows(native, exe):
    """Run 18831 from each map arrow with the strategy map drawn (46EB
    bit 7), with and without the inset (bit 6). Stubs record 15BEB,
    17B36, 1542F and the [46ED] redraw."""
    trace = io.BytesIO(subprocess.check_output([native, "--arrows"]))
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    write, read = cpu.mem_write, cpu.mem_read
    write(CS, exe[512:])
    stubs = {0x15beb: 0, 0x17b36: 1, 0x1542f: 2, 0x15a9a: 3}
    for address, flag in stubs.items():
        write(address, bytes([0xc6, 0x06, 0xf0+flag, 0xfe, 1, 0xc3]))
    write(DS+0x46ed, pack("<H", 0x15a9a-CS))
    write(DS+0xfffc, pack("<H", 0xf400))
    cpu.reg_write(reg.UC_X86_REG_CS, CS//16)
    cpu.reg_write(reg.UC_X86_REG_DS, DS//16)
    cpu.reg_write(reg.UC_X86_REG_SS, DS//16)
    entries = (0x18829, 0x18824, 0x1882e, 0x1881f)
    count = 0
    while record := trace.read(8):
        inset, direction = record[0], record[1]
        overview, dlon, dlat = unpack("<3h", record[2:])
        write(DS+0x46eb, bytes([0xc0 if inset else 0x80]))
        write(DS+0xfef0, bytes(4))
        before = read(DS+0x197c, 8)
        cpu.reg_write(reg.UC_X86_REG_AX, 1)
        cpu.reg_write(reg.UC_X86_REG_SP, 0xfffc)
        cpu.emu_start(entries[direction], CS+0xf400, count=1000)
        if cpu.reg_read(reg.UC_X86_REG_IP) != 0xf400:
            raise RuntimeError(f"DOS arrow {direction} did not return")
        called = tuple(read(DS+0xfef0, 4))
        old, new = unpack("<4h", before), unpack("<4h", read(DS+0x197c, 8))
        detail = ((new[0]-old[0]) & 0xffff, new[1]-old[1])
        moved = (new[2]-old[2], new[3]-old[3])
        expected = (0, 0, 1, 0) if inset else (1, 1, 0, 1)
        if called != expected or overview != (1 if inset else 0) or \
           detail != (dlon & 0xffff, dlat) or (inset and moved == (0, 0)):
            raise ValueError(f"Arrow {direction} inset {inset}: DOS calls {called} "
                             f"detail {detail} overview {moved}, native {overview} "
                             f"{dlon & 0xffff},{dlat}")
        count += 1
    if count != 8:
        raise ValueError("Unexpected arrow trace")
    print("Matched 8 DOS map arrow presses with and without the inset")


def liberation(native, exe):
    """Run the pending-region scan and both nested MAP2 filters intact."""
    trace = io.BytesIO(subprocess.check_output([native, "--liberation"]))
    regions = resource(trace)
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    write, read = cpu.mem_write, cpu.mem_read
    write(CS, exe[512:])
    write(SHEET, regions)
    write(DS+0xdbb0, regions[:2]+pack("<H", SHEET//16))
    write(DS+0xdd00, pack("<H", SCREEN//16))
    for r in (reg.UC_X86_REG_DS, reg.UC_X86_REG_SS):
        cpu.reg_write(r, DS//16)
    cpu.reg_write(reg.UC_X86_REG_CS, CS//16)
    write(DS+0xfffc, pack("<H", 0xf400))
    for case in range(28):
        write(DS, trace.read(0x1261))
        terrain = trace.read(len(regions))
        write(SCREEN, terrain)
        cpu.reg_write(reg.UC_X86_REG_SP, 0xfffc)
        cpu.reg_write(reg.UC_X86_REG_CX, 0)
        cpu.emu_start(0x15584, CS+0xf400, count=6000000)
        if cpu.reg_read(reg.UC_X86_REG_IP) != 0xf400:
            raise RuntimeError(f"Region case {case} did not return")
        for name, addr, size in (("world", DS, 0x1261), ("MAP", SCREEN, len(regions))):
            expected = read(addr, size)
            actual = trace.read(size)
            if len(actual) != size:
                raise ValueError("Short liberation trace")
            if actual != expected:
                i = next(i for i in range(size) if actual[i] != expected[i])
                raise ValueError(f"Region case {case}, {name}+{i:04x}: "
                                 f"DOS {expected[i]} native {actual[i]}")
        if case == 27 and read(SCREEN, len(regions)) == terrain:
            raise ValueError("Region seven did not exercise its extra territory")
    if trace.read(1):
        raise ValueError("Unexpected liberation trace data")
    print("Matched 28 DOS region liberation scans, full world and terrain bytes")


def overview(native, exe):
    """Run 15C03 with one visible marker and resident ONMAP and COMMAND sheets."""
    trace = io.BytesIO(subprocess.check_output([native, "--overview"]))
    driver, onmap = resource(trace), resource(trace)
    fonts = {name: resource(trace) for name in (b"DNCHAR.BIN", b"DNCHAR2.BIN")}
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    write, read = cpu.mem_write, cpu.mem_read
    write(CS, exe[512:])
    write(VGA+0x100, driver)
    write(VGA+0x1a1, bytes(1))
    write(SHEET, onmap)
    write(DS+0xd844+4*37, onmap[:2]+pack("<H", SHEET//16))
    write(DS+0xdbd6, pack("<5H", *([SCREEN//16]*5)))
    write(DS+0x2514, pack("<2H", 0xcfec, 0xd46c))
    write(DS+0x47ac, pack("<2H", 0, 0x6000))
    write(DS+0xd834, pack("<4H", 0, 0, 320, 200))
    for i in range(48):
        write(DS+0x38b5+4*i, pack("<HH", 0x100+3*i, VGA//16))
    write(DS+0xfffc, pack("<H", 0xf400))
    write(0x15c5e, bytes([0x90])*3)  # skip hiding the hardware cursor
    write(0x1577c, bytes([0x90])*3)
    write(0x15787, bytes([0x90])*3)
    write(0x157da, bytes([0x90])*3)
    cpu.reg_write(reg.UC_X86_REG_CS, CS//16)
    cpu.reg_write(reg.UC_X86_REG_DS, DS//16)
    cpu.reg_write(reg.UC_X86_REG_SS, DS//16)

    def call(start):
        cpu.reg_write(reg.UC_X86_REG_SP, 0xfffc)
        cpu.emu_start(start, 0x1f400, count=500000)
        if cpu.reg_read(reg.UC_X86_REG_IP)!=0xf400:
            raise RuntimeError(f"Overview call {start:x} failed to return")

    for lang in range(1, 8):
        select_font(cpu, fonts, lang)
        write(0x60000, resource(trace))
        for mode in (1, 2):
            for case in range(6):
                site, x, y = trace.read(3)
                write(DS, trace.read(0x1261))
                write(DS+0xdbe0, pack("<2H", 0x4710, 0))
                write(DS+0x4710, pack("<4H", x, y, x+170, y+108))
                write(DS+0x4722, bytes([mode-1]))
                write(DS+0x46eb, bytes([0xc0]))
                write(DS+0x46fc, bytes(2))
                write(DS+0xa5c0, pack("<4H", 0xe4+28*site, x+85, 0x4000+y+51, 0))
                for step in range(9):
                    if not step:
                        initial = trace.read(170*11)
                        for row in range(11):
                            write(SCREEN+320*(y+97+row)+x, initial[row*170:(row+1)*170])
                        for row in range(8):
                            write(SCREEN+320*(y+98+row)+x+6, bytes([37])*158)
                        cpu.reg_write(reg.UC_X86_REG_DI, 0)
                        call(0x15692)
                        actual = initial
                    else:
                        dx, dy, c = trace.read(3)
                        cpu.reg_write(reg.UC_X86_REG_DX, x+dx)
                        cpu.reg_write(reg.UC_X86_REG_BX, y+dy)
                        write(SCREEN+320*(y+dy)+x+dx, bytes([c]))
                        call(0x15c03)
                        actual = trace.read(170*11)
                    dos = b"".join(read(SCREEN+320*(y+97+row)+x,170) for row in range(11))
                    if actual!=dos:
                        i=next(i for i,v in enumerate(dos) if actual[i]!=v)
                        raise ValueError(f"Overview {lang}/{mode}/{case} step {step} "
                                         f"at {i%170},{97+i//170}, DOS {dos[i]}, C {actual[i]}")
    print("Matched 756 DOS overview legend and hover strips in seven languages")

    # The normal strategy menu allows dragging. Intercept the tail
    # jump to the full terrain redraw, which has separate fixtures.
    write(DS+0x21da, pack("<H", 0x21be))
    write(DS+0x21be, pack("<H", 0x2100))
    write(0x15b10, bytes([0xc3]))
    count = trace.read(1)[0]
    for i in range(count):
        kind, px, py = unpack("<BHH", trace.read(5))
        cpu.reg_write(reg.UC_X86_REG_DX, px)
        cpu.reg_write(reg.UC_X86_REG_BX, py)
        if kind==1:
            write(DS+0x11c1, pack("<HH", 75, 15))
            write(DS+0x4710, pack("<4H", 75, 15, 245, 123))
            write(DS+0xdbe0, pack("<H", 0x4710))
            write(DS+0x4723, bytes(1))
            background = trace.read(PIXELS)
            write(SCREEN, background)
            call(0x15923)
        elif kind==2:
            cpu.reg_write(reg.UC_X86_REG_DI, (px-old_x)&65535)
            cpu.reg_write(reg.UC_X86_REG_CX, (py-old_y)&65535)
            call(0x159c1)
        else:
            call(0x1599f)
        old_x, old_y = px, py
        active=read(DS+0x4723,1)[0]
        left,top=unpack("<HH",read(DS+0x11c1,4))
        moved=read(DS+0xdbe0,2)==bytes(2)
        state=bytes((2 if moved else 1,left,top,active))
        actual=trace.read(4)
        if actual!=state:
            raise ValueError(f"Drag {i} DOS {state.hex()} native {actual.hex()}")
        frame(trace, background if moved else read(SCREEN,PIXELS), f"drag step {i}")
    if count!=16 or trace.read(1):
        raise ValueError("Unexpected overview drag trace")
    print("Matched 16 overview drag events, outline pixels and saved positions")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("test", type=Path, nargs="?", default=Path("build/Release/map_test.exe"))
    run(parser.parse_args().test.resolve())
