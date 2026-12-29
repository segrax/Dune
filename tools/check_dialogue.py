"""Compare the dialogue scans of tools/dialogue_probe.c with CD 3.7.

Each record runs one DOS routine by direct call on the native DS image,
Session, script (AA76), CONDIT sheet (far pointer AA72) and history
(CS:00AA): 19F40, 19F31, 19F8B, 19702, 196F1, 196D8, 19719, 195E2,
19533 and 19F9E (with 1A03F). Afterwards DS:0000..3CBB, Session, the
script, the history, the D824 seed, DBE4 colours, SI and CF, the font
selected at 2518, and the calls of 18C8A and 1D323 must equal the C.

Stubbed in DOS: the text and drawing of 188AF from 188BB (after the
stores of 4780 and 47E0), 18C8A erase_previous_phrase, 1D323
show_command_menu (both counted on either side), and the presentation
the native port leaves to play.c present_line: 19FEF 13AF9, 19FF3
191A0, 1A0B9 1978E, 1A0C5 12EBF and the voice of 1A0D0..1A0DF, and
action 13 at 1A28E (the PALPLAN transition of map.c). The scene start
of 11771 stops at 11774 and 12FFB returns, as in check_story.py.
47A0 (font metrics), 47AC (the far pointer to a stand-in COMMAND bank
for the assignment age of 131F6) and 2518 (compared as a flag) are
excluded from the DS and Session comparison.

12AD8 location_message_is_local (with AX pushed and dropped) and 12B00
deliver_local_report (AL event, AH speaker, DI site) run with 1DBB2
(the cursor) a RET and 19945 (the portrait timer) and 19EF1 (the line's
voice) RETs that log AL and EA: a local record calls each once, 19EF1
with AL 1 after EA is back to FFh, as the port's show_line presents
the returned line. CF must equal the native locality.

13520 room_event_reaction runs with SI at the actor record and the same
report stubs, plus 190BD (the 1F7E menu that 193DF's 19409 installs,
which the port's play layer shows) and 1D280 (the 135A9 slide) as
counted RETs; 196F1, 12AAF, 12B00, 12A51, 13551 and 193DF run. The
190BD and 1D280 calls must each equal the C's dialogue_begin calls.
Events 3 and 4 (13551's 1F92/1F9E flight menus, play.c's) are not
generated.

19761 scan_actor_final_list runs on AX with the same stubs as 196F1."""
from hashlib import sha256
from io import BytesIO
from pathlib import Path
from struct import pack, unpack
from subprocess import check_output
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
from unicorn import x86_const as reg
from check_save import EXE, DIGEST

CS, DS = 0x10000, 0x20000
SESSION, SCRIPT, SCRIPT_SIZE, HISTORY = 0x188, 0xaa76, 0x11f8, 0xa2
NAMES = ("19F40", "19F31", "19F8B", "19702", "196F1", "196D8", "19719", "195E2", "19533", "19F9E",
         "12AD8", "12B00", "13520", "19761")
ENTRIES = (0x19f40, 0x19f31, 0x19f8b, 0x19702, 0x196f1, 0x196d8, 0x19719, 0x195e2, 0x19533, 0x19f9e,
           0x12ad8, 0x12b00, 0x13520, 0x19761)
REPORT_STUBS = (0x1dbb2, 0x19945, 0x19ef1)
# 13520: 193DF's 19409 190BD (the 1F7E menu) and the 135A9 1D280 slide.
REACTION_STUBS = (0x190bd, 0x1d280)
STUBS = (0x188bb, 0x18c8a, 0x1d323, 0x13af9, 0x191a0, 0x1978e, 0x12ebf, 0x1e270,
         0x19efd, 0x1e283, 0x10f66, 0x11774, 0x12ffb, 0x1181e, 0x1a28e)
COUNTED = (0x18c8a, 0x1d323)


