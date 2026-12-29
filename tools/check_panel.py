"""Compare the centrepiece and its animation against CD 3.7 and DNVGA."""
from hashlib import sha256
from io import BytesIO
from pathlib import Path
from struct import pack, unpack
from subprocess import check_output
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
from unicorn import x86_const as reg
from check_attack import CS, DS, SHEET, SCREEN, VGA, resource
from check_save import EXE, DIGEST


def dissolve(driver,old,new,before,after,compare):
    """Run the full-height 34h effect between the panel dip and rise."""
    cpu=Uc(UC_ARCH_X86,UC_MODE_16)
    cpu.mem_map(0,0x100000)
    write,read=cpu.mem_write,cpu.mem_read
    write(VGA+0x100,driver)
    write(VGA+0x1a3,b"\0\0")
    write(VGA+0x1be,b"\1"*257)
    write(VGA+0x2bf,before+after)
    write(SCREEN,old)
    write(SHEET,new)
    for name,value in dict(CS=VGA>>4,SS=DS>>4,DS=SHEET>>4,ES=SCREEN>>4,
                           AX=0x34,SP=0xff00,BP=0xce7a,SI=0x6000).items():
        cpu.reg_write(getattr(reg,"UC_X86_REG_"+name),value)
    write(DS+0xff00,pack("<HH",0xff00,VGA>>4))
    dac=bytearray(before)
    passes=0

    def output(cpu,addr,size,user):
        start=3*cpu.reg_read(reg.UC_X86_REG_BX)
        count=3*cpu.reg_read(reg.UC_X86_REG_CX)
        dac[start:start+count]=read(VGA+cpu.reg_read(reg.UC_X86_REG_DX),count)

    def wait(cpu,addr,size,user):
        nonlocal passes
        compare(f"34h pass {passes}",read(SCREEN,64000),dac)
        passes+=1

    for offset,callback in [(0xb68,output),(0x2572,wait)]:
        write(VGA+offset,b"\xc3")
        cpu.hook_add(UC_HOOK_CODE,callback,begin=VGA+offset,end=VGA+offset)
    cpu.emu_start(VGA+0x25e7,VGA+0xff00,count=20000000)
    if passes!=32:
        raise ValueError(f"34h saw {passes} of 32 waits")


