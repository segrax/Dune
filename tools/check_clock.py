"""Compare native sun, moon and day counter with CD 11A0F, 11A34 and DNVGA."""
from hashlib import sha256
from io import BytesIO
from pathlib import Path
from struct import pack, unpack
from subprocess import check_output
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
from unicorn.x86_const import (UC_X86_REG_CS as REG_CS, UC_X86_REG_DS as REG_DS,
    UC_X86_REG_SS as REG_SS, UC_X86_REG_SP as SP, UC_X86_REG_IP as IP,
    UC_X86_REG_SI as SI)
from check_attack import CS, DS, SHEET, SCREEN, VGA, resource
from check_caption import select_font
from check_save import EXE, DIGEST


def check(native):
    exe=EXE.read_bytes()
    if sha256(exe).hexdigest()!=DIGEST:
        raise ValueError("Expected supplied DNCDPRG.EXE CD 3.7")
    trace=BytesIO(check_output([native.resolve()],cwd=EXE.parents[1]))
    driver=resource(trace)
    fonts={key:resource(trace) for key in (b"DNCHAR.BIN",b"DNCHAR2.BIN")}
    icons=resource(trace)
    cpu=Uc(UC_ARCH_X86,UC_MODE_16)
    cpu.mem_map(0,0x100000)
    write,read=cpu.mem_write,cpu.mem_read
    write(CS,exe[0x200:])
    write(VGA+0x100,driver)
    write(VGA+0x1a1,b"\0")
    write(SHEET,icons)
    write(DS+0xdbb0,icons[:2]+pack("<H",SHEET//16))
    write(DS+0xdbd6,pack("<3H",*([SCREEN//16]*3)))
    write(DS+0x2514,pack("<HH",0xcfec,0xd46c))
    write(DS+0xd834,pack("<4H",0,0,320,200))
    write(DS+0xfffc,pack("<H",0xf400))
    for i in range(48):
        write(DS+0x38b5+4*i,pack("<HH",0x100+3*i,VGA//16))
    for reg,value in ((REG_CS,CS//16),(REG_DS,DS//16),(REG_SS,DS//16)):
        cpu.reg_write(reg,value)

    def call(entry):
        cpu.reg_write(SP,0xfffc)
        cpu.emu_start(entry,0x1f400,count=1000000)
        if cpu.reg_read(IP)!=0xf400:
            raise ValueError(f"{entry:x} stopped at {cpu.reg_read(IP):04x}")

    # 11A0F selects ICONES and draws the left panel before redrawing the clock.
    cpu.reg_write(SI,0x1af4)
    call(0x1d200)
    base=bytes(read(SCREEN,64000))
    # ICONES already selected, software cursor hidden. Give 1C4AA a
    # separate front page to verify the copy rectangle of 11A0F.
    front=0x90000
    write(DS+0x2784,b"\0\0")
    write(DS+0xdc46,b"\xff")
    write(DS+0xdbd6,pack("<H",front//16))
    def day_panel(day):
        for phase in range(16):
            ticks,=unpack("<H",trace.read(2))
            if ticks!=16*day+phase:
                raise ValueError("Unexpected clock input")
            write(DS+2,pack("<H",ticks))
            write(SCREEN,base)
            write(front,base)
            call(0x11a0f)
            for y in range(176,200):
                dos=read(front+320*y,34)
                actual=trace.read(34)
                if len(actual)!=34:
                    raise ValueError("Incomplete clock panel")
                if dos!=actual:
                    x=next(i for i,v in enumerate(actual) if v!=dos[i])
                    raise ValueError(f"Language {language}, ticks {ticks} at ({x},{y}): "
                                     f"DOS {dos[x]} C {actual[x]}")

    for language in range(1,8):
        select_font(cpu,fonts,language)
        for day in (0,8,9,98,99,258,364,365,4095):
            day_panel(day)
    # Repeat the final language with all four clip edges inset.
    write(DS+0x1efe,pack("<4H",10,183,26,188))
    day_panel(0)
    if trace.read(1):
        raise ValueError("Unexpected native output")
    print("Matched 1,008 CD clock panels in seven languages and 16 inset clipping cases")


if __name__=="__main__":
    check(Path(sys.argv[1]) if len(sys.argv)>1 else Path("build/Release/clock_probe.exe"))
