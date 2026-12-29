"""Compare the strategy map entry chains of tools/r3map_probe.c with the CD code."""
from hashlib import sha256
from io import BytesIO
from pathlib import Path
from struct import pack, unpack
from subprocess import check_output
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE, UC_HOOK_INTR, UC_HOOK_MEM_READ
from unicorn import x86_const as r
from check_save import DIGEST, EXE
from check_stream import archive_member

CS, SEG = 0x10000, 0x1f4b
DS = SEG << 4
SAVED, VGA, BACK, FRONT, ARENA, LIMIT = 0xb0000, 0xc0000, 0xd0000, 0xe0000, 0x3000, 0xa000
RETURN = 0xfffe  # DS:0B4E data; 1F400 is code
CARRY = 1
# The CE7A spins: 1E393 wait_ticks, 1E3A5, and the DNVGA waits for 5, 6
# and 3 ticks. Each of their reads is one IRQ 0, as the native wait_irq.
SPINS = (0x1e393, 0x1e3a5, VGA + 0x2545, VGA + 0x2564, VGA + 0x257a)
# Calls whose waits the native leaves to the window: 1554A, the inset
# zoom 1C0E8 AL=6 (map_inset_zoom_tick), and the panel effects of 17B0F
# and 17B2B (map_popup_tick). 17B32 jumps to 1C0E8, so its window lasts
# until the call under test returns.
# 1BC0C at its jmp to 1C22F, with the flag's corner and header.
FLAG = 0x1bc1c
# 1B908, after each 1C4DD present of the 1B8F3 opening slide.
SLID = 0x1b908
WINDOW = ((0x1554a, 0x1554d), (0x17b17, 0x17b1a), (0x17b32, None))


