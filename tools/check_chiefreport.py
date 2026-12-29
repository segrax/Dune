"""Compare the troop report of tools/chiefreport_probe.c with the CD code.

The machine is check_r3map's: the loaded game with the DNVGA driver, the
fonts, the banks and DUNE.DAT behind INT 21h; only the sound and music
slots return; DBC8 bit 0 stands for the native's speech device, so
1A6CC opens the voice (1A757). Each case puts the native state
before the strategy map and runs 15A1A and 15BEB (186CC's), then 18685
unstubbed with 1954 the troop: 46D8, 169A3, 17B58, 15F79, 179DE, 158FA,
1955, 1697C (the focus ring from a random frame, 1E3DF), 1780A and 17C02
present_troop_report, against the native begin_report. Every third case
first runs 18685 on the previous troop, compared the same way, so the
second 18685 removes that ring and ends that contact with 46D8 set.
17C02 runs with SI the troop: 17BA3 (179EE with the face,
19F40), 131F6, 12E98, 17C63, the 19719 loop, 19EFD and 17C3B..17C60.
DS:0000..3CBB, the session 46D6..4725, the front page and the DAC must
equal the native chief_panel. The rects 179EE derives from 18E9 (18F3
the face, 2244 the text corner) are not in the native DS image: they
must equal those of the native report_top. The voice name 37DA..37E3
(1A8BC), the tail 3830..3833 of the file name at 37F0 and the cue clock
2882..2885 are the voice's, and 2224, 222C and 2234 (191D4) hold
portrait.c's balloon_margin, derived from 22A6, which is compared. Then
17BE0 refresh_troop_report runs on the same troop against the native
refresh_chief_report: 17BA3 keeps the panel and 28E7, which 1A0E9 has
put back to speech only, takes 188DA to 18888. The native refresh comes
at the moment of the report, so the timer CE7A, which advances on every
read, is set back to the voice's start DC2C, and the first buffer 3817
plays (3) as the driver's would: 1A9E7 keeps a voice without cues.
The native random states D824..D829 go in before each call and must
come out equal: when no field has chosen the voice variant, 189DA
draws it through 1E3B7, so a refresh can ask for PO04AOB and PO04AIB,
which DUNE.DAT lacks; such refreshes (1A757 not reached) are counted
but compared like the others. Last the native opens the dispatch inset
over the troop's site (play_dispatch) and 18064 runs on the DOS state:
1D95E, 168EB, 180DF show_march_prompt with phrase 54h (18082 with 55h
and 180AC for the prospectors 8E0), whose 18FD1, 188AF, 19EFD and 1541F
(with 1C4F0 and 11797) draw on the front page, then the menu 212E or
2136 (1D323, 1D32F). Then the native closes it with
close_overview_refresh_troop_report and 182B7 runs 158FA, 1C551 on 18E9,
168EB and 17BE0. After each, DS, the session, the front page and the DAC
must equal the native's, except the face inside 18F3: the native kept
panel copies the new voice's inset at once (map_chief_step), which DOS
leaves to the cues of the timed 1A7C2. Last 17B58 end_troop_contact
runs over the open report against the native end_troop_contact, with 46D8
set in some cases (17B30 skips the close) and 46EF cleared in others
(17B70 returns): DS, the session, the front page and the DAC must equal
the native's, and the outlines of 17B2B's effect 4 (1C0E8, the front
page rows 0..151 at each of its waits) must equal map_report_frame's. A second
pass runs 17CF1 over the native report (see inventory)."""
from io import BytesIO
from pathlib import Path
from struct import pack, unpack
from subprocess import check_output
import sys

from unicorn import UC_HOOK_CODE, UC_HOOK_MEM_READ

from check_r3map import Machine, STATE, SESSION, FRONT, DS, VGA, take, put_state, compare, change
from check_save import EXE
from check_mappopup import distinct

PAGE = 0x3cbc + SESSION
FRAME = 320 * 152
REST, TAIL = 0x46d6 + SESSION, 0x188 - SESSION   # the session 4726..485D
VOICE = ((0x37da, 10), (0x3830, 4), (0x2882, 4))
MARGIN = (0x2224, 0x222c, 0x2234)


