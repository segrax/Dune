"""Write the data DNCDPRG.EXE (CD 3.7) loads as typed C initialisers.

The game reads no code or data from the EXE at run time. Everything DOS has
in its load image before 1E594 runs is written here as named fields of the
packed records in src/world.h and src/intro.h:

    src/tables.h/.c     the DS tables DOS never writes, as const objects
    src/startup.c       world_image (DS:0000..1260) and ui_image (DS:14C8..)
    src/dos_image.c     dos_data_segment, which rebuilds DS:0000..3CBB
    src/code_tables.c   CS:00AA history, CS:0337 intro script,
                        CS:128F story scenes, CS:165A credit slides

Rerun after a field of World, Interface, DosTables or IntroScript is renamed or split
so the initialisers keep their names. data_image_test compares the compiled
tables with the EXE byte for byte.

Usage: python tools/gen_tables.py [--check] [DNCDPRG.EXE]
"""
from hashlib import sha256
from pathlib import Path
import re
import string
import sys

DIGEST = "5f30aeb84d67cf2e053a83c09c2890f010f2e25ee877ebec58ea15c5b30cfff9"
CS = 0x200            # 32-paragraph MZ header; CS is the image's first segment
DS = 0xF4B * 16 + CS  # file offset of DS:0000
ROOT = Path(__file__).resolve().parents[1]

SCALARS = {"uint8_t": (1, False), "int8_t": (1, True), "char": (1, False),
           "uint16_t": (2, False), "int16_t": (2, True),
           "uint32_t": (4, False), "int32_t": (4, True)}


# ---------------------------------------------------------------- parsing

class Field:
    def __init__(self, name, type, dims):
        self.name, self.type, self.dims = name, type, dims


class Record:
    def __init__(self, union, fields):
        self.union, self.fields = union, fields

    def size(self, types):
        sizes = [field_size(f, types) for f in self.fields]
        return max(sizes) if self.union else sum(sizes)


def type_size(t, types):
    if isinstance(t, Record):
        return t.size(types)
    if t in SCALARS:
        return SCALARS[t][0]
    return types[t].size(types)


def field_size(f, types):
    n = type_size(f.type, types)
    for d in f.dims:
        n *= d
    return n


def tokens(text):
    text = re.sub(r"/\*.*?\*/", " ", text, flags=re.S)
    text = re.sub(r"//[^\n]*", " ", text)
    text = re.sub(r"^\s*#[^\n]*", " ", text, flags=re.M)
    return re.findall(r"[A-Za-z_]\w*|0[xX][0-9a-fA-F]+|\d+|\S", text)


class Parser:
    def __init__(self, toks, consts):
        self.t, self.i, self.consts = toks, 0, consts

    def peek(self):
        return self.t[self.i] if self.i < len(self.t) else None

    def take(self, want=None):
        tok = self.t[self.i]
        if want and tok != want:
            raise SyntaxError(f"expected {want}, got {tok} near {self.t[self.i-5:self.i+5]}")
        self.i += 1
        return tok

    def skip_to(self, end):
        depth = 0
        while True:
            tok = self.take()
            if tok in "({[":
                depth += 1
            elif tok in ")}]":
                depth -= 1
            elif tok == end and depth == 0:
                return

    def expr(self, stop):
        parts = []
        while self.peek() not in stop:
            tok = self.take()
            parts.append(str(self.consts[tok]) if tok in self.consts else tok)
        return eval(" ".join(parts), {})

    def enum(self):
        self.take("{")
        value = 0
        while self.peek() != "}":
            name = self.take()
            if self.peek() == "=":
                self.take()
                value = self.expr((",", "}"))
            self.consts[name] = value
            value += 1
            if self.peek() == ",":
                self.take()
        self.take("}")

    def record(self):
        union = self.take() == "union"
        self.take("{")
        fields = []
        while self.peek() != "}":
            if self.peek() in ("struct", "union"):
                inner = self.record()
                if self.peek() == ";":
                    fields.append(Field(None, inner, []))
                else:
                    fields += self.declarators(inner)
            else:
                t = self.take()
                fields += self.declarators(t)
            self.take(";")
        self.take("}")
        return Record(union, fields)

    def declarators(self, t):
        out = []
        while True:
            name = self.take()
            dims = []
            while self.peek() == "[":
                self.take()
                dims.append(self.expr(("]",)))
                self.take("]")
            out.append(Field(name, t, dims))
            if self.peek() != ",":
                return out
            self.take()

    def parse(self, types):
        while self.peek() is not None:
            tok = self.peek()
            if tok == "typedef" and self.t[self.i + 1] in ("struct", "union"):
                self.take()
                rec = self.record()
                types[self.take()] = rec
                self.take(";")
            elif tok == "enum" and self.t[self.i + 1] == "{":
                self.take()
                self.enum()
                self.take(";")
            elif tok in ("static", "_Static_assert"):
                self.skip_to(";") if tok == "_Static_assert" else self.skip_function()
            else:
                self.skip_to(";")

    def skip_function(self):
        while self.take() != "{":
            pass
        depth = 1
        while depth:
            tok = self.take()
            depth += tok == "{"
            depth -= tok == "}"


