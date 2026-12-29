"""Compare Book history pages to CD 3.7 DNCDPRG and DNVGA."""
import argparse
import hashlib
import io
from pathlib import Path
from struct import pack, unpack_from
import subprocess

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
from unicorn import x86_const as reg

from check_attack import CS, DS, VGA, SHEET, SCREEN, EXE_HASH, PIXELS, resource
from check_caption import select_font


def word(data, at):
    return unpack_from("<H", data, at)[0]


def check(native):
    trace = io.BytesIO(subprocess.check_output([str(Path(native).resolve()), "--trace"]))
    exe = Path("data/DNCDPRG.EXE").read_bytes()
    if hashlib.sha256(exe).hexdigest() != EXE_HASH:
        raise ValueError("unsupported DNCDPRG.EXE")
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    read, write = cpu.mem_read, cpu.mem_write
    write(CS, exe[0x200:])
    write(VGA+0x100, resource(trace))
    write(VGA+0x1a1, b"\0")  # disable retrace wait
    fonts = {name: resource(trace) for name in (b"DNCHAR.BIN", b"DNCHAR2.BIN")}

    def put(offset, fmt, *values):
        write(DS + offset, pack("<" + fmt, *values))

    for number, location in [(0, SHEET), (50, 0x80000)]:
        data = resource(trace)
        write(location, data)
        write(DS+0xd844+4*number, data[:2]+pack("<H", location//16))
    world = trace.read(0x1261)
    write(DS, world)
    script = trace.read(0x11f8)
    history = trace.read(0xa2)
    write(DS+0xaa76, script)
    write(CS+0xaa, history)
    put(0x2514, "2H", 0xcfec, 0xd46c)
    put(0xd834, "4H", 0, 0, 320, 200)
    put(0xdbd6, "3H", *([SCREEN//16]*3))
    put(0xdc32, "H", (DS + 0x4c60)//16)
    put(0xd824, "H", 42)
    put(0xfffc, "H", 0xf400)
    for i in range(48):
        put(0x38b5 + 4*i, "2H", 0x100 + 3*i, VGA//16)
    cpu.reg_write(reg.UC_X86_REG_CS, CS//16)
    cpu.reg_write(reg.UC_X86_REG_DS, DS//16)
    cpu.reg_write(reg.UC_X86_REG_SS, DS//16)
    put(0x47ac, "4H", 0, 0x6000, 0, 0x7000)
    put(0xc6, "B", 1)
    put(0x2784, "H", 0xffff)
    pages = (word(world, 0x11bd) - 0xaa)//2
    put(0xdbb4, "B", 0xff)
    put(0x22a6, "H", 0xffff)
    initials = set()
    for language in range(1, 8):
        select_font(cpu, fonts, language)
        write(0x60000, resource(trace))
        banks = [resource(trace), resource(trace)]
        for i in range(pages):
            key = word(history, i*2)
            bank = int(0xaa7a + 4*(key & 2047) >= word(script,96))
            write(0x70000, banks[bank])
            put(0x477e, "B", 0x92 + language + 7*bank)
            put(0x11bf, "H", 0xaa + i*2)
            put(0x479e, "H", 0)
            write(SCREEN, bytes(64000))
            cpu.reg_write(reg.UC_X86_REG_SP, 0xfffc)
            cpu.emu_start(0x1b039, 0x1f400, count=3000000)
            if cpu.reg_read(reg.UC_X86_REG_IP) != 0xf400:
                raise ValueError("Book page failed to return")
            initials.add(read(DS+0xa6b0, 1)[0])
            dos = read(SCREEN, PIXELS)
            native_page = trace.read(PIXELS)
            if len(native_page) != PIXELS:
                raise ValueError("truncated Book page")
            if native_page != dos:
                diff = [j for j in range(PIXELS) if dos[j]!=native_page[j]]
                j = diff[0]
                raise ValueError(f"language {language}, page {i+1}, {len(diff)} differences, "
                                 f"first at {j%320},{j//320} DOS={dos[j]} C={native_page[j]}")
            palette = trace.read(768)
            dos_palette = read(VGA+0x5bf,768)
            if len(palette) != 768:
                raise ValueError("truncated Book palette")
            if palette != dos_palette:
                j = next(j for j in range(768) if dos_palette[j]!=palette[j])
                raise ValueError(f"page {i+1}, DAC slot {j//3} DOS={dos_palette[j]} C={palette[j]}")
    if not set(b"ADELOPSTU") < initials:
        raise ValueError("did not exercise all nine decorative letters and fallback")
    if trace.read(1):
        raise ValueError("trailing Book trace data")
    print(f"{pages*7} Book history pages and palettes match DOS")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("native")
    check(parser.parse_args().native)
