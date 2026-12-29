"""Run the CD course rows 150A5 and 150C4 against play.c.

tools/flight_course_probe.c gives, per scenario, the World image DS:0000..1260
and DC00 before the call, the native call tags and the World image
after play_back_to_start (150A5, row 2200 of 1F0E) or
play_towards_nearest (150C4, row 2204). DNCDPRG runs the handler whole
from the same image: 1407E, 15344, 14944, 14965, 15124, 15133, 15119,
14AC4 and 150BE are its own code. Only 1CA1B (the film restart, which
check_flight_stream.py compares) and 12EB2 (prepare_location_panel)
return at once; each records a tag, and 1CA1B must get AX = [DC00].
The calls, in order, and the whole World image after must match."""
from hashlib import sha256
from io import BytesIO
from struct import pack, unpack
from pathlib import Path
from subprocess import run as spawn
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
from unicorn import x86_const as r
from check_save import DIGEST, EXE

CS, SEG = 0x10000, 0x1f4b
DS = SEG << 4
WORLD = 0x1261
END = 0xf4b0
STUBS = {0x1ca1b: b'R', 0x12eb2: b'I'}


def check(probe):
    exe = EXE.read_bytes()
    if sha256(exe).hexdigest() != DIGEST:
        raise ValueError('Expected DNCDPRG.EXE CD 3.7')
    image = exe[unpack('<H', exe[8:10])[0] * 16:]
    trace = BytesIO(spawn([str(Path(probe).resolve())], capture_output=True, check=True).stdout)
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    cpu.mem_write(CS, image)
    calls = []

    def hook(uc, address, size, data):
        tag = STUBS.get(address)
        if tag is None:
            return
        if tag == b'R':
            ax = uc.reg_read(r.UC_X86_REG_AX)
            dc00 = unpack('<H', uc.mem_read(DS + 0xdc00, 2))[0]
            if ax != dc00:
                raise ValueError(f'1CA1B got AX {ax:X}, DC00 {dc00:X}')
        calls.append(tag)
        sp = uc.reg_read(r.UC_X86_REG_SP)
        ip = unpack('<H', uc.mem_read(DS + sp, 2))[0]
        uc.reg_write(r.UC_X86_REG_SP, sp + 2)
        uc.reg_write(r.UC_X86_REG_IP, ip)

    cpu.hook_add(UC_HOOK_CODE, hook)
    total = trace.read(1)[0]
    counts = [0, 0]
    recorded = changed = 0
    for n in range(total):
        back = trace.read(1)[0]
        before = trace.read(WORLD)
        film = trace.read(2)
        native_calls = trace.read(trace.read(1)[0])
        after = trace.read(WORLD)
        cpu.mem_write(DS, bytes(0x10000))
        cpu.mem_write(DS, before)
        cpu.mem_write(DS + 0xdc00, film)
        calls.clear()
        for name, value in (('CS', CS // 16), ('DS', SEG),
                            ('ES', SEG), ('SS', SEG), ('SP', 0xfffa), ('DI', 0x100)):
            cpu.reg_write(getattr(r, 'UC_X86_REG_' + name), value)
        cpu.mem_write(DS + 0xfffa, pack('<H', END))
        entry = 0x150a5 if back else 0x150c4
        cpu.emu_start(entry, CS + END, count=200000)
        if cpu.reg_read(r.UC_X86_REG_IP) != END:
            raise RuntimeError(f'scenario {n}: DOS {entry:X} did not return')
        dos = bytes(cpu.mem_read(DS, WORLD))
        if b''.join(calls) != native_calls:
            raise ValueError(f'scenario {n} ({entry:X}): calls DOS {b"".join(calls)} native {native_calls}')
        if dos != after:
            at = [i for i in range(WORLD) if dos[i] != after[i]]
            raise ValueError(f'scenario {n} ({entry:X}): World differs at '
                             + ', '.join(f'{i:04X} DOS {dos[i]:02X} native {after[i]:02X}' for i in at[:8]))
        counts[back] += 1
        recorded += len(calls)
        changed += dos != before
    if changed < total * 9 // 10:
        raise ValueError(f'only {changed} of {total} scenarios changed the World image')
    if trace.read(1):
        raise ValueError('trailing probe output')
    print(f'Matched {counts[1]} Back to starting point (150A5) and {counts[0]} Towards nearest '
          f'place (150C4) course changes ({changed} changing it) over the whole World image and {recorded} recorded calls')


if __name__ == '__main__':
    check(sys.argv[1])
