"""Compare the play.c waits of tools/waits_probe.c with the CD code.

Each wait runs from the native state before it: CE7A, CEE8/CEE9, the
timed callback list DC66..DCE3, the 1E3CC seed D826, DS:0000 and DC2B.
A simulated IRQ 0 moves CE7A by one where DOS spins on it (1E393 in
1E387, 1E3A5 in 1E3A0, 1DDDA in 1DDB0 while CE7A still holds the value
pushed at 1DDCA) and where a busy loop is about to read it again (1E382
in 1E353, 1ABC4 in 1ABA9, each 1ABD5 test after the first). On the
case's tick count it stores the scripted make code in CEE8, and ends the
voice: 3821 for 1ABA9, DC2B for 1ABD5. Timed callbacks are RETs at
CS:F420 that log their index, some adding a tick of their own; the 1E353
callee at CS:F460 adds the case's ticks.

Stubbed: 1ACE6 update_music_playlist (music.c's own tick), 1D64E
clear_command_hover (hud.c), 1A7C2 update_dialogue_voice (check_speech)
and 1AB92 update_special_voice (the voice driver). 1AE2F tests DBC8 in
the emulated DS. 2942 bit 40h skips the int 33 mouse, as the native
device hook reports no press; CE9A is clear, so 1DE7B returns at once.

The state after, CF where the port returns a skip, and the callbacks
that ran must match. Then 11AE7 idle_portrait_poll (through its shared
RET 11B0C) must leave 476E..4772 as the port does, with 1C868 a logged
RET. 1DF1E poll_pointer_input runs on a simulated int 33h function 3
sample in driver units (the 2580 shifts) with no direction key down and
must leave DC34..DC39 and DC57 as the port does after the same sample in
game units. 11B0D poll_game_clock must leave 46DD, F4 and F5 as the port
does, from DS:0000..3CBB and the session 46D6..485D. Its cases stop at
a gate or in 12B2A without a message or Emperor visit, and DOS returns
at 11B40 where check_wait.py takes over. 1AC90 and 1AC97
set_music_order, with the window's start_music after them, run with
check_flow.py's menu leaves stubbed, 1AD95 (the driver start) recording
its track and the driver stop a RETF; CE7A moves on each read until
1AD21, so a 1D280 slide ends, and is put back there to the event's
clock for the 1ACBF shuffle. The tables and stack, DCE4..DCE8, the rows,
2943, 3810, 2788, the slide, the playlist 37FA..3803, the 1E3DF seed
D828 and the track started must match."""
from hashlib import sha256
from io import BytesIO
from struct import pack, unpack
from subprocess import check_output
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE, UC_HOOK_INTR, UC_HOOK_MEM_READ
from unicorn import x86_const as reg
from check_attack import CS, DS
from check_save import EXE, DIGEST

NAMES = {1: "1E387", 2: "1E3A0", 3: "1DD63", 4: "1DDB0", 5: "1E353",
         6: "1ABA9", 7: "1ABD5", 8: "11AE7", 9: "11B0D", 10: "1DF1E", 11: "1AC90/1AC97"}
ENTRY = {1: 0x1e387, 2: 0x1e3a0, 3: 0x1dd63, 4: 0x1ddb0, 5: 0x1e353,
         6: 0x1aba9, 7: 0x1abd5}
CALLBACKS = 0x7e
STATE = 2 + 2 + CALLBACKS + 2 + 2 + 1
SESSION = 0x485e - 0x46d6
MENUS, MENUS_END = 0x1f0e, 0x21dc
DRAW_ROW, OPEN_PANELS, PLAY = 0x1d48a, 0x1d239, 0x1ad95
# check_flow.py's menu leaves, RETs only while 1AC90/1AC97 run.
MENU_STUBS = (0x1d23d, 0x1c0d5, 0x1dbb2, 0x1dbec, 0x1ad5e, DRAW_ROW, 0x1d50f, OPEN_PANELS, PLAY)
DRIVER = 0xf410  # RETF for the driver stop at 1AEBD


