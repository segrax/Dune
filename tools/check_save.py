"""Round-trip local Dune CD 3.7 saves with the original 16-bit routines."""

import argparse
from hashlib import sha256
from pathlib import Path
from struct import unpack_from

from unicorn import Uc, UcError, UC_ARCH_X86, UC_MODE_16
from unicorn import x86_const as reg


EXE = Path(__file__).resolve().parents[1] / "data" / "DNCDPRG.EXE"
DIGEST = "5f30aeb84d67cf2e053a83c09c2890f010f2e25ee877ebec58ea15c5b30cfff9"


def verify(exe, save):
    if not 6 <= len(save) <= 0x577C or unpack_from("<H", save, 4)[0] != len(save) - 2:
        raise ValueError("invalid file size or compressed length")

    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x60000)
    cpu.mem_write(0x10000, exe[0x200:0xF6B0])
    cpu.mem_write(0x20000, exe[0xF6B0:0x1336C])
    # Only the two terrain bits restored by the loader are read by the packer.
    # A zero-filled map at segment 3000h suffices for this comparison.
    cpu.mem_write(0x2DD00, b"\x00\x30")
    cpu.mem_write(0x50000, save)
    cpu.reg_write(reg.UC_X86_REG_CS, 0x1000)
    cpu.reg_write(reg.UC_X86_REG_DS, 0x2000)
    cpu.reg_write(reg.UC_X86_REG_SS, 0x2000)
    cpu.reg_write(reg.UC_X86_REG_SP, 0xFFE0)
    cpu.reg_write(reg.UC_X86_REG_ES, 0x5000)
    cpu.reg_write(reg.UC_X86_REG_CX, len(save))

    def run(start, end):
        cpu.emu_start(start, end, count=1000000)
        if cpu.reg_read(reg.UC_X86_REG_IP) != end - 0x10000:
            raise ValueError(f"routine at {start:X} did not finish")

    # Begin just after the DOS read. Stop before cache and screen updates.
    run(0x1B3CD, 0x1B3EB)
    if cpu.reg_read(reg.UC_X86_REG_CX) != 0x567A:
        raise ValueError("unexpected expanded size")
    run(0x1B3EB, 0x1B3F1)
    stage = cpu.mem_read(0x2002A, 1)[0]
    ticks = bytes(cpu.mem_read(0x20002, 2))

    # Reuse the DOS arena at 5000h. Image starts at 0100h, output at 0000h.
    cpu.reg_write(reg.UC_X86_REG_ES, 0x5000)
    run(0x1B42D, 0x1B472)
    cpu.reg_write(reg.UC_X86_REG_DS, 0x5000)
    cpu.reg_write(reg.UC_X86_REG_SI, 0x100)
    cpu.reg_write(reg.UC_X86_REG_DI, 0)
    run(0x1B4EA, 0x1B52E)
    packed = ticks + cpu.mem_read(0x50000, cpu.reg_read(reg.UC_X86_REG_CX))
    if packed != save:
        offset = next((i for i, pair in enumerate(zip(save, packed))
                       if pair[0] != pair[1]), min(len(save), len(packed)))
        raise ValueError(f"DOS output differs at byte {offset}")
    return stage


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("saves", type=Path, nargs="+")
    args = parser.parse_args()
    exe = EXE.read_bytes()
    if sha256(exe).hexdigest() != DIGEST:
        parser.error(f"unexpected executable revision at {EXE}")
    failed = False
    for path in args.saves:
        try:
            data = path.read_bytes()
            stage = verify(exe, data)
            print(f"{path}  stage {stage}  {len(data)} bytes match")
        except (OSError, ValueError, UcError) as error:
            print(f"{path}  {error}")
            failed = True
    return int(failed)


if __name__ == "__main__":
    raise SystemExit(main())
