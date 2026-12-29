"""Compare native movement, destination and party updates with Dune CD 3.7."""

import argparse
from hashlib import sha256
from pathlib import Path
from struct import pack, unpack, unpack_from
from io import BytesIO
from subprocess import check_output

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
from unicorn import x86_const as reg

from check_save import DIGEST, EXE


def native_launch(probe):
    """Parse tools/launch_probe.c: per case the events and the end state."""
    cases = []
    for line in check_output([probe], cwd=EXE.parents[1], text=True).splitlines():
        kind, *values = line.split()
        if kind in ("case", "land"):
            cases.append([])
        elif not cases:
            continue    # the picker's own launch before the crafted states
        elif kind == "end":
            cases[-1] = (cases[-1], tuple(map(int, values)))
        else:
            cases[-1].append((kind, *map(int, values)))
    return cases


def verify_departure(exe, native):
    """Trace the actual slide and launch with a simulated IRQ and DMA consumer.

    14795 and 147FB run with only drawing, sheet loads, keyboard and
    sound driver entries stubbed (14821 runs; its 13AA9/13A73 draws are
    check_flightdraw.py). The panel poses (117BE), aircraft poses
    (14821), sound releases (1AC30) and their IRQ ticks, and 4731/4732
    on return must equal launch_probe's play_launch and
    play_flight_tick timeline for the same 46EB/4732/E8 states.

    148E9, the landing of 1488A (15E4F AX 8 or 10), then runs whole to
    148D5 with 1AB15 (AL 7, the landing effect, which the window plays)
    stubbed: 4731 FFh and 1Fh, 147FB CL=FFh with its 14821 poses and the
    1483C release, and 1490C. Every pose and release tick and 4731 on
    return must equal launch_probe's flight_approach at a village."""
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x40000)
    cpu.mem_write(0x10000, exe[0x200:0xf6b0])
    ds = 0x20000
    cpu.mem_write(ds, exe[0xf6b0:0x1336c])
    cpu.reg_write(reg.UC_X86_REG_CS, 0x1000)
    cpu.reg_write(reg.UC_X86_REG_DS, 0x2000)
    cpu.reg_write(reg.UC_X86_REG_SS, 0x2000)

    def put(offset, value):
        cpu.mem_write(ds+offset, bytes([value]))

    def call(addr):
        cpu.reg_write(reg.UC_X86_REG_SP, 0xfffc)
        cpu.mem_write(ds+0xfffc, pack("<H", 0xfffe))
        cpu.emu_start(addr, 0x1fffe, count=60000)
        if cpu.reg_read(reg.UC_X86_REG_IP) != 0xfffe:
            raise ValueError(f"departure stalled at {addr:X}")

    # Stub display, keyboard, music and DOS file/driver calls. Keep the
    # 1A7C2 unmarked stream path and the two real busy-byte tests in 1A9B9.
    for addr in (0x1e270, 0x1e283, 0x1d239, 0x1d23d, 0x1c0d5, 0x1de7b,
                 0x1c13e, 0x117be, 0x1c07c, 0x137b2, 0x1c412, 0x15ba0,
                 0x1c43e, 0x1c0f4, 0x13a95, 0x13aa9, 0x13a73, 0x1c4dd, 0x13916,
                 0x1ac30, 0x1ae04, 0x1a93f, 0x1a9e2):
        cpu.mem_write(addr, bytes([0xc3]))
    ticks = 0
    stream = []
    poses = []
    polls = []
    sheets = []
    panel = []
    rewinds = []
    events = []
    start = 0

    def trace(uc, addr, size, unused):
        nonlocal ticks
        if addr in (0x1d2a5, 0x1de7b, 0x1e393):
            ticks += 1
            cpu.mem_write(ds+0xce7a, pack("<H", ticks))
            # Driver model: free each buffer after 8192 bytes of 8-bit
            # PCM at 22050 Hz. A short VOC header advances this slightly.
            while stream and ticks*22050 >= stream[0][0]*8192*200:
                put(stream.pop(0)[1], 0)
        elif addr == 0x1c13e:
            if uc.reg_read(reg.UC_X86_REG_AX) != 0x2a:   # 14828 ORNYTK
                sheets.append(uc.reg_read(reg.UC_X86_REG_AX))
        elif addr == 0x1181e:
            rewinds.append(ticks)
        elif addr == 0x117be:
            panel.append((ticks, cpu.mem_read(ds+0xe8, 1)[0]))
            events.append(("panel", ticks-start, panel[-1][1]))
        elif addr == 0x1ac30:
            events.append(("release", ticks-start, cpu.mem_read(ds+0x4731, 1)[0]))
        elif addr == 0x1a93f:
            slot = uc.reg_read(reg.UC_X86_REG_SI)+6
            put(slot, 3)
            stream.append((stream[-1][0]+1, slot))
        elif addr == 0x14821:
            poses.append(ticks)
            events.append(("pose", ticks-start, cpu.mem_read(ds+0x4731, 1)[0]))
        elif addr in (0x1a9b9, 0x1d9d2):
            polls.append(addr)

    cpu.hook_add(UC_HOOK_CODE, trace)
    put(0x227d, 0)
    put(0x46eb, 0x80)
    put(0x4732, 0x80)
    cpu.reg_write(reg.UC_X86_REG_AX, 4)
    call(0x14795)
    if poses or ticks or sheets or cpu.mem_read(ds+0x4732, 1)[0] != 0x80:
        raise ValueError("map launch should return immediately")
    compare(native[0], events, 0x80)
    put(0x46eb, 0)
    cache = list(range(0x63, 0x69))
    for case, (flags, request) in enumerate(((0, 1), (4, 0), (4, 0x7f)), 1):
        put(0x3403, flags)
        put(0x4732, request)
        cpu.reg_write(reg.UC_X86_REG_AX, 4)
        call(0x14795)
        if (poses or ticks or rewinds or sheets != (cache if flags else []) or
                cpu.mem_read(ds+0x4732, 1)[0]):
            raise ValueError(f"unexpected preload-only departure {flags=} {request=} {sheets=}")
        compare(native[case], events, 0)
        sheets.clear()
    put(0xe8, 3)
    put(0x4732, 0x80)
    put(0xdce6, 1)
    put(0xdc2b, 1)
    cpu.mem_write(ds+0xdc26, bytes(2))
    cpu.mem_write(ds+0x3821, pack("<H", 1))
    put(0x3817, 3)  # driver playing
    put(0x381f, 0)
    stream.append((1, 0x3817))
    call(0x1a9b9)  # 1A879 primes the other buffer
    ticks = 10     # opening panels, 1D26B
    cpu.mem_write(ds+0xce7a, pack("<H", ticks))
    call(0x1d280)
    if ticks != 112 or stream != [(2, 0x381f), (3, 0x3817)]:
        raise ValueError(f"unexpected slide {ticks=} {stream=}")
    polls.clear()
    start = ticks
    cpu.reg_write(reg.UC_X86_REG_AX, 4)
    call(0x14795)
    if sheets != cache or panel != [(112, 2), (120, 1), (128, 0)] or rewinds != [112, 120, 128, 136]:
        raise ValueError(f"unexpected cache or rewind {sheets=} {panel=} {rewinds=}")
    if poses != list(range(136, 136+33*20, 20)) or ticks != 136+33*20 or polls or stream:
        raise ValueError(f"unexpected launch {poses=} {ticks=} {polls=} {stream=}")
    events.append(("end", ticks-start))
    if native[4][1][1] != cpu.mem_read(ds+0x4731, 1)[0]:
        raise ValueError(f"4731 DOS {cpu.mem_read(ds+0x4731, 1)[0]} native {native[4][1][1]}")
    timed = len(events)-1
    compare((native[4][0]+[("end", native[4][1][0])], native[4][1]), events, 0)
    cpu.mem_write(0x1ab15, bytes([0xc3]))
    put(0x46ff, 0)  # no parked aircraft
    put(0x46d7, 0)  # no sky transition
    start = ticks
    cpu.reg_write(reg.UC_X86_REG_SP, 0xfffc)
    cpu.emu_start(0x148e9, 0x148d5, count=200000)
    if cpu.reg_read(reg.UC_X86_REG_IP) != 0x48d5:
        raise ValueError("148E9 stalled")
    events.append(("end", ticks-start))
    land, (land_end, land_pose) = native[5]
    if (sorted(events) != sorted(land+[("end", land_end)]) or
            cpu.mem_read(ds+0x4731, 1)[0] != land_pose):
        raise ValueError(f"148E9 differs: DOS {events} 4731={cpu.mem_read(ds+0x4731, 1)[0]}, "
                         f"native {land} {land_end} {land_pose}")
    landed = len(events)-1
    events.clear()
    print(f"Matched the 14795/147FB departure in 5 states: map bypass, three preload-only requests and "
          f"{timed} timed panel, pose and release events; DMA modelled over three blocks; "
          f"148E9 landing with {landed} pose and release events")


