"""Compare the DOS palace mirror with mirror_test --trace (requires Unicorn 2)."""
from hashlib import sha256
from pathlib import Path
from struct import pack, unpack
from subprocess import Popen, PIPE
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
from unicorn.x86_const import (UC_X86_REG_AX as AX, UC_X86_REG_CS as CS,
    UC_X86_REG_DS as DS, UC_X86_REG_SS as SS, UC_X86_REG_SP as SP,
    UC_X86_REG_IP as IP)
from check_save import DIGEST, EXE

CODE, TABLES, VGA, SCREEN = 0x10000, 0x1f4b0, 0x40000, 0x50000
SCENE = 320 * 137  # The HUD overlaps the remaining rows.


def check(stream, scene=False):
    rows = 320*152 if scene else SCENE
    exe = EXE.read_bytes()
    if sha256(exe).hexdigest() != DIGEST:
        raise ValueError("Expected DNCDPRG.EXE CD 3.7")
    driver, *sheets = [stream.read(unpack('<I', stream.read(4))[0]) for _ in range(5)]
    seed = 42
    cases = 0
    for companion in ((1,) if scene else (0,1)):
        for pose in range(18):
            cpu = Uc(UC_ARCH_X86, UC_MODE_16)
            cpu.mem_map(0, 0x100000)
            write, read, reg = cpu.mem_write, cpu.mem_read, cpu.reg_write
            write(CODE, exe[0x200:])
            # DNVGA modifies instructions relative to its COM origin.
            write(VGA + 0x100, driver)
            write(VGA + 0x1a1, bytes(1))
            write(VGA + 0x5bf, bytes(768))
            for i in range(48):
                write(TABLES + 0x38b5 + i*4, pack('<HH',0x100 + 3*i, VGA//16))
            # Preload the three reflection sheets and the room palette.
            for i, slot in enumerate((59,47,9,90)):
                segment = 0x6000 + i*0x1000
                write(segment*16, sheets[i])
                write(TABLES + 0xd844 + slot*4, sheets[i][:2]+pack('<H',segment))
            write(TABLES + 0xdbd6, pack('<5H',0x5000,0x5000,0x5000,0x5000,0xa000))
            write(TABLES + 0xd824, pack('<H',seed))
            write(TABLES + 0x10, pack('<H',companion*128))
            write(TABLES + 2, pack('<H',pose//2*64))
            write(TABLES + 0xf4, bytes([(pose&1)*16]))
            write(TABLES + 0x22a6, b'\xff\xff')
            # No active voice, flight, subtitles or physical presentation.
            # Deliver timer callbacks directly. Keep all dirty rectangle
            # calculations, background copies and original VGA blitters.
            for addr in (0x14aca,0x1da25,0x1c0f4,0x1c4dd,0x1908c,0x1db74,0x1db67,0x1c4f0):
                write(addr, b'\xc3')
            write(0x1abcc, b'\x31\xc0\xc3')
            reg(CS, CODE//16)
            reg(DS, TABLES//16)
            reg(SS, TABLES//16)

            def run(start, stop=0x1f400):
                reg(SP, 0xfffc)
                write(TABLES + 0xfffc, pack('<H', 0xf400))
                cpu.emu_start(start,stop,count=5000000)
                if cpu.reg_read(IP) != stop-CODE or cpu.reg_read(CS) != CODE//16:
                    raise ValueError(f'DOS routine {start:x} failed to finish')

            if scene:
                write(TABLES+0x2a, bytes([200]))
                write(SCREEN, bytes([37])*64000)
                run(0x10f13)
            else:
                reg(AX, 90)
                run(0x1c13e)
                run(0x10ed0, 0x10eee)
            for tick in range(97):
                if tick:
                    run(0x199be)
                seed, = unpack('<H', read(TABLES + 0xd824, 2))
                dos = (pack('<H',seed) + read(SCREEN,rows) + read(VGA+0x5bf,768))
                native = stream.read(len(dos))
                if len(native)!=len(dos):
                    raise ValueError('Truncated mirror stream')
                if native!=dos:
                    pos = next(i for i,(a,b) in enumerate(zip(dos,native)) if a!=b)
                    where = (f'RNG {pos}' if pos<2 else
                             f'pixel {(pos-2)%320},{(pos-2)//320}' if pos<2+rows else
                             f'DAC byte {pos-2-rows}')
                    raise ValueError(f'pair {companion} pose {pose} tick {tick} {where}'
                                     f' DOS {dos[pos]} native {native[pos]}')
                cases += 1
    if stream.read(1):
        raise ValueError('Extra mirror data')
    name = 'scene pair' if scene else 'mirror'
    print(f'{cases} {name} frames matched: upper {rows//320} rows, VGA palette and masked RNG')


if __name__ == '__main__':
    exe = Path(sys.argv[1] if len(sys.argv)>1 else 'build/Release/mirror_test.exe')
    for option in ('--trace', '--pair'):
        with Popen([exe.resolve(),option], cwd=EXE.parents[1], stdout=PIPE) as probe:
            check(probe.stdout, option=='--pair')
        if probe.returncode:
            raise SystemExit(probe.returncode)
