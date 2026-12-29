"""Compare the site popup, its panel effects and the map markers of
tools/mappopup_probe.c with the CD code.

The machine is check_r3map's: the loaded game with the DNVGA driver and
DUNE.DAT behind INT 21h; only the sound and music slots return. Each case
puts the native state before the strategy map, runs 15A1A and compares it
with enter_dune_map, then makes the native change to the op's start and
runs one routine with DI the site record:

  40  1600E draw_map_site_details (15EE4 placing rect 1668 from the
      height table 11D0, 17B0F effect 6 and the fill, 1629D, 162A6,
      1605C vegetation, 160AC) against map.c open_site_popup;
  41  15EE4 over the open popup, drawing on the front page as 1600E's
      1C08E leaves it, against place_site_popup: the same kind
      (46F7) refills it at 17B1B, another sets 46D8, closes it through
      15F91 without effect 8 and reopens it with effect 6;
  42  15F91 against close_site_popup: 1C07C restores 1668 from the back
      page, DBE0 is cleared, 1C6AD, then 17B2B runs effect 8 unless 46D8;
  43  16314 against draw_player_map_marker and
  44  162F2 against draw_selected_troop_target (troop 1954, moving or at
      its site), both over a cleared map;
  45  179DE over an open summary (46FA, rect 18DF on the front page)
      against dismiss_troop_summary: 15F9F as for 15F91. The native
      keeps the summary rect in map.c: 18DF takes the native's.
  46  1600E as op 40 for a visited class 0 site under story flag 20h:
      prospected (site flag 20h), so 1605C prints the count and 1617A
      draws the horizontal stack of sprite 75h (counts 1..185, and 0,
      which leaves at 1617E), or not, so 1609D draws text 6Dh. 1C13B selects
      ONMAP first, as 11C1F and 1C6AD do before 1600E in the game:
      15A1A leaves ICONES resident, which has no sprite 75h.

DS:0000..3CBB, the session 46D6..4725 and the DAC must equal the native's.
DOS draws the popup on the front page only, so the back page is compared
outside the instructions panel and rect 1668; the markers go on DBDA,
which must equal the native page while the other pages keep the start.
The outline frames of 1C0E8 (DNVGA 392D), the front page rows 0..151 at
each of its waits, must equal those map_popup_frame shows per step."""
from io import BytesIO
from pathlib import Path
from struct import pack, unpack
from subprocess import check_output
import sys

from unicorn import UC_HOOK_CODE, UC_HOOK_MEM_READ

from check_r3map import Machine, STATE, SESSION, FRONT, BACK, SAVED, DS, INSTRUCTIONS, \
    take, put_state, compare, change
from check_save import EXE

PAGE = 0x3cbc + SESSION
FRAME = 320 * 152
NAMES = {40: '1600E', 41: '15EE4', 42: '15F91', 43: '16314', 44: '162F2', 45: '179DE', 46: '1600E 1617A'}
CALLS = {40: 0x1600e, 41: 0x15ee4, 42: 0x15f91, 43: 0x16314, 44: 0x162f2, 45: 0x179de, 46: 0x1600e}


def distinct(frames, start):
    """The frames as shown: a step without an outline (below three
    rows) shows the same frame as the step before, and the page before
    the first step (an IRQ before 1C0E8's first outline) is not one."""
    frames = [f for i, f in enumerate(frames) if not i or f != frames[i - 1]]
    return frames[1:] if frames and frames[0] == start else frames


def frames(trace):
    out = []
    while take(trace, 1)[0]:
        out.append(take(trace, FRAME))
    return out


