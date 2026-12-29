"""Compare 10EA6 play_mirror and 10EB9 leave_palace_mirror with
viewchange_probe (requires Unicorn 2).

10EA6 runs whole from a patterned palace page with the panel at a pose:
1B2B9, 198E6, 1181E's rewind and 1C108 draw_with_transition(4) of
10ED0 into the back page, DNVGA 3130's squeeze and 1C4CD. Then 10EB9
runs whole: 47C3, 1B2BE, 47A6 and 1189A, which is 1C108 of 12DB1, the
squeeze back, 1C4CD, 1C07C, DC5A and the 117E6 rise. Leaves replaced:
1E387 wait_ticks and DNVGA 253D (the squeeze's six-tick wait), where
the back page (rewind, rise) or the presented front page and DAC
(squeeze) are compared against the native page at each wait_ticks(8)
and every 30 ms hud_view_frame; DNVGA 0B68's DAC output, which is
recorded; 1DB74 and 1DB67, the cursor; 1ABCC returns 0; 1AE04, the
music. 12DB1 enter_location is not run: its first call takes the page,
palette and DS that the native enter_clock_location leaves (47C3 and
2788 are compared first), and its tail call ends the run. After the
opening the front page, DAC, masked RNG and DS image are compared;
after the last rise step the DBDE panel rectangle, RNG and DS."""
from io import BytesIO
from pathlib import Path
from struct import pack, unpack
from subprocess import check_output
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
from unicorn import x86_const as reg
from check_caption import select_font
from check_save import EXE

CS, DS, VGA = 0x10000, 0x1f4b0, 0x40000
BACK, FRONT, SAVED = 0x50000, 0x60000, 0x70000
# DS bytes the port keeps outside the data segment image: the driver
# table, 19BBC's reflection rectangle 1BF0 (mirror.c Reflection), 191A0's
# speaker 22A6 and its balloon layouts 2224/222C/2234 (portrait.c), the
# glyph routine 2518 that 1D48A's rows leave (text.c selects per call)
# and the sheet 2784 the harness selects for 11797.
SKIP = set(range(0x38b5, 0x38b5+48*4)) | set(range(0x1bf0, 0x1bf8)) | {
    0x2224, 0x222c, 0x2234, 0x22a6, 0x22a7, 0x2518, 0x2519, 0x2784, 0x2785}


def chunk(trace, n, label):
    data = trace.read(n)
    if len(data) != n:
        raise ValueError(f"{label}: truncated trace")
    return data


def diff(label, dos, native):
    if dos != native:
        i = next(i for i, v in enumerate(dos) if native[i] != v)
        raise ValueError(f"{label} byte {i} ({i%320},{i//320}) DOS {dos[i]} C {native[i]}")