def load_types():
    types, consts = {}, {}
    for header in ("world.h", "ds_layout.h", "intro.h"):
        Parser(tokens((ROOT / "src" / header).read_text()), consts).parse(types)
    return types


# ---------------------------------------------------------------- emitting

def scalar(data, off, t, name=""):
    size, signed = SCALARS[t]
    v = int.from_bytes(data[off:off + size], "little", signed=signed)
    if t == "char" and printable(v) and v not in (39, 92):
        return f"'{chr(v)}'"
    # Counts, coordinates and indices in decimal; bit sets, kinds and the
    # FFh/FFFFh sentinels in hex.
    bits = any(w in name for w in ("mask", "flag", "bits", "type", "mode", "state"))
    small = 0x100 if size == 1 else 0x400
    if signed or v < 10 or v < small and v != 0xff and not bits:
        return str(v)
    return f"0x{v:0{2 * size}x}" if size > 1 else f"0x{v:02x}"


def printable(b):
    return 32 <= b < 127


def escape(raw):
    """The body of a C literal for raw. A hex escape followed by a hex digit,
    or an octal one by an octal digit, closes the literal and opens another."""
    out, k = "", 0
    for k, b in enumerate(raw):
        nxt = raw[k + 1] if k + 1 < len(raw) else None
        if b == 0:
            out += "\\0"
            if nxt is not None and 48 <= nxt <= 55:
                out += '" "'
        elif b in (34, 92):
            out += "\\" + chr(b)
        elif printable(b) and not (b == 63 and nxt == 63):
            out += chr(b)
        else:
            out += f"\\x{b:02x}"
            if nxt is not None and chr(nxt) in string.hexdigits:
                out += '" "'
    return '"' + out + '"'


def c_string(raw):
    """Literals for raw, a line ending at the last NUL of each NUL run."""
    lines, start = [], 0
    for k, b in enumerate(raw):
        nxt = raw[k + 1] if k + 1 < len(raw) else None
        if b == 0 and nxt != 0:
            lines.append((start, raw[start:k + 1]))
            start = k + 1
    if start < len(raw):
        lines.append((start, raw[start:]))
    return [(at, escape(piece)) for at, piece in lines]


def stringish(raw, t):
    """Text worth a literal: any char array, or a byte array of mostly
    printable 7-bit text that ends in NUL."""
    body = raw.rstrip(b"\0")
    if t == "char":
        return len(body) > 0
    if len(body) < 3 or len(body) == len(raw) or max(body) >= 0x80:
        return False
    text = sum(1 for b in body if printable(b))
    runs = re.findall(rb"[\x20-\x7e]{3,}", body)
    return runs and (text + body.count(0)) >= 0.9 * len(body)


