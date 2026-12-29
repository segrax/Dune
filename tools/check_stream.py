"""Compare HNM streaming from DUNE.DAT with the CD code.

INT 21h is served from data/DUNE.DAT. open_archive 1E675 builds the
index, then for each film 1CA1B open_hnm_and_first_frame (1C92B, 1C93C,
1CDA0, 1CD8F, 1CDBF, 1CCF4, 1CC96, 1CE1A, 1CE01, 1CB1A..1CC2B) and
repeated 1C9F4/1CA60 update_hnm (1CA8F, 1CAA0, 1CAD4, 1CE3B, 1CC4E,
the 1CB61 loop and the 1CB4C drain) run with the DNVGA driver. The
game clock is advanced so every poll is due. After every frame the
page, the DAC, the 1C9F4 frame change, DBE7 status, DBE8..DBEE
counters, DBF6 loop position and length and the DC04..DC20 input ring
must equal tools/stream_probe.c, and 1CC85 must agree with
movie_finished. 1CE4B schedules transitions on DFL2 and VER. The SD
blocks that 1AA0F, 1AA70 and 1A9F4 submit through stub driver entries
must be a prefix of movie_voice. 1CA01 must leave the state of
movie_close."""
from hashlib import sha256
from io import BytesIO
from pathlib import Path
from struct import pack, unpack, unpack_from
from subprocess import run as spawn
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_INTR, UC_HOOK_CODE
from unicorn import x86_const as r
from check_save import DIGEST, EXE

CS, SEG = 0x10000, 0x1f4b
DS = SEG << 4
VGA, PAGE, DECODE, RING, ARENA = 0x40000, 0x50000, 0x60000, 0x70000, 0x9000
SLOTS = (0xa800, 0xb800)
STUBS = 0x500            # far returns for the sound driver entries
RETURN = 0xf400
CARRY = 1
# id, frames, 1CE4B transition. CRYO and TITLE plain, DEAD to its end,
# CREDITS flag 40h, IRULAN and SEQA flag 80h with sound, DFL2 requeues
# its loop range at 1CB61 past its end and at a transition, VER drains
# at a transition.
FILMS = ((22, 40, 0), (15, 30, 0), (12, 80, 0), (20, 10, 0), (25, 70, 0), (26, 40, 0),
         (1, 1240, 0), (1, 60, 22), (16, 30, 0), (14, 60, 20))
STATE = '<BHHHHIIIIHHHHH'