def check(probe):
    trace = BytesIO(check_output([Path(probe).resolve()], cwd=EXE.parents[1]))
    m = Machine()
    cases = sectioned = overviews = reopened = 0
    contacts = [0, 0]
    shown = []
    # The effect's frames: the front page at each wait inside 1C0E8.
    m.cpu.hook_add(UC_HOOK_MEM_READ, lambda *_: m.window and shown.append(bytes(m.read(FRONT, FRAME))),
                   begin=DS + 0xce7a, end=DS + 0xce7b)
    while take(trace, 1)[0]:
        before, b = take(trace, STATE), take(trace, TAIL)
        entered, e = take(trace, STATE), take(trace, TAIL)
        prior = take(trace, 1)[0] and (unpack('<H', take(trace, 2))[0], take(trace, 6), bytearray(take(trace, STATE)))
        if prior:
            take(trace, TAIL)
        first = take(trace, 6)
        take(trace, STATE + TAIL)            # after 18685..186B2
        troop = unpack('<H', take(trace, 2))[0]
        take(trace, 6)
        after = bytearray(take(trace, STATE))
        take(trace, TAIL)
        seeded = take(trace, 6)
        top = take(trace, 1)[0]
        label = f'18685 case {cases} troop {troop:X}'
        put_state(m, before)
        m.call(0x15a1a)
        compare(m, '15A1A ' + label, entered, {FRONT: None})
        m.write(FRONT, entered[PAGE:PAGE + 64000])
        m.call(0x15beb)                      # 186CC's, as the native's dismiss_map_instructions
        if prior:                            # first the previous troop's report
            previous, seeds, opened = prior
            m.write(DS + 0xdbc8, b'\1')
            m.write(DS + 0xd824, seeds)
            m.write(DS + 0x1954, bytes(m.read(DS + previous, 1)))
            m.call(0x18685)
            for at, n in VOICE + tuple((at, 2) for at in MARGIN) + ((0x18e9, 18), (0x2244, 4)):
                opened[at:at + n] = m.read(DS + at, n)
            compare(m, f'{label} after troop {previous:X}', bytes(opened), {FRONT: ()})
            reopened += 1
        m.write(DS + 0xdbc8, b'\1')          # the native's speech device, 1AE2F
        m.write(DS + 0xd824, first)
        m.write(DS + 0x1954, bytes(m.read(DS + troop, 1)))   # the caller's 1954
        m.call(0x18685)
        rects = unpack('<4H', m.read(DS + 0x18e9, 8)), unpack('<4H', m.read(DS + 0x18f3, 8)), \
            unpack('<2H', m.read(DS + 0x2244, 4))
        native = (5, top, 232, top + 67), (9, top + 3, 70, top + 64), (78, top + 3)
        if rects != native:
            raise ValueError(f'{label}: 18E9, 18F3, 2244 DOS {rects} C {native}')
        for at, n in VOICE + tuple((at, 2) for at in MARGIN) + ((0x18e9, 18), (0x2244, 4)):
            after[at:at + n] = m.read(DS + at, n)
        compare(m, label, bytes(after), {FRONT: ()})
        if bytes(m.read(DS + 0xd824, 6)) != seeded:
            raise ValueError(f'{label}: random states D824..D829')
        # 17BE0 on the same troop: 17BA3 keeps the panel and 17C02 shows
        # the next report.
        again = bytearray(take(trace, STATE))
        a = take(trace, TAIL)
        seeded = take(trace, 6)
        m.write(DS + 0xce7a, bytes(m.read(DS + 0xdc2c, 2)))
        m.write(DS + 0x3817, b'\3')
        reached = []
        hook = m.cpu.hook_add(UC_HOOK_CODE, lambda uc, at, size, data: reached.append(at), begin=0x1a757, end=0x1a757)
        m.call(0x17be0, si=troop)
        m.cpu.hook_del(hook)
        cases += 1
        if not reached:
            sectioned += 1
        for at, n in VOICE + tuple((at, 2) for at in MARGIN) + ((0x18e9, 18), (0x2244, 4)):
            again[at:at + n] = m.read(DS + at, n)
        compare(m, '17BE0' + label[5:], bytes(again), {FRONT: ()})
        if bytes(m.read(DS + 0xd824, 6)) != seeded:
            raise ValueError(f'17BE0{label[5:]}: random states D824..D829')
        # 182B7 after the native dispatch inset (18064, play_dispatch).
        last, tail = bytes(again), a
        if take(trace, 1)[0]:
            last, tail = overview(m, trace, label, top, last, tail)
            overviews += 1
        closes, steps = end_contact(m, trace, label, last, tail, shown)
        contacts[0] += closes
        contacts[1] += steps
    stocked, carried = inventory(m, trace)
    print(f'  Matched 18685 select_report_troop with 17C02 present_troop_report in {cases} cases ({reopened} over a previous report), 17BE0 refresh_troop_report in {cases} ({sectioned} without a recording), 18064 show_march_prompt in {overviews}, 182B7 close_overview_refresh_troop_report in {overviews}, '
          f'17B58 end_troop_contact in {cases} ({contacts[0]} effect-4 closes, {contacts[1]} frames), 17CF1 open_equipment_panels in {stocked} ({carried} without gear)')


