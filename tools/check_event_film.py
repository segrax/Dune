"""Compare the event films with the CD code, IRQ by IRQ and call by call.

10E66 (DEAD, descriptor 0Ch) and 10E6C with AX 0Dh (DEAD2) run whole
into 1C8FB: 1C07C, 1CA1B with the HNM streamed from DUNE.DAT through
INT 21h, 1C4DD, 1C0F4, the 1181E callback drawing the panel through
DNVGA, the 1C90B poll of 1C9F4 with its 1CA60 tick clock, 1CC85,
1C412 and 1CA01. 14913 (descriptor 0Eh, 1CA1B) and 1491C run whole
too: 1C08E, 1C0F4, the 1C9E8 update and input poll, 14937 and 1C07C.

Replaced on the DOS side: 1AD5E and 1A7A5 (the window's music and
voice), the driver's physical DAC output and timer wait, 1E387, and the
recorded calls 1ACE6 poll_music, 1AE04 poll_pending_music, 1DD63
check_skip_input (a key, then Escape, at scripted polls), 388D enable_outdoor_sky,
AB15 (effect 8) and AC30. The game clock CE7A advances one tick per
failed 1C90B poll and per looping 14932, and 1E387 consumes its ticks.
At every simulated IRQ the front page and the DAC must equal events.c
at the matching wait_irq, and the recorded calls must come in the same
order between them. Port: 117BE's 1C446 restores the pose background
from DBDE, which holds the raw HNM block that 1CC96 blits (header and
rows at the block's own width), not a page; events.c restores the
first frame's pixels. Rows 137..146 of the pose rectangle are left
out at 1181E's waits; the next 1C4DD redraws them. 14937 calls AC30 on every poll at frame 0Bh; the
port releases once on entering it, so only the first of a run is
compared. The final page, DAC and pose must equal events.c too."""
from hashlib import sha256
from io import BytesIO
from struct import pack, unpack
from subprocess import run as spawn
from pathlib import Path
import sys

from unicorn import UC_HOOK_CODE
from unicorn import x86_const as r
from check_save import DIGEST, EXE
from check_film import Machine, difference, DS, VGA, FRONT, BACK, RING, SCREEN, CARRY

ZERO = 0x40
KEY, ESCAPE = 30, 40


