"""Check synthetic gain controls against the three supplied CD audio drivers."""
from hashlib import sha256
from check_save import DIGEST, EXE
from io import BytesIO
from pathlib import Path
from struct import pack, unpack
from subprocess import check_output
import sys
from check_attack import resource

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
from unicorn.x86_const import (UC_X86_REG_AX as AX, UC_X86_REG_BX as BX,
    UC_X86_REG_CS as CS, UC_X86_REG_DS as DS, UC_X86_REG_SS as SS,
    UC_X86_REG_SP as SP, UC_X86_REG_IP as IP, UC_X86_REG_DX as DX,
    UC_X86_REG_DI as DI, UC_X86_REG_CX as CX)


class Driver:
    def __init__(self, data):
        self.cpu = Uc(UC_ARCH_X86, UC_MODE_16)
        self.cpu.mem_map(0,0x40000)
        for register, value in ((CS,0x1000),(DS,0x1000),(SS,0x2000)):
            self.cpu.reg_write(register,value)
        self.cpu.mem_write(0x10100,data)
        self.cpu.mem_write(0x2fff0,pack('<HH',0xf400,0x1000))

    def call(self, offset, ax=0, bx=0):
        cpu = self.cpu
        cpu.reg_write(SP,0xfff0)
        cpu.reg_write(AX,ax)
        cpu.reg_write(BX,bx)
        cpu.emu_start(0x10100+offset,0x1f400,count=1000)
        if cpu.reg_read(IP)!=0xf400:
            raise RuntimeError(f'Driver failed at offset {offset:x}')
        return cpu.reg_read(AX)&255