def check(native):
    exe=EXE.read_bytes()
    if sha256(exe).hexdigest()!=DIGEST:
        raise ValueError("Expected supplied DNCDPRG.EXE CD 3.7")
    trace=BytesIO(check_output([native.resolve()],cwd=EXE.parents[1]))
    driver,icons=resource(trace),resource(trace)
    cpu=Uc(UC_ARCH_X86,UC_MODE_16)
    cpu.mem_map(0,0x100000)
    write,read=cpu.mem_write,cpu.mem_read
    write(CS,exe[0x200:])
    write(VGA+0x100,driver)
    write(VGA+0x1a1,b"\0")
    write(SHEET,icons)
    write(DS+0xdbb0,icons[:2]+pack("<H",SHEET//16))
    front,saved=0x60000,0x70000
    write(DS+0xdbd6,pack("<5H",SCREEN//16,front//16,SCREEN//16,0,saved//16))
    write(DS+0x2784,bytes(2))
    write(DS+0x2570,bytes(2))
    write(DS+0x227d,b"\0")
    write(DS+0x28e7,b"\0")
    write(DS+0xce66,b"\0")
    write(DS+0x11c9,b"\0")
    write(DS+0xd834,pack("<4H",0,0,320,200))
    write(DS+0xfffc,pack("<H",0xf400))
    for i in range(48):
        write(DS+0x38b5+4*i,pack("<HH",0x100+3*i,VGA//16))
    for r,v in ((reg.UC_X86_REG_CS,CS),(reg.UC_X86_REG_DS,DS),(reg.UC_X86_REG_SS,DS)):
        cpu.reg_write(r,v//16)

    def call(entry):
        cpu.reg_write(reg.UC_X86_REG_SP,0xfffc)
        cpu.emu_start(entry,0x1f400,count=1000000)
        if cpu.reg_read(reg.UC_X86_REG_IP)!=0xf400:
            raise ValueError(f"{entry:x} failed to return")

    def compare(label,dos=None,dac=None):
        if dos is None:
            dos=read(SCREEN,64000)
        actual=trace.read(64000)
        if len(actual)!=64000:
            raise ValueError("Truncated centrepiece trace")
        if dos!=actual:
            i=next(i for i,v in enumerate(dos) if actual[i]!=v)
            raise ValueError(f"{label} ({i%320},{i//320}) DOS {dos[i]} C {actual[i]}")
        if dac is not None and trace.read(768)!=dac:
            raise ValueError(f"{label} palette")
        return actual

    base=bytes((i*13+i//320)&255 for i in range(64000))
    write(saved,base)
    for pose in range(11):
        write(SCREEN,base)
        write(DS+0xe8,bytes([pose]))
        call(0x11797)
        compare(f"11797 pose {pose}")

    # Replace only the blocking time service. Each wait follows a refresh
    # and a real driver transfer to the visible page.
    poses=[]
    palette=None
    def wait(cpu,address,size,user):
        pose=read(DS+0xe8,1)[0]
        poses.append(pose)
        if cpu.reg_read(reg.UC_X86_REG_AX)!=8:
            raise ValueError(f"Unexpected wait at pose {pose}")
        page=compare(f"{entry:x} pose {pose}",dac=palette)
        for y in range(137,160):
            start=320*y+150
            if read(front+start,20)!=page[start:start+20]:
                raise ValueError(f"{entry:x} pose {pose} presentation at row {y}")

    write(0x1e387,b"\xc3")
    cpu.hook_add(UC_HOOK_CODE,wait,begin=0x1e387,end=0x1e387)
    for entry in (0x117e6,0x1181e,0x11803):
        poses.clear()
        write(SCREEN,base)
        call(0x11834)
        write(DS+0xe8,bytes([0 if entry==0x117e6 else 10]))
        call(0x11797)
        write(front,bytes(read(SCREEN,64000)))
        call(entry)
        expected=range(1,11) if entry==0x117e6 else range(9,-1,-1)
        if poses!=list(expected) or read(DS+0xce66,1)!=bytes(1):
            raise ValueError(f"{entry:x} invalid sequence {poses}")

    # 19FEC calls 11803 for all modes. Only subtitles (28E7=0)
    # retract the panel, as checked by the three window mixer cases.
    for mode in (1,2):
        poses.clear()
        write(DS+0x28e7,bytes([mode]))
        write(DS+0xe8,bytes([10]))
        call(0x11803)
        if poses or read(DS+0xe8,1)!=bytes([10]):
            raise ValueError(f"11803 retracted panel for mode {mode}")
    write(DS+0x28e7,bytes(1))
    write(DS+0xe8,bytes(1))

    for depth in (10,3,0):
        old,before=trace.read(64000),trace.read(768)
        new,after=trace.read(64000),trace.read(768)
        # The saved still lies behind the centrepiece. Rebuild its
        # exposed rows from the test pattern above the trim at y=148.
        def prepare(page,delta):
            write(SCREEN,page)
            write(front,page)
            write(saved,page)
            for y in range(137,148):
                off=320*y+150
                write(saved+off,bytes((i+delta)&255 for i in base[off:off+20]))

        prepare(old,0)
        poses.clear()
        palette=before
        entry=0x11843
        write(DS+0xe8,bytes([depth]))
        call(entry)
        if poses!=([9] if depth else []) or read(DS+0xe8,1)[0]!=(8 if depth else 0):
            raise ValueError(f"Unexpected dip from {depth}")
        outgoing=bytes(read(front,64000))
        prepare(new,113)
        call(0x117be)
        incoming=bytes(read(front,64000))
        dissolve(driver,outgoing,incoming,before,after,compare)
        palette=after
        entry=0x117e6
        poses.clear()
        call(entry)
        if poses!=list(range(9 if depth else 1,11)):
            raise ValueError(f"Unexpected rise after dip from {depth}")
    # 19673 adds a companion and starts a 16-phase countdown. 19655
    # removes a companion. Test both slots and replacement of the first.
    write(front,trace.read(64000))
    write(DS+0x1152,b"\xff\xff")
    write(DS+0x2222,bytes(2))
    write(DS+0xdcf1,b"\0")
    write(DS+0xdc46,b"\xff")  # cursor already hidden
    count=trace.read(1)[0]
    if count!=39:
        raise ValueError("incomplete companion sequence")
    for index in range(count):
        tick,actor,hidden,changed,phase=unpack("<HbBBB",trace.read(6))
        if actor:
            cpu.reg_write(reg.UC_X86_REG_SI,0xfd8+16*abs(actor))
            call(0x19673 if actor>0 else 0x19655)
        write(DS+0xce7a,pack("<H",tick))
        write(DS+0x1afe,pack("<H",hidden))
        before=read(DS+0x2222,2)
        call(0x1d7b7)
        slots,timers=read(DS+0x1152,2),read(DS+0x2222,2)
        if (trace.read(4)!=slots+timers or read(DS+0xdcf1,1)[0]!=phase or
                changed!=(timers!=before and not hidden)):
            raise ValueError(f"companion state at sample {index} tick {tick} {slots=} {timers=}")
        compare(f"1D7B7 sample {index} tick {tick}",read(front,64000))
    # Press through 1D904 and poll the original repeat loop. Stop just
    # before the far side effects of a handler or the next input poll.
    def poll(entry,x,y,tick):
        write(DS+0xce7a,pack("<H",tick))
        cpu.reg_write(reg.UC_X86_REG_BX,y)
        cpu.reg_write(reg.UC_X86_REG_DX,x)
        cpu.reg_write(reg.UC_X86_REG_SP,0xfffc)
        cpu.emu_start(entry,0x1d93e,count=100000)
        ip=cpu.reg_read(reg.UC_X86_REG_IP)
        if ip not in (0xd820,0xd93e):
            raise ValueError(f"button loop stopped at {ip:x}")
        return ip==0xd93e

    cpu.hook_add(UC_HOOK_CODE,lambda uc,*args: uc.emu_stop(),begin=0x1d820,end=0x1d820)
    write(DS+0x1b18,bytes(2))  # no book hotspot over the globe arrows
    write(DS+0x46d9,bytes(1))
    write(DS+0x2582,pack("<H",0x2584))
    for offset in range(0x1ae6,0x1c36,14):
        if read(DS+offset+9,1)[0]&0x20:
            raise ValueError(f"unexpected alternate image at {offset:x}")
    presses=0
    for art in (0,1):
        for panel in (0x1c76,0x1cca,0x1d72,0x1dc6):
            for index in range(4):
                target=0x1b9c+index*14
                write(DS+0x1b8e,bytes(read(DS+panel,84)))
                left,top,right,bottom,flags,sprite=unpack("<6H",read(DS+target,12))
                if not flags&128:
                    continue
                x,y=(left+right)//2,(top+bottom)//2
                write(DS+target+8,pack("<H",flags|art*0x2000))
                write(DS+0xdc5c,bytes(6))
                write(front,base)
                if not poll(0x1d904,x,y,65486) or cpu.reg_read(reg.UC_X86_REG_DI)!=target:
                    raise ValueError(f"wrong target for {panel:x} arrow {index}")
                held=read(DS+0xdc5c,2)==pack("<H",target)
                if trace.read(1)[0]!=int(held)+2*art or read(DS+target+10,2)!=pack("<H",sprite):
                    raise ValueError("wrong press flags or changed panel record")
                compare(f"1D65A panel {panel:x} arrow {index} art {art}",read(front,64000))
                for tick in (65535,0,1,50,51,52,401):
                    repeat=held and poll(0x1d8c0,x if tick else 0,y,tick)
                    if trace.read(1)[0]!=(index+1 if repeat else 0):
                        raise ValueError(f"1D8DA repeat mismatch at tick {tick}")
                # CD does not call the optional release redraw for plain arrows.
                if art:
                    call(0x1d677)
                    if read(DS+0xdc60,2)!=bytes(2):
                        raise ValueError("release left a saved button")
                compare(f"release panel {panel:x} arrow {index} art {art}",read(front,64000))
                presses+=1
    if trace.read(1):
        raise ValueError("Extra native panel data")
    print("Matched 11 DOS centrepiece poses, 30 panel refreshes, 112 map transition "
          f"pages and palettes, 39 companion frames and timer states, and {presses} button sequences")


if __name__=="__main__":
    check(Path(sys.argv[1]) if len(sys.argv)>1 else Path("build/Release/panel_probe.exe"))
