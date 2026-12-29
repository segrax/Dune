"""Compare native prologue frames to DNCDPRG and DNVGA from the supplied CD."""
from argparse import ArgumentParser
from hashlib import sha256
from io import BytesIO
from pathlib import Path
from struct import pack, unpack
from subprocess import check_output

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
from unicorn.x86_const import (UC_X86_REG_CS as CS, UC_X86_REG_DS as DS,
    UC_X86_REG_ES as ES, UC_X86_REG_SS as SS, UC_X86_REG_SP as SP,
    UC_X86_REG_IP as IP, UC_X86_REG_BX as BX)
from check_save import DIGEST, EXE


def fnv(data):
    value = 2166136261
    for byte in data:
        value = ((value ^ byte)*16777619) & 0xffffffff
    return value


def check(probe, hashes=False):
    exe = EXE.read_bytes()
    if sha256(exe).hexdigest() != DIGEST:
        raise ValueError("Expected DNCDPRG.EXE CD 3.7")
    trace = BytesIO(check_output([probe.resolve(), '--dos'], cwd=EXE.parents[1]))
    files = [trace.read(unpack('<I', trace.read(4))[0]) for _ in range(10)]
    driver, fresk, stars, sky, final, terrain, latitude, globe, sun, balcony = files
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    write, read, reg = cpu.mem_write, cpu.mem_read, cpu.reg_write
    write(0x10000, exe[512:0xf6b0])
    write(0x20000, exe[0xf6b0:0x1336c])
    reg(SS, 0x2000)

    def run(addr):
        reg(CS, 0x1000)
        reg(DS, 0x2000)
        reg(ES, 0x5000)
        reg(SP, 0xfff0)
        write(0x2fff0, pack('<H', 0xf400))
        cpu.emu_start(addr, 0x1f400, count=5000000)
        if cpu.reg_read(IP) != 0xf400 or cpu.reg_read(CS) != 0x1000:
            raise RuntimeError(f'{addr:X} failed to return, IP={cpu.reg_read(IP):X}')

    def compare(label):
        pixels = read(0x50000, 320*152)
        dac = read(0x405bf, 768)
        actual = trace.read(len(pixels))
        colors = trace.read(len(dac))
        if len(colors) != len(dac):
            raise ValueError(f'{label} truncated trace')
        if pixels != actual:
            i = next(i for i, v in enumerate(pixels) if v != actual[i])
            raise ValueError(f'{label} pixel {i%320},{i//320} DOS={pixels[i]} C={actual[i]}')
        for slot in set(pixels):
            i = slot*3
            if dac[i:i+3] != colors[i:i+3]:
                raise ValueError(f'{label} DAC {slot} DOS={dac[i:i+3].hex()} C={colors[i:i+3].hex()}')
        if hashes:
            rgb = b''.join(dac[3*i:3*i+3] for i in pixels)
            print(f'{label} indices {fnv(pixels):08x} RGB {fnv(rgb):08x}')

    # Install the COM driver and populate the image cache. Load the
    # big-endian latitude table as at 100D1 and MAP at its equator.
    write(0x40100, driver)
    write(0x401a1, bytes(1))
    for i in range(48):
        write(0x238b5+4*i, pack('<HH', 0x100+3*i, 0x4000))
    for slot, seg, sheet in [(1,0x6000,fresk), (44,0x7000,stars),
                              (41,0x9000,sky), (27,0xa000,final), (46,0xb000,sun)]:
        write(seg*16, sheet)
        write(0x2d844+4*slot, sheet[:2]+pack('<H', seg))
    write(0x80000, terrain)
    write(0x2dcfe, pack('<HH', 0x62fc, 0x8000))
    write(0x24948, pack('<396H', *unpack('>396H', latitude)))
    write(0x24c60, globe)
    write(0x2dbd6, pack('<5H', *[0x5000]*5))
    write(0x2d834, pack('<4H', 0,0,320,152))
    write(0x2227d, b'\x01')

    # GLOBDATA is resident. Skip disk access, presentation, cursor and
    # the sound poll at 1D9D2. 1B8EA and 138F1 install their callbacks
    # through 1DA25 at DC66h; each simulated IRQ 0 tick advances CE7Ah
    # and runs 1D9D2 as 1DD63 does in the 1DDB0 waits of 1021C.
    write(0x1b8af, b'\x90'*3)
    for addr in (0x1c0f4,0x1db74,0x1c4ed,0x1db67,0x1ace6):
        write(addr, b'\xc3')
    def irq():
        ticks, = unpack('<H', read(0x2ce7a,2))
        write(0x2ce7a, pack('<H', (ticks+1) & 0xffff))
        run(0x1d9d2)
    def timers():
        count, = unpack('<H', read(0x2dc6a,2))
        return [unpack('<HHH', read(0x2dc6c+6*i,6)) for i in range(count)]
    write(0x2dc68, bytes(read(0x2ce7a,2)))
    write(0x50000, bytes(64000))
    run(0x102de)
    compare('stars')
    write(0x50000, bytes(64000))
    run(0x102e3)
    if timers() != [(1,0,0xb9ae)]:
        raise ValueError(f'1B8EA timer list {timers()}')
    compare('globe initial')
    for tick in range(1,4001):
        before = read(0x2494c,2)
        irq()
        published = read(0x2494c,2) != before
        if published != (tick % 110 == 0):
            raise ValueError(f'Unexpected globe timing at tick {tick}')
        if published:
            compare(f'globe tick {tick}')
    run(0x1b930)
    if timers():
        raise ValueError(f'1B930 left {timers()}')

    # 10911 restores the desert sky mode before the final XPLAIN9 image.
    write(0x222e3, b'\x01')
    write(0x2d834, pack('<4H', 0,0,320,152))
    write(0x50000, bytes(64000))
    run(0x10301)
    compare('sky initial')
    reg(BX, 12)
    run(0x138f1)
    write(0x246df, b'\x01')
    if timers() != [(16,0,0x3916)]:
        raise ValueError(f'138F1 timer list {timers()}')
    step = 0
    for tick in range(1,1201):
        before = read(0x246d7,1)[0]
        irq()
        if read(0x246d7,1)[0] != before:
            step += 1
            compare(f'sky step {step} tick {tick}')
    if step != 64 or timers():
        raise ValueError(f'13916 ran {step} steps, timer list {timers()}')
    write(0x222e3, b'\x00')
    for entry, ticks in [(0x107fd, 60), (0x10868, 40)]:
        write(0x50000, bytes(64000))
        run(entry)
        for tick in range(ticks+1):
            if tick:
                run(0x10826)
            expected = read(0x50000, 320*152) + read(0x405bf + 3*128, 240)
            actual = trace.read(len(expected))
            if actual != expected:
                i = next(i for i, v in enumerate(expected) if actual[i] != v)
                raise ValueError(f'{entry:X} tick {tick} byte {i} DOS={expected[i]} C={actual[i]}')
    # Feed the original VER blocks through the resident HNM decoder
    # and VGA blitter. 14B16 copies the viewport 24 rows down. The
    # montage owns the letterbox colour outside that rectangle.
    film = trace.read(unpack('<I', trace.read(4))[0])
    pos, = unpack('<H',film[:2])
    write(0x2dbd6, pack('<3H', 0x5000,0x6000,0x5000))
    write(0x2ce74, pack('<H',65535))
    write(0x2dbfe, bytes(2)+pack('<H',14))
    write(0x50000, bytes(64000))
    for f in range(1,54):
        length, = unpack('<H',film[pos:pos+2])
        write(0x70000, film[pos:pos+length])
        pos += length
        write(0x2dc10, pack('<HHHHHH', 0,0x7000,0,0,0,length))
        run(0x1caa0)
        run(0x1cc96)
        if f==1:
            continue
        actual = trace.read(64000)
        if f==2:
            write(0x60000, bytes([actual[0]])*64000)
        run(0x14b16)
        expected = read(0x60000,64000)
        if actual != expected:
            i = next(i for i,v in enumerate(expected) if actual[i]!=v)
            raise ValueError(f'VER frame {f} pixel {i%320},{i//320} DOS={expected[i]} C={actual[i]}')
    print('Matched 52 montage worm frames using DOS HNM decoding and viewport copy')
    write(0x2dbd6, pack('<5H', *[0x5000]*5))

    # Execute the whole three-flash sequence. Replace the hardware wait
    # with CALL BP / RET, observing every resulting DAC at the return.
    write(0x60000, balcony + bytes(4))
    write(0x2d844+4*40, balcony[:2]+pack('<H',0x6000))
    write(0x1e353, bytes.fromhex('ff d5 c3'))
    write(0x2227d, bytes(1))
    frames = []
    def snapshot(cpu, address, size, data):
        frames.append(bytes(read(0x405bf,768)))
    cpu.hook_add(UC_HOOK_CODE, snapshot, begin=0x1e355, end=0x1e355)
    for desert in (0,1):
        write(0x222e3, bytes([desert]))
        for phase in range(0,128,7):
            frames.clear()
            write(0x20002, pack('<H',phase))
            write(0x405bf, bytes(c>>2 for i in range(256) for c in (i,255-i,i)))
            run(0x10d45)
            if len(frames)!=66:
                raise ValueError(f'Expected 66 DAC updates, got {len(frames)}')
            for tick,expected in enumerate(frames):
                actual = trace.read(768)
                if expected != actual:
                    i = next(i for i,c in enumerate(expected) if c!=actual[i])
                    raise ValueError(f'Flash desert={desert} time={phase} tick={tick} DAC byte {i} '
                                     f'DOS={expected[i]} C={actual[i]}')
    print('Matched 2,508 complete defeat sky palettes')
    if trace.read(1):
        raise ValueError('Extra prologue trace data')
    print('Matched 1 star field, 37 globe, 65 final sky and 102 sunrise and sunset frames')


if __name__ == '__main__':
    parser = ArgumentParser(description=__doc__)
    parser.add_argument('probe', type=Path, nargs='?', default=Path('build/Release/intro_test.exe'))
    parser.add_argument('--hashes', action='store_true', help='print DOS FNV-1a reference values')
    args = parser.parse_args()
    check(args.probe, args.hashes)
