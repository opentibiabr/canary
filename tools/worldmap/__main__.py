"""The world map as text. Run `python tools/worldmap --help`; the guide is docs/maps/world-source.md."""
import argparse
from collections import Counter
from datetime import datetime
import hashlib
import html
import mmap
import os
from pathlib import Path
import re
import stat
import struct
import subprocess
import sys
import zlib

sys.path.insert(0, str(Path(__file__).resolve().parent))
import otbm
from merge import merge, merge_lines
from otbm import MapError
from repository import AREAS, HEADER, TEXT, WORLD, Repository, file_digest, in_place, place_names

MAP = "otservbr.otbm"
HOUSES, ZONES = "otservbr-house.xml", "otservbr-zones.xml"  # the editor saves these two as well, and Git keeps them as they are
RECIPE = "2"  # change it when the same text must give other bytes
ASIDE = ".before-build"
LOG = "otservbr-changes.log"
CONFLICT = ".conflict"
COMMAND = "python tools/worldmap"
EVERY_CHANGE = "list every change"
WHOLE = 500  # a commit with more files wrote the world, it did not edit it
EMPTY = "4b825dc642cb6eb9a060e54bf8d69288fbee4904"  # Git's name for a revision without files


def digest(data):
    return hashlib.sha256(data).hexdigest()


# ---- built files ----

def stamp(path):
    facts = path.stat()
    return [facts.st_size, facts.st_mtime_ns]


def saved_since(repo, state, name):
    """What identifies a built file that somebody saved after the last build or import; None when nobody did."""
    path, known = repo.world / name, state["outputs"].get(name)
    if not known or not path.exists() or stamp(path) == known[:2]:
        return None
    now = [*stamp(path), file_digest(path)]
    if now[2] != known[2]:
        return now
    state["outputs"][name] = now
    return None


def make_room(repo, state, name, discard):
    """A build never destroys work: edits have to be imported, and a file it did not make is set aside."""
    path = repo.world / name
    if not path.exists() or discard:
        return
    if name in state.get("conflicts", ()) and not saved_since(repo, state, name):
        kept = next(free for number in ("", *range(2, 1000)) if not (free := path.with_name(f"{name}{CONFLICT}{number}")).exists())
        os.replace(path, kept)
        print(f"{name} had edits that conflicted with the text; the file the editor saved is now {kept.name}")
    elif name not in state["outputs"]:
        aside = path.with_name(name + ASIDE)
        if aside.exists():
            raise MapError(f"{name} and {aside.name} were both there before the first build; move or delete one of them")
        os.replace(path, aside)
        print(f"{name} was not built from the text; it is now {aside.name}")
    elif saved_since(repo, state, name):
        raise MapError(f"{name} was saved after the last build. Run `{COMMAND} import` to keep those edits, "
                       f"or `{COMMAND} build --discard` to throw them away. If the server downloaded this file, or it is another map, "
                       "use --discard: an import would undo what is newer in the text")


def part(files):
    """The files the build reads. The names of the areas are only for people."""
    return {path: number for path, number in files.items() if path != AREAS}


def by_column(files):
    columns = {}
    for path, number in files.items():
        if path.endswith(".map"):
            x, y, _ = otbm.block_origin(path)
            columns.setdefault((x & -otbm.COLUMN, y & -otbm.COLUMN), {})[path] = number
    return columns


def build(repo, discard=False):
    repo.refuse_conflicts()
    state = repo.state() or {"files": {}, "columns": {}, "outputs": {}}
    files = repo.files()
    hidden = [] if repo.git else sorted(repo.areas(files).keys() - {path.split("/")[1] for path in files})
    if hidden:  # with Git the hidden text comes from there
        raise MapError(f"{TEXT} lacks {len(hidden)} of the places in areas.txt, such as {hidden[0]}, and without Git nothing can bring "
                       "them back. Run `git sparse-checkout disable` in the clone that this folder was copied from, and copy it again")
    recipe, text = digest(f"{RECIPE} {sorted(repo.items()['ground'])}".encode()), part(files)
    if not text:
        raise MapError(f"{TEXT} has no map; is this an old branch?")
    same = text == state["files"] and state.get("recipe") == recipe and MAP in state["outputs"] and (repo.world / MAP).exists()
    if discard or not same or saved_since(repo, state, MAP):
        make_room(repo, state, MAP, discard)
        target = repo.world / MAP
        # What the lines above accepted, and not the disk again: an editor may save while they look at the file.
        before = None
        if target.exists():
            before = stamp(target) if discard else state["outputs"][MAP][:2]
        build_map(repo, text, state, recipe, before)
        state.update(recipe=recipe, conflicts=[], files=text)
        print(f"{MAP}: {state['outputs'][MAP][0]:,} bytes, SHA-256 {state['outputs'][MAP][2]}")
    else:
        print("The built map already matches the text.")
    if repo.git:
        state["lists"] = {name: repo.store_text(content) for name, content in lists(repo).items()}
    repo.save_state(state)
    repo.prune()


