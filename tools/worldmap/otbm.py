"""Squares of an OTBM map as text, and back.

A square reads from the ground up: `house=12 flags=pz,nologout 4526 1949(to=32000,32000,7) 2469(uid=9264)[3035(count=100)]`.
Item attributes are in parentheses and the contents of a container in brackets. `empty` is a square that holds nothing.

The bytes follow the order the map editor saves in, so a map that is built from text and saved again by the editor without
changes is the same file.
"""
import json
import re
import struct

BLOCK = 128  # squares on each side of a text file
COLUMN = 256  # squares on each side of an OTBM tile area; all floors of one such square are built together

ATTRIBUTES = {
    "aid": (4, "<H"), "uid": (5, "<H"), "text": (6, "text"), "desc": (7, "text"), "to": (8, "position"), "depot": (10, "<H"),
    "runes": (12, "B"), "door": (14, "B"), "count": (15, "B"), "duration": (16, "<I"), "decaying": (17, "B"),
    "written": (18, "<I"), "writer": (19, "text"), "sleeper": (20, "<I"), "sleepstart": (21, "<I"), "charges": (22, "<H"),
}
NAMES = {code: (name, kind) for name, (code, kind) in ATTRIBUTES.items()}
FLAGS = {"pz": 1, "bit2": 2, "nopvp": 4, "nologout": 8, "pvp": 16, "refresh": 32}
HEADER = {"description": 1, "monsters": 11, "houses": 13, "npcs": 23, "zones": 24}

MARKERS = re.compile(rb"[\xfd-\xff]")
ESCAPED = re.compile(rb"\xfd(.)", re.S)
TOKEN = re.compile(r'([a-z]+)=("(?:[^"\\]|\\.)*"|[\w,]+)|(\d+)|([()\[\] ])')
LINE = re.compile(r"^(\d+)(?:-(\d+))?,(\d+) (.+)$", re.M)

_BYTE = rb"(?:[^\xfd-\xff]|\xfd.)"
_NODE = rb"\xfe." + _BYTE + rb"*\xff"
for _ in range(6):  # containers inside containers
    _NODE = rb"\xfe." + _BYTE + rb"*(?:" + _NODE + rb")*\xff"
AREA_NODE = re.compile(rb"\xfe\x04(" + _BYTE + rb"*)", re.S)
TILE_NODE = re.compile(rb"\xfe([\x05\x0e])(" + _BYTE + _BYTE + rb")(" + _BYTE + rb"*(?:" + _NODE + rb")*)\xff", re.S)


class MapError(Exception):
    """Something in the map or its text that a person has to fix."""


def escape(data):
    return MARKERS.sub(lambda m: b"\xfd" + m.group(), data)


def quote(raw):
    return json.dumps(raw.decode("latin-1"), ensure_ascii=False)


def unquote(text):
    raw = json.loads(text).encode("latin-1")
    return struct.pack("<H", len(raw)) + raw


def position(text):
    return struct.pack("<HHB", *map(int, text.split(",")))


# ---- one square ----

