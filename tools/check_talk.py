"""Compare the conversation and voice records of tools/talk_probe.c with CD 3.7.

1CFB9 builds the voice bases at D7F4 from DIALOGUE relocated to AA76
(stopped at 1CFE4, before the phrase banks load). 1D00F picks bank 93h or
9Ah from 477C against AAD6, with 1F0B9 and 10098 stubbed. 1A8BC formats the
name at 37DA through 1A8B1; the unused suffix is a space in DOS. The state
records run 198F5, 19901, 1C85B, 1A7A5, 19B8B and 198E6 on the native DS,
Session and DC26 line voice, with the cursor, command drawing and stream
close stubbed, and compare the same areas afterwards. The mailbox records
run 1290B with CX the row up to 12956 (before the console presentation
of 1295F) and compare DS, Session and the sender in AL with
message_select. Kind 6 calls 11071 (through 12090, 120D2, 1E3B7,
126DA and 129EE) with the D824 seed and compares DS, Session and the
seed with emperor_begin, and 19B09 (with 18A23) on a numbered sheet
table at DBB0 against the sprite parts of install_portrait_digits."""
from hashlib import sha256
from io import BytesIO
from pathlib import Path
from struct import pack, unpack
from subprocess import check_output
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
from unicorn import x86_const as reg
from check_attack import CS, DS
from check_save import EXE, DIGEST

SESSION, VOICE, TABLE = 0x188, 12, 0xaa76
OPS = (0x198f5, 0x19901, 0x1c85b, 0x1a7a5, 0x19b8b, 0x198e6)
# Cursor, register save, command row, stream close and voice release.
STUBS = (0xdbb2, 0xdbec, 0xd48a, 0xe270, 0xe283, 0xa9a1, 0xaded, 0xf0b9, 0x0098)


