"""Compare the Book history searches with the CD code.

tools/visions_probe.c writes DIALOGUE and random histories of up to 70
pages, some holding the twelve film keys. With the history at CS:00AA
and DIALOGUE at DS:AA76, the CD code runs 1B150 seek_book_page (SI, DX
including 0 and backwards, CX including 0), 1B147 find_book_entry,
1AF00 update_book_topics on random 2038/203C/2040 rows and 1B254 for
film and history keys. DI, the three rows and 243E must equal the probe.
1B270 then appends the film keys once; the second call returns at the
RET it wrote over itself, as visions_append_movies' latch does."""
from hashlib import sha256
from io import BytesIO
from pathlib import Path
from struct import pack, unpack
from subprocess import run as spawn
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
from unicorn import x86_const as r
from check_save import DIGEST, EXE

CS, SEG = 0x10000, 0x1f4b
DS = SEG << 4
RETURN = 0x1ff00                  # CS:FF00 lies in DS data, never code
RUNS = ((1, 26), (2, 70), (3, 0))


def check(probe):
    exe = EXE.read_bytes()
    if sha256(exe).hexdigest() != DIGEST:
        raise ValueError('Expected DNCDPRG.EXE CD 3.7')
    cpu = write = read = reg = get = None

    def word(at):
        return unpack('<H', read(at, 2))[0]

    def call(addr, **regs):
        reg(r.UC_X86_REG_CS, CS >> 4)
        for name in ('DS', 'ES', 'SS'):
            reg(getattr(r, 'UC_X86_REG_' + name), SEG)
        for name, value in regs.items():
            reg(getattr(r, 'UC_X86_REG_' + name.upper()), value)
        reg(r.UC_X86_REG_SP, 0xfff0)
        write(DS + 0xfff0, pack('<H', RETURN - CS))
        cpu.emu_start(addr, RETURN, count=200000)
        if (get(r.UC_X86_REG_CS) << 4) + get(r.UC_X86_REG_IP) != RETURN:
            raise RuntimeError(f'{addr:X} did not return')

    searches = 0
    for seed, pages in RUNS:
        result = spawn([Path(probe).resolve(), str(seed), str(pages)],
                       cwd=EXE.parents[1], capture_output=True)
        if result.returncode:
            raise RuntimeError(f'probe exited {result.returncode}')
        trace = BytesIO(result.stdout)

        def take(n):
            data = trace.read(n)
            if len(data) != n:
                raise ValueError('incomplete native trace')
            return data

        def words(n):
            return unpack(f'<{n}H', take(2 * n))

        # A new CPU per run: 1B270 has written RET over itself.
        cpu = Uc(UC_ARCH_X86, UC_MODE_16)
        cpu.mem_map(0, 0x100000)
        write, read, reg, get = cpu.mem_write, cpu.mem_read, cpu.reg_write, cpu.reg_read
        write(CS, exe[512:])
        write(DS + 0xaa76, take(0x11f8))
        if word(CS + 0xa8):
            raise ValueError('CS:00A8 is not the cover word')

        def history():
            write(CS + 0xaa, take(0xa2))
            write(DS + 0x11bd, take(2))

        for trial in range(200):
            history()
            for q in range(24):
                bx, si, cx, dx, di = words(5)
                call(0x1b150, bx=bx, si=si, cx=cx, dx=dx)
                if get(r.UC_X86_REG_DI) != di:
                    raise ValueError(f'run {seed} trial {trial}: 1B150 bx={bx:X} si={si:X} '
                                     f'cx={cx} dx={dx:X} DOS {get(r.UC_X86_REG_DI):X} C {di:X}')
                searches += 1
            for bx in (0x001c, 0x041c, 0x081c, 0x0c1c):
                call(0x1b147, bx=bx)
                if get(r.UC_X86_REG_DI) != words(1)[0]:
                    raise ValueError(f'run {seed} trial {trial}: 1B147 bx={bx:X}')
            for i, text in enumerate(words(3)):
                write(DS + 0x2038 + 4 * i, pack('<H', text))
            call(0x1af00)
            dos = tuple(word(DS + 0x2038 + 4 * i) for i in range(3))
            if dos != words(3):
                raise ValueError(f'run {seed} trial {trial}: 1AF00 rows {dos}')
            for q in range(8):
                key, clip = words(2)
                call(0x1b254, ax=key)
                if word(DS + 0x243e) != clip:
                    raise ValueError(f'run {seed}: 1B254 key {key:X} DOS {word(DS + 0x243e)} C {clip}')
        history()
        appended = take(2)
        if appended != b'\1\0':
            raise ValueError(f'visions_append_movies returned {list(appended)}')
        call(0x1b270)
        call(0x1b270)
        if bytes(read(CS + 0xaa, 0xa2)) + bytes(read(DS + 0x11bd, 2)) != take(0xa4):
            raise ValueError(f'run {seed}: 1B270 history differs')
        if trace.read(1):
            raise ValueError('probe wrote extra bytes')
    print(f'Matched {searches} Book page searches, {len(RUNS) * 200} topic menus '
          f'and {len(RUNS)} film key appends')


if __name__ == '__main__':
    check(sys.argv[1] if len(sys.argv) > 1 else 'build/Release/visions_probe.exe')
