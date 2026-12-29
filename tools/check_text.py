"""Compare native text primitives with CD glyph, string, number and command routines."""
from hashlib import sha256
from io import BytesIO
from pathlib import Path
from struct import calcsize, pack, unpack
from subprocess import check_output
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
from unicorn import x86_const as reg
from check_attack import CS, DS, SCREEN, VGA, resource
from check_caption import select_font
from check_save import EXE, DIGEST

BANK = 0x60000
FIELD = 0xf000  # scratch bytes in DS for 1E2E3 and 1E31C
MENUS = ((0x8001,0x4002,0x0003,0x0000,0x4000),
         (0x0048,0x8049,0xc04a,0x0018,0x0115),
         (0x0020,0x0021,0x0022,0x0023,0x0024),
         (0x80c2,0x00c3,0x8000,0x0116,0x40e2))


def pattern():
    return bytes((i*7 + i//320) & 255 for i in range(64000))


def check(native):
    exe = EXE.read_bytes()
    if sha256(exe).hexdigest() != DIGEST:
        raise ValueError("Expected supplied DNCDPRG.EXE CD 3.7")
    trace = BytesIO(check_output([native.resolve()], cwd=EXE.parents[1]))
    driver = resource(trace)
    fonts = {key: resource(trace) for key in (b"DNCHAR.BIN", b"DNCHAR2.BIN")}
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    write, read = cpu.mem_write, cpu.mem_read

    def put(offset, fmt, *values):
        write(DS + offset, pack("<" + fmt, *values))

    def get(offset, fmt):
        return unpack("<" + fmt, read(DS + offset, calcsize("<" + fmt)))

    write(CS, exe[0x200:])
    write(VGA + 0x100, driver)
    write(VGA + 0x1a1, b"\0")
    put(0x2514, "2H", 0xcfec, 0xd46c)
    put(0xd834, "4H", 0, 0, 320, 200)
    put(0xdbd6, "3H", SCREEN//16, SCREEN//16, SCREEN//16)
    put(0xdbda, "H", SCREEN//16)
    put(0xdce6, "B", 0)
    put(0x47ac, "2H", 0, BANK//16)
    put(0xfffc, "H", 0xf400)
    for i in range(48):
        put(0x38b5 + 4*i, "2H", 0x100 + 3*i, VGA//16)
    for r, value in ((reg.UC_X86_REG_CS, CS//16), (reg.UC_X86_REG_DS, DS//16),
                     (reg.UC_X86_REG_SS, DS//16), (reg.UC_X86_REG_ES, DS//16)):
        cpu.reg_write(r, value)

    def call(entry, **regs):
        for name, value in regs.items():
            cpu.reg_write(getattr(reg, "UC_X86_REG_" + name.upper()), value & 0xffff)
        cpu.reg_write(reg.UC_X86_REG_SP, 0xfffc)
        cpu.emu_start(CS + entry, CS + 0xf400, count=2000000)
        if cpu.reg_read(reg.UC_X86_REG_IP) != 0xf400:
            raise ValueError(f"{entry:x} stopped at {cpu.reg_read(reg.UC_X86_REG_IP):04x}")

    def glyph(c):
        call(get(0x2518, "H")[0], ax=c)

    def compare(what, dos, size=64000, width=320):
        actual = trace.read(size)
        if len(actual) != size:
            raise ValueError(f"{what}: incomplete native trace")
        if dos != actual:
            diff = [i for i in range(size) if dos[i] != actual[i]]
            i = diff[0]
            raise ValueError(f"{what}: {len(diff)} differences, first at "
                             f"({i%width},{i//width}) DOS {dos[i]} C {actual[i]}")

    def screen():
        return bytes(read(SCREEN, 64000))

    counts = dict(glyphs=0, numbers=0, fields=0, commands=0, phrases=0)
    controls = {}
    for language in range(1, 8):
        select_font(cpu, fonts, language)
        bank = resource(trace)
        write(BANK, bank)
        count = unpack("<H", bank[:2])[0] // 2
        for index in range(count):
            start = unpack("<H", bank[2*index:2*index+2])[0]
            end = bank.find(b"\xff", start)
            for code in (1, 6, 8):
                if code in bank[start:end]:
                    controls[code] = controls.get(code, 0) + 1

        for font, entry in ((0, 0x1d068), (1, 0x1d075)):
            write(SCREEN, pattern())
            call(entry)
            for p in range(2):
                for c in range(128):
                    put(0xdbe4, "H", ((c*5 + 17) & 255) | (0x9c00 if p else 0))
                    call(0x1d04e, dx=20*(c % 16), bx=92*p + 11*(c//16))
                    glyph(c)
            put(0xdbe4, "H", 0x31f4)
            call(0x1d04e, dx=316, bx=184)
            glyph(ord("W"))
            call(0x1d04e, dx=319, bx=190)
            glyph(ord("M"))
            compare(f"Language {language} font {font} glyphs", screen())
            counts["glyphs"] += 258

        write(SCREEN, pattern())
        call(0x1d068)
        for i in range(260):
            value = i*4 + i//50 if i < 250 else 990 + i - 250
            put(0xdbe4, "H", 0xf500 | (i & 63))
            call(0x1e290, dx=24*(i % 13), bx=10*(i//13), ax=value)
        compare(f"Language {language} 1E290 digits", screen())
        write(SCREEN, pattern())
        call(0x1d075)
        for i in range(256):
            put(0xdbe4, "H", (0 if i & 1 else 0x2200) | (255 - i))
            call(0x1d04e, dx=24*(i % 13), bx=9*(i//13))
            call(0x1e295, ax=i | 0x300)
        compare(f"Language {language} 1E295 digits", screen())
        counts["numbers"] += 516

        for value in range(1100):
            write(DS + FIELD, b"#"*8)
            call(0x1e2e3, si=FIELD + 5, ax=value, es=DS//16)
            compare(f"1E2E3 value {value}", bytes(read(DS + FIELD, 8)), 8, 8)
        for i in range(1800):
            value = i*37 % 65536 if i < 1000 else i - 1000 if i < 1500 else 65535 - (i-1500)*97
            write(DS + FIELD, b"#"*8)
            call(0x1e31c, si=FIELD + 6, ax=value, es=DS//16)
            compare(f"1E31C value {value}", bytes(read(DS + FIELD, 8)), 8, 8)
        for phrase in (194, 195):
            for value in (0, 5, 10, 99, 100, 365, 999, 1500):
                call(0x1e2db, si=phrase, ax=value)
                start = unpack("<H", read(BANK + 2*(phrase-1), 2))[0]
                compare(f"Language {language} 1E2DB {phrase} = {value}",
                        bytes(read(BANK + start, 16)), 16, 16)
        counts["fields"] += 2916

        for m, menu in enumerate(MENUS):
            write(SCREEN, pattern())
            for row, command in enumerate(menu):
                call(0x1d48a, ax=command, cx=row)
            compare(f"Language {language} 1D48A menu {m}",
                    bytes(read(SCREEN + 152*320, 48*320)), 48*320)
            flags = b"".join(bytes(read(DS + 0x1b50 + 14*row, 2)) for row in range(5))
            compare(f"Language {language} 1D48A menu {m} flags", flags, 10, 10)
            counts["commands"] += 5

        found = 0
        while True:
            phrase, = unpack("<H", trace.read(2))
            if not phrase:
                break
            write(SCREEN, pattern())
            call(0x1d075 if found & 1 else 0x1d068)
            call(0x1d194, ax=phrase, dx=6 + found, bx=8 + found,
                 cx=0xf3fa if found & 2 else 0x00f5)
            compare(f"Language {language} 1D194 phrase {phrase:x}", screen())
            found += 1
            counts["phrases"] += 1
        for small in range(2):
            write(SCREEN, pattern())
            write(DS + FIELD, bytes((0x41,0x85,0x42,0x0d,0x43,0xfe,0x0d,0x0d,0x44,0xff,0x45)))
            call(0x1d075 if small else 0x1d068)
            put(0xdbe4, "H", 0x1cf0)
            call(0x1d04e, dx=300, bx=170)
            call(0x1d1bb, si=FIELD, es=DS//16)
            compare(f"Language {language} 1D1BB control codes, font {small}", screen())
            counts["phrases"] += 1
    if trace.read(1):
        raise ValueError("Unexpected native output")
    print(f"Matched {counts['glyphs']} glyphs, {counts['numbers']} printed numbers, "
          f"{counts['fields']} decimal fields, {counts['commands']} command rows and "
          f"{counts['phrases']} multiline strings in seven languages")
    print("Command phrases with codes 1, 6 and 8: " +
          ", ".join(f"{code}: {controls.get(code, 0)}" for code in (1, 6, 8)))


if __name__ == "__main__":
    check(Path(sys.argv[1]) if len(sys.argv) > 1 else Path("build/Release/text_probe.exe"))
