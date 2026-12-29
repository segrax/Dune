"""Compare resource loading and voice streaming with the CD code.

INT 21h serves the files in data/, so DUNE.DAT is both the archive and
a loose file. open_archive 1E675 builds the index. Then, from a fresh
DS each time, the CD code runs
  1F1FB try_open_resource and 1F2A7 open_archive_member (1F2D6),
  1F2FC build_resource_path,
  1F0B9 load_resource with the CE70 block cache off (1F0D6, 1F244,
        1F2EA, 1F3D3, 1F403 and the 1F11C/1F0FF arena reservation;
        not DIALOGUE, whose in-place unpack overruns its packed copy),
  1F0A0 load_hsq_via_scratch through DS:4C60,
  1F255 read_loose_file (1F204, 1F260),
  1A90B open_voice_stream, 1A93F seek_and_read and 1A9A1 close.
Loaded bytes, lengths, CE78, handles, positions, voice blocks with
their sequence tags, and on a missing file the 1F229/1F22F "File not
found:" text and 3CBC must equal tools/resource_probe.c."""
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
ARENA, BUFFER, VOICE = 0x9000, 0x3000, 0xa000
RETURN, EXIT = 0x1ff00, 0x1003a     # RETURN: CS:FF00 lies in DS data, never code
CARRY = 1


