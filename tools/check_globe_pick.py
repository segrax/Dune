"""Compare the map coordinates selected by CD 3.7's globe click handler."""
from hashlib import sha256
from io import BytesIO
from pathlib import Path
from struct import pack, unpack
from subprocess import check_output
import sys

from unicorn import UC_HOOK_CODE, Uc, UC_ARCH_X86, UC_MODE_16
from unicorn.x86_const import (UC_X86_REG_CS as CS, UC_X86_REG_DS as DS,
    UC_X86_REG_SS as SS, UC_X86_REG_SP as SP, UC_X86_REG_IP as IP,
    UC_X86_REG_AX as AX, UC_X86_REG_BX as BX, UC_X86_REG_DX as DX)
from check_save import DIGEST, EXE
from check_attack import resource


def check(native):
    image = EXE.read_bytes()
    if sha256(image).hexdigest() != DIGEST:
        raise ValueError("Expected the supplied CD 3.7 executable")
    trace = BytesIO(check_output([native.resolve(), "--pick"], cwd=EXE.parents[1]))
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    write, read = cpu.mem_write, cpu.mem_read
    put, get = cpu.reg_write, cpu.reg_read
    write(0x10000, image[512:0xf6b0])
    write(0x20000, image[0xf6b0:0x1336c])
    write(0x24948, pack("<396H", *unpack(">396H", resource(trace))))
    write(0x24c60, resource(trace))
    put(CS, 0x1000)
    put(DS, 0x2000)
    put(SS, 0x2000)
    write(0x2fffc, pack("<H", 0xf400))
    write(0x2fff0, pack("<H", 0xbc77))

    def call(entry):
        put(SP, 0xfffc)
        cpu.emu_start(entry, 0x1f400, count=10000)
        if get(IP) != 0xf400:
            raise ValueError(f"Entry {entry:05x} did not return")

    # 1BC77 begins the redraw after the handler stores the exact
    # longitude and signed latitude at 197C. Misses return directly.
    # Stop at the same address on both paths. On a hit the stack still
    # holds the return address and both original pointer coordinates.
    count = hits = 0
    views, = trace.read(1)
    if views != 8:
        raise ValueError("Unexpected globe view count")
    for view in range(views):
        lon, lat = unpack("<Hb", trace.read(3))
        write(0x2494c, bytes(2))
        put(AX, (lon*398) >> 16)
        call(0x1b9e0)
        write(0x22460, bytes(2))
        put(AX, lat & 65535)
        call(0x1ba15)
        for y in (range(25, 134) if view else range(200)):
            for x in (range(96, 224) if view else range(320)):
                count += 1
                put(DX, x)
                put(BX, y)
                put(SP, 0xfff0)
                cpu.emu_start(0x1bc64, 0x1bc77, count=1000)
                if get(IP) != 0xbc77:
                    raise ValueError("DOS click did not finish")
                stack = get(SP)
                if stack == 0xfff2:
                    dos = None
                elif stack == 0xffec:
                    dos = unpack("<Hh", read(0x2197c, 4))
                    hits += 1
                else:
                    raise ValueError(f"Unexpected DOS click stack {stack:04x}")
                hit, = trace.read(1)
                actual = unpack("<Hb", trace.read(3)) if hit else None
                if actual != dos:
                    raise ValueError(f"View {lon},{lat} click {x},{y}: DOS {dos}, C {actual}")
    if trace.read(1):
        raise ValueError("Trailing globe trace data")
    print(f"Matched {count:,} DOS globe clicks including {hits:,} map coordinates")