class Emitter:
    def __init__(self, types, data, base):
        self.types, self.data, self.base = types, data, base
        self.name = ""                 # the field being written, for number style

    def size(self, f):
        return field_size(f, self.types)

    def zero(self, off, n):
        return not any(self.data[off:off + n])

    def value(self, t, dims, off, indent):
        """Initialiser for an object of type t[dims] at off, or None if zero."""
        n = type_size(t, self.types)
        for d in dims:
            n *= d
        if self.zero(off, n):
            return None
        if dims:
            return self.array(t, dims, off, indent)
        if isinstance(t, Record) or t not in SCALARS:
            return self.record(self.types[t] if isinstance(t, str) else t, off, indent)
        return scalar(self.data, off, t, self.name)

    def array(self, t, dims, off, indent):
        inner = dims[1:]
        step = type_size(t, self.types)
        for d in inner:
            step *= d
        count = dims[0]
        if not inner and t in ("uint8_t", "char", "int8_t"):
            raw = bytes(self.data[off:off + count])
            if t != "int8_t" and stringish(raw, t):
                return self.literal(c_string(raw.rstrip(b"\0")), indent)
            if t != "int8_t" and count > 24:
                return self.bytes_block(off, count, indent)
        items = [self.value(t, inner, off + k * step, indent + 4) for k in range(count)]
        last = max(k for k, v in enumerate(items) if v is not None)
        dense = last < 8 or sum(v is not None for v in items) * 4 >= (last + 1) * 3
        out = []
        for k, v in enumerate(items[:last + 1]):
            if v is None:
                if not dense:
                    continue
                v = "{0}" if inner or not (isinstance(t, str) and t in SCALARS) else "0"
            out.append(v if dense else f"[{k}] = {v}")
        long = any(v is not None and ("\n" in v or len(v) > 40) for v in items)
        if (not isinstance(t, Record) and t not in SCALARS or inner) and long:
            pad = " " * (indent + 4)
            body = []
            for k, v in enumerate(items[:last + 1]):
                if v is None and not dense:
                    continue
                v = v if v is not None else "{0}"
                if not dense:
                    tag = f"[{k}] = "
                elif count > 8:
                    tag = f"/* {k:{len(str(count - 1))}} */ "
                else:
                    tag = ""
                body.append(f"{pad}{tag}{v},")
            return "{\n" + "\n".join(body) + "\n" + " " * indent + "}"
        return self.wrap(out, indent)

    def literal(self, parts, indent):
        if len(parts) == 1 and len(parts[0][1]) < 60:
            return parts[0][1]
        pad = " " * (indent + 4)
        return "\n" + "\n".join(pad + p for _, p in parts)

    def bytes_block(self, off, count, indent):
        raw = self.data[off:off + count]
        last = max(k for k, b in enumerate(raw) if b)
        pad = " " * (indent + 4)
        rows = []
        for k in range(0, last + 1, 16):
            chunk = raw[k:min(k + 16, last + 1)]
            if not any(chunk):
                continue
            hexes = ", ".join(f"0x{b:02x}" for b in chunk)
            tag = f"[{k}] = " if k and not any(raw[k - 16:k]) else ""
            rows.append(f"{pad}{tag}{hexes},")
        return "{\n" + "\n".join(rows) + "\n" + " " * indent + "}"

    def wrap(self, items, indent):
        line = "{ " + ", ".join(items) + " }"
        if len(line) + indent < 96 and "\n" not in line:
            return line
        pad = " " * (indent + 4)
        rows, cur = [], ""
        for it in items:
            if "\n" in it or cur and len(cur) + len(it) + indent > 92:
                rows.append(cur.rstrip())
                cur = ""
            cur += it + ", "
        rows.append(cur.rstrip())
        return "{\n" + "\n".join(pad + r for r in rows if r) + "\n" + " " * indent + "}"

    def members(self, rec, off, indent):
        """(name, text) pairs for the nonzero fields, anonymous members flattened."""
        out = []
        if rec.union:
            # The member that covers the union; a structure over a plain array.
            full = rec.size(self.types)
            pick = max(rec.fields, key=lambda f: (self.size(f), f.name is None))
            assert self.size(pick) == full, "a union member must cover the union"
            fields = [(pick, off)]
        else:
            fields, pos = [], off
            for f in rec.fields:
                fields.append((f, pos))
                pos += self.size(f)
        for f, pos in fields:
            if f.name is None:
                out += self.members(f.type, pos, indent)
                continue
            self.name = f.name
            v = self.value(f.type, f.dims, pos, indent)
            if v is not None:
                out.append((f.name, v, pos))
        return out

    def record(self, rec, off, indent):
        items = [f".{n} = {v}" for n, v, _ in self.members(rec, off, indent + 4)]
        if len(items) > 4 and sum("{" in it for it in items) > 4:
            pad = " " * (indent + 4)
            return "{\n" + "".join(f"{pad}{it},\n" for it in items) + " " * indent + "}"
        return self.wrap(items, indent)

    def top(self, decl, tname, off):
        rec = self.types[tname]
        lines = [f"{decl} = {{"]
        members = self.members(rec, off, 4)
        named = [m for m in members if not m[0].startswith("reserved_")]
        unnamed = [m for m in members if m[0].startswith("reserved_")]
        for name, v, pos in named:
            lines.append(f"    /* {self.base + pos:04X} */ .{name} = {v},")
        if unnamed:
            lines.append("")
            lines.append("    /* Bytes the port has not given a meaning yet. */")
            for name, v, pos in unnamed:
                lines.append(f"    .{name} = {v},")
        lines.append("};")
        return "\n".join(lines)


