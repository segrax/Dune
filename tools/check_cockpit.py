"""Compare the destination picker and flight commands with the CD driver."""

import argparse
import hashlib
import io
from pathlib import Path
from struct import pack, unpack_from
import subprocess

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE, UC_HOOK_INTR
from unicorn import x86_const as reg

from check_attack import CS, DS, SHEET, SCREEN, VGA, PIXELS, EXE_HASH, resource
from check_caption import select_font


def check(native):
    exe = Path("data/DNCDPRG.EXE").read_bytes()
    if hashlib.sha256(exe).hexdigest() != EXE_HASH:
        raise ValueError("unsupported DNCDPRG.EXE")
    trace = io.BytesIO(subprocess.check_output([native, "--dos"]))
    driver, terrain, sky, skydn, pers, panel, icons = [resource(trace) for _ in range(7)]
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
    cpu.mem_write(DS + 0x114e, trace.read(2))
    expected = trace.read(PIXELS)
    hud = trace.read(64000)
    palette = trace.read(768)
    cpu.mem_write(DS + 6, b"\x80")
    cpu.mem_write(DS + 0x46eb, b"\x01")
    cpu.mem_write(DS + 0x46e3, bytes(cpu.mem_read(DS + 0x149c, 8)))
    cpu.mem_write(DS + 0x22e3, b"\x01")
    cpu.mem_write(DS + 0x227d, b"\0")
    cpu.mem_write(DS + 0xdbd6, pack("<HHH", *([SCREEN // 16] * 3)))
    cpu.mem_write(DS + 0xd834, pack("<HHHH", 0, 0, 320, 200))
    cpu.mem_write(DS + 0xfffc, pack("<H", 0xf400))
    for i in range(48):
        cpu.mem_write(DS + 0x38b5 + i*4, pack("<HH", 0x100 + 3*i, VGA // 16))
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

    def sprite(index, x, y):
        call(0x1c30d, ES=SCREEN // 16, AX=index, DX=x, BX=y)

    # The original palette loader reads ES:SI. The sky overwrites the
    # outdoor colour ranges, leaving the PERS emblems in the low bank.
    select(pers)
    select(skydn)
    offset, = unpack_from("<H", skydn, 2 + bank*2)
    call(0x1398c, ES=SHEET // 16, DX=offset+8)
    select(panel)
    dos_palette = cpu.mem_read(VGA + 0x5bf, 768)
    if dos_palette != palette:
        i = next(i for i in range(768) if dos_palette[i] != palette[i])
        raise ValueError(f"DAC byte {i} DOS {dos_palette[i]} native {palette[i]}")
    print("Matched 256 cockpit DAC entries")

    # 143CC: outside a battle 138B4 draws SKY sprites 0..3 in rows of 20
    # through 1C2FD. Select sheets explicitly in place of the DOS resource
    # manager.
    cpu.mem_write(SCREEN, bytes([128]) * PIXELS)
    select(sky)
    for row in range(4):
        for x in range(0, 320, 40):
            call(0x1c2fd, ES=SCREEN // 16, AX=row, DX=x, BX=20*row)
    select(panel)
    call(0x1c21b, SI=0x14b4)
    backdrop = bytes(cpu.mem_read(SCREEN, PIXELS))
    clip = bytes(cpu.mem_read(DS + 0x149c, 8))
    full = pack("<HHHH", 0, 0, 320, 200)

    def compare_panel(expected, tag, riding=False):
        cpu.mem_write(SCREEN, backdrop)
        call(0x1b6c3)
        select(icons)
        cpu.mem_write(DS + 0xd834, clip)
        call(0x15dce)
        cpu.mem_write(DS + 0xd834, full)
        if not riding:
            select(panel)
            call(0x1c21b, SI=0x14c0)
        select(icons)
        call(0x14463, 0x14469)
        if not cpu.reg_read(reg.UC_X86_REG_EFLAGS) & 1:
            call(0x14475, 0x1449d)
            x, y = unpack_from("<HH", cpu.mem_read(DS + 0x4749, 4))
            cpu.mem_write(DS + 0xd834, clip)
            sprite(76, x, y)
            cpu.mem_write(DS + 0xd834, full)
        dos = cpu.mem_read(SCREEN, PIXELS)
        if dos != expected:
            i = next(i for i in range(PIXELS) if dos[i] != expected[i])
            raise ValueError(f"{tag} ({i%320},{i//320}) DOS {dos[i]} native {expected[i]}")

    call(0x15b5d)
    compare_panel(expected, "cockpit")
    print("Matched 320 by 152 departure panel before HUD and text")

    # 1D72B loads the compass control, 1D1F2 selects ICONES again.
    cpu.mem_write(0x1c137, b"\xc3")
    cpu.mem_write(DS + 0x1b0c, pack("<H", 3))
    call(0x1d72b, SI=0x1cca)
    dos = cpu.mem_read(SCREEN, 64000)
    for y in range(162, 193):
        for x in range(254, 296):
            i = 320*y + x
            if dos[i] != hud[i]:
                raise ValueError(f"compass ({x},{y}) DOS {dos[i]} native {hud[i]}")
    print("Matched cockpit compass and Atreides emblem")

    # Stop before the DOS desert bearing and label update. Compare
    # actual selectable site IDs, including the strict distance cutoff.
    for y in range(45, 134):
        for x in range(81, 241):
            call(0x14586, 0x14593, DX=x, BX=y)
            offset = cpu.reg_read(reg.UC_X86_REG_DI)
            site = (offset - 0xe4) // 28 if cpu.reg_read(reg.UC_X86_REG_AX) < 9 else 0
            picked = trace.read(1)[0]
            if site != picked:
                raise ValueError(f"site at ({x},{y}) DOS {site} native {picked}")
    print("Matched 14,240 departure map hit tests")

    for dx, dy in ((0, -12), (4098, 0), (0, 12), (-4098, 0)):
        call(0x15b5d)
        for step in range(5):
            lon, lat = unpack_from("<Hh", cpu.mem_read(DS + 0x197c, 4))
            cpu.mem_write(DS + 0x197c, pack("<Hh", (lon+dx)&65535, lat+dy))
            compare_panel(trace.read(PIXELS), f"pan {dx},{dy} step {step}")
    print("Matched 20 panned departure panels including the poles")

    # 143A9 retains the current page. Execute the four nested borders
    # and prompt rectangle before drawing the common map and markers.
    cpu.mem_write(SCREEN, bytes(range(256))*(PIXELS//256))
    call(0x15b5d)
    call(0x143b9, 0x143c9)
    backdrop = bytes(cpu.mem_read(SCREEN, PIXELS))
    compare_panel(trace.read(PIXELS), "worm panel", riding=True)
    if trace.read(1):
        raise ValueError("Extra picker trace data")
    print("Matched worm destination panel over retained background")

    # 12EFB builds the menu from the CD's command/handler pairs. Use the
    # real five-row refresh and pointer transitions. Only cursor blitting
    # is suppressed so the row underneath the cursor can be compared.
    commands = io.BytesIO(subprocess.check_output([native, "--commands"]))
    fonts = {name: resource(commands) for name in (b"DNCHAR.BIN", b"DNCHAR2.BIN")}
    cpu.mem_write(DS + 0x2514, pack("<HH", 0xcfec, 0xd46c))
    cpu.mem_write(DS + 0x47ac, pack("<HH", 0, 0x7000))
    cpu.mem_write(DS + 0x21da, pack("<H", 0x21be))
    cpu.mem_write(DS + 0x21be, pack("<H", 0x1f0e))
    cpu.mem_write(DS + 6, b"\x00")
    cpu.mem_write(DS + 0x4774, b"\x00")
    cpu.mem_write(DS + 0xdc36, bytes(4))
    cpu.mem_write(0x1dbb2, b"\xc3")
    cpu.mem_write(0x1dbec, b"\xc3")
    cursor = [(0,0), (92,160), (227,167), (228,167), (160,168),
              (160,176), (160,184), (160,192)]
    banks = [resource(commands) for _ in range(7)]
    for language, bank in enumerate(banks, 1):
        select_font(cpu, fonts, language)
        cpu.mem_write(0x70000, bank)
        for _ in range(8):
            flight, stage, exploration, disabled = commands.read(4)
            cpu.mem_write(DS + 2, commands.read(2))
            cpu.mem_write(DS + 0x1152, commands.read(2))
            cpu.mem_write(DS + 0xe8, commands.read(1))
            cpu.mem_write(DS + 0x114e, commands.read(2))
            cpu.mem_write(DS, commands.read(2))
            native_hud = commands.read(320*48)
            label = f"language {language} flight {flight} stage {stage} exploration {exploration} lock {disabled}"
            cpu.mem_write(DS + 0x11c9, bytes([flight, 0, exploration]))
            cpu.mem_write(DS + 0x2a, bytes([stage]))
            cpu.mem_write(DS + 0x21fd, bytes([disabled]))
            cpu.mem_write(DS + 0x1f10, bytes(20))
            # Draw the DOS panel from 1AE4 with the clock, companion slots
            # and aircraft pose, then run the whole of 12EB2: 12E98, 12EFB,
            # 12FFB's direction controls, 1D763 and 1D338's rows (1D397).
            cpu.mem_write(SCREEN, bytes(64000))
            select(icons)
            call(0x1d1ef, SI=0x1ae4)
            call(0x1d75a)
            call(0x11797, 0x117bb)
            call(0x12eb2)
            actual = unpack_from("<5H", commands.read(10))
            dos = unpack_from("<H2xH2xH2xH2xH", cpu.mem_read(DS + 0x1f10, 20))
            if dos != actual:
                raise ValueError(f"{label} DOS menu {dos} native {actual}")
            # 12E98 from 12ECD: 47E6=[114E], 11ED/11EF from DS:[114E].
            actual = unpack_from("<3H", commands.read(6))
            dos = (*unpack_from("<H", cpu.mem_read(DS + 0x47e6, 2)),
                   *unpack_from("<2H", cpu.mem_read(DS + 0x11ed, 4)))
            if dos != actual:
                raise ValueError(f"{label} DOS 47E6/11ED/11EF {dos} native {actual}")
            dos_hud = cpu.mem_read(SCREEN + PIXELS, 320*48)
            if len(native_hud) != len(dos_hud):
                raise ValueError(f"{label} truncated HUD")
            if native_hud != dos_hud:
                i = next(i for i,d in enumerate(dos_hud) if d != native_hud[i])
                raise ValueError(f"{label} HUD at {i%320},{152+i//320} DOS {dos_hud[i]} native {native_hud[i]}")
            for x,y in cursor:
                call(0x1d50f, DX=x, BX=y)
                expected = b"".join(cpu.mem_read(SCREEN + 320*(160+row*8+j)+93,134)
                                    for row in range(5) for j in range(7))
                strip = commands.read(len(expected))
                if len(strip) != len(expected):
                    raise ValueError("Flight command trace truncated")
                if strip != expected:
                    i = next(i for i,v in enumerate(expected) if strip[i] != v)
                    px, py = 93+i%134, 160+8*(i//938)+(i//134)%7
                    raise ValueError(f"{label} cursor {x},{y} pixel {px},{py} DOS {expected[i]} native {strip[i]}")
    # Omit cursor save/restore. 1DA25 and 1DA5F only record whether the
    # 146B5 timer is installed; it is then called directly per tick.
    for addr in (0x1db74, 0x1db67, 0x1da25, 0x1da5f):
        cpu.mem_write(addr, b"\xc3")
    timer = [False]

    def install(uc, address, size, data):
        if uc.reg_read(reg.UC_X86_REG_SI) == 0x46b5:
            timer[0] = address == 0x1da25
    cpu.hook_add(UC_HOOK_CODE, install, begin=0x1da25, end=0x1da25)
    cpu.hook_add(UC_HOOK_CODE, install, begin=0x1da5f, end=0x1da5f)
    cpu.mem_write(DS + 0xdc32, pack("<H", (DS+0x4c60)//16))

    def compare_label(step):
        expected = b"".join(cpu.mem_read(SCREEN+320*y+85,152) for y in range(top,top+7))
        actual = commands.read(len(expected))
        if actual != expected:
            i = next(i for i,v in enumerate(expected) if actual[i] != v)
            raise ValueError(f"language {language} y={top} {step} at {85+i%152},{top+i//152} DOS {expected[i]} native {actual[i]}")

    stopped = 0
    for language, bank in enumerate(banks, 1):
        select_font(cpu, fonts, language)
        cpu.mem_write(0x70000, bank)
        for top, paper in ((38,32),(34,245)):
            cpu.mem_write(DS+0x473e, bytes([int(top==38),0,0]))
            cpu.mem_write(SCREEN+320*top, bytes([paper])*(7*320))
            call(0x14658)
            compare_label("initial")
            for tick in range(36):
                if not timer[0]:
                    raise ValueError(f"language {language} 146B5 removed at tick {tick+1}")
                call(0x146b5)
                compare_label(f"tick {tick+1}")
            for _ in range(5):
                di, = unpack_from("<H", commands.read(2))
                stopped += bool(di and timer[0])
                call(0x145de, DI=di)
                compare_label(f"hover {di:04x}")
                # 14604 runs 1469B for a label: 473F cleared, 146B5 removed.
                if di and (timer[0] or unpack_from("<H", cpu.mem_read(DS + 0x473f, 2))[0]):
                    raise ValueError(f"language {language} hover {di:04x} kept the prompt")
            if timer[0]:
                call(0x146b5)
            compare_label("restart")
    print(f"Matched 602 navigation prompt and hover strips across seven languages, {stopped} running prompts stopped by 1469B")
    if commands.read(1):
        raise ValueError("Extra flight command trace")
    print("Matched 56 DOS 12EB2 flight HUDs, menus and 12E98 place ids (47E6, 11ED, 11EF) and 448 pointer positions across seven languages")

    # 14415 closes the parked cockpit (473E set, [6] 80h: 1388D's sky,
    # 1C43E/1C4DD's view rect) and the worm picker on foot (DBEA clear:
    # 1C446/1C4F0's 14AC) over the native picker page, with DBDE holding
    # the native view from before the picker and DS:0000 the native World.
    # Sheets are selected in place of the resource manager at 1C13E.
    trace = io.BytesIO(subprocess.check_output([native, "--close"]))
    sheets = {0: icons, 0x28: sky, 0x29: skydn}

    def load(uc, number, data):
        ax = uc.reg_read(reg.UC_X86_REG_AX)
        uc.mem_write(SHEET, sheets[ax])
        uc.mem_write(DS + 0xdbb0, sheets[ax][:2] + pack("<H", SHEET // 16))
        uc.mem_write(DS + 0x2784, pack("<H", ax))
    hook = cpu.hook_add(UC_HOOK_INTR, load)
    cpu.mem_write(0x1c137, exe[0x200+0xc137:0x200+0xc13e] + b"\xcd\xf0\xc3")
    cpu.ctl_flush_tb()
    cpu.mem_write(DS + 0xdbde, pack("<H", 0x80000 // 16))
    cpu.mem_write(DS + 0x46d7, b"\0")
    cpu.mem_write(DS + 0x473f, bytes(2))
    cpu.mem_write(DS + 0xdbea, bytes(2))
    for tag in ("cockpit", "worm"):
        cpu.mem_write(0x80000, trace.read(64000))
        cpu.mem_write(SCREEN, trace.read(64000))
        cpu.mem_write(DS, trace.read(0x1261))
        state = trace.read(8)
        cpu.mem_write(DS + 0x46eb, state[0:1])
        cpu.mem_write(DS + 0x473e, state[1:2])
        cpu.mem_write(DS + 0x4728, state[7:8])
        call(0x14415)
        native_page = trace.read(64000)
        dos_page = cpu.mem_read(SCREEN, 64000)
        if dos_page != native_page:
            i = next(i for i in range(64000) if dos_page[i] != native_page[i])
            raise ValueError(f"{tag} 14415 page ({i%320},{i//320}) DOS {dos_page[i]} native {native_page[i]}")
        native_dac = trace.read(768)
        dos_dac = cpu.mem_read(VGA + 0x5bf, 768)
        for start, end in ((0xdb, 0xdb+0x1c5), (0x2d0, 0x300)):
            if tag == "cockpit" and dos_dac[start:end] != native_dac[start:end]:
                raise ValueError(f"{tag} 1388D DAC from byte {start} differs")
        state = trace.read(8)
        dos = bytes(cpu.mem_read(DS + 0x46eb, 1) + cpu.mem_read(DS + 0x473e, 1) +
                    cpu.mem_read(DS + 6, 1) + cpu.mem_read(DS + 0x11c5, 2) +
                    cpu.mem_read(DS + 0x11c9, 2) + cpu.mem_read(DS + 0x4728, 1))
        if dos != state:
            raise ValueError(f"{tag} 14415 46EB/473E/6/11C5/11C9/11CA/4728 DOS {dos.hex()} native {state.hex()}")
    cpu.hook_del(hook)
    if trace.read(1):
        raise ValueError("Extra close trace")
    print("Matched DOS 14415 and 143E3 closing the parked cockpit and worm pickers: page, sky DAC and DS")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("test", type=Path, nargs="?", default=Path("build/Release/flight_test.exe"))
    check(parser.parse_args().test.resolve())
