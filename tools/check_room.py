"""Compare each SAL polygon with the CD edge walker and VGA span routine."""
from hashlib import sha256
from io import BytesIO
from pathlib import Path
from struct import pack
from subprocess import check_output
import sys
from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
from unicorn.x86_const import (UC_X86_REG_CS as CS, UC_X86_REG_DS as DS,
    UC_X86_REG_SS as SS, UC_X86_REG_IP as IP, UC_X86_REG_SP as SP,
    UC_X86_REG_SI as SI)
from check_save import EXE, DIGEST
from check_attack import resource


def check(probe):
    exe=EXE.read_bytes()
    if sha256(exe).hexdigest()!=DIGEST:
        raise ValueError("Expected the supplied CD executable")
    trace=BytesIO(check_output([probe.resolve()],cwd=EXE.parents[1]))
    driver=resource(trace)
    cpu=Uc(UC_ARCH_X86,UC_MODE_16)
    cpu.mem_map(0,0x100000)
    write,read=cpu.mem_write,cpu.mem_read
    write(0x10000,exe[512:0xf6b0])
    # DNVGA loads at 0100h. Draw with zero page displacement.
    write(0x40100,driver)
    write(0x401a3,bytes(2))
    write(0x23945,pack("<HH",0x39e9,0x4000))
    write(0x2dbda,pack("<H",0x5000))
    cpu.reg_write(CS,0x1000)
    cpu.reg_write(DS,0x2000)
    cpu.reg_write(SS,0x2000)
    blank=b"\xa5"*(320*152)
    for bank,expected in (("PALACE",38),("SIET",55),("HARK",2),("VILG",0)):
        count=0
        while data:=resource(trace):
            count+=1
            native=trace.read(len(blank))
            write(0x50000,blank)
            write(0x26000,data)
            write(0x2fff0,pack("<H",0xf400))
            cpu.reg_write(SI,0x6002)
            cpu.reg_write(SP,0xfff0)
            cpu.emu_start(0x13be9,0x1f400,count=2000000)
            if cpu.reg_read(IP)!=0xf400 or cpu.reg_read(SI)!=0x6000+len(data):
                raise ValueError(f"{bank} {count} ended at {cpu.reg_read(IP):04x}")
            dos=read(0x50000,len(blank))
            if native!=dos:
                i=next(i for i,n in enumerate(native) if n!=dos[i])
                raise ValueError(f"{bank} polygon {count} at ({i%320},{i//320}) "
                                 f"C {native[i]} DOS {dos[i]}")
        if count!=expected:
            raise ValueError(f"{bank} expected {expected} polygons, got {count}")
    if trace.read(1):
        raise ValueError("Trailing polygon data")
    print("Matched all 95 SAL polygons against CD 13BE9 and DNVGA 38E9")


if __name__=="__main__":
    check(Path(sys.argv[1]) if len(sys.argv)>1 else Path("build/Release/room_probe.exe"))