# ---------------------------------------------------------------- scenes

SCENE_OPS = {0x00: ("SCENE_ROOM", "room"), 0x02: ("SCENE_SPEAKER", 1),
             0x04: ("SCENE_ENTER", 0), 0x06: ("SCENE_PORTRAIT", 1),
             0x08: ("SCENE_WAIT", 0), 0x0a: ("SCENE_SUNSET", 0),
             0x0c: ("SCENE_CLOSEUP", 0), 0x0e: ("SCENE_REPORT", 0),
             0x10: ("SCENE_CHIEF", 0), 0x12: ("SCENE_FADE", "room"),
             0x14: ("SCENE_DARKEN", 0), 0x16: ("SCENE_CREDITS", 0),
             0xff: ("SCENE_END", 0)}
SCENE_ENTRIES = {0x128F: "the ending, 116FC at stage C8h",
                 0x12DB: "1A1F7 from stage 48", 0x12F8: "1A1F7 before stage 20",
                 0x12FB: "1119E", 0x1313: "11141", 0x1321: "11042",
                 0x134F: "1A1F7 before stage 24", 0x1370: "1A1F7 before stage 48"}


def scenes(raw, start):
    """The story-scene bytecode, one instruction per line (11707)."""
    lines, k = [], 0
    while k < len(raw):
        pos = start + k
        if pos in SCENE_ENTRIES:
            lines.append(f"    /* {pos:04X}: {SCENE_ENTRIES[pos]} */")
        op = raw[k]
        name, operands = SCENE_OPS.get(op, (None, 0))
        if name is None:
            lines.append(f"    /* {pos:04X} */ 0x{op:02x},")
            k += 1
            continue
        if operands == "room":
            room, count = raw[k + 1], raw[k + 2]
            cast = list(raw[k + 3:k + 3 + count])
            args = [str(room), str(count)] + [str(c) for c in cast]
            note = f"room {room}, cast " + (" ".join(map(str, cast)) or "none")
            n = 3 + count
        else:
            args = [str(b) for b in raw[k + 1:k + 1 + operands]]
            note = f"actor {args[0]}" if operands else ""
            n = 1 + operands
        text = ", ".join([name] + args) + ","
        lines.append(f"    /* {pos:04X} */ {text:<34}{'/* ' + note + ' */' if note else ''}".rstrip())
        k += n
    starts = set()
    k = 0
    while k < len(raw):
        starts.add(start + k)
        name, operands = SCENE_OPS.get(raw[k], (None, 0))
        k += (3 + raw[k + 2]) if operands == "room" else 1 + (operands or 0)
    for entry in SCENE_ENTRIES:
        assert entry in starts, f"scene entry {entry:04X} inside an instruction"
    return lines


