"""Compare room picking, menu hover and click rows on the full 320x200 page."""
from hashlib import sha256
from io import BytesIO
from pathlib import Path
from struct import pack, unpack
from subprocess import check_output
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
from unicorn.x86_const import (UC_X86_REG_CS as CS, UC_X86_REG_DS as DS,
    UC_X86_REG_ES as ES, UC_X86_REG_SS as SS, UC_X86_REG_SP as SP,
    UC_X86_REG_IP as IP, UC_X86_REG_AX as AX, UC_X86_REG_BX as BX,
    UC_X86_REG_DX as DX)
from check_save import DIGEST, EXE


def sweep(cpu, entry):
    """Call the DOS routine for every DX,BX and collect AL in ES:DI."""
    # A 16-bit loop keeps 64,000 calls inside Unicorn. Only DI is
    # scratch in the target routines among the loop's three registers.
    code = bytearray.fromhex('31 ff 31 db')        # DI=0, BX=0
    row = len(code)
    code += bytes.fromhex('31 d2')                 # DX=0
    pixel = len(code)
    code += bytes.fromhex('57 b0 ff e8')          # save DI, AL=FF, near call
    code += pack('<h',entry-(0x1f000+len(code)+2))
    if entry==0x1dc6a:
        # BP points into the table of six 68-byte masks at DS:2584.
        code += bytes.fromhex('89 e8 2d 84 25 b1 44 f6 f1')
    if entry==0x1d6b7:
        # CF set means DI points to one of five 14-byte panel records.
        code += bytes.fromhex('b0 ff 73 09 89 f8 2d 48 1b b1 0e f6 f1')
    code += bytes.fromhex('5f aa 42 81 fa 40 01') # restore DI, STOSB, DX++, compare 320
    code += pack('<Bb',0x72,pixel-len(code)-2)
    code += bytes.fromhex('43 81 fb c8 00')       # BX++, compare 200
    code += pack('<Bb',0x72,row-len(code)-2)
    code += b'\xc3'
    cpu.mem_write(0x1f000, bytes(code))
    cpu.ctl_remove_cache(0x1f000,0x1f100)
    cpu.mem_write(0x2fff0, pack('<H',0xf400))
    cpu.reg_write(SP,0xfff0)
    cpu.emu_start(0x1f000,0x1f400,count=50000000)
    if cpu.reg_read(IP)!=0xf400:
        raise ValueError(f'{entry:X} stopped at {cpu.reg_read(IP):X}')
    return cpu.mem_read(0x30000,64000)


def panels(cpu, trace):
    """Compare the CD room controls and draw them using its own VGA driver."""
    write, read = cpu.mem_write, cpu.mem_read
    for address in (0x40100,0x60000):
        length, = unpack('<H',trace.read(2))
        write(address, trace.read(length))
    write(0x401a1,b'\0')
    write(0x2dbb0,bytes(read(0x60000,2))+pack('<H',0x6000))
    write(0x2dbd6,pack('<3H',0x5000,0x5000,0x5000))
    write(0x1c137,b'\xc3')  # ICONES is already resident
    for i in range(48):
        write(0x238b5+4*i,pack('<HH',0x100+3*i,0x4000))

    def call(address):
        write(0x2fff0,pack('<H',0xf400))
        cpu.reg_write(SP,0xfff0)
        cpu.emu_start(address,0x1f400,count=3000000)
        if cpu.reg_read(IP)!=0xf400:
            raise ValueError(f'{address:X} did not return')

    # Reproduce the static right side of the HUD beneath the arrows.
    cpu.reg_write(AX,3)
    cpu.reg_write(DX,228)
    cpu.reg_write(BX,152)
    call(0x1c22f)
    background=bytes(read(0x50000,64000))
    count=0
    while room:=trace.read(1)[0]:
        kind,mode,location=unpack('<BBH',trace.read(4))
        label=f'room {room} type {kind} mode {mode}'
        write(0x20004,bytes([room,kind,mode]))
        write(0x2114e,pack('<H',location))
        write(0x21b8e,bytes(read(0x21c76,84)))
        write(0x50000,background)
        call(0x13020)
        controls=trace.read(84)
        expected=read(0x21b8e,84)
        if expected!=controls:
            i=next(i for i in range(84) if expected[i]!=controls[i])
            raise ValueError(f'{label} control {i//14} byte {i%14}: DOS {expected[i]} C {controls[i]}')
        for y in range(162,193):
            expected=read(0x50000+320*y+254,42)
            pixels=trace.read(42)
            if expected!=pixels:
                i=next(i for i in range(42) if expected[i]!=pixels[i])
                raise ValueError(f'{label} at {254+i},{y}: DOS {expected[i]} C {pixels[i]}')
        count+=1
    if count!=151:
        raise ValueError(f'Expected 150 room records and one desert fixture, got {count}')
    print(f'Matched {count} DOS direction panels and compass rectangles in conversation')

    for state in range(16):
        write(0x211c9,bytes([10 if state&1 else 1, (state>>2)&1, 255 if state&2 else 0]))
        write(0x2002b,bytes([state>>3]))
        write(0x50000,background)
        call(0x12ffb)
        if read(0x21b8e,84)!=trace.read(84):
            raise ValueError(f'flight controls {state}')
        for y in range(162,193):
            if read(0x50000+320*y+254,42)!=trace.read(42):
                raise ValueError(f'flight compass {state}, row {y}')
    for handler in (0x14ad0,0x14ad7):
        for bearing in range(256):
            write(0x211c7,bytes([bearing,0]))
            write(0x211cc,b'\x77\x77')
            cpu.reg_write(AX,1)
            call(handler)
            if read(0x211c7,2)+read(0x211cc,2)!=trace.read(4):
                raise ValueError(f'turn {handler:X} at {bearing}')
    print('Matched 16 DOS flight panels and 512 manual turns')

    # Restrict the original dispatch loop to the six compass records.
    write(0x246d9,b'\0')
    write(0x1d6bc,bytes.fromhex('bf 8e 1b b9 06 00 90 90'))
    cpu.ctl_remove_cache(0x1d6b7,0x1d6fd)
    cpu.reg_write(ES,0x3000)
    for source,label in ((0x21c76,'movement'),(0x21cca,'destination'),(0x21d72,'steering')):
        write(0x21b8e,bytes(read(source,84)))
        if source==0x21c76:
            write(0x21bdc,b'\x80')  # enable palace plan
        records=sweep(cpu,0x1d6b7)
        native=trace.read(64000)
        for i,record in enumerate(records):
            dos=255 if record==255 else 4 if record==5 else record-6
            if dos!=native[i]:
                raise ValueError(f'{label} at {i%320},{i//320}: DOS {dos} C {native[i]}')
    print('Matched 192,000 room, destination and steering panel click positions')


