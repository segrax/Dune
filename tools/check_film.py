"""Compare film sequences with the CD code, IRQ by IRQ.

10E77 play_desert_rescue_movie runs whole: 1C07C, 1CA1B with the
HNM streamed from DUNE.DAT through INT 21h, 1C4DD, 1C0F4, the 10E8D
poll of 1C9F4, five 1C108 scatters (3Ch) with 11797 drawing the panel
into the back buffer through DNVGA, 1CA01, 1C412 and 1181E. Only 1AD50
(the credits music), the driver's physical DAC output, its timer wait
and 1E387 wait_ticks are replaced. The game clock CE7A advances one
tick per failed 10E8D poll and per scatter wait, and 1E387 consumes
its ticks. At every simulated IRQ the front page and the DAC must equal
rescue.c at the matching wait_irq, and the final page, DAC and pose
must equal it after the rewind.

10083 runs whole for each voice device bit, language and pose: the
back page, the DAC and the captions 28E7/28E8 must equal play_new's
mixer_default_captions and hud_prepare_initial_panel."""
from hashlib import sha256
from io import BytesIO
from struct import pack, unpack
from subprocess import run as spawn
from pathlib import Path
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_INTR, UC_HOOK_CODE
from unicorn import x86_const as r
from check_save import DIGEST, EXE
from check_stream import archive_member

CS, SEG = 0x10000, 0x1f4b
DS = SEG << 4
VGA, FRONT, BACK, RING, SHEET, ARENA = 0x40000, 0x50000, 0x60000, 0x70000, 0x80000, 0x9000
SLOTS = (0xa800, 0xb800)
STUBS = 0x500
RETURN = 0xf400
CARRY = 1
SCREEN = 64000 + 768


class Machine:
    def __init__(self, exe, dat, driver):
        self.dat = dat
        cpu = self.cpu = Uc(UC_ARCH_X86, UC_MODE_16)
        cpu.mem_map(0, 0x100000)
        cpu.mem_write(CS, exe[512:])
        cpu.mem_write(CS + 0xae32, pack('<H', SEG))   # test_voice_device MOV AX,seg
        cpu.mem_write(CS + 0xda5f, b'\xc3')            # remove_timed_callback
        cpu.mem_write(STUBS, b'\xcb' * 16)
        self.driver = driver
        self.files = {'pos': 0, 'open': False}
        cpu.hook_add(UC_HOOK_INTR, self.dos)
        self.write(DS + 0x39b7, pack('<HH', 0, ARENA))
        self.call(0x1e675, until=0x1e73e)
        self.pristine = bytes(cpu.mem_read(DS, 0x10000))

    def write(self, at, data):
        self.cpu.mem_write(at, data)

    def read(self, at, n):
        return bytes(self.cpu.mem_read(at, n))

    def word(self, offset):
        return unpack('<H', self.read(DS + offset, 2))[0]

    def flags(self, carry):
        f = self.cpu.reg_read(r.UC_X86_REG_EFLAGS)
        self.cpu.reg_write(r.UC_X86_REG_EFLAGS, f | CARRY if carry else f & ~CARRY)

    def dos(self, uc, number, user):
        get, reg = uc.reg_read, uc.reg_write
        if number != 0x21:
            raise RuntimeError(f'INT {number:X}')
        ax = get(r.UC_X86_REG_AX)
        ah, al = ax >> 8, ax & 255
        bx = get(r.UC_X86_REG_BX)
        if ah == 0x3d:
            at = (get(r.UC_X86_REG_DS) << 4) + get(r.UC_X86_REG_DX)
            name = self.read(at, 64).split(b'\0')[0]
            ok = name.lower() == b'dune.dat' and not self.files['open']
            self.files['open'] |= ok
            reg(r.UC_X86_REG_AX, 5 if ok else 2)
            self.flags(not ok)
            return
        if bx != 5:
            raise RuntimeError(f'INT 21h AH={ah:X} on handle {bx}')
        if ah == 0x42:
            offset = get(r.UC_X86_REG_CX) << 16 | get(r.UC_X86_REG_DX)
            self.files['pos'] = offset + (len(self.dat) if al == 2 else 0)
            reg(r.UC_X86_REG_AX, self.files['pos'] & 0xffff)
            reg(r.UC_X86_REG_DX, self.files['pos'] >> 16)
            self.flags(False)
        elif ah == 0x3f:
            chunk = self.dat[self.files['pos']:self.files['pos'] + get(r.UC_X86_REG_CX)]
            target = (get(r.UC_X86_REG_DS) << 4) + get(r.UC_X86_REG_DX)
            self.write(target, chunk)
            self.files['pos'] += len(chunk)
            reg(r.UC_X86_REG_AX, len(chunk))
            self.flags(False)
        else:
            raise RuntimeError(f'INT 21h AH={ah:X}')

    def call(self, addr, until=CS + RETURN, **regs):
        cpu = self.cpu
        cpu.reg_write(r.UC_X86_REG_CS, CS >> 4)
        for name in ('DS', 'ES', 'SS'):
            cpu.reg_write(getattr(r, 'UC_X86_REG_' + name), SEG)
        for name, value in regs.items():
            cpu.reg_write(getattr(r, 'UC_X86_REG_' + name.upper()), value)
        cpu.reg_write(r.UC_X86_REG_SP, 0xfff0)
        self.write(DS + 0xfff0, pack('<H', RETURN))
        cpu.emu_start(addr, until, count=200000000)
        at = (cpu.reg_read(r.UC_X86_REG_CS) << 4) + cpu.reg_read(r.UC_X86_REG_IP)
        if at != until:
            raise RuntimeError(f'{addr:X} stopped at {at:X}')

    def reset(self, icons):
        """The data segment after open_archive with the DNVGA driver, the
        stub sound driver, the pages and ICONES as the current sheet."""
        w = self.write
        w(DS, self.pristine)
        w(VGA + 0x100, self.driver)
        w(VGA + 0x1a1, b'\0')
        for i in range(48):
            w(DS + 0x38b5 + 4 * i, pack('<HH', 0x100 + 3 * i, VGA >> 4))
        w(DS + 0x3991, pack('<HH', STUBS, 0))
        w(DS + 0x3995, pack('<HH', STUBS, 0))
        w(DS + 0x39a1, pack('<HH', STUBS, 0))
        w(DS + 0x3811, pack('<HHHBB', 0, SLOTS[0], 0, 0, 0))
        w(DS + 0x3819, pack('<HHHBB', 0, SLOTS[1], 0, 0, 0))
        w(DS + 0xdbd6, pack('<5H', BACK >> 4, FRONT >> 4, BACK >> 4, 0, RING >> 4))
        w(DS + 0xdc32, pack('<H', BACK >> 4))
        w(DS + 0xce74, pack('<H', 64000))
        w(DS + 0xdbc8, pack('<H', 1))
        w(DS + 0xd834, pack('<4H', 0, 0, 320, 200))
        w(SHEET, icons)
        w(DS + 0xdbb0, icons[:2] + pack('<H', SHEET >> 4))
        w(DS + 0x2784, bytes(2))
        w(DS + 0x227d, b'\0')