def check(native):
    exe = EXE.read_bytes()
    if sha256(exe).hexdigest() != DIGEST:
        raise ValueError("Expected supplied DNCDPRG.EXE CD 3.7")
    trace = BytesIO(check_output([native.resolve()], cwd=EXE.parents[1]))
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    write, read = cpu.mem_write, cpu.mem_read
    write(CS, exe[0x200:])
    write(DS, exe[0xf6b0:0x1336c])
    for r, value in ((reg.UC_X86_REG_CS, CS//16), (reg.UC_X86_REG_DS, DS//16),
                     (reg.UC_X86_REG_SS, DS//16), (reg.UC_X86_REG_ES, DS//16)):
        cpu.reg_write(r, value)
    for stub in (0x1ace6, 0x1d64e, 0x1a7c2, 0x1ab92, 0x1c868, 0x11b40):
        write(CS + stub - 0x10000, b"\xc3")
    write(CS + 0x1ae2f - 0x10000, b"\xf6\x06\xc8\xdb\x01\xc3")
    write(CS + 0xf420, b"\xc3" * 0x42)
    write(CS + DRIVER, b"\xcb")

    def word(at):
        return int.from_bytes(read(DS + at, 2), "little")

    def put(at, value):
        write(DS + at, pack("<H", value & 0xffff))

    env = {}

    def tick():
        put(0xce7a, word(0xce7a) + 1)
        env["count"] += 1
        if env["count"] == env["key_tick"]:
            write(DS + 0xcee8, bytes((env["key"],)))
        if env["count"] == env["voice_end"]:
            if env["tag"] == 6:
                put(0x3821, 0)
            elif env["tag"] == 7:
                write(DS + 0xdc2b, b"\0")

    def carry():
        return cpu.reg_read(reg.UC_X86_REG_EFLAGS) & 1

    def on_spin(cpu, address, size, data):
        tick()

    def on_pending(cpu, address, size, data):
        if word(0xce7a) == cpu.reg_read(reg.UC_X86_REG_BX):
            tick()

    def on_branch(cpu, address, size, data):
        if carry():
            tick()

    def on_voice_test(cpu, address, size, data):
        if env["passes"]:
            tick()
        env["passes"] += 1

    def on_handler(cpu, address, size, data):
        i = (address - CS - 0xf420) // 2
        env["log"].append(i)
        if env["bumps"] >> i & 1:
            put(0xce7a, word(0xce7a) + 1)

    def on_bp(cpu, address, size, data):
        put(0xce7a, word(0xce7a) + env["bp"])

    def on_zoom(cpu, address, size, data):
        env["zoom"] += 1

    def on_action(cpu, address, size, data):
        raise RuntimeError(f"11B0D reached {address:X}")

    for address, hook in ((0x1e393, on_spin), (0x1e3a5, on_spin), (0x1ddda, on_pending),
                          (0x1e382, on_branch), (0x1abc4, on_branch), (0x1abd5, on_voice_test),
                          (0x1c868, on_zoom), (0x12b63, on_action), (0x12bb8, on_action)):
        cpu.hook_add(UC_HOOK_CODE, hook, begin=address, end=address)
    for i in range(5):
        cpu.hook_add(UC_HOOK_CODE, on_handler, begin=CS + 0xf420 + 2*i, end=CS + 0xf420 + 2*i)
    cpu.hook_add(UC_HOOK_CODE, on_bp, begin=CS + 0xf460, end=CS + 0xf460)

    def on_int(cpu, number, data):
        if number != 0x33 or cpu.reg_read(reg.UC_X86_REG_AX) != 3:
            raise RuntimeError(f"unexpected int {number:x}")
        for r in ("BX", "CX", "DX"):
            cpu.reg_write(getattr(reg, "UC_X86_REG_" + r), env["mouse"][r])

    cpu.hook_add(UC_HOOK_INTR, on_int)

    def on_menu(cpu, address, size, data):
        if not env.get("menu"):
            return
        if address == DRAW_ROW:
            env["rows"][cpu.reg_read(reg.UC_X86_REG_CX) & 0xff] = cpu.reg_read(reg.UC_X86_REG_AX)
        elif address == OPEN_PANELS:
            env["slides"] += 1
        elif address == 0x1ad21:
            # The slide's ticks are the window's menu_motion; the
            # shuffle reads the clock of the event.
            env["slow"] = 0
            put(0xce7a, env["ticks"])
        elif address == PLAY:
            env["track"] = cpu.reg_read(reg.UC_X86_REG_AX) & 0xff

    for address in (DRAW_ROW, OPEN_PANELS, 0x1ad21, PLAY):
        cpu.hook_add(UC_HOOK_CODE, on_menu, begin=address, end=address)

    def on_clock(uc, access, address, size, value, data):
        if env.get("slow"):
            put(0xce7a, word(0xce7a) + 1)

    cpu.hook_add(UC_HOOK_MEM_READ, on_clock, begin=DS + 0xce7a, end=DS + 0xce7b)

    def take(n):
        data = trace.read(n)
        if len(data) != n:
            raise ValueError("incomplete native trace")
        return data

    def call(entry, **regs):
        for name, value in regs.items():
            cpu.reg_write(getattr(reg, "UC_X86_REG_" + name.upper()), value & 0xffff)
        write(DS + 0xfffc, pack("<H", 0xf400))
        cpu.reg_write(reg.UC_X86_REG_SP, 0xfffc)
        cpu.emu_start(entry, CS + 0xf400, count=2000000)
        if cpu.reg_read(reg.UC_X86_REG_IP) != 0xf400:
            raise ValueError(f"{entry:x} did not return")

    def load_state(state):
        ticks, scan, escape = unpack("<HBB", state[:4])
        put(0xce7a, ticks)
        write(DS + 0xcee8, bytes((scan, escape)))
        write(DS + 0xdc66, state[4:4 + CALLBACKS])
        write(DS + 0xd826, state[4 + CALLBACKS:6 + CALLBACKS])
        write(DS + 0, state[6 + CALLBACKS:8 + CALLBACKS])
        write(DS + 0xdc2b, state[8 + CALLBACKS:9 + CALLBACKS])

    def dos_state():
        return (read(DS + 0xce7a, 2) + read(DS + 0xcee8, 2) + read(DS + 0xdc66, CALLBACKS) +
                read(DS + 0xd826, 2) + read(DS + 0, 2) + read(DS + 0xdc2b, 1))

    counts = dict.fromkeys(NAMES.values(), 0)
    skips = ticks_total = fired = zooms = pending = 0
    write(DS + 0x2942, b"\x40")
    write(DS + 0xce9a, b"\0")
    while (tag := take(1)[0]):
        name = NAMES.get(tag)
        if tag in ENTRY:
            ax, extra, flags, key_tick, key, bumps, opening = unpack("<HHBHBBB", take(10))
            before = take(STATE)
            result = take(1)[0]
            after = take(STATE)
            log = list(take(unpack("<H", take(2))[0]))
            load_state(before)
            write(DS + 0x227d, bytes((opening,)))
            env.update(tag=tag, count=0, key_tick=key_tick, key=key, bumps=bumps,
                       voice_end=extra if tag in (6, 7) else 0, bp=extra, log=[], passes=0)
            if tag == 6:
                write(DS + 0xdbc8, bytes((flags & 1,)))
                put(0x3821, flags >> 2 & 1)
            call(ENTRY[tag], ax=ax, bp=0xf460 if tag == 5 else 0)
            got = 0
            if tag in (3, 4):
                got = carry()
            elif tag == 5:
                got = 1 - carry()
            state = bytes(dos_state())
            if (state, got, env["log"]) != (after, result, log):
                raise ValueError(f"{name} case {counts[name]} ax {ax} flags {flags}: DOS "
                                 f"{state.hex()} {got} {env['log']} C {after.hex()} {result} {log}")
            skips += (tag in (3, 4) and result) or (tag == 5 and not result)
            ticks_total += (unpack("<H", after[:2])[0] - unpack("<H", before[:2])[0]) & 0xffff
            fired += len(log)
        elif tag == 8:
            ticks, top, table, start, poll, period = unpack("<6H", take(12))
            status = take(1)[0]
            expected = take(6)
            put(0xce7a, ticks)
            put(0x21da, top)
            put(top, table)
            write(DS + 0x476e, pack("<3H", start, poll, period))
            env["zoom"] = 0
            call(0x11ae7)
            if bytes(read(DS + 0x476e, 6)) != expected or status:
                raise ValueError(f"11AE7 case {counts[name]}: DOS {read(DS + 0x476e, 6).hex()} "
                                 f"C {expected.hex()} status {status}")
            zooms += env["zoom"]
        elif tag == 9:
            display, ticks, message_time, voice = unpack("<BHHB", take(6))
            image = take(0x3cbc)
            session = take(SESSION)
            expected = take(4)
            write(DS, image)
            write(DS + 0x46d6, session)
            put(0xce7a, ticks)
            put(0xdc5a, message_time)
            write(DS + 0xdc2b, bytes((voice,)))
            call(0x11b0d)
            got = bytes(read(DS + 0x46dd, 1) + read(DS + 0xf4, 2) + read(DS + 0xdc2b, 1))
            if got != expected:
                raise ValueError(f"11B0D case {counts[name]} display {display}: DOS {got.hex()} "
                                 f"C {expected.hex()} from 46DD {session[7]} 2788 {image[0x2788]} "
                                 f"stage {image[0x2a]} DC2B {voice}")
            pending += session[7] != expected[0]
        elif tag == 10:
            x, y, buttons, space, enter, keypad, fire, held, px, py = unpack("<HHBBBBBHHH", take(15))
            expected = take(7)
            # The driver's units: the shifts of 2580 and bits they drop.
            n = counts[name]
            sx, sy = n % 3, n // 3 % 2
            env["mouse"] = {"BX": buttons | (n * 0x1300 & 0xff00),
                            "CX": x << sx | (n * 7 & ((1 << sx) - 1)),
                            "DX": y << sy | (n & ((1 << sy) - 1))}
            put(0x2580, sx | sy << 8)
            put(0xdc48, 0x271c)
            write(DS + 0xcec8, bytes(13))
            write(DS + 0xceda, bytes(12) + bytes((keypad,)))
            write(DS + 0xceba, bytes((space,)))
            write(DS + 0xce9d, bytes((enter,)))
            write(DS + 0xdc57, bytes((fire,)))
            put(0xdc34, held)
            put(0xdc36, px)
            put(0xdc38, py)
            write(DS + 0x2942, b"\0")
            call(0x1df1e)
            write(DS + 0x2942, b"\x40")
            got = bytes(read(DS + 0xdc34, 6) + read(DS + 0xdc57, 1))
            if got != expected:
                raise ValueError(f"1DF1E case {n}: DOS {got.hex()} C {expected.hex()}")
        elif tag == 11:
            shuffle = take(1)[0]
            ticks, seed = unpack("<HH", take(4))
            image = take(0x3cbc)
            menus = take(5)
            env.update(rows=list(unpack("<5H", take(10))), slides=0, track=0, ticks=ticks,
                       menu=1, slow=1)
            expected = (take(MENUS_END - MENUS), take(5), unpack("<5H", take(10)), take(3),
                        take(1)[0], take(10), unpack("<H", take(2))[0], take(1)[0])
            write(DS, image)
            write(DS + 0xdce4, menus)
            put(0xce7a, ticks)
            put(0xd828, seed)
            write(DS + 0xdc36, bytes(4))
            write(DS + 0x3975, pack("<2H", DRIVER, CS//16))
            saved = [(stub, bytes(read(stub, 1))) for stub in MENU_STUBS]
            for stub in MENU_STUBS:
                write(stub, b"\xc3")
            call(0x1ac90 if shuffle else 0x1ac97)
            for stub, byte in saved:
                write(stub, byte)
            env.update(menu=0, slow=0)
            got = (bytes(read(DS + MENUS, MENUS_END - MENUS)), bytes(read(DS + 0xdce4, 5)),
                   tuple(env["rows"]), bytes(read(DS + 0x2943, 1) + read(DS + 0x3810, 1) +
                                             read(DS + 0x2788, 1)),
                   min(env["slides"], 1), bytes(read(DS + 0x37fa, 10)), word(0xd828), env["track"])
            for what, d, c in zip(("tables and stack", "DCE4..DCE8", "rows", "2943/3810/2788",
                                   "slide", "playlist", "1E3DF seed", "track"), got, expected):
                if d != c:
                    raise ValueError(f"{name} case {counts[name]} shuffle {shuffle}: {what} "
                                     f"DOS {d.hex() if isinstance(d, bytes) else d} "
                                     f"C {c.hex() if isinstance(c, bytes) else c}")
        else:
            raise ValueError(f"unknown record {tag}")
        counts[name] += 1
    if trace.read(1):
        raise ValueError("trailing native trace")
    print("Matched the waits: " + ", ".join(f"{n} {k}" for k, n in counts.items()))
    print(f"{ticks_total} simulated ticks, {skips} skips, {fired} timed callbacks, "
          f"{zooms} portrait zoom starts, {pending} time updates run")


if __name__ == "__main__":
    from pathlib import Path
    check(Path(sys.argv[1] if len(sys.argv) > 1 else "build/Release/waits_probe.exe"))
