"""Compare chief inset selection, crop and speech callbacks with the DOS game."""
from hashlib import sha256
from check_caption import select_font
from check_attack import resource, DS as BASE, CS as CODE, SCREEN, VGA
from pathlib import Path
from struct import pack, unpack
from subprocess import PIPE, Popen
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
from unicorn.x86_const import (UC_X86_REG_CS as CS, UC_X86_REG_DS as DS,
                               UC_X86_REG_SS as SS, UC_X86_REG_SP as SP,
                               UC_X86_REG_IP as IP, UC_X86_REG_SI as SI)
from check_save import DIGEST, EXE


def check(stream):
    exe = EXE.read_bytes()
    if sha256(exe).hexdigest() != DIGEST:
        raise ValueError("Expected DNCDPRG.EXE CD 3.7")
    driver, *sheets = [stream.read(unpack('<H', stream.read(2))[0]) for _ in range(5)]
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    write, read, reg = cpu.mem_write, cpu.mem_read, cpu.reg_write
    data = 0x1f4b0
    write(0x10000, exe[512:])
    write(0x40100, driver)
    write(0x401a1, bytes(1))
    for i in range(48):
        write(data+0x38b5+4*i, pack('<HH', 0x100+3*i, 0x4000))
    for i, actor in enumerate((12, 14, 15, 16)):
        write((6+i)*65536, sheets[i])
        write(data+0xd844+4*(actor+2), sheets[i][:2]+pack('<H', (6+i)*4096))
    # Start after the frame is filled and stop before the display copy.
    write(data+0xdbd6, pack('<5H', 0x5000, 0x5000, 0x5000, 0x5000, 0xa000))
    write(data+0x18f3, pack('<4H', 9, 83, 70, 144))
    write(0x1c0f4, b'\xc3')
    reg(CS, 0x1000)
    reg(SS, data//16)
    # Both DOS pages point at the same buffer. Suppress the screen
    # presentation and clipping state wrappers as in check_speech.py.
    for addr in (0x1c4dd, 0x1db74, 0x1db67, 0x1c4f0, 0x1c0ad):
        write(addr, b'\xc3')

    def inset():
        return b''.join(read(0x50000+320*y+10, 59) for y in range(84, 143))

    def run(addr):
        reg(SP, 0xfffc)
        write(data+0xfffc, pack('<H', 0xf400))
        cpu.emu_start(addr, 0x1f400, count=500000)
        if cpu.reg_read(IP) != 0xf400 or cpu.reg_read(CS) != 0x1000:
            raise ValueError(f'DOS callback {addr:x} failed to return')

    # PO001I has more than 65 cues. Stop while speech is active so
    # no playback device or end-of-speech handler is required.
    cues = stream.read(65)
    if len(cues) != 65 or set(cues) != {0, 1, 2, 3}:
        raise ValueError('Unexpected PO001I cue stream')
    write(0xb0020, cues)
    write(data+0x46eb, b'\x80')
    captives = samples = 0
    for case in range(67*6):
        troop, site = stream.read(27), stream.read(28)
        if len(site) != 28 or troop[0] != case//6+1:
            raise ValueError('Truncated or invalid chief fixture')
        offset = 0x8aa + (troop[0]-1)*27
        write(data+offset, troop)
        write(data+0x100, site)
        write(data+0x46ef, pack('<H', offset))
        write(data+0x22a6, b'\xff\xff')
        write(data+0x2784, b'\xff\xff')
        write(data+0xdbb4, b'\xff')
        write(0x405bf, bytes(768))
        write(0x50000, bytes([228])*64000)
        reg(DS, data//16)
        reg(SP, 0xfffc)
        cpu.emu_start(0x17a6a, 0x17b05, count=500000)
        if cpu.reg_read(IP) != 0x7b05 or cpu.reg_read(CS) != 0x1000:
            raise ValueError('Report did not complete')
        face = read(data+0x22a6, 1)
        captives += face[0] == 12
        pixels = inset()
        dac = read(0x405bf, 768)
        for name, expected in (('face', face), ('pixel', pixels), ('component', dac)):
            actual = stream.read(len(expected))
            if len(actual) != len(expected):
                raise ValueError('Truncated chief trace')
            if expected != actual:
                i = next(i for i, c in enumerate(actual) if c != expected[i])
                raise ValueError(f'Troop {troop[0]} case {case%6} {name} {i}: '
                                 f'DOS {expected[i]} native {actual[i]}')
        if (case//6 < 5 and case%6 == 0) or case == 2:
            # 17AD9 has no body timer. A requested voice still chooses
            # an initial blink at 19F1C before scheduling 1A7C2 alone.
            reg(DS, data//16)
            write(data+0xd824, pack('<H', 42))
            # 17C2D runs 19719 next_telepathic_report first, whose 1972F
            # sets 47C4h to 0Fh: the voice belongs to the chief in 4758h
            # even after a captive's face. Take the mouth row from the
            # sheet 19F1C reloads for it.
            write(data+0x47c4, pack('<H', 15))
            run(0x19f1c)
            face = read(data+0x22a6, 1)
            write(data+0x2882, pack('<HH', 8, 0))  # 256 ticks per 32 cues
            write(data+0x3813, pack('<H', 0xb000))
            write(data+0xdc26, pack('<HHBB', 32, 0x27fa+8*face[0], 255, 1))
            write(data+0xce7a, bytes(2))
            run(0x1a774)
            for step in range(len(cues)):
                if step:
                    write(data+0xce7a, pack('<H', 8*step))
                    run(0x1a7c2)
                expected = read(data+0xd824, 2) + inset()
                actual = stream.read(len(expected))
                if len(actual) != len(expected):
                    raise ValueError('Truncated voiced report trace')
                if expected != actual:
                    i = next(i for i, c in enumerate(actual) if c != expected[i])
                    where = 'seed' if i < 2 else f'pixel {(i-2)%59},{(i-2)//59}'
                    raise ValueError(f'Case {case} step {step} {where} '
                                     f'DOS {expected[i]} native {actual[i]}')
                samples += 1
    if captives != 67*3 or samples != 390 or stream.read(1):
        raise ValueError('Unexpected chief count')
    print(f'Matched {samples} voiced DOS chief insets and random states')
    print(f'Matched {case+1} DOS chief insets and palettes including {captives} captive reports')


def summaries(stream):
    """Run the right-click summary handler, skipping the animated outline."""
    driver, art = resource(stream), resource(stream)
    fonts = {name: resource(stream) for name in (b"DNCHAR.BIN", b"DNCHAR2.BIN")}
    reciprocal = stream.read(198)
    left, top = stream.read(2)
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    write = cpu.mem_write
    write(CODE, EXE.read_bytes()[512:])
    write(VGA+0x100, driver)
    write(VGA+0x1a1, bytes(1))
    for i in range(48):
        write(BASE+0x38b5+4*i, pack('<HH', 0x100+3*i, VGA//16))
    write(0x70000, art)
    write(BASE+0xd844+4*37, art[:2]+pack('<H', 0x7000))
    write(BASE+0xdbd6, pack('<5H', *([SCREEN//16]*5)))
    write(BASE+0xd834, pack('<4H', 0, 0, 320, 200))
    write(BASE+0x2514, pack('<2H', 0xcfec, 0xd46c))
    write(BASE+0x47ac, pack('<2H', 0, 0x6000))
    write(BASE+0x46eb, bytes([128]))
    write(BASE+0x4880, reciprocal)
    write(BASE+0x3cbe, pack('<7HB', 1,left,top,left+12,top+12,0,0x8aa,0))
    write(0x15f65, bytes([0xc3]))
    write(BASE+0xfffc, pack('<H', 0xf400))
    cpu.reg_write(CS, CODE//16)
    cpu.reg_write(SS, BASE//16)
    cpu.reg_write(DS, BASE//16)
    for lang in range(1,8):
        select_font(cpu, fonts, lang)
        write(0x60000, resource(stream))
        for case in range(12):
            write(BASE, stream.read(0x1261))
            actual = stream.read(64000)
            if len(actual)!=64000:
                raise ValueError("Short summary trace")
            write(SCREEN, bytes([37])*64000)
            write(BASE+0x46fa, bytes(2))
            cpu.reg_write(SI, 0x8aa)
            cpu.reg_write(SP, 0xfffc)
            cpu.emu_start(0x178bc, 0x1f400, count=500000)
            if cpu.reg_read(IP)!=0xf400:
                raise RuntimeError(f"Summary did not finish {cpu.reg_read(IP):04x}")
            dos=cpu.mem_read(SCREEN,64000)
            if actual!=dos:
                i=next(i for i,v in enumerate(dos) if v!=actual[i])
                raise ValueError(f"Language {lang} summary {case} at {i%320},{i//320} "
                                 f"DOS {dos[i]} native {actual[i]}")
    if stream.read(1):
        raise ValueError("Unexpected summary trace")
    print("Matched 84 right-click troop summaries across seven languages")


if __name__ == '__main__':
    probe = Path(sys.argv[1] if len(sys.argv)>1 else 'build/Release/map_test.exe')
    with Popen([probe.resolve(), '--reports'], cwd=EXE.parents[1], stdout=PIPE) as process:
        check(process.stdout)
    if process.returncode:
        raise SystemExit(process.returncode)

    with Popen([probe.resolve(), '--summaries'], cwd=EXE.parents[1], stdout=PIPE) as process:
        summaries(process.stdout)
    if process.returncode:
        raise SystemExit(process.returncode)
