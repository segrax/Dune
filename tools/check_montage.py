"""Run the CD montage loop 10592 itself against play_montage.

tools/montage_probe.c gives DNVGA.HSQ, then for each scenario the
starting CE7Ah, [0] and random words, a record at each of its waits for
IRQ 0 and the final state. DNCDPRG runs from 10592 with CS:4854h at
synthetic rows written over CS:03AFh: draw and callback 0F66h (RET),
cues for 1DE0C before and after the song's end, the transitions 10h,
36h, 38h, 3Ah and none, and sixth words that 1DDF0 waits out with and
without a voice. The far entries 3971..3985 of the music driver are
check_musiccall.py's recording stubs; 3981 returns the scripted status
(80h until the song ends), the bar (ticks / 60h) and the ticks left in
it (60h less ticks mod 60h), the same as the probe's MusicDriver.

A simulated IRQ 0 moves CE7Ah by one and then runs 1EFBA itself, as an
interrupt (pushing FLAGS, CS and IP), where the loops wait on the clock:
1DE0C's back edge (1DE48), 1DDF0's (1DE04 with carry clear), 1DDB0's
spin (1DDDA with CE7Ah = BX) and DNVGA's step waits (the JB at 2582h
and 256Ch) during 1C108's 3921h. 1ABA3 reads [3821h], set for the
scripted voice; Enter is CEE8h. The int 33h mouse (2942h bit 40h), the
joystick and 1ACE6 (the opening holds 227Dh) are idle or stubbed.

Every wait must be at the same CE7Ah, row pointer, [0] (1DDA0's random
word) and CEE8h, and 10580 (the table's end) or 1061B must leave the same
CE7Ah, row pointer, [0], CEE8h, [2], CEE9h and count of 3981 calls."""
from hashlib import sha256
from io import BytesIO
from pathlib import Path
from struct import pack, unpack
from subprocess import run as spawn
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE, UC_HOOK_INTR
from unicorn import x86_const as r
from check_save import DIGEST, EXE
from check_musiccall import stub
from check_film import Machine, ARENA as FILM_ARENA, FRONT as FILM_FRONT, BACK as FILM_BACK
from zlib import crc32

CS, SEG = 0x10000, 0x1f4b
DS = SEG << 4
VGA, PAGE, FRONT = 0x40000, 0x50000, 0xc0000
ROWS = 0x03af
# Keep in step with montage_probe.c.
TABLE = [0x0010, 0x0f66, 0x0012, 0xffff, 0x0f66, 0x0001,
         0x0020, 0x0f66, 0x0000, 0x0010, 0x0f66, 0x0010,
         0x0000, 0x0f66, 0x0021, 0x003a, 0x0f66, 0x0000,
         0x0031, 0x0f66, 0x0034, 0x0038, 0x0f66, 0x0005,
         0x0080, 0x0f66, 0x0090, 0xffff, 0x0f66, 0x0030,
         0x0090, 0x0f66, 0x0000, 0x0036, 0x0f66, 0x0020,
         0xffff]
SCENARIOS = [(0x60 * 4 + 17, 0, 0, 0), (0x60 * 4 + 17, 1060, 1100, 0), (0x60 * 16, 0, 0, 0),
             (0x60 * 4 + 17, 0, 0, 150), (0x60 * 4 + 17, 0, 0, 460)]
STUBS = DS + 0xf700           # the six driver stubs, DS-relative code
ISR_SEG = 0x1ef0              # 1EFBA is offset BAh in this segment
ISR = DS + 0xf800             # CALL 00BAh / IRET
# Keep in step with montage_probe.c: the IRQ 0 waits of 10625, 10661,
# 106AA, 106BD and 1CF1B, and the tick of Enter in each films run.
FILM_HEADS = (0x10628, 0x10664, 0x106b0, 0x106c3, 0x1cf22, 0x10324)
FILM_KEYS = (0, 20000)
CREDITS_KEYS = (0, 600)
STUBBED = (0x1ab4f, 0x1ade0, 0x1ac14, 0x1aded, 0x1ad50, 0x1ac30, 0x1ace6, 0x1db74, 0x1db67)