def rotation(native):
    """Run the original globe renderer and publish to a distinct front page."""
    trace = BytesIO(check_output([native.resolve(), "--rotation"], cwd=EXE.parents[1]))
    driver, latitude, globe, fresk, icons, terrain = [resource(trace) for _ in range(6)]
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    write, read = cpu.mem_write, cpu.mem_read
    put, get = cpu.reg_write, cpu.reg_read
    image = EXE.read_bytes()
    write(0x10000, image[512:0xf6b0])
    write(0x20000, image[0xf6b0:0x1336c])
    write(0x24948, pack("<396H", *unpack(">396H", latitude)))
    write(0x24c60, globe)
    write(0x40100, driver)
    write(0x401a1, bytes(1))
    for i in range(48):
        write(0x238b5+4*i, pack("<HH",0x100+3*i,0x4000))
    for i,sheet in enumerate((icons,fresk)):
        write((7+i)*65536, sheet)
        write(0x2d844+4*i, sheet[:2]+pack("<H",(7+i)*4096))
    write(0x90000, terrain)
    write(0x2dcfe, pack("<HH",0x62fc,0x9000))
    write(0x2dbd6, pack("<3H",0x5000,0x6000,0x5000))
    write(0x2227d, bytes(1))
    write(0x2dd02, bytes(1))
    write(0x2dd0f, bytes(2))
    for address in (0x1daaa,0x1db74,0x1db67):
        write(address, bytes([0xc3]))  # cursor
    put(CS, 0x1000)
    put(DS, 0x2000)
    put(SS, 0x2000)
    write(0x2fffc, pack("<H", 0xf400))

    def run(entry):
        put(SP, 0xfffc)
        cpu.emu_start(entry, 0x1f400, count=12000000)
        if get(IP)!=0xf400:
            raise ValueError(f"Entry {entry:x} stopped at {get(IP):x}")

    def compare(step):
        expected = read(0x60000, 320*134)
        actual = trace.read(len(expected))
        if expected!=actual:
            i = next(i for i,v in enumerate(expected) if v!=actual[i])
            raise ValueError(f"View {view} step {step} pixel {i%320},{i//320} "
                             f"DOS {expected[i]} C {actual[i]}")

    turns = flagless = 0

    def redraw(cpu, address, size, data):
        nonlocal turns
        compare("recentre")
        turns += 1

    cpu.hook_add(UC_HOOK_CODE, redraw, begin=0x1baee, end=0x1baee)
    for view in range(24):
        lon, lat, opening = unpack("<HbB",trace.read(4))
        # 227D nonzero: 1BAF2 leaves DX zero through 1BAF1, so no flag.
        write(0x2227d, bytes([opening]))
        flagless += opening != 0
        write(0x20004,trace.read(3))
        put(DX,lon)
        put(BX,lat & 65535)
        run(0x1ba75)
        run(0x1b84a)
        run(0x1b87e)
        write(0x60000,bytes(read(0x50000,64000)))
        compare(-1)
        for step in range(12):
            if step<4:
                before=read(0x2494c,2)
                for tick in range(110):
                    run(0x1b9ae)
                    if (before!=read(0x2494c,2)) != (tick==109):
                        raise ValueError(f"Wrong publication tick {tick}")
            else:
                direction=(step//2+view)%4
                entry, = unpack("<H",read(0x21dc6+14*(direction+1)+12,2))
                put(AX,1)
                run(0x10000+entry)
            compare(step)
        write(0x20004,trace.read(3))
        run(0x1ba9e)
    if trace.read(1):
        raise ValueError("Trailing rotation data")
    if not flagless:
        raise ValueError("No views with 227D set")
    print(f"Matched 312 DOS globe views and {turns} player recentring frames "
          f"({flagless} views with 227D set)")



def slides(native):
    """Drive the CD's panel loops with fixed results and front pages."""
    trace = BytesIO(check_output([native.resolve(), "--slide"], cwd=EXE.parents[1]))
    driver, fresk = resource(trace), resource(trace)
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    write, read = cpu.mem_write, cpu.mem_read
    image = EXE.read_bytes()
    if sha256(image).hexdigest() != DIGEST:
        raise ValueError("Expected CD 3.7")
    write(0x10000, image[512:0xf6b0])
    write(0x20000, image[0xf6b0:0x1336c])
    write(0x40100, driver)
    write(0x401a1, bytes(1))
    for i in range(48):
        write(0x238b5+4*i, pack("<HH",0x100+3*i,0x4000))
    write(0x80000, fresk)
    write(0x2d848, fresk[:2]+pack("<H",0x8000))
    write(0x2dbd6, pack("<3H",0x5000,0x6000,0x5000))
    write(0x2dd0f, bytes(2))
    cpu.reg_write(CS, 0x1000)
    cpu.reg_write(DS, 0x2000)
    cpu.reg_write(SS, 0x2000)
    cpu.reg_write(SP, 0xfffc)
    # Substitute the fixed backdrop copy and observe each presentation.
    size = 320*152
    backdrop = trace.read(size)
    write(0x1b8ff, b"\x90"*3)
    write(0x1b905, b"\x90"*3)
    frames = 0

    def observe(cpu, address, length, user):
        nonlocal frames
        if address == 0x1b8ff:
            write(0x50000, backdrop)
            return
        expected = read(0x50000 if address == 0x1b905 else 0x60000, size)
        actual = trace.read(size)
        if expected != actual:
            i = next(i for i,v in enumerate(expected) if actual[i]!=v)
            raise ValueError(f"Slide {frames} at {i%320},{i//320}: DOS {expected[i]} C {actual[i]}")
        frames += 1

    for address in (0x1b8ff, 0x1b905, 0x1b923):
        cpu.hook_add(UC_HOOK_CODE, observe, begin=address, end=address)
    cpu.emu_start(0x1b8ff, 0x1b914, count=2000000)
    if frames != 7:
        raise ValueError("Incomplete opening slide")
    write(0x60000, trace.read(size))
    cpu.emu_start(0x1b918, 0x1b92a, count=2000000)
    if frames != 14 or trace.read(1):
        raise ValueError("Incomplete closing slide")
    print("Matched 14 DOS results panel slides with controlled backdrops")


if __name__ == "__main__":
    native = Path(sys.argv[1] if len(sys.argv)>1 else "build/Release/globe_test.exe")
    check(native)
    rotation(native)
    slides(native)
