"""Compare 118EE open_palace_plan, 119FC close_palace_plan and 1A3F0
show_mixer_panel with viewfx_probe (requires Unicorn 2).

Each case starts from the native palace room page with the HUD and the
room menu 1F0E, its palette and DS image. 118EE runs whole: 1D41B,
1D95E record 1ABA, 1D2BD, 1C07C, the 143C fill, 15B6E, 1C13E sheet 21h,
1C21B of 120B, 11948's occupants and 119DF's dots (the
last case crowds one room past five), 1C0D5 run_backdrop_effect 10h (DNVGA
33CA copies every step without a wait) and 1D323 of 2012. The front
page, the back page, the DAC and DS are compared with the native page,
palette and DS. 119FC then runs whole (1DAA3, 1C446 from DBDE, 12h,
1D95B), and 1A3F0 from the room menu again (1D95E record 1AD6, 1D2BD,
1C13E sheet 55h, 1C22F, 1A4C6, 1A47D, 1A42C, 1A44C, 1AC3A and 1D32F of
201A). Leaves replaced: 1DB74 and 1DB67, the cursor; DNVGA 0B68, the
DAC output; 1E387 wait_ticks."""
from io import BytesIO
from pathlib import Path
from struct import pack, unpack
from subprocess import check_output
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE, UC_HOOK_MEM_READ
from unicorn import x86_const as reg
from check_caption import select_font
from check_save import EXE

CS, DS, VGA = 0x10000, 0x1f4b0, 0x40000
BACK, FRONT, SAVED = 0x50000, 0x60000, 0x70000
# DS bytes the port keeps outside the data segment image: the driver
# table, the glyph routine 2518 (text.c selects per call) and the
# resident sheet 2784, and
# the driver entries 397D and 3999 the book harness replaces.
SKIP = set(range(0x38b5, 0x38b5+48*4)) | set(range(0x3999, 0x399d)) | set(range(0x397d, 0x3981)) | {
    0x2518, 0x2519, 0x2784, 0x2785}


def chunk(trace, n, label):
    data = trace.read(n)
    if len(data) != n:
        raise ValueError(f"{label}: truncated trace")
    return data


def diff(label, dos, native):
    if dos != native:
        i = next(i for i, v in enumerate(dos) if native[i] != v)
        raise ValueError(f"{label} byte {i} ({i%320},{i//320}) DOS {dos[i]} C {native[i]}")


def state(trace, label):
    return (chunk(trace, 64000, label), chunk(trace, 768, label),
            chunk(trace, 0x3cbc, label), chunk(trace, 2, label))


