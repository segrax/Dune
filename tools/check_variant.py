"""Run CD voice selection, substitution and filename formatting in Unicorn."""
from hashlib import sha256
from io import BytesIO
from pathlib import Path
from struct import pack, unpack
from subprocess import check_output
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
from unicorn import x86_const as reg
from check_attack import CS, DS, EXE_HASH, resource


def check(native):
    exe = Path("data/DNCDPRG.EXE").read_bytes()
    if sha256(exe).hexdigest() != EXE_HASH:
        raise ValueError("Expected the supplied CD 3.7 executable")
    trace = BytesIO(check_output([Path(native).resolve(), "--dos"]))
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    read, write = cpu.mem_read, cpu.mem_write
    write(CS, exe[512:])
    write(DS, exe[0xf6b0:0x1336c])
    write(DS + 0xfffc, pack("<H", 0xf400))
    cpu.reg_write(reg.UC_X86_REG_CS, CS >> 4)
    cpu.reg_write(reg.UC_X86_REG_SS, DS >> 4)
    cpu.reg_write(reg.UC_X86_REG_DS, DS >> 4)

    def run(address):
        cpu.reg_write(reg.UC_X86_REG_SP, 0xfffc)
        cpu.emu_start(address, 0x1f400, count=30000)
        if cpu.reg_read(reg.UC_X86_REG_IP) != 0xf400:
            raise ValueError(f"DOS routine {address:x} failed to return")

    def selector(address, flags, field, value):
        write(DS + 0x47de, bytes([flags, 0, 0]))
        cpu.reg_write(reg.UC_X86_REG_AX, value)
        if address == 0x18a3b:
            write(DS + 0x477f, bytes([field]))
        else:
            cpu.reg_write(reg.UC_X86_REG_BP, field)
        run(address)
        remaining, _, selected = read(DS + 0x47de, 3)
        # A selected zero is different from a request for random fallback.
        expected = selected if flags & 16 and not remaining & 16 else 256
        actual, = unpack("<H", trace.read(2))
        if expected != actual:
            raise ValueError(f"{address:x} flags {flags:x} field {field:x} value {value} "
                             f"DOS {expected} native {actual}")

    commands = numbers = 0
    for flags in (0, 1, 16, 17, 0x57):
        for token in range(0x80, 0x90):
            for command in range(334):
                selector(0x18a3b, flags, token, command)
                commands += 1
        for field in range(256):
            for value in (0, 1, 2, 4, 5, 6, 8, 9, 10, 255, 256, 257, 65535):
                selector(0x18acc, flags, field, value)
                numbers += 1

    write(DS + 0xd824, pack("<H", 42))
    write(DS + 0x47ac, pack("<HH", 0, 0x4000))
    pages = fallback = characters = 0
    recordings = set()
    for language in range(1, 8):
        write(0x40000, resource(trace))
        banks = [None, resource(trace), resource(trace)]
        for bank in (1, 2):
            write((4 + bank) << 16, banks[bank])
        for number in range(9):
            write(DS, resource(trace))
            # 132C7, 1BDFA and their peers update these command fields
            # through 1E2DB before text is shown. 1BFA7 adds the day suffix.
            write(DS + 0xceeb, bytes([language - 1]))
            for command, value in zip((115, 194, 195, 226), unpack("<4H", trace.read(8))):
                if value != 65535:
                    cpu.reg_write(reg.UC_X86_REG_SI, command)
                    cpu.reg_write(reg.UC_X86_REG_AX, value)
                    run(0x1e2db)
                    if command == 194:
                        run(0x1bfa7)
            for _ in range(64):
                bank, phrase, section, flags, suffix, seed = unpack("<BHBBBH", trace.read(8))
                length, = unpack("<H", trace.read(2))
                text = trace.read(length)
                data = banks[bank]
                start, = unpack("<H", data[2*phrase-2:2*phrase])
                # Start 188F1 on the actual phrase bank, then process
                # preceding FE pages without changing the variant or RNG.
                table_size, = unpack("<H", data[:2])
                write(DS + 0x47b4, data[table_size-2:table_size])
                cpu.reg_write(reg.UC_X86_REG_ES, (4 + bank) << 12)
                cpu.reg_write(reg.UC_X86_REG_SI, start)
                run(0x188f1)
                before = read(DS + 0xd824, 2)
                for part in range(section + 1):
                    write(DS + 0x47de, bytes([flags if part == section else 0, 0, 0]))
                    cpu.reg_write(reg.UC_X86_REG_DI, 0xa6b0)
                    run(0x18944)
                after = read(DS + 0xd824, 2)
                # 18944 ends the expanded page with FE or FF.
                dos_text = bytes(read(DS + 0xa6b0, 1024))
                dos_text = dos_text[:min(dos_text.find(b"\xfe") % 1025, dos_text.find(b"\xff") % 1025)]
                # The C string keeps CR as a newline.
                dos_text = dos_text.replace(b"\r", b"\n")
                if dos_text != text:
                    raise ValueError(f"lang {language} bank {bank} phrase {phrase} section {section} "
                                     f"DOS {dos_text!r} native {text!r}")
                characters += len(text)
                fallback += before != after
                # Format the original suffix byte, including the section
                # nibble in AH. PL00A is actor 11's phrase 165.
                cpu.reg_write(reg.UC_X86_REG_AX, section << 12 | 10)
                cpu.reg_write(reg.UC_X86_REG_BX, 11)
                run(0x1a8bc)
                letter = read(DS + 0x37e3, 1)[0]
                variant = 0 if letter == 32 else letter - 65
                if (variant, int.from_bytes(after, "little")) != (suffix, seed):
                    raise ValueError(f"lang {language} case {number} bank {bank} phrase {phrase} "
                                     f"section {section} DOS {variant}/{after.hex()} "
                                     f"native {suffix}/{seed:04x}")
                if bank == 2 and phrase == 165:
                    if read(DS + 0x37dd, 5) != b"PL00A":
                        raise ValueError(f"unexpected archive name {read(DS + 0x37da, 14)!r}")
                    recordings.add(variant)
                pages += 1

    if trace.read(1) or recordings != set(range(9)) or not fallback:
        raise ValueError("incomplete variant trace")
    print(f"Matched {commands} command and {numbers} numeric selectors, "
          f"{pages} spoken pages of {characters} characters including {fallback} RNG draws and nine PL00A recordings")


if __name__ == "__main__":
    check(sys.argv[1])