def build_map(repo, files, state, recipe, before):
    target = repo.world / MAP
    if HEADER not in files:
        raise MapError(f"{HEADER} is missing")
    header, trailer = otbm.world_bytes(repo.texts({HEADER: files[HEADER]})[HEADER])
    ground = repo.items()["ground"]
    columns = [(column, blocks, "columns/" + digest((recipe + "".join(f"\n{path} {number}" for path, number in sorted(blocks.items()))).encode()))
               for column, blocks in sorted(by_column(files).items(), key=lambda entry: otbm.tree_order(*entry[0]))]
    missing = sum(not (repo.cache / name).exists() for _, _, name in columns)
    if missing:
        print(f"Building {missing} of {len(columns)} map columns" + (", about a minute" if missing > 50 else ""), flush=True)
    whole, hashes = hashlib.sha256(header), {}
    temporary = target.with_name(f"{MAP}.{os.getpid()}.tmp")
    try:
        with open(temporary, "wb") as out:
            out.write(header)
            for column, blocks, name in columns:
                data = repo.cached(name, lambda column=column, blocks=blocks: otbm.pack_column(column, repo.texts(blocks), ground))
                out.write(data)
                whole.update(data)
                hashes["%d,%d" % column] = digest(data)
            out.write(trailer)
            whole.update(trailer)
        if (stamp(target) if target.exists() else None) != before:
            raise MapError(f"{MAP} was saved while the build was running, and was not replaced; run the build again")
        new = {"files": files, "columns": hashes, "outputs": {MAP: [*stamp(temporary), whole.hexdigest()]}, "recipe": recipe, "conflicts": []}
        both = {**state, "next": new}
        repo.save_state(both)  # in case this is stopped before the state below is saved
        if (stamp(target) if target.exists() else None) != before:  # looked at again, because an editor may have saved it in the meantime
            repo.undo_state(both, state)
            raise MapError(f"{MAP} was saved while the build was running, and was not replaced; run the build again")
        try:
            os.replace(temporary, target)
        except OSError:  # the old map stays, such as on Windows when a program has it open
            repo.undo_state(both, state)
            raise
    finally:
        temporary.unlink(missing_ok=True)
    state.pop("next", None)
    state["columns"] = hashes
    state["outputs"][MAP] = new["outputs"][MAP]  # not read again from the disk, where an editor may have saved the map since


# ---- from the editor back to text ----

def lists(repo, revision=None):
    """{name: text} of the houses and the zones, in a revision or on disk."""
    found = {}
    for name in (HOUSES, ZONES):
        try:
            data = repo.run("show", f"{revision}:{WORLD}/{name}") if revision else (repo.world / name).read_bytes()
            found[name] = data.decode().replace("\r\n", "\n")
        except (subprocess.CalledProcessError, FileNotFoundError):
            found[name] = ""
    return found


def houses(text):
    """{house id: {attribute: value}}."""
    found = (dict(re.findall(r'(\w+)="([^"]*)"', tag)) for tag in re.findall(r"<house\b[^>]*>", text))
    return {facts["houseid"]: {key: html.unescape(value) for key, value in facts.items()} for facts in found}


def keep_house_sizes(repo):
    """The editor counts the size of every house again when it saves, and its versions do not count alike. The size sets the price,
    so a house without changed squares keeps the one it has in the last commit."""
    text, before = lists(repo)[HOUSES], lists(repo, "HEAD")[HOUSES]
    if text == before:
        return
    known, kept = houses(before), []
    touched = {number for path, sides in changed_texts(repo, "HEAD").items() if path.endswith(".map")
               for _, *both in differences(path, *sides) for side in both for number in re.findall(r"^house=(\d+)", side or "")}

    def house(match):
        number = re.search(r'\bhouseid="(\d+)"', match.group()).group(1)
        size = known.get(number, {}).get("size")
        if size is None or number in touched:
            return match.group()
        tag = re.sub(r'\bsize="\d+"', f'size="{size}"', match.group())
        kept.extend([number] * (tag != match.group()))
        return tag

    text = re.sub(r"<house\b[^>]*>", house, text)
    if kept:
        (repo.world / HOUSES).write_text(text, encoding="utf-8", newline="\n")
        print(f"{len(kept):,} houses without changed squares keep the size they had; the editor had counted them again.")


class MapFile:
    def __init__(self, path):
        self.stream = open(path, "rb")
        self.data = mmap.mmap(self.stream.fileno(), 0, access=mmap.ACCESS_READ)
        header, self.columns, trailer = otbm.split(self.data)
        self.header = otbm.world_text(header, trailer)

    def column(self, column):
        return b"".join(self.data[start:end] for start, end in self.columns.get(column, ()))

    def blocks(self, column):
        return otbm.unpack_column(column, self.column(column)) if column in self.columns else {}

    def close(self):
        self.data.close()
        self.stream.close()