def encode(content, ground):
    """Text of a square -> (bytes before its coordinates, bytes after them)."""
    if content == "empty":
        return b"\xfe\x05", b"\xff"
    tokens, at = [], 0
    while at < len(content):
        match = TOKEN.match(content, at)
        if not match:
            raise MapError(f"cannot read {content[at:at + 30]!r}")
        tokens.append(match.groups())
        at = match.end()
    tokens.append((None, None, None, ""))

    def item(i):
        number = int(tokens[i][2])
        body, inside, plain = struct.pack("<H", number), b"", True
        i += 1
        if tokens[i][3] == "(":
            i, plain = i + 1, False
            while tokens[i][3] != ")":
                key, value, _, mark = tokens[i]
                i += 1
                if mark == " ":
                    continue
                code, kind = ATTRIBUTES[key]
                if kind == "text":
                    data = unquote(value)
                else:
                    data = position(value) if kind == "position" else struct.pack(kind, int(value))
                body += bytes([code]) + data
            i += 1
        if tokens[i][3] == "[":
            i, plain = i + 1, False
            while tokens[i][3] != "]":
                if tokens[i][3] == " ":
                    i += 1
                    continue
                _, raw, _, i = item(i)
                inside += raw
            i += 1
        return number, b"\xfe\x06" + escape(body) + inside + b"\xff", plain, i

    kind, house, flags, items, zones, i = b"\xfe\x05", b"", b"", [], b"", 0
    try:
        while tokens[i][3] != "":
            key, value, number, mark = tokens[i]
            if mark == " ":
                i += 1
            elif key == "house":
                kind, house, i = b"\xfe\x0e", escape(struct.pack("<I", int(value))), i + 1
            elif key == "flags":
                flags, i = b"\x03" + escape(struct.pack("<I", sum(FLAGS[f] for f in value.split(",")))), i + 1
            elif key == "zone":
                ids = [int(n) for n in value.split(",")]
                zones, i = zones + b"\xfe\x13" + escape(struct.pack(f"<{len(ids) + 1}H", len(ids), *ids)) + b"\xff", i + 1
            elif number:
                number, raw, plain, i = item(i)
                # The editor keeps a plain ground item in the square itself instead of giving it a node.
                items.append(b"\x09" + escape(struct.pack("<H", number)) if not items and plain and number in ground else raw)
            else:
                raise MapError("misplaced " + (mark or f"{key}="))
    except (KeyError, ValueError, TypeError, IndexError, struct.error, RecursionError) as error:
        raise MapError(f"cannot read {content[:80]!r} ({error})") from None
    return kind, house + flags + b"".join(items) + zones + b"\xff"


def _properties(data, i):
    """Bytes of a node before its children, without escapes, and where they end."""
    start = i
    while data[i] < 0xFE:
        i += 2 if data[i] == 0xFD else 1
    raw = data[start:i]
    return (ESCAPED.sub(rb"\1", raw) if b"\xfd" in raw else raw), i


def _item_text(data, i):
    raw, i = _properties(data, i + 2)
    text, at, attributes = str(raw[0] | raw[1] << 8), 2, []
    while at < len(raw):
        if raw[at] not in NAMES:
            raise MapError(f"item {text} has the unknown attribute {raw[at]}")
        name, kind = NAMES[raw[at]]
        at += 1
        if kind == "text":
            size = raw[at] | raw[at + 1] << 8
            value, at = quote(raw[at + 2:at + 2 + size]), at + 2 + size
        elif kind == "position":
            value, at = "%d,%d,%d" % struct.unpack_from("<HHB", raw, at), at + 5
        else:
            value, at = struct.unpack_from(kind, raw, at)[0], at + struct.calcsize(kind)
        attributes.append(f"{name}={value}")
    if attributes:
        text += "(" + " ".join(attributes) + ")"
    inside = []
    while data[i] == 0xFE:
        child, i = _item_text(data, i)
        inside.append(child)
    return text + ("[" + " ".join(inside) + "]" if inside else ""), i + 1


def decode(kind, body):
    """Bytes of a square after its coordinates -> text."""
    data = body + b"\xff"
    raw, i = _properties(data, 0)
    words, items, zones, at = [], [], [], 0
    if kind == b"\x0e":
        words.append(f"house={struct.unpack_from('<I', raw)[0]}")
        at = 4
    while at < len(raw):
        if raw[at] == 3:
            flags = struct.unpack_from("<I", raw, at + 1)[0]
            if flags >= 64:
                raise MapError(f"unknown square flags {flags}")
            if flags:
                words.append("flags=" + ",".join(name for name, bit in FLAGS.items() if flags & bit))
            at += 5
        elif raw[at] == 9:
            items.append(str(raw[at + 1] | raw[at + 2] << 8))
            at += 3
        else:
            raise MapError(f"unknown square attribute {raw[at]}")
    while data[i] == 0xFE:
        if data[i + 1] == 6:
            text, i = _item_text(data, i)
            items.append(text)
        elif data[i + 1] == 19:
            ids, i = _properties(data, i + 2)
            i += 1
            zones.append("zone=" + ",".join(map(str, struct.unpack(f"<{len(ids) // 2 - 1}H", ids[2:]))))
        else:
            raise MapError(f"unknown node {data[i + 1]} in a square")
    return " ".join(words + zones + items) or "empty"


