"""Compare the map interface queries of tools/ui_probe.c with the CD code.

Each native state brings DS:0000..3CBB, Session, the markers at A5C0 and
the latitude tables; DOS then answers every query the probe listed:
15E6B/15E6D find_nearest_map_sietch, 15ED0 lookup_map_marker, 17C63 and
17C8F through 1407E, 17EE2 find_equipment_column, 16231 site_label_class,
16252 map_site_popup_kind, 16639 with 15728 and 1586E (occupation),
1DC6A choose_cursor_shape and 1D6FE, 1B647 world_to_map_screen, 15B55 and
15B5D, the clip copies 15B8D, 15B93, 15B96, 15B99, 15BA0 and 15BA8, and
the panel hit test 1D6B7 with the arrow cursor check 1D694, the troop
markers 16770/16827 and 1686E, the sprite list lookups 16917 and 16946,
15D50 with 162C9, 1B69A around 1B647, 1DAAA/1DAA3, 157E5 and the stack
step of 1617A. The marker operations 18461 (1846C, 16757), 16715,
1697C, 169A3 and 1C661 run on the 3CC0 sprite list with the probe's
ONMAP sheet; 1C13B is stubbed. 1C661's 1C6AD runs on the probe's D83C
and 227D with DBE0 clear and the cursor hidden (DC46 bit 7); its callees
1C443, 1C30D, 11797 and 1C51E record their arguments as the probe's
recorders do. 160AC draw_map_equipment_or_battle runs on a probe site
with the ONMAP sheet; 1D19B (which 1D194 runs into after storing DBE4
and the 1D04E position) and 1C22F record their arguments."""
from hashlib import sha256
from io import BytesIO
from pathlib import Path
from struct import calcsize, pack, unpack
from subprocess import check_output
import sys

from unicorn import Uc, UC_ARCH_X86, UC_HOOK_CODE, UC_MODE_16
from unicorn import x86_const as reg
from check_attack import CS, DS
from check_save import EXE, DIGEST

SESSION, MARKERS = 0x188, 141*6
RECT = 0xf000
STUBS = (0xe270, 0xe283, 0xc13e)  # 157E5: palette and sheet selection
MARKER_STUBS = (0xc13b, 0xc6ad)  # ONMAP selection and the damage repaint
# 1C6AD's restore_clip_from_backdrop, draw_sprite, HUD and present_bounds.
REPAINT_STUBS = (0xc443, 0xc30d, 0x1797, 0xc51e)
# 160AC's draw_text_by_id (also the tail of 1D194) and draw_sprite.
POPUP_STUBS = (0xd19b, 0xc22f)
ONMAP = 0x50000
SHAPES = (0x2584, 0x25c8, 0x260c, 0x2650, 0x2694, 0x26d8)