def map_changes(new, base_hashes, base_blocks, base_header):
    """({path: (base text, new text)} of the blocks that differ, {column: hash} of the new map)."""
    changes, hashes = {}, {column: digest(new.column(column)) for column in new.columns}
    changed = [column for column in sorted(base_hashes.keys() | hashes.keys()) if hashes.get(column) != base_hashes.get(column)]
    if len(changed) > 10:
        print(f"Reading {len(changed)} changed map columns", flush=True)
    for column in changed:
        before, after = base_blocks(column), new.blocks(column)
        for path in before.keys() | after.keys():
            if before.get(path) != after.get(path):
                changes[path] = before.get(path, ""), after.get(path, "")
    # Every editor signs the description and names the creature files after its own map; that is not a change to the world.
    signed = tuple(word + " " for word in otbm.HEADER)
    signature = [line for line in base_header.split("\n") if line.startswith(signed)]
    rest = [line for line in new.header.rstrip("\n").split("\n") if not line.startswith(signed)]
    header = "\n".join(rest[:4] + signature + rest[4:]) + "\n"
    if header != base_header:
        changes[HEADER] = base_header, header
    return changes, hashes


def apply(repo, changes, names):
    """Merge changes into the working tree; returns the conflicts."""
    repo.refuse_conflicts()
    files = repo.files()
    ours = repo.texts({path: files[path] for path in changes if path in files})
    merged, conflicts = {}, []
    for path, (base, theirs) in changes.items():
        mine = ours.get(path, "")
        text, found = merge(path, base, mine, theirs, names)
        conflicts += [f"{path}: {line}" for line in found]
        if text != mine:
            merged[path] = text
    repo.write(merged)
    return conflicts


def import_saved(repo, limit=40):
    """Edits saved over the built files -> text. Only what differs from the last build counts, so newer text stays."""
    state = repo.state()
    if not state:
        raise MapError(f"nothing was built here yet. Run `{COMMAND} build`, edit that map, then import")
    if "next" in state:
        raise MapError(f"the last build was stopped near its end and {MAP} was saved after that, so nobody knows which text it came from. Copy "
                       f"it elsewhere, run `{COMMAND} build --discard` on the commit you started from, and import the copy with --from and the "
                       "built file as --base")
    repo.files()  # the server may have built the map from text that Git does not have yet
    saved = {name: now for name in state["outputs"] if (now := saved_since(repo, state, name))}
    changes = {}
    if MAP in saved:
        new, columns = MapFile(repo.world / MAP), by_column(state["files"])
        hashes = {tuple(map(int, key.split(","))): value for key, value in state["columns"].items()}
        changes, hashes = map_changes(new, hashes, lambda column: repo.texts(columns.get(column, {})),
                                      repo.texts({HEADER: state["files"][HEADER]})[HEADER])
        new.close()
        state["columns"] = {"%d,%d" % column: value for column, value in hashes.items()}
    if any(stamp(repo.world / name) != now[:2] for name, now in saved.items()):
        raise MapError("the map was saved again while the import was reading it; run the import again")
    conflicts = apply(repo, changes, ("text", "editor"))
    for path, (_, theirs) in changes.items():
        if theirs:
            state["files"][path] = repo.store_text(theirs)
        else:
            state["files"].pop(path, None)
    state["outputs"].update(saved)
    if conflicts:  # the next build keeps the saved files, in case the choice was wrong
        state["conflicts"] = sorted({*state.get("conflicts", ()), *saved})
    else:
        keep_house_sizes(repo)
    for name in (HOUSES, ZONES):  # with other line breaks and nothing else Git for Windows calls a file modified until it is added again
        if not repo.run("diff", "--numstat", "--", f"{WORLD}/{name}"):
            repo.run("add", "--", f"{WORLD}/{name}")
    try:
        before = repo.texts(state["lists"])
    except (KeyError, MapError):  # an older build, or Git cleaned up what it had then
        before = lists(repo, "HEAD")
    after = lists(repo)
    changes.update({name: (before[name], text) for name, text in after.items() if text != before[name]})
    state["lists"] = {name: repo.store_text(text) for name, text in after.items()}
    repo.save_state(state)
    report(repo, changes, limit, source=", ".join([*saved, *(changes.keys() & {HOUSES, ZONES})]))
    return conflicts


def import_other(repo, new, base, limit):
    """The difference between two other files, such as two releases of a public map -> text."""
    one, two = MapFile(base), MapFile(new)
    changes, _ = map_changes(two, {column: digest(one.column(column)) for column in one.columns}, one.blocks, one.header)
    one.close()
    two.close()
    conflicts = apply(repo, changes, ("text", "file"))
    report(repo, changes, limit, source=f"{new}, changes since {base}")
    return conflicts


# ---- looking at it ----

def place(path, key):
    return f"{key[1]},{key[0]},{otbm.block_origin(path)[2]}"


def label(path, areas):
    """What people call the place of a file, for the end of a line."""
    names = areas.get(path.split("/")[1])
    return f" ({names})" if names else ""


def differences(path, before, after):
    """Yield (key, old, new) of the squares that differ."""
    old, new = otbm.parse(before, path), otbm.parse(after, path)
    for key in sorted(old.keys() | new.keys()):
        if old.get(key) != new.get(key):
            yield key, old.get(key), new.get(key)


