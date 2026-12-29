"""Compare 1B1EE play_book_clip with bookclip_probe (requires Unicorn 2).

Each case starts from the native Book page of a film (C6, 11BF, 243E
and 1C28 as visions.c leaves them) with its page on the front, back and
DBDE pages, its palette, DS, RNG, the CS:00AA history and DIALOGUE at
DS:AA76. 1B1EE then runs whole: the 3959 and 3969 DNVGA calls, 1AEB7,
both 1C108(34h) dissolves (1B236's 1C0AD, then 1B23F's 1C0AD, 1D1F2 of
1AE6, 1D397, 1B039 draw_book_page and 19901), 1C08E, 1DE4E, 1C9E8 with
the real 1DD63 check_skip_input (2942 bit 40h skips the int 33 mouse),
1CC85, 1CA01, 1AC14, 1C412 and 1ABC6. Replaced, as the probe replaces
them through the hnm.c API: the film decode, 1CA1B start_hnm (the
first frame's fixed pattern into the back page) and 1CA60 update_hnm,
with DBE7 2, the film's end. Also replaced: the sound driver calls
3975, 3995 and 3999, 1ACE6 and 1AD5E (the music), 1A7C2, the cursor
1DB74 and 1DB67, 1E387 and the DNVGA 0B68 DAC output. The front page
and DAC are compared at each 2572 pass wait of both dissolves, then
the front page, DAC, DS, RNG, the panel backdrop 1C412 leaves in DBDE
and the clip 1B236 starts (AX at 1CA1B). Two films in three take a make
code in CEE8 during 1CA60 (Esc through 1DE54, or Enter at 1DD6B), so
1C9E8 skips through 1C9F1 instead of 1DDA0's poll."""
from io import BytesIO
from pathlib import Path
from struct import pack, unpack
from subprocess import check_output
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE, UC_HOOK_MEM_READ
from unicorn import x86_const as reg
from check_caption import select_font
from check_save import EXE
from check_viewfx import BACK, CS, DS, FRONT, SAVED, SKIP, VGA, chunk, diff, state

# 2942 holds the input devices the harness sets; 3975/3995 the sound
# driver entries it replaces. 2412, 2418 and 241E are the sprites of
# 1B114's three-icon list, which 1B11A sets to 243E-11 for 1B122 alone
# (only 1B114 addresses the list); visions.c draws clip-11 directly and
# its image keeps the CD's initial 0Eh.
IGNORED = SKIP | {0x2942, 0x2412, 0x2413, 0x2418, 0x2419, 0x241e, 0x241f} | set(
    range(0x3975, 0x3979)) | set(range(0x3995, 0x3999))


