"""Pair 1C0D5 run_backdrop_effect ticks with backdropfx_probe for effects
00, 0A, 0C, 12h and 18h (requires Unicorn 2).

One emulator and one DNVGA load serve the whole trace, so driver state
(the signal row at 34FC/34FE, the ripple radius at 2768) carries from
case to case as it does in the game. Each case loads the probe's back
page (DBD6) and front page (DBD8) and runs 1C0D5 whole from its entry,
with BP CE7A, as its callers do:
  00  1BD00: AL 0, CX 0Ah, SI the box less one pixel on each side. At
      each tick read (35BB) the front page is sampled and CE7A advances
      one tick, pairing each DNVGA 3581 pass with one native pass.
  0A  12CC7: SI 1478, one call per six-tick callback.
  0C  1C0B6: one call per twelve-tick callback, after the 1C108
      transition's reset of 2768/276A (25E7).
  12h SS:SI the rect. The front page is sampled at each 3445 step.
  18h 1D280: CX 11h down to 1 with SI DBDE.
Every frame must equal the probe's: pixelate, draw_report_signal,
ripple advance, backdrop_effect and menu_motion effect."""
from io import BytesIO
from pathlib import Path
from struct import pack, unpack
from subprocess import check_output
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
from unicorn import x86_const as reg
from check_save import EXE
from check_viewfx import BACK, CS, DS, FRONT, SAVED, VGA, chunk, diff

PAGE, STOP, RECT = 64000, 0xf5f0, 0xf000


def check(trace):
    exe = EXE.read_bytes()
    driver = trace.read(unpack("<I", trace.read(4))[0])
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    write, read = cpu.mem_write, cpu.mem_read
    write(CS, exe[0x200:])
    write(CS+STOP, b"\x90")
    write(VGA+0x100, driver)
    for i in range(48):
        write(DS+0x38b5+4*i, pack("<HH", 0x100+3*i, VGA//16))
    write(DS+0xdbd6, pack("<5H", BACK//16, FRONT//16, BACK//16, 0, SAVED//16))
    write(DS+0xce7a, pack("<H", 65531))
    samples, ticking = [], [False]

    def tick(uc, address, size, data):
        samples.append(bytes(read(FRONT, PAGE)))
        if ticking[0]:
            t = unpack("<H", read(DS+0xce7a, 2))[0]
            write(DS+0xce7a, pack("<H", (t+1) & 0xffff))

    cpu.hook_add(UC_HOOK_CODE, tick, begin=VGA+0x35bb, end=VGA+0x35bb)
    cpu.hook_add(UC_HOOK_CODE, tick, begin=VGA+0x3445, end=VGA+0x3445)

    def run(label, effect, cx=0, si=RECT):
        for r, v in ((reg.UC_X86_REG_CS, CS), (reg.UC_X86_REG_DS, DS), (reg.UC_X86_REG_SS, DS),
                     (reg.UC_X86_REG_ES, DS)):
            cpu.reg_write(r, v//16)
        cpu.reg_write(reg.UC_X86_REG_AX, effect)
        cpu.reg_write(reg.UC_X86_REG_CX, cx)
        cpu.reg_write(reg.UC_X86_REG_SI, si)
        cpu.reg_write(reg.UC_X86_REG_SP, 0xfffc)
        write(DS+0xfffc, pack("<H", STOP))
        cpu.emu_start(CS+0xc0d5, CS+STOP, count=50000000)
        if cpu.reg_read(reg.UC_X86_REG_IP) != STOP:
            raise ValueError(f"{label}: stopped at {cpu.reg_read(reg.UC_X86_REG_IP):x}")

    def frames(label):
        out = []
        while (flag := chunk(trace, 1, label)) == b"\x01":
            out.append(chunk(trace, PAGE, label))
        if flag != b"\x00":
            raise ValueError(f"{label}: bad frame flag {flag[0]}")
        return out

    def pages(label):
        write(BACK, chunk(trace, PAGE, label))
        write(FRONT, chunk(trace, PAGE, label))

    counts, total = {}, 0
    while (head := chunk(trace, 1, "trace")) != b"\xff":
        effect = head[0]
        label = f"effect {effect:02X} case {counts.get(effect, 0)}"
        samples.clear()
        if effect == 0:
            l, t, r, b = unpack("<4H", chunk(trace, 8, label))
            label += f" box ({l},{t},{r},{b})"
            pages(label)
            write(DS+RECT, pack("<4H", l+1, t+1, r-1, b-1))
            ticking[0] = True
            run(label, 0, 10)
            ticking[0] = False
            native = frames(label)
            if len(samples) != len(native):
                raise ValueError(f"{label}: DOS {len(samples)} passes, C {len(native)}")
            pairs = zip(samples, native)
        elif effect in (0x0a, 0x0c):
            if effect == 0x0a:
                pages(label)
            else:
                page = chunk(trace, PAGE, label)
                write(BACK, page)
                write(FRONT, page)
                write(VGA+0x2768, pack("<2H", 8, 1))
            calls = unpack("<H", chunk(trace, 2, label))[0]
            pairs = []
            for i in range(calls):
                run(f"{label} call {i}", effect, si=0x1478 if effect == 0x0a else RECT)
                pairs.append((bytes(read(FRONT, PAGE)), chunk(trace, PAGE, label)))
        elif effect == 0x12:
            rect = unpack("<4H", chunk(trace, 8, label))
            label += f" rect {rect}"
            write(DS+RECT, pack("<4H", *rect))
            pages(label)
            run(label, 0x12)
            dos = samples[1:] + [bytes(read(FRONT, PAGE))]
            native = frames(label)
            if len(dos) != len(native):
                raise ValueError(f"{label}: DOS {len(dos)} steps, C {len(native)}")
            pairs = zip(dos, native)
        elif effect == 0x18:
            pages(label)
            pairs = []
            for cx in range(17, 0, -1):
                run(f"{label} pass {cx}", 0x18, cx, SAVED//16)
                pairs.append((bytes(read(FRONT, PAGE)), chunk(trace, PAGE, label)))
        else:
            raise ValueError(f"Unknown effect {effect:x}")
        for i, (dos, native) in enumerate(pairs):
            diff(f"{label} frame {i}", dos, native)
            total += 1
        counts[effect] = counts.get(effect, 0) + 1
    print(f"Matched 1C0D5 effects 00, 0A, 0C, 12h and 18h (DNVGA 3581, 3500, 276C, 3429, 3382): "
          f"{sum(counts.values())} cases, {total} tick frames against pixelate, "
          f"draw_report_signal, ripple advance, backdrop_effect and menu_motion effect")


if __name__ == "__main__":
    probe = Path(sys.argv[1]) if len(sys.argv) > 1 else Path("build/Release/backdropfx_probe.exe")
    check(BytesIO(check_output([probe.resolve()], cwd=EXE.parents[1])))