class Machine:
    def __init__(self):
        exe = EXE.read_bytes()
        if sha256(exe).hexdigest() != DIGEST:
            raise ValueError('Expected DNCDPRG.EXE CD 3.7')
        self.dat = (EXE.parent / 'DUNE.DAT').read_bytes()
        cpu = self.cpu = Uc(UC_ARCH_X86, UC_MODE_16)
        cpu.mem_map(0, 0x100000)
        self.write, self.read = cpu.mem_write, cpu.mem_read
        self.write(CS, exe[512:])
        # The 20 MZ relocations, for a load segment of 1000h.
        for i in range(unpack('<H', exe[6:8])[0]):
            offset, segment = unpack('<HH', exe[0x1e + 4 * i:0x22 + 4 * i])
            at = CS + segment * 16 + offset
            self.write(at, pack('<H', (unpack('<H', self.read(at, 2))[0] + (CS >> 4)) & 0xffff))
        self.pos = 0
        self.clock = False
        self.spins_only = False
        # Further spin addresses a check adds, as check_picker's 1E37B.
        self.spins = ()
        self.window = False
        for call, back in WINDOW:
            cpu.hook_add(UC_HOOK_CODE, lambda *_: setattr(self, 'window', True), begin=call, end=call)
            if back is not None:
                cpu.hook_add(UC_HOOK_CODE, lambda *_: setattr(self, 'window', False), begin=back, end=back)
        cpu.hook_add(UC_HOOK_INTR, self.interrupt)
        self.flag = None
        cpu.hook_add(UC_HOOK_CODE, self.flagged, begin=FLAG, end=FLAG)
        # 1B8F3's steps: after each 1B905 present, view 1470 of the front
        # page against the frame the native present hook wrote.
        self.slides, self.opened = None, 0
        cpu.hook_add(UC_HOOK_CODE, self.slid, begin=SLID, end=SLID)
        cpu.hook_add(UC_HOOK_CODE, self.opening, begin=0x1b8f3, end=0x1b8f3)
        # 1BC77, where 1BC64 publishes a point of the disc.
        self.hit = 0
        cpu.hook_add(UC_HOOK_CODE, lambda *_: setattr(self, 'hit', self.hit + 1),
                     begin=0x1bc77, end=0x1bc77)
        # 1B827 draw_globe_screen, which 1B8C6 runs through 1C108 (BP).
        self.drawn = 0
        cpu.hook_add(UC_HOOK_CODE, lambda *_: setattr(self, 'drawn', self.drawn + 1),
                     begin=0x1b827, end=0x1b827)
        cpu.hook_add(UC_HOOK_MEM_READ, self.tick, begin=DS + 0xce7a, end=DS + 0xce7b)
        self.write(DS + 0x39b7, pack('<HH', 0, ARENA))
        self.write(DS + 0xce68, pack('<H', LIMIT))
        self.call(0x1e675)
        self.write(VGA + 0x100, archive_member(self.dat, b'DNVGA.HSQ'))
        self.write(VGA + 0x1a1, b'\0')
        self.drivers()
        self.write(DS + 0xdbd6, pack('<5H', BACK >> 4, FRONT >> 4, BACK >> 4, 0, SAVED >> 4))
        self.write(DS + 0xd834, pack('<4H', 0, 0, 320, 200))
        self.call(0x100d1)
        self.drivers()
        self.memory = bytes(self.read(0, 0x100000))

    def flagged(self, uc, address, size, data):
        """The flag 1BC0C draws, from its corner DX,BX and the header
        ES:SI of icon 36h."""
        get = uc.reg_read
        at = (get(r.UC_X86_REG_ES) << 4) + get(r.UC_X86_REG_SI)
        x, y = get(r.UC_X86_REG_DX), get(r.UC_X86_REG_BX)
        width = unpack('<H', self.read(at, 2))[0] & 0x1ff
        self.flag = (x, y, x + width, y + self.read(at + 2, 1)[0])

    def opening(self, uc, address, size, data):
        self.opened += self.slides is not None

    def slid(self, uc, address, size, data):
        if self.slides is None:
            return
        if not self.slides:
            raise ValueError('1B8F3 presented more than seven slide frames')
        dos, c = bytes(self.read(FRONT, 320 * 152)), self.slides.pop(0)
        if dos != c:
            i = next(i for i in range(len(c)) if dos[i] != c[i])
            raise ValueError(f'1B8F3 slide {6 - len(self.slides)} ({i % 320},{i // 320}) '
                             f'DOS {dos[i]:02X} C {c[i]:02X}')

    def drivers(self):
        """The DNVGA table, and a retf at VGA:0000 for the sound and music
        slots 3979..39B4 the loader leaves without a segment."""
        for i in range(48):
            self.write(DS + 0x38b5 + 4 * i, pack('<HH', 0x100 + 3 * i, VGA >> 4))
        self.write(VGA, b'\xcb')
        for at in range(0x3979, 0x39b5, 4):
            self.write(DS + at, pack('<HH', 0, VGA >> 4))

    def load(self, image):
        """Native DS:0000..3CBB. The loader's fields stay: the current
        sheet 2784, 2943, the archive name and sound slots 37F0..382F, the
        driver table and the arena 39B7. 2788 is the native's: the clock
        runs in game, where the loader holds it."""
        keep = [(at, bytes(self.read(DS + at, n))) for at, n in
                ((0x2784, 2), (0x2943, 1), (0x37f0, 0x40), (0x38b5, 0x106))]
        self.write(DS, image)
        for at, data in keep:
            self.write(DS + at, data)

    def tick(self, uc, access, address, size, value, data):
        """The timer CE7A advances on every read, or with SPINS_ONLY on
        the spins' reads only: one tick per wait, as 1D9D2 sees it."""
        at = (uc.reg_read(r.UC_X86_REG_CS) << 4) + uc.reg_read(r.UC_X86_REG_IP)
        spin = at in SPINS or at in self.spins
        if self.spins_only and not spin:
            return
        uc.mem_write(DS + 0xce7a, pack('<H', (self.word(0xce7a) + 1) & 0xffff))
        if self.clock and not self.window and spin:
            self.irq()

    def irq(self):
        """The phase countdown of IRQ 0, 1EF84..1EF9B."""
        if self.read(DS + 0x2788, 1)[0]:
            return
        remaining = self.word(0x46db) - 1
        if remaining < 0:
            remaining = self.word(0x146e)
            self.write(DS + 2, pack('<H', (self.word(2) + 1) & 0xffff))
            self.write(DS + 0x46dd, bytes([(self.read(DS + 0x46dd, 1)[0] + 1) & 255]))
        self.write(DS + 0x46db, pack('<H', remaining))

    def flags(self, carry):
        f = self.cpu.reg_read(r.UC_X86_REG_EFLAGS)
        self.cpu.reg_write(r.UC_X86_REG_EFLAGS, f | CARRY if carry else f & ~CARRY)

    def interrupt(self, uc, number, user):
        get, reg = uc.reg_read, uc.reg_write
        if number == 0x33:  # the mouse driver: no buttons
            if get(r.UC_X86_REG_AX) == 3:
                reg(r.UC_X86_REG_BX, 0)
            return
        if number != 0x21:
            raise RuntimeError(f'INT {number:X} at {get(r.UC_X86_REG_IP):X}')
        ax = get(r.UC_X86_REG_AX)
        ah, al = ax >> 8, ax & 255
        if ah == 0x3d:
            at = (get(r.UC_X86_REG_DS) << 4) + get(r.UC_X86_REG_DX)
            found = bytes(self.read(at, 9)).lower() == b'dune.dat\0'
            reg(r.UC_X86_REG_AX, 5 if found else 2)
            self.flags(not found)
        elif ah == 0x3e:
            self.flags(False)
        elif ah == 0x42:
            offset = get(r.UC_X86_REG_CX) << 16 | get(r.UC_X86_REG_DX)
            self.pos = offset + (len(self.dat) if al == 2 else self.pos if al == 1 else 0)
            reg(r.UC_X86_REG_AX, self.pos & 0xffff)
            reg(r.UC_X86_REG_DX, self.pos >> 16)
            self.flags(False)
        elif ah == 0x3f:
            chunk = self.dat[self.pos:self.pos + get(r.UC_X86_REG_CX)]
            self.write((get(r.UC_X86_REG_DS) << 4) + get(r.UC_X86_REG_DX), chunk)
            self.pos += len(chunk)
            reg(r.UC_X86_REG_AX, len(chunk))
            self.flags(False)
        else:
            raise RuntimeError(f'INT 21h AH={ah:X}')

    def call(self, addr, until=CS + RETURN, count=50000000, **regs):
        cpu = self.cpu
        cpu.reg_write(r.UC_X86_REG_CS, CS >> 4)
        for name in ('DS', 'ES', 'SS'):
            cpu.reg_write(getattr(r, 'UC_X86_REG_' + name), SEG)
        for name, value in regs.items():
            cpu.reg_write(getattr(r, 'UC_X86_REG_' + name.upper()), value & 0xffff)
        cpu.reg_write(r.UC_X86_REG_SP, 0xfff0)
        self.write(DS + 0xfff0, pack('<H', RETURN))
        self.window = False
        cpu.emu_start(addr, until, count=count)
        at = (cpu.reg_read(r.UC_X86_REG_CS) << 4) + cpu.reg_read(r.UC_X86_REG_IP)
        if at != until:
            raise RuntimeError(f'{addr:X} stopped at {at:X}')

    def word(self, offset):
        return unpack('<H', self.read(DS + offset, 2))[0]


