"""Compare the reaction menu and dialogue entry of tools/reaction_probe.c
with the CD code.

Each native case brings DS:0000..3CBB, Session (46D6..485D), DCE4..DCE8,
the drawn rows, the dialogue flags at DS:AA76 and the story history at
CS:00AA; the condition table is at 3000:0 (DS:AA72). DOS runs the
routine with draw_command_row (1D48A) recording its row,
the side panel slide (1D239 counted, 1D23D, 1C0D5, 1A7C2), the cursor
and 1AD5E stubbed; CE7A advances on every read in the 1D280 slide so it ends,
elsewhere it is the native tick count.

13551 show_reaction_menu runs from its entry: the 1F92 and 1F9E menus
(1D323) or 193DF and 1D280. 12FFB configure_room_arrows, where 13592
jumps, records that it was reached and returns; the native returns 2
there. 193DF begin_dialogue runs with AL the speaker (AH 0), through
190BD build_actor_commands, 1D316 and 1D338. The line actions run from
their 1A107 table entry with SI at the line's first byte: 1A1E8 (6),
1A1ED (14), 1A1F7 (3, to 11771), 1A219 (11, through 1B17A and 1100B),
1A235 (12, through 1121F and the stage handlers), 1A244/1A248 (4/5, 1D323
of 1FFE) and 1A25B (10). 11771 stops at 11774 once 477A is stored, as in
check_story.py. DS, Session, DCE4..DCE8, the rows, the slide, the
dialogue flags and the history must equal show_reaction_menu,
dialogue_begin and dialogue.c run_action."""
from hashlib import sha256
from io import BytesIO
from pathlib import Path
from struct import pack, unpack
from subprocess import check_output
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE, UC_HOOK_MEM_READ
from unicorn import x86_const as reg
from check_attack import CS, DS
from check_save import EXE, DIGEST

SESSION = 0x188
SCRIPT, SCRIPT_SIZE = 0xaa76, 0x11f8
HISTORY, HISTORY_SIZE = 0xaa, 0xa2
CONDITIONS = 0x30000
DRAW_ROW, OPEN_PANELS, ARROWS = 0x1d48a, 0x1d239, 0x12ffb
STUBS = (0x1d23d, 0x1c0d5, 0x1a7c2, 0x1dbb2, 0x1dbec, 0x1ad5e)
ACTIONS = {3: 0x1a1f7, 4: 0x1a244, 5: 0x1a248, 6: 0x1a1e8, 10: 0x1a25b,
           11: 0x1a219, 12: 0x1a235, 14: 0x1a1ed}
LINE = 0xe000


