"""Compare 12B2A poll_location_messages and 12AD8 local_message with
tools/poll_probe.c on the check_r3map machine (the CD loader, DNVGA,
COMM and the palace resources and DUNE.DAT resident, no IRQ 0).

Each case enters the palace communications room (site 1, room 8) from a
new game through 11860, compared as check_commroom.py compares it, which
leaves 1F0E the room menu and FB positive. The native state with a gate
(46D9, 4774, 11C9, FB), the stage, the oldest record 1191..1194, the
count 1190, the speakers 12 and the age CE7A-DC5A is then written over
DS, the session, the pages and the DAC, and 12B2A runs whole: the gates,
2A below 14h, 1190, the 32h ticks after DC5A, 12AD8 (the speaker's bit
of 12 and, for 0Fh, 1193 against 114E) returning CF clear, 2B and the
age windows of 12B77..12B8D, where 12B8F returns. The front page, DAC,
DS:0000..3CBB, the session 46D6..487F, the random states D824..D829 and
the dialogue script AA76 are compared with the native after message_poll,
which returns 0 in each case. CE7A and DC5A are written for the age.

Then 12 cases each act. At stage 14h 12BA1 runs 11071 and 1B17A, and
12BC4 polls the queued event 1 again (11071 counted); the 12B90 signal
windows of an absent speaker run 1C108's transitions 28h and 26h. Both
compare as above. In the 12B63 local reports the speaker is in the room
and 12AD8 shows the line, then 13542 runs 12A51, E7, 47A7 and 193DF; the
native runs play_notification. Compared are DS:0000..1B5D and 193DF's
session words 47A2, 47A6, 47B6, 47BA, 47BE and 47C2..47C5, and the
script. The line itself is not: 19945 and 19EF1 leave the voice and
portrait timer state (477E, 47A0, 47AE..47B9, 47C6..47D3, D824), the
indicator flags 1B5E..1BF4 and the 1F7E rows (1F80, 21C2, 2224..2234,
22A6, 2518) where the native runs the line on the window's clock.

The last 12 cases are 12BD2's reports from elsewhere (an absent speaker,
age 450..2449), run only with --remote: from 12C47 IRQ 0 runs on the
passes of 1DDB0 and of the DNVGA mosaic, and 12B2A runs whole: 12C92's
1C108 transition 06h to 12C9A (1C2F2 23h, 1C412, 196D8 the face, 12CC7
every 6 ticks), 19EF1, 12A34, 1D397, 1B2B9, 1DDB0 for 0BB8 ticks, 1B2B3,
198E6, 1189A 6 and 1C412, compared in full as above against the native
play_notification with time_interrupt per wait. The phrase layout
477E..479D (1D027, 1895B, 1903D, 18D82, 19F6A), 47B4..47B9 (1CF8F,
189CC), the portrait sheet's tables 47CA..47D3 (191F8..1920A, 19921) and
22FC (1901C) are portrait.c and dialogue.c statics and are not compared.
The front page matches in all 12; the cases still differ in the DAC
80h..A7h (the face's colours, which 198E6 leaves and the native
replaces), 2882 (the voice clock), 197C in three cases, the balloon
rectangles 2224..2234 and 1BF4 in two, and CE7A (DOS 0D8h ticks later)
and D824 in three, so 12BD2 and 12C92 are not matched yet.
"""
from io import BytesIO
from pathlib import Path
from struct import pack, unpack
from subprocess import check_output
import sys

from check_save import EXE
from check_picker import STATE, SESSION, put_state, compare
from check_r3map import CS, DS, VGA, Machine, take
from check_commroom import restore
from unicorn import UC_HOOK_CODE


def set_clock(m, clock):
    """The native CE7A and DC5A. Machine.tick advances CE7A before each
    read, so the first read of 12B47 sees the native count."""
    ticks, since = unpack('<HH', clock)
    m.write(DS + 0xce7a, pack('<H', (ticks - 1) & 0xffff))
    m.write(DS + 0xdc5a, pack('<H', since))


IDLE = 0x476e
# The dialogue script, at its check_sim.py address.
SCRIPT, SCRIPT_SIZE = 0xaa76, 0x11f8
ACTING = 12


def idle(m, label, clock, state):
    """1C85B stores CE7A at 476E. The native clock stands still and the
    machine's advances on every read, so DOS may be ahead of the native
    by no more than the reads of the call."""
    at = 0x3cbc + IDLE - 0x46d6
    native = unpack('<H', state[at:at + 2])[0]
    dos = unpack('<H', bytes(m.read(DS + IDLE, 2)))[0]
    reads = (unpack('<H', bytes(m.read(DS + 0xce7a, 2)))[0] - unpack('<H', clock[:2])[0]) & 0xffff
    if dos != native and not (native != 0xffff and (dos - native) & 0xffff <= reads):
        raise ValueError(f'12B2A {label}: 476E DOS {dos:04X} C {native:04X}')


