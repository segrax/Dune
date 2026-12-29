"""Exercise the sietch pool callback through DNVGA, including loop reset."""
from hashlib import sha256
from io import BytesIO
from pathlib import Path
from struct import pack
from subprocess import check_output
import sys
from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
from unicorn.x86_const import (UC_X86_REG_CS as CS, UC_X86_REG_DS as DS,
    UC_X86_REG_SS as SS, UC_X86_REG_IP as IP, UC_X86_REG_SP as SP)
from check_save import EXE, DIGEST
from check_attack import resource


def check(probe):
    exe=EXE.read_bytes()
    if sha256(exe).hexdigest()!=DIGEST:
        raise ValueError("Expected the supplied CD executable")
    trace=BytesIO(check_output([probe.resolve()],cwd=EXE.parents[1]))
    driver=resource(trace)
    cpu=Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0,0x100000)
    write,read,reg=cpu.mem_write,cpu.mem_read,cpu.reg_write
    write(0x10000,exe[512:0xf6b0])
    write(0x20000,exe[0xf6b0:0x1336c])
    write(0x2392d,pack("<HH",0x15a,0x4000))
    write(0x2dbd6,pack("<HH",0x6000,0x5000))
    write(0x221da,pack("<H",0x6000))
    # Log the sample number in scratch memory at DS:6002.
    write(0x1ab15,bytes.fromhex("a2 02 60 c3"))
    reg(CS,0x1000)
    reg(DS,0x2000)
    reg(SS,0x2000)
    for test in range(3):
        write(0x40100,driver)
        write(0x401a3,bytes(2))
        page=trace.read(64000)
        write(0x60000,page)
        write(0x50000,page)
        for frame in range(70):
            write(0x26002,b"\0")
            write(0x2fff0,pack("<H",0xf400))
            reg(SP,0xfff0)
            cpu.emu_start(0x1c0b6,0x1f400,count=1000000)
            if cpu.reg_read(IP)!=0xf400:
                raise ValueError(f"Callback stopped at {cpu.reg_read(IP):x}")
            cue=read(0x26002,1)[0]
            if cue not in (0,4) or trace.read(1)!=bytes([3 if cue else 1]):
                raise ValueError(f"Effect mismatch {test}, frame {frame}, DOS {cue}")
            native=trace.read(64000)
            dos=read(0x50000,64000)
            if native!=dos:
                i=next(i for i,v in enumerate(native) if v!=dos[i])
                raise ValueError(f"Pool {test}, frame {frame} ({i%320},{i//320}) C {native[i]} DOS {dos[i]}")
    if trace.read(1):
        raise ValueError("Trailing ripple data")
    print("Matched 210 DOS pool ripple frames and sound requests across three backgrounds")


if __name__=="__main__":
    check(Path(sys.argv[1]) if len(sys.argv)>1 else Path("build/Release/ripple_probe.exe"))
