"""Compare settlement navigation with the original CD movement dispatcher."""
from collections import Counter
from hashlib import sha256
from io import BytesIO
from pathlib import Path
from struct import pack, unpack
from subprocess import check_output
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
from unicorn.x86_const import (UC_X86_REG_CS as CS, UC_X86_REG_DS as DS,
    UC_X86_REG_ES as ES, UC_X86_REG_SS as SS, UC_X86_REG_SP as SP,
    UC_X86_REG_IP as IP, UC_X86_REG_DX as DX, UC_X86_REG_SI as SI,
    UC_X86_REG_BP as BP)
from check_save import DIGEST, EXE


def compare(trace):
    exe = EXE.read_bytes()
    if sha256(exe).hexdigest() != DIGEST:
        raise ValueError("Expected the CD 3.7 executable")
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    read, write = cpu.mem_read, cpu.mem_write
    write(0x10000, exe[0x200:0xf6b0])
    write(0x20000, exe[0xf6b0:0x1336c])
    write(0x60000, trace.read(unpack('<I', trace.read(4))[0]))
    write(0x2dcfe, pack('<HH', 0x62fc, 0x6000))
    write(0x24948, trace.read(99*8))
    cpu.reg_write(CS, 0x1000)
    cpu.reg_write(DS, 0x2000)
    cpu.reg_write(SS, 0x2000)
    # No save files, voice, portraits or story responses in these cases.
    for address in (0x1b389, 0x1abd5, 0x198b2, 0x13520, 0x198e6, 0x1d735):
        write(address, b'\xc3')
    # Retain the contact reset and room roster, skipping the VGA redraw.
    write(0x12dbf, b'\xe9'+pack('<h', 0x12e05-0x12dc2))
    write(0x12e0d, b'\xe9'+pack('<h', 0x13090-0x12e10))
    write(0x11704, bytes.fromhex('a3 7a 47 c3'))  # record scene, omit playback

    def run(address):
        cpu.reg_write(ES, 0x2000)
        cpu.reg_write(SP, 0xfff0)
        write(0x2fff0, pack('<H', 0xf400))
        cpu.emu_start(address, 0x1f400, count=100000)
        if cpu.reg_read(IP) != 0xf400:
            raise ValueError(f'{case} stopped at {cpu.reg_read(IP):04x}')

    counts = Counter()
    sites, types = set(), set()
    while header := trace.read(2):
        direction, dest = unpack('<Bb', header)
        before = trace.read(0x1261)
        room, kind, _, site = before[4:8]
        sites.add(site)
        types.add(kind)
        case = f'site {site} type {kind} room {room} direction {direction} -> {dest}'
        write(0x20000, before)
        write(0x246d6, trace.read(0x188))
        write(0x21f10, bytes(2))
        after = trace.read(0x1261)
        session = trace.read(0x188)
        commands = trace.read(trace.read(1)[0])
        cpu.reg_write(DX, room + 256*kind)
        run(0x13efe)
        link, = unpack('<b', read(0x20001+cpu.reg_read(SI)+direction, 1))
        run(0x13020)
        enabled = read(0x21ba4+14*direction, 1)[0] == 128
        if dest != (link if enabled else 0):
            raise ValueError(f'{case}: DOS link {link}, enabled {enabled}')
        if enabled:
            cpu.reg_write(BP, direction+1)
            run(0x13f32)
        if session[0x46eb-0x46d6] & 128 or after[0x2a] == 200:
            # These two paths bypass the normal entry reaction and retain event 5.
            if after[0x23] != read(0x20023, 1)[0]:
                raise ValueError(f'{case}: wrong pending event')
            counts['throne' if after[0x2a] == 200 else 'hidden'] += 1
        else:
            counts['blocked' if not enabled else 'walk' if link < 0 else 'room'] += 1
            if enabled:
                # 13090 appends command/callback pairs and a zero terminator.
                roster = read(0x21f10, 4*len(commands)+2)
                if roster[::4] != commands+b'\0':
                    raise ValueError(f'{case}: actor menu {commands!r} DOS {roster[::4]!r}')
        flags = 0x10a+28*(site-1)
        for start, size in [(4,10), (0x10,6), (0x25,2), (0x2a,1), (0xe7,1),
                            (0xed,3), (flags,1), (0xfd8,256), (0x114e,4),
                            (0x4735,1), (0x4756,22), (0x477a,2), (0x47a5,1), (0x47a9,1),
                            (0x23,1), (0x47a7,1)]:  # 136D3 event and reaction
            offset = start if start < 0x1261 else start - 0x46d6
            expected = (after if start < 0x1261 else session)[offset:offset+size]
            actual = read(0x20000+start, size)
            if actual != expected:
                raise ValueError(f'{case} at {start:04x}: native {expected.hex()} DOS {actual.hex()}')
    if sites != set(range(1, 71)) or types != set(range(49)):
        raise ValueError('Incomplete settlement or room graph coverage')
    if counts != Counter(blocked=823, room=657, walk=566, hidden=332, throne=2):
        raise ValueError(f'Missing cases: {counts}')
    print("Matched CD settlement movement", dict(counts))


def check_cast(trace):
    exe = EXE.read_bytes()
    if sha256(exe).hexdigest()!=DIGEST:
        raise ValueError("Expected the CD 3.7 executable")
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0,0x100000)
    cpu.mem_write(0x10000,exe[512:0xf6b0])
    for r in (DS,ES,SS):
        cpu.reg_write(r,0x2000)
    cpu.reg_write(CS,0x1000)
    for slots in range(1,24):
        for i in range(256):
            cpu.mem_write(0x20012,trace.read(2))
            cpu.mem_write(0x20010,trace.read(2))
            cpu.mem_write(0x200c5,trace.read(1))
            cpu.mem_write(0x2476a,trace.read(1))
            cpu.mem_write(0x247f6,pack("<H",0x7000))
            cpu.mem_write(0x26000,bytes([slots]))
            cpu.mem_write(0x2fff0,pack("<H",0xf400))
            cpu.reg_write(SP,0xfff0)
            cpu.reg_write(SI,0x6000)
            cpu.emu_start(0x13d83,0x1f400,count=10000)
            cast = trace.read(slots)
            dos = cpu.mem_read(0x27000,slots)
            if cpu.reg_read(IP)!=0xf400 or cast!=dos:
                raise ValueError(f"Slots {slots}, case {i}, C {cast.hex()} DOS {dos.hex()}")
    if trace.read(1):
        raise ValueError("Unexpected cast data")
    print("Matched 5,888 DOS room cast layouts")


if __name__ == '__main__':
    compare(BytesIO(check_output([Path(sys.argv[1]).resolve(), '--movement'], cwd=EXE.parent.parent)))

    location = Path(sys.argv[2]) if len(sys.argv)>2 else Path(sys.argv[1]).with_name('location_test.exe')
    check_cast(BytesIO(check_output([location.resolve(), '--cast'], cwd=EXE.parents[1])))
