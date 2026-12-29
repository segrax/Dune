"""Compare CD 3.7's 1B8A7 load_globe_data with globe.c load_globe_data.

Each case stores the native longitude and latitude at 197C/197E and
calls 1B8A7 directly. 1F0B9 load_resource is the disk callee: its
resource (SI) and destination are logged and it delivers the GLOBDATA
the native read. 1C13E select_sprite_sheet (compared by check_sheet.py)
is logged with its sheet. 1C0F4 is the page publication and is logged.
1BA75 init_globe_view and 1B9F6 run for real. The meridian centres at
494C+8i and the tilt at 2460 are compared with the native centre[] and
tilt, and the loads with the native archive reads."""
from hashlib import sha256
from io import BytesIO
from pathlib import Path
from struct import pack, unpack
from subprocess import check_output
import sys

from unicorn import UC_HOOK_CODE, Uc, UC_ARCH_X86, UC_MODE_16
from unicorn.x86_const import (UC_X86_REG_CS as CS, UC_X86_REG_DS as DS,
    UC_X86_REG_ES as ES, UC_X86_REG_SS as SS, UC_X86_REG_SP as SP,
    UC_X86_REG_IP as IP, UC_X86_REG_AX as AX, UC_X86_REG_SI as SI,
    UC_X86_REG_DI as DI)
from check_save import DIGEST, EXE

CASES = 400


def check(native):
    image = EXE.read_bytes()
    if sha256(image).hexdigest() != DIGEST:
        raise ValueError("Expected the supplied CD 3.7 executable")
    trace = BytesIO(check_output([str(Path(native).resolve())], cwd=EXE.parents[1]))
    table = trace.read(99*8)
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    write, read = cpu.mem_write, cpu.mem_read
    put, get = cpu.reg_write, cpu.reg_read
    write(0x10000, image[512:0xf6b0])
    write(0x20000, image[0xf6b0:0x1336c])
    write(0x24948, table)
    put(CS, 0x1000)
    put(DS, 0x2000)
    put(SS, 0x2000)
    write(0x1f0b9, b"\xc3")
    write(0x1c13e, b"\xc3")
    write(0x1c0f4, b"\xc3")
    calls = []
    globdata = b""

    def stub(cpu, address, size, data):
        if address == 0x1f0b9:
            calls.append(("load", get(SI), get(ES), get(DI)))
            write(get(ES)*16+get(DI), globdata)
        elif address == 0x1c13e:
            calls.append(("sheet", get(AX)))
        else:
            calls.append(("publish",))

    for address in (0x1f0b9, 0x1c13e, 0x1c0f4):
        cpu.hook_add(UC_HOOK_CODE, stub, begin=address, end=address)
    first = True
    for case in range(CASES):
        if first:
            size, = unpack("<H", trace.read(2))
            globdata = trace.read(size)
        lon, lat, count = unpack("<HhH", trace.read(6))
        names = [trace.read(16).split(b"\0")[0].decode() for _ in range(min(count, 4))]
        ok, = unpack("<H", trace.read(2))
        centres = unpack("<99H", trace.read(198))
        tilt, = unpack("<h", trace.read(2))
        if not ok:
            raise ValueError(f"Case {case}: native load_globe_data failed")
        want = ["GLOBDATA.HSQ", "FRESK.HSQ"] if first else []
        if names != want:
            raise ValueError(f"Case {case}: native read {names}, expected {want}")
        first = False
        write(0x2197c, pack("<Hh", lon, lat))
        write(0x24c60, bytes(len(globdata)))
        calls.clear()
        write(0x2fffc, pack("<H", 0xf400))
        put(SP, 0xfffc)
        cpu.emu_start(0x1b8a7, 0x1f400, count=100000)
        if get(IP) != 0xf400 or get(SP) != 0xfffe:
            raise ValueError(f"Case {case}: 1B8A7 did not return")
        expected = [("load", 0x92, 0x2000, 0x4c60), ("sheet", 1), ("publish",)]
        if calls != expected:
            raise ValueError(f"Case {case}: DOS calls {calls}")
        if bytes(read(0x24c60, len(globdata))) != globdata:
            raise ValueError(f"Case {case}: GLOBDATA not delivered")
        dos = [unpack("<H", read(0x2494c+8*i, 2))[0] for i in range(99)]
        if list(centres) != dos:
            i = next(i for i in range(99) if centres[i] != dos[i])
            raise ValueError(f"Case {case} lon {lon:04x} lat {lat}: centre {i} "
                             f"native {centres[i]} DOS {dos[i]}")
        dos_tilt, = unpack("<h", read(0x22460, 2))
        if tilt != dos_tilt:
            raise ValueError(f"Case {case}: tilt native {tilt} DOS {dos_tilt}")
    if trace.read():
        raise ValueError("Unexpected trailing native records")
    print(f"Matched 1B8A7 on {CASES} direct calls: GLOBDATA load, 99 meridian "
          "centres, tilt, sheet 1 and the 1C0F4 publication")


if __name__ == "__main__":
    check(sys.argv[1])