# ---------------------------------------------------------------- files

HEADER = "/* Generated by tools/gen_tables.py from DNCDPRG.EXE (CD 3.7). Do not edit:\n" \
         "   rename fields in world.h or ds_layout.h and run the tool again. */\n"

# DosTables members that hold the CD directory. tables.c gives it as
# resource_files and movie_files; dos_image.c lays the names back out.
DIRECTORY = {"resource_names", "resource_offsets", "movie_offsets", "movie_names",
             "music_names", "effect_names", "frequency_name"}
RESOURCES, MOVIES = 0x31FF, 0x33A3   # the offset tables, 210 and 37 words


def layout(types, tname="DosTables", base=0x1261):
    """[(name, Field, DS offset)] for the named members of tname, the
    members of anonymous structures and every alternative of a union."""
    out = []

    def walk(rec, off):
        for f in rec.fields:
            if f.name is None:
                walk(f.type, off)
            else:
                out.append((f.name, f, base + off))
            if not rec.union:
                off += field_size(f, types)
    walk(types[tname], 0)
    return out


def spelling(f, name=None):
    assert isinstance(f.type, str), f"{f.name}: name the structure type in world.h"
    return f.type + " " + (name or f.name) + "".join(f"[{d}]" for d in f.dims)


def comments(text):
    """{member: comment} from a header: a block comment on the lines above a
    member, or one after it on the same line."""
    out, pending = {}, []
    lines = text.splitlines()
    k = 0
    while k < len(lines):
        line = lines[k].strip()
        if line.startswith("/*"):
            # Keep the indentation of the lines after the first, less the
            # member's own.
            indent = len(lines[k]) - len(lines[k].lstrip())
            block = [line]
            while "*/" not in block[-1]:
                k += 1
                block.append(lines[k][indent:].rstrip())
            pending = tuple(block)
            k += 1
            continue
        code, _, tail = line.partition("/*")
        if ";" in code and not code.startswith(("typedef", "}", "#", "_Static")):
            decl = code.split(";")[0]
            names = re.findall(r"(\w+)\s*(?:\[[^\]]*\])*\s*(?:,|$)", decl)
            note = pending or (("/* " + tail.strip(),) if tail else ())
            for n in names:
                out.setdefault(n, note)
        if line:
            pending = []
        k += 1
    return out


def words(ds, at, n):
    return [ds[at + 2 * k] | ds[at + 2 * k + 1] << 8 for k in range(n)]


def name_at(ds, a):
    return ds[a + 2:ds.index(0, a + 2)].decode("ascii")


def directory_tables(ds):
    """resource_files and movie_files, and the check that the names, their
    headers and the zero bytes between them are all the DOS regions hold."""
    res, mov = words(ds, RESOURCES, 210), words(ds, MOVIES, 37)
    image = bytearray(len(ds))
    for a in res + mov:
        end = ds.index(0, a + 2)
        image[a:end + 1] = ds[a:end + 1]
    for lo, hi in ((0x294F, 0x31FF), (0x33ED, 0x35A6), (0x36D1, 0x375C), (0x376B, 0x37DA)):
        assert image[lo:hi] == ds[lo:hi], f"directory bytes outside the entries at {lo:04X}"
    rows = ["const ResourceFile resource_files[210] = {"]
    for k, a in enumerate(res):
        rows.append(f"    /* {k:3} */ {{ {ds[a] | ds[a + 1] << 8:5}, {escape(name_at(ds, a).encode())} }},")
    rows += ["};", "", "const MovieFile movie_files[37] = {"]
    for k, a in enumerate(mov):
        rows.append(f"    /* {k:2} */ {{ 0x{ds[a]:02x}, {ds[a + 1]:2}, {escape(name_at(ds, a).encode())} }},")
    rows.append("};")
    return rows, res, mov


