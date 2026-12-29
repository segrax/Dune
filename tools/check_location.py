"""Compare complete SAL playfields, including sprite and cast ordering."""
from hashlib import sha256
from io import BytesIO
from pathlib import Path
from struct import pack, unpack_from
from subprocess import check_output
import sys
from unicorn import UC_HOOK_CODE, Uc, UC_ARCH_X86, UC_MODE_16
from unicorn.x86_const import (UC_X86_REG_CS as CS, UC_X86_REG_DS as DS,
    UC_X86_REG_SS as SS, UC_X86_REG_IP as IP, UC_X86_REG_SP as SP,
    UC_X86_REG_ES as ES, UC_X86_REG_AL as AL)
from check_save import EXE, DIGEST
from check_attack import resource


def setup(driver):
    exe=EXE.read_bytes()
    if sha256(exe).hexdigest()!=DIGEST:
        raise ValueError("Expected the supplied CD executable")
    cpu=Uc(UC_ARCH_X86,UC_MODE_16)
    cpu.mem_map(0,0x100000)
    write,read,reg=cpu.mem_write,cpu.mem_read,cpu.reg_write
    write(0x10000,exe[512:0xf6b0])
    write(0x20000,exe[0xf6b0:0x1336c])
    write(0x40100,driver)
    write(0x401a1,bytes(4))
    for i in range(48):
        write(0x238b5+4*i,pack("<HH",0x100+3*i,0x4000))
    write(0x2dbda,pack("<H",0x5000))
    reg(ES,0x2000)
    write(0x2227d,b"\0")
    reg(CS,0x1000)
    reg(DS,0x2000)
    reg(SS,0x2000)
    return cpu


def commands(trace):
    cpu=setup(b"")
    for n in range(512):
        world=trace.read(0x1261)
        cpu.mem_write(0x20000,world)
        cpu.mem_write(0x247a9,trace.read(1))
        cpu.mem_write(0x2fff0,pack("<H",0xf400))
        cpu.reg_write(SP,0xfff0)
        cpu.emu_start(0x12efb,0x1f400,count=100000)
        if cpu.reg_read(IP)!=0xf400:
            raise ValueError(f"Command build stopped at {cpu.reg_read(IP):x}")
        if trace.read(1)!=cpu.mem_read(0x21248,1):
            raise ValueError(f"Menu {n} communications room scene differs")
        expected=[]
        for i in range(6):
            cmd=cpu.mem_read(0x21f10+4*i,2)
            if cmd==bytes(2):
                break
            expected.append(int.from_bytes(cmd,"little"))
        count=trace.read(1)[0]
        actual=list(unpack_from(f"<{count}H",trace.read(count*2)))
        if expected!=actual:
            raise ValueError(f"Menu {n} C {actual}, DOS {expected}")
    if trace.read(1):
        raise ValueError("Extra menu cases")
    print("Matched 512 DOS location menus including disabled actions and transmission scenes")


def exterior(trace):
    cpu=setup(resource(trace))
    write,read=cpu.mem_write,cpu.mem_read
    write(0x60000,resource(trace))
    write(0x2dcfe,pack("<HH",0x62fc,0x6000))
    write(0x24948,trace.read(99*8))
    sheets={}
    while (idx:=trace.read(1)[0])!=255:
        sheets[idx]=resource(trace)
    # Provide the sheet chosen by DOS in a reusable segment. Keep the
    # harvester and the saved background in separate resident segments.
    def install(idx,segment):
        data=sheets[idx]
        write(segment*16,data+bytes(3))
        write(0x2d844+4*idx,data[:2]+pack("<H",segment))
    install(41,0xa000)
    install(49,0x8000)
    chosen=set()
    def load_sheet(cpu,address,size,user):
        idx=cpu.reg_read(AL)
        chosen.add(idx)
        install(idx,0x7000)
    cpu.hook_add(UC_HOOK_CODE,load_sheet,begin=0x1c2f2,end=0x1c2f2)
    write(0x2dbd6,pack("<5H",0x5000,0x5000,0x5000,0,0x9000))
    write(0x221da,pack("<H",0x21be))
    write(0x221be,pack("<H",0x1f0e))
    write(0x1ab15,b"\xc3")
    count=active=parked=0
    while world:=trace.read(0x1261):
        count+=1
        write(0x20000,world)
        write(0x246d6,trace.read(0x188))
        write(0x22784,b"\xff\xff")
        write(0x2dbb4,b"\xff")
        write(0x405bf,bytes(768))
        write(0x50000,b"\xa5"*64000)
        write(0x2dc6a,bytes(8))
        write(0x2fff0,pack("<H",0xf400))
        cpu.reg_write(SP,0xfff0)
        cpu.emu_start(0x137b5,0x1f400,count=5000000)
        label=f"exterior {(count-1)//8+1}, pass {world[7]}"
        if cpu.reg_read(IP)!=0xf400:
            raise ValueError(f"{label} stopped at {cpu.reg_read(CS):x}:{cpu.reg_read(IP):x}")
        visible=read(0x200f6,1)
        workers=read(0x24733,2)
        if visible[0]:
            if world[7]<=workers[0]:
                active+=1
                if read(0x2dc6a,8)!=pack("<4H",1,16,0,0x4bb9):
                    raise ValueError(f"{label} missing harvester timer")
            else:
                parked+=1
        for part,dos in (("pixel",read(0x50000,48640)),("machinery",visible+workers),
                         ("DAC",read(0x405bf,768))):
            native=trace.read(len(dos))
            if native!=dos:
                i=next(i for i,n in enumerate(dos) if n!=native[i])
                raise ValueError(f"{label} {part} {i}, C {native[i]} DOS {dos[i]}")
    if count!=560 or not active or not parked:
        raise ValueError("Incomplete exterior coverage")
    print(f"Matched {count} walking pages and palettes, {len(chosen)} sheets, "
          f"{active} active and {parked} idle harvesters")


