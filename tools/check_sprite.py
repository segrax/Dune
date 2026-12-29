"""Compare synthetic sprite fixtures with the original CD dispatch and DNVGA."""
from hashlib import sha256
from pathlib import Path
from struct import pack, unpack
from subprocess import Popen, PIPE
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
from unicorn.x86_const import (UC_X86_REG_AX as AX, UC_X86_REG_CS as CS,
    UC_X86_REG_DS as DS, UC_X86_REG_SS as SS, UC_X86_REG_SP as SP,
    UC_X86_REG_IP as IP, UC_X86_REG_BX as BX, UC_X86_REG_DX as DX)
from check_save import DIGEST, EXE


def check(stream):
    exe=EXE.read_bytes()
    if sha256(exe).hexdigest()!=DIGEST:
        raise ValueError("Expected DNCDPRG.EXE CD 3.7")
    cpu=Uc(UC_ARCH_X86,UC_MODE_16)
    cpu.mem_map(0,0x100000)
    write,read,reg=cpu.mem_write,cpu.mem_read,cpu.reg_write
    write(0x10000,exe[512:0xf6b0])
    write(0x20000,exe[0xf6b0:0x1336c])
    driver=stream.read(unpack('<I',stream.read(4))[0])
    write(0x40100,driver)
    write(0x401a1,bytes(1))
    for i in range(48):
        write(0x238b5+4*i,pack('<HH',0x100+3*i,0x4000))
    write(0x2dbb0,pack('<HH',2,0x6000))
    write(0x2dbda,pack('<H',0x5000))
    reg(SS,0x2000)
    cases=[0,0]
    background=bytes([0x98])*64000
    while header:=stream.read(20):
        size,x,y,left,top,right,bottom,clip,flags,base=unpack('<Hhh7H',header)
        data=stream.read(size)
        page=stream.read(64000)
        if len(page)!=64000:
            raise ValueError('Incomplete sprite page')
        width,=unpack('<H',data[4:6])
        label=(f'width={width&511} rle={width>>15} x={x} y={y} '
               f'clip={clip} ({left},{top},{right},{bottom}) flags={flags:04x}')
        # Each fixture starts with a fresh row direction. DNVGA 10AD
        # patches the mirrored byte loops and E50 only restores the
        # forward loops, even when the next sheet uses a different key.
        if flags&0x4000 and base==0 and data[7]>=254:
            write(0x40100,driver)
            write(0x401a1,bytes(1))
        write(0x60000,data)
        write(0x50000,background)
        write(0x1c21a,bytes([base]))
        write(0x2d834,pack('<4H',left,top,right,bottom))
        reg(CS,0x1000)
        reg(DS,0x2000)
        reg(SP,0xfffc)
        write(0x2fffc,pack('<H',0xf400))
        reg(AX,flags)
        reg(DX,x&0xffff)
        reg(BX,y&0xffff)
        # 1C305 preserves the position registers and delegates to 1C30D.
        entry=(0x1c305 if cases[1]&1 else 0x1c30d) if clip else 0x1c22f
        cpu.emu_start(entry,0x1f400,count=500000)
        if cpu.reg_read(IP)!=0xf400 or cpu.reg_read(CS)!=0x1000:
            raise ValueError(f'{label}: DOS did not return')
        if entry==0x1c305 and (cpu.reg_read(DX),cpu.reg_read(BX))!=(x&0xffff,y&0xffff):
            raise ValueError(f'{label}: 1C305 did not preserve the position')
        dos=read(0x50000,64000)
        if page!=dos:
            i=next(i for i,(a,b) in enumerate(zip(page,dos)) if a!=b)
            raise ValueError(f'{label}: pixel {i%320},{i//320} DOS {dos[i]} native {page[i]}')
        cases[clip]+=1
    if cases!=[788,1356]:
        raise ValueError(f'Unexpected transformed and clipped sprite counts {cases}')
    print(f'Matched {cases[1]} DOS clipped sprites and {cases[0]} scaled and flipped sprites')


if __name__=='__main__':
    probe=Path(sys.argv[1] if len(sys.argv)>1 else 'build/Release/sprite_test.exe')
    with Popen([probe.resolve(),'--dos'],cwd=EXE.parents[1],stdout=PIPE) as p:
        check(p.stdout)
    if p.returncode:
        raise SystemExit(p.returncode)