def check(probe):
    exe = EXE.read_bytes()
    if sha256(exe).hexdigest()!=DIGEST:
        raise ValueError('Expected DNCDPRG.EXE CD 3.7')
    trace = BytesIO(check_output([probe.resolve(),'--dos'],cwd=EXE.parents[1]))
    cpu = Uc(UC_ARCH_X86,UC_MODE_16)
    cpu.mem_map(0,0x100000)
    write = cpu.mem_write
    write(0x10000,exe[512:0xf6b0])
    write(0x20000,exe[0xf6b0:0x1336c])
    for register,value in ((CS,0x1000),(DS,0x2000),(SS,0x2000),(ES,0x3000)):
        cpu.reg_write(register,value)

    # 19215 checks the menu and flight flag. Return the slot at the
    # dispatch point, without starting a conversation or taking off.
    write(0x19228,bytes.fromhex('73 03 88 c8 c3 b0 ff c3'))
    # 1D50F has picked a row. Return CL before modifying the display.
    write(0x1d5dd,bytes.fromhex('88 c8 5d 5f 5e 5a 59 5b c3'))
    write(0x221da,pack('<H',0x21be))
    write(0x221be,pack('<H',0x1f0e))
    write(0x2dce5,b'\xff\x00\xff\x05')
    # 1D6B7 can restrict the active list to just the five commands.
    write(0x246d9,b'\x01')
    write(0x22582,pack('<H',0x2584))
    click = sweep(cpu,0x1d6b7)
    for case in ('aircraft','flight','early chiefs','prospectors','battle','conversation'):
        write(0x211c9,trace.read(1))
        write(0x21152,trace.read(2))
        write(0x2476b,trace.read(1))
        write(0x2472d,trace.read(4))
        write(0x247f8,trace.read(23*4))
        if case=='conversation':
            write(0x221be,pack('<H',0x1f7e))
            write(0x21bf8,b'\x80')
            write(0x247c4,pack('<H',1))
            write(0x2dce8,b'\x04')
            trace.read(5)  # conversation commands are already in the original table
            results=[]
        else:
            for row,cmd in enumerate(trace.read(5)):
                write(0x21f10+4*row,pack('<H',cmd))
            results=[('target',sweep(cpu,0x19215))]
        results.extend([('hover',sweep(cpu,0x1d50f)),('click',click)])
        for label,dos in results:
            native = trace.read(64000)
            if len(native)!=64000:
                raise ValueError(f'{case} {label} trace truncated')
            if dos!=native:
                i = next(i for i,v in enumerate(dos) if v!=native[i])
                raise ValueError(f'{case} {label} at {i%320},{i//320} DOS={dos[i]} C={native[i]}')
    panels(cpu,trace)
    write(0x228be,bytes(1))
    write(0x24723,bytes(1))
    for rect in (0x1482,0x2448,0x149c,0x149c):
        write(0x2dc58,pack('<H',rect))
        dos=sweep(cpu,0x1dc6a)
        native=trace.read(64000)
        if dos!=native:
            i=next(i for i,v in enumerate(dos) if v!=native[i])
            raise ValueError(f'cursor {rect:x} at {i%320},{i//320}: DOS {dos[i]} C {native[i]}')
    print('Matched 256,000 map, globe and navigation cursor shapes')
    if trace.read(1):
        raise ValueError('Extra room input trace data')
    print('Matched 320,000 room positions and 64,000 conversation hover positions')


if __name__=='__main__':
    check(Path(sys.argv[1] if len(sys.argv)>1 else 'build/Release/actors_test.exe'))
