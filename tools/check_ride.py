"""Compare the worm foreground and flight lookahead with Dune CD 3.7."""

import argparse
import hashlib
import io
from pathlib import Path
from struct import pack, unpack, unpack_from
import subprocess

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
from unicorn import x86_const as reg

from check_attack import CS, DS, SHEET, VGA, SCREEN, PIXELS, EXE_HASH, resource


def check(native, clock):
    exe = Path("data/DNCDPRG.EXE").read_bytes()
    if hashlib.sha256(exe).hexdigest() != EXE_HASH:
        raise ValueError("unsupported DNCDPRG.EXE")
    trace = io.BytesIO(subprocess.check_output([str(Path(native).resolve()), "--ride"]))
    driver, script, sheet, terrain = [resource(trace) for _ in range(4)]
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    write = cpu.mem_write
    read = cpu.mem_read
    write(CS, exe[0x200:])
    write(VGA + 0x100, driver)
    write(VGA + 0x1a1, bytes(1))
    write(DS + 0xdbda, pack("<H", SCREEN // 16))
    write(DS + 0xd834, pack("<4H", 0, 0, 320, 152))
    write(DS + 0xfffc, pack("<H", 0xf400))
    for i in range(48):
        write(DS + 0x38b5 + i * 4, pack("<HH", 0x100 + 3*i, VGA // 16))
    cpu.reg_write(reg.UC_X86_REG_CS, CS // 16)
    cpu.reg_write(reg.UC_X86_REG_DS, DS // 16)
    cpu.reg_write(reg.UC_X86_REG_SS, DS // 16)

    def run(address, end=CS + 0xf400):
        cpu.reg_write(reg.UC_X86_REG_SP, 0xfffc)
        cpu.emu_start(address, end, count=3000000)
        if cpu.reg_read(reg.UC_X86_REG_IP) != end - CS:
            raise RuntimeError(f"DOS {address:X} did not return")

    # Poll the two real clock gates without decoding a movie or advancing
    # the map. A non-due RET at 14F33 returns to the same stop address.
    rows = subprocess.check_output([str(Path(clock).resolve()), "--clock"], text=True).splitlines()
    if len(rows) != 4096:
        raise ValueError("incomplete flight clock trace")
    write(DS + 0xdc1c, b"\xff\xff")
    for i, row in enumerate(rows):
        period, now, frame, movie, step, movement = map(int, row.split())
        if i % 2048 == 0:
            write(DS + 0x4729, bytes(2))
            write(DS + 0xdc22, pack("<H", 65530))
            write(DS + 0xdbff, bytes([16 + 2*(i//2048)]))
        write(DS + 0xce7a, pack("<H", now))
        run(0x1cad4)
        ready = 1 - (cpu.reg_read(reg.UC_X86_REG_EFLAGS) & 1)
        write(DS + 0xfffc, pack("<H", 0x4f3a))
        run(0x14f27, 0x14f3a)
        moved = int(cpu.reg_read(reg.UC_X86_REG_SP) == 0xfffc)
        write(DS + 0xfffc, pack("<H", 0xf400))
        if (ready != frame or moved != step or read(DS + 0xdc22, 2) != pack("<H", movie)
                or read(DS + 0x4729, 2) != pack("<H", movement)):
            raise ValueError(f"clock poll {i}, period {period}, tick {now}: {row}")
    print(f"Matched {len(rows)} paired flight clock polls including stalls and wraparound")

    # Subsequent movement tests stop before the RET at 14F33.
    # Drop the longer translated block that includes the RET above.
    cpu.ctl_flush_tb()

    # 14EC6 schedules the next clip at DC02 without replacing the
    # playing film at DC00. Cover all tile flags and both transports.
    for base in (0, 1, 2, 5, 0xffff):
        for current in range(10):
            for tile in range(256):
                write(DS + 0x487e, pack("<H", base))
                write(DS + 0xdc00, pack("<HH", current, 0xaaaa))
                cpu.reg_write(reg.UC_X86_REG_AX, tile)
                run(0x14ec6)
                native_films = unpack("<3H", trace.read(6))
                dos = unpack("<3H", read(DS + 0x487e, 2) + read(DS + 0xdc00, 4))
                if dos != native_films:
                    raise ValueError(f"base {base} clip {current} tile {tile}: "
                                     f"DOS {dos}, native {native_films}")
    print("Matched 12,800 DOS base, current and queued terrain film selections")

    # 14285 loads VER.BIN into the code segment. Begin after loading,
    # stop before sheet selection, then run the original part renderer.
    write(CS + 0x15f, script)
    cpu.reg_write(reg.UC_X86_REG_SI, 0x15f)
    cpu.reg_write(reg.UC_X86_REG_DI, 0xaa66)
    run(0x1429d, 0x142c6)
    write(SHEET, sheet)
    write(DS + 0xdbb0, sheet[:2] + pack("<H", SHEET // 16))
    for frame in range(239):
        write(SCREEN, bytes(64000))
        run(0x14d6c)
        dos = read(SCREEN, PIXELS)
        expected = trace.read(PIXELS)
        if dos != expected:
            i = next(i for i in range(PIXELS) if dos[i] != expected[i])
            raise ValueError(f"worm frame {frame} at {i%320},{i//320}: "
                             f"DOS {dos[i]}, native {expected[i]}")
    print("Matched 238 worm poses and sequence restart against DNVGA")

    write(0x60000, terrain)
    write(DS + 0xdcfe, pack("<HH", 0x62fc, 0x6000))
    write(DS + 0x4948, trace.read(99 * 8))
    write(DS + 0x4880, trace.read(99 * 2))
    write(DS + 0x100, trace.read(70 * 28) + b"\xff\xff")
    write(DS + 0x11c5, pack("<H", 0x100 + 12 * 28))
    write(DS + 0x11c8, bytes(1))
    # 14760 performs a first world step. Suppress the location redraw
    # with the original flag, then stop before audio or panel setup.
    stock = subprocess.check_output([str(Path(clock).resolve()), "--launch"], text=True).splitlines()
    if len(stock) != 510:
        raise ValueError("incomplete takeoff trace")
    write(DS + 0x46eb, bytes([128]))
    write(DS + 0x1150, pack("<H", 0x100))
    for row in stock:
        transport, initial, left, last, progress = map(int, row.split())
        write(DS + 0x11c9, bytes([transport]))
        write(DS + 0x115, bytes([initial]))
        write(DS + 0x4729, pack("<HH", 0x7345, 0))
        write(DS + 4, bytes(read(DS + 0x102, 4)))
        run(0x14760, 0x1478f if transport == 10 else 0x1478c)
        if read(DS + 0x115, 1)[0] != left or read(DS + 0x4729, 4) != pack("<HH", last, progress):
            raise ValueError(f"departure inventory or timing mismatch {row}")
    print(f"Matched {len(stock)} DOS departure inventory and movement states")
    write(DS + 0x46eb, bytes(1))
    write(DS + 0x11c9, bytes([1]))
    cases = sightings = 0
    write(DS + 0x487e, pack('<H', 2))
    write(DS + 0xdc00, pack('<HH', 2, 2))
    while record := trace.read(23):
        x, y, heading, fraction, stage, manual = unpack_from("<HbBBBB", record)
        write(DS + 0x11cb, bytes([manual]))
        write(DS + 4, pack("<Hh", x, y))
        write(DS + 0x11c7, bytes([heading]))
        write(DS + 0x11cc, pack("<H", fraction))
        write(DS + 0x2a, bytes([stage]))
        # 14F27 is independent of HNM readiness. Exercise both sides
        # of the time gate, including wraparound of the DOS clock.
        start = cases * 713 & 65535
        write(DS + 0x4729, pack("<HH", start, 0))
        write(DS + 0xce7a, pack("<H", (start + 767) & 65535))
        run(0x14f27, 0x14f33)
        write(DS + 0xce7a, pack("<H", (start + 768) & 65535))
        run(0x14f27, 0x14f3d)
        if read(DS + 0x4729, 4) != pack("<HH", (start + 768) & 65535, 1):
            raise ValueError(f"wrong DOS clock or step counter at {cases}")
        # Seven movement predictions, two terrain samples, then 141E1.
        # Stop before selecting a film so AL still holds the terrain.
        run(0x14e8e, 0x14ec6)
        dos = (unpack("<Hh", read(DS + 4, 4))
               + (read(DS + 0x11c7, 1)[0], read(DS + 0x11cc, 1)[0])
               + unpack("<hHB", read(DS + 0x1968, 5))
               + (cpu.reg_read(reg.UC_X86_REG_AX) & 15,))
        expected = unpack_from("<HhBBhHBB", record, 7)
        if dos != expected:
            raise ValueError(f"lookahead {cases} at {x},{y} heading {heading}: "
                             f"DOS {dos}, native {expected}")
        run(0x14ec6)
        if read(DS + 0xdc00, 4) != record[19:]:
            raise ValueError(f"terrain queue mismatch after lookahead {cases}")
        cases += 1
        sightings += dos[-2] == 6
    if not sightings:
        raise ValueError("no forward sites detected")
    print(f"Matched {cases} flight samples including {sightings} landmarks")

    # Render the row origins at each pan using 1B714. Bit 6 skips only
    # the final DAC blit. Compare the hover octant and committed heading
    # separately, including a player clipped off the destination panel.
    write(DS + 0x46e3, bytes(read(DS + 0x149c, 8)))
    write(DS + 0x46eb, bytes([0x40]))
    write(DS + 4, pack("<Hh", 65472, 38))
    write(DS + 0x1150, pack("<H", 0x100))
    current = None
    courses = subprocess.check_output([Path(native).resolve(), "--courses"], text=True)
    for line in courses.splitlines():
        direction, step, x, y, *expected = map(int, line.split())
        if (direction, step) != current:
            current = direction, step
            dx, dy = ((0, -12), (4098, 0), (0, 12), (-4098, 0))[direction]
            write(DS + 0x197c, pack("<Hh", (65472 + dx*step) & 65535, 38 + dy*step))
            run(0x1b714)
            run(0x14463, 0x14469)
            px = cpu.reg_read(reg.UC_X86_REG_DX)
            py = cpu.reg_read(reg.UC_X86_REG_BX)
            clipped = cpu.reg_read(reg.UC_X86_REG_EFLAGS) & 1
            write(DS + 0x4749, pack("<H", 0 if clipped else px-13))
            write(DS + 0x474f, pack("<H", py))
        write(DS + 0xdc36, pack("<HH", x, y))
        run(0x14598, 0x145d3)
        label = cpu.reg_read(reg.UC_X86_REG_DI)
        cpu.reg_write(reg.UC_X86_REG_DX, x)
        cpu.reg_write(reg.UC_X86_REG_BX, y)
        run(0x14944)
        dos = [label-0xfff0 if label != 65535 else -1,
               *read(DS + 0x11c7, 2), *read(DS + 0x11cb, 2)]
        if expected != dos:
            raise ValueError(f"course {current} at {x},{y}: DOS {dos}, native {expected}")
    print(f"Matched {len(courses.splitlines())} panned hover labels and courses")

    # The navigation map stays on its own surface. Keep ICONES selected
    # in lieu of the resource loader, and let DOS draw the sites, trail,
    # active marker and border on the same surface as in the game.
    inset = io.BytesIO(subprocess.check_output([Path(native).resolve(), "--inset"]))
    icons = resource(inset)
    write(SHEET, icons)
    write(DS + 0xdbb0, icons[:2] + pack("<H", SHEET // 16))
    write(0x1c137, b"\xc3")
    write(DS + 0xdbd6, pack("<HHH", *([SCREEN // 16] * 3)))
    write(DS + 0xdc32, pack("<H", SCREEN // 16))
    write(DS + 0xdc46, b"\xff")
    write(DS + 0x22e3, b"\x01")
    write(DS + 0x1176, inset.read(2))
    write(DS + 0x11c5, pack("<H", 0x100 + 12*28))
    write(DS + 0x11ca, bytes(1))
    visible = total = paths = 0
    while record := inset.read(7):
        reset, x, y, locked, toggle, flags = unpack("<BHbBBB",record)
        write(DS + 4, pack("<Hh",x,y))
        write(DS + 0x11ca, bytes([locked]))
        total += 1
        if reset:
            paths += 1
            step = 1
            write(DS + 0x149a, pack("<H", 0xe40c))
            run(0x149ea)
            run(0x14988)
        else:
            step += 1
            run(0x14f3d, 0x14f46)
            run(0x14f5c, 0x14fad)
        if toggle:
            run(0x14aad)
        actual = read(DS + 0x4728, 1)[0]
        if actual != flags:
            raise ValueError(f"inset scroll path {paths} step {step} DOS {actual}, native {flags}")
        if flags & 128:
            continue
        visible += 1
        expected = inset.read(120*64)
        dos = b"".join(read(SCREEN + 320*y + 200, 120) for y in range(64))
        if dos != expected:
            i = next(i for i in range(120*64) if dos[i] != expected[i])
            raise ValueError(f"inset path {paths} step {step} at {200+i%120},{i//120}: "
                             f"DOS {dos[i]}, native {expected[i]}")
    if paths != 5 or total != 1174:
        raise ValueError("incomplete flight inset trace")
    print(f"Matched {visible} visible navigation panels over {total} steps and {paths} routes")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("native", nargs="?", default="build/Release/flight_test.exe")
    parser.add_argument("--clock", default="build/Release/flight_clock_test.exe")
    args = parser.parse_args()
    check(args.native, args.clock)