def named(content, names):
    """Square text with the item names next to the ids."""
    def item(match):
        name = match.group(1) and names.get(int(match.group(1)))
        return f"{match.group()}:{name.replace(' ', '-')}" if name else match.group()
    return re.sub(r'"(?:[^"\\]|\\.)*"|[a-z]+=[\w,]+|(\d+)', item, content)


def pieces(content):
    """The flags, the house and the items of a square, every item with its attributes and contents."""
    depth, start, found = 0, 0, []
    for match in re.finditer(r'"(?:[^"\\]|\\.)*"|[()\[\] ]', content + " "):
        sign = match.group()
        depth += (sign in "([") - (sign in ")]")
        if sign == " " and not depth:
            found.append(content[start:match.start()])
            start = match.end()
    return [piece for piece in found if piece not in ("", "empty")]


def square_events(path, before, after, names, balance, inside):
    """Yield (x, y, what left and what came) for every square that differs; `balance` counts the items."""
    for (y, x), *sides in differences(path, before, after):
        if not inside(x, y):
            continue
        for side, sign in zip(sides, (-1, 1)):
            for number, _ in content_items(side or ""):
                balance[f"{names.get(number) or 'item'} ({number})"] += sign
        if None in sides:
            yield x, y, f"{'+' if sides[0] is None else '-'} square {named(sides[0] or sides[1], names)}"
            continue
        old, new = (Counter(pieces(side)) for side in sides)
        changed = [" ".join([sign, *(named(piece, names) for piece in more.elements())]) for sign, more in (("-", old - new), ("+", new - old)) if more]
        yield x, y, "  ".join(changed) or "other order: " + named(sides[1], names)


def house_events(before, after):
    """Yield (entry, what changed) for every house that differs."""
    old, new = houses(before), houses(after)
    for number in sorted(old.keys() | new.keys(), key=int):
        sides = old.get(number, {}), new.get(number, {})
        if sides[0] != sides[1]:
            facts = sides[1] or sides[0]
            changed = [[sign, *(f"{key}={value}" for key, value in side.items() if other.get(key) != value)]
                       for sign, side, other in (("-", *sides), ("+", *reversed(sides)))]
            yield [int(facts.get(f"entry{axis}", 0)) for axis in "xyz"], "  ".join(
                [f"house {number} {facts.get('name', '')}", *(" ".join(words) for words in changed if len(words) > 1)])


def described(repo, changes, count, balance, inside=lambda x, y: True, wanted=lambda path: True):
    """Yield what left (-) and what came (+), place by place and with item names. Equal neighbours share a line."""
    names, areas, shown = repo.item_names(), repo.areas(), ""
    for path in sorted(changes):
        if path == HOUSES:
            found = [f"  {x},{y},{z}  {line}" for (x, y, z), line in house_events(*changes[path]) if inside(x, y) and wanted(otbm.block_path(x, y, z))]
            count["houses"] += len(found)
            count["files"] += bool(found)
            yield from [path, *found] if found else []
            continue
        if path in (HEADER, AREAS, ZONES):
            count["files"] += 1
            yield path
            old, new = (Counter(text.split("\n")) for text in changes[path])
            yield from (f"  {sign} {line.strip()}" for sign, more in (("-", old - new), ("+", new - old)) for line in more)
            continue
        floor, runs = otbm.block_origin(path)[2], []
        for x, y, line in square_events(path, *changes[path], names, balance, inside):
            count["squares"] += 1
            if runs and runs[-1][1:] == [x - 1, y, line]:
                runs[-1][1] = x
            else:
                runs.append([x, x, y, line])
        count["files"] += bool(runs)
        if runs and shown != (folder := path.split("/")[1]):
            yield folder + label(path, areas)
            shown = folder
        for first, last, y, line in runs:
            yield f"  {first}{f'-{last}' if last > first else ''},{y},{floor}  {line}"


def totals(count, balance):
    """What the world has more and less of, and how much changed."""
    found = sorted(((number, name) for name, number in balance.items() if number), key=lambda entry: (-abs(entry[0]), entry[1]))
    if found:
        yield "Items: " + ", ".join(f"{number:+,} {name}" for number, name in found[:15]) + (f" and {len(found) - 15:,} more" if len(found) > 15 else "")
    changed = ", ".join(f"{count[what]:,} {what}" for what in ("squares", "houses") if count[what])
    yield f"Changes: {changed or 'names'} in {count['files']:,} files."


def report(repo, changes, limit=40, source=None):
    """Print what changed. An import names its source, and then the log gets every line, also those that do not fit here."""
    if not changes:
        print("No changes.")
        return
    count, balance, number = Counter(), Counter(), 0
    with open(repo.world / LOG if source else os.devnull, "a", encoding="utf-8") as log:
        if source:
            who, branch = repo.run("config", "--get", "--default", "somebody", "user.name"), repo.run("branch", "--show-current")
            log.write(f"=== {datetime.now():%Y-%m-%d %H:%M:%S} {who.decode().strip()} on {branch.decode().strip() or 'no branch'}: import of {source}\n")
        for number, line in enumerate(described(repo, changes, count, balance), 1):
            log.write(line + "\n")
            if number <= limit:
                print(line)
        if number > limit:
            print(f"  ... and {number - limit:,} more lines")
        for line in totals(count, balance):
            log.write(line + "\n")
            print(line)
        log.write("\n")
    if source:
        print(f"The log of every import is {WORLD}/{LOG}")