def check(probe):
    exe = EXE.read_bytes()
    if sha256(exe).hexdigest() != DIGEST:
        raise ValueError('Expected DNCDPRG.EXE CD 3.7')
    result = spawn([Path(probe).resolve()], cwd=EXE.parents[1], capture_output=True)
    if result.returncode:
        raise RuntimeError(f'probe exited {result.returncode}')
    trace = BytesIO(result.stdout)

    def take(n):
        data = trace.read(n)
        if len(data) != n:
            raise ValueError('incomplete native trace')
        return data

    driver = take(unpack('<I', take(4))[0])

    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    write, read, reg, get = cpu.mem_write, cpu.mem_read, cpu.reg_write, cpu.reg_read
    write(CS, exe[512:])
    for a in STUBBED:
        write(a, b'\xc3')

    def put(at, fmt, *values):
        write(DS + at, pack('<' + fmt, *values))

    def word(at):
        return unpack('<H', read(DS + at, 2))[0]

    def byte(at):
        return read(DS + at, 1)[0]

    write(VGA + 0x100, driver)
    write(VGA + 0x1a1, bytes(1))      # no retrace wait
    for i in range(48):
        put(0x38b5 + 4 * i, '2H', 0x100 + 3 * i, VGA >> 4)
    put(0xdbd6, '5H', PAGE >> 4, FRONT >> 4, FRONT >> 4, 0xa000, 0xb000)
    for k in range(6):
        write(STUBS + 0x20 * k, stub(k))
        put(0x3971 + 4 * k, '2H', 0xf700 + 0x20 * k, SEG)
    # The IRQ 0 handler saves the registers and loads DS and ES first.
    head = bytes.fromhex('60 1e 06 b8') + pack('<H', SEG) + bytes.fromhex('8e d8 8e c0')
    call = (0xba - (ISR - (ISR_SEG << 4) + len(head) + 3)) & 0xffff
    write(ISR, head + b'\xe8' + pack('<H', call) + bytes.fromhex('07 1f 61 cf'))
    write(CS + ROWS, pack(f'<{len(TABLE)}H', *TABLE))
    put(0x227d, 'B', 1)
    put(0x2943, 'B', byte(0x2943) & ~0x10)
    write(DS + 0x2942, bytes(((byte(0x2942) | 0x40) & 0x7f,)))
    put(0xce9a, 'B', 0)
    put(0x4, '2B', 1, 0)
    put(0xdc66, 'H', 0)
    put(0xdc6a, 'H', 0)

    state = {}
    failures = []

    def now():
        return (word(0xce7a) - state['start']) & 0xffff

    def music():
        music_end = state['scenario'][0]
        n = min(now(), music_end)
        put(0xf604, 'B', 0x80 if n < music_end else 0)
        put(0xf60a, '2H', n // 0x60, 0x60 - n % 0x60)

    def compare(tag, fmt, values):
        got = take(1)
        if got != tag:
            raise ValueError(f'scenario {state["id"]} tick {now()}: C at {got!r}, DOS at {tag!r}')
        native = unpack('<' + fmt, take(len(pack('<' + fmt, *values))))
        if native != tuple(values):
            raise ValueError(f'scenario {state["id"]} {tag.decode()} tick {now()}: DOS {values} C {native}')

    def irq(uc):
        """Record the wait, then IRQ 0 moves CE7Ah and runs 1EFBA."""
        here = (get(r.UC_X86_REG_CS), get(r.UC_X86_REG_IP))
        if state.get('resume') == here:
            state['resume'] = None
            return
        try:
            compare(b'T', 'HHHB', (word(0xce7a), word(0x4854), word(0), byte(0xcee8)))
        except ValueError as error:
            failures.append(str(error))
            uc.emu_stop()
            return
        put(0xce7a, 'H', (word(0xce7a) + 1) & 0xffff)
        _, voice_from, voice_to, key = state['scenario']
        put(0x3821, 'H', int(voice_from <= now() < voice_to))
        if now() == key:
            put(0xcee8, 'B', 0x1c)
        music()
        put(0xf60e, 'H', 0)
        state['calls'] += 1
        sp = (get(r.UC_X86_REG_SP) - 6) & 0xffff
        ss = get(r.UC_X86_REG_SS) << 4
        write(ss + sp, pack('<3H', here[1], here[0], get(r.UC_X86_REG_EFLAGS)))
        reg(r.UC_X86_REG_SP, sp)
        state['resume'] = here
        reg(r.UC_X86_REG_CS, ISR_SEG)
        reg(r.UC_X86_REG_IP, ISR - (ISR_SEG << 4))

    def cue(uc, address, size, user):
        irq(uc)

    def voice(uc, address, size, user):
        if not get(r.UC_X86_REG_EFLAGS) & 1 or state.get('resume'):
            irq(uc)

    def pending(uc, address, size, user):
        if word(0xce7a) == get(r.UC_X86_REG_BX) or state.get('resume'):
            irq(uc)

    dissolve = [0]

    def window(uc, address, size, user):
        dissolve[0] = address in (0x1c124, 0x1c102)

    def spin(uc, address, size, user):
        if dissolve[0] and (get(r.UC_X86_REG_EFLAGS) & 1 or state.get('resume')):
            irq(uc)

    cpu.hook_add(UC_HOOK_CODE, cue, begin=0x1de48, end=0x1de48)
    cpu.hook_add(UC_HOOK_CODE, voice, begin=0x1de04, end=0x1de04)
    cpu.hook_add(UC_HOOK_CODE, pending, begin=0x1ddda, end=0x1ddda)
    for address in (0x1c124, 0x1c129, 0x1c102, 0x1c106):
        cpu.hook_add(UC_HOOK_CODE, window, begin=address, end=address)
    for address in (0x2582, 0x256c):
        cpu.hook_add(UC_HOOK_CODE, spin, begin=VGA + address, end=VGA + address)

    def interrupt(uc, number, user):
        failures.append(f'unexpected int {number:X} at {get(r.UC_X86_REG_CS):X}:{get(r.UC_X86_REG_IP):X}')
        uc.emu_stop()
    cpu.hook_add(UC_HOOK_INTR, interrupt)

    stops = (0x10580, 0x1061b)
    waits = 0
    for id, scenario in enumerate(SCENARIOS):
        if take(1)[0] != id:
            raise ValueError(f'probe is not at scenario {id}')
        start, cycle, seed, masked = unpack('<4H', take(8))
        state.update(id=id, scenario=scenario, start=start, calls=0, resume=None)
        put(0xce7a, 'H', start)
        put(0xdc68, 'H', start)
        put(0, 'H', cycle)
        put(0xd824, '2H', masked, seed)   # 1E3B7, 1E3CC
        put(0xdbcd, 'BHH', 0x80, 0, 0x60)
        put(0x3821, 'H', 0)
        put(0xcee8, '2B', 0, 0)
        put(0x4854, 'H', ROWS)
        put(0x2, 'H', 0)
        write(PAGE, bytes(64000))
        write(FRONT, bytes(64000))
        reg(r.UC_X86_REG_CS, CS >> 4)
        for seg in ('DS', 'ES', 'SS'):
            reg(getattr(r, 'UC_X86_REG_' + seg), SEG)
        reg(r.UC_X86_REG_SP, 0xfff0)
        write(DS + 0xfff0, pack('<H', 0x061b))   # 10592's caller is 10580..1061B
        reg(r.UC_X86_REG_EFLAGS, 0x202)
        reg(r.UC_X86_REG_IP, 0x0592)
        stopped = run(cpu, stops)
        if failures:
            raise ValueError(failures[0])
        if stopped is None:
            raise RuntimeError(f'10592 stopped at {get(r.UC_X86_REG_CS):X}:{get(r.UC_X86_REG_IP):X}')
        # 1059F jumps to 10580 at the FFFFh; 105FD ends at 1061B.
        expected = 0 if stopped == 0x10580 else 1
        compare(b'E', 'BHHHBHBH', (expected, word(0xce7a), word(0x4854), word(0), byte(0xcee8),
                                   word(2), byte(0xcee9), state['calls']))
        waits += now()
    films = play_films(exe, driver, take)
    if trace.read(1):
        raise ValueError('probe wrote extra bytes')
    return len(SCENARIOS), waits, films


def play_films(exe, driver, take):
    """10580 over the real rows from CS:0337h, the films streamed from
    DUNE.DAT, to 1059F's jump back at the FFFFh written over CS:03AFh,
    or to 1061B after Enter; then 10309 from 1030Bh over CREDITS.HNM to
    its end or a key at 600 IRQs. Returns the IRQs compared."""
    m = Machine(exe, (EXE.parent / 'DUNE.DAT').read_bytes(), driver)
    cpu = m.cpu
    write, read, reg, get = cpu.mem_write, cpu.mem_read, cpu.reg_write, cpu.reg_read

    def put(at, fmt, *values):
        write(DS + at, pack('<' + fmt, *values))

    def word(at):
        return unpack('<H', read(DS + at, 2))[0]

    def byte(at):
        return read(DS + at, 1)[0]

    dac = bytearray(768)
    sound = {'queue': [], 'at': 0, 'samples': 0}
    state = {}
    failures = []

    def now():
        return (word(0xce7a) - state['start']) & 0xffff

    def screen():
        return crc32(bytes(read(FILM_FRONT, 64000)) + bytes(dac))

    def compare(tag, fmt, values):
        got = take(1)
        if got != tag:
            raise ValueError(f'films {state["id"]} tick {now()}: C at {got!r}, DOS at {tag!r}')
        native = unpack('<' + fmt, take(len(pack('<' + fmt, *values))))
        if native != tuple(values):
            raise ValueError(f'films {state["id"]} {tag.decode()} tick {now()}: '
                             f'DOS {values} C {native}')

    def play_sound():
        """Port: the sound driver plays 10000/180 samples an IRQ 0 from
        the blocks 3991h started and 39A1h queued, clearing each one's
        busy byte [SI+6] as it ends."""
        sound['samples'] += 10000
        n, sound['samples'] = divmod(sound['samples'], 180)
        queue = sound['queue']
        while queue:
            left = word(queue[0] + 4) - sound['at']
            if n < left:
                sound['at'] += n
                return
            n -= left
            put(queue[0] + 6, 'B', 0)
            queue.pop(0)
            sound['at'] = 0

    def irq(uc):
        here = (get(r.UC_X86_REG_CS), get(r.UC_X86_REG_IP))
        if state.get('resume') == here:
            state['resume'] = None
            return
        try:
            compare(b'F', 'HHHBI', (word(0xce7a), word(0x4854) if state['rows'] else 0, word(0xdbe8), byte(0xcee8),
                                    screen()))
        except ValueError as error:
            failures.append(str(error))
            uc.emu_stop()
            return
        put(0xce7a, 'H', (word(0xce7a) + 1) & 0xffff)
        if state['key'] and now() == state['key']:
            put(0xcee8, 'B', 0x1c)
        put(0xf60e, 'H', 0)
        play_sound()
        state['irqs'] += 1
        sp = (get(r.UC_X86_REG_SP) - 6) & 0xffff
        ss = get(r.UC_X86_REG_SS) << 4
        write(ss + sp, pack('<3H', here[1], here[0], get(r.UC_X86_REG_EFLAGS)))
        reg(r.UC_X86_REG_SP, sp)
        state['resume'] = here
        reg(r.UC_X86_REG_CS, ISR_SEG)
        reg(r.UC_X86_REG_IP, ISR - (ISR_SEG << 4))

    def head(uc, address, size, user):
        irq(uc)

    def voice(uc, address, size, user):
        if not get(r.UC_X86_REG_EFLAGS) & 1 or state.get('resume'):
            irq(uc)

    def pending(uc, address, size, user):
        if word(0xce7a) == get(r.UC_X86_REG_BX) or state.get('resume'):
            irq(uc)

    dissolve = [0]

    def window(uc, address, size, user):
        dissolve[0] = address in (0x1c124, 0x1c102)

    def spin(uc, address, size, user):
        if dissolve[0] and (get(r.UC_X86_REG_EFLAGS) & 1 or state.get('resume')):
            irq(uc)

    def output(uc, address, size, user):
        start = 3 * get(r.UC_X86_REG_BX)
        n = 3 * get(r.UC_X86_REG_CX)
        dac[start:start + n] = read(VGA + get(r.UC_X86_REG_DX), n)

    def start_sound(uc, address, size, user):
        sound['queue'] = [get(r.UC_X86_REG_SI)]
        sound['at'] = 0

    def stop_sound(uc, address, size, user):
        sound['queue'] = []
        sound['at'] = 0

    def queue_sound(uc, address, size, user):
        if len(sound['queue']) < 8:
            sound['queue'].append(get(r.UC_X86_REG_SI))

    for address in (0x1de48,) + FILM_HEADS:
        cpu.hook_add(UC_HOOK_CODE, head, begin=address, end=address)
    cpu.hook_add(UC_HOOK_CODE, voice, begin=0x1de04, end=0x1de04)
    cpu.hook_add(UC_HOOK_CODE, pending, begin=0x1ddda, end=0x1ddda)
    for address in (0x1c124, 0x1c129, 0x1c102, 0x1c106):
        cpu.hook_add(UC_HOOK_CODE, window, begin=address, end=address)
    for address in (0x2582, 0x256c):
        cpu.hook_add(UC_HOOK_CODE, spin, begin=VGA + address, end=VGA + address)
    cpu.hook_add(UC_HOOK_CODE, output, begin=VGA + 0xb68, end=VGA + 0xb68)
    for address, hook in ((0x500, start_sound), (0x501, stop_sound), (0x502, queue_sound)):
        cpu.hook_add(UC_HOOK_CODE, hook, begin=address, end=address)

    passes = []

    def entry(uc, address, size, user):
        passes.append(address)
        if address == 0x1061b or len(passes) > 1:
            uc.emu_stop()
    cpu.hook_add(UC_HOOK_CODE, entry, begin=0x10580, end=0x10580)
    cpu.hook_add(UC_HOOK_CODE, entry, begin=0x1061b, end=0x1061b)

    def prepare(tag, key):
        if take(1)[0] != tag:
            raise ValueError(f'probe is not at films {tag - 0x10:X}')
        start, cycle, seed, masked = unpack('<4H', take(8))
        m.reset(bytes(2))
        for a in STUBBED:
            if a != 0x1ac14:
                write(a, b'\xc3')
        write(VGA + 0xb68, b'\xc3')
        write(VGA + 0x5bf, bytes(768))
        dac[:] = bytes(768)
        put(0x3991, '2H', 0x500, 0)
        put(0x3995, '2H', 0x501, 0)
        put(0x39a1, '2H', 0x502, 0)
        for k in range(6):
            write(STUBS + 0x20 * k, stub(k))
            put(0x3971 + 4 * k, '2H', 0xf700 + 0x20 * k, SEG)
        head_code = bytes.fromhex('60 1e 06 b8') + pack('<H', SEG) + bytes.fromhex('8e d8 8e c0')
        call = (0xba - (ISR - (ISR_SEG << 4) + len(head_code) + 3)) & 0xffff
        write(ISR, head_code + b'\xe8' + pack('<H', call) + bytes.fromhex('07 1f 61 cf'))
        write(CS + ROWS, b'\xff\xff')
        put(0x227d, 'B', 1)
        put(0x2943, 'B', byte(0x2943) | 0x10)
        write(DS + 0x2942, bytes(((byte(0x2942) | 0x40) & 0x7f,)))
        put(0xce9a, 'B', 0)
        put(0x4, '2B', 1, 0)
        put(0xdc66, 'H', 0)
        put(0xdc6a, 'H', 0)
        put(0xdbc8, 'H', 0x101)
        put(0xceeb, 'B', 0)
        put(0xce7a, 'H', start)
        put(0xdc68, 'H', start)
        put(0, 'H', cycle)
        put(0xd824, '2H', masked, seed)
        put(0xdbcd, 'BHH', 0, 0, 0x60)
        put(0x3821, 'H', 0)
        put(0x39b7, '2H', 0, FILM_ARENA + (word(0xd820) + 15 >> 4))   # past the DBBC index
        put(0xce68, 'H', 0xf000)
        put(0xcee8, '2B', 0, 0)
        put(0x2, 'H', 0)
        write(FILM_FRONT, bytes(64000))
        write(FILM_BACK, bytes(64000))
        state.update(id=tag - 0x10, key=key, start=start, irqs=0, resume=None)
        passes.clear()
        reg(r.UC_X86_REG_CS, CS >> 4)
        for seg in ('DS', 'ES', 'SS'):
            reg(getattr(r, 'UC_X86_REG_' + seg), SEG)
        reg(r.UC_X86_REG_SP, 0xfff0)
        write(DS + 0xfff0, pack('<H', 0xf400))
        reg(r.UC_X86_REG_EFLAGS, 0x202)

    def finish(expected):
        if failures:
            raise ValueError(failures[0])
        compare(b'E', 'BHHHBHBIH', (expected, word(0xce7a), word(0x4854) if state['rows'] else 0,
                                    word(0), byte(0xcee8), word(2), byte(0xcee9), screen(),
                                    unpack('<H', read(VGA + 0x1a3, 2))[0] // 320))   # 10579's 3939h origin
        return state['irqs']

    irqs = 0
    state['rows'] = True
    for id, key in enumerate(FILM_KEYS):
        prepare(0x10 + id, key)
        cpu.emu_start(0x10580, 0x100000, count=2000000000)
        stopped = passes[-1] if len(passes) > 1 else None
        if stopped is None and not failures:
            raise RuntimeError(f'10580 stopped at {get(r.UC_X86_REG_CS):X}:{get(r.UC_X86_REG_IP):X}')
        irqs += finish(0 if stopped == 0x10580 else 1)
    state['rows'] = False
    for id, key in enumerate(CREDITS_KEYS):
        prepare(0x20 + id, key)
        write(0x1ad50, exe[512 + 0xad50:512 + 0xad57])   # 1AD50 starts the credits song
        cpu.emu_start(0x1030b, CS + 0xf400, count=2000000000)
        if not failures and get(r.UC_X86_REG_IP) != 0xf400:
            raise RuntimeError(f'10309 stopped at {get(r.UC_X86_REG_CS):X}:{get(r.UC_X86_REG_IP):X}')
        irqs += finish(get(r.UC_X86_REG_EFLAGS) & 1)
    return irqs


def run(cpu, stops):
    """Emulate until one of STOPS, returning it, or None."""
    reached = []

    def stop(uc, address, size, user):
        reached.append(address)
        uc.emu_stop()
    hooks = [cpu.hook_add(UC_HOOK_CODE, stop, begin=a, end=a) for a in stops]
    try:
        cpu.emu_start(0x10592, 0x100000, count=200000000)
    finally:
        for h in hooks:
            cpu.hook_del(h)
    return reached[0] if reached else None


if __name__ == '__main__':
    count, ticks, films = check(sys.argv[1] if len(sys.argv) > 1 else 'build/Release/montage_probe.exe')
    print(f'Matched DOS 10592 through 10580 or 1061B in {count} scenarios, every IRQ 0 wait '
          f'over {ticks:,} ticks against play_rows; 10580 over the opening rows 0337h..03A3h '
          f'with their films and 10309 with CREDITS.HNM at {films:,} IRQs against '
          f'montage_pass and intro_credits')
