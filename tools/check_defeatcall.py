"""Call 10D8E, the loss, up to its tail jump to 1DBEC in lockstep with
events.c's event_defeat up to the defeat menu.

defeatcall_probe sets the interruption 47A9, the loss 46D9, FB, 46EB and
the speaker 47C4 in mixed mid-game states and calls 10D8E. 1DBEC returns
at once, so the run ends at 10E3B's tail jump. The presentation calls
point at recording stubs: each appends {k, AL, word, word} to the log at
DS:F610 (count at F60E): 1DBB2, 1186B, 1D2BD, 10D45 (the sky flash),
198E6, 10E66 (the film), 188CA (AX the phrase), 180DF, 17B1B (SI),
191A0 (AL the face), 19EFD, 1D741 and 1D323 (BP, BX). The sprite calls
1C2FD and 1C22F, the far 3935 and the page copy 1C4CD only return. The
probe logs the same records from events.c and check_simcall.py compares
the log with the state.
"""
import sys

from check_simcall import check

STUB = 0x1f540  # past the end of the code image

# k: (address, stores after the record byte)
CALLS = ((0x1dbb2, ""), (0x1186b, ""), (0x1d2bd, ""), (0x10d45, ""), (0x198e6, ""),
         (0x10e66, ""), (0x188ca, "898512f6"), (0x180df, "898512f6"),
         (0x17b1b, "89b512f6"), (0x191a0, "888511f6"), (0x19efd, ""), (0x1d741, ""),
         (0x1d323, "89ad12f6 899d14f6"))


def stub(k, stores):
    """Record k at DS:F610+[F60E] with the registers stores names."""
    code = bytes.fromhex("57 8b3e0ef6 c68510f6") + bytes((k,))
    code += bytes.fromhex(stores)
    return code + bytes.fromhex("8306 0ef6 06 5f c3")


def setup(cpu):
    for k, (address, stores) in enumerate(CALLS):
        at = STUB + 0x20 * k
        cpu.mem_write(at, stub(k, stores))
        cpu.mem_write(address, b"\xe9" + ((at - address - 3) & 0xffff).to_bytes(2, "little"))
    for address in (0x1c2fd, 0x1c22f, 0x1c4cd, 0x1dbec):
        cpu.mem_write(address, b"\xc3")
    far = STUB + 0x20 * len(CALLS)
    cpu.mem_write(far, b"\xcb")
    cpu.mem_write(0x23935, (far - 0x10000).to_bytes(2, "little") + (0x1000).to_bytes(2, "little"))


if __name__ == "__main__":
    check(sys.argv[1] if len(sys.argv) > 1 else "build/Release/defeatcall_probe.exe",
          setup=setup, what="mixed mid-game losses")
