"""Compare production, troop selection, training, daily work and group movement."""
from hashlib import sha256
from io import BytesIO
from pathlib import Path
from struct import pack
from subprocess import check_output
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
import unicorn.x86_const as reg
from check_save import DIGEST, EXE


def check(probe):
    exe = EXE.read_bytes()
    if sha256(exe).hexdigest() != DIGEST:
        raise ValueError("Expected DNCDPRG.EXE CD 3.7")
    data = BytesIO(check_output([Path(probe).resolve(), "--dos"], cwd=EXE.parents[1]))
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    cpu.mem_write(0x10000, exe[512:0xf6b0])
    cpu.mem_write(0x20000, exe[0xf6b0:0x1336c])
    cpu.mem_write(0x246de, bytes(1))
    bank = data.read(int.from_bytes(data.read(2), "little"))
    cpu.mem_write(0x30000, bank)
    cpu.mem_write(0x247ac, pack("<HH", 0, 0x3000))
    age = int.from_bytes(bank[228:230], "little")
    length = bank.index(255, age) - age
    for i in range(3072):
        address = 0x131f6 if i>=2048 else 0x171ef if i & 1 else 0x1329d
        cpu.mem_write(0x20000, data.read(0x1261))
        cpu.mem_write(0x2473c, data.read(2))
        for name, value in (("CS", 0x1000), ("DS", 0x2000), ("SS", 0x2000),
                            ("ES", 0x3000), ("SP", 0xfff0), ("SI", 0x8aa), ("DI", 0x138)):
            cpu.reg_write(getattr(reg, "UC_X86_REG_"+name), value)
        cpu.mem_write(0x2fff0, pack("<H", 0xf400))
        cpu.emu_start(address, 0x1f400, count=10000)
        if cpu.reg_read(reg.UC_X86_REG_IP) != 0xf400:
            raise RuntimeError(f"DOS {address:X} failed to return")
        if address == 0x1329d:
            # The calling instruction at 1321D stores AX for the report.
            cpu.mem_write(0x20048, pack("<H", cpu.reg_read(reg.UC_X86_REG_AX)))
        expected = cpu.mem_read(0x20000, 0x1261)
        actual = data.read(len(expected))
        if actual != expected:
            k = next((n for n, (a,b) in enumerate(zip(actual,expected)) if a != b), len(actual))
            raise ValueError(f"case {i} routine {address:X} offset {k:04X} "
                             f"DOS {expected[k:k+6].hex()} C {actual[k:k+6].hex()}")
        if address == 0x131f6 and expected[0x11f5:0x11f7] == pack("<H",115):
            phrase = cpu.mem_read(0x30000+age,length)
            native = data.read(length+1)
            if native != phrase+b"\0":
                raise ValueError(f"case {i} assignment age DOS {phrase!r} C {native!r}")
    # Ignore display-only marker updates on blocking or resuming an order.
    cpu.mem_write(0x18461, b"\xc3")
    fields = [(0, 0x1261), (0xd826, 2), (0x46e1, 2), (0x46eb, 2)]
    for i in range(2048):
        for offset, size in fields:
            cpu.mem_write(0x20000+offset, data.read(size))
        cpu.reg_write(reg.UC_X86_REG_SP, 0xfff0)
        cpu.reg_write(reg.UC_X86_REG_SI, 0x8aa)
        cpu.reg_write(reg.UC_X86_REG_DI, 0x138)
        cpu.mem_write(0x2fff0, pack("<H", 0xf400))
        cpu.emu_start(0x16fe5, 0x1f400, count=10000)
        if cpu.reg_read(reg.UC_X86_REG_IP) != 0xf400:
            raise RuntimeError(f"DOS mining case {i} failed to return")
        for offset, size in fields:
            expected = cpu.mem_read(0x20000+offset, size)
            actual = data.read(size)
            if actual != expected:
                k = next((n for n, (a,b) in enumerate(zip(actual,expected)) if a != b), len(actual))
                raise ValueError(f"mining case {i}, DS {offset+k:04X} "
                                 f"DOS {expected[k:k+6].hex()} C {actual[k:k+6].hex()}")
    # Run the whole daily handler, with the DOS territory circle writer
    # operating on a fresh copy of MAP.HSQ in each case.
    terrain = data.read(0xc5f9)
    cpu.mem_write(0x24948, data.read(99*8))
    cpu.mem_write(0x24880, data.read(99*2))
    cpu.mem_write(0x2dcfe, pack("<HH", 0x62fc, 0x4000))
    cpu.mem_write(0x246eb, bytes(1))
    fields = [(0, 0x1261), (0x46de, 1), (0x473b, 1), (0x4739, 1),
              (0x4737, 1), (0x1954, 1), (0x473c, 2)]
    for i in range(1536):
        if i == 1024:
            # Revealed scouts enter the marker redraw below 18461.
            cpu.mem_write(0x1846c, b"\xc3")
            fields.append((0xd826, 2))
        for offset, size in fields:
            cpu.mem_write(0x20000 + offset, data.read(size))
        cpu.mem_write(0x40000, terrain)
        worker = 0x8c5 if i % 5 == 0 else 0x8aa
        for name, value in (("CS", 0x1000), ("DS", 0x2000), ("SS", 0x2000),
                            ("ES", 0x2000), ("SP", 0xfff0), ("SI", worker), ("DI", 0x138)):
            cpu.reg_write(getattr(reg, "UC_X86_REG_" + name), value)
        cpu.mem_write(0x2fff0, pack("<H", 0xf400))
        address = 0x16e20 if i < 512 else 0x16c6f
        cpu.emu_start(address, 0x1f400, count=100000)
        if cpu.reg_read(reg.UC_X86_REG_IP) != 0xf400:
            raise RuntimeError(f"Daily case {i} failed to return")
        outputs = fields + [(0x20000, len(terrain))] if i < 512 else fields
        for offset, size in outputs:
            expected = cpu.mem_read(0x20000 + offset, size)
            actual = data.read(size)
            if actual != expected:
                k = next((n for n, (a, b) in enumerate(zip(actual, expected)) if a != b), len(actual))
                raise ValueError(f"Daily case {i}, offset {offset+k:04x}, "
                                 f"DOS {expected[k:k+6].hex()} C {actual[k:k+6].hex()}")
    print("Matched 512 daily troop and territory updates and 512 mixed roster updates")
    print("Matched 256 scouting and 256 windtrap updates, including blocked orders and RNG")
    for case in range(128):
        cpu.mem_write(0x20000,data.read(0x1261))
        cpu.mem_write(0x23cbe,bytes(2))
        cpu.reg_write(reg.UC_X86_REG_SP,0xfff0)
        cpu.reg_write(reg.UC_X86_REG_SI,0x8aa+9*27)
        cpu.reg_write(reg.UC_X86_REG_DI,0x138)
        cpu.mem_write(0x2fff0,pack("<H",0xf400))
        cpu.emu_start(0x185cc,0x1f400,count=10000)
        if cpu.reg_read(reg.UC_X86_REG_IP)!=0xf400:
            raise RuntimeError(f"Slot recovery {case} did not return")
        dos=cpu.mem_read(0x20000,0x1261)
        native=data.read(len(dos))
        if native!=dos:
            pos=next(i for i,v in enumerate(dos) if native[i]!=v)
            raise ValueError(f"Slot recovery {case} DS {pos:x} DOS {dos[pos]} C {native[pos]}")
    print("Matched 128 DOS troop slot recovery and retirement states")
    if data.read():
        raise ValueError("Unexpected trailing economy trace")
    print("Matched 1,024 production reports, 1,024 military training updates and 1,024 troop summaries")
    print("Matched 2,048 DOS mining updates including depletion, stock, remainder and random draws")


if __name__ == "__main__":
    check(sys.argv[1] if len(sys.argv)>1 else "build/Release/economy_test.exe")
