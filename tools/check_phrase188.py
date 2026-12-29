"""Compare 188AF present_phrase with tools/phrase188_probe.c on the
check_r3map machine (the CD loader, DNVGA and DUNE.DAT resident).

A case is a dialogue line of a local speaker in room 1 of a site after
initial_game_view, as 19F9E presents it: DOS 191A0 runs with AX the
speaker on the native state after load_portrait (19FEF, 19FF3), then
188AF unstubbed with AX the phrase: 4780, 47E0, the 46EB bit 6 test,
1CF70 and 1D00F (the bank 477C selects against AAD6, from DUNE.DAT),
188F1, 188D2's 18944 and 188DA's 28E7 test into 18888 or 188E1's 18B11
layout. Then 1978E presents the face. Some cases present a second
phrase of the same speaker, whose 18C8A erases the first. Only 180DF,
where 188C7 goes with 46EB bit 6, is a ret: check_chiefreport runs it
(18064). Before 191A0 the DOS state takes the native 4780, the 4784
margins of 19F6A, 479E, 47A4, 47C4 and the D824 random states (18DD3
rolls for a balloon), and three words the image lacks: 47A0 (CEEC),
DC32 (1E5BF's DS:4C60 strip) and 22A6 (the sheet before the load).
After each call the front and back pages, DAC, DS, session, the random
states and 4780, 478C, 479E, 47A4, 47C4 and 47E0 are compared with the
native state after load_portrait, present_phrase and present_portrait."""
from io import BytesIO
from pathlib import Path
from struct import pack, unpack
from subprocess import check_output
import sys

from unicorn import UC_HOOK_CODE
from check_save import EXE
import check_r3map
from check_r3map import DS, STATE, BACK, FRONT, Machine, take, put_state, compare

MARCH = 0x180df
FIELDS = ((0x4780, 2), (0x478c, 1), (0x479e, 2), (0x47a4, 1), (0x47c4, 2), (0x47e0, 1))
SESSION_SIZE = 0x188


def check(probe):
    trace = BytesIO(check_output([Path(probe).resolve()], cwd=EXE.parents[1]))
    m = Machine()
    marches = [0]
    m.cpu.hook_add(UC_HOOK_CODE, lambda *_: marches.__setitem__(0, marches[0] + 1),
                   begin=MARCH, end=MARCH)

    def state():
        s = take(trace, STATE)
        return s, take(trace, SESSION_SIZE), take(trace, 1)[0], take(trace, 6)

    def verify(label, s, pages):
        main, session, march, seeds = s
        if bytes(m.read(DS + 0xd824, 6)) != seeds:
            raise ValueError(f'{label}: random states DOS {bytes(m.read(DS + 0xd824, 6)).hex()} '
                             f'C {seeds.hex()}')
        compare(m, label, main, pages)
        for at, n in FIELDS:
            dos, c = bytes(m.read(DS + at, n)), session[at - 0x46d6:at - 0x46d6 + n]
            if dos != c:
                raise ValueError(f'{label}: DS:{at:X} DOS {dos.hex()} C {c.hex()}')
        if march != marches[0]:
            raise ValueError(f'{label}: 180DF DOS {marches[0]} C {march}')

    counts = [0, 0, 0, 0]
    while (tag := take(trace, 1)[0]):
        phrase, = unpack('<H', take(trace, 2))
        bank, mode, captions, flags = take(trace, 4)
        line_flags = take(trace, 2)
        label = f'case {counts[0]} tag {tag} phrase {phrase:X} bank {bank} 28E7 {captions} 46EB {flags:X}'
        if tag == 1:
            speaker, sheet = unpack('<HH', take(trace, 4))
            loaded = state()
            put_state(m, loaded[0])
            m.write(MARCH, b'\xc3')
            session = loaded[1]
            for at, n in ((0x4780, 2), (0x4784, 9), (0x479e, 2), (0x47a4, 1), (0x47c4, 2)):
                m.write(DS + at, session[at - 0x46d6:at - 0x46d6 + n])
            m.write(DS + 0xd824, loaded[3])
            # 47A0, the width table that 19F88's 1D068 leaves after the
            # 19F6A margins (the image holds 0).
            m.write(DS + 0x47a0, pack('<H', 0xceec))
            # DC32, the subtitle strip at DS:4C60 that 1E5BF stores at
            # startup (the image holds 0).
            m.write(DS + 0xdc32, pack('<H', (DS + 0x4c60) >> 4))
            # 22A6, the sheet before load_portrait, so that 191A0 loads it.
            m.write(DS + 0x22a6, pack('<H', sheet))
        m.write(DS + 0x477c, pack('<H', 0xffff if bank == 2 else 0))
        m.write(DS + 0x47de, line_flags)
        m.write(DS + 0x47e0, bytes([mode]))
        m.write(DS + 0x28e7, bytes([captions]))
        m.write(DS + 0x46eb, bytes([flags]))
        if tag == 1:
            marches[0] = 0
            m.call(0x191a0, ax=speaker)
            verify('191A0 ' + label, loaded, {FRONT: None, BACK: None})
            counts[0] += 1
        marches[0] = 0
        m.call(0x188af, ax=phrase)
        verify('188AF ' + label, state(), {BACK: None})
        counts[1 if tag == 1 else 2] += 1
        m.call(0x1978e)
        verify('1978E ' + label, state(), {FRONT: None, BACK: None})
        counts[3] += 1
    print(f'  Matched {counts[0]} 191A0 loads, {counts[1]} first and {counts[2]} second '
          f'188AF phrases and {counts[3]} 1978E faces: pages, DAC, DS and session')


if __name__ == '__main__':
    check(sys.argv[1] if len(sys.argv) > 1 else 'build/Release/phrase188_probe.exe')
