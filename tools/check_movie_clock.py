"""Compare the CD movie timers, panel rewind and ending credit waits."""

from argparse import ArgumentParser
from hashlib import sha256
from io import BytesIO
from pathlib import Path
from check_attack import resource
from struct import pack
from subprocess import check_output

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
from unicorn import x86_const as reg

from check_save import DIGEST, EXE


def check(events, finale):
    exe = EXE.read_bytes()
    if sha256(exe).hexdigest() != DIGEST:
        raise ValueError("unexpected DNCDPRG.EXE")
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    cpu.mem_write(0x10000, exe[512:])
    ds = 0x1f4b0
    cpu.reg_write(reg.UC_X86_REG_CS, 0x1000)
    cpu.reg_write(reg.UC_X86_REG_DS, ds//16)
    cpu.reg_write(reg.UC_X86_REG_SS, ds//16)

    def put(addr, *values):
        cpu.mem_write(ds+addr, pack("<"+"H"*len(values), *values))

    def get(addr):
        return int.from_bytes(cpu.mem_read(ds+addr, 2), "little")

    def run(start, end=0x1f400):
        put(0xfff0, 0xf400)
        cpu.reg_write(reg.UC_X86_REG_SP, 0xfff0)
        cpu.emu_start(start, end, count=500000)
        if cpu.reg_read(reg.UC_X86_REG_IP) != end-0x10000:
            raise RuntimeError(f"{start:05X} failed to return")

    # Render literal commands via the CD sprite font, with only the
    # archive reads replaced by resident resources.
    labels = BytesIO(check_output([finale.resolve(), "--labels"], cwd=EXE.parents[1]))
    driver, letters = resource(labels), resource(labels)
    cpu.mem_write(0x40100, driver)
    cpu.mem_write(0x401a1, bytes(1))
    cpu.mem_write(0x70000, letters)
    put(0xd844+4*19, int.from_bytes(letters[:2], "little"), 0x7000)
    for i in range(48):
        put(0x38b5+4*i, 0x100+3*i, 0x4000)
    put(0xdbd6, 0x5000, 0x5000, 0x5000)
    put(0xd834, 0, 0, 320, 200)
    put(0x47ac, 0, 0x6000)
    for language in range(1, 8):
        cpu.mem_write(0x60000, resource(labels))
        for phrase in range(289, 305):
            cpu.mem_write(0x50000, bytes([37])*64000)
            cpu.mem_write(0x405bf, bytes(768))
            cpu.mem_write(ds+0xdbb4, bytes([255]))
            put(0x2784, 65535)
            put(0x11eb, phrase)
            run(0x115a8)
            dos = cpu.mem_read(0x50000, 64000) + cpu.mem_read(0x405bf, 768)
            actual = labels.read(len(dos))
            if len(actual) != len(dos):
                raise ValueError("truncated label trace")
            if dos != actual:
                i = next(i for i, v in enumerate(dos) if actual[i] != v)
                raise ValueError(f"credit {phrase} language {language} at byte {i}, "
                                 f"DOS {dos[i]} native {actual[i]}")
    print("Matched 112 credit labels and VGA palettes across seven languages")

    # Replace panel rendering and the hardware clock. 1181E decrements
    # the frame before waiting, so capture the counter at each draw.
    panel = {}
    origin = 65520

    def draw(uc, address, size, data):
        panel[(get(0xce7a)-origin)&65535] = cpu.mem_read(ds+0xe8, 1)[0]

    cpu.mem_write(0x117be, bytes.fromhex("c3"))
    cpu.hook_add(UC_HOOK_CODE, draw, begin=0x117be, end=0x117be)
    cpu.mem_write(0x1e387, bytes.fromhex("01 06 7a ce c3"))  # add [ce7a],ax / ret
    # 116E1 waits for key input or timeout. Simulate no key with exactly
    # one clock tick per poll. 1DDE1 tests for unsigned underflow.
    cpu.mem_write(0x1dd63, bytes.fromhex("ff 06 7a ce f8 c3"))
    put(0x227d, 1)
    put(0xce7a, origin)
    run(0x116e1, 0x116e7)
    wait = (get(0xce7a)-origin)&65535
    if not wait:
        raise ValueError("credit wait did not advance")

    # Supply resident packets with only their length. Frame decoding is
    # covered independently in check_prologue.py. Start near clock wrap.
    def timeline(movie, count, rewind=0, delay=0):
        panel.clear()
        put(0xce7a, origin)
        run(0x1ce01)
        cpu.reg_write(reg.UC_X86_REG_AX, movie)
        run(0x1c921)
        descriptor = cpu.reg_read(reg.UC_X86_REG_BX)
        put(0xdbfe, get(descriptor))
        put(0xdc1c, 65535)  # no embedded sound block
        put(0xce74, 65535)
        put(0xdc10, 0, 0x5000)
        put(0xdc1a, (count-1)*4)
        cpu.mem_write(0x50000, pack("<HH", 4, 0)*(count-1))
        run(0x1ca40, 0x1ca48)
        run(0x1ca59)
        cpu.mem_write(ds+0xe8, bytes([rewind]))
        run(0x1181e)
        panel.setdefault(0, 0)
        frames = {0: get(0xdbe8)}
        tick = max(delay, (get(0xce7a)-origin)&65535)
        period = get(0xdbfe)>>8
        for frame in range(2, count+1):
            deadline = max(tick, period)
            if frame>2 or tick<period:
                put(0xce7a, (origin+deadline-1)&65535)
                run(0x1cad4)
                if not cpu.reg_read(reg.UC_X86_REG_EFLAGS)&1:
                    raise ValueError(f"early frame {frame} of movie {movie}")
            put(0xce7a, (origin+deadline)&65535)
            run(0x1cad4)
            if cpu.reg_read(reg.UC_X86_REG_EFLAGS)&1:
                raise ValueError(f"late frame {frame} of movie {movie}")
            run(0x1cc4e)
            frames[deadline] = get(0xdbe8)
            tick = deadline+period
        if get(0xdc1a) or get(0xdbe8)!=count:
            raise ValueError("incorrect packet consumption")
        return frames

    def trace(binary):
        return check_output([binary.resolve(), "--clock"], cwd=EXE.parents[1], text=True).splitlines()

    expected = []
    for rewind in range(11):
        for movie in (12, 13):
            frames = timeline(movie, 25, rewind)
            position = rewind
            frame = 1
            for tick in sorted(frames.keys() | panel.keys()):
                position = panel.get(tick, position)
                frame = frames.get(tick, frame)
                # The native restore returns after the room panel is
                # raised. Its display time is outside the movie clock.
                if movie==13 and frame==25:
                    run(0x117e6)
                    position=cpu.mem_read(ds+0xe8,1)[0]
                expected.append(f"{movie} {rewind} {tick} {frame if frame<25 else 0} {position}")
    actual = trace(events)
    if expected != actual:
        raise ValueError(f"panel clock mismatch: DOS {set(expected)-set(actual)}")
    print(f"Matched {len(actual)} defeat and restore panel and movie changes")

    # DNVGA 3Ah waits 132 times for three ticks (check_transition.py).
    fade = 132*3
    frames = timeline(20, 3324, delay=fade)
    expected = [f"slide {phrase} {(fade+wait)*5}" for phrase in range(289, 303)]
    expected += [f"frame {frame} {tick*5}" for tick, frame in frames.items() if frame>1]
    end = max(frames)-fade
    expected.append(f"slide 303 {(fade+(end//wait+1)*wait)*5}")
    actual = trace(finale)
    if expected != actual:
        raise ValueError(f"credit mismatch: DOS {list(set(expected)-set(actual))[:5]}")
    print(f"Matched 3,323 credit frame advances and 15 slides at {wait} ticks per wait")


if __name__ == "__main__":
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("events", type=Path, nargs="?", default=Path("build/Release/events_test.exe"))
    parser.add_argument("finale", type=Path, nargs="?", default=Path("build/Release/finale_test.exe"))
    args = parser.parse_args()
    check(args.events, args.finale)