def interface_fields(types):
    """[(Field, member covering it in DosTables)] for the members of Interface."""
    out = []
    for f in types["Interface"].fields:
        if f.name is None:
            rec = f.type
            cover = max(rec.fields, key=lambda g: field_size(g, types)) if rec.union else rec.fields[0]
            assert cover.name, "an anonymous union of Interface needs a named member that covers it"
            out.append((f, cover.name))
        else:
            out.append((f, f.name))
    return out


def startup(types, ds):
    em = Emitter(types, ds, 0)
    places = {n: (f, at) for n, f, at in layout(types)}
    lines = [HEADER, "#include \"dos_image.h\"", "",
             "/* DS:0000. The game variables a save holds, as at startup. */",
             em.top("const World world_image", "World", 0), "",
             "/* The interface state as DOS loads it, from the DS addresses given. */",
             "const Interface ui_image = {"]
    for f, cover in interface_fields(types):
        lf, at = places[cover]
        if f.name is None:
            for name, v, pos in em.members(f.type, at, 4):
                lines.append(f"    /* {pos:04X} */ .{name} = {v},")
            continue
        assert (lf.type, lf.dims) == (f.type, f.dims), f"{f.name} differs from DosTables"
        em.name = f.name
        v = em.value(f.type, f.dims, at, 4)
        if v is not None:
            lines.append(f"    /* {at:04X} */ .{f.name} = {v},")
    lines += ["};", ""]
    return "\n".join(lines)


def const_members(types):
    inside = set()

    def names(rec):
        for f in rec.fields:
            if f.name:
                inside.add(f.name)
            if isinstance(f.type, Record):
                names(f.type)
    names(types["Interface"])
    return [(n, f, at) for n, f, at in layout(types)
            if n not in inside and n not in DIRECTORY and not n.startswith("reserved_")]


def tables(types, ds):
    em = Emitter(types, ds, 0)
    rows, _, _ = directory_tables(ds)
    out = [HEADER, "#include \"tables.h\"", "",
           "#ifdef _MSC_VER",
           "#pragma warning(disable: 4295) /* a literal that exactly fills its array is valid C */",
           "#endif", "",
           "/* DS:294F..37D9. The DUNE.DAT directory, found through the offset",
           "   tables at DS:31FF and DS:33A3. */"] + rows + [""]
    for n, f, at in const_members(types):
        em.name = n
        v = em.value(f.type, f.dims, at, 0) or ("{0}" if f.dims or f.type not in SCALARS else "0")
        out += [f"/* DS:{at:04X} */", f"{qualifier(n)}{spelling(f)} = {v};", ""]
    return "\n".join(out)


# Tables the game never writes but a probe does: tools/clock_probe.c insets
# the clock clip to compare clipping with DOS (check_clock.py).
PROBED = {"clock_clip"}


def qualifier(name):
    return "" if name in PROBED else "const "


def tables_header(types, notes):
    out = [HEADER, "#ifndef DUNE_TABLES_H", "#define DUNE_TABLES_H", "",
           "#include \"world.h\"", "",
           "/* The tables the DOS code never writes, each as it lies in DNCDPRG.EXE",
           "   (CD 3.7) at the DS address given. The interface state the code does",
           "   change is ui (world.h). dos_image.c puts them back together. */", "",
           "/* A DUNE.DAT member: the arena it needs in paragraphs, and its name. */",
           "typedef struct { uint16_t paragraphs; const char *name; } ResourceFile;",
           "/* A movie: flags, its frame period in ticks, and its name. */",
           "typedef struct { uint8_t flags, ticks; const char *name; } MovieFile;", "",
           "extern const ResourceFile resource_files[210]; /* DS:31FF */",
           "extern const MovieFile movie_files[37];        /* DS:33A3 */", ""]
    last = None
    for n, f, at in const_members(types):
        note = notes.get(n, ())
        decl = f"extern {qualifier(n)}{spelling(f)}; /* DS:{at:04X}"
        if note and (len(note) > 1 or not note[0].endswith("*/") or note is last):
            if note is not last:
                out += list(note)
            out.append(decl + " */")
        elif note:
            text = note[0][3:].rstrip(" */").strip()
            # Drop the address the layout comment starts with.
            text = re.sub(rf"^{at:04X}h?(:|,)?\s*", "", text, flags=re.I)
            out.append(decl + (f", {text} */" if text else " */"))
        else:
            out.append(decl + " */")
        last = note
    out += ["", "#endif", ""]
    return "\n".join(out)


