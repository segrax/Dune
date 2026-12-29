"""Run the CD 1D815 game_event_loop on the scripts of tools/eventloop_probe.c.

Each case runs DOS from 1D815 (or the 1D820 back edge) unstubbed but
for the hardware: int 33h function 3 gives the step's pointer and
buttons, CE7A stands at the step's tick, and the DNVGA cursor erase and
draw 38C5/38C1 return at once. At each further 1D820 the next step's
tick, sample, fire keys, keypad keys CEC8.., Ctrl CE9E and P CE9A/CE80
go in; the case stops at the 1D820 after the last step. A 1DE7B pause
takes the case's keys one at a time where it would wait: at 1DED6
while P is held (FFh lets it go) and at 1DEE0 while CEE8 is empty. The near handlers the passes reach are logged and skipped:
the calls at 1D88F [si], 1D8AB 11707, 1D8D4 [si+0A], 1D911 [si+2],
1D93E [di+0C] and 1D955 [si+6], and the 19215 tails 1923D [si+4],
19259 1945B, 1927E 13F15 and 19282 142E9 return as their handler would.
The log (step, handler, and AL for the calls that pass DC35) and DS,
the session, the front page, the DAC, the loop's fields and the random
states after the script must match the native. A case on the map runs
15A1A from the native's state before it and keeps the lists it builds."""
from pathlib import Path
from struct import pack, unpack
from subprocess import Popen, PIPE
import sys

from unicorn import UC_HOOK_CODE
from unicorn import x86_const as r
from check_r3map import Machine, DS, VGA, FRONT, SESSION, put_state, compare, take

LOOP, PASS = 0x1d815, 0x1d820
# Call site: (register of the record, displacement, length, AL is DC35).
CALLS = {0x1d88f: ('SI', 0, 2, False), 0x1d8ab: (None, 0x1707, 3, False),
         0x1d8d4: ('SI', 0xa, 3, True), 0x1d911: ('SI', 2, 3, True),
         0x1d93e: ('DI', 0xc, 3, True), 0x1d955: ('SI', 6, 3, True)}
TAILS = {0x1923d: ('SI', 4), 0x19259: (None, 0x945b), 0x1927e: (None, 0x3f15),
         0x19282: (None, 0x42e9)}
# The native record of eventloop_probe.c put_runtime, in DS addresses.
FIELDS = ((0xce7a, 2), (0xdc34, 2), (0xdc36, 2), (0xdc38, 2), (0xdc62, 2), (0xdc64, 2),
          (0xdc5c, 2), (0xdc5e, 2), (0xdc60, 2), (0xdc5a, 2), (0xdce4, 5), (0xce9d, 1),
          (0xce9e, 1), (0xcee8, 1), (0xceba, 1), (0xcee6, 1), (0xdc57, 1), (0xdc42, 2),
          (0xdc44, 2), (0xdc46, 1), (0x2582, 2), (0xdc4a, 6), (0xdcf1, 1), (0xdd02, 1),
          (0xdc66, 0x7e), (0xdc50, 7), (0xcec8, 13), (0xce9a, 1), (0xce80, 1))
RECORD = sum(n for _, n in FIELDS)
FULL = 0x188  # the session 46D6..485D
STATE = 0x3cbc + FULL + 64000 + 768 + RECORD + 6
STEP = 13
PAUSE_RELEASE, PAUSE_KEY = 0x1ded6, 0x1dee0
BANK, WIDTHS = 0x47ac, 0x47a0
# 38C1 draws the cursor and 38C5 erases it: slots 3 and 4 of 38B5.
CURSOR_SLOTS = (0x38c1, 0x38c5)


