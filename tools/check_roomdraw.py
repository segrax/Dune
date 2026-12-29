"""Compare the panel loops, the desert sun and the SAL layout selection.

117E6, 1181E and 11803 run with only 1E387 wait_ticks replaced. Each
wait compares the back page and the presented panel against play.c's
advance_panel_animation, rewind_panel_animation and
retract_panel_over_saved_strip at their wait_ticks(8). 137AD runs with
the real sheet selector and DNVGA and is compared against rescue.c's
draw_desert_sun. 1A541 runs whole against close_options, and 139B9 (after 13971) against room_sky's
target palette. 1DC20 update_cursor runs with only the driver's erase
and draw replaced. 12D74 runs before 137B5 for every room of
room_probe --rooms with only 1F0B9's disk read supplied, and the
playfield is compared against location_draw."""
from io import BytesIO
from pathlib import Path
from struct import pack, unpack_from
from subprocess import check_output
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
from unicorn import x86_const as reg
from check_attack import CS, DS, SHEET, SCREEN, VGA, resource
from check_save import EXE
import check_location


def panel(trace,driver,icons):
    cpu=Uc(UC_ARCH_X86,UC_MODE_16)
    cpu.mem_map(0,0x100000)
    write,read=cpu.mem_write,cpu.mem_read
    write(CS,EXE.read_bytes()[0x200:])
    write(VGA+0x100,driver)
    write(VGA+0x1a1,b"\0")
    write(SHEET,icons)
    write(DS+0xdbb0,icons[:2]+pack("<H",SHEET//16))
    front,saved=0x60000,0x70000
    write(DS+0xdbd6,pack("<5H",SCREEN//16,front//16,SCREEN//16,0,saved//16))
    write(DS+0x2784,bytes(2))
    write(DS+0x2570,bytes(2))
    write(DS+0x227d,b"\0")
    write(DS+0xd834,pack("<4H",0,0,320,200))
    for i in range(48):
        write(DS+0x38b5+4*i,pack("<HH",0x100+3*i,VGA//16))
    for r,v in ((reg.UC_X86_REG_CS,CS),(reg.UC_X86_REG_DS,DS),(reg.UC_X86_REG_SS,DS)):
        cpu.reg_write(r,v//16)

    def call(entry):
        write(DS+0xfffc,pack("<H",0xf400))
        cpu.reg_write(reg.UC_X86_REG_SP,0xfffc)
        cpu.emu_start(entry,0x1f400,count=1000000)
        if cpu.reg_read(reg.UC_X86_REG_IP)!=0xf400:
            raise ValueError(f"{entry:x} failed to return")

    def compare(label,dos):
        native=trace.read(64000)
        if native!=dos:
            if len(native)!=64000:
                raise ValueError(f"{label}: truncated trace")
            i=next(i for i,v in enumerate(dos) if native[i]!=v)
            raise ValueError(f"{label} ({i%320},{i//320}) DOS {dos[i]} C {native[i]}")
        return native

    label=""
    waits=0
    def wait(cpu,address,size,user):
        nonlocal waits
        pose=read(DS+0xe8,1)[0]
        if cpu.reg_read(reg.UC_X86_REG_AX)!=8 or trace.read(1)!=b"\1":
            raise ValueError(f"{label}: unexpected wait at pose {pose}")
        page=compare(f"{label} wait {waits} pose {pose}",bytes(read(SCREEN,64000)))
        for y in range(137,160):
            start=320*y+150
            if read(front+start,20)!=page[start:start+20]:
                raise ValueError(f"{label} pose {pose} presentation at row {y}")
        waits+=1

    write(0x1e387,b"\xc3")
    cpu.hook_add(UC_HOOK_CODE,wait,begin=0x1e387,end=0x1e387)
    base=bytes((i*13+i//320)&255 for i in range(64000))
    cases=total=0
    for n,entry in enumerate((0x117e6,0x1181e,0x11803)):
        for start in range(11):
            for flag in range(1 if n==1 else 3):
                label=f"{entry:X} from {start} flag {flag}"
                write(SCREEN,base)
                write(saved,base)
                write(DS+0x11c9,bytes([flag if n==0 else 0]))
                write(DS+0x28e7,bytes([flag if n==2 else 0]))
                write(DS+0xce66,b"\0")
                call(0x11834)
                write(DS+0xe8,bytes([start]))
                call(0x11797)
                write(front,bytes(read(SCREEN,64000)))
                waits=0
                call(entry)
                if trace.read(1)!=b"\0":
                    raise ValueError(f"{label}: C waited more than DOS ({waits})")
                if trace.read(1)!=read(DS+0xe8,1) or read(DS+0xce66,1)!=b"\0":
                    raise ValueError(f"{label}: final pose or CE66")
                compare(f"{label} final",bytes(read(SCREEN,64000)))
                cases+=1
                total+=waits
    write(DS+0x11c9,b"\0")
    write(DS+0x28e7,b"\0")
    # 1A541 close_options: 28E8, 1DAA3, 1D95B and 1C4F0 on 2886.
    closes=0
    for captions in range(3):
        for frame in (0,5,10):
            for opening in (0,1):
                write(front,base)
                write(SCREEN,bytes((i*5+i//320*3+captions)&255 for i in range(64000)))
                write(DS+0x28e7,bytes([captions]))
                write(DS+0x28e8,b"\xee")
                write(DS+0x227d,bytes([opening]))
                write(DS+0xe8,bytes([frame]))
                write(DS+0xdc58,pack("<H",0x1234))
                write(DS+0x2570,pack("<H",0x1a9e))
                call(0x1a541)
                label=f"1A541 captions {captions} pose {frame} opening {opening}"
                state=trace.read(4)
                dos=read(DS+0x28e8,1)+bytes([read(DS+0xdc58,2)!=bytes(2)])+read(DS+0x2570,2)
                if state!=dos:
                    raise ValueError(f"{label}: C {state.hex()} DOS {dos.hex()}")
                compare(label,bytes(read(front,64000)))
                closes+=1
    write(DS+0x28e7,b"\0")
    write(DS+0x227d,b"\0")
    return cases,total,closes


def sun(trace,driver,data):
    cpu=check_location.setup(driver)
    write,read=cpu.mem_write,cpu.mem_read
    write(0x60000,data+bytes(3))
    write(0x2d844+4*0x22,data[:2]+pack("<H",0x6000))
    write(0x2dbd6,pack("<5H",0x5000,0x5000,0x5000,0,0x5000))
    write(0x2d834,pack("<4H",0,0,320,200))
    for n in range(3):
        page=bytes((0 if n==0 else i*7+i//320 if n==1 else 255-i%251)&255
                   for i in range(64000))
        write(0x50000,page)
        write(0x405bf,bytes(768))
        write(0x2fff0,pack("<H",0xf400))
        cpu.reg_write(reg.UC_X86_REG_SP,0xfff0)
        cpu.emu_start(0x137ad,0x1f400,count=2000000)
        if cpu.reg_read(reg.UC_X86_REG_IP)!=0xf400:
            raise ValueError(f"137AD stopped at {cpu.reg_read(reg.UC_X86_REG_IP):x}")
        for part,dos in (("pixel",read(0x50000,64000)),("DAC",read(0x405bf,768))):
            native=trace.read(len(dos))
            if native!=dos:
                i=next(i for i,v in enumerate(dos) if native[i]!=v)
                raise ValueError(f"137AD pass {n} {part} {i}, C {native[i]} DOS {dos[i]}")
    return 3


def cursor(trace):
    """1DC20 with 1DC6A and 1D6FE; 38C5 erase and 38C1 draw are leaves."""
    cpu=check_location.setup(b"")
    write,read=cpu.mem_write,cpu.mem_read
    write(0x1f500,b"\xcb\xcb")
    write(0x238c1,pack("<HHHH",0xf500,0x1000,0xf501,0x1000))
    calls=[]
    cpu.hook_add(UC_HOOK_CODE,lambda uc,a,s,u: calls.append(a),begin=0x1f500,end=0x1f501)
    write(0x24723,b"\0")
    count=0
    while record:=trace.read(21):
        mixer,rectangle,*words=unpack_from("<BB8H",record)
        visible,offset=unpack_from("<BH",record,18)
        rect,(x,y,cx,cy)=words[:4],words[4:8]
        write(0x228be,bytes([mixer]))
        write(0x2f800,pack("<4H",*rect))
        write(0x2dc58,pack("<H",0xf800 if rectangle else 0))
        write(0x2dc36,pack("<HH",x,y))
        write(0x2dc42,pack("<HH",cx,cy))
        write(0x2dc46,bytes([visible]))
        write(0x22582,pack("<H",offset))
        calls.clear()
        write(0x2fff0,pack("<H",0xf400))
        cpu.reg_write(reg.UC_X86_REG_SP,0xfff0)
        cpu.emu_start(0x1dc20,0x1f400,count=10000)
        if cpu.reg_read(reg.UC_X86_REG_IP)!=0xf400:
            raise ValueError("1DC20 did not return")
        native=trace.read(8)
        drawn=0x1f500 in calls
        if calls not in ([],[0x1f500],[0x1f501,0x1f500]) or (0x1f501 in calls)!=(drawn and visible<128):
            raise ValueError(f"1DC20 case {count}: driver calls {calls}")
        dos=bytes([drawn])+bytes(read(0x2dc42,5))+bytes(read(0x22582,2))
        if native!=dos:
            raise ValueError(f"1DC20 case {count} {record.hex()}: C {native.hex()} DOS {dos.hex()}")
        count+=1
        if count==4000:
            break
    return count


def layouts(trace,expected):
    """Let 12D74 choose and relocate the SAL layout before 137B5."""
    cpu=check_location.setup(resource(trace))
    write,read=cpu.mem_write,cpu.mem_read
    raw=dict(zip(("PALACE","SIET","HARK","VILG"),(resource(trace) for _ in range(4))))
    sheets={}
    while (sheet:=trace.read(1)[0])!=255:
        sheets[sheet]=resource(trace)
    write(0x137ee,b"\xc3")
    base=0x60000
    for idx,data in sheets.items():
        write(base,data+bytes(3))
        write(0x2d844+4*idx,data[:2]+pack("<H",base>>4))
        base+=(len(data)+18)&~15
    loaded=[]
    # 1F0B9 reads resource SI from disk to ES:DI. Supply the file.
    def load(cpu,address,size,user):
        si=cpu.reg_read(reg.UC_X86_REG_SI)
        entry=unpack_from("<H",read(0x20000+0x31ff+2*si,2))[0]
        name=bytes(read(0x20000+entry+2,16)).split(b".")[0].decode()
        loaded.append(name)
        target=cpu.reg_read(reg.UC_X86_REG_ES)*16+cpu.reg_read(reg.UC_X86_REG_DI)
        write(target,raw[name])
    write(0x1f0b9,b"\xc3")
    cpu.hook_add(UC_HOOK_CODE,load,begin=0x1f0b9,end=0x1f0b9)
    count=0
    names=set()
    while world:=trace.read(0x1261):
        session=trace.read(0x188)
        aircraft=trace.read(1)
        native=[trace.read(48640),trace.read(93),trace.read(768)]
        room,kind,_,site=world[4:8]
        if count%4:
            count+=1
            continue
        count+=1
        write(0x2bc6e,bytes(0x400))
        write(0x2144c,b"\xff")
        write(0x20000,world)
        write(0x246d6,session)
        write(0x246ff,aircraft)
        write(0x21150,world[0x114e:0x1150])
        # location_draw takes the site; 12D74 reads it from 114E.
        write(0x2114e,pack("<H",0x100+28*(site-1)))
        write(0x22784,b"\xff\xff")
        write(0x2dbb4,b"\xff")
        write(0x405bf,bytes(768))
        write(0x50000,b"\xa5"*64000)
        write(0x2dc6a,bytes(8))
        loaded.clear()
        for entry in (0x12d74,0x137b5):
            write(0x2fff0,pack("<H",0xf400))
            cpu.reg_write(reg.UC_X86_REG_SP,0xfff0)
            cpu.emu_start(entry,0x1f400,count=5000000)
            if cpu.reg_read(reg.UC_X86_REG_IP)!=0xf400:
                raise ValueError(f"site {site} room {room}: {entry:x} did not return")
        names.update(loaded)
        dos=[read(0x50000,48640),read(0x247f8,92)+read(0x2476c,1),read(0x405bf,768)]
        for part,c,d in zip(("pixel","anchor","DAC"),native,dos):
            if c!=d:
                i=next(i for i,n in enumerate(c) if n!=d[i])
                raise ValueError(f"12D74 site {site} room {room}: {part} {i}, C {c[i]} DOS {d[i]}")
    # 139B9 from 138AA: the sky bank chosen by 13971 into the driver's
    # target palette at 2BFh, with the DAC ranges of 22E3 and 227D.
    skies=0
    for desert in (0,1):
        for opening in (0,1):
            for bank in range(8,41):
                write(0x222e3,bytes([desert]))
                write(0x2227d,bytes([opening]))
                for entry in (0x13971,0x139b9):
                    if entry==0x139b9:
                        write(0x402bf,bytes((i%64) for i in range(768)))
                    write(0x2fff0,pack("<H",0xf400))
                    cpu.reg_write(reg.UC_X86_REG_SP,0xfff0)
                    cpu.reg_write(reg.UC_X86_REG_BX,bank)
                    cpu.emu_start(entry,0x1f400,count=1000000)
                    if cpu.reg_read(reg.UC_X86_REG_IP)!=0xf400:
                        raise ValueError(f"{entry:x} did not return")
                dos=read(0x402bf,768)
                c=expected.read(768)
                if c!=dos:
                    i=next(i for i,n in enumerate(dos) if c[i]!=n)
                    raise ValueError(f"139B9 bank {bank} desert {desert} opening {opening}: "
                                     f"{i}, C {c[i]} DOS {dos[i]}")
                skies+=1
    write(0x2227d,b"\0")
    cursors=cursor(expected)
    if expected.read(1):
        raise ValueError("Extra native data")
    if count!=804 or len(names)!=4:
        raise ValueError(f"Incomplete layout coverage {count} {names}")
    return count//4,skies,cursors


if __name__=="__main__":
    probe=Path(sys.argv[1]) if len(sys.argv)>1 else Path("build/Release/roomdraw_probe.exe")
    rooms=Path(sys.argv[2]) if len(sys.argv)>2 else probe.with_name("room_probe.exe")
    trace=BytesIO(check_output([probe.resolve()],cwd=EXE.parents[1]))
    driver,icons,sheet=resource(trace),resource(trace),resource(trace)
    cases,waits,closes=panel(trace,driver,icons)
    passes=sun(trace,driver,sheet)
    count,skies,cursors=layouts(BytesIO(check_output([rooms.resolve(),"--rooms"],cwd=EXE.parents[1])),trace)
    print(f"Matched {cases} panel loops with {waits} waits, {closes} option closes, {passes} desert suns, "
          f"{count} rooms laid out by 12D74, {skies} sky targets and {cursors} cursor updates")