def check(trace):
    exe = EXE.read_bytes()
    driver, icons, *sheets, char1, char2, bank = [
        trace.read(unpack("<I", trace.read(4))[0]) for _ in range(9)]
    fonts = {b"DNCHAR.BIN": char1, b"DNCHAR2.BIN": char2}
    cases = waits = frames = 0
    while (head := trace.read(1)) != b"\xff":
        backdrop = head + chunk(trace, 63999, "backdrop")
        image = chunk(trace, 0x3cbc, "DS")
        seed = chunk(trace, 2, "seed")
        start = chunk(trace, 64000, "page")
        colours = chunk(trace, 768, "palette")
        cpu = Uc(UC_ARCH_X86, UC_MODE_16)
        cpu.mem_map(0, 0x100000)
        write, read = cpu.mem_write, cpu.mem_read
        write(CS, exe[0x200:])
        write(DS, image)
        write(VGA+0x100, driver)
        write(VGA+0x1a1, b"\0")
        write(VGA+0x5bf, colours)
        for i in range(48):
            write(DS+0x38b5+4*i, pack("<HH", 0x100+3*i, VGA//16))
        base = 0x80000
        for slot, data in zip((0, 59, 47, 9, 90), (icons, *sheets)):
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
        for addr in (0x1db74, 0x1db67,
                     0x1e387, VGA+0x253d, VGA+0xb68):
            write(addr, b"\xc3")
        write(0x1abcc, b"\x31\xc0\xc3")
        for r, v in ((reg.UC_X86_REG_CS, CS), (reg.UC_X86_REG_DS, DS), (reg.UC_X86_REG_SS, DS)):
            cpu.reg_write(r, v//16)
        select_font(cpu, fonts, 1)
        label = f"case {cases}"

        def compare(label, after, native_seed):
            dos = bytes(read(DS, 0x3cbc))
            changed = [i for i in range(0x3cbc) if i not in SKIP and dos[i] != after[i]]
            if changed:
                raise ValueError(f"{label}: DS " + " ".join(
                    f"{i:04X} DOS {dos[i]:02X} C {after[i]:02X}" for i in changed[:60]))
            if bytes(read(DS+0xd824, 2)) != native_seed:
                raise ValueError(f"{label}: RNG")

        def call(entry):
            write(DS+0xfffc, pack("<H", 0xf400))
            cpu.reg_write(reg.UC_X86_REG_SP, 0xfffc)
            cpu.emu_start(entry, 0x1f400, count=20000000)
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
        count = [0, 0, 0, 0]
        phase = [0]

        def rewind(cpu, address, size, user):
            last = phase[0] and read(DS+0xe8, 1)[0] == 10
            if chunk(trace, 1, label) != (b"\4" if last else b"\1"):
                raise ValueError(f"{label}: DOS waits more in {('1181E', '117E6')[phase[0]]}")
            diff(f"{label} {('rewind', 'rise')[phase[0]]} wait {count[0]}",
                 bytes(read(BACK, 64000)), chunk(trace, 64000, label))
            count[0] += 1
            if last:
                diff(f"{label} DBDE panel", b"".join(
                    bytes(read(SAVED+(137+y)*320+150, 20)) for y in range(23)),
                    chunk(trace, 460, label))
                compare(f"{label} risen", chunk(trace, 0x3cbc, label), chunk(trace, 2, label))
                count[3] += 1

        def squeeze(cpu, address, size, user):
            if count[1] == 0 and phase[0] == 0 and chunk(trace, 1, label) != b"\0":
                raise ValueError(f"{label}: C waits more in 1181E")
            if chunk(trace, 1, label) != b"\2":
                raise ValueError(f"{label}: DOS squeezes more")
            diff(f"{label} squeeze {count[1]}", bytes(read(FRONT, 64000)) + bytes(dac),
                 chunk(trace, 64768, label))
            count[1] += 1

        dac = bytearray(colours)

        def output(cpu, address, size, user):
            first = 3*cpu.reg_read(reg.UC_X86_REG_BX)
            n = 3*cpu.reg_read(reg.UC_X86_REG_CX)
            dac[first:first+n] = read(VGA+cpu.reg_read(reg.UC_X86_REG_DX), n)

        def location(cpu, address, size, user):
            count[2] += 1
            if count[2] > 1:
                return
            if chunk(trace, 1, label) != b"\3":
                raise ValueError(f"{label}: C waits before 12DB1")
            write(BACK, chunk(trace, 64000, label))
            # The palette as DNVGA's set-palette leaves it for 0B0C.
            write(VGA+0x1be, b"\1"*257)
            write(VGA+0x5bf, chunk(trace, 768, label))
            # 10EBB and 1B2BE before 12DB1, then the DS that 12DB1 leaves.
            image = chunk(trace, 0x3cbc, label)
            seed = chunk(trace, 2, label)
            portraits, reactions = chunk(trace, 2, label)
            for at, value in ((0x47c3, portraits), (0x2788, image[0x2788])):
                if read(DS+at, 1)[0] != value:
                    raise ValueError(f"{label}: {at:04X} DOS {read(DS+at, 1)[0]:02X} C {value:02X}")
            # 12DB1 clears 47A6 again at 135AD.
            write(DS+0x47a6, bytes([reactions]))
            dos = bytes(read(DS, 0x3cbc))
            write(DS, bytes(dos[i] if i in SKIP else image[i] for i in range(0x3cbc)))
            write(DS+0xd824, seed)

        cpu.hook_add(UC_HOOK_CODE, output, begin=VGA+0xb68, end=VGA+0xb68)
        cpu.hook_add(UC_HOOK_CODE, rewind, begin=0x1e387, end=0x1e387)
        cpu.hook_add(UC_HOOK_CODE, squeeze, begin=VGA+0x253d, end=VGA+0x253d)
        cpu.hook_add(UC_HOOK_CODE, location, begin=0x12db1, end=0x12db1)
        call(0x10ea6)
        if count[1] == 0 or chunk(trace, 1, label) != b"\0":
            raise ValueError(f"{label}: C squeezes more ({count[1]})")
        diff(f"{label} final", bytes(read(FRONT, 64000)) + bytes(dac),
             chunk(trace, 64768, label))
        compare(label, chunk(trace, 0x3cbc, label), chunk(trace, 2, label))
        phase[0] = 1
        write(0x12db1, b"\xc3")
        write(0x1ae04, b"\xc3")
        call(0x10eb9)
        if count[2] != 2 or count[3] != 1 or chunk(trace, 1, label) != b"\0":
            raise ValueError(f"{label}: C waits more after 117E6 ({count[2]} 12DB1)")
        cases += 1
        waits += count[0]
        frames += count[1]
    print(f"Matched {cases} 10EA6 mirror openings and 10EB9 returns: {waits} rewind and "
          f"rise waits, {frames} squeeze frames with DAC, page, DBDE and DS")


if __name__ == "__main__":
    probe = Path(sys.argv[1]) if len(sys.argv) > 1 else Path("build/Release/viewchange_probe.exe")
    check(BytesIO(check_output([probe.resolve()], cwd=EXE.parents[1])))
