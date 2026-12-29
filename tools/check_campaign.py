"""Replay campaign dialogue decisions with the CD interpreter.

The native campaign supplies each input state. The original condition
interpreter and list walker independently compute their results. This
does not replay the campaign's rendering, event dispatch or sim clock.
"""
from hashlib import sha256
from pathlib import Path
from struct import pack, unpack
from subprocess import PIPE, Popen, check_output
from io import BytesIO
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
from unicorn.x86_const import (UC_X86_REG_CS as CS, UC_X86_REG_DS as DS,
    UC_X86_REG_SS as SS, UC_X86_REG_SP as SP, UC_X86_REG_IP as IP,
    UC_X86_REG_SI as SI, UC_X86_REG_DI as DI)
from check_save import EXE, DIGEST

DATA = 0x20000
SCRIPT = 0xaa76
WORLD_SIZE = 0x1261
CONDITIONS = 713


def evaluator(cpu):
    # 16-bit loop, CX runs from 1 through 713. 1A396 returns DX and
    # preserves CX and DI. Collect results in an unused part of DS.
    code = bytearray.fromhex("b9 01 00 bf 00 60")   # mov cx,1 / mov di,6000h
    again = len(code)
    code += bytes.fromhex("89 c8 e8")              # mov ax,cx / call 1A396
    code += pack("<h", 0x1a396 - (0x1f000 + len(code) + 2))
    code += bytes.fromhex("89 15 47 47 41 81 f9")  # [di]=dx / di+=2 / ++cx
    code += pack("<H", CONDITIONS+1)
    code += pack("<Bb", 0x72, again-len(code)-2)
    cpu.mem_write(0x1f000, bytes(code))
    return 0x1f000+len(code)


