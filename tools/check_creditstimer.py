"""Compare 109F5 start_book_credits and 10A3E stop_credits_timer with
visions.c.

109F5 and 10A3E run unstubbed with their 1DA25 add_timed_callback and
1DA5F remove_timed_callback on the DC66 list. 109EF (start_credits_movie,
the scenes' row) is replaced by a counter, 1C0F4 by RET and 1AD50 by a
counter. Per case the probe gives a random DC66 list, 227D and 3810;
after 109F5 the list must equal the native one after start_book_credits,
109EF must have run once (the native film opened on its first frame),
1AD50 must have run unless 227D is clear and 3810 bit 0 set (the
window's soundtrack cue on that test) and CF must be clear; after 10A3E the list
must equal the native one after stop_credits_timer."""
import argparse
import random
from pathlib import Path
from struct import pack, unpack_from
from subprocess import check_output
from hashlib import sha256

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
from unicorn import x86_const as reg

from check_save import DIGEST, EXE
from check_viewfx import CS, DS

LIST = 0x7e
STOP = 0xf400


def check(native, seed):
    exe = EXE.read_bytes()
    if sha256(exe).hexdigest() != DIGEST:
        raise ValueError("Expected DNCDPRG.EXE CD 3.7")
    trace = check_output([native.resolve(), str(seed)], cwd=EXE.parents[1])
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    cpu.mem_write(CS, exe[0x200:])
    cpu.mem_write(CS+0x9ef, bytes.fromhex("ff 06 00 f0 f8 c3"))
    cpu.mem_write(CS+0xc0f4, b"\xc3")
    cpu.mem_write(CS+0xad50, bytes.fromhex("ff 06 02 f0 c3"))
    for r, v in ((reg.UC_X86_REG_CS, CS), (reg.UC_X86_REG_DS, DS),
                 (reg.UC_X86_REG_SS, DS), (reg.UC_X86_REG_ES, DS)):
        cpu.reg_write(r, v//16)

    def call(entry):
        cpu.mem_write(DS+0xfffc, pack("<H", STOP))
        cpu.reg_write(reg.UC_X86_REG_SP, 0xfffc)
        cpu.reg_write(reg.UC_X86_REG_EFLAGS, 0x203)
        cpu.emu_start(CS+entry, CS+STOP, count=10000)
        if cpu.reg_read(reg.UC_X86_REG_IP) != STOP:
            raise ValueError(f"{entry:x} stopped at {cpu.reg_read(reg.UC_X86_REG_IP):x}")

    def compare(label, native_list):
        dos = bytes(cpu.mem_read(DS+0xdc66, LIST))
        if dos != native_list:
            raise ValueError(f"{label}: DC66 DOS {dos.hex()} C {native_list.hex()}")

    at = cases = starts = music = removed = 0
    while trace[at] != 255 or len(trace)-at > 1:
        label = f"case {cases}"
        before = trace[at:at+LIST]
        opening, mode, opened = trace[at+LIST:at+LIST+3]
        started = trace[at+LIST+3:at+2*LIST+3]
        closed = trace[at+2*LIST+3]
        stopped = trace[at+2*LIST+4:at+3*LIST+4]
        at += 3*LIST+4
        if not opened or not closed:
            raise ValueError(f"{label}: the native film did not open and close")
        cpu.mem_write(DS+0xdc66, before)
        cpu.mem_write(DS+0x227d, bytes([opening]))
        cpu.mem_write(DS+0x3810, bytes([mode]))
        cpu.mem_write(DS+0xf000, bytes(4))
        call(0x9f5)
        if cpu.reg_read(reg.UC_X86_REG_EFLAGS) & 1:
            raise ValueError(f"{label}: 109F5 returned CF")
        films, cue = unpack_from("<2H", cpu.mem_read(DS+0xf000, 4))
        if films != 1:
            raise ValueError(f"{label}: 109EF ran {films} times")
        if cue != (bool(opening) or not mode & 1):
            raise ValueError(f"{label}: 1AD50 ran {cue} times (227D {opening}, 3810 {mode:02X})")
        compare(f"{label} 109F5", started)
        call(0xa3e)
        compare(f"{label} 10A3E", stopped)
        count = unpack_from("<H", before, 4)[0]
        starts += count < 20
        music += cue
        removed += unpack_from("<H", started, 4)[0] != unpack_from("<H", stopped, 4)[0]
        cases += 1
    print(f"Matched {cases} 109F5 start_book_credits and 10A3E stop_credits_timer "
          f"runs ({starts} added to DC66, {removed} removals, {music} credits music "
          "cues) against start_book_credits and stop_credits_timer")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("native", type=Path)
    parser.add_argument("--seed", type=int, default=random.randrange(1 << 30))
    args = parser.parse_args()
    try:
        check(args.native, args.seed)
    except Exception:
        print(f"seed {args.seed}")
        raise
