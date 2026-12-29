"""Compare C results with the supplied 16-bit executable and VGA driver."""
from hashlib import sha256
from io import BytesIO
from pathlib import Path
from struct import pack, unpack
from subprocess import check_output
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
from unicorn.x86_const import (UC_X86_REG_AX as AX, UC_X86_REG_BX as BX,
    UC_X86_REG_CX as CX, UC_X86_REG_DX as DX, UC_X86_REG_SI as SI,
    UC_X86_REG_DI as DI, UC_X86_REG_CS as CS, UC_X86_REG_DS as DS,
    UC_X86_REG_ES as ES, UC_X86_REG_SS as SS, UC_X86_REG_SP as SP,
    UC_X86_REG_IP as IP, UC_X86_REG_EFLAGS as FLAGS)
from check_save import DIGEST, EXE


def check(probe):
    exe = EXE.read_bytes()
    if sha256(exe).hexdigest() != DIGEST:
        raise ValueError("Expected DNCDPRG.EXE CD 3.7")
    data = BytesIO(check_output([Path(probe).resolve()], cwd=EXE.parents[1]))
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    write, read, reg = cpu.mem_write, cpu.mem_read, cpu.reg_write
    write(0x10000, exe[512:0xf6b0])
    write(0x20000, exe[0xf6b0:0x1336c])
    reg(SS, 0x2000)

    def run(addr, ds=0x2000, es=0x3000, limit=200000):
        reg(CS, addr >> 16 << 12)
        reg(DS, ds)
        reg(ES, es)
        reg(SP, 0xfff0)
        write(0x2fff0, pack('<HH', 0xf400, 0x1000))
        cpu.emu_start(addr, 0x1f400, count=limit)
        if cpu.reg_read(IP) != 0xf400 or cpu.reg_read(CS) != 0x1000:
            raise RuntimeError(f'{addr:X} failed to return, IP={cpu.reg_read(IP):X}')

    def compare(label, expected):
        actual = data.read(len(expected))
        if actual != expected:
            k = next((i for i, (a,b) in enumerate(zip(actual, expected)) if a != b), len(actual))
            raise ValueError(f'{label} byte {k}: C={actual[k:k+8].hex()} DOS={expected[k:k+8].hex()}')

    files = [data.read(unpack('<I', data.read(4))[0]) for _ in range(9)]
    driver, skies, dunes, faces, stars = files[0], files[1:3], files[3], files[4:8], files[8]
    write(0x40000, driver)
    write(0x238bd, pack('<HH', 6, 0x4000))
    for desert, sky in enumerate(skies):
        write(0x30000, sky + bytes(3))
        write(0x222e3, bytes([desert]))
        for opening in range(2):
            write(0x2227d, bytes([opening]))
            for bank in range(8,41):
                write(0x405bf, bytes([17])*768)
                reg(DX, 8 + int.from_bytes(sky[2+2*bank:4+2*bank], 'little'))
                run(0x1398c)
                dac = read(0x405bf, 768)
                rgb = bytes((v<<2)|(v>>4) for v in dac)
                compare(f'sky {desert} opening {opening} bank {bank}',
                        b''.join(rgb[i:i+3][::-1]+bytes(1) for i in range(0,768,3)))
    print('132 palette banks and modes matched, 256 colours each')
    write(0x30000, bytes((i*7+i//320)&255 for i in range(320*152)))
    for i in range(4):
        reg(SI, 80*i+320*(113*i//3))
        reg(DI, 0)
        run(0x43a46, 0x3000, 0x5000)
        compare(f'portrait crop {i}', read(0x50000, 320*152))
    print('4 portrait backgrounds matched, 48,640 pixels each')
    write(0x2d824, pack('<HHH', 42, 42, 42))
    for i in range(2048):
        arg = i*239 & 65535
        for address in (0x1e3b7, 0x1e3cc, 0x1e3df):
            reg(BX, arg)
            run(address)
            compare(f'RNG {address:X} case {i}', pack('<H', cpu.reg_read(AX)))
        write(0x200bc, pack('<HBB', i*71 & 65535, 0, 255))
        reg(AX, arg)
        run(0x122b1)
        compare(f'shipment {i}', read(0x200b4,8)+read(0x200bf,1))
        reg(DX, i)
        reg(BX, (i%199-99)&65535)
        reg(DI, arg)
        reg(CX, (arg%199-99)&65535)
        run(0x15133)
        bearing = -1 if cpu.reg_read(FLAGS)&1 else cpu.reg_read(AX)&255
        compare(f'bearing {i}', pack('<h', bearing))
    print('2,048 cases matched for each RNG, shipment amounts and bearings')

    # 1094A loads three sheets by number. Populate the CD resource cache
    # and install DNVGA at its COM origin so its self-modifying blits work.
    write(0x20000, exe[0xf6b0:0x1336c])
    write(0x40100, driver)
    write(0x401a1, bytes(1))
    for i in range(48):
        write(0x238b5 + 4*i, pack('<HH', 0x100 + 3*i, 0x4000))
    for slot, seg, sheet in zip((40,41,45), (0x6000,0x7000,0x8000), (*skies,dunes)):
        write(seg*16, sheet)
        write(0x2d844 + 4*slot, sheet[:2] + pack('<H', seg))
    write(0x50000, bytes(64000))
    write(0x2dbda, pack('<H', 0x5000))
    write(0x2d834, pack('<4H', 0,0,320,152))
    run(0x1094a, limit=5000000)
    pixels = read(0x50000, 320*152)
    dac = bytes(read(0x405bf, 768))
    compare('desert indices', pixels)
    compare('desert VGA', b''.join(dac[i*3:i*3+3] for i in pixels))
    print('Prologue desert matched, 48,640 indices and displayed VGA colours')

    # Keep the back buffer. Redraw the clean sky for each ship pose
    # instead of relying on the VGA driver's saved rectangle.
    write(0x90000, stars)
    write(0x2d844+4*44, stars[:2]+pack('<H',0x9000))
    write(0x2dbd6, pack('<H',0x5000))
    write(0x1c4dd, bytes([0xc3]))
    write(0x1c526, bytes([0xc3]))
    for i in range(63):
        write(0x50000, bytes(64000))
        reg(CX, i if i < 33 else 0)
        # The star field enters through 102E0 (the prologue's tail call);
        # the shipment poses call 10A44 directly.
        run(0x102e0 if i < 33 else 0x10a44, limit=5000000)
        if i >= 33:
            reg(SI, 0x15b2+6*(i-33))
            run(0x126bc)
        compare(f'STARS {i}', read(0x50000,320*152))
    print('33 star field positions and 30 shipment poses matched')

    # Use 19908 and 199DA with manual timer delivery. Keep the frame
    # expander at 19BEE, then draw each expanded part via DNVGA. Bypass
    # resource re-selection, dirty rectangles and screen presentation.
    write(0x19197, b'\xc3')
    write(0x19bb4, b'\xc3')
    write(0x19a05, b'\xc3')
    write(0x2d824, pack('<H', 42))
    write(0x200f0, bytes(2))
    write(0x2478c, bytes(1))
    write(0x247e1, bytes(2))
    for actor, pose, face in zip((0,1,15,17), (0,0,2,1), faces):
        def word(at):
            return int.from_bytes(face[at:at+2], 'little')
        table = word(0)
        desc = table + word(table + word(table) - 2)
        x, y, right, bottom = unpack('<4H', face[desc+4:desc+12])
        sequences = desc + 12 + word(desc+12)
        write(0x60000, face)
        write(0x2dbb0, pack('<HH', table, 0x6000))
        write(0x247c4, pack('<6HB', actor,1,0,sequences,desc+14,0,pose))
        run(0x19908)
        for tick in range(1,97):
            run(0x199da)
            label = f'portrait {actor} tick {tick}'
            compare(label + ' seed', read(0x2d824,2))
            write(0x50000, bytes(64000))
            count, = unpack('<H', read(0x24608,2))
            for i in range(count):
                part, dx, dy = read(0x2460a + i*3, 3)
                reg(AX, part-1)
                reg(DX, x+dx)
                reg(BX, y+dy)
                run(0x1c30d, es=0x5000, limit=3000000)
            compare(label, read(0x50000,320*152))
    print('384 silent portrait frames and masked random states matched')
    defeats = 0
    for i in range(768):
        write(0x246d9, bytes(1))
        write(0x2d824, data.read(4))
        write(0x20000, data.read(0x1261))
        reg(SI, 0x8aa)
        reg(DI, 0x100+3*28)
        run(0x1739e)
        compare(f'combat {i} world', read(0x20000,0x1261))
        compare(f'combat {i} seeds', read(0x2d824,4))
        compare(f'combat {i} defeat', read(0x246d9,1))
        defeats += read(0x246d9,1)[0] == 6
    print(f'768 rounds including {defeats} defeats matched, world bytes and both RNGs')
    # Disable reminders and presentation. Preserve the DOS scene pointer
    # assignment at 11771, and exercise the original CS jump table.
    write(0x1b17a, bytes([0xc3]))
    write(0x12ffb, bytes([0xc3]))
    write(0x11774, bytes([0xc3]))
    for _ in range(22):
        stage = data.read(1)[0]
        write(0x20000, data.read(0x1261))
        write(0x2477a, bytes(2))
        reg(AX, stage)
        if stage == 1:
            # Action 11 calls 1100B directly. The jump table starts at stage four.
            reg(SI, 0xaa76)
            write(0x2aa76, bytes(1))
            run(0x1a219)
        else:
            run(0x1121f)
        compare(f'stage {stage} world', read(0x20000,0x1261))
        compare(f'stage {stage} scene', read(0x2477a,2))
    print('22 story stage handlers matched, world bytes and scene selection')
    for i in range(2048):
        write(0x2002a, data.read(1))
        write(0x20100, data.read(28))
        write(0x208aa, data.read(54))
        write(0x22110, pack('<5H',79,0,78,0,80))
        reg(SI, 0x8aa)
        run(0x17847)
        for j in range(3):
            compare(f'chief menu {i}, row {j+1}', read(0x22110+4*j,2))
    print('2048 DOS chief menu states matched, including disabled flags')
    # Stub the two panel display calls after building the command list.
    write(0x1d316,b'\xc3')
    write(0x1d338,b'\xc3')
    write(0x21f7e,exe[0xf6b0+0x1f7e:0xf6b0+0x1f7e+20])
    for i in range(512):
        actor=i&15
        offset=0xfd8+actor*16
        write(0x20012,pack('<H',0x1000 if i&64 else 0))
        write(0x2000a,bytes([16 if i&128 else 0]))
        write(0x20000+offset+14,bytes([actor,(i&48)<<2]))
        flags=read(0x210a7,1)[0]&0xc0
        write(0x210a7,bytes([flags|(16 if i&256 else 0)]))
        reg(SI,offset)
        run(0x190bd)
        for j in range(5):
            compare(f'actor menu {i}, row {j}',read(0x21f80+4*j,2))
    print('512 DOS actor menu states matched, including repeat and captive commands')
    if data.read():
        raise ValueError("Unexpected trailing probe data")

if __name__ == '__main__':
    check(sys.argv[1] if len(sys.argv)>1 else 'build/Release/dos_probe.exe')