def check_panel(data):
    exe=EXE.read_bytes()
    if sha256(exe).hexdigest()!=DIGEST:
        raise ValueError('Expected DNCDPRG.EXE CD 3.7')
    cpu=Uc(UC_ARCH_X86,UC_MODE_16)
    cpu.mem_map(0,0x40000)
    cpu.mem_write(0x10000,exe[512:0xf6b0])
    cpu.mem_write(0x20000,exe[0xf6b0:0x1336c])
    for register, value in ((CS,0x1000),(DS,0x2000),(SS,0x2000)):
        cpu.reg_write(register,value)
    # Keep the DOS draw routines' handle and enabled fields, replacing
    # the display calls and the callbacks that write device registers.
    for addr in (0x1a4a0,0x1a4a6,0x1a4be,0x1a506,0x1a50d,0x1a51c,0x1a539):
        cpu.mem_write(addr,b'\x90'*3)
    for addr in (0x1a637,0x1a650,0x1d917):
        cpu.mem_write(addr,b'\xc3')
    cpu.mem_write(0x2fff0,pack('<H',0xf400))
    for group in range(60):
        start=data.read(48)
        offset=8*(group//10)
        for sample in range(480):
            args=unpack('<hhhh',data.read(8))
            cpu.mem_write(0x2288e,start+b'\0')
            for register,value in zip((DX,BX,DI,CX),args):
                cpu.reg_write(register,value&65535)
            cpu.reg_write(SP,0xfff0)
            cpu.emu_start(0x1a5df,0x1f400,count=300)
            if cpu.reg_read(IP)!=0xf400:
                raise RuntimeError('Mixer drag failed to return')
            buf=cpu.mem_read(0x2288e,49)
            expected=bytes([buf[48],buf[offset],buf[offset+4]])
            got=data.read(3)
            if expected!=got:
                raise ValueError(f'Group {group} sample {sample} {args}: DOS {expected.hex()} C {got.hex()}')
    print('28,800 mixer drags matched control type, level and handle row')


def check_selectors(data):
    """Compare the mixer artwork and the original language/caption actions."""
    exe = EXE.read_bytes()
    if sha256(exe).hexdigest() != DIGEST:
        raise ValueError('Expected DNCDPRG.EXE CD 3.7')
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    write, read = cpu.mem_write, cpu.mem_read
    write(0x10000, exe[512:0xf6b0])
    write(0x20000, exe[0xf6b0:0x1336c])
    for register, value in ((CS,0x1000), (DS,0x2000), (SS,0x2000)):
        cpu.reg_write(register, value)
    write(0x40100, resource(data))
    write(0x401a1, bytes(1))
    for i in range(48):
        write(0x238b5+4*i, pack('<HH',0x100+3*i,0x4000))
    sheet = resource(data)
    write(0x60000, sheet)
    write(0x2dbb0, sheet[:2] + pack('<H',0x6000))
    write(0x2dbd8, pack('<H',0x5000))
    write(0x2dbc8, b'\x0d\x0d')  # two devices with gain and pan
    write(0x1ae32, pack('<H',0x2000))  # relocate test_voice_device
    write(0x1c13e, b'\xc3')  # MIXR is already resident
    write(0x1cfe4, b'\xc3')  # font reload is checked by check_caption.py
    write(0x22943, bytes([read(0x22943,1)[0] & 0xef]))
    write(0x2dc2b, b'\x01')  # active voice
    write(0x2fff0, pack('<H',0xf400))

    def run(entry, stop):
        cpu.reg_write(SP, 0xfff0)
        cpu.emu_start(entry, stop, count=3000000)
        if cpu.reg_read(IP) != stop - 0x10000:
            raise RuntimeError(f'Mixer selector failed at {entry:X}')

    for language in range(7):
        for mode in range(3):
            write(0x2ceeb, bytes([language]))
            write(0x228e7, bytes([mode]))
            write(0x50000, bytes([37])*64000)
            run(0x1a3f9, 0x1a423)
            expected = read(0x50000,64000)
            actual = data.read(64000)
            if len(actual)!=64000:
                raise ValueError('Truncated mixer page')
            if expected!=actual:
                i = next(i for i,p in enumerate(actual) if p!=expected[i])
                raise ValueError(f'Mixer {language} mode {mode} at {i%320},{i//320}: '
                                 f'DOS {expected[i]}, C {actual[i]}')
    # Device sets with and without gain or pan. The port clears the
    # handles of a missing device; DOS never enabled them, so both sides
    # start from the C controls with every handle cleared.
    for _ in range(16):
        speech, music = data.read(2)
        write(0x2dbc8, bytes([speech, music]))
        write(0x2288e, data.read(48))
        write(0x2ceeb, b'\0')
        write(0x228e7, b'\0')
        write(0x50000, bytes([37])*64000)
        run(0x1a3f9, 0x1a423)
        expected = read(0x50000,64000) + read(0x2288e,48)
        actual = data.read(64000+48)
        if expected != actual:
            i = next(i for i,p in enumerate(actual) if p!=expected[i])
            raise ValueError(f'Mixer devices {speech:02x}/{music:02x} byte {i}: '
                             f'DOS {expected[i]}, C {actual[i]}')
    write(0x2dbc8, b'\x0d\x0d')
    # Only the changed settings matter here. A selection requests a full
    # redraw via 1A3F9. Clicking the same language or a blank row returns.
    write(0x1a3f9, b'\xc3')
    cpu.ctl_flush_tb()
    for language in range(7):
        for mode in range(3):
            for row in range(13):
                write(0x2ceeb, bytes([language]))
                write(0x228e7, bytes([mode]))
                write(0x228be, b'\x02')
                cpu.reg_write(DX, 182)
                cpu.reg_write(BX, 41+7*row)
                run(0x1a576, 0x1f400)
                expected = bytes(read(0x20000+i,1)[0] for i in
                                 (0xceeb,0x28e7,0x28be,0x288e,0x28a6,0x2943))
                actual = data.read(6)
                if expected!=actual or read(0x2dc2b,1)!=b'\x01':
                    raise ValueError(f'Mixer {language} mode {mode} row {row}: '
                                     f'DOS {expected.hex()}, C {actual.hex()}')
    print('Matched 37 mixer pages and 273 language and caption selections')


def check(probe):
    data = BytesIO(check_output([Path(probe).resolve(),'--trace'],
                                cwd=Path(__file__).resolve().parents[1]))
    voice, fm, midi = [Driver(data.read(unpack('<I',data.read(4))[0])) for _ in range(3)]
    for pan in range(241):
        for level in range(256):
            arg = level | (pan<<8)
            expected = voice.call(0x6a,arg)
            if expected!=fm.call(0x20b,arg) or data.read(1)!=bytes([expected]):
                raise ValueError(f'Packed gain mismatch at level {level} pan {pan}')
    print('61,696 gain/pan pairs matched both DNSBP and DNADP')
    # Start with the normal default gain. Timer updates are run with
    # no sequence due. Stub the MIDI device write only.
    midi.cpu.mem_write(0x105a6,b'\xc3')
    for duration in (0,95,96,100,191,192,300,383,384,400,767,768):
        fm.cpu.mem_write(0x1019a,b'\x80')
        fm.cpu.mem_write(0x1019c,b'\xee')
        midi.cpu.mem_write(0x10139,b'\x80')
        midi.cpu.mem_write(0x1013d,b'\xe6')
        fm.call(0x25b,duration,180 | (140<<8))
        midi.call(0xee,duration,180)
        for tick in range(320):
            for driver, entry in ((fm,0x373),(midi,0x20f)):
                driver.cpu.mem_write(0x1011e,b'\x40')
                driver.call(entry)
            expected = fm.cpu.mem_read(0x1019c,1) + midi.cpu.mem_read(0x1013d,1)
            if data.read(2)!=expected:
                raise ValueError(f'Gain mismatch at duration {duration} tick {tick+1}')
    check_panel(data)
    check_selectors(data)
    if data.read(1):
        raise ValueError('Unexpected trailing trace')
    print('3,840 gain ticks matched each of DNADP and DNMID')


if __name__=='__main__':
    check(sys.argv[1] if len(sys.argv)>1 else 'build/Release/mixer_test.exe')