def check(probe):
    exe = EXE.read_bytes()
    if sha256(exe).hexdigest() != DIGEST:
        raise ValueError('Expected DNCDPRG.EXE CD 3.7')
    dat = (EXE.parent / 'DUNE.DAT').read_bytes()
    # DC02 stays at the film that 1C93F copied from DC00.
    args = [str(v) for film in FILMS for v in (*film, film[0])]
    result = spawn([Path(probe).resolve(), *args], cwd=EXE.parents[1], capture_output=True)
    if result.returncode:
        raise RuntimeError(f'probe exited {result.returncode}')
    trace = BytesIO(result.stdout)
    driver = archive_member(dat, b'DNVGA.HSQ')

    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    write, read, reg, get = cpu.mem_write, cpu.mem_read, cpu.reg_write, cpu.reg_read
    write(CS, exe[512:])
    write(CS + 0xae32, pack('<H', SEG))       # test_voice_device MOV AX,seg
    write(CS + 0xda5f, b'\xc3')                # remove_timed_callback
    write(STUBS, b'\xcb' * 16)
    files = {'pos': 0, 'open': False}

    def flags(carry):
        f = get(r.UC_X86_REG_EFLAGS)
        reg(r.UC_X86_REG_EFLAGS, f | CARRY if carry else f & ~CARRY)

    def dos(uc, number, user):
        if number != 0x21:
            raise RuntimeError(f'INT {number:X}')
        ax = get(r.UC_X86_REG_AX)
        ah, al = ax >> 8, ax & 255
        bx = get(r.UC_X86_REG_BX)
        if ah == 0x3d:
            at = (get(r.UC_X86_REG_DS) << 4) + get(r.UC_X86_REG_DX)
            name = bytes(read(at, 64)).split(b'\0')[0]
            if name.lower() == b'dune.dat' and not files['open']:
                files['open'] = True
                reg(r.UC_X86_REG_AX, 5)
                flags(False)
            else:
                reg(r.UC_X86_REG_AX, 2)
                flags(True)
            return
        if bx != 5:
            raise RuntimeError(f'INT 21h AH={ah:X} on handle {bx}')
        if ah == 0x42:
            offset = get(r.UC_X86_REG_CX) << 16 | get(r.UC_X86_REG_DX)
            files['pos'] = offset + (len(dat) if al == 2 else 0)
            reg(r.UC_X86_REG_AX, files['pos'] & 0xffff)
            reg(r.UC_X86_REG_DX, files['pos'] >> 16)
            flags(False)
        elif ah == 0x3f:
            chunk = dat[files['pos']:files['pos'] + get(r.UC_X86_REG_CX)]
            target = (get(r.UC_X86_REG_DS) << 4) + get(r.UC_X86_REG_DX)
            if target + len(chunk) > 0x100000:
                raise RuntimeError('read past 1 MB')
            write(target, chunk)
            files['pos'] += len(chunk)
            reg(r.UC_X86_REG_AX, len(chunk))
            flags(False)
        else:
            raise RuntimeError(f'INT 21h AH={ah:X}')
    cpu.hook_add(UC_HOOK_INTR, dos)

    submitted = []

    def submit(uc, address, size, user):
        si = get(r.UC_X86_REG_SI)
        offset, segment = unpack('<HH', read(DS + si, 4))
        length, = unpack('<H', read(DS + si + 4, 2))
        submitted.append(bytes(read((segment << 4) + offset + 6, length)))
    cpu.hook_add(UC_HOOK_CODE, submit, begin=STUBS + 1, end=STUBS + 1)

    def call(addr, until=CS + RETURN, **regs):
        reg(r.UC_X86_REG_CS, CS >> 4)
        for name in ('DS', 'ES', 'SS'):
            reg(getattr(r, 'UC_X86_REG_' + name), SEG)
        for name, value in regs.items():
            reg(getattr(r, 'UC_X86_REG_' + name.upper()), value)
        reg(r.UC_X86_REG_SP, 0xfff0)
        write(DS + 0xfff0, pack('<H', RETURN))
        cpu.emu_start(addr, until, count=20000000)
        if (get(r.UC_X86_REG_CS) << 4) + get(r.UC_X86_REG_IP) != until:
            raise RuntimeError(f'{addr:X} stopped at {get(r.UC_X86_REG_CS):X}:{get(r.UC_X86_REG_IP):X}')

    def word(offset):
        return unpack('<H', read(DS + offset, 2))[0]

    write(DS + 0x39b7, pack('<HH', 0, ARENA))
    # open_archive up to the index build; the rest starts the game.
    call(0x1e675, until=0x1e73e)
    pristine = bytes(read(DS, 0x10000))

    def take(n):
        data = trace.read(n)
        if len(data) != n:
            raise ValueError('incomplete native trace')
        return data

    frames = voices = 0
    for film, limit, change in FILMS:
        write(DS, pristine)
        write(VGA + 0x100, driver)
        write(VGA + 0x1a1, b'\0')
        for i in range(48):
            write(DS + 0x38b5 + 4 * i, pack('<HH', 0x100 + 3 * i, VGA >> 4))
        write(DS + 0x3991, pack('<HH', STUBS, 0))
        write(DS + 0x3995, pack('<HH', STUBS, 0))
        write(DS + 0x39a1, pack('<HH', STUBS + 1, 0))
        write(DS + 0x3811, pack('<HHHBB', 0, SLOTS[0], 0, 0, 0))
        write(DS + 0x3819, pack('<HHHBB', 0, SLOTS[1], 0, 0, 0))
        write(PAGE, bytes(i & 255 for i in range(64000)))
        write(VGA + 0x5bf, bytes(v >> 2 for i in range(256) for v in (i, 255 - i, i)))
        write(DS + 0xdbd6, pack('<HHH', DECODE >> 4, PAGE >> 4, PAGE >> 4))
        write(DS + 0xdbde, pack('<H', RING >> 4))
        write(DS + 0xdc32, pack('<H', DECODE >> 4))
        write(DS + 0xce74, pack('<H', 64000))
        write(DS + 0xdbc8, pack('<H', 1))
        write(DS + 0xd834, pack('<4H', 0, 0, 320, 200))
        desc = word(0x33a3 + 2 * film)
        # The worm and navigation compositors 14AEB/14AFD draw elsewhere.
        write(DS + desc, bytes([read(DS + desc, 1)[0] & ~0x30]))
        submitted.clear()
        write(DS + 0xce7a, pack('<H', 0x1000))
        call(0x1ca1b, ax=film)
        if change:
            call(0x1ce4b, ax=change, bx=film)
        name = bytes(read(DS + desc + 2, 13)).split(b'\0')[0].decode()
        closed = False
        for f in range(limit):
            if f:
                # The driver has played both slots and the clock is due.
                write(DS + 0x3817, b'\0')
                write(DS + 0x381f, b'\0')
                write(DS + 0xdc22, pack('<H', 0))
                write(DS + 0xce7a, pack('<H', 0x1000))
                before = word(0xdbe8)
                call(0x1c9f4)
                dos_result = int(word(0xdbe8) != before)
                # 1CB4C closes the drained film; 1CE01 clears DBE8..DBEE.
                closed = not word(0x35a6)
            else:
                dos_result = 1
            native = take(1)[0]
            state = unpack(STATE, take(35))
            finished = take(1)[0]
            page = take(64768)
            if native != dos_result:
                raise ValueError(f'{name} frame {f}: movie_next {native}, DOS {dos_result}')
            if dos_result:
                dos = (read(DS + 0xdbe7, 1)[0] & 3, word(0xdbe8), word(0xdbea), word(0xdbec),
                       word(0xdbee)) + unpack('<IIII', read(DS + 0xdbf6, 8) + read(DS + 0xdc04, 8)) + \
                      (word(0xdc0c), word(0xdc10), word(0xdc18), word(0xdc1a), word(0xdc20))
                if closed:
                    dos, state = dos[:5], state[:5]   # DBE7..DBEE; the file is gone
                if dos != state:
                    labels = ('status', 'frame', 'ahead', 'loop', 'change', 'loop position',
                              'loop length', 'position', 'remaining', 'write', 'read', 'limit',
                              'buffered', 'pending')
                    diff = [f'{n} DOS {d:x} C {c:x}' for n, d, c in zip(labels, dos, state) if d != c]
                    raise ValueError(f'{name} frame {f}: ' + ', '.join(diff))
                call(0x1cc85)
                if finished != (not get(r.UC_X86_REG_EFLAGS) & 0x40):
                    raise ValueError(f'{name} frame {f}: 1CC85 differs from movie_finished')
                expected = bytes(read(PAGE, 64000)) + bytes(read(VGA + 0x5bf, 768))
                if page != expected:
                    i = next(i for i, v in enumerate(expected) if v != page[i])
                    where = f'pixel {i % 320},{i // 320}' if i < 64000 else f'DAC byte {i - 64000}'
                    raise ValueError(f'{name} frame {f} {where}: DOS={expected[i]} C={page[i]}')
                frames += 1
            if native <= 0 or closed:
                break
        length, = unpack('<I', take(4))
        pcm = take(length)
        dos_pcm = b''.join(submitted)
        if submitted and not pcm.startswith(dos_pcm):
            i = next((i for i, (a, b) in enumerate(zip(pcm, dos_pcm)) if a != b), len(pcm))
            raise ValueError(f'{name} sound byte {i} of {len(dos_pcm)} differs')
        voices += len(submitted)
        call(0x1ca01)
        frame, stream = unpack('<HB', take(3))
        if (frame, stream) != (word(0xdbe8), int(word(0x35a6) != 0)):
            raise ValueError(f'{name}: 1CA01 differs from movie_close')
    if trace.read(1):
        raise ValueError('probe wrote extra bytes')
    print(f'Matched {frames} streamed HNM frames with input ring state across {len(FILMS)} films, '
          f'{voices} sound blocks')