def check(native):
    exe = EXE.read_bytes()
    if sha256(exe).hexdigest() != DIGEST:
        raise ValueError("Expected supplied DNCDPRG.EXE CD 3.7")
    trace = BytesIO(check_output([native.resolve()], cwd=EXE.parents[1]))
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    write, read = cpu.mem_write, cpu.mem_read
    write(CS, exe[0x200:])
    for a in STUBS:
        write(CS + a, b"\xc3")
    write(DS, exe[0xf6b0:0x1336c])
    for r, value in ((reg.UC_X86_REG_CS, CS//16), (reg.UC_X86_REG_DS, DS//16),
                     (reg.UC_X86_REG_SS, DS//16), (reg.UC_X86_REG_ES, DS//16)):
        cpu.reg_write(r, value)

    def take(n):
        data = trace.read(n)
        if len(data) != n:
            raise ValueError("incomplete native trace")
        return data

    def word():
        return unpack("<H", take(2))[0]

    def put(offset, fmt, *values):
        write(DS + offset, pack("<" + fmt, *values))

    def call(entry, until=0xf400, **regs):
        for name, value in regs.items():
            cpu.reg_write(getattr(reg, "UC_X86_REG_" + name.upper()), value & 0xffff)
        for r in (reg.UC_X86_REG_DS, reg.UC_X86_REG_ES):
            cpu.reg_write(r, DS//16)
        put(0xfffc, "H", 0xf400)
        cpu.reg_write(reg.UC_X86_REG_SP, 0xfffc)
        cpu.emu_start(CS + entry, CS + until, count=1000000)
        if cpu.reg_read(reg.UC_X86_REG_IP) != until:
            raise ValueError(f"{entry:x} stopped at {cpu.reg_read(reg.UC_X86_REG_IP):04x}")

    def state():
        ds, session, voice = take(0x3cbc), take(SESSION), take(VOICE)
        return ds, session, voice, take(7)

    def load(ds, session, voice, words):
        write(DS, exe[0xf6b0:0x1336c])
        write(DS, ds)
        write(DS + 0x46d6, session)
        write(DS + 0xdc26, voice)
        remaining, flags, running, ticks = unpack("<HBHH", words)
        put(0x47ce, "H", remaining)
        put(0x47d1, "B", flags)
        put(0x47c6, "H", running)
        put(0xce7a, "H", ticks)
        put(0xdc6a, "H", 0)  # no timed callbacks

    def compare(entry, after):
        dos = (bytes(read(DS, 0x3cbc)), bytes(read(DS + 0x46d6, SESSION)),
               bytes(read(DS + 0xdc26, VOICE)))
        for what, a, b, base in zip(("DS", "Session", "DC26"), dos, after, (0, 0x46d6, 0xdc26)):
            if what == "Session":
                # 47C6, 47CE and 47D1 are compared from the native statics.
                a = bytearray(a)
                b = bytearray(b)
                for at, n in ((0x47c6, 2), (0x47ce, 2), (0x47d1, 1)):
                    a[at-0x46d6:at-0x46d6+n] = b[at-0x46d6:at-0x46d6+n] = bytes(n)
            if a != b:
                at = next(i for i in range(len(a)) if a[i] != b[i])
                raise ValueError(f"{entry:X} {what}:{base+at:04x} DOS {a[at]:02x} C {b[at]:02x}")

    counts = dict.fromkeys(("voice bases", "phrase bank", "file name", "state", "mailbox", "emperor", "digits", "phrase zero"), 0)
    tag = take(1)
    while tag != b"\0":
        kind = tag[0]
        if kind == 1:
            size = word()
            data = bytearray(take(size))
            if TABLE + size > 0xfff0:
                raise ValueError("DIALOGUE does not fit at AA76")
            for i in range(136):
                data[2*i:2*i+2] = pack("<H", unpack("<H", data[2*i:2*i+2])[0] + TABLE)
            write(DS + TABLE, bytes(data))
            write(DS + 0xd7f4, bytes(34))
            call(0x1cfb9, until=0xcfe4)
            dos = unpack("<15H", read(DS + 0xd7f4, 30))
            native_bases = tuple(word() for _ in range(15))
            if dos != native_bases:
                raise ValueError(f"1CFB9 DOS {dos} C {native_bases}")
            counts["voice bases"] += 1
        elif kind == 2:
            off = word()
            bank = take(1)[0]
            put(0x477c, "H", TABLE + off)
            put(0x477e, "B", 0)
            put(0xceeb, "B", 0)
            call(0x1d00f)
            dos = {0x93: 1, 0x9a: 2}.get(read(DS + 0x477e, 1)[0])
            if dos != bank:
                raise ValueError(f"1D00F offset {off:x}: DOS {dos} C {bank}")
            counts["phrase bank"] += 1
        elif kind == 3:
            bank, = take(1)
            ident = word()
            mode, contact, room, view, n = take(5)
            path = take(n)
            put(0x47e0, "B", mode)
            # 1A8E3: outdoors unless EA <= 0, mode 80h and room other than 1.
            put(0xea, "B", contact)
            put(0x04, "B", room)
            put(0x06, "B", view)
            call(0x1a8bc, ax=ident, bx=bank)
            dos = bytes(read(DS + 0x37da, 16))
            dos = dos[:dos.index(0)]
            if dos != path:
                raise ValueError(f"1A8BC bank {bank} id {ident:x} mode {mode}: DOS {dos} C {path}")
            counts["file name"] += 1
        elif kind == 4:
            op = take(1)[0]
            ds, session, voice, words = state()
            load(ds, session, voice, words)
            call(OPS[op])
            after = state()
            compare(OPS[op], after)
            remaining, flags, running, _ = unpack("<HBHH", after[3])
            dos = unpack("<H", read(DS + 0x47ce, 2))[0], read(DS + 0x47d1, 1)[0] & 0x80, \
                unpack("<H", read(DS + 0x47c6, 2))[0]
            if op in (4, 5) and dos != (remaining, flags & 0x80, running):
                raise ValueError(f"{OPS[op]:X} animation DOS {dos} C {(remaining, flags & 0x80, running)}")
            counts["state"] += 1
        elif kind == 5:
            row = take(1)[0]
            load(*state())
            call(0x1290b, until=0x2956, cx=row)
            after = state()
            compare(0x1290b, after)
            actor = take(1)[0]
            if cpu.reg_read(reg.UC_X86_REG_AX) & 0xff != actor:
                raise ValueError(f"1290B row {row}: DOS sender {cpu.reg_read(reg.UC_X86_REG_AX) & 0xff} C {actor}")
            counts["mailbox"] += 1
        elif kind == 6:
            op = take(1)[0]
            load(*state())
            put(0xd824, "H", word())
            if op == 0:
                call(0x11071)
                after = state()
                compare(0x11071, after)
                seed = word()
                if unpack("<H", read(DS + 0xd824, 2))[0] != seed:
                    raise ValueError("11071 D824 seed differs")
                counts["emperor"] += 1
            elif op == 2:
                call(0x188af, ax=0)
                if take(1)[0] != 1:
                    raise ValueError("present_phrase(0) did not return 1")
                compare(0x188ae, state())
                counts["phrase zero"] += 1
            else:
                detail = word()
                parts = take(5)
                put(0x47e4, "H", 0x1986 + 10*detail)
                write(0x30000, b"".join(pack("<H", 0x1000 + i) for i in range(16)))
                put(0xdbb0, "2H", 0, 0x3000)
                call(0x19b09)
                dos = bytes(w - 0x1000 for w in unpack("<5H", read(0x30000, 10)))
                if dos != parts:
                    raise ValueError(f"19B09 detail {detail}: DOS {dos.hex()} C {parts.hex()}")
                counts["digits"] += 1
        else:
            raise ValueError(f"unknown record {kind}")
        tag = take(1)
    if trace.read(1):
        raise ValueError("Unexpected native output")
    print("Matched the conversation records: " + ", ".join(f"{n} {k}" for k, n in counts.items()))


if __name__ == "__main__":
    check(Path(sys.argv[1]) if len(sys.argv) > 1 else Path("build/Release/talk_probe.exe"))