def check(probe):
    exe = EXE.read_bytes()
    if sha256(exe).hexdigest() != DIGEST:
        raise ValueError('Expected DNCDPRG.EXE CD 3.7')
    folder = EXE.parent
    disk = {p.name.lower(): p.read_bytes() for p in folder.iterdir() if p.is_file()}
    dat = disk['dune.dat']
    count, = unpack_from('<H', dat)
    members = {}
    for i in range(count):
        record = dat[2 + 25 * i:27 + 25 * i]
        name = record[:16].split(b'\0')[0]
        if name and name not in members:
            members[name] = record[16] | record[17] << 8 | record[18] << 16
    ds = exe[0xf6b0:]
    table = [unpack_from('<H', ds, 0x31ff + 2 * i)[0] for i in range(247)]
    resources = [(ds[p + 2:p + 18].split(b'\0')[0], unpack_from('<H', ds, p)[0]) for p in table]

    def unpacked(name):
        size = members[name]
        offset = next(unpack_from('<I', dat, 22 + 25 * i)[0] for i in range(count)
                      if dat[2 + 25 * i:18 + 25 * i].split(b'\0')[0] == name)
        head = dat[offset:offset + 6]
        if len(head) == 6 and sum(head) & 255 == 0xab and not head[2]:
            return unpack_from('<H', head)[0], size
        return size, size

    loads, scratch = [], []
    for i, (name, paragraphs) in enumerate(resources):
        if name not in members:
            loads.append(i)          # loose or missing: the not-found path
            continue
        out, size = unpacked(name)
        # 1F403 unpacks in place from a copy ending 40h past the output.
        # When the packed data is barely smaller (DIALOGUE) the output
        # overruns it; the game loads those through 1F0A0 instead.
        if size <= 0xffff and out + 0x40 + size % 2 <= 0xffff and \
                (out == size or out >= size + 0x100):
            loads.append(i)
        if not paragraphs and size < 0xa000 and out > size:
            scratch.append(i)
    voices = [n for n in members if n.endswith(b'.VOC')]
    voices = voices[::97] + [max(voices, key=members.get)]
    names = [resources[i][0] for i in range(0, 247, 7)] + voices[:6] + \
        [b'DUNE.DAT', b'dncdprg.exe', b'NOFILE.BIN', b'DUNE37S0.SAV', b'PA\\PA001I.VOC']
    commands = [b'T:' + n for n in names] + [b'P:' + n for n in names[:6]] + \
        [b'L:%d' % i for i in loads] + [b'S:%d' % i for i in scratch] + \
        [b'R:DUNE.DAT', b'R:DUNE37S0.SAV'] + [b'V:' + n for n in voices] + [b'V:NOVOICE.VOC']
    result = spawn([Path(probe).resolve(), *[c.decode('latin-1') for c in commands]],
                   cwd=EXE.parents[1], capture_output=True)
    if result.returncode:
        raise RuntimeError(f'probe exited {result.returncode}')
    trace = BytesIO(result.stdout)

    def take(n):
        data = trace.read(n)
        if len(data) != n:
            raise ValueError('incomplete native trace')
        return data

    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    write, read, reg, get = cpu.mem_write, cpu.mem_read, cpu.reg_write, cpu.reg_read
    write(CS, exe[512:])
    handles = {}

    def flags(carry):
        f = get(r.UC_X86_REG_EFLAGS)
        reg(r.UC_X86_REG_EFLAGS, f | CARRY if carry else f & ~CARRY)

    def dos(uc, number, user):
        if number != 0x21:
            raise RuntimeError(f'INT {number:X} at {get(r.UC_X86_REG_CS):X}:{get(r.UC_X86_REG_IP):X}')
        ax = get(r.UC_X86_REG_AX)
        ah, al = ax >> 8, ax & 255
        bx = get(r.UC_X86_REG_BX)
        cx, dx = get(r.UC_X86_REG_CX), get(r.UC_X86_REG_DX)
        at = (get(r.UC_X86_REG_DS) << 4) + dx
        if ah == 0x3d:
            name = bytes(read(at, 80)).split(b'\0')[0].decode('latin-1').lower()
            if name in disk:
                handle = next(h for h in range(5, 20) if h not in handles)
                handles[handle] = [disk[name], 0]
                reg(r.UC_X86_REG_AX, handle)
                flags(False)
            else:
                reg(r.UC_X86_REG_AX, 2)
                flags(True)
            return
        if bx not in handles:
            raise RuntimeError(f'INT 21h AH={ah:X} on handle {bx}')
        file = handles[bx]
        if ah == 0x42:
            file[1] = (cx << 16 | dx) + (len(file[0]) if al == 2 else 0)
            reg(r.UC_X86_REG_AX, file[1] & 0xffff)
            reg(r.UC_X86_REG_DX, file[1] >> 16)
        elif ah == 0x3f:
            chunk = file[0][file[1]:file[1] + cx]
            write(at, chunk)
            file[1] += len(chunk)
            reg(r.UC_X86_REG_AX, len(chunk))
        elif ah == 0x3e:
            del handles[bx]
        else:
            raise RuntimeError(f'INT 21h AH={ah:X}')
        flags(False)
    cpu.hook_add(UC_HOOK_INTR, dos)
    cpu.hook_add(UC_HOOK_CODE, lambda uc, *_: uc.emu_stop(), begin=EXIT, end=EXIT)

    def call(addr, **regs):
        reg(r.UC_X86_REG_CS, CS >> 4)
        for name in ('DS', 'ES', 'SS'):
            reg(getattr(r, 'UC_X86_REG_' + name), SEG)
        for name, value in regs.items():
            reg(getattr(r, 'UC_X86_REG_' + name.upper()), value)
        reg(r.UC_X86_REG_SP, 0xfff0)
        write(DS + 0xfff0, pack('<H', RETURN - CS))
        cpu.emu_start(addr, RETURN, count=50000000)
        stop = (get(r.UC_X86_REG_CS) << 4) + get(r.UC_X86_REG_IP)
        if stop not in (RETURN, EXIT, 0x1e73e):
            raise RuntimeError(f'{addr:X} stopped at {stop:X}')
        return stop == RETURN

    def word(offset):
        return unpack('<H', read(DS + offset, 2))[0]

    write(DS + 0x39b7, pack('<HH', 0, ARENA))
    orig = cpu.emu_start

    def until(begin, end, count=0):
        return orig(begin, 0x1e73e if begin == 0x1e675 else end, count=count)
    cpu.emu_start = until
    call(0x1e675)
    cpu.emu_start = orig
    archive = dict(handles)
    arena = ARENA + (word(0xd820) + 15 >> 4)   # past the DBBC index
    write(DS + 0x39b7, pack('<HH', 0, arena))
    pristine = bytes(read(DS, 0x10000))
    NAME = 0xf000                     # a free stretch of DS for names

    def fresh(name=b''):
        write(DS, pristine)
        for h in list(handles):
            if h not in archive:
                del handles[h]
        write(DS + 0xce68, pack('<H', arena + 0x1000))
        write(DS + 0xce70, b'\0')
        write(DS + NAME, name + b'\0')

    def failure(ok, label):
        n = take(1)[0]
        text = take(n)
        pointer, = unpack('<H', take(2))
        dos_text = bytes(read(DS + 0x36b4, 0x30)).split(b'\0')[0]
        expected = (dos_text, word(0x3cbc))
        if (text, pointer) != expected:
            raise ValueError(f'{label}: not-found text {text!r} {pointer:X}, DOS {expected}')

    def data(label, ok, dos_bytes):
        size, = unpack('<I', take(4))
        native = None if size == 0xffffffff else take(size)
        if native != (dos_bytes if ok else None):
            raise ValueError(f'{label}: C {None if native is None else len(native)} bytes, '
                             f'DOS {len(dos_bytes) if ok else "exit %X" % word(0x3cbc)}')

    tally = dict.fromkeys('TPLSRV', 0)
    for command in commands:
        kind, arg = chr(command[0]), command[2:]
        label = command.decode('latin-1')
        tally[kind] += 1
        if kind == 'T':
            fresh(arg)
            call(0x1f1fb, dx=NAME)
            carry = get(r.UC_X86_REG_EFLAGS) & CARRY
            bx = get(r.UC_X86_REG_BX)
            dos = (0 if carry else 1 if bx in archive else 2,
                   get(r.UC_X86_REG_BP) << 16 | get(r.UC_X86_REG_CX),
                   get(r.UC_X86_REG_DX) << 16 | get(r.UC_X86_REG_AX))
            native = unpack('<BII', take(9))
            if native[0] != dos[0] or (dos[0] and native != dos):
                raise ValueError(f'{label}: 1F1FB {dos}, C {native}')
            fresh(arg)
            call(0x1f2a7, dx=NAME)
            carry = get(r.UC_X86_REG_EFLAGS) & CARRY
            dos = (int(not carry), get(r.UC_X86_REG_BP) << 16 | get(r.UC_X86_REG_CX),
                   get(r.UC_X86_REG_DX) << 16 | get(r.UC_X86_REG_AX))
            native = unpack('<BII', take(9))
            if native[0] != dos[0] or (dos[0] and native != dos):
                raise ValueError(f'{label}: 1F2A7 {dos}, C {native}')
        elif kind == 'P':
            fresh(arg)
            call(0x1f2fc, dx=NAME)
            path = bytes(read(DS + get(r.UC_X86_REG_DX), 80)).split(b'\0')[0]
            if take(take(1)[0]) != path:
                raise ValueError(f'{label}: path {path!r} differs')
        elif kind in 'LS':
            index = int(arg)
            fresh()
            paragraphs = resources[index][1]
            ok = call(0x1f0b9 if kind == 'L' else 0x1f0a0, si=index, es=BUFFER, di=0)
            cx = get(r.UC_X86_REG_CX)
            at = arena << 4 if kind == 'L' and paragraphs else BUFFER << 4
            data(label, ok, bytes(read(at, cx)) if ok else b'')
            if ok and kind == 'L' and paragraphs and word(0x39b9) != arena + (cx + 15 >> 4):
                raise ValueError(f'{label}: 1F0FF arena advance')
            if take(2) != read(DS + 0xce78, 2):
                raise ValueError(f'{label}: CE78 differs')
            failure(ok, label)
        elif kind == 'R':
            fresh(arg)
            ok = call(0x1f255, dx=NAME, es=BUFFER, di=0)
            cx = get(r.UC_X86_REG_CX)
            data(label, ok, bytes(read(BUFFER << 4, cx)) if ok else b'')
            failure(ok, label)
        else:
            fresh()
            write(DS + 0x37da, arg + b'\0')
            write(DS + 0x3813, pack('<H', VOICE))
            call(0x1a90b)
            opened = not get(r.UC_X86_REG_EFLAGS) & CARRY
            if take(1)[0] != opened:
                raise ValueError(f'{label}: 1A90B open differs')
            first = True
            while opened:
                if not first:
                    call(0x1a93f, si=0x3811, es=VOICE, dx=0, bx=word(0x3821))
                first = False
                length, tag = word(0x3815), read(DS + 0x3818, 1)[0]
                block = bytes(read(VOICE << 4, length))
                if unpack('<HB', take(3)) != (length, tag) or take(length) != block:
                    raise ValueError(f'{label}: voice block differs')
                if tag & 0x80:
                    break
            if opened and take(1)[0] != (word(0x3821) != 0):
                raise ValueError(f'{label}: 1A9A1 differs')
    if trace.read(1):
        raise ValueError('probe wrote extra bytes')
    print(f"Matched {tally['T']} opens, {tally['P']} paths, {tally['L']} loads, "
          f"{tally['S']} scratch unpacks, {tally['R']} loose reads and {tally['V']} voice streams")


if __name__ == '__main__':
    check(sys.argv[1] if len(sys.argv) > 1 else 'build/Release/resource_probe.exe')
