"""Compare the conversation flow of tools/talkflow_probe.c with the CD code.

Each native case brings DS:0000..3CBB, Session (46D6..485D), DCE4..DCE8,
the drawn rows and the pointer. DOS runs the routine with
draw_command_row (1D48A) recording its row and
its enable bit 1D4B9..1D4CC, the hover 1D50F, the side
panel slide (1D239, 1D23D, 1C0D5, 1A7C2), the cursor, the input poll
1DD63 (no input) and the voice leaves 1AC30, 1A7A5, 1AB45, 1ABA9 and
1AB15 stubbed; CE7A advances on every read.

19215 runs with DX, BX the pointer, through 1D41B, 19285, 192C9 (1D6FE)
and 1D2BD, until it reaches a leaf: 193AA open_conversation (AL), 193A2
for a chief once 19394 stored its slot, the figure handlers 1932E and 19373, 19472
next_dialogue_line, 13F32 after 13F27's unwind (BP) or 142E9. The leaf,
its argument and the menu state there (1F0E..21DB, DCE4..DCE8, rows)
must equal the native leaf that dispatch_room_or_companion_click
reached, and DS and Session must match. 1241A, 12432 and 12453 run with
123E6, 1E3B7, 123D5 and 1D2E2 to the 124A0 jump to 19472; DS, Session
and the menus must equal commit_dialogue_reply.

Transmission cases run 1283A/1283E or 128A1 with the CD's DNVGA driver,
COMM sheet, font and command bank, 1D48A and the 1C0D5 slide drawing, to
the return: the console, the 20 signal frames (12829) or 13 connect
frames (127B6), the 1D323 sender list or the 128B5 sender transition.
DS, Session, the front page, the DAC, the seed and the frame counts must
equal the native state machine run by transmission_tick to its end.

Close cases run 197CF close_conversation from its entry, 1A7A5 included
(no voice, DC2B 0): 197D9's record,
18C8A, the close-up exit 19849/19858 with 19B8B, the icon update 19655 or
19673, and the 19879 rebuild through 12EFB, 13090 (198E6, 13127, 136EE)
and 137B2. 137B5, 1C412, 11834 and 1C43E only record their address
(the room's pixels are check_location's and check_roomdraw's), 1C0F4,
1C4DD, 117E6 (the panel is up) and 1D1F2 under 1D763 return, and the
flight tail stops at 197F5. A third of the closes are in room 1 (12F24
or 12F3D with 7F27 on the record at 114E) and a third in room 5; the
sky start of 137B5 (13809 1388D) is in the recorded leaf, so the probe
leaves out the native one as well. The leaves in order, the flight stop, DS and Session must equal the
native close_conversation (play_close_room_conversation)."""
from hashlib import sha256
from io import BytesIO
from pathlib import Path
from struct import pack, unpack
from subprocess import check_output
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE, UC_HOOK_MEM_READ
from unicorn import x86_const as reg
from check_attack import CS, DS, SHEET, SCREEN, VGA, resource
from check_save import EXE, DIGEST
from check_caption import select_font

MENUS, MENUS_END = 0x1f0e, 0x21dc
SESSION = 0x188
DRAW_ROW, SLIDE = 0x1d48a, 0x1c0d5
SIGNAL_FRAME, CONNECT_FRAME = 0x12829, 0x127b6   # 1281C and 12795 frame calls
STUBS = (0x1d50f, 0x1d239, 0x1d23d, 0x1a7c2, 0x1dbb2, 0x1dbec, 0x1c13b,
         0x1ac30, 0x1ab45, 0x1aba9, 0x1ab15, 0x1e3a0, 0x1de7b)
SPEAK, MOVE, BOARD, NEXT = 1, 2, 3, 4
LEAVES = {0x193aa: SPEAK, 0x193a2: SPEAK, 0x1932e: SPEAK, 0x19373: SPEAK,
          0x19472: NEXT, 0x13f32: MOVE, 0x142e9: BOARD}