# ---- a text file of 128x128 squares ----

def block_path(x, y, z, kind="map"):
    """One folder for every place, with a file for every floor."""
    return f"map/{x & -BLOCK:05}-{y & -BLOCK:05}/{z:02}.{kind}"


def block_origin(path):
    folder, name = path.split("/")[-2:]
    x, y = folder.split("-")
    return int(x), int(y), int(name.split(".")[0])


def title(kind, path):
    return "# %s %d,%d,%d size %d" % (kind, *block_origin(path), BLOCK)


def lines(text, path):
    """Yield (first x, last x, y, content) of a block; complains about every line that is something else."""
    if not text:
        return
    head, _, body = text.partition("\n")
    if head != title("area", path):
        raise MapError(f"{path}: the first line must be {title('area', path)!r}")
    found = LINE.findall(body)
    if len(found) != body.count("\n") or body and not body.endswith("\n"):
        for number, line in enumerate(body.split("\n")[:-1] or [body], 2):
            if not LINE.fullmatch(line):
                raise MapError(f"{path}:{number}: cannot read {line[:80]!r}")
        raise MapError(f"{path}: the last line needs a line break")
    left, top, _ = block_origin(path)
    for first, last, y, content in found:
        first, y = int(first), int(y)
        last = int(last) if last else first
        if not (left <= first <= last < left + BLOCK and top <= y < top + BLOCK):
            raise MapError(f"{path}: {first}-{last},{y} is outside this file")
        yield first, last, y, content


def parse(text, path):
    """Block text -> {(y, x): content}."""
    squares = {}
    for first, last, y, content in lines(text, path):
        for x in range(first, last + 1):
            if (y, x) in squares:
                raise MapError(f"{path}: {x},{y} appears twice")
            squares[y, x] = content
    return squares


def render(squares, path):
    """{(y, x): content} -> block text; neighbours with the same content share a line."""
    if not squares:
        return ""
    out, run = [title("area", path)], None
    for (y, x), content in sorted(squares.items()):
        if run and run[2] == y and run[1] == x - 1 and run[3] == content:
            run[1] = x
            continue
        if run:
            out.append(_line(*run))
        run = [x, x, y, content]
    return "\n".join(out + [_line(*run)]) + "\n"


def _line(first, last, y, content):
    return f"{first}-{last},{y} {content}" if last > first else f"{first},{y} {content}"


# ---- all floors of 256x256 squares ----

def tree_order(x, y):
    """Place of a column, or of a 4x4 group in it, in the quadtree of the map editor."""
    key = 0
    for shift in range(14, 0, -2):
        key = key << 4 | (y >> shift & 3) << 2 | (x >> shift & 3)
    return key


_XY = [escape(bytes((p & 255, p >> 8))) for p in range(65536)]
_LEAF = {key: rank for rank, key in enumerate(sorted(tree_order(x, y) for y in range(0, 256, 4) for x in range(0, 256, 4)))}
# 4x4 group, floor, x, y: seventeen places per group and floor, the first one for the header of its tile area.
_SLOT = [_LEAF[tree_order(p & 252, p >> 8 & 252)] * 272 + (p & 3) * 4 + (p >> 8 & 3) + 1 for p in range(65536)]


