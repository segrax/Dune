"""Record the calls of 1E594 init_system and 100B0 init_game_data in
lockstep with initcall_probe.

1E594 runs with DS at the PSP (3000h) and the relocated F4Bh at 1E595
patched to the data segment. Every callee is a recording RET: F0FF,
E675 (A), the video group E57B, [38B9], C08E, F0F6 (BP 0 or not, so
DBD4 is tried) and [38B5] (V), EA32 (J), E97A (M), E85C (T), EA7B (K),
[3925] (W, AL), DB14 (B, AX BX CX DX), DB03 (P, DX BX), E76A (N),
CE6C (H), C07C (b), C0AD (c) and the C412 tail jump (d). INT 21h
(drive and Ctrl-Break state) has no Port counterpart. CEEB and DC46
are compared with runtime.language and cursor_visible; language 7,
which has no text table, is 0 in the Port. 100B0 runs with 0:046C set,
100D1 (L), 10169 (I), 1DA53 (C) and 1B17A (R) recorded, and D824,
D826 and D828 compared with the C random state.
"""
from hashlib import sha256
from io import BytesIO
from pathlib import Path
from struct import pack, unpack
from subprocess import check_output
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE, UC_HOOK_INTR
import unicorn.x86_const as reg
from check_save import EXE, DIGEST

CODE, DATA, PSP = 0x10000, 0x20000, 0x30000
RETURN = 0xf400
FAR = {0x38b9: 0xf500, 0x38b5: 0xf510, 0x3925: 0xf520}
NEAR = {0xf0ff: None, 0xe675: "A", 0xe57b: "V", 0xc08e: "V", 0xf0f6: "V",
        0xea32: "J", 0xe97a: "M", 0xe85c: "T", 0xea7b: "K", 0xdb14: "B",
        0xdb03: "P", 0xe76a: "N", 0xce6c: "H", 0xc07c: "b", 0xc0ad: "c",
        0xc412: "d", 0x00d1: "L", 0x0169: "I", 0xda53: "C", 0xb17a: "R"}
LETTERS = {0x38b9: "V", 0x38b5: "V", 0x3925: "W"}