def check(native):
    exe = EXE.read_bytes()
    if sha256(exe).hexdigest() != DIGEST:
        raise ValueError("Expected supplied DNCDPRG.EXE CD 3.7")
    trace = BytesIO(check_output([native.resolve()], cwd=EXE.parents[1]))

    def take(n):
        data = trace.read(n)
        if len(data) != n:
            raise ValueError("incomplete native trace")
        return data

    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    write, read = cpu.mem_write, cpu.mem_read
    write(CS, exe[0x200:])
    write(CONDITIONS, take(unpack("<H", take(2))[0]))
    for stub in STUBS + (DRAW_ROW, OPEN_PANELS):
        write(stub, b"\xc3")
    write(0x11774, b"\xc3")                           # the scene boundary
    for r, value in ((reg.UC_X86_REG_CS, CS//16), (reg.UC_X86_REG_DS, DS//16),
                     (reg.UC_X86_REG_SS, DS//16), (reg.UC_X86_REG_ES, DS//16)):
        cpu.reg_write(r, value)

    def put(offset, fmt, *values):
        write(DS + offset, pack("<" + fmt, *values))

    rows = [0]*5
    slides = [0]
    arrows = [False]

    def on_code(uc, address, size, data):
        if address == DRAW_ROW:
            row, command = cpu.reg_read(reg.UC_X86_REG_CX) & 0xff, cpu.reg_read(reg.UC_X86_REG_AX)
            back = unpack("<H", read(DS + cpu.reg_read(reg.UC_X86_REG_SP), 2))[0]
            if not 0xd50f <= back < 0xd617:              # 1D50F redraws the hover row
                rows[row] = command
            flag = DS + 0x1b48 + 14*row + 8             # 1D4B9..1D4CC
            enabled = command & 0x3fff and not command & 0x4000
            write(flag, bytes((read(flag, 1)[0] & 0x7f | (0x80 if enabled else 0),)))
        elif address == OPEN_PANELS:
            slides[0] += 1
        else:
            arrows[0] = True
            uc.emu_stop()

    reminded = [False]

    def on_reminder(uc, address, size, data):
        reminded[0] = True

    cpu.hook_add(UC_HOOK_CODE, on_reminder, begin=0x1a097, end=0x1a097)
    for address in (DRAW_ROW, OPEN_PANELS, ARROWS):
        cpu.hook_add(UC_HOOK_CODE, on_code, begin=address, end=address)

    def tick(uc, access, address, size, value, data):
        if not 0xd280 <= uc.reg_read(reg.UC_X86_REG_IP) < 0xd2bc:
            return                                      # only the 1D280 slide waits
        t = unpack("<H", uc.mem_read(DS + 0xce7a, 2))[0]
        uc.mem_write(DS + 0xce7a, pack("<H", (t + 1) & 0xffff))

    cpu.hook_add(UC_HOOK_MEM_READ, tick, begin=DS + 0xce7a, end=DS + 0xce7b)

    def state():
        return (("DS", bytes(read(DS, 0x3cbc))),
                ("Session", bytes(read(DS + 0x46d6, SESSION))),
                ("DCE4..DCE8", bytes(read(DS + 0xdce4, 5))),
                ("rows", pack("<5H", *rows)),
                ("dialogue flags", bytes(read(DS + SCRIPT, SCRIPT_SIZE))),
                ("history", bytes(read(CS + HISTORY, HISTORY_SIZE))))

    sizes = (0x3cbc, SESSION, 5, 10, SCRIPT_SIZE, HISTORY_SIZE)
    names = ("13551", "193DF", "actions")
    counts = [0, 0, 0]
    paths = dict.fromkeys(("1F92", "1F9E", "1F7E", "none", "spoken", "reminder"), 0)
    cases = 0
    while take(1) == b"\1":
        op, action, line = take(3)
        write(DS, exe[0xf6b0:0x1336c])
        write(DS, take(0x3cbc))
        write(DS + 0x46d6, take(SESSION))
        write(DS + 0xdce4, take(5))
        rows[:] = unpack("<5H", take(10))
        write(DS + SCRIPT, take(SCRIPT_SIZE))
        write(CS + HISTORY, take(HISTORY_SIZE))
        put(0xaa72, "HH", 0, CONDITIONS >> 4)
        put(0xdc36, "2H", 0, 0)
        put(0xce7a, "H", unpack("<H", take(2))[0])
        put(LINE, "B", line)
        if read(DS + 0x35a6, 2) != b"\0\0":
            raise ValueError("35A6 is set: 1D316 would not begin the transition")
        slides[0] = 0
        arrows[0] = False
        reminded[0] = False
        speaker = unpack("<H", read(DS + 0x47c4, 2))[0]
        if op == 0:
            entry, ax, si = 0x13551, 0, 0
        elif op == 1:
            entry, ax, si = 0x193df, speaker & 0xff, 0
        else:
            entry, ax, si = ACTIONS[action], 0, LINE
        cpu.reg_write(reg.UC_X86_REG_AX, ax)
        cpu.reg_write(reg.UC_X86_REG_SI, si)
        put(0xfffc, "H", 0xf400)
        cpu.reg_write(reg.UC_X86_REG_SP, 0xfffc)
        label = f"case {cases} {names[op]}" + (f" action {action} line {line:02x}" if op == 2 else "")
        cpu.emu_start(entry, CS + 0xf400, count=5000000)
        if not arrows[0] and cpu.reg_read(reg.UC_X86_REG_IP) != 0xf400:
            raise ValueError(f"{label} stopped at {cpu.reg_read(reg.UC_X86_REG_IP):04x}")
        result, slide = take(2)
        if op == 0 and (result == 2) != arrows[0]:
            raise ValueError(f"{label}: 12FFB DOS {arrows[0]} C returned {result}")
        if op == 1 and result != 1:
            raise ValueError(f"{label}: dialogue_begin returned {result}")
        if min(slides[0], 1) != slide or slides[0] > 1:
            raise ValueError(f"{label}: slides DOS {slides[0]} C {slide}")
        native = {}
        for name, size in zip(("DS", "Session", "DCE4..DCE8", "rows", "dialogue flags", "history"), sizes):
            native[name] = take(size)
        for name, dos in state():
            c = native[name]
            if dos != c:
                i = next(i for i in range(len(dos)) if dos[i] != c[i])
                base = {"DS": 0, "Session": 0x46d6, "DCE4..DCE8": 0xdce4,
                        "dialogue flags": SCRIPT}.get(name, 0)
                raise ValueError(f"{label}: {name} {base + i:04x} DOS {dos[i]:02x} C {c[i]:02x}")
        counts[op] += 1
        if op == 0:
            event = read(DS + 0x23, 1)[0]
            paths["1F92" if event == 3 else "1F9E" if event == 4 else "1F7E" if slides[0] else "none"] += 1
        elif op == 2:
            paths["spoken"] += bool(line & 0x80)
            paths["reminder"] += reminded[0]
        cases += 1
    if trace.read(1):
        raise ValueError("Unexpected native output")
    print(f"Matched the reactions in {cases} cases: " +
          ", ".join(f"{n} {k}" for k, n in zip(names, counts)) + " (13551: " +
          ", ".join(f"{paths[k]} {k}" for k in ("1F92", "1F9E", "1F7E", "none")) +
          f"; actions: {paths['spoken']} spoken, {paths['reminder']} marking a line)")


if __name__ == "__main__":
    check(Path(sys.argv[1]) if len(sys.argv) > 1 else Path("build/Release/reaction_probe.exe"))