def check(native):
    exe = EXE.read_bytes()
    if sha256(exe).hexdigest() != DIGEST:
        raise ValueError("Expected supplied DNCDPRG.EXE CD 3.7")
    trace = BytesIO(check_output([native.resolve()], cwd=EXE.parents[1]))
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    write, read = cpu.mem_write, cpu.mem_read
    write(CS, exe[0x200:])
    for r, value in ((reg.UC_X86_REG_CS, CS//16), (reg.UC_X86_REG_DS, DS//16),
                     (reg.UC_X86_REG_SS, DS//16), (reg.UC_X86_REG_ES, DS//16)):
        cpu.reg_write(r, value)

    def put(offset, fmt, *values):
        write(DS + offset, pack("<" + fmt, *values))

    def get(offset, fmt):
        return unpack("<" + fmt, read(DS + offset, calcsize("<" + fmt)))

    def take(n):
        data = trace.read(n)
        if len(data) != n:
            raise ValueError("incomplete native trace")
        return data

    def word():
        return unpack("<H", take(2))[0]

    stubbed, repaint_log = [], [bytearray()]

    def stub(uc, address, size, _):
        at = address - CS
        if at not in stubbed:
            return
        log = repaint_log[0]
        if at == 0xc443:
            log.extend(b"C" + bytes(read(DS + 0xd834, 8)))
        elif at == 0xc30d:
            log.extend(b"D" + pack("<3H", r("ax"), r("dx"), r("bx")))
        elif at == 0x1797:
            log.extend(b"H")
        elif at == 0xc51e:
            log.extend(b"P" + pack("<4H", r("dx"), r("bx"), r("bp"), r("ax")))
        elif at == 0xd19b:
            log.extend(b"T" + pack("<H", r("ax")) + bytes(read(DS + 0xd82c, 4)) +
                       bytes(read(DS + 0xdbe4, 2)))
        elif at == 0xc22f:
            log.extend(b"S" + pack("<3H", r("ax"), r("dx"), r("bx")))
        sp = r("sp")
        cpu.reg_write(reg.UC_X86_REG_IP, unpack("<H", read((r("ss") << 4) + sp, 2))[0])
        cpu.reg_write(reg.UC_X86_REG_SP, sp + 2)

    for a in MARKER_STUBS[1:] + REPAINT_STUBS + POPUP_STUBS:
        cpu.hook_add(UC_HOOK_CODE, stub, begin=CS + a, end=CS + a)

    def call(entry, **regs):
        for name, value in regs.items():
            cpu.reg_write(getattr(reg, "UC_X86_REG_" + name.upper()), value & 0xffff)
        put(0xfffc, "H", 0xf400)
        cpu.reg_write(reg.UC_X86_REG_SP, 0xfffc)
        cpu.emu_start(CS + entry, CS + 0xf400, count=2000000)
        if cpu.reg_read(reg.UC_X86_REG_IP) != 0xf400:
            raise ValueError(f"{entry:x} stopped at {cpu.reg_read(reg.UC_X86_REG_IP):04x}")

    def r(name):
        return cpu.reg_read(getattr(reg, "UC_X86_REG_" + name.upper()))

    def flag(bit):
        return r("eflags") >> bit & 1

    def same(what, dos, c):
        if dos != c:
            raise ValueError(f"state {states}: {what}: DOS {str(dos)[:200]} C {str(c)[:200]}")

    states = 0
    counts = dict.fromkeys(("nearest", "lookup", "distance", "column", "popup",
                            "cursor", "projection", "centre", "clip", "hit", "animation",
                            "troop projection", "sprite list", "invalidate",
                            "overview projection", "cursor rectangle", "region colours",
                            "stack", "marker", "repaint", "equipment"), 0)
    tag = take(1)
    while tag != b"\0":
        if tag != b"\1":
            raise ValueError("unexpected native record")
        write(DS, exe[0xf6b0:0x1336c])
        write(DS, take(0x3cbc))
        write(DS + 0x46d6, take(SESSION))
        write(DS + 0xa5c0, take(MARKERS))
        write(DS + 0x4880, take(99*2))
        write(DS + 0x4948, take(99*8))
        tag = take(1)
        while tag not in (b"\0", b"\1"):
            kind = tag[0]
            if kind == 2:
                x, y = word(), word()
                view, limit = take(2)
                site, distance = word(), word()
                put(0x46eb, "B", view)
                if limit == 0x20 and x & 1:
                    call(0x15e6b, dx=x, bx=y)
                else:
                    call(0x15e6d, eax=limit, dx=x, bx=y)
                same(f"15E6B ({x},{y}) view {view:x} limit {limit:x}",
                     (r("di"), r("ax")), (site, distance))
                counts["nearest"] += 1
            elif kind == 3:
                site, marker = word(), word()
                call(0x15ed0, di=site)
                same(f"15ED0 site {site:x}", r("bp") if flag(6) else 0, marker)
                counts["lookup"] += 1
            elif kind == 4:
                troop, d_troop, site, d_site = word(), word(), word(), word()
                call(0x17c63, si=troop)
                same(f"17C63 troop {troop:x}", r("ax"), d_troop)
                call(0x17c8f, si=site)
                same(f"17C8F site {site:x}", r("ax"), d_site)
                counts["distance"] += 2
            elif kind == 5:
                write(DS + RECT, take(28))
                x = word()
                column = take(1)[0]
                call(0x17ee2, si=RECT, dx=x)
                same(f"17EE2 x {x}", r("di"), column)
                counts["column"] += 1
            elif kind == 6:
                site = word()
                label, popup, bands = take(3)
                call(0x16231, di=site)
                same(f"16231 site {site:x}", r("ax") & 0xff, label)
                call(0x16252, di=site)
                same(f"16252 site {site:x}", r("ax"), popup)
                call(0x16639, di=site, bx=0, cx=0, bp=0x5728)
                call(0x1586e)
                same(f"1586E site {site:x}", r("bx") >> 8, bands)
                counts["popup"] += 1
            elif kind == 7:
                mixer, drag, present = take(3)
                rect = take(8)
                x, y = word(), word()
                shape, inside = take(2)
                write(DS + RECT, rect)
                put(0x28be, "B", mixer)
                put(0x4723, "B", drag)
                put(0xdc58, "H", RECT if present else 0)
                call(0x1dc6a, dx=x, bx=y)
                bp = r("bp")
                same(f"1DC6A ({x},{y}) rect {rect.hex()}",
                     SHAPES.index(bp) if bp in SHAPES else bp, shape)
                call(0x1d6fe, di=RECT, dx=x, bx=y)
                same(f"1D6FE ({x},{y}) rect {rect.hex()}", flag(0), inside)
                counts["cursor"] += 1
            elif kind == 8:
                view = take(1)[0]
                lon, lat, longitude, latitude0, cx, cy, x, y = (word() for _ in range(8))
                put(0x46eb, "B", view)
                put(0x197c, "2H", longitude, latitude0)
                put(0xdcf6, "2H", cx, cy)
                call(0x1b647, dx=lon, bx=lat)
                same(f"1B647 view {view:x} ({lon:x},{lat:x}) from ({longitude:x},{latitude0:x})",
                     (r("dx"), r("bx")), (x, y))
                counts["projection"] += 1
            elif kind == 9:
                site = word()
                at = word(), word()
                player = word(), word()
                call(0x15b55, di=site)
                same(f"15B55 site {site:x}", get(0x197c, "2H"), at)
                call(0x15b5d)
                same("15B5D", get(0x197c, "2H"), player)
                counts["centre"] += 1
            elif kind == 10:
                entry = take(1)[0]
                write(DS + 0x46e3, take(8))
                write(DS + 0xd834, take(8))
                write(DS + 0xd83c, take(8))
                write(DS + RECT, take(8))
                start = (0x15b8d, 0x15b93, 0x15b96, 0x15ba0, 0x15ba8)[entry]
                call(start, di=RECT)
                same(f"{start:X} clips", bytes(read(DS + 0xd834, 16)) + bytes(read(DS + RECT, 8)),
                     take(24))
                counts["clip"] += 1
            elif kind == 11:
                write(DS + 0x1ae6, take(24*14))
                put(0x2570, "H", word())
                put(0x46d9, "B", take(1)[0])
                put(0x2582, "H", word())
                x, y = word(), word()
                call(0x1d6b7, dx=x, bx=y)
                # Carry set: DI is the item under the pointer.
                same(f"1D6B7 ({x},{y}) cursor {get(0x2582, 'H')[0]:x}",
                     r("di") if flag(0) else 0, word())
                counts["hit"] += 1
            elif kind == 12:
                troop = word()
                record, saved = take(27), bytes(read(DS + troop, 27))
                write(DS + troop, record)
                call(0x16770, si=troop)
                same(f"16770 troop {record.hex()}", r("bp"), word())
                write(DS + troop, saved)
                counts["animation"] += 1
            elif kind == 13:
                troop, marker, lon, lat = word(), word(), word(), word()
                ok = take(1)[0]
                x, y = word(), word()
                put(0x46eb, "B", 0x80)
                put(0x197c, "2H", lon, lat)
                put(0xdcf6, "2H", 160, 76)
                call(0x1686e, si=troop, bp=marker)
                dos = not flag(0)
                same(f"1686E troop {troop:x} marker {marker:x}",
                     (dos, r("dx"), r("bx")) if dos else dos,
                     (ok == 1, x, y) if ok else False)
                counts["troop projection"] += 1
            elif kind == 14:
                n = take(1)[0]
                put(0x3cbe, "H", n)
                write(DS + 0x3cc0, take(17*n))
                troop = word()
                found = take(1)[0]
                x, y = word(), word()
                put(0x46eb, "B", 0x80)
                call(0x16917, si=troop)
                same(f"16917 troop {troop:x}",
                     (r("di") - 0x3cc0)//17 if flag(6) else 0xff, found)
                call(0x16946, dx=x, bx=y)
                same(f"16946 ({x},{y})", r("di") if flag(0) else 0, word())
                put(0x3cbe, "H", 0)
                counts["sprite list"] += 2
            elif kind == 15:
                view, changes = take(2)
                write(DS + 0x46e3, take(8))
                site, lon, lat, cx, cy = (word() for _ in range(5))
                put(0x46eb, "B", view)
                put(0x46ec, "B", changes)
                put(0x197c, "2H", lon, lat)
                put(0xdcf6, "2H", cx, cy)
                call(0x15d50, di=site)
                same(f"15D50 site {site:x} view {view:x}", get(0x46ec, "B")[0], take(1)[0])
                counts["invalidate"] += 1
            elif kind == 16:
                lon, lat, detail_lon, detail_lat, inset_lon, inset_lat, cx, cy, x, y = (
                    word() for _ in range(10))
                put(0x46eb, "B", 0x40)
                put(0x197c, "4H", detail_lon, detail_lat, inset_lon, inset_lat)
                put(0xdcf6, "4H", 160, 76, cx, cy)
                call(0x1b69a)
                call(0x1b647, dx=lon, bx=lat)
                result = r("dx"), r("bx")
                call(0x1b69a)
                same(f"1B69A/1B647 ({lon:x},{lat:x})",
                     (result, get(0x197c, "4H"), get(0xdcf6, "4H")),
                     ((x, y), (detail_lon, detail_lat, inset_lon, inset_lat), (160, 76, cx, cy)))
                counts["overview projection"] += 1
            elif kind == 17:
                put(0xdc58, "H", 0)
                call(0x1daaa, si=RECT)
                placed = get(0xdc58, "H")[0] == RECT
                call(0x1daa3)
                cleared = get(0xdc58, "H")[0] == 0
                same("1DAAA/1DAA3", (int(placed), int(cleared)), tuple(take(2)))
                counts["cursor rectangle"] += 1
            elif kind == 18:
                overlay = take(1)[0]
                put(0x4722, "B", overlay != 0)
                saved = [bytes(read(CS + a, 1)) for a in STUBS]
                for a in STUBS:
                    write(CS + a, b"\xc3")
                call(0x157e5, bp=RECT)
                for a, b in zip(STUBS, saved):
                    write(CS + a, b)
                same(f"157E5 overlay {overlay}", bytes(read(DS + RECT, 256)), take(256))
                counts["region colours"] += 1
            elif kind == 19:
                x, room, span, count, step, drawn = (word() for _ in range(6))
                # A one-sprite sheet at 3000:0000 for 1C1F4; 1C22F records DX.
                write(0x30000, pack("<HHB", 2, span, 9))
                put(0xdbb0, "2H", 0, 0x3000)
                log = bytearray()
                repaint_log[:] = [log]
                stubbed[:] = [0xc22f]
                call(0x1617a, ax=0, cx=count, dx=x, bp=x + room, bx=20)
                stubbed[:] = []
                xs = [unpack("<H", log[i+3:i+5])[0] for i in range(0, len(log), 7)]
                same(f"1617A room {room} span {span} count {count}", xs,
                     [(x + i*step) & 0xffff for i in range(drawn)])
                counts["stack"] += 1
            elif kind == 21:
                low, high = word(), word()
                onmap = take(low | high << 16)
                write(ONMAP, onmap)
            elif kind == 20:
                op = take(1)[0]
                damage, opening = take(8), take(1)
                lon, lat, troop, entry, dx, dy = (word() for _ in range(6))

                def still(entries):
                    # 1C60B leaves both frame pointers of a still sprite stale.
                    out = bytearray(entries)
                    for i in range(0, len(out), 17):
                        if not out[i+12] & 1:
                            out[i+13:i+17] = bytes(4)
                    return bytes(out)

                def sprites():
                    n = word()
                    return n, still(take(17*n)), word(), word()

                n, entries, focus, seed = sprites()
                put(0x3cbe, "H", n)
                write(DS + 0x3cc0, entries)
                put(0x4752, "2H", focus, 0)
                put(0xd828, "H", seed)
                put(0x46eb, "B", 0x80)
                put(0x197c, "2H", lon, lat)
                put(0xdcf6, "2H", 160, 76)
                put(0xdbb0, "2H", unpack("<H", onmap[:2])[0], ONMAP//16)
                # 1C13B selects ONMAP; 1C6AD repaints the damaged rectangle.
                # The translation cache keeps code patched once, so 1C6AD and
                # its callees return from a hook while a kind 20 query runs.
                saved = [bytes(read(CS + a, 1)) for a in MARKER_STUBS[:1]]
                write(CS + MARKER_STUBS[0], b"\xc3")
                log = bytearray()
                stubbed[:] = [MARKER_STUBS[1]] if op < 4 else REPAINT_STUBS
                if op >= 4:
                    kept = [(at, bytes(read(DS + at, n))) for at, n in
                            ((0xd834, 16), (0x227d, 1), (0xdc46, 1), (0xdbe0, 2), (0x2786, 2))]
                    write(DS + 0xd83c, damage)
                    write(DS + 0x227d, opening)
                    put(0xdc46, "B", 0x80)
                    put(0xdbe0, "H", 0)
                    put(0x2786, "H", 0xc835)
                repaint_log[:] = [log]
                if op == 0:
                    call(0x18461, si=troop)
                elif op == 1:
                    call(0x16715)
                elif op == 2:
                    call(0x1697c, si=troop)
                elif op == 3:
                    call(0x169a3)
                elif op == 4:
                    call(0x1c661, di=entry, dx=dx, bx=dy)
                else:
                    write(DS + RECT, take(8))
                    call(0x1c6ad, si=RECT)
                stubbed[:] = []
                write(CS + MARKER_STUBS[0], saved[0])
                after = get(0x3cbe, "H")[0]
                dos = (after, still(read(DS + 0x3cc0, 17*after)), get(0x4752, "H")[0],
                       get(0xd828, "H")[0])
                native = sprites()
                if dos[1] != native[1]:
                    k = next((i for i, (a, b) in enumerate(zip(dos[1], native[1])) if a != b),
                             min(len(dos[1]), len(native[1])))
                    same(f"marker op {op} troop {troop:x} with {n} sprites, entry {k//17} "
                         f"byte {k%17}", dos[1][k//17*17:k//17*17+17].hex(),
                         native[1][k//17*17:k//17*17+17].hex())
                same(f"marker op {op} troop {troop:x} with {n} sprites", dos, native)
                if op >= 4:
                    for at, value in kept:
                        write(DS + at, value)
                    same(f"1C6AD repaint (op {op}) by {dx:x},{dy:x} with {n} sprites",
                         bytes(log).hex(), take(word()).hex())
                    counts["repaint"] += 1
                put(0x3cbe, "H", 0)
                put(0x4752, "H", 0)
                counts["marker"] += 1
            elif kind == 22:
                site = word()
                record = take(take(1)[0])
                x, cursor, bottom = word(), word(), word()
                kept = [(at, bytes(read(DS + at, n))) for at, n in
                        ((site, len(record)), (0x1668, 8), (0xdbe4, 2), (0x4c60, 28))]
                write(DS + site, record)
                write(DS + 0x4c60, take(28))
                put(0x1668, "H", x)
                put(0x166e, "H", bottom)
                put(0xdbb0, "2H", unpack("<H", onmap[:2])[0], ONMAP//16)
                saved = bytes(read(CS + MARKER_STUBS[0], 1))
                write(CS + MARKER_STUBS[0], b"\xc3")
                log = bytearray()
                repaint_log[:] = [log]
                stubbed[:] = POPUP_STUBS
                call(0x160ac, di=site, bx=cursor - 12, cx=get(0x1671, "B")[0] << 8)
                stubbed[:] = []
                write(CS + MARKER_STUBS[0], saved)
                what = f"160AC site {site:x} at {x},{cursor} to {bottom}"
                same(what + " result", 1, take(1)[0])
                same(what, bytes(log).hex(), take(word()).hex())
                same(what + " 4C60", bytes(read(DS + 0x4c60, 28)).hex(), take(28).hex())
                for at, value in kept:
                    write(DS + at, value)
                counts["equipment"] += 1
            else:
                raise ValueError(f"unknown query {kind}")
            tag = take(1)
        states += 1
    if trace.read(1):
        raise ValueError("Unexpected native output")
    print(f"Matched the map interface queries in {states} states: " +
          ", ".join(f"{n} {k}" for k, n in counts.items()))


if __name__ == "__main__":
    check(Path(sys.argv[1]) if len(sys.argv) > 1 else Path("build/Release/ui_probe.exe"))