def check(trace):
    exe = EXE.read_bytes()
    driver, icons, plan, mixer, char1, char2, bank, por, book, pers = [
        trace.read(unpack("<I", trace.read(4))[0]) for _ in range(10)]
    fonts = {b"DNCHAR.BIN": char1, b"DNCHAR2.BIN": char2}
    cases = 0
    while trace.read(1) != b"\xff":
        trace.seek(-1, 1)
        label = f"case {cases}"
        start, colours, image, seed = state(trace, label)
        cpu = Uc(UC_ARCH_X86, UC_MODE_16)
        cpu.mem_map(0, 0x100000)
        write, read = cpu.mem_write, cpu.mem_read
        write(CS, exe[0x200:])
        write(VGA+0x100, driver)
        write(VGA+0x1a1, b"\0")
        for i in range(48):
            write(DS+0x38b5+4*i, pack("<HH", 0x100+3*i, VGA//16))
        for addr in (0x1db74, 0x1db67, 0x1e387, 0x1a7c2, VGA+0xb68):
            write(addr, b"\xc3")
        for r, v in ((reg.UC_X86_REG_CS, CS), (reg.UC_X86_REG_DS, DS), (reg.UC_X86_REG_SS, DS)):
            cpu.reg_write(r, v//16)
        dac = bytearray(colours)

        def output(cpu, address, size, user):
            first = 3*cpu.reg_read(reg.UC_X86_REG_BX)
            n = 3*cpu.reg_read(reg.UC_X86_REG_CX)
            dac[first:first+n] = read(VGA+cpu.reg_read(reg.UC_X86_REG_DX), n)

        cpu.hook_add(UC_HOOK_CODE, output, begin=VGA+0xb68, end=VGA+0xb68)

        def tick(uc, access, address, size, value, user):
            t = unpack("<H", uc.mem_read(DS+0xce7a, 2))[0]
            uc.mem_write(DS+0xce7a, pack("<H", (t+1) & 0xffff))

        cpu.hook_add(UC_HOOK_MEM_READ, tick, begin=DS+0xce7a, end=DS+0xce7b)

        def setup(image, seed, page, colours):
            write(DS, image)
            write(VGA+0x5bf, colours)
            dac[:] = colours
            for i in range(48):
                write(DS+0x38b5+4*i, pack("<HH", 0x100+3*i, VGA//16))
            base = 0x80000
            for slot, data in zip((0, 0x21, 0x55), (icons, plan, mixer)):
                write(base, data)
                write(DS+0xd844+4*slot, data[:2]+pack("<H", base//16))
                base += (len(data)+31) & ~15
            write(base, bank)
            write(DS+0x47ac, pack("<2H", 0, base//16))
            write(DS+0x2514, pack("<2H", 0xcfec, 0xd46c))
            write(DS+0xdbd6, pack("<5H", BACK//16, FRONT//16, BACK//16, 0, SAVED//16))
            write(DS+0xd824, seed)
            # Speech and music devices with gain and pan, as mixer.c
            # defaults; 1AE2F's segment relocated.
            write(DS+0xdbc8, b"\x0d\x0d")
            write(0x1ae32, pack("<H", DS//16))
            write(DS+0x2784, bytes(2))
            write(DS+0xdbb0, icons[:2]+pack("<H", 0x8000))
            for at in (BACK, FRONT, SAVED):
                write(at, page)
            select_font(cpu, fonts, 1)

        def call(entry, what, bp=0):
            write(DS+0xfffc, pack("<H", 0xf400))
            cpu.reg_write(reg.UC_X86_REG_SP, 0xfffc)
            cpu.reg_write(reg.UC_X86_REG_BP, bp)
            cpu.emu_start(entry, 0x1f400, count=20000000)
            if cpu.reg_read(reg.UC_X86_REG_IP) != 0xf400:
                raise ValueError(f"{what}: {entry:x} stopped at {cpu.reg_read(reg.UC_X86_REG_IP):x}")

        def compare(what, page, colours, image, seed, back=True):
            diff(f"{what} front", bytes(read(FRONT, 64000)), page)
            if back:
                diff(f"{what} back", bytes(read(BACK, 64000)), page)
            diff(f"{what} DAC", bytes(dac), colours)
            dos = bytes(read(DS, 0x3cbc))
            changed = [i for i in range(0x3cbc) if i not in SKIP and dos[i] != image[i]]
            if changed:
                raise ValueError(f"{what}: DS " + " ".join(
                    f"{i:04X} DOS {dos[i]:02X} C {image[i]:02X}" for i in changed[:60]))
            if bytes(read(DS+0xd824, 2)) != seed:
                raise ValueError(f"{what}: RNG")

        setup(image, seed, start, colours)
        call(0x118ee, f"{label} 118EE")
        compare(f"{label} 118EE", *state(trace, label))
        call(0x119fc, f"{label} 119FC")
        compare(f"{label} 119FC", *state(trace, label))
        start, colours, image, seed = state(trace, label)
        setup(image, seed, start, colours)
        call(0x1a3f0, f"{label} 1A3F0")
        compare(f"{label} 1A3F0", *state(trace, label), back=False)
        cases += 1
    print(f"Matched {cases} 118EE palace plans, 119FC closes and 1A3F0 mixer panels: "
          "front and back pages, DAC and DS")
    check_books(trace, exe, driver, icons, (book, pers, por), fonts, bank)


def check_books(trace, exe, driver, icons, sheets, fonts, bank):
    """1AEDE whole from a panel pose: 118BA, the 1181E rewind (back page
    at each 1E387 wait_ticks(8)), 1DAA3, C6, 1B2B9, 1D95B and 1C108(34h)
    of 1AF26 (1D7AD, 1D72B of 1E1A, 1AF00, 1D33A of 2032, the cover 32h
    and 11797), with the front page and DAC at each DNVGA 2572 pass
    wait, then the front page, DAC and DS. 1AD5E (the scene music),
    1AE04 and the 3999 voice driver call are replaced.

    1B18B close_book then runs whole (2788, C6, 1C30, 1CA01's 397D
    music call replaced, 1D95B, 11877..118A8) up to 12DB1, whose effect
    is injected: the native dissolve target (the room under the panel
    at pose E8), its palette, DS except E8 and the panel backdrop of
    DBDE. The front page and DAC are compared at each of the 34h
    dissolve's 2572 waits and the 117E6 rise's 1E387 waits, then the
    front page, DAC and DS."""
    cases = waits = frames = rises = 0
    while (head := trace.read(1)) != b"\xff":
        label = f"book {cases}"
        backdrop = head + chunk(trace, 63999, label)
        start, colours, image, seed = state(trace, label)
        history = chunk(trace, 0xa2, label)
        script = chunk(trace, 0x11f8, label)
        cpu = Uc(UC_ARCH_X86, UC_MODE_16)
        cpu.mem_map(0, 0x100000)
        write, read = cpu.mem_write, cpu.mem_read
        write(CS, exe[0x200:])
        # 1AF00's 1B147 scans the CS:00AA pages and their DS:AA78 records.
        write(CS+0xaa, history)
        write(DS, image)
        write(DS+0xaa76, script)
        write(VGA+0x100, driver)
        write(VGA+0x1a1, b"\0")
        write(VGA+0x5bf, colours)
        for i in range(48):
            write(DS+0x38b5+4*i, pack("<HH", 0x100+3*i, VGA//16))
        write(0x30000, b"\xcb")
        write(DS+0x3999, pack("<HH", 0, 0x3000))
        write(DS+0x397d, pack("<HH", 0, 0x3000))
        base = 0x80000
        for slot, data in zip((0, 0x32, 0x26, 90), (icons, *sheets)):
            write(base, data)
            write(DS+0xd844+4*slot, data[:2]+pack("<H", base//16))
            base += (len(data)+31) & ~15
        write(base, bank)
        write(DS+0x47ac, pack("<2H", 0, base//16))
        write(DS+0x2514, pack("<2H", 0xcfec, 0xd46c))
        write(DS+0xdbd6, pack("<5H", BACK//16, FRONT//16, BACK//16, 0, SAVED//16))
        write(DS+0xd824, seed)
        write(DS+0xd834, pack("<4H", 0, 0, 320, 200))
        write(DS+0xdc46, b"\xff\x00")
        write(DS+0xdbc8, b"\x0d\x0d")
        write(0x1ae32, pack("<H", DS//16))
        for addr in (0x1db74, 0x1db67, 0x1e387, 0x1a7c2, 0x1ad5e, 0x1ae04,
                     VGA+0x2572, VGA+0xb68):
            write(addr, b"\xc3")
        write(0x1abcc, b"\x31\xc0\xc3")
        for r, v in ((reg.UC_X86_REG_CS, CS), (reg.UC_X86_REG_DS, DS), (reg.UC_X86_REG_SS, DS)):
            cpu.reg_write(r, v//16)
        select_font(cpu, fonts, 1)

        def call(entry):
            write(DS+0xfffc, pack("<H", 0xf400))
            cpu.reg_write(reg.UC_X86_REG_SP, 0xfffc)
            cpu.emu_start(entry, 0x1f400, count=40000000)
            if cpu.reg_read(reg.UC_X86_REG_IP) != 0xf400:
                raise ValueError(f"{label}: {entry:x} stopped at {cpu.reg_read(reg.UC_X86_REG_IP):x}")

        # The panel background and pose as 11834 and 11797 leave them.
        write(BACK, backdrop)
        write(SAVED, backdrop)
        write(DS+0x2784, bytes(2))
        write(DS+0xdbb0, icons[:2]+pack("<H", 0x8000))
        call(0x11834)
        call(0x11797)
        write(FRONT, bytes(read(BACK, 64000)))
        diff(f"{label} panel", bytes(read(BACK, 64000)), start)
        dac = bytearray(colours)
        count = [0, 0]

        def output(cpu, address, size, user):
            first = 3*cpu.reg_read(reg.UC_X86_REG_BX)
            n = 3*cpu.reg_read(reg.UC_X86_REG_CX)
            dac[first:first+n] = read(VGA+cpu.reg_read(reg.UC_X86_REG_DX), n)

        rewind_hook_off = [False]

        def rewind(cpu, address, size, user):
            if rewind_hook_off[0]:
                return
            if chunk(trace, 1, label) != b"\1":
                raise ValueError(f"{label}: DOS waits more in 1181E")
            diff(f"{label} rewind wait {count[0]}", bytes(read(BACK, 64000)),
                 chunk(trace, 64000, label))
            count[0] += 1

        def dissolve(cpu, address, size, user):
            if chunk(trace, 1, label) != b"\2":
                raise ValueError(f"{label}: DOS dissolves more")
            diff(f"{label} dissolve {count[1]}", bytes(read(FRONT, 64000)) + bytes(dac),
                 chunk(trace, 64768, label))
            count[1] += 1

        cpu.hook_add(UC_HOOK_CODE, output, begin=VGA+0xb68, end=VGA+0xb68)
        cpu.hook_add(UC_HOOK_CODE, rewind, begin=0x1e387, end=0x1e387)
        cpu.hook_add(UC_HOOK_CODE, dissolve, begin=VGA+0x2572, end=VGA+0x2572)
        call(0x1aede)
        if chunk(trace, 1, label) != b"\0":
            raise ValueError(f"{label}: C waits more ({count})")

        def final(what):
            page, colours, image, seed = state(trace, what)
            diff(f"{what} front", bytes(read(FRONT, 64000)), page)
            diff(f"{what} DAC", bytes(dac), colours)
            dos = bytes(read(DS, 0x3cbc))
            changed = [i for i in range(0x3cbc) if i not in SKIP and dos[i] != image[i]]
            if changed:
                raise ValueError(f"{what}: DS " + " ".join(
                    f"{i:04X} DOS {dos[i]:02X} C {image[i]:02X}" for i in changed[:60]))
            if bytes(read(DS+0xd824, 2)) != seed:
                raise ValueError(f"{what}: RNG")

        final(f"{label} opened")
        waits += count[0]
        frames += count[1]
        # 1B18B close_book whole up to 12DB1, which takes the page,
        # palette and DS that the native enter_current_location leaves,
        # then 1C108's dissolve and the 117E6 rise.
        phase = [1, 0]

        def location(cpu, address, size, user):
            phase[1] += 1
            if phase[1] > 1:
                return
            if chunk(trace, 1, label) != b"\3":
                raise ValueError(f"{label}: C waits before 12DB1")
            page, colours, after, seed = state(trace, label)
            for at in (0xc6, 0x1c30, 0x2788, 0x28e7):
                if read(DS+at, 1)[0] != after[at]:
                    raise ValueError(f"{label}: {at:04X} DOS {read(DS+at, 1)[0]:02X} C {after[at]:02X}")
            write(BACK, page)
            under = chunk(trace, 460, label)
            for y in range(23):
                write(SAVED+320*(137+y)+150, under[20*y:20*y+20])
            write(VGA+0x1be, b"\1"*257)
            write(VGA+0x5bf, colours)
            dos = bytes(read(DS, 0x3cbc))
            # The native enter_current_location sets E8 to the final pose
            # the view rise ends at; DOS 117E6 rises from E8 0.
            write(DS, bytes(dos[i] if i in SKIP or i == 0xe8 else after[i]
                            for i in range(0x3cbc)))
            write(DS+0xd824, seed)

        def rise(cpu, address, size, user):
            if phase[0] != 1:
                return
            if chunk(trace, 1, label) != b"\4":
                raise ValueError(f"{label}: DOS rises more")
            diff(f"{label} rise {count[0]}", bytes(read(FRONT, 64000)) + bytes(dac),
                 chunk(trace, 64768, label))
            count[0] += 1

        write(0x12db1, b"\xc3")
        cpu.hook_add(UC_HOOK_CODE, location, begin=0x12db1, end=0x12db1)
        cpu.hook_add(UC_HOOK_CODE, rise, begin=0x1e387, end=0x1e387)
        cpu.ctl_flush_tb()
        count[0] = count[1] = 0
        rewind_hook_off[0] = True
        call(0x1b18b)
        if phase[1] != 1 or chunk(trace, 1, label) != b"\0":
            raise ValueError(f"{label}: C waits more after 117E6 ({phase[1]} 12DB1)")
        final(f"{label} closed")
        cases += 1
        rises += count[0]
        frames += count[1]
    print(f"Matched {cases} 1AEDE book openings and 1B18B closes: {waits} rewind "
          f"waits, {frames} dissolve passes and {rises} rise waits with front page "
          "and DAC, then page, DAC and DS")


if __name__ == "__main__":
    probe = Path(sys.argv[1]) if len(sys.argv) > 1 else Path("build/Release/viewfx_probe.exe")
    check(BytesIO(check_output([probe.resolve()], cwd=EXE.parents[1])))
