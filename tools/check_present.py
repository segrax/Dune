"""Compare 188D2 present_phrase_section (its 188DA tail) with tools/present_probe.c.

Each case loads the native DS:0000..3CBB, Session (46D6..485D) and the
seed D824, unpacks the phrase with 188F1 from the bank at 47B4 (as 188CF
does), substitutes its earlier sections with 18944 (as 194DD does), and
runs 188D2 unstubbed with 28E7 the native caption mode: 18944 into A6B0,
the 28E7 test, 18888 or 188E1. Only the layout 18B11 (check_caption's)
records that it was reached and returns, and the bank loader 1D00F
returns with the bank at 47B0. The page in A6B0 (FE or FF ends it; a
page that begins with a control is empty, the others lose their A0..CF
bytes), whether 18B11 was reached, DS, Session (477F, 18944's code byte,
aside) and the seed must equal present_phrase after text_spoken_page.
No section of PHRASE11 or PHRASE12 begins with a control, so 188E4's
return is not reached; 28E7 stays below 2 for the defeat (1A0FE), so
1888D's jump is not either."""
from hashlib import sha256
from io import BytesIO
from pathlib import Path
from struct import pack, unpack
from subprocess import check_output
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
from unicorn import x86_const as reg
from check_attack import CS, DS, EXE_HASH, resource

SESSION = 0x188
LAYOUT, LOADER = 0x18b11, 0x1d00f


def check(native):
    exe = Path("data/DNCDPRG.EXE").read_bytes()
    if sha256(exe).hexdigest() != EXE_HASH:
        raise ValueError("Expected the supplied CD 3.7 executable")
    trace = BytesIO(check_output([Path(native).resolve()], cwd=Path("data").resolve().parent))
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    read, write = cpu.mem_read, cpu.mem_write
    write(CS, exe[512:])
    write(LOADER, b"\xc3")                            # the bank is in place
    write(0x40000, resource(trace))
    banks = [None, resource(trace), resource(trace)]
    for bank in (1, 2):
        write((4 + bank) << 16, banks[bank])
    for r, value in ((reg.UC_X86_REG_CS, CS >> 4), (reg.UC_X86_REG_DS, DS >> 4),
                     (reg.UC_X86_REG_SS, DS >> 4)):
        cpu.reg_write(r, value)
    laid_out = [False]

    def on_layout(uc, address, size, data):
        laid_out[0] = True
        sp = cpu.reg_read(reg.UC_X86_REG_SP)
        cpu.reg_write(reg.UC_X86_REG_IP, unpack("<H", read(DS + sp, 2))[0])
        cpu.reg_write(reg.UC_X86_REG_SP, sp + 2)

    cpu.hook_add(UC_HOOK_CODE, on_layout, begin=LAYOUT, end=LAYOUT)

    def take(n):
        data = trace.read(n)
        if len(data) != n:
            raise ValueError("incomplete native trace")
        return data

    def run(address):
        write(DS + 0xfffc, pack("<H", 0xf400))
        cpu.reg_write(reg.UC_X86_REG_SP, 0xfffc)
        cpu.reg_write(reg.UC_X86_REG_DS, DS >> 4)
        cpu.emu_start(address, CS + 0xf400, count=300000)
        if cpu.reg_read(reg.UC_X86_REG_IP) != 0xf400:
            raise ValueError(f"DOS routine {address:x} failed to return")

    cases = drawn = speech = 0
    while (tag := take(1)) == b"\1":
        write(DS, exe[0xf6b0:0x1336c])
        write(DS, take(0x3cbc))
        write(DS + 0x46d6, take(SESSION))
        pointers = bytes(read(DS + 0x47ac, 10)), bytes(read(DS + 0x47b8, 2))
        write(DS + 0xd824, take(2))
        write(DS + 0x47ac, pack("<HH", 0, 0x4000))
        bank, number = take(1)[0], unpack("<H", take(2))[0]
        section, captions = take(1)[0], take(1)[0]
        data = banks[bank]
        start, = unpack("<H", data[2*number-2:2*number])
        table_size, = unpack("<H", data[:2])
        write(DS + 0x47b4, data[table_size-2:table_size])
        write(DS + 0x47b0, pack("<HH", 0, (4 + bank) << 12))
        write(DS + 0x28e7, bytes((captions,)))
        cpu.reg_write(reg.UC_X86_REG_ES, (4 + bank) << 12)
        cpu.reg_write(reg.UC_X86_REG_SI, start)
        run(0x188f1)
        write(DS + 0x47e0, b"\0")                    # 188B6; 47DE keeps 1B17A's line flags
        cpu.reg_write(reg.UC_X86_REG_ES, DS >> 4)
        for _ in range(section):                       # 194DD's earlier sections
            cpu.reg_write(reg.UC_X86_REG_DI, 0xa6b0)
            run(0x18944)
        laid_out[0] = False
        run(0x188d2)
        # 47AC and 47B4 hold the DOS segments of the command and phrase
        # banks, 47B8 the segment of 47B6 (189CC); the native image keeps
        # its own values.
        write(DS + 0x47ac, pointers[0])
        write(DS + 0x47b8, pointers[1])
        label = f"case {cases} bank {bank} phrase {number}.{section} mode {captions}"
        page = bytes(read(DS + 0xa6b0, 1024))
        page = page[:min(page.find(b"\xfe") % 1025, page.find(b"\xff") % 1025)]
        text = take(unpack("<H", take(2))[0])
        if page and page[0] & 0x80:
            page = b""
        if not any(c >= 0xd0 for c in page):
            page = bytes(c for c in page if not 0xa0 <= c < 0xd0).replace(b"\r", b"\n")
            if page != text:
                raise ValueError(f"{label}: page DOS {page!r} C {text!r}")
        if take(1)[0] != laid_out[0]:
            raise ValueError(f"{label}: 18B11 DOS {laid_out[0]}")
        if take(1)[0] > 1:  # 18888 draws nothing, so mode 2 has no leaf call
            raise ValueError(f"{label}: the native presented the page more than once")
        # 477F is 18944's code byte (18A44 reads it): the page's FE or FF
        # stays there. The C passes the code as an argument instead.
        for what, base, size in (("DS", DS, 0x3cbc), ("Session", DS + 0x46d6, SESSION),
                                 ("seed", DS + 0xd824, 2)):
            dos, c = bytes(read(base, size)), take(size)
            if what == "Session":
                c = c[:0x477f - 0x46d6] + dos[0x477f - 0x46d6:0x4780 - 0x46d6] + c[0x4780 - 0x46d6:]
            if dos != c:
                i = next(i for i in range(size) if dos[i] != c[i])
                at = base - DS + i
                raise ValueError(f"{label}: {what} {at:04x} DOS {dos[i]:02x} C {c[i]:02x}")
        cases += 1
        drawn += laid_out[0]
        speech += captions == 2
    if tag != b"\0" or trace.read(1):
        raise ValueError("Unexpected native output")
    if cases - drawn - speech:
        raise ValueError("a bank page began with a control")
    print(f"Matched 188D2 in {cases} cases: {drawn} laid out by 18B11, "
          f"{speech} speech only through 18888")


if __name__ == "__main__":
    check(Path(sys.argv[1]) if len(sys.argv) > 1 else Path("build/Release/present_probe.exe"))