def check(probe):
    trace = BytesIO(check_output([Path(probe).resolve()], cwd=EXE.parents[1]))
    m = Machine()
    shown = []
    # The effect's frames: the front page at each wait inside 1C0E8.
    m.cpu.hook_add(UC_HOOK_MEM_READ, lambda *_: m.window and shown.append(bytes(m.read(FRONT, FRAME))),
                   begin=DS + 0xce7a, end=DS + 0xce7b)
    counts, steps, drawn = {}, 0, 0
    reached = {0x1605c: 0, 0x1609d: 0, 0x1617a: 0, 0x16180: 0, 0x15f01: 0, 0x15efe: 0, 0x17b35: 0}
    for at in reached:
        m.cpu.hook_add(UC_HOOK_CODE, lambda uc, at, size, data: reached.__setitem__(at, reached[at] + 1),
                       begin=at, end=at)
    while (op := take(trace, 1)[0]):
        before, entered, ready = (take(trace, STATE) for _ in range(3))
        record = unpack('<H', take(trace, 2))[0]
        after = take(trace, STATE)
        native = frames(trace) if op <= 42 or op >= 45 else None
        # The page the effect outlines over, which DOS may show once
        # before its first step.
        base = take(trace, FRAME) if native is not None else None
        summary = take(trace, 8) if op == 45 else None
        label = f'{NAMES[op]} case {counts.get(op, 0)}'
        if op == 45:
            # The native keeps the summary rect in map.c, not at 18DF.
            after = after[:0x18df] + summary + after[0x18e7:]
        put_state(m, before)
        m.call(0x15a1a)
        compare(m, '15A1A ' + label, entered, {FRONT: None, BACK: INSTRUCTIONS})
        change(m, entered, ready)
        if op <= 42 or op == 46:
            # The native's one page is the shown front page.
            m.write(FRONT, ready[PAGE:PAGE + 64000])
        if op in (41, 42):
            # The open popup of 1600E: on the front page, in DBE0.
            m.write(DS + 0xdbe0, pack('<H', 0x1668))
            # 15F65: the effect corner D816, ten pixels above and left of
            # the site's marker (15ED0, the list at A5BA).
            at = 0xa5c0
            while m.word(at) not in (record, 0):
                at += 6
            m.write(DS + 0xd816, pack('<2H', m.word(at + 2) - 10, m.word(at + 4) - 10))
            if op == 41:
                # 1600E's 1C08E: 15EE4 draws on the front page.
                m.write(DS + 0xdbda, bytes(m.read(DS + 0xdbd8, 2)))
        elif op == 45:
            # The open summary 178BC: on the front page, its rect 18DF.
            m.write(FRONT, ready[PAGE:PAGE + 64000])
            m.write(DS + 0x18df, summary)
        elif op in (43, 44):
            for at in (BACK, FRONT, SAVED):
                m.write(at, ready[PAGE:PAGE + 64000])
        if op == 46:
            # 11C1F and 1C6AD select ONMAP (1C13B) before 1600E; 15A1A
            # leaves ICONES resident, which has no sprite 75h.
            m.call(0x1c13b)
        shown.clear()
        m.clock = True
        m.call(CALLS[op], di=record)
        m.clock = False
        if op <= 42 or op >= 45:
            rect = unpack('<4H', m.read(DS + (0x18df if op == 45 else 0x1668), 8))
            compare(m, label, after, {FRONT: None, BACK: [INSTRUCTIONS, rect]})
            dos = distinct(shown, base)
            native = distinct(native, base)
            if dos != native:
                i = next((i for i, (a, b) in enumerate(zip(dos, native)) if a != b), min(len(dos), len(native)))
                d = [j for j in range(FRAME) if i < min(len(dos), len(native)) and dos[i][j] != native[i][j]]
                raise ValueError(f'{label}: effect frame {i} of DOS {len(dos)} C {len(native)}'
                                 + (f', {len(d)} pixels from row {d[0] // 320} column {d[0] % 320}'
                                    f' to row {d[-1] // 320}: DOS {bytes(dos[i][j] for j in d[:8]).hex()}'
                                    f' C {bytes(native[i][j] for j in d[:8]).hex()}' if d else ''))
            steps += len(dos)
        else:
            target = m.word(0xdbda) << 4
            drawn += after[PAGE:PAGE + 64000] != ready[PAGE:PAGE + 64000]
            compare(m, label, after, {target: None})
            for at in {BACK, FRONT, SAVED} - {target}:
                if bytes(m.read(at, 64000)) != ready[PAGE:PAGE + 64000]:
                    raise ValueError(f'{label}: page {at:X} drawn')
        counts[op] = counts.get(op, 0) + 1
    print('  Matched the map popup and markers: ' +
          ', '.join(f'{counts.get(op, 0)} {NAMES[op]}' for op in NAMES) + f' ({steps} effect frames, {drawn} markers drawn; reached ' +
          ', '.join(f'{at:X} {n}' for at, n in reached.items()) + ')')


if __name__ == '__main__':
    check(sys.argv[1] if len(sys.argv) > 1 else 'build/Release/mappopup_probe.exe')