def dos_image(types, ds):
    _, res, mov = directory_tables(ds)
    em = Emitter(types, ds, 0)
    pieces, gaps, state = [], [], []
    for f, cover in interface_fields(types):
        state.append(f"    STATE({cover}),")
    for n, f, at in const_members(types):
        pieces.append(f"    PUT({n}, {n}),")
    for n, f, at in layout(types):
        if n.startswith("reserved_") and any(ds[at:at + field_size(f, types)]):
            em.name = n
            gaps.append(f"static const {spelling(f)} = {em.value(f.type, f.dims, at, 0)};")
            pieces.append(f"    PUT({n}, {n}),")

    def table(name, offs, count):
        rows = [f"static const uint16_t {name}[{count}] = {{"]
        for k, a in enumerate(offs):
            rows.append(f"    /* {k:3} */ 0x{a:04x}, /* {name_at(ds, a) or '(none)'} */")
        return rows + ["};"]
    out = [HEADER, "#include <stddef.h>", "#include <string.h>", "",
           "#include \"dos_image.h\"", "#include \"ds_layout.h\"", "#include \"tables.h\"", "",
           "#ifdef _MSC_VER",
           "#pragma warning(disable: 4295) /* a literal that exactly fills its array is valid C */",
           "#endif", "",
           "/* DS:31FF and DS:33A3: where each directory entry starts. */"]
    out += table("resource_offsets", res, 210) + [""] + table("movie_offsets", mov, 37) + [""]
    out += ["/* Bytes the port has not given a meaning yet. */"] + gaps + [""]
    out += ["#define AT(field) (uint16_t)(sizeof(World) + offsetof(DosTables, field))",
            "#define PUT(field, object) { AT(field), &(object), sizeof(object) }",
            "static const struct { uint16_t at; const void *data; uint16_t size; } pieces[] = {"]
    out += pieces + ["};", "",
            "/* Where each member of Interface lies. */",
            "#define STATE(field) { AT(field), offsetof(Interface, field), sizeof(((Interface *)0)->field) }",
            "static const struct { uint16_t at, offset, size; } state[] = {"]
    out += state + ["};", "",
            "static void put_entry(uint8_t *ds, uint16_t at, const uint8_t header[2], const char *name)",
            "{",
            "    memcpy(ds + at, header, 2);",
            "    memcpy(ds + at + 2, name, strlen(name) + 1);",
            "}", "",
            "void dos_data_segment(uint8_t ds[0x3cbc], const World *variables, const Interface *interface)",
            "{",
            "    memset(ds, 0, 0x3cbc);",
            "    memcpy(ds, variables, sizeof *variables);",
            "    for (size_t i = 0; i < sizeof pieces / sizeof pieces[0]; ++i)",
            "        memcpy(ds + pieces[i].at, pieces[i].data, pieces[i].size);",
            "    for (size_t i = 0; i < sizeof state / sizeof state[0]; ++i)",
            "        memcpy(ds + state[i].at, (const uint8_t *)interface + state[i].offset, state[i].size);",
            "    for (size_t i = 0; i < 210; ++i) {",
            "        uint16_t p = resource_files[i].paragraphs;",
            "        put_entry(ds, resource_offsets[i], (const uint8_t[]){ (uint8_t)p, (uint8_t)(p >> 8) }, resource_files[i].name);",
            "    }",
            "    for (size_t i = 0; i < 37; ++i)",
            "        put_entry(ds, movie_offsets[i], (const uint8_t[]){ movie_files[i].flags, movie_files[i].ticks },",
            "                  movie_files[i].name);",
            "    memcpy(ds + sizeof(World) + offsetof(DosTables, resource_offsets), resource_offsets, sizeof resource_offsets);",
            "    memcpy(ds + sizeof(World) + offsetof(DosTables, movie_offsets), movie_offsets, sizeof movie_offsets);",
            "}", ""]
    return "\n".join(out)


