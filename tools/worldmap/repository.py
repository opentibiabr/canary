"""Where the text lives: Git objects, the working tree, the cache every worktree shares and the state of the last build."""
import hashlib
import json
import os
from pathlib import Path
import re
import struct
import subprocess
import time

import otbm
from otbm import MapError

WORLD = "data-otservbr-global/world"
TEXT = f"{WORLD}/map"
HEADER, AREAS = "map/world.txt", "map/areas.txt"
KEEP_CACHE = 30 * 24 * 3600


class Repository:
    """Paths are relative to the world folder, such as `map/32256-32128/07.map`."""

    def __init__(self, root):
        self.root = Path(root).resolve()
        self.world = self.root / WORLD
        common = old = self.root / "build"
        self.git = False
        try:
            folders = self.run("rev-parse", "--show-toplevel", "--git-common-dir", "--git-dir").decode().splitlines()
            self.git = Path(folders[0]).resolve() == self.root
            if self.git:
                common, old = ((self.root / folder).resolve() for folder in folders[1:])
        except (OSError, subprocess.CalledProcessError):
            pass  # an unpacked copy without Git, such as the source archive of a release
        self.cache = common / "worldmap"
        self.state_file = self.world / "otservbr.otbm.state"  # next to the map, because the server reads and writes it too
        self.old_state_file = old / "worldmap.json"

    def run(self, *arguments, data=None):
        return subprocess.run(["git", "-C", str(self.root), *arguments], input=data, stdout=subprocess.PIPE,
                              stderr=subprocess.PIPE, check=True).stdout

    def _names(self, *arguments):
        return [name.decode()[len(WORLD) + 1:] for name in self.run(*arguments, "-z", "--", TEXT).split(b"\0") if name]

    # ---- versions of the text ----

    def files(self, revision=None, staged=False):
        """{path: object id} of a revision, of what is staged, or of the working tree: what Git has plus what was edited."""
        found = self._files(revision, staged)
        for path in found:
            if path not in (HEADER, AREAS) and not in_place(path):
                raise MapError(f"{WORLD}/{path} of {revision} is from an older layout of the text" if revision else
                               f"{WORLD}/{path} is not a file of the world text; delete it or keep it somewhere else")
        return found

    def _files(self, revision, staged):
        found = {}
        if not self.git:
            for path in filter(Path.is_file, (self.root / TEXT).rglob("*")):
                data = path.read_bytes().replace(b"\r\n", b"\n")
                found[path.relative_to(self.world).as_posix()] = hashlib.sha1(b"blob %d\0" % len(data) + data, usedforsecurity=False).hexdigest()  # the name Git gives a file
            return found
        if revision:
            entries = self.run("ls-tree", "-r", "-z", revision, "--", TEXT)
        else:
            entries = self.run("ls-files", "-s", "-z", "--", TEXT)
        for entry in filter(None, entries.split(b"\0")):
            facts, name = entry.split(b"\t")
            facts = facts.decode().split()
            if revision or facts[2] == "0":  # the other numbers are the sides of a merge conflict
                found[name.decode()[len(WORLD) + 1:]] = facts[2] if revision else facts[1]
        if not revision and not staged:
            edited = self._names("ls-files", "-m", "-o", "--exclude-standard")
            present = [path for path in dict.fromkeys(edited) if (self.world / path).is_file()]
            for path in edited:
                found.pop(path, None)
            found.update(zip(present, self._store(present)))
        return found

    def refuse_conflicts(self):
        paths = self._names("diff", "--name-only", "--diff-filter=U") if self.git else []
        if paths:
            raise MapError(f"{WORLD}/{paths[0]} has a merge conflict; resolve it and `git add --sparse` it first")

    def _store(self, paths):
        if not paths:
            return []
        names = "".join(f"{WORLD}/{path}\n" for path in paths).encode()
        return self.run("hash-object", "-w", "--stdin-paths", data=names).decode().split()

    def store_text(self, text):
        """Keep a text in Git without a commit, so the next import can compare with it."""
        return self.run("hash-object", "-w", "--stdin", data=text.encode()).decode().strip()

    def texts(self, files):
        """{path: object id} -> {path: text}, from Git or, without it, from the folder."""
        if not self.git:
            return {path: (self.world / path).read_text(encoding="utf-8") for path in files}
        if not files:
            return {}
        data, at, found = self.run("cat-file", "--batch", data="".join(f"{i}\n" for i in files.values()).encode()), 0, {}
        for path in files:
            end = data.index(b"\n", at)
            facts = data[at:end].split()
            if len(facts) != 3:
                raise MapError(f"Git no longer has the text {path} had at the last build. Copy the files you saved elsewhere, run "
                               "`build --discard` on the commit you started from, and import each copy with --from and the built file as --base")
            size = int(facts[2])
            found[path] = data[end + 1:end + 1 + size].decode()
            at = end + size + 2
        return found

    def areas(self, files=None):
        """{folder of a place: names of the areas in it}."""
        files = files or self.files()
        return place_names(self.texts({AREAS: files[AREAS]})[AREAS])[0] if AREAS in files else {}

    def write(self, texts):
        """Put texts in the working tree; an empty one removes the file. Blocks a lean worktree hides become visible."""
        self.reveal(texts)
        for path, text in texts.items():
            target = self.world / path
            if text:
                target.parent.mkdir(parents=True, exist_ok=True)
                target.write_text(text, encoding="utf-8", newline="\n")
            elif target.exists():
                target.unlink()

    # ---- worktrees without the map on disk ----

    def lean(self):
        return self.git and subprocess.run(["git", "-C", str(self.root), "config", "core.sparseCheckout"],
                                           stdout=subprocess.PIPE).stdout.strip() == b"true"

    def hide(self):
        self.run("sparse-checkout", "set", "--no-cone", "/*", f"!/{TEXT}/*/")

    def reveal(self, paths):
        """Put files, or the whole folder of a place, on disk."""
        hidden = [path for path in paths if not (self.world / path).is_file()] if self.lean() else []
        if hidden:
            self.run("sparse-checkout", "add", "--stdin", data="".join(f"/{WORLD}/{path}\n" for path in hidden).encode())

    # ---- cache and state ----

    def cached(self, name, make):
        """Bytes from the shared cache, made and kept when they are not there yet. A damaged entry is made again."""
        path = self.cache / name
        try:
            entry = path.read_bytes()
            if hashlib.sha256(entry[32:]).digest() == entry[:32]:
                os.utime(path)
                return entry[32:]
        except FileNotFoundError:
            pass
        data = make()
        path.parent.mkdir(parents=True, exist_ok=True)
        try:
            replace(path, hashlib.sha256(data).digest() + data)
        except PermissionError:
            pass  # on Windows, when another worktree has the same bytes open
        return data

    def prune(self):
        limit = time.time() - KEEP_CACHE
        for path in self.cache.rglob("*"):
            if path.is_file() and path.stat().st_mtime < limit:
                path.unlink(missing_ok=True)

    def state(self):
        for file in (self.state_file, self.old_state_file):
            try:
                state = json.loads(file.read_text(encoding="utf-8"))
            except (FileNotFoundError, ValueError):
                continue
            new = state.pop("next", None)  # a build that was stopped near its end; only the map tells if it had replaced the old one
            if new and self.holds(new):
                self.save_state(new)  # before an editor changes the map, when nothing could tell this any more
                return new
            if new and state.get("outputs") and not self.holds(state):
                state["next"] = new  # somebody saved the map since, and nobody knows over which of the two
            return state if "outputs" in state else None
        return None

    def holds(self, state):
        """Whether the files on disk are the ones that a state describes."""
        for name, (size, date, sha256) in state["outputs"].items():
            path = self.world / name
            facts = path.stat() if path.exists() else None
            if not facts or facts.st_size != size:
                return False
            if facts.st_mtime_ns != date and file_digest(path) != sha256:
                return False
        return True

    def save_state(self, state):
        state.pop("fingerprint", None)  # sizes and dates of the files that the server built from; it writes them again
        replace(self.state_file, json.dumps(state).encode())
        self.old_state_file.unlink(missing_ok=True)

    def undo_state(self, tried, old):
        """Take `tried` back, unless another program has saved its own state since."""
        if self.state_file.read_bytes() == json.dumps(tried).encode():
            self.save_state(old)

    # ---- what the game data says about items ----

    def items(self):
        """Ground items, all known items and minimap colours from the appearances."""
        data = (self.root / "data/items/appearances.dat").read_bytes()
        name = "items-" + hashlib.sha256(data).hexdigest()[:16] + ".json"
        facts = json.loads(self.cached(name, lambda: json.dumps(appearances(data)).encode()))
        return {"ground": set(facts["ground"]), "colours": {int(i): tuple(c) for i, c in facts["colours"].items()}, "known": set(facts["known"])}

    def item_names(self):
        names = {}
        text = (self.root / "data/items/items.xml").read_text(encoding="latin-1")
        for tag in re.findall(r"<item\s[^>]*>", text):
            facts = dict(re.findall(r'(\w+)="([^"]*)"', tag))
            first = int(facts.get("id") or facts.get("fromid") or 0)
            for number in range(first, int(facts.get("toid") or first) + 1):
                names.setdefault(number, facts.get("name", ""))
        return names


