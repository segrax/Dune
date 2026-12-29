"""Compare the Book's topic rows and arrows with the CD code.

tools/bookflow_probe.c writes DIALOGUE, the Book history and chains of
actions with the state before and after each. With the history at
CS:00AA and DIALOGUE at DS:AA76, the CD code runs the topic row handler
(1AF58, 1AF60, 1AF68, 1AF70 into 1AF76), 1AFB5 next_book_page or 1AFC7
previous_book_page from the same C6, 11BF, 2406, 2034 rows and 479E,
through 1AFE6, 1B150 seek_book_page, 1B024, 1B1AF animate_book_arrow,
1B02C animate_book_turn and 19901 clear_previous_phrase. Stubbed and
recorded: 1E387 wait_ticks (AX summed), 1AC14 stop_digital_audio,
1AB15 play_effect (AL), 1C108 draw_with_transition (AL 0Eh; BP 1AF43
sets C6 bit 1 and 1B039 clears bits 1 and 2, as their first
instructions do, and the page itself is check_book.py's), 109F5 and
10A3E (the credits timer, on or off), and the drawing 1C08E, 1C137,
1C2FD, 1C22F, 1D1F2, 1C07C, 1D397 and 1AD5E (the window's music). The
state, the credits flag and the event list must equal the probe's."""
from hashlib import sha256
from io import BytesIO
from pathlib import Path
from struct import pack, unpack
from subprocess import run as spawn
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
from unicorn import x86_const as r
from check_save import DIGEST, EXE

CS, SEG = 0x10000, 0x1f4b
DS = SEG << 4
RETURN = 0x1ff00
SEED = 5
ACTIONS = 320
ENTRY = (0x1af58, 0x1af60, 0x1af68, 0x1af70, 0x1afb5, 0x1afc7)
DRAWN = (0x1c08e, 0x1c137, 0x1c2fd, 0x1c22f, 0x1d1f2, 0x1c07c, 0x1d397, 0x1ad5e)


def check(probe):
    exe = EXE.read_bytes()
    if sha256(exe).hexdigest() != DIGEST:
        raise ValueError('Expected DNCDPRG.EXE CD 3.7')
    result = spawn([Path(probe).resolve(), str(SEED)], cwd=EXE.parents[1], capture_output=True)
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
    write(DS + 0xaa76, take(0x11f8))
    write(CS + 0xaa, take(0xa2))
    write(DS + 0x11bd, take(2))
    sim = {}

    def word(at):
        return unpack('<H', read(at, 2))[0]

    def event(kind, value):
        if sim['fold']:
            sim['events'].append((ord('F'), 0))
            sim['fold'] = 0
        sim['events'].append((ord(kind), value))

    def stub(addr, action=None):
        write(addr, b'\xc3')
        if action:
            cpu.hook_add(UC_HOOK_CODE, lambda uc, a, s, d: action(), begin=addr, end=addr)

    def wait():
        sim['ticks'] += get(r.UC_X86_REG_AX)

    def stop():
        event('S', sim['ticks'] | (0x8000 if sim['reverse'] else 0))
        sim['ticks'] = 0

    def effect():
        event('E', get(r.UC_X86_REG_AX) & 0xff)
        sim['ticks'] = 0

    def fold():
        if get(r.UC_X86_REG_AX) & 0xff != 0x0e:
            raise ValueError(f'1C108 with AL {get(r.UC_X86_REG_AX) & 0xff:X}')
        bp = CS + get(r.UC_X86_REG_BP)
        c6 = read(DS + 0xc6, 1)[0]
        if bp == 0x1af43:
            c6 |= 2
        elif bp == 0x1b039:
            c6 &= 0xf9
        elif bp != 0x11797:
            raise ValueError(f'1C108 with BP {bp:X}')
        write(DS + 0xc6, bytes([c6]))
        sim['fold'] = 1

    def arrow(uc, addr, size, data):
        sim['reverse'] = get(r.UC_X86_REG_DX) >= 0x8000

    def credits(on):
        def set_credits():
            sim['credits'] = on
        return set_credits

    stub(0x1e387, wait)
    stub(0x1ac14, stop)
    stub(0x1ab15, effect)
    stub(0x1c108, fold)
    stub(0x109f5, credits(1))
    stub(0x10a3e, credits(0))
    for addr in DRAWN:
        stub(addr)
    cpu.hook_add(UC_HOOK_CODE, arrow, begin=0x1b1af, end=0x1b1af)

    def load(state):
        c6, cursor, topic, *rows, phrase, film = state
        write(DS + 0xc6, bytes([c6]))
        write(DS + 0x11bf, pack('<H', cursor))
        write(DS + 0x2406, pack('<H', topic))
        for i, text in enumerate(rows):
            write(DS + 0x2034 + 4 * i, pack('<H', text))
        write(DS + 0x479e, pack('<H', phrase))
        sim['credits'] = film

    def dump():
        return (read(DS + 0xc6, 1)[0], word(DS + 0x11bf), word(DS + 0x2406),
                *(word(DS + 0x2034 + 4 * i) for i in range(4)), word(DS + 0x479e), sim['credits'])

    def state():
        return unpack('<B7HB', take(16))

    turns = 0
    for action in range(ACTIONS):
        kind = take(1)[0]
        before = state()
        load(before)
        sim.update(ticks=0, fold=0, reverse=0, events=[])
        reg(r.UC_X86_REG_CS, CS >> 4)
        for name in ('DS', 'ES', 'SS'):
            reg(getattr(r, 'UC_X86_REG_' + name), SEG)
        reg(r.UC_X86_REG_SP, 0xfff0)
        write(DS + 0xfff0, pack('<H', RETURN - CS))
        cpu.emu_start(ENTRY[kind], RETURN, count=200000)
        if (get(r.UC_X86_REG_CS) << 4) + get(r.UC_X86_REG_IP) != RETURN:
            raise RuntimeError(f'action {action}: {ENTRY[kind]:X} did not return')
        event('Z', sim['ticks'])
        after = state()
        events = [unpack('<BH', take(3)) for _ in range(take(1)[0])]
        where = f'action {action} ({ENTRY[kind]:X} from {before})'
        if dump() != after:
            raise ValueError(f'{where}: DOS {dump()} C {after}')
        if sim['events'] != events:
            raise ValueError(f'{where}: DOS events {sim["events"]} C {events}')
        turns += sum(kind == ord('F') for kind, _ in events)
    if trace.read(1):
        raise ValueError('probe wrote extra bytes')
    print(f'Matched DOS 1AF58..1B03E in {ACTIONS} Book actions and {turns} turns '
          f'against select_book_topic, next_book_page and previous_book_page')


if __name__ == '__main__':
    check(sys.argv[1] if len(sys.argv) > 1 else 'build/Release/bookflow_probe.exe')