def history(repo, where, radius, since, limit):
    """Who changed a place, when, and what came and left: first what has no commit yet, then every commit, newest first."""
    inside = lambda x, y: True
    if not where:
        wanted = lambda path: True
    elif POSITION.fullmatch(where):
        position = point(where)
        near, inside = set(around(position, radius)), lambda x, y: abs(x - position[0]) <= radius and abs(y - position[1]) <= radius
        wanted = near.__contains__
    else:
        found = tuple(f"map/{folder}/" for folder in folders(repo, repo.files(), where))
        wanted = lambda path: path.startswith(found)
    entries = [("not committed yet", {path: texts for path, texts in every_change(repo, "HEAD").items() if path == HOUSES or wanted(path)})] if not since else []
    log = repo.run("log", "--format==== %h %ad %an: %s", "--date=format:%Y-%m-%d %H:%M", "--raw", "--no-abbrev", "--no-renames",
                   *([f"--since={since}"] if since else []), "--", TEXT, f"{WORLD}/{HOUSES}", f"{WORLD}/{ZONES}").decode(errors="replace")
    for commit in filter(None, re.split(r"^=== ", log, flags=re.M)):
        title, *files = commit.strip().split("\n")
        files = [line.split() for line in files if line]
        files = [(path[len(WORLD) + 1:], old, new) for _, _, old, new, _, path in files]
        files = [entry for entry in files if entry[0] in (HEADER, AREAS, HOUSES, ZONES) or in_place(entry[0])]
        chosen = [entry for entry in files if entry[0] == HOUSES or wanted(entry[0])]
        if chosen:
            commit, _, rest = title.partition(" ")
            entries.append((f"{commit[:10]} {rest}", chosen if len(files) <= WHOLE else len(files)))
    shown = 0
    for title, changes in entries:
        if isinstance(changes, int):
            shown += 1
            print(f"=== {title}\n  wrote {changes:,} files of the world, too many to list here\n")
            continue
        if isinstance(changes, list):
            sides = [repo.texts({path: side[number] for path, *side in changes if side[number].strip("0")}) for number in (0, 1)]
            changes = {path: tuple(side.get(path, "") for side in sides) for path, *_ in changes}
        count, balance = Counter(), Counter()
        try:
            lines = list(described(repo, changes, count, balance, inside, wanted))
        except MapError as error:  # a commit nobody checked must not hide the others
            lines = [f"  {error}"]
        if lines:
            shown += 1
            more = [f"  ... and {len(lines) - limit:,} more lines"] if len(lines) > limit else []
            print("\n".join([f"=== {title}", *lines[:limit], *more, *totals(count, balance)]) + "\n")
    if not shown:
        print("No changes.")


def changed_texts(repo, revision, other=None, staged=False):
    before, after = repo.files(revision), repo.files(other, staged)
    paths = [path for path in before.keys() | after.keys() if before.get(path) != after.get(path)]
    old, new = (repo.texts({path: side[path] for path in paths if path in side}) for side in (before, after))
    return {path: (old.get(path, ""), new.get(path, "")) for path in paths}


def every_change(repo, revision, other=None):
    """changed_texts() and the houses and zones."""
    before, after = lists(repo, revision), lists(repo, other)
    return changed_texts(repo, revision, other) | {name: (before[name], after[name]) for name in before if before[name] != after[name]}


class World:
    """Squares by position."""

    def __init__(self, repo, staged=False):
        self.repo, self.files, self.blocks = repo, repo.files(staged=staged), {}

    def block(self, path):
        if path not in self.blocks:
            if len(self.blocks) > 100:
                self.blocks.clear()
            text = self.repo.texts({path: self.files[path]})[path] if path in self.files else ""
            try:
                self.blocks[path] = otbm.parse(text, path)
            except MapError:  # reported where the file itself is checked
                self.blocks[path] = {}
        return self.blocks[path]

    def square(self, x, y, z):
        return self.block(otbm.block_path(x, y, z)).get((y, x))


POSITION = re.compile(r"\d+\D+\d+\D+\d+")


def point(text):
    values = tuple(int(number) for number in re.findall(r"\d+", text))
    if len(values) != 3:
        raise argparse.ArgumentTypeError("write a position as x,y,z")
    return values


def folders(repo, files, where):
    """The folders of a position or of an area."""
    mapped = {path.split("/")[1] for path in files if path not in (HEADER, AREAS)}
    if POSITION.fullmatch(where):
        found = {otbm.block_path(*point(where)).split("/")[1]} & mapped
    else:
        found = {folder for folder, names in repo.areas(files).items() if where.lower() in names.lower()} & mapped
    if not found:
        raise MapError(f"nothing is mapped at {where!r}; write a position, or a name from {WORLD}/{AREAS}")
    return sorted(found)