SESSION = 0x50  # DS:46D6..4725
STATE = 0x3cbc + SESSION + 64000 + 768
# Loader and text engine fields: the current sheet 2784 and its draw
# order 2786 (a map.c function), the phrase pointer 2518, 2943,
# 37F0..382F and the driver table and arena 38B5..39BA.
MASK = ((0x2518, 2), (0x2784, 4), (0x2943, 1), (0x37f0, 0x40), (0x38b5, 0x106))


def take(trace, n):
    data = trace.read(n)
    if len(data) != n:
        raise ValueError('incomplete native trace')
    return data


def put_state(m, state):
    m.write(0, m.memory)
    m.load(state[:0x3cbc])
    session = state[0x3cbc:0x3cbc + SESSION]
    # 46E3..46EA, the map frame, is DOS-only.
    m.write(DS + 0x46d6, session[:0xd])
    m.write(DS + 0x46eb, session[0x15:])
    page = state[0x3cbc + SESSION:0x3cbc + SESSION + 64000]
    for at in (BACK, FRONT, SAVED):
        m.write(at, page)
    m.write(VGA + 0x5bf, state[-768:])


def compare(m, label, state, pages):
    """PAGES maps a page to the rectangle the native page holds over it."""
    ds = bytearray(m.read(DS, 0x3cbc))
    native = bytearray(state[:0x3cbc])
    for at, n in MASK:
        ds[at:at + n] = native[at:at + n]
    session = bytearray(m.read(DS + 0x46d6, SESSION))
    session[0xd:0x15] = state[0x3cbc + 0xd:0x3cbc + 0x15]
    parts = [('DS', ds, native), ('session', session, state[0x3cbc:0x3cbc + SESSION])]
    for at, rect in pages.items():
        dos, c = bytearray(m.read(at, 64000)), state[0x3cbc + SESSION:0x3cbc + SESSION + 64000]
        for left, top, right, bottom in ([rect] if rect and isinstance(rect[0], int) else rect or ()):
            for y in range(top, bottom):
                dos[320 * y + left:320 * y + right] = c[320 * y + left:320 * y + right]
        parts.append((f'page {at:X}', dos, c))
    parts.append(('DAC', m.read(VGA + 0x5bf, 768), state[-768:]))
    for name, dos, c in parts:
        if bytes(dos) != bytes(c):
            i = next(i for i in range(len(c)) if dos[i] != c[i])
            where = f'({i % 320},{i // 320})' if name.startswith('page') else f'+{i:X}'
            raise ValueError(f'{label}: {name} {where} DOS {dos[i]:02X} C {c[i]:02X}')