def main(probe):
    exe = EXE.read_bytes()
    if sha256(exe).hexdigest() != DIGEST:
        raise ValueError("Expected the supplied CD 3.7 executable")
    image = exe[0xf6b0:0x1336c]
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    cpu.mem_write(CODE, exe[512:0xf6b0])
    cpu.mem_write(CODE + 0xe595, pack("<H", DATA >> 4))
    events = []
    state = {"bp": 0}

    def regs(*names):
        return [cpu.reg_read(getattr(reg, "UC_X86_REG_" + n)) for n in names]

    def near(uc, address, size, _):
        offset = address - CODE
        letter = NEAR[offset]
        if offset == 0xf0f6:
            uc.reg_write(reg.UC_X86_REG_BP, state["bp"])
        if letter == "B":
            events.append(("B", *regs("AX", "BX", "CX", "DX")))
        elif letter == "P":
            events.append(("P", *regs("DX", "BX")))
        elif letter == "V":
            if not events or events[-1] != ("V",):
                events.append(("V",))
        elif letter:
            events.append((letter,))

    def far(uc, address, size, _):
        offset = address - CODE
        name = next(k for k, v in FAR.items() if v == offset)
        if LETTERS[name] == "W":
            events.append(("W", regs("AX")[0] & 0xff))
        elif events[-1] != ("V",):
            events.append(("V",))

    for offset in NEAR:
        cpu.mem_write(CODE + offset, b"\xc3")
        cpu.hook_add(UC_HOOK_CODE, near, begin=CODE + offset, end=CODE + offset)
    for offset in FAR.values():
        cpu.mem_write(CODE + offset, b"\xcb")
        cpu.hook_add(UC_HOOK_CODE, far, begin=CODE + offset, end=CODE + offset)

    def dos(uc, number, _):
        if number != 0x21:
            raise ValueError(f"Unexpected INT {number:x}")
        ah = uc.reg_read(reg.UC_X86_REG_AH)
        if ah == 0x19:
            uc.reg_write(reg.UC_X86_REG_AL, 2)
        elif ah == 0x33:
            uc.reg_write(reg.UC_X86_REG_DL, 1)
        else:
            raise ValueError(f"Unexpected INT 21h AH {ah:x}")

    cpu.hook_add(UC_HOOK_INTR, dos)

    def call(entry, data, ds):
        cpu.mem_write(DATA, data)
        cpu.reg_write(reg.UC_X86_REG_CS, CODE >> 4)
        cpu.reg_write(reg.UC_X86_REG_DS, ds >> 4)
        for r in (reg.UC_X86_REG_ES, reg.UC_X86_REG_SS):
            cpu.reg_write(r, DATA >> 4)
        cpu.reg_write(reg.UC_X86_REG_SP, 0xfff0)
        cpu.mem_write(DATA + 0xfff0, pack("<H", RETURN))
        events.clear()
        cpu.emu_start(entry, CODE + RETURN, count=2000000)
        if cpu.reg_read(reg.UC_X86_REG_IP) != RETURN:
            raise ValueError(f"{entry:x} stopped at {cpu.reg_read(reg.UC_X86_REG_IP):x}")

    out = BytesIO(check_output([probe.resolve()], cwd=EXE.parents[1]))

    def take(n):
        data = out.read(n)
        if len(data) != n:
            raise ValueError("Truncated probe record")
        return data

    def word():
        return unpack("<H", take(2))[0]

    def native_events():
        data = BytesIO(take(word()))
        result = []
        while letter := data.read(1).decode():
            count = {"W": 1, "B": 4, "P": 2}.get(letter, 0)
            words = unpack(f"<{count}H", data.read(2 * count))
            result.append((letter, *words))
        return result

    counts = {}
    while tag := out.read(1):
        counts[tag] = counts.get(tag, 0) + 1
        if tag == b"S":
            system = word()
            native = native_events()
            language, cursor = take(2)
            data = bytearray(image)
            data[0x2942] = system
            for name, offset in FAR.items():
                data[name:name + 4] = pack("<HH", offset, CODE >> 4)
            data[0x3cbc:0xdd1d] = bytes([0x5a]) * (0xdd1d - 0x3cbc)
            state["bp"] = 0 if system & 1 else 0x7000
            call(0x1e594, bytes(data), PSP)
            if events != native:
                raise ValueError(f"1E594 with 2942={system:02x}: DOS {events} C {native}")
            read = cpu.mem_read
            dos_language = read(DATA + 0xceeb, 1)[0]
            if (dos_language if dos_language < 7 else 0) != language:
                raise ValueError(f"1E594 CEEB {dos_language} C {language}")
            if read(DATA + 0xdc46, 1)[0] != cursor:
                raise ValueError(f"1E594 DC46 {read(DATA + 0xdc46, 1)[0]:x} C {cursor:x}")
            if unpack("<H", read(DATA + 0xdc48, 2))[0] != 0x271c:
                raise ValueError("1E594 DC48")
        elif tag == b"G":
            ticks = word()
            native = native_events()
            seeds = unpack("<3H", take(6))
            cpu.mem_write(0x46c, pack("<H", ticks))
            call(0x100b0, image, DATA)
            if events != native:
                raise ValueError(f"100B0: DOS {events} C {native}")
            dos_seeds = unpack("<3H", cpu.mem_read(DATA + 0xd824, 6))
            if dos_seeds != seeds:
                raise ValueError(f"100B0 seeds DOS {dos_seeds} C {seeds}")
        else:
            raise ValueError(f"Unknown probe record {tag!r}")
    if counts != {b"S": 256, b"G": 16}:
        raise ValueError(f"Probe records {counts}")
    print("Matched the 1E594 call sequence for 256 2942 values, CEEB and DC46, "
          "and the 100B0 calls and D824..D828 seeds for 16 tick counts")


if __name__ == "__main__":
    main(Path(sys.argv[1]))