def archive_member(dat, name):
    count, = unpack_from('<H', dat)
    for i in range(count):
        record = dat[2 + 25 * i:27 + 25 * i]
        if record[:16].split(b'\0')[0] == name:
            size = record[16] | record[17] << 8 | record[18] << 16
            offset, = unpack_from('<I', record, 20)
            return unpack_hsq(dat[offset:offset + size])
    raise ValueError(f'{name} missing')


def unpack_hsq(data):
    out = bytearray()
    src, bits = 6, 1

    def bit():
        nonlocal src, bits
        if bits == 1:
            bits = 0x10000 | unpack_from('<H', data, src)[0]
            src += 2
        b = bits & 1
        bits >>= 1
        return b
    while True:
        if bit():
            out.append(data[src])
            src += 1
            continue
        if bit():
            code, = unpack_from('<H', data, src)
            src += 2
            distance, length = 8192 - (code >> 3), code & 7
            if not length:
                length = data[src]
                src += 1
                if not length:
                    return bytes(out)
        else:
            length = 2 * bit() + bit()
            distance = 256 - data[src]
            src += 1
        for _ in range(length + 2):
            out.append(out[-distance])


if __name__ == '__main__':
    check(sys.argv[1] if len(sys.argv) > 1 else 'build/Release/stream_probe.exe')