def pack_column(column, blocks, ground):
    """{path: text} of one column -> its tile areas."""
    cells, known, groups = [None] * (4096 * 272), {}, set()
    for path, text in blocks.items():
        floor = block_origin(path)[2] * 17
        for first, last, y, content in lines(text, path):
            square = known.get(content)
            if square is None:
                try:
                    square = known[content] = encode(content, ground)
                except MapError as error:
                    raise MapError(f"{path}: {first},{y}: {error}") from None
            kind, body = square
            row = (y & 255) << 8
            for p in range(row + (first & 255), row + (last & 255) + 1):
                slot = _SLOT[p] + floor
                if cells[slot] is not None:
                    raise MapError(f"{path}: {first + p - row - (first & 255)},{y} appears twice")
                cells[slot] = kind + _XY[p] + body
                groups.add(slot // 17)
    if not groups:  # every block is empty, so there is no tile area to close
        return b""
    floor = -1
    for group in sorted(groups):
        if group % 16 != floor:
            close = b"" if floor < 0 else b"\xff"
            floor = group % 16
            cells[group * 17] = close + b"\xfe\x04" + escape(struct.pack("<HHB", *column, floor))
    return b"".join(filter(None, cells)) + b"\xff"


def unpack_column(column, data):
    """Tile areas of one column -> {path: text}."""
    floors, known, same, at = {}, {}, {}, 0
    floor = None
    coordinates = _coordinates()

    def enter(at):
        """Read the headers of one or more tile areas; returns where the next square starts."""
        nonlocal floor
        while True:
            head = AREA_NODE.match(data, at)
            if not head:
                raise MapError(f"damaged tile area near {column}")
            x, y, z = struct.unpack("<HHB", ESCAPED.sub(rb"\1", head.group(1)))
            if (x, y) != column:
                raise MapError(f"tile area {x},{y} inside column {column}")
            if z not in floors:
                floors[z] = [None] * 65536
            floor, at = floors[z], head.end()
            if data[at:at + 3] != b"\xff\xfe\x04":
                return at
            at += 1

    at = enter(0)
    for match in TILE_NODE.finditer(data, at):
        if match.start() != at:
            if data[at] != 0xFF or enter(at + 1) != match.start():
                raise MapError(f"damaged square near {column}")
        kind, xy, body = match.groups()
        content = known.get((kind, body))
        if content is None:
            text = decode(kind, body)
            content = known[kind, body] = same.setdefault(text, text)
        floor[coordinates[xy]] = content
        at = match.end()
    if data[at:] != b"\xff":
        raise MapError(f"damaged tile area at the end of {column}")

    blocks = {}
    for z, grid in floors.items():
        for top in range(0, COLUMN, BLOCK):
            for left in range(0, COLUMN, BLOCK):
                path = block_path(column[0] + left, column[1] + top, z)
                out = []
                for y in range(top, top + BLOCK):
                    row = grid[y << 8 | left:(y << 8 | left) + BLOCK]
                    x = 0
                    while x < BLOCK:
                        content, first = row[x], x
                        while x < BLOCK and row[x] is content:
                            x += 1
                        if content is not None:
                            out.append(_line(column[0] + left + first, column[0] + left + x - 1, column[1] + y, content))
                if out:
                    blocks[path] = "\n".join([title("area", path), *out]) + "\n"
    return blocks


def _coordinates(table={}):
    if not table:
        table.update({raw: p for p, raw in enumerate(_XY)})
    return table


# ---- a whole file ----

def split(data):
    """Map bytes -> (header, {column: [(start, end)]}, trailer) without reading a single square."""
    _, at = _properties(data, 6)
    if data[4:6] != b"\xfe\x00" or data[at:at + 2] != b"\xfe\x02":
        raise MapError("this is not an OTBM map")
    _, first = _properties(data, at + 2)
    columns, start, previous = {}, first, first
    if data[first:first + 2] == b"\xfe\x04":
        while True:
            head = AREA_NODE.match(data, start)
            column = struct.unpack_from("<HH", ESCAPED.sub(rb"\1", head.group(1)))
            here = re.escape(escape(struct.pack("<HH", *column)))
            following = re.compile(rb"\xff\xfe(?:\x04(?!" + here + rb")|[\x0c\x0f])", re.S).search(data, start)
            if not following:
                raise MapError("the map has no towns")
            end = following.start() + 1
            columns.setdefault(column, []).append((start, end))
            start = end
            if data[end + 1] != 4:
                break
    return data[:first], columns, data[start:]


def world_text(header, trailer):
    """Header, towns and waypoints -> the text of world.txt."""
    root, at = _properties(header + b"\xfe", 6)
    version, width, height, major, minor = struct.unpack_from("<IHHII", root)
    out = [f"magic {header[:4].hex()}", f"version {version}", f"size {width},{height}", f"items {major},{minor}"]
    raw, _ = _properties(header + b"\xfe", at + 2)
    names, at = {code: name for name, code in HEADER.items()}, 0
    while at < len(raw):
        size = struct.unpack_from("<H", raw, at + 1)[0]
        if raw[at] not in names:
            raise MapError(f"unknown map attribute {raw[at]}")
        out.append(f"{names[raw[at]]} {quote(raw[at + 3:at + 3 + size])}")
        at += 3 + size
    at = 0
    while trailer[at:at + 1] == b"\xfe":
        kind = trailer[at + 1]
        _, at = _properties(trailer, at + 2)
        while trailer[at] == 0xFE:
            raw, at = _properties(trailer, at + 2)
            number, raw = (f" {struct.unpack_from('<I', raw)[0]}", raw[4:]) if kind == 12 else ("", raw)
            size = struct.unpack_from("<H", raw)[0]
            place = "%d,%d,%d" % struct.unpack_from("<HHB", raw, 2 + size)
            out.append(f"{'town' if kind == 12 else 'waypoint'}{number} {place} {quote(raw[2:2 + size])}")
            at += 1
        at += 1
    return "\n".join(out) + "\n"


def _too_new_or_old(word, rest):
    """Whether the server refuses a map with this line in its header."""
    return word == "version" and int(rest) > 5 or word == "items" and int(rest.split(",")[0]) < 3


def world_bytes(text):
    """Text of world.txt -> (header, trailer)."""
    facts, attributes, towns, waypoints = {}, b"", b"", b""
    for number, line in enumerate(text.rstrip("\n").split("\n"), 1):
        try:
            word, rest = line.split(" ", 1)
            if word in HEADER:
                attributes += bytes([HEADER[word]]) + unquote(rest)
            elif word == "town":
                town, place, name = rest.split(" ", 2)
                towns += b"\xfe\x0d" + escape(struct.pack("<I", int(town)) + unquote(name) + position(place)) + b"\xff"
            elif word == "waypoint":
                place, name = rest.split(" ", 1)
                waypoints += b"\xfe\x10" + escape(unquote(name) + position(place)) + b"\xff"
            elif word in ("magic", "version", "size", "items"):
                if _too_new_or_old(word, rest):
                    raise MapError(f"map/world.txt:{number}: the server does not open a map with {line[:80]!r}")
                facts[word] = rest
            else:
                raise ValueError(word)
        except (ValueError, struct.error):
            raise MapError(f"map/world.txt:{number}: cannot read {line[:80]!r}") from None
    try:
        numbers = [int(n) for key in ("version", "size", "items") for n in facts[key].split(",")]
        header = bytes.fromhex(facts["magic"]) + b"\xfe\x00" + escape(struct.pack("<IHHII", *numbers))
    except (KeyError, ValueError, struct.error) as error:
        raise MapError(f"map/world.txt: magic, version, size or items is missing or wrong ({error})") from None
    return header + b"\xfe\x02" + escape(attributes), b"\xfe\x0c" + towns + b"\xff\xfe\x0f" + waypoints + b"\xff\xff\xff"
