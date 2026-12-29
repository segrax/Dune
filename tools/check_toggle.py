"""Compare 11860 initial_game_view and 10FC5 play_fight with
tools/toggle_probe.c on the check_r3map machine (the CD loader, DNVGA,
the map and globe resources and DUNE.DAT resident, no IRQ 0).

11860 runs whole from a new game in room 1 of a site: 11843's rewind
(117BE, 1E387), 1DAA3 and the FB negation, then either 15A1A into the
map (FB 1) or 11877 (1D2BD, 15ADF, 1B930, 1C097 of D75A) and 1189A:
1C108's 34h dissolve of 12DB1, 1C07C, 1AE04, DC5A and the 117E6 rise.
The room is also entered from the map 15A1A opened. 10FC5 runs whole
from the room with a held fight, a fight 11BEC ends and none: the
LOOPNE of 10FD9 phases on 2B, then 10FA7 (1DBB2, 1189A 2Ah, 1D763).
The front page, DAC, DS and session after the call are compared with
the native page, palette and state after initial_game_view and
play_fight, and for 10FC5 the random states D824..D829. 12DB1 runs
whole from room 1 after 11860 with enter_location: as left, with another
sky (12E36's 10h dissolve), a step without the sun (13723), 47A7 set (135AD
clears it), a fight (12DD3 to 117E6) and a step into the desert (12E7D),
alone and with an actor whose 47AA 137B2's 198E6 clears before 12E7D.
12E52 runs whole after such an entry with IRQ 0 on the spins: in room 1
(117E6), with 4774, in the desert alone and with actor 4's face (12E8E
47C4 from [SI+0Eh], 1978E with its 197C8 1C0F4 and 197CB 1C4DD, whose
1C517 draws 11797's panel figure), with 47A7 set (135AD clears it), with
47A6 clear and nobody to react (135C8, 136EE) and at a sun step (4735
94h: 13723's 1C2F2 sun, 1E387 for 100h ticks of the 1EF84 countdown and
137AA 12DB1), alone and with actor 4; the random states are compared too.
The 47A7 return at 12E5B is not reached: 135AD clears 47A7 on 12DB1's
47A6 and its 136EE scan, which sets it, is not finish_location_entry's."""
from io import BytesIO
from pathlib import Path
from subprocess import check_output
import sys

from check_save import EXE
import check_r3map
from check_r3map import DS, Machine, STATE, INSTRUCTIONS, BACK, FRONT, take, put_state, compare

# Compared as the native leaves them: the SAL layout 12D74 caches at 144C
# (room_draw_sal loads it on each redraw) and 13BE9 room_polygon's
# scratch words 22D9..22E0 (locals in room.c).
check_r3map.MASK += ((0x144c, 1), (0x22d9, 8))

# For 12DB1 these session fields past 4725 are also set and
# compared: 4735, 4774, 479E, 47A4..47AB, 47C4 and 47C8.
ENTRY = ((0x4735, 1), (0x4774, 1), (0x479e, 2), (0x47a4, 8), (0x47c4, 2), (0x47c8, 2))


def check(probe):
    trace = BytesIO(check_output([Path(probe).resolve()], cwd=EXE.parents[1]))
    m = Machine()
    counts = {}
    while (op := take(trace, 1)[0]):
        label = f'op {op} case {counts.get(op, 0)}'
        before = take(trace, STATE)
        put_state(m, before)
        if op == 14:
            m.write(DS + 0xd824, take(trace, 6))
        if op == 13:
            entered = take(trace, STATE)
            m.call(0x15a1a)
            # 1878C's 17F27 counts the free stock into 46FE..4704; map.c's
            # configure_strategy_map_commands keeps the count local.
            at = 0x3cbc + 0x46fe - 0x46d6
            entered = entered[:at] + bytes(m.read(DS + 0x46fe, 7)) + entered[at + 7:]
            compare(m, '15A1A ' + label, entered, {FRONT: None, BACK: INSTRUCTIONS})
        if op in (15, 16):
            entry_state = take(trace, 0xa8)
            for start, size in ENTRY:
                m.write(DS + start, entry_state[start - 0x4726:start - 0x4726 + size])
        if op == 16:
            m.write(DS + 0xd824, take(trace, 6))
        after = take(trace, STATE)
        seeds = take(trace, 6) if op == 14 else None
        entry = {14: 0x10fc5, 15: 0x12db1, 16: 0x12e52}.get(op, 0x11860)
        m.clock = op == 16
        m.call(entry)
        m.clock = False
        compare(m, f'{entry:X} ' + label, after, {FRONT: None})
        if op in (15, 16):
            entry_state = take(trace, 0xa8)
            if op == 16:
                # 1978E keeps 47AA; portrait.c's open_face clears it with
                # portrait_close (198E6) before the face.
                m.write(DS + 0x47aa, entry_state[0x47aa - 0x4726:0x47ac - 0x4726])
            for start, size in ENTRY:
                at = start - 0x4726
                if bytes(m.read(DS + start, size)) != entry_state[at:at + size]:
                    raise ValueError(f'{entry:X} {label}: DS:{start:X}')
            if op == 16:
                seeds = take(trace, 6)
        if seeds and bytes(m.read(DS + 0xd824, 6)) != seeds:
            raise ValueError(f'{entry:X} {label}: random states')
        counts[op] = counts.get(op, 0) + 1
    print(f'  Matched {counts.get(11, 0)} 11860 room entries, {counts.get(12, 0)} map entries, '
          f'{counts.get(13, 0)} returns from the map, {counts.get(14, 0)} 10FC5 fights and '
          f'{counts.get(15, 0)} 12DB1 entries and {counts.get(16, 0)} 12E52 entry tails: '
          'front page, DAC, DS and session')


if __name__ == '__main__':
    check(sys.argv[1] if len(sys.argv) > 1 else 'build/Release/toggle_probe.exe')
