"""Call the game's side of the music driver in lockstep with music.c.

musiccall_probe constructs DBCA..DBD3, the playlist at 37FA with its
cursor 380E, the mode 3810, mute 2943, the devices DBC8, the opening, the
voice DC2B and CE7A, and calls 1ACE6, 1AD43, 1AD50, 1AD57, 1AD5E, 1AD95,
1ADBE, 1AE04, 1AE62, 1AEB7, 1AEC6, 1EFBA (the IRQ tick), 1DE0C (the whole
wait, with a simulated tick) and 1AE3F.
The far entries 3971..3985 of the separately loaded driver point at recording
stubs: each appends {entry, AL, word, word} to the log at DS:F610 (count
at F60E) and returns the status the probe put at DS:F600+entry; 3981 also
returns the bar and ticks at F60A and F60C. The probe's MusicDriver logs
the same records from music.c, and check_simcall.py compares the log
with the state.
"""
import sys

from check_save import EXE
from check_simcall import check

CODE = EXE.read_bytes()[512:]
STUB = 0x1f540  # past the end of the code image


def original(address):
    """check_simcall.py stubs 1ACE6 for 1D9D2; put the first byte back."""
    return address, CODE[address - 0x10000:address - 0xffff]


def stub(k):
    """Record entry k at DS:F610+[F60E], return AL=[F600+k]."""
    code = bytes.fromhex("57 8b3e0ef6 c68510f6") + bytes((k,))
    if k == 0:  # 3971 start: AL once, SI the song offset
        code += bytes.fromhex("888511f6 89b512f6")
    elif k == 3:  # 397D fade: AX duration, BX level and pan
        code += bytes.fromhex("898512f6 899d14f6")
    elif k == 5:  # 3985 volume: AL level, AH pan
        code += bytes.fromhex("898512f6")
    code += bytes.fromhex("8306 0ef6 06 a0") + bytes((k, 0xf6))
    if k == 4:  # 3981 tick: BX bar, CX ticks left
        code += bytes.fromhex("8b1e0af6 8b0e0cf6")
    return code + bytes.fromhex("5f cb")


def setup(cpu):
    for k in range(6):
        cpu.mem_write(STUB + 0x20 * k, stub(k))
        cpu.mem_write(0x23971 + 4 * k, (0xf540 + 0x20 * k).to_bytes(2, "little") +
                      (0x1000).to_bytes(2, "little"))
    assert CODE[0xde42:0xde45] == bytes.fromhex("e81eff")  # 1DE42 call 1DD63
    # F0B9 load_resource records the resource SI at DS:F608.
    cpu.mem_write(0x1f0b9, bytes.fromhex("8936 08f6 c3"))


# 1DE0C calls 1DD63 at 1DE42 through a simulated IRQ at CS:F700: on pass
# [F6F0] = [F6F2] it puts make code 39h in CEE8, runs 1DD63 (with its
# 1ACE6 poll), and when that does not skip moves CE7A, the bar DBCE and the
# ticks left DBD0 and counts the pass at F6F0, as the probe's PlayWaits tick.
CUE_TICK = (0x1f700, bytes.fromhex("a1f0f6 3b06f2f6 7505 c606e8ce39 e852e6 7212"
                                   "ff06f0f6 ff067ace ff06cedb 832ed0db05 f8 c3"))
PATCHES = {0x1ace6: (original(0x1ace6),),
           0x1de0c: (original(0x1ace6), (0x1de42, bytes.fromhex("e8bb18")), CUE_TICK),
           # F0F6 allocate records the requested CX at DS:F608.
           0x1ae3f: ((0x1f0f6, bytes.fromhex("890e08f6c3")),)}

if __name__ == "__main__":
    check(sys.argv[1] if len(sys.argv) > 1 else "build/Release/musiccall_probe.exe",
          patches=PATCHES, setup=setup, what="constructed music driver states")