def difference(label, dos, native):
    if len(native) != len(dos):
        raise ValueError(f'{label}: native trace ended')
    i = next(i for i, v in enumerate(dos) if native[i] != v)
    where = f'pixel {i % 320},{i // 320}' if i < 64000 else f'DAC byte {i - 64000}'
    return ValueError(f'{label} {where}: DOS {dos[i]} C {native[i]}')


def rescue(m, trace, icons):
    cpu = m.cpu
    dac = bytearray(768)
    state = {'label': '', 'irqs': 0, 'scatter': None}

    def screen():
        return m.read(FRONT, 64000) + bytes(dac)

    def irq(label):
        tag = trace.read(1)
        native = trace.read(SCREEN)
        dos = screen()
        if tag != b'\1':
            raise ValueError(f'{label}: C has no wait here ({tag!r})')
        if native != dos:
            raise difference(label, dos, native)
        state['irqs'] += 1

    def advance(n=1):
        m.write(DS + 0xce7a, pack('<H', (m.word(0xce7a) + n) & 0xffff))

    def output(uc, address, size, user):
        start = 3 * uc.reg_read(r.UC_X86_REG_BX)
        n = 3 * uc.reg_read(r.UC_X86_REG_CX)
        dac[start:start + n] = m.read(VGA + uc.reg_read(r.UC_X86_REG_DX), n)

    def poll(uc, address, size, user):
        # 10E90 JE: 1C9F4 saw no frame change; one IRQ before the next poll.
        if uc.reg_read(r.UC_X86_REG_EFLAGS) & 0x40:
            irq(f'{state["label"]} poll')
            advance()

    def scatter_wait(uc, address, size, user):
        # 2A5A polls CE7A; one IRQ per wait of the scatter.
        if state['scatter'] is None:
            state['scatter'] = m.word(0xce7a)
            state['waits'] = 0
        irq(f'{state["label"]} scatter wait {state["waits"]}')
        state['waits'] += 1
        m.write(DS + 0xce7a, pack('<H', (state['scatter'] + state['waits']) & 0xffff))

    def scatter_end(uc, address, size, user):
        state['scatter'] = None

    def wait_ticks(uc, address, size, user):
        n = uc.reg_read(r.UC_X86_REG_AX)
        for i in range(n):
            irq(f'{state["label"]} 1E387 tick {i}')
            advance()

    m.write(VGA + 0xb68, b'\xc3')
    m.write(VGA + 0x2572, b'\xc3')
    cpu.hook_add(UC_HOOK_CODE, output, begin=VGA + 0xb68, end=VGA + 0xb68)
    cpu.hook_add(UC_HOOK_CODE, poll, begin=0x10e90, end=0x10e90)
    cpu.hook_add(UC_HOOK_CODE, scatter_wait, begin=VGA + 0x2a5a, end=VGA + 0x2a5a)
    cpu.hook_add(UC_HOOK_CODE, scatter_end, begin=0x1c129, end=0x1c129)
    cpu.hook_add(UC_HOOK_CODE, wait_ticks, begin=0x1e387, end=0x1e387)
    cases = 0
    for start in (0, 10):
        state['label'] = f'10E77 from pose {start}'
        m.reset(icons)
        m.write(VGA + 0x1a1, b'\0')
        m.write(0x1ad50, b"\xc3")
        m.write(0x1e387, b"\xc3")
        base = bytes((i * 13 + i // 320) & 255 for i in range(64000))
        dac[:] = bytes((i * 3 + k + start) % 64 for i in range(256) for k in range(3))
        m.write(VGA + 0x5bf, bytes(dac))
        m.write(BACK, base)
        m.call(0x11834)
        m.write(DS + 0xe8, bytes([start]))
        m.call(0x11797)
        m.write(FRONT, m.read(BACK, 64000))
        m.write(DS + 0xce7a, pack('<H', 0x1000))
        m.write(DS + 0xdce6, b'\0')
        m.call(0x10e77)
        if trace.read(1) != b'\0':
            raise ValueError(f'{state["label"]}: C waited more than DOS')
        native = trace.read(SCREEN)
        if native != screen():
            raise difference(f'{state["label"]} final', screen(), native)
        if trace.read(1) != m.read(DS + 0xe8, 1):
            raise ValueError(f'{state["label"]}: final pose')
        cases += 1
    return cases, state['irqs'], dac


def initial(m, trace, icons, dac):
    """10083 whole: 1CFA0 with 1AE2F reading DBC8 and the language at
    CEEB, then 1C07C, the 1C0AD clear, 1C097 walking 1AE4 through
    1D1EF and the 11797 pose, all into the back page."""
    cases = 0
    for voice in (0, 1):
        for language in range(7):
            frame = language * 3 % 11
            label = f'10083 voice {voice} language {language}'
            m.reset(icons)
            m.write(DS + 0xdbc8, pack('<H', voice))
            m.write(DS + 0xceeb, bytes([language]))
            m.write(DS + 0x28e7, b'\1\1')
            m.write(DS + 0xe8, bytes([frame]))
            m.write(BACK, bytes((i * 7 + i // 320) & 255 for i in range(64000)))
            dac[:] = bytes((i & 15) * (4 << k) // 4 for i in range(256) for k in (0, 1, 2))
            m.write(VGA + 0x5bf, bytes(dac))
            m.call(0x10083)
            if trace.read(1) != b'\2':
                raise ValueError(f'{label}: C ended')
            native = trace.read(SCREEN)
            dos = m.read(BACK, 64000) + bytes(dac)
            if native != dos:
                raise difference(label, dos, native)
            if trace.read(2) != m.read(DS + 0x28e7, 2):
                raise ValueError(f'{label}: captions')
            cases += 1
    return cases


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
    films, irqs, dac = rescue(m, trace, icons)
    panels = initial(m, trace, icons, dac)
    if trace.read(1):
        raise ValueError('probe wrote extra bytes')
    print(f'Matched {films} rescue films at {irqs} IRQs through 10E77, '
          f'{panels} opening panels through 10083')


if __name__ == '__main__':
    check(sys.argv[1] if len(sys.argv) > 1 else 'build/Release/film_probe.exe')