def code_tables(types, exe):
    def cs(off, n):
        return exe[CS + off:CS + off + n]
    em = Emitter(types, cs(0, 0x1700), 0)
    hist = em.value("uint8_t", [0xA2], 0xAA, 0) or "{0}"
    scene = scenes(cs(0x128F, 0x103), 0x128F)
    credits = cs(0x165A, 34)
    words = [int.from_bytes(credits[k:k + 2], "little") for k in range(0, 34, 2)]
    out = [HEADER, "#include \"dos_image.h\"", "#include \"state.h\"", "",
           "/* CS:00AA. Startup code that runs once. The game then reuses the bytes",
           "   as the history buffer of 1A05E, up to 80 words and a zero terminator.",
           "   The first word is zero, so the history starts empty, but a save",
           "   keeps the bytes after it as DOS left them. */",
           f"const uint8_t story_history_image[0xa2] = {hist};", "",
           "/* CS:0337. The intro montage 1E594 steps through. */",
           em.top("const IntroScript intro_script_image", "IntroScript", 0x337), "",
           "/* CS:128F. The story-scene scripts 11707 reads. Each opcode is a byte",
           "   offset into the jump table at 11475. SCENE_ROOM and SCENE_FADE take",
           "   the room, the cast count and the cast; SCENE_SPEAKER and",
           "   SCENE_PORTRAIT an actor. */",
           "enum {",
           "    SCENE_ROOM=0x00, SCENE_SPEAKER=0x02, SCENE_ENTER=0x04, SCENE_PORTRAIT=0x06,",
           "    SCENE_WAIT=0x08, SCENE_SUNSET=0x0a, SCENE_CLOSEUP=0x0c, SCENE_REPORT=0x0e,",
           "    SCENE_CHIEF=0x10, SCENE_FADE=0x12, SCENE_DARKEN=0x14, SCENE_CREDITS=0x16,",
           "    SCENE_END=0xff",
           "};",
           "const uint8_t story_scenes[SCENES_END-SCENES_START] = {"] + scene + ["};", "",
           "/* CS:165A. The credit slides' callbacks (115C9), FFFFh last. */",
           "#define W(x) ((x) & 0xff), ((x) >> 8)",
           "const uint8_t credit_slides[34] = {",
           "    " + ", ".join(f"W(0x{w:04x})" for w in words[:6]) + ",",
           "    " + ", ".join(f"W(0x{w:04x})" for w in words[6:12]) + ",",
           "    " + ", ".join(f"W(0x{w:04x})" for w in words[12:]) + ",",
           "};", ""]
    return "\n".join(out)


def main():
    args = [a for a in sys.argv[1:] if a != "--check"]
    check = "--check" in sys.argv[1:]
    source = Path(args[0]) if args else ROOT / "data" / "DNCDPRG.EXE"
    exe = source.read_bytes()
    if sha256(exe).hexdigest() != DIGEST:
        raise SystemExit("Expected DNCDPRG.EXE from Dune CD 3.7")
    ds = exe[DS:DS + 0x3CBC]
    types = load_types()
    assert type_size("World", types) + type_size("DosTables", types) == 0x3CBC
    notes = comments((ROOT / "src" / "ds_layout.h").read_text())
    files = {"tables.h": tables_header(types, notes),
             "tables.c": tables(types, ds),
             "startup.c": startup(types, ds),
             "dos_image.c": dos_image(types, ds),
             "code_tables.c": code_tables(types, exe)}
    stale = []
    for name, text in files.items():
        path = ROOT / "src" / name
        old = path.read_text() if path.exists() else None
        if old != text:
            stale.append(name)
            if not check:
                path.write_text(text, newline="\n")
    if check and stale:
        raise SystemExit("Out of date, run tools/gen_tables.py: " + ", ".join(stale))
    print("up to date" if not stale else "wrote " + ", ".join(stale))


if __name__ == "__main__":
    main()
