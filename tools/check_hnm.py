"""Compare the CD movie decoder against original DOS code and DNVGA.

Supply each block in resident memory. This isolates the decoder from
CD streaming, command timing and scene-specific composition.
"""
from argparse import ArgumentParser
from hashlib import sha256
from pathlib import Path
from struct import pack, unpack, unpack_from
from subprocess import Popen, PIPE

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
from unicorn import x86_const as reg

from check_attack import CS, DS, SCREEN, VGA, resource, EXE_HASH


def captions(cpu, scenes, narration):
    """Call 1CF22 on every displayed frame using the seven IRUL sheets."""
    write, read, setreg = cpu.mem_write, cpu.mem_read, cpu.reg_write
    with Popen([scenes.resolve(), "--captions"], stdout=PIPE) as process:
        trace = process.stdout
        for language in range(1, 8):
            sheet = resource(trace)
            write(0x30000, sheet)
            write(DS+0xdbb0, sheet[:2]+pack("<H", 0x3000))
            write(DS+0xdbd8, pack("<HH", SCREEN//16, SCREEN//16))
            write(DS+0x3622, pack("<H", 0x35a8))
            write(SCREEN, bytes(65536))
            for frame in range(1, 1320):
                write(DS+0xdbe8, pack("<H", frame))
                setreg(reg.UC_X86_REG_SP, 0xfffc)
                cpu.emu_start(0x1cf22, 0x1cf30, count=200000)
                if cpu.reg_read(reg.UC_X86_REG_IP) != 0xcf30:
                    raise RuntimeError("Caption routine failed")
                actual = trace.read(3200)
                expected = read(SCREEN+190*320, 3200)
                if actual != expected:
                    i = next(i for i, v in enumerate(expected) if actual[i]!=v)
                    raise ValueError(f"IRUL{language} frame {frame} at {i%320},{190+i//320}: "
                                     f"DOS={expected[i]} C={actual[i]}")
                if language==1 and frame==125:
                    if trace.read(64000) != narration[:190*320]+expected:
                        raise ValueError("Irulan frame 125 composition differs")
        if trace.read(1) or process.wait():
            raise ValueError("Caption trace failed")
    print("Matched 9,233 Irulan caption strips and complete frame 125")


def check(exe, index, name, trace, scenes=None):
    ds = exe[0xf6b0:]
    driver=resource(trace)
    film=trace.read(unpack("<I",trace.read(4))[0])
    cpu=Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0,0x100000)
    write,read,setreg=cpu.mem_write,cpu.mem_read,cpu.reg_write
    write(CS,exe[512:])
    # Relocate the MOV AX,seg data in test_voice_device.
    write(CS+0xae32,pack("<H",DS//16))
    write(VGA+0x100,driver)
    write(VGA+0x1a1,b"\x00")
    for i in range(48):
        write(DS+0x38b5+4*i,pack("<HH",0x100+3*i,VGA//16))
    setreg(reg.UC_X86_REG_SS,DS//16)
    write(DS+0xfffc,pack("<H",0xf400))
    def run(addr):
        setreg(reg.UC_X86_REG_CS,CS//16)
        setreg(reg.UC_X86_REG_DS,DS//16)
        setreg(reg.UC_X86_REG_SP,0xfffc)
        cpu.emu_start(addr,CS+0xf400,count=3000000)
        if cpu.reg_read(reg.UC_X86_REG_IP)!=0xf400:
            raise RuntimeError(f"{addr:x} failed")
    write(SCREEN,bytes(range(256))*250)
    write(VGA+0x5bf,bytes(v>>2 for i in range(256) for v in (i,255-i,i)))
    write(DS+0xdbd6,pack("<HHH",0x6000,0x5000,0x5000))
    write(DS+0xdc32,pack("<H",0x6000))
    write(DS+0xce74,pack("<H",65535))
    write(DS+0xdbc8,pack("<H",1))
    desc=unpack_from("<H",ds,0x33a3+2*index)[0]
    # Suppress the worm and navigation compositors at 14AEB/14AFD.
    # These frames unpack directly to the drawing page.
    flags=ds[desc]
    write(DS+0xdbfe,pack("<BBH",flags&~0x30,ds[desc+1],index))
    write(DS+0xd834,pack("<4H",0,0,320,200))
    write(DS+0xdbb4,b"\xff")
    pos=unpack_from("<H",film)[0]
    write(0x70000,film[:pos])
    setreg(reg.UC_X86_REG_ES,0x7000)
    setreg(reg.UC_X86_REG_SI,2)
    run(0x1c1ba)
    f=0
    while pos<len(film):
        length=unpack_from("<H",film,pos)[0]
        if not 2<=length<=len(film)-pos:
            raise ValueError(f"{name} bad block length at {pos}")
        f+=1
        write(0x70000,film[pos:pos+length])
        pos+=length
        write(DS+0xdc0c,pack("<HHHHHHHH",0,0x7000,0,0x7000,0,0,0,length))
        run(0x1caa0)
        if read(DS+0xdc1e,2)!=b'\xff\xff':
            run(0x1ce3b)
        run(0x1cc96)
        actual=trace.read(64768)
        if len(actual)!=64768:
            raise ValueError(f"{name} truncated trace at frame {f}")
        expected=read(SCREEN,64000)+read(VGA+0x5bf,768)
        if index==25 and f==125 and scenes:
            # scene_open clears the viewport. The decoder fixture above
            # uses a patterned page, so retain only the written samples.
            narration = bytearray(64000)
            for y in range(5,187,2):
                line = slice(y*320, (y+1)*320, 2)
                narration[line] = expected[line]
        if actual!=expected:
            i=next(i for i,v in enumerate(expected) if v!=actual[i])
            where = f"pixel {i%320},{i//320}" if i<64000 else f"DAC byte {i-64000}"
            raise ValueError(f"{name} frame {f} {where}: DOS={expected[i]} native={actual[i]}")
    if not f or trace.read(1):
        raise ValueError(f"{name} unexpected trace length")
    if index==25 and scenes:
        captions(cpu, scenes, narration)
    return f


def compare(native, indices, scenes):
    exe = Path("data/DNCDPRG.EXE").read_bytes()
    if sha256(exe).hexdigest()!=EXE_HASH:
        raise ValueError("Expected DNCDPRG.EXE CD 3.7")
    ds = exe[0xf6b0:]
    count = 0
    for index in indices:
        desc = unpack_from("<H",ds,0x33a3+2*index)[0]
        name = ds[desc+2:].split(b"\0",1)[0].decode("ascii")
        with Popen([native.resolve(),"--dos",str(index)],stdout=PIPE) as process:
            frames = check(exe,index,name,process.stdout,scenes)
            if process.wait():
                raise RuntimeError(f"Native decoder failed for {name}")
        count += frames
        print(f"{index:2d} {name} {frames} frames matched",flush=True)
    print(f"Matched {count} HNM pages and palettes across {len(indices)} descriptors")


if __name__=="__main__":
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("test",type=Path,nargs="?",default=Path("build/Release/decode_test.exe"))
    parser.add_argument("--ids",nargs="+",type=int,choices=range(1,37))
    parser.add_argument("--scenes",type=Path)
    args = parser.parse_args()
    compare(args.test,args.ids or range(1,37),args.scenes)
