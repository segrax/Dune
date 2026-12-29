"""Execute the CD arrival dispatcher through character redistribution."""
from hashlib import sha256
from io import BytesIO
from pathlib import Path
from struct import pack
from subprocess import check_output
import sys
from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
from unicorn.x86_const import (UC_X86_REG_CS as CS, UC_X86_REG_DS as DS,
    UC_X86_REG_ES as ES, UC_X86_REG_SS as SS, UC_X86_REG_SP as SP,
    UC_X86_REG_IP as IP, UC_X86_REG_SI as SI, UC_X86_REG_BX as BX,
    UC_X86_REG_AX as AX)
from check_save import DIGEST, EXE


def compare(trace):
    exe=EXE.read_bytes()
    if sha256(exe).hexdigest()!=DIGEST:
        raise ValueError("Expected the CD 3.7 executable")
    cpu=Uc(UC_ARCH_X86,UC_MODE_16)
    cpu.mem_map(0,0x100000)
    read,write=cpu.mem_read,cpu.mem_write
    write(0x10000,exe[0x200:0xf6b0])
    write(0x20000,exe[0xf6b0:0x1336c])
    write(0x2d828,pack("<H",42))
    for r in (DS,ES,SS):
        cpu.reg_write(r,0x2000)
    cpu.reg_write(CS,0x1000)
    for n in range(70*24):
        site=trace.read(1)[0]
        case=f"site {site}, pass {n%24}"
        if site!=1+n//24:
            raise ValueError(f"Missing arrival at {case}")
        write(0x20000,trace.read(0x1261))
        write(0x246d6,trace.read(0x188))
        cpu.reg_write(SI,0x100+(site-1)*28)
        cpu.reg_write(SP,0xfff0)
        cpu.emu_start(0x1401f,0x14057,count=100000)
        if cpu.reg_read(IP)!=0x4057:
            raise ValueError(f"{case} stopped at {cpu.reg_read(IP):x}")
        for base,length in [(0,0x1261),(0x46d6,0x188)]:
            actual=trace.read(length)
            expected=read(0x20000+base,length)
            if expected!=actual:
                i=next(i for i,b in enumerate(expected) if b!=actual[i])
                raise ValueError(f"{case}, offset {base+i:04x} DOS {expected[i]} C {actual[i]}")
        cpu.reg_write(BX,65535)
        write(0x2ffee,pack("<H",0xf400))
        cpu.reg_write(SP,0xffee)
        cpu.emu_start(0x1e3df,0x1f400,count=1000)
        if cpu.reg_read(IP)!=0xf400 or trace.read(2)!=pack("<H",cpu.reg_read(AX)):
            raise ValueError(f"{case} changed the random stream")
    if trace.read(1):
        raise ValueError("Unexpected arrival records")
    print("Matched 1,680 DOS site arrivals including character placement and random draws")


if __name__=="__main__":
    path=Path(sys.argv[1]) if len(sys.argv)>1 else Path("build/Release/arrival_probe.exe")
    compare(BytesIO(check_output([path.resolve()],cwd=EXE.parents[1])))