def open_place(repo, where):
    """Put every floor of a position or of an area on disk, and say which folders that is."""
    files = repo.files()
    areas, found = repo.areas(files), folders(repo, files, where)
    repo.reveal([f"map/{folder}" for folder in found])
    for folder in found:
        print(f"{TEXT}/{folder}" + label(f"map/{folder}", areas))


def around(position, radius):
    """Files with the squares around a position."""
    x, y, z = position
    return sorted({otbm.block_path(a, b, z) for a in {*range(x - radius, x + radius, otbm.BLOCK), x + radius}
                   for b in {*range(y - radius, y + radius, otbm.BLOCK), y + radius} if a >= 0 and b >= 0})


def show(repo, position, radius):
    (x, y, _), names, files = position, repo.item_names(), repo.files()
    inside = lambda a, b: abs(a - x) <= radius and abs(b - y) <= radius
    for path, text in repo.texts({path: files[path] for path in around(position, radius) if path in files}).items():
        found = [f"  {b},{a}  {named(value, names)}" for (a, b), value in sorted(otbm.parse(text, path).items()) if inside(b, a)]
        if found:
            print("\n".join([f"{WORLD}/{path}", *found]))


def picture(repo, output, revision):
    """One row for every changed map file: before, after and what changed, two pixels per square."""
    colours, scale, gap, size = repo.items()["colours"], 2, 8, otbm.BLOCK
    changes = {path: texts for path, texts in changed_texts(repo, revision).items() if path.endswith(".map")}
    if not changes:
        print("No map changes to draw.")
        return

    def colour(content):
        visible = re.sub(r'"(?:[^"\\]|\\.)*"|[a-z]+=[\w,]+', "", content or "")
        while (plain := re.sub(r"\([^()]*\)|\[[^\[\]]*\]", "", visible)) != visible:
            visible = plain
        return next((colours[i] for i in map(int, reversed(visible.split())) if i in colours), (0, 0, 0))

    rows, white, areas = bytearray(), b"\xff\xff\xff", repo.areas()
    for number, (path, texts) in enumerate(sorted(changes.items())[:40], 1):
        old, new = (otbm.parse(text, path) for text in texts)
        left, top, floor = otbm.block_origin(path)
        print(f"row {number}: {left},{top},{floor}{label(path, areas)}")
        changed = [place for place in old.keys() | new.keys() if old.get(place) != new.get(place)]
        outline = {(y + dy, x + dx) for y, x in changed for dy in range(-2, 3) for dx in range(-2, 3)}  # one square alone is easy to miss
        for y in range(top, top + size):
            panels = [bytearray(), bytearray(), bytearray()]
            for x in range(left, left + size):
                before, after = old.get((y, x)), new.get((y, x))
                if before == after:
                    mark = (0, 0, 0) if (y, x) in outline else (190 + sum(colour(after)) // 12,) * 3
                elif before is None:
                    mark = (40, 170, 70)
                else:
                    mark = (210, 50, 50) if after is None else (240, 150, 20)
                for panel, value in zip(panels, (colour(before), colour(after), mark)):
                    panel += bytes(value) * scale
            rows += (b"\0" + (white * gap).join(bytes(panel) for panel in panels)) * scale
        rows += (b"\0" + white * (size * scale * 3 + gap * 2)) * gap
    width = size * scale * 3 + gap * 2
    chunk = lambda kind, data: struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
    Path(output).write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, len(rows) // (width * 3 + 1), 8, 2, 0, 0, 0))
                             + chunk(b"IDAT", zlib.compress(bytes(rows))) + chunk(b"IEND", b""))
    print(f"{output}: before, after, and what changed (green new, orange changed, red removed)")


# ---- checks ----

def content_items(content):
    """(id, {attribute: value}) of every item of a square, also inside containers."""
    items = []
    for key, value, number, _ in otbm.TOKEN.findall(content):
        if number:
            items.append((int(number), {}))
        elif key and items:
            items[-1][1][key] = value
    return items


def grep(repo, pattern, *options):
    """Lines of `git grep` whatever the configuration of the user says."""
    try:
        return repo.run("-c", "grep.lineNumber=false", "-c", "grep.column=false", "grep", "--no-color", "-E", "-e", pattern, *options).decode(errors="replace")
    except subprocess.CalledProcessError:  # no match
        return ""


def default_base(repo):
    for branch in ("origin/main", "main"):
        try:
            return repo.run("merge-base", "HEAD", branch).decode().strip()
        except subprocess.CalledProcessError:
            continue
    return "HEAD"