def check(trace):
    cpu=setup(resource(trace))
    write,read,reg=cpu.mem_write,cpu.mem_read,cpu.reg_write
    layouts=[resource(trace) for _ in range(4)]
    sheets={}
    while (sheet:=trace.read(1)[0])!=255:
        sheets[sheet]=resource(trace)
    # Display the site backdrop but leave later running machinery out.
    write(0x137ee,b"\xc3")
    # Install the decompressed sheets as resident entries. The original
    # sheet selector still performs all palette programming and swaps.
    base=0x60000
    for idx,data in sheets.items():
        if base+len(data)+3>0x100000:
            raise ValueError("Resident sheet storage exceeded")
        write(base,data+bytes(3))
        write(0x2d844+4*idx,data[:2]+pack("<H",base>>4))
        base+=(len(data)+18)&~15
    count=0
    rooms=set()
    while world:=trace.read(0x1261):
        count+=1
        session=trace.read(0x188)
        aircraft=trace.read(1)
        native=[trace.read(48640),trace.read(93),trace.read(768)]
        room,kind,_,site=world[4:8]
        label=f"site {site}, room {room}, pass {(count-1)%4}"
        rooms.add((site,room))
        layout=bytearray(layouts[0 if kind==32 else 1 if kind<32 else 2 if kind>=40 else 3])
        for i in range(0,unpack_from("<H",layout)[0],2):
            layout[i:i+2]=pack("<H",0xbc6e+unpack_from("<H",layout,i)[0])
        write(0x2bc6e,bytes(layout))
        write(0x20000,world)
        write(0x246d6,session)
        write(0x246ff,aircraft)
        # The location under the player also supplies the exterior.
        write(0x21150,world[0x114e:0x1150])
        write(0x22784,b"\xff\xff")
        write(0x2dbb4,b"\xff")
        write(0x405bf,bytes(768))
        write(0x50000,b"\xa5"*64000)
        write(0x2dc6a,bytes(8))
        write(0x2fff0,pack("<H",0xf400))
        reg(SP,0xfff0)
        cpu.emu_start(0x137b5,0x1f400,count=5000000)
        if cpu.reg_read(IP)!=0xf400:
            raise ValueError(f"{label} stopped at {cpu.reg_read(CS):x}:{cpu.reg_read(IP):x}")
        expected=pack("<4H",1,12,0,0xc0b6) if kind<32 and room==4 else bytes(8)
        if read(0x2dc6a,8)!=expected:
            raise ValueError(f"{label} unexpected timer {read(0x2dc6a,8).hex()}")
        dos=[read(0x50000,48640),read(0x247f8,92)+read(0x2476c,1),read(0x405bf,768)]
        for part,c,d in zip(("pixel","anchor or chief slot","DAC"),native,dos):
            if len(c)!=len(d):
                raise ValueError(f"{label}: truncated {part} trace")
            if c!=d:
                i=next(i for i,n in enumerate(c) if n!=d[i])
                at=f"({i%320},{i//320})" if part=="pixel" else str(i)
                raise ValueError(f"{label}: {part} {at}, C {c[i]} DOS {d[i]}")
    if count!=804 or len(rooms)!=201 or {s for s,r in rooms}!=set(range(1,71)):
        raise ValueError(f"Incomplete room coverage, {len(rooms)} rooms, {count} renders")
    print(f"Matched {count} DOS rooms including all playfield pixels, palettes, anchors and chief slot")


if __name__=="__main__":
    probe=Path(sys.argv[1]) if len(sys.argv)>1 else Path("build/Release/room_probe.exe")
    commands(BytesIO(check_output([probe.resolve(),"--commands"],cwd=EXE.parents[1])))
    check(BytesIO(check_output([probe.resolve(),"--rooms"],cwd=EXE.parents[1])))
    exterior(BytesIO(check_output([probe.resolve(),"--exterior"],cwd=EXE.parents[1])))
