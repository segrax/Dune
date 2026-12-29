"""Compare full caption pages against CD 3.7 DNCDPRG and its VGA driver."""

import argparse
import hashlib
from pathlib import Path
from struct import pack, unpack
import subprocess

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
from unicorn import x86_const as reg

from check_attack import CS, DS, VGA, SHEET, SCREEN, EXE_HASH, resource


def select_font(cpu, fonts, language):
    """Run the DOS language loader up to the first archive read."""
    state = cpu.context_save()
    cpu.mem_write(DS + 0xceeb, bytes([language - 1]))
    cpu.reg_write(reg.UC_X86_REG_SP, 0xfffc)
    cpu.emu_start(0x1cfe4, 0x1cff6, count=16)
    if cpu.reg_read(reg.UC_X86_REG_IP) != 0xcff6:
        raise ValueError("DOS font selector did not reach load_resource")
    index = cpu.reg_read(reg.UC_X86_REG_SI)
    target = 16 * cpu.reg_read(reg.UC_X86_REG_ES) + cpu.reg_read(reg.UC_X86_REG_DI)
    offset, = unpack("<H", cpu.mem_read(DS + 0x31ff + 2*index, 2))
    name = bytes(cpu.mem_read(DS + offset + 2, 16)).split(b"\0", 1)[0]
    cpu.mem_write(target, fonts[name])
    cpu.context_restore(state)


def check(native, all_balloons=False):
    option = "--all-balloons" if all_balloons else "--caption-trace"
    # The complete phrase corpus exceeds 400 MiB of indexed pages.
    with subprocess.Popen([str(Path(native).resolve()), option], stdout=subprocess.PIPE) as proc:
        compare(proc.stdout, all_balloons)
        if proc.wait():
            raise ValueError("failed to produce native caption trace")