def check(repo, revision, fix=False, staged=False):
    """Mistakes in the squares that differ from a revision."""
    errors, notes, tidy, unique, used = [], [], {}, set(), {}
    changes, world, known = changed_texts(repo, revision, staged=staged), World(repo, staged), repo.items()["known"]
    areas = repo.areas(world.files)
    try:  # before a commit, the houses the commit brings
        listed = repo.run("show", f":{WORLD}/{HOUSES}") if staged and repo.git else (repo.world / HOUSES).read_bytes()
    except (subprocess.CalledProcessError, FileNotFoundError):
        listed = b""
    houses = set(re.findall(r'houseid="(\d+)"', listed.decode("utf-8", errors="replace")))
    for path, (before, after) in sorted(changes.items()):
        try:
            if path == AREAS:
                errors += place_names(after)[1]
                continue
            if path == HEADER:
                otbm.world_bytes(after)
                continue
            squares = otbm.parse(after, path)
            found = [(key, new) for key, _, new in differences(path, before, after) if new is not None]
        except MapError as error:
            errors.append(str(error))
            continue
        clean = otbm.render(squares, path)
        if clean != after:
            tidy[path] = clean
        for key, content in squares.items() if "uid=" in after else ():
            for number in (facts["uid"] for _, facts in content_items(content) if "uid" in facts):
                used.setdefault(number, []).append(place(path, key))
        fine = set()
        for key, new in found:
            if new in fine:
                continue
            where = place(path, key) + label(path, areas)
            try:
                otbm.encode(new, ())
            except MapError as error:
                errors.append(f"{where}: {error}")
                continue
            count = len(errors)
            if (house := re.match(r"house=(\d+)", new)) and house.group(1) not in houses:
                errors.append(f"{where}: house {house.group(1)} is not in otservbr-house.xml")
            for number, facts in content_items(new):
                if number not in known:
                    errors.append(f"{where}: item {number} is not in appearances.dat")
                if facts.get("to", "0,0,0") != "0,0,0" and not world.square(*map(int, facts["to"].split(","))):
                    notes.append(f"{where}: teleport {number} leads to {facts['to']}, where the world map has no square")
                if "uid" in facts:
                    unique.add(facts["uid"])
            if "(" not in new and count == len(errors):
                fine.add(new)  # the same text elsewhere in this file is fine as well
    if unique:
        errors += repeated_ids(repo, unique, used, changes)
    if tidy and fix:
        repo.write(tidy)
        print(f"Rewrote {len(tidy)} files in the standard form.")
    elif tidy:
        errors += [f"{path}: not in the standard form; run `{COMMAND} check --fix`" for path in sorted(tidy)]
    for title, lines in (("error", errors), ("note", notes)):
        for line in lines[:50]:
            print(f"{title}: {line}")
        if len(lines) > 50:
            print(f"{title}: ... and {len(lines) - 50:,} more")
    print(f"{len(changes):,} files checked: {len(errors):,} errors, {len(notes):,} notes")
    if staged and errors:
        print("After fixing it, `git add` the files again.")
    return errors


def repeated_ids(repo, unique, used, changes):
    """Unique ids of changed squares that another square has too; `used` has the places in the changed files."""
    for line in grep(repo, r"\buid=[0-9]+", "-o", "--cached", "--", TEXT).splitlines():
        path, _, number = line.partition(":uid=")
        if number in unique and path[len(WORLD) + 1:] not in changes:
            used.setdefault(number, []).append(path[len(WORLD) + 1:])
    return [f"{used[number][0]}: unique id {number} is also at {', '.join(used[number][1:4])}"
            for number in sorted(unique) if len(used[number]) > 1]


# ---- Git and publishing ----

HOOKS = "pre-commit", "pre-merge-commit"
HOOK_MARK = "installed by `python tools/worldmap setup`"
HOOK = """#!/bin/sh
# Checks the world map text before a commit; {mark}.
[ -f tools/worldmap/__main__.py ] || exit 0
git diff --cached --quiet -- {text} && exit 0
exec "{python}" tools/worldmap check --staged
"""


def setup(repo, lean):
    if lean and changed_texts(repo, "HEAD"):
        raise MapError("there are map changes without a commit; commit them before hiding the text")
    python = Path(sys.executable).as_posix()
    repo.run("config", "merge.worldmap.name", "world map, square by square")
    # 1 is a conflict. Anything else, such as a Python that is gone, has to stop the merge: Git would keep our side without a word.
    repo.run("config", "merge.worldmap.driver",
             f'"{python}" tools/worldmap merge-driver %O %A %B %P || {{ [ $? = 1 ] && exit 1; exit 129; }}')
    print("Git now merges the map square by square.")
    for name in HOOKS:
        hook = Path(repo.run("rev-parse", "--path-format=absolute", "--git-path", f"hooks/{name}").decode().strip())
        if hook.exists() and HOOK_MARK not in (text := hook.read_text(encoding="utf-8", errors="replace")):
            if "tools/worldmap check" not in text:
                print(f"There is already a {name} hook; add `{COMMAND} check --staged` to {hook} yourself.")
            continue
        hook.parent.mkdir(parents=True, exist_ok=True)
        hook.write_bytes(HOOK.format(mark=HOOK_MARK, python=python, text=TEXT).encode())
        hook.chmod(hook.stat().st_mode | stat.S_IXUSR | stat.S_IXGRP | stat.S_IXOTH)
    print("Commits and merges that touch the map are checked first.")
    if lean:
        repo.hide()
        print("This worktree, and the ones created from it, no longer keep the map text on disk.")