def films(m, trace, icons):
    cpu = m.cpu
    dac = bytearray(768)
    state = {'label': '', 'irqs': 0, 'calls': 0, 'polls': 0, 'key': 0, 'escape': 0, 'run': False}

    def screen():
        return m.read(FRONT, 64000) + bytes(dac)

    def take(tag, what):
        got = trace.read(1)
        if got != bytes([tag]):
            raise ValueError(f'{state["label"]} {what}: C gave {got!r}')

    def irq(what, panel=False):
        take(1, what)
        native = trace.read(SCREEN)
        dos = screen()
        if panel:
            native, dos = masked(native), masked(dos)
        if native != dos:
            raise difference(f'{state["label"]} {what} IRQ {state["irqs"]}', dos, native)
        state['irqs'] += 1
        m.write(DS + 0xce7a, pack('<H', (m.word(0xce7a) + 1) & 0xffff))

    def called(tag, what, arg=None):
        def hook(uc, address, size, user):
            take(tag, what)
            if arg is not None and trace.read(1) != bytes([arg]):
                raise ValueError(f'{state["label"]} {what}: argument')
            state['calls'] += 1
        return hook

    def output(uc, address, size, user):
        start = 3 * uc.reg_read(r.UC_X86_REG_BX)
        n = 3 * uc.reg_read(r.UC_X86_REG_CX)
        dac[start:start + n] = m.read(VGA + uc.reg_read(r.UC_X86_REG_DX), n)

    def poll(uc, address, size, user):
        # 1C90E and 14932 JE: the loop polls again; one IRQ before it.
        if uc.reg_read(r.UC_X86_REG_EFLAGS) & ZERO:
            irq(f'{address:X} poll')

    def masked(image):
        image = bytearray(image)
        for y in range(137, 147):
            image[320 * y + 150:320 * y + 170] = bytes(20)
        return bytes(image)

    def wait_ticks(uc, address, size, user):
        for i in range(uc.reg_read(r.UC_X86_REG_AX)):
            irq(f'1E387 tick {i}', panel=True)

    def skip_input(uc, address, size, user):
        take(5, '1DD63')
        state['calls'] += 1
        state['polls'] += 1
        # 1DDAE STC: Escape leaves ZF from 1DD69, a key or press clears
        # it (1DD70, 1DD9C); 1DDAB OR AL,1 when there is none.
        escape = state['polls'] == state['escape']
        pressed = escape or state['polls'] == state['key']
        f = uc.reg_read(r.UC_X86_REG_EFLAGS) & ~(ZERO | CARRY)
        uc.reg_write(r.UC_X86_REG_EFLAGS, f | (CARRY if pressed else 0) | (ZERO if escape else 0))

    def status(uc, address, size, user):
        if m.read(DS + 0xdbe8, 1) != b'\x0b':
            state['run'] = False

    def release(uc, address, size, user):
        if not state['run']:
            take(3, 'AC30')
            if trace.read(1) != b'\xff':
                raise ValueError(f'{state["label"]} AC30: not a release')
            state['calls'] += 1
        state['run'] = True

    def effect(uc, address, size, user):
        if uc.reg_read(r.UC_X86_REG_AX) & 255 != 8:
            raise ValueError(f'{state["label"]} AB15 effect')
        take(3, 'AB15')
        if trace.read(1) != b'\0':
            raise ValueError(f'{state["label"]} AB15: not effect 8')
        state['calls'] += 1

    for at in (VGA + 0xb68, VGA + 0x2572):
        m.write(at, b'\xc3')
    for at in (0x1e387, 0x1ad5e, 0x1a7a5, 0x1ace6, 0x1ae04, 0x1dd63, 0x1388d, 0x1ab15, 0x1ac30):
        m.write(at, b'\xc3')
    hooks = ((VGA + 0xb68, output), (0x1c90e, poll), (0x14932, poll), (0x1e387, wait_ticks),
             (0x1ace6, called(4, '1ACE6')), (0x1ae04, called(6, '1AE04')),
             (0x1388d, called(7, '388D')), (0x1dd63, skip_input), (0x14937, status),
             (0x1ac30, release), (0x1ab15, effect))
    for at, hook in hooks:
        cpu.hook_add(UC_HOOK_CODE, hook, begin=at, end=at)

    def pattern(start):
        dac[:] = bytes((i * 3 + k + start) % 64 for i in range(256) for k in range(3))
        m.write(VGA + 0x5bf, bytes(dac))
        return bytes((i * 13 + i // 320) & 255 for i in range(64000))

    def final(pose):
        take(0, 'end')
        native = trace.read(SCREEN)
        if native != screen():
            raise difference(f'{state["label"]} final', screen(), native)
        if pose and trace.read(1) != m.read(DS + 0xe8, 1):
            raise ValueError(f'{state["label"]}: final pose')

    cases = 0
    for start in (0, 10):
        for name, entry, ax in (('10E66 DEAD', 0x10e66, 0), ('10E6C DEAD2', 0x10e6c, 0xd)):
            state['label'] = f'{name} from pose {start}'
            m.reset(icons)
            m.write(BACK, pattern(start))
            m.call(0x11834)
            m.write(DS + 0xe8, bytes([start]))
            m.call(0x11797)
            m.write(FRONT, m.read(BACK, 64000))
            m.write(RING, m.read(BACK, 64000))
            m.write(DS + 0xce7a, pack('<H', 0x1000))
            m.write(DS + 0xdce6, b'\0')
            m.call(entry, ax=ax)
            final(True)
            cases += 1
    for key, escape in ((0, 0), (KEY, ESCAPE)):
        state['label'] = f'14913 ride, key at poll {key}, Escape at {escape}'
        state['polls'], state['key'], state['escape'], state['run'] = 0, key, escape, False
        m.reset(icons)
        base = pattern(7)
        m.write(BACK, base)
        m.write(FRONT, base)
        m.write(RING, base)
        m.write(DS + 0xce7a, pack('<H', 0x1000))
        m.write(DS + 0xdce6, b'\0')
        m.call(0x14913)
        m.call(0x1491c)
        final(False)
        cases += 1
    return cases, state['irqs'], state['calls']


def check(probe):
    exe = EXE.read_bytes()
    if sha256(exe).hexdigest() != DIGEST:
        raise ValueError('Expected DNCDPRG.EXE CD 3.7')
    dat = (EXE.parent / 'DUNE.DAT').read_bytes()
    result = spawn([Path(probe).resolve()], cwd=EXE.parents[1], capture_output=True)
    if result.returncode:
        raise RuntimeError(f'probe exited {result.returncode}')
    trace = BytesIO(result.stdout)

    def resource():
        size, = unpack('<H', trace.read(2))
        return trace.read(size)
    driver, icons = resource(), resource()
    m = Machine(exe, dat, driver)
    cases, irqs, calls = films(m, trace, icons)
    if trace.read(1):
        raise ValueError('probe wrote extra bytes')
    print(f'Matched {cases} event films at {irqs} IRQs and {calls} recorded calls '
          f'through 10E66, 10E6C, 1C8FB, 14913 and 1491C')


if __name__ == '__main__':
    check(sys.argv[1] if len(sys.argv) > 1 else 'build/Release/event_film_probe.exe')