def overview(m, trace, label, top, again, a):
    """182B7 after the native dispatch inset; the native state after it."""
    if True:
        dispatched, d = take(trace, STATE), take(trace, TAIL)
        seeds = take(trace, 6)
        closed = bytearray(take(trace, STATE))
        closed_tail = take(trace, TAIL)
        seeded = take(trace, 6)
        m.write(DS + 0xce7a, bytes(m.read(DS + 0xdc2c, 2)))
        m.write(DS + 0x3817, b'\3')
        m.call(0x18064)
        dispatched = bytearray(dispatched)
        for at, n in VOICE + tuple((at, 2) for at in MARGIN) + ((0x18e9, 18), (0x2244, 4)):
            dispatched[at:at + n] = m.read(DS + at, n)
        compare(m, '18064' + label[5:], bytes(dispatched), {FRONT: (10, top + 4, 69, top + 63)})
        if bytes(m.read(DS + 0xd824, 6)) != seeds:
            raise ValueError(f'18064{label[5:]}: random states D824..D829')
        m.write(DS + 0xce7a, bytes(m.read(DS + 0xdc2c, 2)))
        m.write(DS + 0x3817, b'\3')
        m.call(0x182b7)
        for at, n in VOICE + tuple((at, 2) for at in MARGIN) + ((0x18e9, 18), (0x2244, 4)):
            closed[at:at + n] = m.read(DS + at, n)
        compare(m, '182B7' + label[5:], bytes(closed), {FRONT: (10, top + 4, 69, top + 63)})
        if bytes(m.read(DS + 0xd824, 6)) != seeded:
            raise ValueError(f'182B7{label[5:]}: random states D824..D829')
    return bytes(closed), closed_tail


def inventory(m, trace):
    """17CF1 over the native report after chief_panel: 17DD9, 168EB,
    17EFB, 17F27 and 17D0C with 17B1B, 17E1E and 17E3D on the front page.
    Rects 1936 and 1940 (constant in the native DS image) and the columns
    4C60 and 4C7C must equal the native layout."""
    cases = carried = 0
    while take(trace, 1)[0]:
        before, _ = take(trace, STATE), take(trace, TAIL)
        entered, e = take(trace, STATE), take(trace, TAIL)
        top = take(trace, 1)[0]
        ready, r = take(trace, STATE), take(trace, TAIL)
        after = bytearray(take(trace, STATE))
        take(trace, TAIL)
        panels, columns = take(trace, 16), take(trace, 56)
        put_state(m, before)
        m.call(0x15a1a)
        change(m, entered, ready)
        for i in range(TAIL):
            if e[i] != r[i]:
                m.write(DS + REST + i, r[i:i + 1])
        m.write(FRONT, ready[PAGE:PAGE + 64000])
        m.write(VGA + 0x5bf, ready[-768:])    # the report's face palette
        m.write(DS + 0x18e9, pack('<4H', 5, top, 232, top + 67))
        m.call(0x17cf1)
        cases += 1
        carried += not any(after[0x3cbc + 0x2f:0x3cbc + 0x36])
        label = f'17CF1 case {cases - 1}'
        dos = bytes(m.read(DS + 0x1936, 8) + m.read(DS + 0x1940, 8)), bytes(m.read(DS + 0x4c60, 56))
        if dos != (panels, columns):
            raise ValueError(f'{label}: 1936, 1940, 4C60, 4C7C DOS {dos[0].hex()} {dos[1].hex()} C {panels.hex()} {columns.hex()}')
        for at, n in ((0x18e9, 8), (0x1936, 8), (0x1940, 8)):
            after[at:at + n] = m.read(DS + at, n)
        compare(m, label, bytes(after), {FRONT: ()})
    return cases, carried


def end_contact(m, trace, label, last, tail, shown):
    """17B58 over the open report against end_troop_contact, and the
    outlines of its 17B2B effect 4 (1C0E8) against map_report_frame:
    the front page rows 0..151 at each wait inside 1C0E8, as shown."""
    ready, r = take(trace, STATE), take(trace, TAIL)
    after = bytearray(take(trace, STATE))
    take(trace, TAIL)
    native = []
    while take(trace, 1)[0]:
        native.append(take(trace, FRAME))
    change(m, last, ready)
    for i in range(TAIL):
        if tail[i] != r[i]:
            m.write(DS + REST + i, r[i:i + 1])
    m.write(FRONT, ready[PAGE:PAGE + 64000])
    # The restored map under the report, which DOS shows once before
    # 1C0E8's first outline.
    base = bytes(after[PAGE:PAGE + FRAME])
    shown.clear()
    m.call(0x17b58)
    for at, n in VOICE + tuple((at, 2) for at in MARGIN) + ((0x18e9, 18), (0x2244, 4)):
        after[at:at + n] = m.read(DS + at, n)
    compare(m, '17B58' + label[5:], bytes(after), {FRONT: ()})
    dos, native = distinct(shown, base), distinct(native, base)
    if dos != native:
        i = next((i for i, (x, y) in enumerate(zip(dos, native)) if x != y), min(len(dos), len(native)))
        d = [j for j in range(FRAME) if i < min(len(dos), len(native)) and dos[i][j] != native[i][j]]
        raise ValueError(f'17B58{label[5:]}: effect frame {i} of DOS {len(dos)} C {len(native)}'
                         + (f', {len(d)} pixels from row {d[0] // 320} column {d[0] % 320}'
                            f' to row {d[-1] // 320}' if d else ''))
    return (1 if dos else 0), len(dos)


if __name__ == '__main__':
    check(sys.argv[1] if len(sys.argv) > 1 else 'build/Release/chiefreport_probe.exe')