class Loop(Machine):
    """The machine with CE7A held at the script's tick."""

    def __init__(self):
        self.frozen = False
        super().__init__()
        self.frozen = True
        self.memory = bytes(self.read(0, 0x100000))
        self.mouse = (0, 0, 0)
        cpu = self.cpu
        for at in CALLS:
            cpu.hook_add(UC_HOOK_CODE, self.near, begin=at, end=at)
        for at in TAILS:
            cpu.hook_add(UC_HOOK_CODE, self.tail, begin=at, end=at)
        cpu.hook_add(UC_HOOK_CODE, self.back_edge, begin=PASS, end=PASS)
        cpu.hook_add(UC_HOOK_CODE, self.pause_wait, begin=PAUSE_RELEASE, end=PAUSE_RELEASE)
        cpu.hook_add(UC_HOOK_CODE, self.pause_wait, begin=PAUSE_KEY, end=PAUSE_KEY)

    def tick(self, uc, access, address, size, value, data):
        if not self.frozen:
            super().tick(uc, access, address, size, value, data)

    def interrupt(self, uc, number, user):
        if number == 0x33 and uc.reg_read(r.UC_X86_REG_AX) == 3:
            x, y, buttons = self.mouse
            shift = self.read(DS + 0x2580, 2)
            uc.reg_write(r.UC_X86_REG_CX, (x << shift[0]) & 0xffff)
            uc.reg_write(r.UC_X86_REG_DX, (y << shift[1]) & 0xffff)
            uc.reg_write(r.UC_X86_REG_BX, buttons)
            return
        super().interrupt(uc, number, user)

    def reg(self, name):
        return self.cpu.reg_read(getattr(r, 'UC_X86_REG_' + name))

    def target(self, base, offset):
        return offset if base is None else self.word((self.reg(base) + offset) & 0xffff)

    def near(self, uc, address, size, data):
        base, offset, length, buttons = CALLS[address]
        al = self.reg('AX') & 255 if buttons else None
        self.log.append((self.step, self.target(base, offset), al))
        uc.reg_write(r.UC_X86_REG_IP, (address + length - 0x10000) & 0xffff)

    def tail(self, uc, address, size, data):
        base, offset = TAILS[address]
        self.log.append((self.step, self.target(base, offset), None))
        sp = self.reg('SP')
        uc.reg_write(r.UC_X86_REG_IP, self.word_ss(sp))
        uc.reg_write(r.UC_X86_REG_SP, (sp + 2) & 0xffff)

    def word_ss(self, sp):
        return unpack('<H', self.read((self.reg('SS') << 4) + sp, 2))[0]

    def back_edge(self, uc, address, size, data):
        self.passes += 1
        if self.passes > len(self.steps):
            uc.emu_stop()
            return
        if self.passes > 1:
            self.step = self.passes - 1
            self.feed(self.steps[self.step])

    def pause_wait(self, uc, address, size, data):
        held = self.read(DS + (0xce9a if address == PAUSE_RELEASE else 0xcee8), 1)[0]
        if bool(held) != (address == PAUSE_RELEASE):
            return
        if not self.keys:
            raise RuntimeError(f'{address:X} waits past the pause keys')
        key, self.keys = self.keys[0], self.keys[1:]
        if key == 0xff:
            self.write(DS + 0xce9a, b'\0')
        else:
            self.write(DS + 0xcee8, bytes([key]))

    def feed(self, step):
        tick, x, y, buttons, space, enter, keys, ctrl, pause = step
        self.write(DS + 0xce7a, pack('<H', tick))
        self.write(DS + 0xcec8, bytes(0xff if keys >> i & 1 else 0 for i in range(13)))
        self.write(DS + 0xce9e, bytes([0xff if ctrl else 0]))
        self.write(DS + 0xce9a, bytes([0xff if pause & 1 else 0]))
        self.write(DS + 0xce80, bytes([0xff if pause & 2 else 0]))
        self.write(DS + 0xceba, bytes([space]))
        self.write(DS + 0xce9d, bytes([enter]))
        self.mouse = (x, y, buttons)

    def run(self, entry, steps, keys):
        self.steps, self.passes, self.step, self.log = steps, 0, 0, []
        self.keys = keys
        self.feed(steps[0])
        cpu = self.cpu
        cpu.reg_write(r.UC_X86_REG_CS, 0x1000)
        for name in ('DS', 'ES', 'SS'):
            cpu.reg_write(getattr(r, 'UC_X86_REG_' + name), DS >> 4)
        cpu.reg_write(r.UC_X86_REG_SP, 0xfff0)
        cpu.emu_start(entry, 0xfffff, count=50000000)
        at = (self.reg('CS') << 4) + self.reg('IP')
        if at != PASS or self.passes != len(steps) + 1:
            raise RuntimeError(f'{entry:X} stopped at {at:X} after {self.passes} passes')
        if self.keys:
            raise RuntimeError(f'{entry:X} left the pause keys {self.keys.hex()}')


def load(m, state):
    put_state(m, state[:0x3cbc + SESSION] + state[0x3cbc + FULL:0x3cbc + FULL + 64768])
    m.write(DS + 0x46d6 + SESSION, state[0x3cbc + SESSION:0x3cbc + FULL])
    # 47AC, the far pointer of the command phrases 100D1 loaded, which
    # the native keeps elsewhere.
    m.write(DS + BANK, m.memory[DS + BANK:DS + BANK + 4])
    at = 0x3cbc + FULL + 64768
    for address, n in FIELDS:
        m.write(DS + address, state[at:at + n])
        at += n
    m.write(DS + 0xd824, state[at:at + 6])
    if m.read(DS + 0x2942, 1)[0] & 0xc0:
        raise ValueError('2942 asks for the joystick or no mouse')
    # 2580/2581, the shifts of the mouse coordinates the driver setup
    # leaves, are the image's FFh: the sample stands unshifted.
    m.write(DS + 0x2580, b'\0\0')
    # DC3A..DC41, the pointer's bounds 1DB14 sets with the driver's.
    m.write(DS + 0xdc3a, pack('<4H', 0, 319, 0, 199))
    # CEDB..CEE7, the scan codes 5Ah..66h the 1DF56 loop reads with the
    # keypad's at [SI+12h], which IRQ 1 never sets; DC48, the keypad's
    # motion table 271C that 1E644 puts there.
    m.write(DS + 0xcedb, bytes(13))
    m.write(DS + 0xdc48, pack('<H', 0x271c))
    for at in CURSOR_SLOTS:
        m.write(DS + at, pack('<HH', 0, VGA >> 4))