def compare(trace, all_balloons):
    exe = Path("data/DNCDPRG.EXE").read_bytes()
    if hashlib.sha256(exe).hexdigest() != EXE_HASH:
        raise ValueError("unsupported DNCDPRG.EXE")
    driver = resource(trace)
    fonts = {name: resource(trace) for name in (b"DNCHAR.BIN", b"DNCHAR2.BIN")}
    icons = resource(trace)
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    read, write = cpu.mem_read, cpu.mem_write
    write(CS, exe[0x200:])
    write(VGA+0x100, driver)
    write(VGA+0x1a1, b"\0")  # disable retrace wait

    def put(offset, fmt, *values):
        write(DS + offset, pack("<" + fmt, *values))

    # Font bitmaps follow the two width tables in the selected bank.
    put(0x2514, "2H", 0xcfec, 0xd46c)
    put(0xd834, "4H", 0, 0, 320, 200)
    put(0xdbd6, "3H", *([SCREEN//16]*3))
    put(0xdc32, "H", (DS + 0x4c60)//16)
    write(SHEET, icons)
    write(DS + 0xdbb0, icons[:2] + pack("<H", SHEET//16))
    write(0x1c137, b"\xc3")          # ICONES is already selected
    put(0xd824, "H", 42)
    put(0xfffc, "H", 0xf400)
    for i in range(48):
        put(0x38b5 + 4*i, "2H", 0x100 + 3*i, VGA//16)
    cpu.reg_write(reg.UC_X86_REG_CS, CS//16)
    cpu.reg_write(reg.UC_X86_REG_DS, DS//16)
    cpu.reg_write(reg.UC_X86_REG_SS, DS//16)

    def run(address):
        cpu.reg_write(reg.UC_X86_REG_SP, 0xfffc)
        cpu.reg_write(reg.UC_X86_REG_SI, 0xa6b0)
        cpu.emu_start(address, 0x1f400, count=3000000)
        if cpu.reg_read(reg.UC_X86_REG_IP) != 0xf400:
            raise ValueError(f"routine {address:x} failed to return")

    # Preload the five portrait resources. The game still selects
    # the actor, applies the palette and draws both inset sprites.
    for i, cause in enumerate((2,3,4,6,7)):
        sheet = resource(trace)
        actor = read(DS + 0x225d + cause, 1)[0]
        seg = 0x7000 + 0x1000*i
        write(16*seg, sheet)
        write(DS + 0xd844 + 4*(actor+2), sheet[:2]+pack("<H",seg))
    # The defeat screen uses a dedicated rectangle and always prints
    # the caption, even when ordinary dialogue is set to speech only.
    put(0x47ac, "2H", 0, 0x6000)
    put(0x46eb, "B", 0)
    put(0xc6, "B", 0)
    put(0x227d, "B", 0)
    for language in range(1, 8):
        select_font(cpu, fonts, language)
        write(0x60000, resource(trace))
        for cause in (2, 3, 4, 6, 7):
            actual = trace.read(64000)
            colors = trace.read(768)
            if len(actual) != 64000 or len(colors)!=768:
                raise ValueError("truncated obituary trace")
            for captions in range(3):
                write(SCREEN, bytes([37])*64000)
                put(0x28e7, "B", captions)
                put(0x46d9, "B", cause)
                put(0x47c4, "H", 0)
                cpu.reg_write(reg.UC_X86_REG_SP, 0xfffc)
                put(0xdbb4, 'B', 0xff)
                put(0x2784, 'H', 0xffff)
                put(0x22a6, "H", 0xffff)
                write(VGA+0x5bf, bytes(768))
                cpu.emu_start(0x10dca, 0x10e1b, count=3000000)
                if cpu.reg_read(reg.UC_X86_REG_IP) != 0x0e1b:
                    raise ValueError("defeat caption failed to return")
                dos = read(SCREEN, 64000)
                if dos != actual:
                    i = next(i for i, v in enumerate(dos) if v != actual[i])
                    raise ValueError(f"obituary language {language} cause {cause} mode {captions} "
                                     f"at {i%320},{i//320}: DOS {dos[i]}, native {actual[i]}")
                dac = read(VGA+0x5bf,768)
                if colors != dac:
                    i = next(i for i, v in enumerate(dac) if v != colors[i])
                    raise ValueError(f"obituary cause {cause} byte {i} DOS={dac[i]} C={colors[i]}")
    write(DS + 0xdbb0, icons[:2] + pack("<H", SHEET//16))
    print("Matched 105 DOS obituary pages and inset palettes across seven languages and three caption modes")

    # Capture 18F28's results before 18B78 adjusts the text height.
    background = None
    def capture_background(cpu, address, size, user_data):
        nonlocal background
        background = b"".join(read(DS + offset, n) for offset, n in (
            (0x479e, 2), (0x4784, 8), (0x478d, 12), (0x1be2, 10), (0x1bee, 2), (0x1c06, 2)))

    cpu.hook_add(UC_HOOK_CODE, capture_background, begin=0x18b1e, end=0x18b1e)
    # 18B19 jb 18B10 follows call 18CCD. The C models its carry as the
    # constant 0 (text.c choose_phrase_rectangle_carry), so every page
    # must reach 18B19 with CF clear and never take the jump to 18B10.
    # After each page the RET at 18B10 is also called directly; like
    # text.c return_without_phrase_rectangle it must leave DS and the
    # screen as they were.
    carry = {"jb": 0, "set": 0, "18b10": 0, "direct": 0}
    def phrase_carry(cpu, address, size, user_data):
        if address == 0x18b10:
            carry["18b10"] += 1
            return
        carry["jb"] += 1
        carry["set"] += cpu.reg_read(reg.UC_X86_REG_EFLAGS) & 1
    cpu.hook_add(UC_HOOK_CODE, phrase_carry, begin=0x18b10, end=0x18b10)
    cpu.hook_add(UC_HOOK_CODE, phrase_carry, begin=0x18b19, end=0x18b19)
    cpu.ctl_flush_tb()
    labels = ("subtitle", "prologue", "march", "report", "balloon")
    count = [0]*len(labels)
    while mode := trace.read(1):
        kind = mode[0]
        if kind == 255:
            select_font(cpu, fonts, trace.read(1)[0])
            continue
        count[kind] += 1
        native_background = trace.read(36)
        background = None
        for offset in (0x1bea, 0x1bee, 0x1c06):
            put(offset, "H", 0)
        put(0xfb, "B", 0)
        phrase = resource(trace)
        actual = trace.read(64000)
        if len(actual) != 64000 or len(phrase) >= 800:
            raise ValueError("invalid caption trace")
        write(SCREEN, bytes(64000))
        write(DS + 0xa6b0, phrase.replace(b"\n", b"\r") + b"\xff")
        put(0x227d, "B", kind == 1)  # prologue
        put(0x28e7, "B", kind in (1, 4))
        put(0x46eb, "B", kind in (2, 3))  # chief panel
        put(0x46ef, "H", 1)          # portrait already open
        put(0x4784, "4H", 0, 5, 0, 1)
        if kind == 4:
            actor = (count[kind]-1) % 18
            left = read(DS + 0x22a8 + actor, 1)[0]
            for size in range(3):    # 191CE copies the appearance's margin
                put(0x2224 + 8*size, "H", left)
            put(0x4784, "4H", 40, 16, 16, 16)
        put(0x2244, "4H", 78, 8, 153, 25 if kind == 2 else 63)
        put(0x479e, "H", 0)          # no preceding phrase
        put(0x47c4, "H", 0)
        put(0x46d9, "B", 0)
        put(0xc6, "B", 0)
        put(0xea, "B", 0)
        run(0x1d068)                 # large font
        run(0x18b11)
        before = read(DS, 0x10000) + read(SCREEN, 64000)
        jumped = carry["18b10"]
        run(0x18b10)
        if read(DS, 0x10000) + read(SCREEN, 64000) != before:
            raise ValueError(f"{labels[kind]} {count[kind]}: 18B10 changed DS or the screen")
        carry["18b10"] = jumped
        carry["direct"] += 1
        if native_background != background:
            raise ValueError(f"{labels[kind]} {count[kind]} 18F28: "
                             f"DOS {background.hex()}, native {native_background.hex()}")
        if kind == 0:
            run(0x19025)             # copy outlined scratch text to page
        if kind == 4 and trace.read(2) != read(DS + 0xd824, 2):
            raise ValueError(f"balloon {count[kind]} used a different random sequence")
        dos = read(SCREEN, 64000)
        if dos != actual:
            i = next(i for i, v in enumerate(dos) if v != actual[i])
            raise ValueError(f"{labels[kind]} {count[kind]} at {i%320},{i//320}: "
                             f"DOS {dos[i]}, native {actual[i]}")
    if count != [132, 62, 20, 6, 6971 if all_balloons else 132]:
        raise ValueError(f"incomplete caption trace {count}")
    if carry["jb"] != sum(count) or carry["set"] or carry["18b10"] or carry["direct"] != sum(count):
        raise ValueError(f"18CCD carry differs from the C constant: {carry}")
    print(f"Matched {sum(count)} DOS caption pages and 18F28 state across seven languages")
    print(f"Matched 18CCD+18B10 carry on {carry['jb']} direct calls of 18B11 (never taken) "
          f"and {carry['direct']} direct calls of 18B10 (no change to DS or the screen)")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("native", nargs="?", default="build/Release/text_test.exe")
    parser.add_argument("--all-balloons", action="store_true",
                        help="check every localized phrase section in the balloon renderer")
    args = parser.parse_args()
    check(args.native, args.all_balloons)
