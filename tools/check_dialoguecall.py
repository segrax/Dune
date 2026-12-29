"""Call the chief's order routines in lockstep with troops.c.

dialoguecall_probe constructs troops, the selected troop 1954 with 46EB,
and prisoners (47A2, 4768, EE, ED), and calls 16A33, 16A35, 16A83, 16A87
(into 16A89), 17BB9, 182DA and 19584 with their real callees (131F6,
12E98, 16ACB, 1693B, 19F82, 1A1C4, 19901), and 1A0F1 on a line record
with the mode 28E7.
The dialogue engine entries 196F1 check_actor_event, 1970B, 19EFD
start_dialogue_voice and 1A1E2 (the reply test), the menu entries 1D2E2
and 18770 and 18C8A erase_previous_phrase jump to recording stubs: each appends {entry, 0, AX, 0} to the
log at DS:F610 (count at F60E). 196F1 puts the reply DS:F601 in 47A5 and
returns CF when DS:F600 is 0, 1970B when DS:F604 is 0, and 1A1E2 keeps
its compare of 47A5 with FFh. The probe's OrderEngine logs the same
records from the C.
"""
import sys

from check_save import EXE
from check_simcall import check

CODE = EXE.read_bytes()[512:]
STUB = 0x1f600  # past the end of the code image
# Entry, record kind, logs AX, first bytes, the stub's tail.
ENGINE = ((0x196f1, 1, True, "a3c447", "50 a001f6 a2a547 58 803e00f601 c3"),
          (0x19efd, 2, False, "a0dc47", "c3"),
          (0x1a1e2, 3, False, "803ea547ff", "803ea547ff c3"),
          (0x1970b, 4, True, "8bf0d1e6", "803e04f601 c3"),
          (0x1d2e2, 5, False, "e83100", "c3"),
          (0x18770, 6, False, "803e5419", "c3"),
          (0x18c8a, 7, False, "33c08706", "c3"))


def stub(k, ax, tail):
    """Record kind k (with AX) at DS:F610+[F60E]."""
    code = bytes.fromhex("57 8b3e0ef6 c68510f6") + bytes((k,))
    if ax:
        code += bytes.fromhex("898512f6")
    return code + bytes.fromhex("8306 0ef6 06 5f" + tail)


def setup(cpu):
    for i, (entry, k, ax, first, tail) in enumerate(ENGINE):
        first = bytes.fromhex(first)
        assert CODE[entry - 0x10000:entry - 0x10000 + len(first)] == first
        target = STUB + 0x30 * i
        code = stub(k, ax, tail)
        assert len(code) <= 0x30
        cpu.mem_write(target, code)
        cpu.mem_write(entry, b"\xe9" + ((target - entry - 3) & 0xffff).to_bytes(2, "little"))


if __name__ == "__main__":
    check(sys.argv[1] if len(sys.argv) > 1 else "build/Release/dialoguecall_probe.exe",
          setup=setup, what="constructed orders and prisoners")
