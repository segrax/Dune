"""Call the dialogue and detail-map routines in lockstep with their C.

uicall_probe constructs the states these routines see when the dialogue
or the detail map reaches them: the turn-back menu records, the flight
danger sample, the companion choice, recruitment, the spare equipment
test, the attack close, and the moving sprite list at 3CBE with the
marker table at A5C0 that 166B1, 173EF and 18308 edit. The records
follow check_simcall.py, which runs and compares them.
"""
import sys

from check_save import EXE
from check_simcall import check

CODE = EXE.read_bytes()[512:]


def original(address):
    """check_sim.py stubs these as presentation; put the first byte back."""
    return address, CODE[address - 0x10000:address - 0xffff]


# 1C6AD redraws the damaged rectangle; the list itself is compared. The
# marker routines 18326, 18461 and 1846C run.
MARKERS = ((0x1c6ad, b"\xc3"), original(0x18326), original(0x18461), original(0x1846c))
PATCHES = {0x166b1: MARKERS, 0x173ef: MARKERS, 0x18308: MARKERS,
           0x10b21: (original(0x10b21),)}

if __name__ == "__main__":
    check(sys.argv[1] if len(sys.argv) > 1 else "build/Release/uicall_probe.exe",
          patches=PATCHES, what="constructed dialogue and detail-map states")