def check(native):
    exe = EXE.read_bytes()
    if sha256(exe).hexdigest() != DIGEST:
        raise ValueError("Expected supplied DNCDPRG.EXE CD 3.7")
    trace = BytesIO(check_output([native.resolve()], cwd=EXE.parents[1]))
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    write, read = cpu.mem_write, cpu.mem_read
    write(CS, exe[0x200:])
    for a in STUBS:
        write(a, b"\xc3")
    calls = dict.fromkeys(COUNTED + REACTION_STUBS + (0x11774,), 0)

    def count(uc, address, size, data):
        if address in calls:
            calls[address] += 1
    for a in COUNTED + REACTION_STUBS + (0x11774,):
        cpu.hook_add(UC_HOOK_CODE, count, begin=a, end=a)
    # 1A1E8 (action 6, inc 47A8) hits under 19F9E's 1A049 dispatch.
    ended = [0]

    def end(uc, address, size, data):
        ended[0] += 1
    cpu.hook_add(UC_HOOK_CODE, end, begin=0x1a1e8, end=0x1a1e8)
    presented, logging = [], [False]

    def present(uc, address, size, data):
        if logging[0]:
            presented.append((address, cpu.reg_read(reg.UC_X86_REG_AX) & 0xff, read(DS + 0xea, 1)[0]))
    for a in REPORT_STUBS[1:]:
        cpu.hook_add(UC_HOOK_CODE, present, begin=a, end=a)
    originals = {a: bytes(read(a, 1)) for a in REPORT_STUBS + REACTION_STUBS}

    def take(n):
        data = trace.read(n)
        if len(data) != n:
            raise ValueError("incomplete native trace")
        return data

    def word():
        return unpack("<H", take(2))[0]

    def put(offset, fmt, *values):
        write(DS + offset, pack("<" + fmt, *values))

    def state():
        return (take(0x3cbc), take(SESSION), take(SCRIPT_SIZE), take(HISTORY),
                take(2), take(2), take(2))

    if take(1) != b"\x80":
        raise ValueError("expected the CONDIT sheet")
    write(0x40000, take(word()))
    base = exe[0xf6b0:0x1336c]
    # 131F6 formats the assignment age into a COMMAND phrase at 132F7;
    # every phrase of this stand-in bank holds one number to overwrite.
    write(0x30000, pack("<2048H", *[0x1000]*2048) + b" 00 \xff")

    def load(ds, session, script, history, seed, ticks, colours):
        write(DS, base)
        write(DS, ds)
        write(DS + 0x46d6, session)
        write(DS + SCRIPT, script)
        write(CS + 0xaa, history)
        write(DS + 0xd824, seed)
        write(DS + 0xce7a, ticks)
        write(DS + 0xdbe4, colours)
        put(0xaa72, "HH", 0, 0x4000)
        put(0x2518, "H", 0)
        put(0xdc6a, "H", 0)
        put(0x47ac, "HH", 0, 0x3000)

    def compare(label, after):
        ds, session, script, history, seed, _, colours = after
        dos = (bytearray(read(DS, 0x3cbc)), bytearray(read(DS + 0x46d6, SESSION)),
               bytes(read(DS + SCRIPT, SCRIPT_SIZE)), bytes(read(CS + 0xaa, HISTORY)),
               bytes(read(DS + 0xd824, 2)), bytes(read(DS + 0xdbe4, 2)))
        ds, session = bytearray(ds), bytearray(session)
        dos[0][0x2518:0x251a] = ds[0x2518:0x251a] = bytes(2)
        dos[1][0x47a0-0x46d6:0x47a2-0x46d6] = session[0x47a0-0x46d6:0x47a2-0x46d6] = bytes(2)
        dos[1][0x47ac-0x46d6:0x47b0-0x46d6] = session[0x47ac-0x46d6:0x47b0-0x46d6] = bytes(4)
        for what, a, b, at in zip(("DS", "Session", "script", "history", "D824", "DBE4"), dos,
                                  (ds, session, script, history, seed, colours),
                                  (0, 0x46d6, SCRIPT, 0xaa, 0xd824, 0xdbe4)):
            if bytes(a) != bytes(b):
                i = next(i for i in range(len(a)) if a[i] != b[i])
                raise ValueError(f"{label} {what}:{at+i:04x} DOS {a[i]:02x} C {b[i]:02x}")

    counts = [0]*len(NAMES)
    reactions = [0, 0]
    skipped = 0
    tag = take(1)
    while tag != b"\0":
        op = tag[0] - 1
        arg, si = word(), word()
        before = state()
        load(*before)
        entry = ENTRIES[op]
        for r, value in ((reg.UC_X86_REG_CS, CS//16), (reg.UC_X86_REG_DS, DS//16),
                         (reg.UC_X86_REG_SS, DS//16), (reg.UC_X86_REG_ES, DS//16),
                         (reg.UC_X86_REG_AX, arg), (reg.UC_X86_REG_SI, si),
                         (reg.UC_X86_REG_SP, 0xfffc)):
            cpu.reg_write(r, value)
        put(0xfffc, "H", 0xf400)
        for a in calls:
            calls[a] = 0
        presented.clear()
        report, reaction = op in (10, 11), op == 12
        for a in REPORT_STUBS:
            write(a, b"\xc3" if report or reaction else originals[a])
        for a in REACTION_STUBS:
            write(a, b"\xc3" if reaction else originals[a])
        logging[0] = report
        if report:
            cpu.reg_write(reg.UC_X86_REG_DI, si)
        cpu.emu_start(entry, CS + 0xf400, count=2000000)
        label = f"{NAMES[op]} case {counts[op]} AX={arg:x} SI={si:x}"
        if cpu.reg_read(reg.UC_X86_REG_IP) != 0xf400 or cpu.reg_read(reg.UC_X86_REG_SP) != 0xfffe:
            raise ValueError(f"{label} stopped at {cpu.reg_read(reg.UC_X86_REG_IP):04x}")
        after = state()
        if reaction:
            native_tail = take(8)
            scene = native_tail[7]
            if scene != (calls[0x11774] > 0):
                raise ValueError(f"13520 case {counts[op]} story scene DOS {calls[0x11774]} C {scene}")
            if scene:
                # 11771 stops at 11774 in DOS; the C starts the whole scene.
                counts[op] += 1
                skipped += 1
                tag = take(1)
                continue
            trace.seek(-8, 1)
        compare(label, after)
        native_si = word()
        result, font, erase, menu = take(4)
        dos_si = cpu.reg_read(reg.UC_X86_REG_SI)
        carry = cpu.reg_read(reg.UC_X86_REG_EFLAGS) & 1
        if op in (1, 2, 9) and dos_si != native_si:
            raise ValueError(f"{label} SI DOS {dos_si:04x} C {native_si:04x}")
        if op in (2, 3, 4, 5, 6, 9, 13) and carry != (result == 0):
            raise ValueError(f"{label} CF DOS {carry} C result {result}")
        dos_font = int(unpack("<H", read(DS + 0x2518, 2))[0] == 0xd096)
        if dos_font != font:
            raise ValueError(f"{label} large font DOS {dos_font} C {font}")
        if (calls[0x18c8a], calls[0x1d323]) != (erase, menu):
            raise ValueError(f"{label} calls 18C8A/1D323 DOS {calls[0x18c8a]}/{calls[0x1d323]} C {erase}/{menu}")
        if reaction:
            began = take(1)[0]
            take(1)
            if (calls[0x190bd], calls[0x1d280]) != (began, began):
                raise ValueError(f"{label} 190BD/1D280 DOS {calls[0x190bd]}/{calls[0x1d280]} C dialogue_begin {began}")
            reactions[began > 0] += 1
        if report:
            local = take(1)[0]
            if carry != local:
                raise ValueError(f"{label} CF DOS {carry} C local {local}")
            expect = [(0x19945, None), (0x19ef1, 1)] if local else []
            if [(a, al if a == 0x19ef1 else None) for a, al, _ in presented] != expect or \
                    any(ea != 0xff for a, _, ea in presented if a == 0x19ef1):
                raise ValueError(f"{label} presentation calls {presented}")
        counts[op] += 1
        tag = take(1)
    if trace.read(1):
        raise ValueError("Unexpected native output")
    print("Matched the dialogue scans: " + ", ".join(f"{n} {name}" for name, n in zip(NAMES, counts)) +
          f"; 13520: {reactions[1]} began dialogue through 193DF, {skipped} started a scene;"
          f" 1A1E8 ran in {ended[0]} cases")


if __name__ == "__main__":
    check(Path(sys.argv[1]) if len(sys.argv) > 1 else Path("build/Release/dialogue_probe.exe"))