def compare(native, events, request):
    """Events since the last comparison, then 4732 on return. 1483C
    releases inside 14821 and the native just before location_launch,
    so events are ordered within a tick."""
    timeline, end = native
    if sorted(timeline) != sorted(events) or end[2] != request:
        raise ValueError(f"departure differs: DOS {events} 4732={request:x}, native {timeline} {end}")
    events.clear()


def verify(exe, cases):
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x40000)
    cpu.mem_write(0x10000, exe[0x200:0xF6B0])
    cpu.reg_write(reg.UC_X86_REG_CS, 0x1000)
    cpu.reg_write(reg.UC_X86_REG_DS, 0x2000)
    cpu.reg_write(reg.UC_X86_REG_SS, 0x2000)

    def put(addr, fmt, *values):
        cpu.mem_write(0x20000 + addr, pack("<" + fmt, *values))

    def get(addr, size=1):
        return int.from_bytes(cpu.mem_read(0x20000 + addr, size), "little")

    def run(start, end):
        cpu.reg_write(reg.UC_X86_REG_SP, 0xFFFE)
        cpu.emu_start(start, end, count=10000)
        if cpu.reg_read(reg.UC_X86_REG_IP) != end - 0x10000:
            raise ValueError(f"routine at {start:X} did not finish")

    # Five sites spanning the longitude seam, including a hidden site,
    # a visible fort and a sentinel before the final record.
    put(0x100, "HHhhBBB", 1, 256, 0, 0, 40, 0, 0)
    put(0x11C, "HHhhBBB", 1, 0, 0, 0, 0, 0, 128)
    put(0x138, "HHh", 1, 65024, 3)
    put(0x154, "H", 65535)
    put(0x170, "H", 1)
    # 12E5B checks the actor reaction before 13723 consumes the step.
    # Skip the sun blit and record the wait without running the display clock.
    def hold(uc, address, size, trace):
        if address == 0x1374D:
            trace[0] = uc.reg_read(reg.UC_X86_REG_AX)
        else:
            trace[1] = int(address == 0x13757)
            uc.emu_stop()

    trace = [0, 0]
    for address in (0x12E6C, 0x12E97, 0x13722, 0x1374D, 0x13757, 0x137AA):
        cpu.hook_add(UC_HOOK_CODE, hold, trace, begin=address, end=address)
    cpu.mem_write(0x13731, b"\x90" * 12)
    cpu.mem_write(0x1374D, b"\x90" * 3)
    counts = {"move": 0, "coincident": 0, "nearest": 0, "party": 0, "sun": 0, "rescue": 0}
    for line in cases:
        kind, *fields = line.split()
        args = list(map(int, fields))
        if kind in ("move", "coincident", "nearest"):
            x, y, *expected = args
            cpu.reg_write(reg.UC_X86_REG_DX, x)
            cpu.reg_write(reg.UC_X86_REG_BX, y & 65535)
            if kind != "nearest":
                angle, fraction, scale, *expected = expected
                put(0x11C7, "B", angle)
                put(0x11CB, "BH", int(kind == "move"), fraction)
                if kind == "coincident":
                    put(0x11C5, "H", 0x200)
                    put(0x202, "Hh", x, y)
                    put(4, "Hh", x, y)
                put(0x4880 + 2 * abs(y), "H", scale)
                run(0x15206, 0x15273)
                dy = cpu.reg_read(reg.UC_X86_REG_BX)
                result = [cpu.reg_read(reg.UC_X86_REG_DX), (dy ^ 32768) - 32768,
                          get(0x11C7), get(0x11CC, 2)]
            else:
                run(0x15344, 0x15380)
                result = [(cpu.reg_read(reg.UC_X86_REG_DI) - 0xE4) // 28]
        elif kind == "sun":
            count, reaction, *expected = args
            put(0x4735, "B", count)
            put(0x47A7, "B", reaction)
            trace[:] = [0, None]
            cpu.reg_write(reg.UC_X86_REG_SP, 0xFFFE)
            cpu.emu_start(0x12E5B, 0x137AC, count=100)
            result = [get(0x4735), *trace]
        elif kind == "rescue":
            site, site_type, *expected = args
            # 140AE computes the entrance, then 13780 selects the recovery room.
            offset = 0x100 + 28*(site-1)
            put(offset+8, "B", site_type)
            cpu.reg_write(reg.UC_X86_REG_DI, offset)
            run(0x140AE, 0x140C2)
            put(4, "HH", cpu.reg_read(reg.UC_X86_REG_DX), cpu.reg_read(reg.UC_X86_REG_BX))
            run(0x13780, 0x13796)
            result = [cpu.reg_read(reg.UC_X86_REG_DL), cpu.reg_read(reg.UC_X86_REG_DH),
                      cpu.reg_read(reg.UC_X86_REG_BL), cpu.reg_read(reg.UC_X86_REG_BH)]
        elif kind == "party":
            flags, slot, ticks, *expected = args
            put(2, "H", ticks)
            put(0x10, "H", 18)
            put(0x1152, "BB", *((4, 1) if slot else (1, 4)))
            put(0x2222, "BB", 16, 16)
            actor = 0xFD8 + 16
            put(actor + 8, "HHxxBB", 5, 0, 1, flags)
            cpu.reg_write(reg.UC_X86_REG_SI, actor)
            # Stop just before the icon redraw, or at RET if unaffected.
            run(0x140E6, 0x19670 if flags == 66 else 0x140F8)
            result = [get(actor + 15), get(actor + 10, 2), get(0x10, 2),
                      get(0x1152), get(0x1153), get(0x2222), get(0x2223)]
        else:
            raise ValueError(line)
        if expected != result:
            raise ValueError(f"{line} differs from DOS {result}")
        counts[kind] += 1
    if not all(counts.values()):
        raise ValueError("missing comparison cases")
    print("Matched DOS", counts)


def exterior(exe, trace):
    """Run the original tile search and equipment tests before 14D57 draws."""
    ds = 0x1f4b0
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    cpu.mem_write(0x10000, exe[0x200:])
    cpu.reg_write(reg.UC_X86_REG_CS, 0x1000)
    cpu.reg_write(reg.UC_X86_REG_DS, ds//16)
    cpu.reg_write(reg.UC_X86_REG_SS, ds//16)
    cpu.mem_write(ds+0xfffc, pack("<H", 0xf400))
    cpu.mem_write(0x60000, trace.read(unpack("<I", trace.read(4))[0]))
    cpu.mem_write(ds+0xdcfe, pack("<HH", 0x62fc, 0x6000))
    cpu.mem_write(ds+0x4948, trace.read(99*8))
    sites = trace.read(70*28)
    cpu.mem_write(ds+0x100, sites+b"\xff\xff")
    # Bypass sprite setup, rendering, scene copy and timed callback.
    for addr in (0x14d57, 0x14bdf, 0x1ab15):
        cpu.mem_write(addr, b"\xc3")
    cpu.mem_write(0x14d3a, b"\x90"*3)
    cpu.mem_write(0x14d53, b"\xc3")
    sounds = []
    def effect(uc, address, size, data):
        sounds.append(uc.reg_read(reg.UC_X86_REG_AL))
    cpu.hook_add(UC_HOOK_CODE, effect, begin=0x1ab15, end=0x1ab15)

    def call(address):
        cpu.reg_write(reg.UC_X86_REG_SP, 0xfffc)
        cpu.emu_start(address, 0x1f400, count=5000)
        if cpu.reg_read(reg.UC_X86_REG_IP) != 0xf400:
            raise ValueError(f"exterior routine {address:x} did not finish")

    stationary = moving = count = 0
    for workers in range(4):
        cpu.mem_write(ds+0x8aa, trace.read(4*27))
        for i in range(70):
            cpu.mem_write(ds+0x1150, pack("<H", 0x100+i*28))
            x, y = unpack_from("<HB", sites, i*28+2)
            for dx in range(-4,6):
                for fraction in range(6):
                    cpu.mem_write(ds+4, pack("<HBB", (x+dx)&65535, y, fraction))
                    cpu.mem_write(ds+0x46fe, bytes([255])*7)
                    sounds.clear()
                    cpu.mem_write(ds+0x487e, pack("<H", 2))
                    cpu.mem_write(ds+0xdc00, pack("<HH", fraction, 0xffff))
                    call(0x14e12)
                    call(0x14d06)
                    visible = cpu.mem_read(ds+0xf6, 1)[0]
                    expected = (cpu.mem_read(ds+0x4733, 2) + bytes([visible, * (sounds or [0])])
                                + cpu.mem_read(ds+0x46fe, 7) + cpu.mem_read(ds+0x1960, 12)
                                + cpu.mem_read(ds+0xdc00, 4))
                    actual = trace.read(27)
                    if actual != expected:
                        raise ValueError(f"site {i+1}, dx {dx}, fraction {fraction}, workers {workers}: "
                                         f"DOS {expected.hex()} native {actual.hex()}")
                    moving += bool(sounds)
                    stationary += visible and not sounds
                    count += 1
    if not stationary or not moving or trace.read(1):
        raise ValueError("incomplete harvester coverage")
    print(f"Matched {count} exterior states, including {stationary} parked and {moving} active")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("test", nargs="?", type=Path, default=Path("build/Release/travel_test.exe"))
    parser.add_argument("launch", nargs="?", type=Path, default=Path("build/Release/launch_probe.exe"))
    args = parser.parse_args()
    test = args.test.resolve()
    data = EXE.read_bytes()
    if sha256(data).hexdigest() != DIGEST:
        parser.error(f"unexpected executable revision at {EXE}")
    output = check_output([test, "--dos"], cwd=EXE.parents[1], text=True)
    verify_departure(data, native_launch(args.launch.resolve()))
    verify(data, output.splitlines())
    exterior(data, BytesIO(check_output([test, "--exterior"], cwd=EXE.parents[1])))