# Entries counted to show which paths the cases take: 11071 from 12BA1,
# 12B90's signal transition and 13542 after a local report.
HITS = {0x11071: '12BA1', 0x12b90: '12B90', 0x13542: '12B63', 0x12c47: '12BD2'}
# 12BD2's phrase and portrait words the native keeps in portrait.c and
# dialogue.c (see above).
REMOTE_SESSION = ((0x477e, 2), (0x4782, 28), (0x47b4, 6), (0x47ca, 10))
REMOTE = ((0x22fc, 2),)
# What the local report leaves outside its line: DS below the indicator
# flags 1B5E (the events 23 and E7, the queue 1190.., the speakers met and
# contacted 0E and 14, 19) and 193DF's session words 47A2, 47A6, 47B6,
# 47BA, 47BE and 47C2..47C5.
LOCAL = ((0, 0x1b5e),)
LOCAL_SESSION = ((0x47a2, 2), (0x47a6, 2), (0x47b6, 2), (0x47ba, 2), (0x47be, 2), (0x47c2, 4))


def local(m, label, state):
    for at, n in LOCAL + tuple((0x3cbc + a - 0x46d6, n) for a, n in LOCAL_SESSION):
        dos = bytes(m.read(DS + (at if at < 0x3cbc else at - 0x3cbc + 0x46d6), n))
        for i in range(n):
            if dos[i] != state[at + i]:
                where = at + i if at < 0x3cbc else at + i - 0x3cbc + 0x46d6
                raise ValueError(f'12B2A {label}: {where:04X} DOS {dos[i]:02X} C {state[at + i]:02X}')


def check(probe, remote_cases=False):
    trace = BytesIO(check_output([Path(probe).resolve()], cwd=EXE.parents[1]))
    m = Machine()
    count = 0
    hits = dict.fromkeys(HITS.values(), 0)
    remote = False

    def report(*_):
        if remote:
            m.clock = m.spins_only = True
    m.cpu.hook_add(UC_HOOK_CODE, report, begin=0x12c47, end=0x12c47)
    for at, name in HITS.items():
        m.cpu.hook_add(UC_HOOK_CODE, lambda *_, name=name: hits.__setitem__(name, hits[name] + 1),
                       begin=at, end=at)
    while (case := take(trace, 1)[0]):
        label = f'case {case}'
        start, entered, before = (take(trace, STATE) for _ in range(3))
        seeds, clock, script = take(trace, 6), take(trace, 4), take(trace, SCRIPT_SIZE)
        after, after_seeds, after_clock, after_script = (take(trace, n) for n in (STATE, 6, 4, SCRIPT_SIZE))
        put_state(m, start)
        m.call(0x11860)
        # check_toggle.py's comparison: 46D6..4725 of the session.
        at = 0x3cbc + 0x50
        tail = bytes(m.read(DS + 0x46d6 + 0x50, SESSION - 0x50))
        compare(m, '11860 ' + label, entered[:at] + tail + entered[at + len(tail):])
        restore(m, before)
        m.write(DS + 0xd824, seeds)
        set_clock(m, clock)
        m.write(DS + SCRIPT, script)
        remote = case > 120 + 3 * ACTING
        if remote and not remote_cases:
            continue
        if remote:
            # From 12C47 one IRQ 0 per pass of 1DDB0 (1DDDA) and of the
            # DNVGA mosaic's 24h-tick test (3082), as the probe's
            # time_interrupt per wait, and on the DNVGA spins.
            m.spins = (CS + 0xddda, VGA + 0x3082)
        try:
            m.call(0x12b2a, count=2000000000 if remote else 50000000)
        except RuntimeError as e:
            raise RuntimeError(f'{label}: {e}') from None
        finally:
            m.clock = m.spins_only = False
            m.spins = ()
        idle(m, label, clock, after)
        if case > 120 + 2 * ACTING and not remote:
            local(m, label, after)
        else:
            compare(m, '12B2A ' + label, after, fields=REMOTE if remote else (),
                    session_fields=((IDLE, 2),) + (REMOTE_SESSION if remote else ()))
        # The native portrait of the local line takes D824 as it is drawn,
        # which 196D8 and 19945 do not.
        if (case <= 120 + 2 * ACTING or remote) and bytes(m.read(DS + 0xd824, 6)) != after_seeds:
            raise ValueError(f'12B2A {label}: random states')
        if bytes(m.read(DS + SCRIPT, SCRIPT_SIZE)) != after_script:
            raise ValueError(f'12B2A {label}: dialogue script')
        count += 1
    if hits != {'12BA1': 7, '12B90': 13, '12B63': ACTING, '12BD2': ACTING if remote_cases else 0}:
        raise ValueError(f'12B2A paths taken: {hits}')
    print(f'  Matched {count} 12B2A polls in the communications room ({hits["12BA1"]} 12BA1 events, '
          f'{hits["12B90"]} 12B90 signals: front page, DAC, DS and session; {hits["12B63"]} 12B63 '
          'local reports: DS below 1B5E and 193DF\'s session words'
          + (f'; {hits["12BD2"]} 12BD2 reports in full)' if remote_cases else ')'))


if __name__ == '__main__':
    args = [a for a in sys.argv[1:] if a != '--remote']
    check(args[0] if args else 'build/Release/poll_probe.exe', '--remote' in sys.argv)
