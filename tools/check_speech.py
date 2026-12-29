"""Compare the supplied DOS dialogue callbacks with the native portrait renderer."""
from hashlib import sha256
from pathlib import Path
from struct import pack, unpack
from subprocess import PIPE, Popen
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
from unicorn.x86_const import (UC_X86_REG_CS as CS, UC_X86_REG_DS as DS,
    UC_X86_REG_SS as SS, UC_X86_REG_SP as SP, UC_X86_REG_IP as IP)
from check_save import DIGEST, EXE


CODE, TABLES, VGA, SCREEN = 0x10000, 0x1f4b0, 0x40000, 0x50000
PIXELS = 320*152


def check(stream):
    exe = EXE.read_bytes()
    if sha256(exe).hexdigest()!=DIGEST:
        raise ValueError("Expected DNCDPRG.EXE CD 3.7")
    files = [stream.read(unpack('<I',stream.read(4))[0]) for _ in range(11)]
    driver, sheets, calibration, clips = files[0], files[1:6], files[6], files[7:]
    samples = int.from_bytes(calibration[27:30],'little') - 2
    if calibration[26]!=1 or calibration[30:32]!=b'\xd3\0' or samples!=28224:
        raise ValueError("Unexpected FREQ.HSQ calibration")
    elapsed = samples * 200 // 22050
    frames = 0
    aligned = 0
    offsets = set()
    for case in range(66):
        troop = case-5 if case>=6 else 0
        if troop==48:  # FRM1 wraps two appearances sooner than FRM2/3
            continue
        steps = 120
        if case==56:
            troop, steps = 4, 160
        elif case>=57:
            troop, steps = 0, 280 if case==57 else 2*(case-58)
        actor = 7 if case>=57 else 14 if troop else 13
        appearance = 14 + troop%3 if troop else 13
        if actor==7:
            appearance, sheet, clip = 7, sheets[4], clips[3]
        else:
            sheet = sheets[appearance-13]
            clip = clips[int(bool(troop))]
        cpu = Uc(UC_ARCH_X86, UC_MODE_16)
        cpu.mem_map(0,0x100000)
        write,read,reg = cpu.mem_write,cpu.mem_read,cpu.reg_write
        write(CODE,exe[0x200:])
        write(VGA+0x100,driver)
        write(VGA+0x1a1,bytes(1))
        for i in range(48):
            write(TABLES+0x38b5+i*4,pack('<HH',0x100+i*3,VGA//16))
        write(0x60000,sheet)
        write(TABLES+0xd844+4*(appearance+2),sheet[:2]+pack('<H',0x6000))
        write(TABLES+0xdbd6,pack('<5H',0x5000,0x5000,0x5000,0x5000,0xa000))
        write(TABLES+0xd824,pack('<H',42))
        write(TABLES+0x114e,pack('<H',0x100))
        write(TABLES+0x100,bytes([2*case+1]))
        write(TABLES+0x4756,pack('<H',0x8aa))
        write(TABLES+0x8aa,bytes([troop]))
        write(TABLES+0x22a6,b'\xff\xff')
        write(TABLES+0x47c4,pack('<H',actor))
        write(TABLES+0x46eb,b'\0')
        # Disable flight, timer registration, subtitles and display copies.
        # Both DOS screen targets alias the same page, including mouth blits.
        for addr in (0x14aca,0x1da25,0x1c0f4,0x1c4dd,0x1908c,0x1db74,0x1db67,0x1c4f0,
                     0x1a9b9,0x1c0ad):
            write(addr,b'\xc3')
        # Keep 1A789 and the stop and restart code. Suppress timer changes,
        # the Talk command, musical fades, filename formatting and DMA.
        for addr in (0x1da5f,0x1d61d,0x1d617,0x1aded,0x1ade0,0x1a8bc):
            write(addr,b'\xc3')
        write(0x1a770,b'\x90'*4)
        if case==56:
            # Supply PO2D1O at the DOS stream open boundary. The callbacks
            # decide when to switch to this second clip and read its cues.
            write(TABLES+0xdc30,pack('<H',0x2d1))
            write(0x71000,clips[2])
            write(0x1a83f,b'\xc7\x06\x13\x38\x00\x71\xc7\x06\x26\xdc\x20\x00\xf9\xc3')
        reg(CS,CODE//16)
        reg(DS,TABLES//16)
        reg(SS,TABLES//16)

        def run(addr,end=0x1f400):
            reg(SP,0xfffc)
            write(TABLES+0xfffc,pack('<H',0xf400))
            cpu.emu_start(addr,end,count=2000000)
            if cpu.reg_read(IP)!=end-CODE or cpu.reg_read(CS)!=CODE//16:
                raise ValueError(f'DOS {addr:x} failed to return, IP={cpu.reg_read(IP):x}')

        run(0x1978e)
        run(0x19f1c)
        # 1A87E stores DX:AX = elapsed ticks * 2048 in the two clock words.
        write(TABLES+0x2882,pack('<HH',elapsed>>5,(elapsed<<11)&65535))
        write(0x70000,clip)
        write(TABLES+0x3813,pack('<H',0x7000))
        write(TABLES+0xdc26,pack('<HHBB',32,0x27fa+8*appearance,255,1))
        write(TABLES+0xce7a,bytes(2))
        run(0x1a774)
        for step in range(steps+1):
            if step:
                write(TABLES+0xce7a,pack('<H',8*step))
                if not step%2:
                    run(0x199be)
                run(0x1a7c2)
            if case==56 and read(TABLES+0x3813,2)!=pack('<H',0x7100 if step>=70 else 0x7000):
                raise ValueError(f'Unexpected voice chain at step {step}')
            dos = read(TABLES+0xd824,2)+read(SCREEN,PIXELS)
            native = stream.read(len(dos))
            if len(native)!=len(dos):
                raise ValueError('Truncated speech trace')
            if native!=dos:
                pos = next(i for i,(a,b) in enumerate(zip(dos,native)) if a!=b)
                where = 'seed' if pos<2 else f'pixel {(pos-2)%320},{(pos-2)//320}'
                raise ValueError(f'case {case} step {step} {where} DOS {dos[pos]} native {native[pos]}')
            frames += 1
        offsets.add(read(TABLES+0x47ce,1)[0]&7)
        run(0x19985)
        dos = read(TABLES+0xd824,2)+read(SCREEN,PIXELS)
        if stream.read(len(dos))!=dos or read(TABLES+0x47ce,1)[0]&7:
            raise ValueError(f'case {case} failed portrait alignment')
        aligned += 1
    if len(offsets)!=8:
        raise ValueError('Incomplete portrait alignment coverage')
    if stream.read(1):
        raise ValueError('Unexpected extra speech trace data')
    print(f'{frames} speech frames matched, 320x152 pixels and masked RNG')
    print(f'{aligned} DOS portrait alignments matched across all eight offsets')


if __name__=='__main__':
    exe = Path(sys.argv[1] if len(sys.argv)>1 else 'build/Release/text_test.exe')
    with Popen([exe.resolve(),'--speech-trace'],cwd=EXE.parents[1],stdout=PIPE) as probe:
        check(probe.stdout)
    if probe.returncode:
        raise SystemExit(probe.returncode)