INSTRUCTIONS = (10, 10, 191, 65)  # 15BB0 draws on the front page only
ENTRY = {2: 0x15b05, 3: 0x18850, 4: 0x15b1e, 5: 0x153f1, 6: 0x15adf, 7: 0x11c18, 8: 0x1b8c6}
# Two calls with the state between them: 15FB0 opens the popup of the
# site whose record (DI) the native left in 46F8 and 15F79 closes it
# through 15F91; 1B8C6 opens the globe and 1B96B shows its results.
PAIRS = {9: (0x15fb0, 0x15f79), 10: (0x1b8c6, 0x1b96b), 12: (0x1b8c6, 0x1bc64)}
# 18256 adds the stop DI to the prospector route, BP 2136 and BX 824D as
# 181EC leaves them, over the native inset.
ROUTE = 11
# Routine by routine: a call runs ADDRESS after the native's change
# (its first state) and compares the second, with the back page masked
# by BACK; a test compares the zero flag of ADDRESS, set when the
# native byte is 1.
STEPS = {
    # 15406 (15BEB, 15F79, 179DE, 1542F with 158E4), 182A0, 1542F at a
    # moved centre, 158FA and 182A0 again.
    20: (('call', 0x15406, None), ('test', 0x182a0), ('call', 0x1542f, None),
         ('call', 0x158fa, None), ('test', 0x182a0)),
    # 15BEB, 15BB0 (front page only) and 15BEB.
    21: (('call', 0x15beb, INSTRUCTIONS), ('call', 0x15bb0, INSTRUCTIONS),
         ('call', 0x15beb, INSTRUCTIONS)),
    22: (('call', 0x15a9a, INSTRUCTIONS),),
    23: (('call', 0x153f1, INSTRUCTIONS), ('call', 0x15a9a, INSTRUCTIONS)),
    24: (('call', 0x15adf, INSTRUCTIONS), ('call', 0x15a56, INSTRUCTIONS)),
    # The native prospector inset of op 11 as loaded state (with DBE0
    # 18E9, the report), then 182A0, 1542F at a moved centre and 182A0.
    # 1542F redraws the route, and 1D397 the command rows on the front
    # page only.
    25: (('dispatch',), ('test', 0x182a0), ('call', 0x1542f, [(0, 152, 320, 200)]),
         ('test', 0x182a0)),
}


