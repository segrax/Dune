"""Call 13AF9 prepare_dialogue_backdrop of the CD code in lockstep with
portrait.c.

backdrop_probe sends random DBDA pages and DBDE backdrops with random
47A4 room flags, 47C4 speakers, 476C chief slots, 47F8 anchors and the
2B battle flag. 13AF9 runs whole with the DNVGA driver loaded behind the
38B5 table: 3949 BP=6 enlarges the anchor's 80 by 38 pixels from DBDA
into DBDE and 1C43E copies the 1470 view from DBDE to DBD6 through 38ED.
137B5, the room drawing, returns at once (the C draws nothing either).
Both pages are compared after every call, with the check_simcall.py
state blocks.
"""
import sys

from check_simcall import check

PATCHES = {0x13af9: ((0x137b5, b"\xc3"),)}

if __name__ == "__main__":
    check(sys.argv[1] if len(sys.argv) > 1 else "build/Release/backdrop_probe.exe",
          PATCHES, what="dialogue backdrops")