ENTRIES = (0x19215, 0x1241a, 0x12432, 0x12453)
NAMES = ("19215", "1241A", "12432", "12453", "1283A", "128A1", "197CF")
CLOSE_RECORDED = (0x137b5, 0x1c412, 0x11834, 0x1c43e)
CLOSE_RETURN = (0x1c0f4, 0x1c4dd, 0x117e6, 0x1d1f2)
FLIGHT_TAIL, EVENT_SCAN = 0x197f5, 0x19898
FRONT, BANK = 0x70000, 0x60000


def check(native):
    exe = EXE.read_bytes()
    if sha256(exe).hexdigest() != DIGEST:
        raise ValueError("Expected supplied DNCDPRG.EXE CD 3.7")
    trace = BytesIO(check_output([native.resolve()], cwd=EXE.parents[1]))
    driver, comm = resource(trace), resource(trace)
    fonts = {name: resource(trace) for name in (b"DNCHAR.BIN", b"DNCHAR2.BIN")}
    bank = resource(trace)
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    write, read = cpu.mem_write, cpu.mem_read
    write(CS, exe[0x200:])
    write(VGA + 0x100, driver)
    write(VGA + 0x1a1, b"\0")
    write(SHEET, comm)
    write(DS + 0xd844 + 4*0x15, comm[:2] + pack("<H", SHEET >> 4))
    for stub in STUBS:
        write(stub, b"\xc3")
    write(0x1dd63, b"\xf9\xc3")                       # no key or button: stc
    write(BANK, bank)
    for r, value in ((reg.UC_X86_REG_CS, CS//16), (reg.UC_X86_REG_DS, DS//16),
                     (reg.UC_X86_REG_SS, DS//16), (reg.UC_X86_REG_ES, DS//16)):
        cpu.reg_write(r, value)

    def put(offset, fmt, *values):
        write(DS + offset, pack("<" + fmt, *values))

    def take(n):
        data = trace.read(n)
        if len(data) != n:
            raise ValueError("incomplete native trace")
        return data

    def word():
        return unpack("<H", take(2))[0]

    def r(name):
        return cpu.reg_read(getattr(reg, "UC_X86_REG_" + name.upper()))

    rows = [0]*5
    reached = []
    draw_rows = [False]

    def on_row(uc, address, size, data):
        row, command = r("cx") & 0xff, r("ax")
        rows[row] = command
        flag = DS + 0x1b48 + 14*row + 8                 # 1D4B9..1D4CC
        enabled = command & 0x3fff and not command & 0x4000
        write(flag, bytes((read(flag, 1)[0] & 0x7f | (0x80 if enabled else 0),)))
        skip(uc, address, size, data)

    def skip(uc, address, size, data):
        if not draw_rows[0]:                            # return without drawing
            sp = r("sp")
            cpu.reg_write(reg.UC_X86_REG_IP, unpack("<H", read(DS + sp, 2))[0])
            cpu.reg_write(reg.UC_X86_REG_SP, sp + 2)

    def menus():
        return bytes(read(DS + MENUS, MENUS_END - MENUS)) + bytes(read(DS + 0xdce4, 5)) + \
            pack("<5H", *rows)

    def on_leaf(uc, address, size, data):
        if op == 0 or address == 0x19472 and op < 4:
            kind = LEAVES[address]
            arg, slot = 0, 0xff
            if address == 0x193aa:
                arg = r("ax") & 0xff
            elif address == 0x193a2:
                arg, slot = 15, read(DS + 0x476c, 1)[0]
            elif address in (0x1932e, 0x19373):
                arg = 12 if address == 0x1932e else 14
            elif address == 0x13f32:
                arg = r("bp")
            if op:
                kind = 0
            reached.append((kind, arg, slot, menus()))
            uc.emu_stop()

    cpu.hook_add(UC_HOOK_CODE, on_row, begin=DRAW_ROW, end=DRAW_ROW)
    cpu.hook_add(UC_HOOK_CODE, skip, begin=SLIDE, end=SLIDE)
    frames = [0, 0]

    def on_frame(uc, address, size, data):
        frames[address == CONNECT_FRAME] += 1

    for address in (SIGNAL_FRAME, CONNECT_FRAME):
        cpu.hook_add(UC_HOOK_CODE, on_frame, begin=address, end=address)
    for address in LEAVES:
        cpu.hook_add(UC_HOOK_CODE, on_leaf, begin=address, end=address)

    def tick(uc, access, address, size, value, data):
        t = unpack("<H", uc.mem_read(DS + 0xce7a, 2))[0]
        uc.mem_write(DS + 0xce7a, pack("<H", (t + 1) & 0xffff))

    cpu.hook_add(UC_HOOK_MEM_READ, tick, begin=DS + 0xce7a, end=DS + 0xce7b)
    closing = [False]
    drawn = []
    flight_tail = [False]

    def leave(uc):
        sp = r("sp")
        cpu.reg_write(reg.UC_X86_REG_IP, unpack("<H", read(DS + sp, 2))[0])
        cpu.reg_write(reg.UC_X86_REG_SP, sp + 2)

    def on_close_leaf(uc, address, size, data):
        if not closing[0]:
            return
        if address == FLIGHT_TAIL:
            flight_tail[0] = True
            uc.emu_stop()
        elif address == EVENT_SCAN:
            raise ValueError("19898 scanned a displaced companion's event")
        else:
            if address in CLOSE_RECORDED:
                drawn.append(address)
            leave(uc)

    def on_voice_stop(uc, address, size, data):
        if not closing[0]:                              # 1A7A5 runs only in 197CF
            leave(uc)

    cpu.hook_add(UC_HOOK_CODE, on_voice_stop, begin=0x1a7a5, end=0x1a7a5)
    for address in CLOSE_RECORDED + CLOSE_RETURN + (FLIGHT_TAIL, EVENT_SCAN):
        cpu.hook_add(UC_HOOK_CODE, on_close_leaf, begin=address, end=address)

    counts = [0]*len(NAMES)
    leaves = dict.fromkeys(("none", "speak", "move", "board", "next"), 0)
    cases = 0

    def compare_state(label):
        for what, base, size in (("DS", 0, 0x3cbc), ("Session", 0x46d6, SESSION)):
            dos, c = bytes(read(DS + base, size)), take(size)
            if dos != c:
                i = next(i for i in range(size) if dos[i] != c[i])
                raise ValueError(f"{label}: {what} {base + i:04x} DOS {dos[i]:02x} C {c[i]:02x}")

    def compare_screen(label):
        for what, address, size in (("page", FRONT, 64000), ("DAC", VGA + 0x5bf, 768),
                                    ("seed", DS + 0xd824, 2)):
            dos, c = bytes(read(address, size)), take(size)
            if dos != c:
                i = next(i for i in range(size) if dos[i] != c[i])
                pos = f"({i % 320},{i // 320})" if what == "page" else i
                raise ValueError(f"{label}: {what} {pos} DOS {dos[i]} C {c[i]}")

    while (tag := take(1)) in (b"\1", b"\2", b"\3"):
        op = take(1)[0]
        write(DS, exe[0xf6b0:0x1336c])
        write(DS, take(0x3cbc))
        write(DS + 0x46d6, take(SESSION))
        write(DS + 0xdce4, take(5))
        rows[:] = unpack("<5H", take(10))
        x, y = word(), word()
        put(0xdc36, "2H", x, y)
        put(0xd824, "H", word())
        put(0x3cbe, "H", 0)
        reached.clear()
        put(0xfffc, "H", 0xf400)
        cpu.reg_write(reg.UC_X86_REG_SP, 0xfffc)
        label = f"case {cases} {NAMES[op]}"
        if tag == b"\2":
            screen = take(64000)
            write(FRONT, screen)
            write(SCREEN, screen)
            write(VGA + 0x5bf, take(768))
            argument = take(1)[0]
            # The driver's entry table 38B5 and the sheet cache 2784 hold
            # DOS addresses; the native image keeps its own values.
            saved = [(at, bytes(read(DS + at, n))) for at, n in
                     ((0x38b5, 48*4), (0x2784, 2), (0x2514, 8), (0x47a0, 2), (0x47ac, 4), (0xceeb, 1))]
            for i in range(48):
                put(0x38b5 + 4*i, "2H", 0x100 + 3*i, VGA >> 4)
            put(0x2784, "H", 0xffff)
            put(0xdbb4, "B", 0xff)
            put(0x47ac, "HH", 0, BANK >> 4)
            put(0x2514, "HH", 0xcfec, 0xd46c)
            select_font(cpu, fonts, 1)
            put(0xdbd6, "3H", SCREEN >> 4, FRONT >> 4, SCREEN >> 4)
            draw_rows[0] = True
            frames[:] = 0, 0
            if op == 4:
                cpu.reg_write(reg.UC_X86_REG_AX, 0)
                entry = 0x1283e if argument else 0x1283a
            else:
                cpu.reg_write(reg.UC_X86_REG_AX, argument)
                entry = 0x128a1
            cpu.emu_start(entry, CS + 0xf400, count=20000000)
            if r("ip") != 0xf400:
                raise ValueError(f"{label} stopped at {r('ip'):04x}")
            draw_rows[0] = False
            for at, data in saved:
                write(DS + at, data)
            compare_state(label)
            compare_screen(label)
            if take(1) != (b"\1" if op == 5 else b"\0"):
                raise ValueError(f"{label}: the native did not reach its end")
            if tuple(take(2)) != tuple(frames):
                raise ValueError(f"{label}: frames DOS {frames}")
            counts[op] += 1
            cases += 1
            continue
        if tag == b"\3":
            drawn.clear()
            flight_tail[0] = False
            closing[0] = True
            put(0xdc2b, "B", 0)                          # 1ABCC: no voice playing
            cpu.emu_start(0x197cf, CS + 0xf400, count=2000000)
            closing[0] = False
            if not flight_tail[0] and r("ip") != 0xf400:
                raise ValueError(f"{label} stopped at {r('ip'):04x}")
            native = [unpack("<H", take(2))[0] | take(1)[0] << 16 for _ in range(take(1)[0])]
            if native != drawn:
                raise ValueError(f"{label}: leaves DOS {[hex(a) for a in drawn]} "
                                 f"C {[hex(a) for a in native]}")
            if take(1)[0] != flight_tail[0]:
                raise ValueError(f"{label}: flight tail DOS {flight_tail[0]}")
            compare_state(label)
            counts[op] += 1
            cases += 1
            continue
        cpu.reg_write(reg.UC_X86_REG_DX, x)
        cpu.reg_write(reg.UC_X86_REG_BX, y)
        cpu.emu_start(ENTRIES[op], CS + 0xf400, count=2000000)
        if not reached:
            if r("ip") != 0xf400:
                raise ValueError(f"{label} stopped at {r('ip'):04x}")
            reached.append((0, 0, 0xff, menus()))
        kind, arg, slot, state = reached[0]
        n_kind, n_arg, n_slot = take(1)[0], word(), take(1)[0]
        n_state = take(len(state))
        if (kind, arg, slot) != (n_kind, n_arg, n_slot):
            raise ValueError(f"{label}: leaf DOS {(kind, arg, slot)} C {(n_kind, n_arg, n_slot)}")
        if state != n_state:
            i = next(i for i in range(len(state)) if state[i] != n_state[i])
            where = MENUS + i if i < MENUS_END - MENUS else f"DCE4/rows+{i - (MENUS_END - MENUS)}"
            raise ValueError(f"{label}: menu state at {where if isinstance(where, str) else hex(where)}: "
                             f"DOS {state[i]:02x} C {n_state[i]:02x}")
        compare_state(label)
        counts[op] += 1
        leaves[tuple(leaves)[kind]] += 1
        cases += 1
    if tag != b"\0" or trace.read(1):
        raise ValueError("Unexpected native output")
    print(f"Matched the conversation flow in {cases} cases: " +
          ", ".join(f"{n} {k}" for k, n in zip(NAMES, counts)) +
          " (" + ", ".join(f"{n} {k}" for k, n in leaves.items()) + ")")


if __name__ == "__main__":
    check(Path(sys.argv[1]) if len(sys.argv) > 1 else Path("build/Release/talkflow_probe.exe"))