def map_lists(m, room):
    """The lists 15A1A builds past DS:3CBB, which the 1E0A2 and 1E0DB
    aim reads: the sprites 3CBE (a count word, 11h bytes each) and the
    markers A5C0 (6 bytes each to a zero word), and DC58, the cursor
    rectangle 46E3 of 15ADC, which 1DC6A reads: the native keeps both
    in map.c."""
    load(m, room)
    m.frozen = False
    m.call(0x15a1a)
    m.frozen = True
    count = m.word(0x3cbe)
    end = 0xa5c0
    while m.word(end):
        end += 6
    return ((0x3cbe, bytes(m.read(DS + 0x3cbe, 2 + 0x11 * count))),
            (0xa5c0, bytes(m.read(DS + 0xa5c0, end + 2 - 0xa5c0))),
            (0xdc58, bytes(m.read(DS + 0xdc58, 2))), (0x46e3, bytes(m.read(DS + 0x46e3, 8))))


def check_after(m, label, state):
    m.write(DS + 0x2580, state[0x2580:0x2582])
    m.write(DS + BANK, state[0x3cbc + BANK - 0x46d6:0x3cbc + BANK - 0x46d6 + 4])
    # 47A0, the width table pointer 1D068 leaves, is the text engine's.
    m.write(DS + WIDTHS, state[0x3cbc + WIDTHS - 0x46d6:0x3cbc + WIDTHS - 0x46d6 + 2])
    # 2582, the cursor of 1DC2F, which the record holds; the native's DS
    # keeps the image's.
    cursor = bytes(m.read(DS + 0x2582, 2))
    m.write(DS + 0x2582, state[0x2582:0x2584])
    compare(m, label, state[:0x3cbc + SESSION] + state[0x3cbc + FULL:0x3cbc + FULL + 64768],
            {FRONT: None})
    m.write(DS + 0x2582, cursor)
    parts = [('session', 0x46d6 + SESSION, state[0x3cbc + SESSION:0x3cbc + FULL])]
    at = 0x3cbc + FULL + 64768
    for address, n in FIELDS:
        parts.append((f'{address:04X}', address, state[at:at + n]))
        at += n
    parts.append(('random', 0xd824, state[at:at + 6]))
    for name, address, c in parts:
        dos = bytes(m.read(DS + address, len(c)))
        if dos != c:
            i = next(i for i in range(len(c)) if dos[i] != c[i])
            raise ValueError(f'{label}: {name}+{i:X} DOS {dos[i]:02X} C {c[i]:02X}')


def check(probe):
    m = Loop()
    trace = Popen([str(Path(probe).resolve())], stdout=PIPE).stdout
    cases = steps_run = calls = pauses = maps = 0
    handlers = set()
    while True:
        entry = take(trace, 1)[0]
        if not entry:
            break
        lists = map_lists(m, take(trace, STATE)) if entry & 4 else None
        entry &= 3
        n = take(trace, 1)[0]
        before = take(trace, STATE)
        steps = [unpack('<HhhBBBHBB', take(trace, STEP)) for _ in range(n)]
        keys = take(trace, 4).split(b'\0')[0]
        after = take(trace, STATE)
        native = [unpack('<BHB', take(trace, 4)) for _ in range(take(trace, 1)[0])]
        label = f'case {cases} at {LOOP if entry == 1 else PASS:X}'
        load(m, before)
        if lists:
            for address, data in lists:
                m.write(DS + address, data)
            maps += 1
        m.run(LOOP if entry == 1 else PASS, steps, keys)
        if lists:
            # The native's 46E3, which stands unused in its session.
            m.write(DS + 0x46e3, before[0x3cbc + 0xd:0x3cbc + 0x15])
        dos = m.log
        if len(dos) != len(native) or any(
                d[:2] != c[:2] or (d[2] is not None and d[2] != c[2]) for d, c in zip(dos, native)):
            show = lambda log: ' '.join(f'{s}:{h:04X}' + ('' if b is None else f'/{b}')
                                        for s, h, b in log)
            raise ValueError(f'{label}: DOS {show(dos)} C {show(native)}')
        check_after(m, label, after)
        cases += 1
        steps_run += n
        pauses += bool(keys)
        calls += len(dos)
        handlers.update(h for _, h, _ in dos)
    print(f'Matched the 1D815 event loop on {cases} scripts: {steps_run} passes, '
          f'{calls} handler dispatches of {len(handlers)} handlers, {pauses} pauses, '
          f'{maps} on the map')


if __name__ == '__main__':
    check(sys.argv[1])