def change(m, before, after):
    """The native change between two states, made in DOS memory."""
    for at in range(0x3cbc + SESSION):
        if before[at] != after[at]:
            m.write(DS + (at if at < 0x3cbc else at - 0x3cbc + 0x46d6), after[at:at + 1])


def check(probe):
    trace = BytesIO(check_output([Path(probe).resolve()], cwd=EXE.parents[1]))
    m = Machine()
    counts = {}
    zoomed = [0, 0]
    while (op := take(trace, 1)[0]):
        before, entered, ready = (take(trace, STATE) for _ in range(3))
        if op in STEPS:
            label = f'op {op} case {counts.get(op, 0)}'
            put_state(m, before)
            m.call(0x15a1a)
            compare(m, '15A1A ' + label, entered, {FRONT: None, BACK: INSTRUCTIONS})
            last = ready
            for kind, *rest in STEPS[op]:
                if kind == 'dispatch':
                    last = take(trace, STATE)
                    change(m, ready, last)
                    page = last[0x3cbc + SESSION:0x3cbc + SESSION + 64000]
                    for at in (BACK, FRONT, SAVED):
                        m.write(at, page)
                    m.write(VGA + 0x5bf, last[-768:])
                    m.write(DS + 0x4738, take(trace, 1))
                    m.write(DS + 0x4758, take(trace, 18))
                    m.write(DS + 0xdbe0, pack('<H', 0x18e9))
                    continue
                address, *back = rest
                if kind == 'test':
                    m.call(address)
                    zero = m.cpu.reg_read(r.UC_X86_REG_EFLAGS) >> 6 & 1
                    if zero != take(trace, 1)[0]:
                        raise ValueError(f'{address:X} {label}: zero flag DOS {zero}')
                    continue
                prep, after = take(trace, STATE), take(trace, STATE)
                change(m, last, prep)
                m.call(address, ax=1)
                compare(m, f'{address:X} ' + label, after, {FRONT: None, BACK: back[0]})
                last = after
            counts[op] = counts.get(op, 0) + 1
            continue
        between = take(trace, STATE) if op in PAIRS or op == ROUTE else None
        stop, count = unpack('<HB', take(trace, 3)) if op == ROUTE else (None, None)
        chiefs = take(trace, 18) if op == ROUTE else None
        slides = [take(trace, 320 * 152) for _ in range(7)] if op == 10 else None
        point = unpack('<HH', take(trace, 4)) if op == 12 else None
        after = take(trace, STATE)
        label = f'op {op} case {counts.get(op, 0)}'
        put_state(m, before)
        m.call(0x15a1a)
        # 15BB0 draws the instructions on the front page only.
        compare(m, '15A1A ' + label, entered, {FRONT: None, BACK: INSTRUCTIONS})
        if op in ENTRY:
            change(m, entered, ready)
            # The native 15A1A leaves its dissolve to the window, so the
            # phase clock runs for the routine under test only.
            m.clock = True
            m.drawn = 0
            m.call(ENTRY[op], ax=1)
            m.clock = False
            if op == 8 and m.drawn != 1:
                raise ValueError(f'1B8C6 {label}: 1B827 ran {m.drawn} times')
            # 15ADF and 11C18 redraw no map: the back page keeps 15A1A's,
            # which lacks the instructions panel.
            back = INSTRUCTIONS if op in (6, 7) else None
            compare(m, f'{ENTRY[op]:X} ' + label, after, {FRONT: None, BACK: back})
        elif op in PAIRS:
            change(m, entered, ready)
            first, second = PAIRS[op]
            m.clock = True
            site = unpack('<H', between[0x3cbc + 0x46f8 - 0x46d6:][:2])[0]
            m.drawn = 0
            m.call(first, ax=1, di=site)
            if op == 10 and m.drawn != 1:
                raise ValueError(f'1B8C6 {label}: 1B827 ran {m.drawn} times')
            # DOS draws the instructions and the popup (1668) on the front
            # page only.
            back = [INSTRUCTIONS, unpack('<4H', m.read(DS + 0x1668, 8))] if op == 9 else None
            compare(m, f'{first:X} ' + label, between, {FRONT: None, BACK: back})
            m.flag = None
            m.slides, m.opened = slides, 0
            if op == 12:
                # The 1BC99 pixelation (1C0D5 00h, DNVGA 35BD) and the
                # 15A3D transition (DNVGA 2AB0) read CE7A once per tick,
                # as the native's wait_irq.
                m.spins = (VGA + 0x35bd, VGA + 0x2ab0)
                m.hit = 0
                m.call(second, dx=point[0], bx=point[1])
                m.spins = ()
                zoomed[m.hit] += 1
            else:
                m.call(second, ax=1)
            m.clock = False
            if op == 10 and (m.slides or m.opened != 1):
                raise ValueError(f'1B8F3 {label}: {7 - len(m.slides)} slide frames, {m.opened} entries')
            m.slides = None
            if op == 10:
                # 1B98B draws the flag (1BC0C) and 1B941 the command rows
                # (1D397) on the front page only.
                back = [(0, 152, 320, 200)] + ([m.flag] if m.flag else [])
            compare(m, f'{second:X} ' + label, after, {FRONT: None, BACK: back})
        elif op == ROUTE:
            result = take(trace, 1)[0]
            # The native prospector inset and march prompt (18082, 180DF)
            # are the state before 18256: DS, session and pages.
            change(m, entered, between)
            page = between[0x3cbc + SESSION:0x3cbc + SESSION + 64000]
            for at in (BACK, FRONT, SAVED):
                m.write(at, page)
            m.write(VGA + 0x5bf, between[-768:])
            m.write(DS + 0x4738, bytes([count]))
            m.write(DS + 0x4758, chiefs)
            # The dispatch inset opens from the report: DBE0 holds 18E9
            # (179EE), so 15526 puts 4710 in DBE2 and 1554E draws the route.
            m.write(DS + 0xdbe0, pack('<H', 0x18e9))
            # E3A0 dispatches the timed callbacks (1D9D2) once per tick.
            m.clock = m.spins_only = True
            m.call(0x18256, di=stop, bp=0x2136, bx=0x824d)
            m.clock = m.spins_only = False
            carry = m.cpu.reg_read(r.UC_X86_REG_EFLAGS) & CARRY
            if carry != result:
                raise ValueError(f'18256 {label}: carry DOS {carry} C {result}')
            # 1D33A redraws the command rows (1D397) on the front page only.
            compare(m, '18256 ' + label, after, {FRONT: None, BACK: [(0, 152, 320, 200)]})
            counts[(ROUTE, result)] = counts.get((ROUTE, result), 0) + 1
        counts[op] = counts.get(op, 0) + 1
    n = {op: counts.get(op, 0) for op in range(2, 12)}
    print(f'  Matched the strategic map views from {sum(counts.values())} 15A1A entries: '
          f'{n[2]} 15B10, {n[3]} 18850, {n[4]} 15B1E, {n[5]} 153F1, {n[6]} 15ADF, '
          f'{n[7]} 11C18, {n[8]} 1B8C6, {n[9]} 15F79, {n[10]} 1B96B (7 1B8F3 slide frames each), '
          f'{n[11]} 18256 ({counts.get((ROUTE, 1), 0)} kept, {counts.get((ROUTE, 0), 0)} sent), '
          f'{counts.get(12, 0)} 1BC64 ({zoomed[1]} zoomed into the map, {zoomed[0]} missed)')
    print(f'  Matched routine by routine: {counts.get(20, 0)} 15406/182A0/1542F/158FA/182A0, '
          f'{counts.get(21, 0)} 15BEB/15BB0/15BEB, {counts.get(22, 0)} 15A9A, '
          f'{counts.get(23, 0)} 153F1/15A9A, {counts.get(24, 0)} 15ADF/15A56, '
          f'{counts.get(25, 0)} dispatch 182A0/1542F/182A0')

if __name__ == '__main__':
    check(sys.argv[1] if len(sys.argv) > 1 else 'build/Release/r3map_probe.exe')