def compare(trace, merchant=False):
    def take(n):
        data = trace.read(n)
        if len(data) != n:
            raise ValueError("Truncated campaign record")
        return data

    exe = EXE.read_bytes()
    if sha256(exe).hexdigest() != DIGEST:
        raise ValueError("Expected the supplied CD 3.7 executable")
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    write, read = cpu.mem_write, cpu.mem_read
    write(0x10000, exe[512:0xf6b0])
    write(DATA, exe[0xf6b0:0x1336c])
    cpu.reg_write(CS, 0x1000)
    cpu.reg_write(DS, DATA >> 4)
    cpu.reg_write(SS, DATA >> 4)
    size, = unpack("<H", take(2))
    sheet = take(size)
    if unpack("<H", sheet[:2])[0] != CONDITIONS*2:
        raise ValueError("Unexpected CONDIT table")
    write(0x40000, sheet)
    write(DATA+0xaa72, pack("<HH", 0, 0x4000))
    if merchant:
        # 19472 owns group transitions and the restart mask. Skip display
        # setup and gesture completion. Stop at the first matching line.
        write(0x19f40, b"\xc3")
        write(0x1949f, b"\x90"*3)
        for number in range(1,8):
            write(DATA, take(WORLD_SIZE))
            write(DATA+SCRIPT, take(0x11f8))
            write(DATA+0x47a2, pack("<H", 0xfd8+13*16))
            write(DATA+0x47b6, bytes(4))
            write(DATA+0x47ba, take(2))
            write(DATA+0x47be, take(2))
            write(DATA+0x47c2, take(1))
            write(DATA+0x47c4, pack("<H",13))
            cpu.reg_write(SP,0xfff0)
            cpu.emu_start(0x19472,0x19fd8,count=100000)
            dos = (pack("<H",cpu.reg_read(SI))+read(DATA+0x477c,2)
                   + read(DATA+0x47be,2)+read(DATA+0x47c2,1))
            native = take(7)
            if cpu.reg_read(IP)!=0x9fd8 or dos!=native:
                raise ValueError(f"Merchant line {number} DOS {dos.hex()} C {native.hex()}")
        def trade(entry, initial, stop=0x1f400):
            seed, world = initial[:2], initial[2:]
            write(DATA+0xd824, seed)
            write(DATA, world)
            cpu.reg_write(DI, unpack("<H",world[0x114e:0x1150])[0])
            cpu.reg_write(SP,0xfff0)
            write(DATA+0xfff0,pack("<H",0xf400))
            cpu.emu_start(entry,stop,count=100000)
            dos = read(DATA+0xd824,2)+read(DATA,WORLD_SIZE)
            native = take(WORLD_SIZE+2)
            if cpu.reg_read(IP)!=stop-0x10000:
                raise ValueError(f"Merchant case {case} failed at {entry:x}")
            if dos!=native:
                i=next(i for i,v in enumerate(dos) if v!=native[i])
                raise ValueError(f"Merchant case {case}, {entry:x}, offset {i-2:x}, "
                                 f"DOS {dos[i]} C {native[i]}")
            return native

        answers = 0
        for case in range(256):
            visit = trade(0x12318,take(WORLD_SIZE+2))
            offer = trade(0x12388,visit)
            if offer[2+0x9d]:
                for entry in (0x1241a,0x12432,0x12453):
                    trade(entry,take(WORLD_SIZE+2),0x1249d)
                    answers += 1
        print(f"Matched 256 DOS merchant visits and offers and {answers} replies")
        if trace.read(1):
            raise ValueError("Unexpected extra merchant dialogue")
        print("Matched seven DOS merchant selections including post-sale restart")
        return

    stop = evaluator(cpu)
    steps = scans = found = finished = 0
    groups = set()
    pending = {}
    pages = 0
    while tag := trace.read(1):
        cpu.reg_write(SP, 0xfff0)
        if tag == b"A":
            steps += 1
            action, = unpack("<H", take(2))
            state = take(257)
            write(DATA, state)
            native = take(2*CONDITIONS)
            cpu.emu_start(0x1f000, stop, count=1000000)
            if cpu.reg_read(IP) != stop-0x10000 or cpu.reg_read(SP) != 0xfff0:
                raise ValueError(f"Condition loop failed on step {steps}")
            dos = read(DATA+0x6000, len(native))
            if native != dos:
                i = next(i for i, n in enumerate(native) if n != dos[i]) & ~1
                raise ValueError(f"Step {steps}, action {action}, stage {state[42]}, "
                                 f"condition {i//2+1} DOS {dos[i:i+2].hex()} C {native[i:i+2].hex()}")
        elif tag == b"L":
            scans += 1
            actor, group, mask, cursor, place = unpack("<BBBHH", take(7))
            groups.add(group)
            write(DATA, take(WORLD_SIZE))
            write(DATA+SCRIPT, take(0x11f8))
            write(DATA+0x47a2, pack("<H", 0xfd8+actor*16))
            write(DATA+0x47c2, pack("<HH", mask, actor))
            write(DATA+0x47e6, pack("<H", place))
            cpu.reg_write(SI, SCRIPT+cursor)
            # A match branches to 19FD8 before drawing. End-of-list
            # returns to the same stop address and pops the return word.
            write(DATA+0xfff0, pack("<H", 0x9fd8))
            cpu.emu_start(0x19f9e, 0x19fd8, count=1000000)
            if cpu.reg_read(IP)!=0x9fd8 or cpu.reg_read(SP) not in (0xfff0, 0xfff2):
                raise ValueError(f"List walk failed at {scans}")
            matched = int(cpu.reg_read(SP)==0xfff0)
            found += matched
            dos = (matched, cpu.reg_read(SI)-SCRIPT, unpack("<H", read(DATA+0x47e6, 2))[0])
            native = unpack("<BHH", take(5))
            label = f"After action {steps}, scan {scans}, actor {actor}, group {group}, cursor {cursor:x}"
            if dos != native:
                raise ValueError(f"{label} DOS {dos} C {native}")
            world = take(WORLD_SIZE)
            result = read(DATA, WORLD_SIZE)
            if world != result:
                i = next(i for i, n in enumerate(world) if n != result[i])
                raise ValueError(f"{label} world offset {i:04x} DOS {result[i]} C {world[i]}")
            if matched:
                key = (actor, native[1])
                if key in pending:
                    raise ValueError(f"{label} repeated unfinished line {key}")
                pending[key] = 0
        elif tag == b"P":
            pages += 1
            actor, off, more, cursor, history, status, end = unpack("<BHHHHBB",take(11))
            key = (actor, off)
            if key not in pending or not 0xa840 <= more < 0xa9d0 or cursor != SCRIPT+off:
                raise ValueError(f"Unexpected pending page {key}, continuation {more:x}, cursor {cursor:x}")
            pending[key] += 1
            write(DATA+0x47b6, pack("<H",more))
            write(DATA+0x11bd, pack("<H",history))
            write(DATA+0x19, bytes([status]))
            write(DATA+0x47a8, bytes([end]))
            write(0x100aa, take(162))
            cpu.reg_write(SI,cursor)
            cpu.emu_start(0x1a042,0x1a0aa,count=2)
            dos = (pack("<H",cpu.reg_read(SI)) + read(DATA+0x11bd,2)
                   + read(DATA+0x19,1) + read(DATA+0x47a8,1) + read(0x100aa,162))
            if cpu.reg_read(IP)!=0xa0aa or dos!=take(len(dos)):
                raise ValueError(f"Premature history update on pending page {key}")
        elif tag == b"H":
            finished += 1
            actor, off, end, history = unpack("<BHBH", take(6))
            if pending.pop((actor,off),None) is None:
                raise ValueError(f"History without a matching selection {(actor,off)}")
            write(DATA+SCRIPT+off, take(4))
            write(0x100aa, take(162))
            write(DATA+0x47c4, pack("<H", actor))
            write(DATA+0x47a8, bytes([end]))
            write(DATA+0x11bd, pack("<H", history))
            write(DATA+0x19, b"\\0")
            cpu.reg_write(SI, SCRIPT+off)
            cpu.emu_start(0x1a05e, 0x1a0aa, count=100)
            dos = (pack("<H", cpu.reg_read(SI)) + read(DATA+0x11bd,2)
                   + read(DATA+0x19,1) + read(DATA+0x47a8,1) + read(0x100aa,162))
            native = take(len(dos))
            if cpu.reg_read(IP)!=0xa0aa or dos != native:
                raise ValueError(f"History {finished}, actor {actor}, line {off:x}, "
                                 f"DOS {dos[:6].hex()} C {native[:6].hex()}")
        else:
            raise ValueError(f"Unknown record {tag!r}")
    # The scripted route runs to the ending: fort 6 taken, charisma 199,
    # the remaining forts stormed and the Harkonnens expelled, stage 200.
    # A drilled and armed force storms fort 6 with Paul outside it, for
    # 16EFD's +30 morale against stage 100's -40 (12FFB hides the exits
    # until it falls, and he then goes in); its atomics arm the lead
    # unit, and he settles fort 3 from outside in one draw (row 154,
    # 17317). The merchant's receipt ends with his renewed offer closed
    # by row 148 (1D2E2).
    # Reopening a conversation to give an order interrupts these repeated
    # lines on page one. 1A042 bypasses 1A05E until the final page.
    # The DOS-form chief reply (17BBE keeps 0x23, 17BC5 clears 47BA) shifts
    # the route and adds extra actions and scans. The DOS-form 18064 and
    # 182B7 keep the map's sprites instead of respawning them, each with a
    # random first frame, and the departure through 14776 12DBF (137F4
    # recentres the map and restarts the film) shifts the route again, to
    # 3265 actions. Paul at forts 6 and 3, the atomics of 6 and the
    # captive retrained at 6 (job 2 hides its dispatch row) give 3452
    # actions, where (5,2126) is interrupted again: 37 pending pages.
    # Paul waiting at 14 for fort 6, sending the strike force on only
    # while it is fielded, and waiting out raids on and retakings of a
    # freed fort before rearming there give 3190 actions; (5,2126) runs
    # uninterrupted again: 36 pending pages.
    # The merged route (focus ring and inset close in 18685, stage 104's
    # guard on 54), with Paul going ahead to 14 early and settling fort 4
    # from outside too, gives 3323 actions; (5,2126) is interrupted
    # again: 37 pending pages.
    # 188AF in DOS form (the balloon's margins and 18DD3 roll for each
    # phrase, 18944's voice variant into 47E0, and the face restored
    # from the backdrop before each 1978E) shifts the route to 3150
    # actions; (5,2126) runs uninterrupted again: 36 pending pages.
    interrupted = {(4,1610), (1,578), (15,3502), (8,2778), (2,914), (4,1728), (7,2502)}
    if pending != dict.fromkeys(interrupted,1):
        raise ValueError(f"Unexpected interrupted lines {pending}")
    print(f"Verified {pages} pending dialogue pages including {len(pending)} interruptions")
    # 100B9 and 100BC run the two 1B17A reminder scans at start-up, before
    # the trace starts, rather than in play_new.
    if ((steps,scans,len(groups),found,finished,pages)!=(3150,6550,95,2900,2893,36)
            or finished+len(pending) != found or state[42] != 200):
        raise ValueError(f"Incomplete campaign, {steps} actions, {scans} scans, "
                         f"{len(groups)} groups, {found} lines, {finished} completions, stage {state[42]}")
    print(f"Matched {steps*CONDITIONS:,} DOS condition results after {steps:,} campaign actions")
    print(f"Matched {scans:,} DOS list scans across {len(groups)} groups, {found:,} lines selected")
    print(f"Matched {finished:,} history updates, dialogue flags and continuation cursors")


if __name__ == "__main__":
    probe = Path(sys.argv[1] if len(sys.argv)>1 else "build/Release/campaign_probe.exe")
    with Popen([probe.resolve()], cwd=EXE.parents[1], stdout=PIPE) as process:
        compare(process.stdout)
    if process.returncode:
        raise SystemExit(process.returncode)
    trade = Path(sys.argv[2]) if len(sys.argv)>2 else probe.with_name("trade_test.exe")
    compare(BytesIO(check_output([trade.resolve(),"--dos"],cwd=EXE.parents[1])), merchant=True)