def merge_driver(base, ours, theirs, path):
    """Merge for Git. Returns its exit code: 1 is a conflict, with both sides in the file."""
    path = path[len(WORLD) + 1:]
    try:
        sides = [Path(name).read_text(encoding="utf-8") for name in (base, ours, theirs)]
        try:
            text, conflicts = merge(path, *sides)
        except MapError as error:  # a side nobody can read as squares still must not get lost
            print(error, file=sys.stderr)
            text, conflicts = merge_lines(*sides)
        Path(ours).write_bytes(text.encode())
    except Exception as error:
        print(f"{path}: {error!r}", file=sys.stderr)
        return 2
    for line in conflicts:
        print(f"{path}: {line}", file=sys.stderr)
    return int(bool(conflicts))


def main(arguments=None):
    parser = argparse.ArgumentParser(prog=COMMAND, description="The world map as text. Guide: docs/maps/world-source.md")
    commands = parser.add_subparsers(dest="command", required=True, metavar="command")
    add = lambda name, text: commands.add_parser(name, help=text, description=text)
    option = add("setup", "prepare this clone once: merge square by square and check commits")
    option.add_argument("--lean", action="store_true", help="also hide the map text in this worktree and in the ones created from it")
    option = add("build", "text -> the map the server and the map editor open")
    option.add_argument("--discard", action="store_true", help="build again and replace the files that are there, also with edits that were not imported")
    option = add("import", "what the map editor saved -> text")
    option.add_argument("--from", dest="new", metavar="FILE", help="another .otbm instead of the built one")
    option.add_argument("--base", metavar="FILE", help="the version that file started from")
    option.add_argument("--all", action="store_true", help=EVERY_CHANGE)
    option = add("diff", "changed squares, with item names")
    option.add_argument("revision", nargs="?", default="HEAD")
    option.add_argument("other", nargs="?")
    option.add_argument("--all", action="store_true", help=EVERY_CHANGE)
    option = add("history", "who changed a place, when, and what came and left")
    option.add_argument("where", nargs="*", help="x,y,z or a name, such as port hope; nothing is the whole world")
    option.add_argument("--radius", type=int, default=0, help="squares around the position")
    option.add_argument("--since", metavar="DATE", help="such as 2026-12-01 or '2 weeks ago'")
    option.add_argument("--all", action="store_true", help=EVERY_CHANGE)
    option = add("show", "squares around a position, with item names")
    option.add_argument("position", type=point)
    option.add_argument("radius", type=int, nargs="?", default=3)
    option = add("open", "the folders of a position or an area, which a lean worktree then has on disk")
    option.add_argument("where", nargs="+", help="x,y,z or a name, such as port hope")
    option = add("check", "look for mistakes in what changed")
    option.add_argument("--against", metavar="REVISION", help="default: where this branch left main")
    option.add_argument("--all", action="store_true", help="the whole world instead of what changed")
    option.add_argument("--staged", action="store_true", help="what the next commit would have; used by the commit hook")
    option.add_argument("--fix", action="store_true", help="rewrite changed files in the standard form")
    option = add("picture", "draw what changed, before and after")
    option.add_argument("output")
    option.add_argument("--against", metavar="REVISION", help="default: where this branch left main")
    option = add("merge-driver", "used by Git")
    option.add_argument("paths", nargs=4)
    options = parser.parse_args(arguments)

    sys.stdout.reconfigure(errors="replace")
    sys.stderr.reconfigure(errors="replace")
    limit = sys.maxsize if getattr(options, "all", False) else 40
    try:
        if options.command == "merge-driver":
            return merge_driver(*options.paths)
        repo = Repository(Path(__file__).resolve().parents[2])
        if options.command == "build":
            return build(repo, options.discard)
        if not repo.git:
            raise MapError("everything except `build` needs a Git clone")
        if options.command == "setup":
            setup(repo, options.lean)
        elif options.command == "import":
            if bool(options.new) != bool(options.base):
                raise MapError("--from and --base go together")
            conflicts = import_other(repo, options.new, options.base, limit) if options.new else import_saved(repo, limit)
            for line in conflicts:
                print(f"conflict: {line}")
            return bool(conflicts)
        elif options.command == "diff":
            report(repo, every_change(repo, options.revision, options.other), limit)
        elif options.command == "history":
            history(repo, " ".join(options.where), options.radius, options.since, limit)
        elif options.command == "show":
            show(repo, options.position, options.radius)
        elif options.command == "open":
            open_place(repo, " ".join(options.where))
        elif options.command == "check":
            base = options.against or ("HEAD" if options.staged else default_base(repo))
            if options.all:
                base = EMPTY
            return bool(check(repo, base, options.fix and not options.staged, options.staged))
        elif options.command == "picture":
            picture(repo, options.output, options.against or default_base(repo))
    except MapError as error:
        print(f"error: {error}", file=sys.stderr)
        return 1
    except subprocess.CalledProcessError as error:
        print(f"error: {' '.join(map(str, error.cmd[:6]))}\n{(error.stderr or b'').decode(errors='replace')}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
