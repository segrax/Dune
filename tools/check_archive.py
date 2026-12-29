"""Compare the DUNE.DAT index and key lookups with CD 1E675..1F3D3.

open_archive runs from 1E675 to the jump to advance_arena at 1E73E with
INT 21h served from data/DUNE.DAT, so the DNMAJ1..9 patches are missing.
Every table name, directory name and some prefixes, lowercase, missing
and voice names then go through resource_key 1F314 and
find_archive_entry 1F3A7. Finally the ten music names at DS:3349 are
renamed to M32 and back to HSQ, each followed by refresh_archive_entries
1E826.
"""
from hashlib import sha256
from io import BytesIO
from pathlib import Path
from struct import pack, unpack, unpack_from
from subprocess import run as spawn
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_INTR
from unicorn.x86_const import (UC_X86_REG_AX as AX, UC_X86_REG_BX as BX,
    UC_X86_REG_CX as CX, UC_X86_REG_DX as DX, UC_X86_REG_SI as SI,
    UC_X86_REG_DI as DI, UC_X86_REG_CS as CS, UC_X86_REG_DS as DS,
    UC_X86_REG_ES as ES, UC_X86_REG_SS as SS, UC_X86_REG_SP as SP,
    UC_X86_REG_IP as IP, UC_X86_REG_EFLAGS as FLAGS)
from check_save import DIGEST, EXE

SEG = 0x1f4b
BASE = SEG << 4
ARENA = 0x6000
NAME = 0xe000
CARRY, ZERO = 1, 0x40


def check(probe):
    exe = EXE.read_bytes()
    if sha256(exe).hexdigest() != DIGEST:
        raise ValueError("Expected DNCDPRG.EXE CD 3.7")
    dat = (EXE.parent / "DUNE.DAT").read_bytes()
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    write, read, reg, get = cpu.mem_write, cpu.mem_read, cpu.reg_write, cpu.reg_read
    write(0x10000, exe[512:])
    write(BASE + 0x39b7, pack('<HH', 0, ARENA))
    state = {'pos': 0, 'open': False}

    def flags(carry):
        f = get(FLAGS)
        reg(FLAGS, f | CARRY if carry else f & ~CARRY)

    def dos(uc, number, user):
        if number != 0x21:
            raise RuntimeError(f'INT {number:X}')
        ah, al = get(AX) >> 8, get(AX) & 255
        if ah == 0x3d:
            at = (get(DS) << 4) + get(DX)
            name = bytes(read(at, 64)).split(b'\0')[0]
            if name.lower() == b'dune.dat' and not state['open']:
                state['open'] = True
                reg(AX, 5)
                flags(False)
            else:
                reg(AX, 2)
                flags(True)
        elif ah == 0x42:
            if get(BX) != 5:
                raise RuntimeError('seek on unknown handle')
            offset = get(CX) << 16 | get(DX)
            state['pos'] = offset + (len(dat) if al == 2 else 0)
            reg(AX, state['pos'] & 0xffff)
            reg(DX, state['pos'] >> 16)
            flags(False)
        elif ah == 0x3f:
            if get(BX) != 5:
                raise RuntimeError('read on unknown handle')
            chunk = dat[state['pos']:state['pos'] + get(CX)]
            write((get(DS) << 4) + get(DX), chunk)
            state['pos'] += len(chunk)
            reg(AX, len(chunk))
            flags(False)
        else:
            raise RuntimeError(f'INT 21h AH={ah:X}')
    cpu.hook_add(UC_HOOK_INTR, dos)

    def call(addr, until=0x1f400, limit=20000000):
        reg(CS, 0x1000)
        reg(DS, SEG)
        reg(ES, SEG)
        reg(SS, SEG)
        reg(SP, 0xfff0)
        write(BASE + 0xfff0, pack('<H', 0xf400))
        cpu.emu_start(addr, until, count=limit)
        if (get(CS) << 4) + get(IP) != until:
            raise RuntimeError(f'{addr:X} stopped at {get(CS):X}:{get(IP):X}')

    def dos_word(offset):
        return unpack('<H', read(BASE + offset, 2))[0]

    def dos_index():
        end = dos_word(0xd820)
        return pack('<H', end) + bytes(read(ARENA << 4, end))

    call(0x1e675, until=0x1e73e, limit=0)
    expected = [dos_index()]

    table = [dos_word(0x31ff + 2 * i) for i in range(247)]
    names = [bytes(read(BASE + p + 2, 16)).split(b'\0')[0] for p in table]
    slots = unpack_from('<H', dat)[0]
    records = [dat[2 + 25 * i:18 + 25 * i].split(b'\0')[0] for i in range(slots)]
    records = [r for r in records if r]
    queries = []
    for i, n in enumerate(names):
        queries += [(0, n), (i, n), (i, n.lower()), (0, n[:3])]
    for r in records:
        queries.append((0, r))
    queries += [(0, b'missing.M32'), (0, b'NOSUCH.HSQ'), (217, b'PALACE.HNM'),
                (218, b'PALACE.HNM'), (219, b'FORT.HNM'), (220, b'FORT.HNM'),
                (0, b'PA\\PZ9AFO.VOC'), (0, b'PA\\PA000I.VOC'), (0, b'ZZ\\PAFFFZ.VOC')]

    lookups = []
    for resource, name in queries:
        write(BASE + NAME, name[:16].ljust(24, b'\0'))
        write(BASE + 0xce78, pack('<H', resource))
        reg(SI, NAME)
        call(0x1f314)
        ok = not get(FLAGS) & CARRY
        key, bank, entry, found = (get(AX), get(DX) & 255, 0, 0) if ok else (0, 0, 0, 0)
        if ok:
            reg(AX, key)
            reg(DX, bank)
            call(0x1f3a7)
            entry, found = get(DI), int(bool(get(FLAGS) & ZERO))
        lookups.append(pack('<BHBHB', ok, key, bank, entry, found))

    for extension in (b'M32', b'HSQ'):
        for i in range(10):
            at = BASE + dos_word(0x3349 + 2 * i)
            dot = bytes(read(at, 16)).index(b'.')
            write(at + dot + 1, extension)
        call(0x1e826)
        expected.append(dos_index())

    if expected[1] == expected[0] or expected[2] != expected[0]:
        raise ValueError('refresh did not swap the music entries')
    lines = b''.join(b'%d %s\n' % (r, n) for r, n in queries)
    result = spawn([Path(probe).resolve()], cwd=EXE.parents[1], input=lines, capture_output=True)
    if result.returncode:
        raise RuntimeError(f'probe exited {result.returncode}')
    data = BytesIO(result.stdout)

    def compare(label, blob):
        actual = data.read(len(blob))
        if actual != blob:
            k = next((i for i, (a, b) in enumerate(zip(actual, blob)) if a != b), len(actual))
            raise ValueError(f'{label} byte {k}: C={actual[k:k+10].hex()} DOS={blob[k:k+10].hex()}')

    compare('index', expected[0])
    for (resource, name), blob in zip(queries, lookups):
        compare(f'lookup {resource} {name!r}', blob)
    compare('index after M32 refresh', expected[1])
    compare('index after HSQ refresh', expected[2])
    if data.read():
        raise ValueError('probe wrote extra bytes')
    entries = (unpack_from('<H', expected[0])[0] - 0x14f) // 10
    print(f'archive index matches DOS: {entries} entries, {len(queries)} lookups, 2 refreshes')


if __name__ == '__main__':
    check(sys.argv[1])