def in_place(path):
    """Whether a block has the name its own position gives it, on one of the floors 0 to 15."""
    try:
        x, y, z = otbm.block_origin(path)
        return 0 <= z <= 15 and otbm.block_path(x, y, z) == path
    except ValueError:
        return False


def place_names(text):
    """Text of areas.txt -> ({folder: names}, [description of each line that is something else])."""
    names, wrong = {}, []
    for number, line in enumerate(text.splitlines(), 1):
        if line and not line.startswith("#"):
            folder, _, areas = line.partition(" ")
            if areas.strip() and folder not in names and in_place(f"map/{folder}/07.map"):
                names[folder] = areas.strip()
            else:
                wrong.append(f"{AREAS}:{number}: expected the folder of a place, once, and the names of its areas: {line[:80]!r}")
    return names, wrong


def file_digest(path):
    total = hashlib.sha256()
    with open(path, "rb") as stream:
        while block := stream.read(1 << 20):
            total.update(block)
    return total.hexdigest()


def replace(path, data):
    """Write a whole file or nothing."""
    temporary = path.with_name(f"{path.name}.{os.getpid()}.tmp")
    try:
        temporary.write_bytes(data)
        os.replace(temporary, path)
    finally:
        temporary.unlink(missing_ok=True)


def appearances(data):
    """Protobuf of the client objects -> ids, ground flag and minimap colour."""
    def number(raw, at):
        value = shift = 0
        while True:
            byte = raw[at]
            at, value, shift = at + 1, value | (byte & 127) << shift, shift + 7
            if byte < 128:
                return value, at

    def fields(raw):
        at = 0
        while at < len(raw):
            key, at = number(raw, at)
            if key & 7 == 2:
                size, at = number(raw, at)
                yield key >> 3, raw[at:at + size]
                at += size
            elif key & 7 == 0:
                value, at = number(raw, at)
                yield key >> 3, value
            else:
                at += struct.calcsize("<q" if key & 7 == 1 else "<i")

    known, ground, colours = [], [], {}
    for kind, item in fields(data):
        if kind != 1:
            continue
        item = dict(fields(item))
        flags = dict(fields(item.get(3, b"")))
        known.append(item[1])
        if 1 in flags:
            ground.append(item[1])
        if 30 in flags:
            colour = dict(fields(flags[30])).get(1, 0)
            colours[item[1]] = colour // 36 * 51, colour // 6 % 6 * 51, colour % 6 * 51
    return {"known": known, "ground": ground, "colours": colours}