def check(trace):
    exe = EXE.read_bytes()
    driver, icons, char1, char2, bank, book, pers, por, *phrases = [
        trace.read(unpack("<I", trace.read(4))[0]) for _ in range(10)]
    fonts = {b"DNCHAR.BIN": char1, b"DNCHAR2.BIN": char2}
    cases = frames = skips = 0
    while (head := trace.read(1)) != b"\xff":
        trace.seek(-1, 1)
        label = f"film {cases}"
        start, colours, image, seed = state(trace, label)
        word_seed = chunk(trace, 2, label)
        history = chunk(trace, 0xa2, label)
        script = chunk(trace, 0x11f8, label)
        make = chunk(trace, 1, label)
        cpu = Uc(UC_ARCH_X86, UC_MODE_16)
        cpu.mem_map(0, 0x100000)
        write, read = cpu.mem_write, cpu.mem_read
        write(CS, exe[0x200:])
        write(CS+0xaa, history)
        write(DS, image)
        write(DS+0xaa76, script)
        write(VGA+0x100, driver)
        write(VGA+0x1a1, b"\0")
        write(VGA+0x5bf, colours)
        for i in range(48):
            write(DS+0x38b5+4*i, pack("<HH", 0x100+3*i, VGA//16))
        write(0x30000, b"\xcb")
        for at in (0x3975, 0x3995, 0x3999, 0x397d):
            write(DS+at, pack("<HH", 0, 0x3000))
        base = 0x80000
        for slot, data in zip((0, 0x32, 0x26, 90), (icons, book, pers, por)):
            write(base, data)
            write(DS+0xd844+4*slot, data[:2]+pack("<H", base//16))
            base += (len(data)+31) & ~15
        write(base, bank)
        write(DS+0x47ac, pack("<2H", 0, base//16))
        # The page's phrase bank as 1B07D's 1D035 would load it (477E
        # the resident file, 93h+7*bank for the English banks), as
        # check_book.py.
        cursor = unpack("<H", image[0x11bf:0x11c1])[0]
        key = unpack("<H", history[cursor-0xaa:cursor-0xa8])[0]
        part = int(0xaa7a+4*(key & 2047) >= unpack("<H", script[96:98])[0])
        if base+len(bank) > 0xe0000:
            raise ValueError("sheets overlap the phrase bank")
        write(0xe0000, phrases[part])
        write(DS+0x47b0, pack("<2H", 0, 0xe000))
        write(DS+0x477e, bytes((0x93+7*part,)))
        write(DS+0x2514, pack("<2H", 0xcfec, 0xd46c))
        write(DS+0xdbd6, pack("<5H", BACK//16, FRONT//16, BACK//16, 0, SAVED//16))
        write(DS+0xd824, seed+word_seed)
        write(DS+0xd834, pack("<4H", 0, 0, 320, 200))
        write(DS+0xdc46, b"\xff\x00")
        write(DS+0xdbc8, b"\x0d\x0d")
        write(0x1ae32, pack("<H", DS//16))
        write(DS+0x2942, b"\x40")
        write(DS+0xdbe7, b"\x02")
        write(DS+0x2784, bytes(2))
        write(DS+0xdbb0, icons[:2]+pack("<H", 0x8000))
        for at in (BACK, FRONT, SAVED):
            write(at, start)
        for addr in (0x1db74, 0x1db67, 0x1e387, 0x1a7c2, 0x1ad5e, 0x1ace6,
                     0x1ca1b, 0x1ca60, VGA+0x2572, VGA+0xb68):
            write(addr, b"\xc3")
        for r, v in ((reg.UC_X86_REG_CS, CS), (reg.UC_X86_REG_DS, DS), (reg.UC_X86_REG_SS, DS)):
            cpu.reg_write(r, v//16)
        select_font(cpu, fonts, 1)
        dac = bytearray(colours)
        count = [0]
        opened = [None]

        def output(cpu, address, size, user):
            first = 3*cpu.reg_read(reg.UC_X86_REG_BX)
            n = 3*cpu.reg_read(reg.UC_X86_REG_CX)
            dac[first:first+n] = read(VGA+cpu.reg_read(reg.UC_X86_REG_DX), n)

        def tick(uc, access, address, size, value, user):
            t = unpack("<H", uc.mem_read(DS+0xce7a, 2))[0]
            uc.mem_write(DS+0xce7a, pack("<H", (t+1) & 0xffff))

        def film(cpu, address, size, user):
            # 1CA1B draws the first frame into the draw buffer.
            opened[0] = cpu.reg_read(reg.UC_X86_REG_AX)
            at = unpack("<H", read(DS+0xdbda, 2))[0] << 4
            for y in range(20, 115):
                write(at+320*y+80, bytes((x*7+y*3) & 255 for x in range(80, 240)))

        def update(cpu, address, size, user):
            # 1CA60: the make code arrives while the film updates.
            if make[0]:
                write(DS+0xcee8, make)

        def dissolve(cpu, address, size, user):
            if chunk(trace, 1, label) != b"\2":
                raise ValueError(f"{label}: DOS dissolves more")
            diff(f"{label} dissolve {count[0]}", bytes(read(FRONT, 64000)) + bytes(dac),
                 chunk(trace, 64768, label))
            count[0] += 1

        cpu.hook_add(UC_HOOK_CODE, output, begin=VGA+0xb68, end=VGA+0xb68)
        cpu.hook_add(UC_HOOK_CODE, film, begin=0x1ca1b, end=0x1ca1b)
        cpu.hook_add(UC_HOOK_CODE, update, begin=0x1ca60, end=0x1ca60)
        cpu.hook_add(UC_HOOK_CODE, dissolve, begin=VGA+0x2572, end=VGA+0x2572)
        cpu.hook_add(UC_HOOK_MEM_READ, tick, begin=DS+0xce7a, end=DS+0xce7b)
        write(DS+0xfffc, pack("<H", 0xf400))
        cpu.reg_write(reg.UC_X86_REG_SP, 0xfffc)
        cpu.emu_start(0x1b1ee, 0x1f400, count=40000000)
        if cpu.reg_read(reg.UC_X86_REG_IP) != 0xf400:
            raise ValueError(f"{label}: 1B1EE stopped at {cpu.reg_read(reg.UC_X86_REG_IP):x}")
        if chunk(trace, 1, label) != b"\0":
            raise ValueError(f"{label}: C dissolves more ({count[0]})")
        page, colours, after, seed = state(trace, label)
        word_seed = chunk(trace, 2, label)
        diff(f"{label} front", bytes(read(FRONT, 64000)), page)
        diff(f"{label} DAC", bytes(dac), colours)
        dos = bytes(read(DS, 0x3cbc))
        changed = [i for i in range(0x3cbc) if i not in IGNORED and dos[i] != after[i]]
        if changed:
            raise ValueError(f"{label}: DS " + " ".join(
                f"{i:04X} DOS {dos[i]:02X} C {after[i]:02X}" for i in changed[:60]))
        if bytes(read(DS+0xd824, 4)) != seed+word_seed:
            raise ValueError(f"{label}: RNG")
        if read(DS+0xdc2b, 1)[0]:
            raise ValueError(f"{label}: DC2B still set")
        under = chunk(trace, 460, label)
        saved = b"".join(bytes(read(SAVED+320*(137+y)+150, 20)) for y in range(23))
        diff(f"{label} panel backdrop", saved, under)
        clip = unpack("<H", chunk(trace, 2, label))[0]
        if opened[0] != clip:
            raise ValueError(f"{label}: 1B236 starts clip {opened[0]}, C {clip}")
        skips += make[0] != 0
        cases += 1
        frames += count[0]
    print(f"Matched {cases} 1B1EE Book films ({skips} skipped in 1C9E8): {frames} "
          "dissolve passes with front page and DAC, then page, DAC, DS, the DBDE "
          "panel backdrop and 1B236's clip")


if __name__ == "__main__":
    probe = Path(sys.argv[1]) if len(sys.argv) > 1 else Path("build/Release/bookclip_probe.exe")
    check(BytesIO(check_output([probe.resolve()], cwd=EXE.parents[1])))
