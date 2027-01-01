"""Tests of the map text: `python tools/worldmap/test_worldmap.py`. Every test uses small maps in temporary Git repositories."""
import contextlib
import importlib.util
import io
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import unittest

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import otbm
from merge import merge
from repository import Repository

WORLD = "data-otservbr-global/world"
THAIS, EDRON = "map/32256-32128/07.map", "map/33152-31744/07.map"
TEMPLE = "# area 32256,32128,7 size 128\n32368-32370,32241 flags=pz 100\n32369,32242 100 200(aid=5 text=\"a \\\"sign\\\"\\n(1)\")[201(count=3) 202[203]]\n"
CASTLE = "# area 33152,31744,7 size 128\n33170,31800 house=7 100\n33171,31800 empty\n"
HEADER = ('magic 00000000\nversion 4\nsize 35143,34812\nitems 4,4\ndescription "first editor"\nmonsters "otservbr-monster.xml"\nnpcs "otservbr-npc.xml"\n'
          'houses "otservbr-house.xml"\nzones "otservbr-zones.xml"\ntown 8 32369,32241,7 "Thais"\nwaypoint 32369,32241,7 "temple"\n')
AREAS = "# names\n32256-32128 Thais City, Fibula\n33152-31744 Edron Castle\n"


def object_entry(number, ground):
    """An object of appearances.dat: its id and, for ground items, the ground flag."""
    flags = b"\x1a\x04\x0a\x02\x08\x01" if ground else b"\x1a\x00"
    body = b"\x08" + bytes([number & 127 | 128, number >> 7]) + flags
    return b"\x0a" + bytes([len(body)]) + body


class Whole:
    """A map the editor can save again while it is being read, which Windows refuses for a mapped file."""

    def __init__(self, reader, path):
        copy = path.with_suffix(".copy")
        shutil.copy(path, copy)
        self.reader = reader(copy)
        self.header, self.columns, self.column, self.blocks = self.reader.header, self.reader.columns, self.reader.column, self.reader.blocks

    def close(self):
        self.reader.close()


class Formats(unittest.TestCase):
    def test_every_part_of_a_square_survives(self):
        for content in ("empty", "100", "flags=pz,nologout,refresh 100", "house=65021 flags=bit2,nopvp,pvp zone=1,2 100 200",
                        "200(to=65535,65533,15) 100", '200(aid=65278 uid=65279 desc="ÿþý" depot=8 runes=3 door=255 count=100 charges=500)',
                        "200(duration=4294967295 decaying=1 written=254 writer=\"x\" sleeper=1 sleepstart=2)[201[202[203[204(count=2)]]]]"):
            kind, body = otbm.encode(content, {100})
            self.assertEqual(otbm.decode(kind[1:], body), content)

    def test_only_a_plain_first_ground_item_sits_in_the_square(self):
        self.assertEqual(otbm.encode("100 100", {100})[1], b"\x09\x64\x00\xfe\x06\x64\x00\xff\xff")
        self.assertEqual(otbm.encode("100(aid=1)", {100})[1], b"\xfe\x06\x64\x00\x04\x01\x00\xff\xff")

    def test_bad_text_is_refused(self):
        for content in ("100(", "100)", "100[", "banana", "100(color=1)", "flags=sky 100", "70000", "200(to=1,2)", "100(aid=70000)", "100 ]"):
            with self.assertRaises(otbm.MapError, msg=content):
                otbm.encode(content, {100})
        head = "# area 32256,32128,7 size 128\n"
        for body in ("32368,32241 100\n32368,32241 100\n", "32368-32370,32241 100\n32369,32241 200\n", "33000,32241 100\n", "32380-32390,32241 100\n",
                     "32368 32241 100\n", "32368,32241 100", "<<<<<<< ours\n"):
            with self.assertRaises(otbm.MapError, msg=body):
                otbm.pack_column((32256, 32000), {THAIS: head + body}, {100})
        with self.assertRaises(otbm.MapError):
            otbm.parse("# area 32256,32128,8 size 128\n", THAIS)

    def test_neighbours_share_a_line_in_the_standard_form(self):
        loose = "# area 32256,32128,7 size 128\n32370,32241 100\n32368,32241 100\n32369,32241 100\n"
        self.assertEqual(otbm.render(otbm.parse(loose, THAIS), THAIS), "# area 32256,32128,7 size 128\n32368-32370,32241 100\n")

    def test_a_column_survives(self):
        data = otbm.pack_column((32256, 32000), {THAIS: TEMPLE}, {100})
        self.assertEqual(otbm.unpack_column((32256, 32000), data), {THAIS: TEMPLE})

    def test_a_column_with_only_empty_blocks_adds_nothing(self):
        self.assertEqual(otbm.pack_column((32256, 32000), {THAIS: ""}, {100}), b"")

    def test_header_survives(self):
        for header in (HEADER, HEADER.replace("temple", "temple\x85")):  # Python calls it a line break, the text does not
            self.assertEqual(otbm.world_text(*otbm.world_bytes(header)), header)

    def test_a_header_that_the_server_does_not_open_is_refused(self):
        for good, bad in (("version 4", "version 6"), ("items 4,4", "items 2,4")):
            header = HEADER.replace(good, bad)
            with self.subTest(bad), self.assertRaisesRegex(otbm.MapError, "the server does not open"):
                otbm.world_bytes(header)

    def test_a_wrong_town_is_reported_with_its_line(self):
        header = HEADER.rstrip("\n") + '\ntown 77 nowhere "Thais"\n'
        with self.assertRaisesRegex(otbm.MapError, f"world.txt:{header.count(chr(10))}: cannot read"):
            otbm.world_bytes(header)


class Merges(unittest.TestCase):
    def test_different_squares_of_one_line(self):
        ours = TEMPLE.replace("32368-32370,32241 flags=pz 100", "32368,32241 flags=pz 200\n32369-32370,32241 flags=pz 100")
        theirs = TEMPLE.replace("32368-32370,32241 flags=pz 100", "32368-32369,32241 flags=pz 100\n32370,32241 flags=pz 300")
        text, conflicts = merge(THAIS, TEMPLE, ours, theirs)
        self.assertEqual(conflicts, [])
        self.assertIn("32368,32241 flags=pz 200\n32369,32241 flags=pz 100\n32370,32241 flags=pz 300\n", text)

    def test_one_square_changed_twice_is_a_conflict_nobody_can_build(self):
        ours, theirs = TEMPLE.replace("32369,32242 100 ", "32369,32242 300 "), TEMPLE.replace("32369,32242 100 ", "32369,32242 400 ")
        text, conflicts = merge(THAIS, TEMPLE, ours, theirs)
        self.assertEqual(len(conflicts), 1)
        with self.assertRaises(otbm.MapError):
            otbm.parse(text, THAIS)

    def test_a_block_both_sides_emptied(self):
        one = "# area 32256,32128,7 size 128\n32368,32241 100\n32369,32241 200\n"
        text, conflicts = merge(THAIS, one, one.replace("32368,32241 100\n", ""), one.replace("32369,32241 200\n", ""))
        self.assertEqual((text, conflicts), ("", []))
        self.assertEqual(otbm.parse(text, THAIS), {})


class Commands(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.home = Path(folder.name).resolve()
        self.root = self.home / "main"
        for path, text in {f"{WORLD}/{THAIS}": TEMPLE, f"{WORLD}/{EDRON}": CASTLE, f"{WORLD}/map/world.txt": HEADER, f"{WORLD}/map/areas.txt": AREAS,
                           f"{WORLD}/otservbr-house.xml": '<houses><house houseid="7"/></houses>\n', f"{WORLD}/otservbr-zones.xml": "<zones/>\n",
                           "data/items/items.xml": '<items><item id="100" name="stone floor"/><item fromid="200" toid="400" name="thing"/></items>\n',
                           ".gitattributes": f"{WORLD}/map/** text eol=lf merge=worldmap\n",
                           ".gitignore": f"__pycache__/\n*.log\n/{WORLD}/otservbr.otbm*\n"}.items():
            self.write(path, text)
        (self.root / "data/items/appearances.dat").write_bytes(b"".join(object_entry(number, number == 100) for number in range(100, 401)))
        shutil.copytree(HERE, self.root / "tools/worldmap", ignore=shutil.ignore_patterns("__pycache__", "test_*"))
        self.git("init", "-q", "-b", "main")
        for key, value in (("user.name", "Test"), ("user.email", "test@localhost"), ("core.autocrlf", "true"), ("commit.gpgsign", "false")):
            self.git("config", key, value)
        self.commit("start")

    def write(self, path, text, root=None):
        target = (root or self.root) / path
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_text(text, encoding="utf-8", newline="\n")

    def read(self, path, root=None):
        return ((root or self.root) / WORLD / path).read_text(encoding="utf-8")

    def git(self, *arguments, root=None, code=0):
        result = subprocess.run(["git", "-C", str(root or self.root), *arguments], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        self.assertEqual(result.returncode, code, result.stdout)
        return result.stdout

    def commit(self, message, root=None):
        self.git("add", "-A", root=root)
        self.git("commit", "-q", "-m", message, root=root)

    def tool(self, *arguments, root=None, code=0):
        root = root or self.root
        result = subprocess.run([sys.executable, "tools/worldmap", *arguments], cwd=root, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                env=dict(os.environ, PYTHONDONTWRITEBYTECODE="1", PYTHONIOENCODING="utf-8"), encoding="utf-8")
        self.assertEqual(result.returncode, code, result.stdout)
        return result.stdout

    def editor(self, path, old, new, root=None):
        """Save the built map as an editor would: whole file, one square different."""
        target = (root or self.root) / WORLD / "otservbr.otbm"
        data = target.read_bytes()
        header, columns, trailer = otbm.split(data)
        out = [header.replace(b"first editor", b"other editor").replace(b"otservbr-npc.xml", b"my-edits-npc.xml")]
        for column, parts in columns.items():
            blocks = otbm.unpack_column(column, b"".join(data[a:b] for a, b in parts))
            if path in blocks:
                self.assertIn(old, blocks[path])
                blocks[path] = blocks[path].replace(old, new)
            out.append(otbm.pack_column(column, blocks, {100}))
        target.write_bytes(b"".join(out) + trailer)

    def test_build_is_repeatable_and_needs_no_git(self):
        self.tool("build")
        first = (self.root / WORLD / "otservbr.otbm").read_bytes()
        self.assertIn("already match", self.tool("build"))
        self.assertEqual(self.git("status", "--short"), "")
        copy = self.home / "copy"
        shutil.copytree(self.root, copy, ignore=shutil.ignore_patterns(".git", "*.otbm"))
        self.tool("build", "--discard", root=copy)
        self.assertEqual((copy / WORLD / "otservbr.otbm").read_bytes(), first)
        shutil.rmtree((copy / WORLD / EDRON).parent)  # a lean worktree hides it, and without Git it would be gone from the map
        self.assertIn("without Git nothing can bring them back", self.tool("build", "--discard", root=copy, code=1))
        self.assertEqual((copy / WORLD / "otservbr.otbm").read_bytes(), first)

    def test_an_edit_comes_back_as_one_line(self):
        self.tool("build")
        self.editor(THAIS, "32369,32242 100 ", "32369,32242 100 300 ")
        self.assertIn("300:thing", self.tool("import"))
        self.assertEqual(self.read(THAIS), TEMPLE.replace("32369,32242 100 ", "32369,32242 100 300 "))
        self.assertEqual(self.git("status", "--short"), f" M {WORLD}/{THAIS}\n")
        self.assertIn("already match", self.tool("build"))
        self.assertIn("No changes", self.tool("import"))

    def test_newer_text_is_not_undone_by_an_older_map(self):
        self.tool("build")
        self.editor(THAIS, "32369,32242 100 ", "32369,32242 100 300 ")
        newer = TEMPLE.replace("32368-32370,32241 flags=pz 100", "32368,32241 flags=pz 200\n32369-32370,32241 flags=pz 100")
        self.write(f"{WORLD}/{THAIS}", newer)
        self.write(f"{WORLD}/{EDRON}", CASTLE + "33172,31800 100\n")
        self.tool("import")
        self.assertEqual(self.read(THAIS), newer.replace("32369,32242 100 ", "32369,32242 100 300 "))
        self.assertEqual(self.read(EDRON), CASTLE + "33172,31800 100\n")
        self.tool("build")
        self.assertIn("No changes", self.tool("import"))

    def test_the_same_square_edited_twice_is_reported(self):
        self.tool("build")
        self.editor(THAIS, "32369,32242 100 ", "32369,32242 300 ")
        self.write(f"{WORLD}/{THAIS}", TEMPLE.replace("32369,32242 100 ", "32369,32242 400 "))
        self.assertIn("conflict: " + THAIS + ": 32369,32242", self.tool("import", code=1))
        self.assertIn("cannot read '<<<<<<< text'", self.tool("build", code=1))
        self.write(f"{WORLD}/{THAIS}", TEMPLE.replace("32369,32242 100 ", "32369,32242 400 "))
        self.tool("build")

    def test_build_never_destroys_a_saved_map(self):
        target = self.root / WORLD / "otservbr.otbm"
        target.write_bytes(b"older map")
        self.assertIn("it is now otservbr.otbm.before-build", self.tool("build"))
        self.assertEqual((self.root / WORLD / "otservbr.otbm.before-build").read_bytes(), b"older map")
        built = target.read_bytes()
        self.editor(THAIS, "32369,32242 100 ", "32369,32242 300 ")
        edited = target.read_bytes()
        self.assertIn("import", self.tool("build", code=1))
        self.assertEqual(target.read_bytes(), edited)
        self.tool("build", "--discard")
        self.assertEqual(target.read_bytes(), built)

    def test_every_imported_change_is_in_the_log(self):
        self.tool("build")
        self.editor(EDRON, "33171,31800 empty\n", "".join(f"{x},31800 200\n" for x in range(33171, 33221)))
        found = self.tool("import")
        self.assertIn("  33171,31800,7  + 200:thing\n  33172-33220,31800,7  + square 200:thing\nItems: +50 thing (200)\nChanges: 50 squares in 1 files.\n", found)
        self.assertIn("otservbr-changes.log", found)
        self.tool("build")
        self.editor(THAIS, "32369,32242 100 ", "32369,32242 100 300 ")
        self.tool("import")
        log = self.read("otservbr-changes.log")
        self.assertEqual((log.count("=== "), log.count(" Test on main: import of otservbr.otbm\n"), log.count("+ square 200:thing\n")), (2, 2, 1))
        self.assertIn("32256-32128 (Thais City, Fibula)\n  32369,32242,7  + 300:thing\nItems: +1 thing (300)\n", log)
        self.assertNotIn(".log", self.git("status", "--short"))

    def test_a_map_that_the_server_built(self):
        state = self.root / WORLD / "otservbr.otbm.state"
        self.write(f"{WORLD}/{THAIS}", TEMPLE.replace("32369,32242 100 ", "32369,32242 100 250 "))  # built from a text that Git never saw
        self.tool("build")
        facts = json.loads(state.read_text())
        number = facts["files"][THAIS]
        stored = self.root / ".git/objects" / number[:2] / number[2:]
        stored.chmod(0o600)  # Git writes it read-only, and Windows does not delete such a file
        stored.unlink()
        del facts["lists"]
        state.write_text(json.dumps({**facts, "fingerprint": "sizes and dates"}))  # as the server writes it
        self.editor(THAIS, "32369,32242 100 250 ", "32369,32242 100 250 300 ")
        self.assertIn("Changes: 1 squares in 1 files.", self.tool("import"))
        self.assertIn("32369,32242 100 250 300 ", self.read(THAIS))
        self.assertNotIn("fingerprint", json.loads(state.read_text()))

    def test_goes_on_after_a_build_that_was_stopped(self):
        state, built = self.root / WORLD / "otservbr.otbm.state", self.root / WORLD / "otservbr.otbm"
        self.tool("build")
        old, old_map = json.loads(state.read_text()), built.read_bytes()
        self.write(f"{WORLD}/{THAIS}", TEMPLE.replace("32369,32242 100 ", "32369,32242 100 250 "))
        self.tool("build")
        new, new_map = json.loads(state.read_text()), built.read_bytes()
        stopped = json.dumps({**old, "next": new})
        state.write_text(stopped)  # after the new map replaced the old one
        self.assertIn("already matches", self.tool("build"))
        self.assertNotIn("next", json.loads(state.read_text()))
        state.write_text(stopped)  # before that
        built.write_bytes(old_map)
        self.assertNotIn("already matches", self.tool("build"))
        self.assertEqual(built.read_bytes(), new_map)
        state.write_text(stopped)  # and somebody saved the map before the next command
        built.write_bytes(b"work of a person")
        self.assertIn("nobody knows which text it came from", self.tool("import", code=1))
        self.assertIn("was saved after the last build", self.tool("build", code=1))
        self.assertEqual(built.read_bytes(), b"work of a person")
        state.write_text(json.dumps({"next": new}))  # the first build of a folder, where the map is already another one
        built.write_bytes(b"map of a release")
        self.assertIn("it is now otservbr.otbm.before-build", self.tool("build"))
        self.assertEqual(built.read_bytes(), new_map)

    def test_the_state_of_an_older_version_of_the_tool(self):
        self.tool("build")
        state, old = self.root / WORLD / "otservbr.otbm.state", self.root / ".git/worldmap.json"
        os.replace(state, old)
        self.assertIn("already matches", self.tool("build"))
        self.assertEqual((state.exists(), old.exists()), (True, False))

    def test_houses_saved_by_the_editor(self):
        house = '\t<house name="{}" houseid="{}" entryx="{}" entryy="31801" entryz="7" rent="{}" townid="8" size="{}" />\n'
        saved = lambda *facts: "<houses>\n" + "".join(house.format(*fact) for fact in facts) + "</houses>\n"
        path = f"{WORLD}/otservbr-house.xml"
        castle, tower, attic = ("Castle", 7, 33170, 100, 40), ("Tom &amp; Co's Tower", 8, 33171, 100, 9), ("Attic", 9, 32369, 100, 5)
        self.write(path, saved(castle, tower, attic))
        self.commit("houses")
        (self.root / path).unlink()
        self.git("checkout", "-q", "--", path)  # with the line breaks of Windows, as in a clone there; the editor saves others
        self.assertIn(b"\r\n", (self.root / path).read_bytes())
        self.tool("build")
        self.write(path, saved((*castle[:4], 41), (*tower[:4], 12), (*attic[:4], 6)))  # nobody changed anything, the editor only counted again
        self.assertIn("3 houses without changed squares keep the size they had; the editor had counted them again.\nNo changes.\n", self.tool("import"))
        self.assertEqual(self.git("status", "--short"), "")
        state = self.root / WORLD / "otservbr.otbm.state"
        state.write_text(re.sub(r'(otservbr-(?:house|zones).xml": ")[0-9a-f]{40}', r"\g<1>" + "1" * 40, state.read_text()))  # what Git cleaned up
        self.editor(EDRON, "house=7 100\n", "house=7 100\n33170,31801 house=7 100\n")
        self.write(path, saved((*castle[:4], 42), (*tower[:3], 250, 12), (*attic[:4], 6)))
        found = self.tool("import")
        self.assertIn("otservbr-house.xml\n  33170,31801,7  house 7 Castle  - size=40  + size=42\n  33171,31801,7  house 8 Tom & Co's Tower  - rent=100  + rent=250\n", found)
        self.assertIn("Changes: 1 squares, 2 houses in 2 files.", found)
        self.assertEqual((self.root / path).read_text(encoding="utf-8"), saved((*castle[:4], 42), (*tower[:3], 250, 9), attic))
        self.assertIn("No changes.", self.tool("import"))
        self.commit("edits")
        self.assertIn("house 8 Tom & Co's Tower  - rent=100  + rent=250", self.tool("history", "edron"))
        self.assertNotIn("house 7", self.tool("history", "33171,31801,7"))
        self.assertNotIn("house 8", self.tool("history", "thais"))
        self.write(f"{WORLD}/otservbr-zones.xml", '<zones>\n\t<zone name="arena" zoneid="1" />\n</zones>\n')
        self.assertIn('otservbr-zones.xml\n  - <zones/>\n  + <zones>\n  + <zone name="arena" zoneid="1" />\n', self.tool("diff"))

    def test_difference_between_two_other_files(self):
        self.tool("build")
        shutil.copy(self.root / WORLD / "otservbr.otbm", self.home / "old.otbm")
        self.editor(EDRON, "33171,31800 empty", "33171,31800 200")
        shutil.move(self.root / WORLD / "otservbr.otbm", self.home / "new.otbm")
        mine = TEMPLE.replace("32369,32242 100 ", "32369,32242 400 ")
        self.write(f"{WORLD}/{THAIS}", mine)
        self.tool("import", "--from", str(self.home / "new.otbm"), "--base", str(self.home / "old.otbm"))
        self.assertEqual((self.read(THAIS), self.read(EDRON)), (mine, CASTLE.replace("33171,31800 empty", "33171,31800 200")))

    def test_git_merges_square_by_square(self):
        self.tool("setup")
        self.git("checkout", "-q", "-b", "other")
        self.write(f"{WORLD}/{THAIS}", TEMPLE.replace("32368-32370,32241 flags=pz 100", "32368,32241 flags=pz 200\n32369-32370,32241 flags=pz 100"))
        self.commit("other")
        self.git("checkout", "-q", "main")
        self.write(f"{WORLD}/{THAIS}", TEMPLE.replace("32368-32370,32241 flags=pz 100", "32368-32369,32241 flags=pz 100\n32370,32241 flags=pz 300"))
        self.commit("mine")
        self.git("merge", "-q", "-m", "merge", "other")
        self.assertIn("32368,32241 flags=pz 200\n32369,32241 flags=pz 100\n32370,32241 flags=pz 300\n", self.read(THAIS))

        self.git("checkout", "-q", "-b", "third", "HEAD~1")
        self.write(f"{WORLD}/{THAIS}", self.read(THAIS).replace("32370,32241 flags=pz 300", "32370,32241 flags=pz 301"))
        self.commit("third")
        self.git("checkout", "-q", "main")
        self.write(f"{WORLD}/{THAIS}", self.read(THAIS).replace("32370,32241 flags=pz 300", "32370,32241 flags=pz 302"))
        self.commit("fourth")
        self.assertIn("CONFLICT", self.git("merge", "-m", "merge", "third", code=1))
        self.assertIn("has a merge conflict", self.tool("build", code=1))

    def conflict(self, root):
        """Two branches give one square different items; the merge of `theirs` into this worktree stops."""
        self.git("checkout", "-q", "-b", "theirs", root=root)
        self.tool("open", "32369,32242,7", root=root)
        self.write(f"{WORLD}/{THAIS}", TEMPLE.replace("32369,32242 100 ", "32369,32242 300 "), root=root)
        self.commit("theirs", root=root)
        self.git("checkout", "-q", "-", root=root)
        self.write(f"{WORLD}/{THAIS}", TEMPLE.replace("32369,32242 100 ", "32369,32242 400 "), root=root)
        self.commit("ours", root=root)
        self.assertIn("CONFLICT", self.git("merge", "-m", "merge", "theirs", root=root, code=1))

    def test_a_conflict_is_resolved_as_the_guide_says(self):
        self.tool("setup", "--lean")
        tree = self.home / "tree"
        self.git("worktree", "add", "-q", str(tree), "-b", "work")
        self.conflict(tree)
        for command in ("build", "import"):
            self.assertRegex(self.tool(command, root=tree, code=1), "merge conflict|nothing was built")
        self.assertIn("cannot read '<<<<<<< ours'", self.tool("check", root=tree, code=1))
        text = self.read(THAIS, root=tree)
        self.write(f"{WORLD}/{THAIS}", text[:text.index("<<<<<<<")].replace("32369,32242 400 ", "32369,32242 300 "), root=tree)
        self.tool("check", "--fix", root=tree)
        self.git("add", "--sparse", f"{WORLD}/{THAIS}", root=tree)
        self.git("commit", "-q", "--no-edit", root=tree)
        self.assertEqual(self.git("status", "--short", root=tree), "")
        self.assertIn("32369,32242 300 ", self.git("show", f"HEAD:{WORLD}/{THAIS}", root=tree))

    def test_a_merge_stops_when_the_driver_cannot_run(self):
        self.tool("setup")
        driver = self.git("config", "merge.worldmap.driver").strip()
        self.git("config", "merge.worldmap.driver", driver.replace(Path(sys.executable).as_posix(), "/no/such/python"))
        with self.assertRaises(AssertionError) as failure:
            self.conflict(self.root)
        self.assertNotIn("CONFLICT", str(failure.exception))
        self.assertEqual(self.git("status", "--short"), "")
        self.assertIn("32369,32242 400 ", self.read(THAIS))

    def test_commits_are_checked_as_staged(self):
        self.tool("setup")
        self.write(f"{WORLD}/{THAIS}", TEMPLE + "32372,32242 999\n")
        self.git("add", "-A")
        self.write(f"{WORLD}/{THAIS}", TEMPLE)
        self.assertIn("item 999", self.git("commit", "-m", "still the bad one", code=1))
        self.write(f"{WORLD}/{THAIS}", TEMPLE + "32372,32242 100\n")
        self.git("add", "-A")
        self.write(f"{WORLD}/{EDRON}", "half done\n")
        self.git("commit", "-q", "-m", "good")

    def test_staged_houses_come_from_the_commit(self):
        self.tool("setup")
        houses = f"{WORLD}/otservbr-house.xml"
        self.write(f"{WORLD}/{EDRON}", CASTLE + "33172,31800 house=8 100\n")
        self.git("add", "-A")
        self.write(houses, '<houses><house houseid="7"/><house houseid="8"/></houses>\n')
        self.assertIn("house 8 is not in otservbr-house.xml", self.git("commit", "-m", "a square of a house the commit lacks", code=1))
        self.git("add", "-A")
        self.write(houses, "<houses/>\n")
        self.git("commit", "-q", "-m", "the square and its house")

    def test_setup_keeps_other_hooks_and_open_work(self):
        hook = self.root / ".git/hooks/pre-commit"
        hook.parent.mkdir(exist_ok=True)
        mine = "#!/bin/sh\necho mine\npython tools/worldmap check --staged\n"
        hook.write_text("#!/bin/sh\necho mine\n", encoding="utf-8", newline="\n")
        self.assertIn("already a pre-commit hook", self.tool("setup"))
        hook.write_text(mine, encoding="utf-8", newline="\n")
        self.assertNotIn("already", self.tool("setup"))
        self.assertEqual(hook.read_text(encoding="utf-8"), mine)
        self.write(f"{WORLD}/{THAIS}", TEMPLE + "32372,32242 100\n")
        self.assertIn("commit them before", self.tool("setup", "--lean", code=1))
        self.assertIn("32372,32242 100\n", self.read(THAIS))

    def test_files_that_do_not_belong_to_the_grid(self):
        for path in (THAIS + ".orig", "map/32256-32128/07.spawn", "map/32400-32240/07.map", "map/notes/07.map", "map/32256-32128/7.map", "map/07/32256-32128.map",
                     "map/32256-32128/-1.map"):
            self.write(f"{WORLD}/{path}", "# area 32400,32240,7 size 128\n32400,32240 100\n")
            self.assertIn("is not a file of the world text", self.tool("build", code=1))
            (self.root / WORLD / path).unlink()
        floor = "map/32256-32128/16.map"  # a header that matches its name, so only the floor is wrong; it would land on floor 0
        self.write(f"{WORLD}/{floor}", "# area 32256,32128,16 size 128\n32300,32200 100\n")
        self.assertIn("is not a file of the world text", self.tool("build", code=1))
        self.assertIn("is not a file of the world text", self.tool("check", code=1))
        (self.root / WORLD / floor).unlink()
        self.tool("build")

    def test_a_save_during_the_import_is_not_lost(self):
        spec = importlib.util.spec_from_file_location("worldmap_tool", self.root / "tools/worldmap/__main__.py")
        tool = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(tool)
        repo = tool.Repository(self.root)
        self.tool("build")
        self.editor(THAIS, "32369,32242 100 ", "32369,32242 300 ")
        read, write = tool.map_changes, tool.apply
        save = lambda old, new: self.editor(THAIS, f"32369,32242 {old} ", f"32369,32242 {new} ")
        tool.map_changes = lambda *given: (read(*given), save(300, 301))[0]
        real, tool.MapFile = tool.MapFile, lambda path: Whole(real, path)
        with contextlib.redirect_stdout(io.StringIO()):
            with self.assertRaisesRegex(otbm.MapError, "saved again"):
                tool.import_saved(repo)
            tool.map_changes, tool.apply = read, lambda *given: (write(*given), save(301, 302))[0]
            tool.import_saved(repo)
            tool.apply = write
            tool.import_saved(repo)
        self.assertIn("32369,32242 302 ", self.read(THAIS))

    def test_a_save_during_the_build_is_not_lost(self):
        spec = importlib.util.spec_from_file_location("worldmap_tool", self.root / "tools/worldmap/__main__.py")
        tool = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(tool)
        repo = tool.Repository(self.root)
        self.tool("build")
        self.write(f"{WORLD}/{EDRON}", CASTLE + "33172,31800 100\n")
        read = repo.items
        repo.items = lambda: (read(), self.editor(THAIS, "32369,32242 100 ", "32369,32242 300 "))[0] if sys._getframe(1).f_code.co_name == "build_map" else read()
        with contextlib.redirect_stdout(io.StringIO()), self.assertRaisesRegex(otbm.MapError, "was not replaced"):
            tool.build(repo)
        self.assertIn("32369,32242,7", self.tool("import"))
        self.assertIn("32369,32242 300 ", self.read(THAIS))

    def test_a_save_while_the_build_looks_at_the_map_is_not_lost(self):
        spec = importlib.util.spec_from_file_location("worldmap_tool", self.root / "tools/worldmap/__main__.py")
        tool = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(tool)
        self.tool("build")
        target = self.root / WORLD / "otservbr.otbm"
        os.utime(target, (1, 1))  # only the date changed, so the build reads the whole file
        self.write(f"{WORLD}/{EDRON}", CASTLE + "33172,31800 100\n")
        read = tool.file_digest
        tool.file_digest = lambda path: (read(path), self.editor(THAIS, "32369,32242 100 ", "32369,32242 300 "))[0]
        repo = tool.Repository(self.root)
        with contextlib.redirect_stdout(io.StringIO()), self.assertRaisesRegex(otbm.MapError, "was not replaced"):
            tool.build(repo)
        self.assertIn("32369,32242,7", self.tool("import"))

    def test_a_stopped_build_leaves_the_state_of_another_program(self):
        repo = Repository(self.root)
        state = self.root / WORLD / "otservbr.otbm.state"
        repo.save_state({"next": 1})
        repo.undo_state({"next": 1}, {"old": 1})
        self.assertEqual(json.loads(state.read_text()), {"old": 1})
        state.write_text('{"of": "the server"}')
        repo.undo_state({"next": 1}, {"old": 1})
        self.assertEqual(json.loads(state.read_text()), {"of": "the server"})

    def test_the_file_of_a_conflicting_import_survives_the_next_build(self):
        self.tool("build")
        self.editor(THAIS, "32369,32242 100 ", "32369,32242 300 ")
        edited = (self.root / WORLD / "otservbr.otbm").read_bytes()
        self.write(f"{WORLD}/{THAIS}", TEMPLE.replace("32369,32242 100 ", "32369,32242 400 "))
        self.tool("import", code=1)
        self.git("checkout", "-q", ".")
        self.assertIn("is now otservbr.otbm.conflict", self.tool("build"))
        self.assertEqual((self.root / WORLD / "otservbr.otbm.conflict").read_bytes(), edited)
        self.assertEqual(self.git("status", "--short"), "")
        self.editor(THAIS, "32369,32242 100 ", "32369,32242 301 ")
        self.write(f"{WORLD}/{THAIS}", TEMPLE.replace("32369,32242 100 ", "32369,32242 400 "))
        self.tool("import", code=1)
        self.git("checkout", "-q", ".")
        self.assertIn("is now otservbr.otbm.conflict2", self.tool("build"))  # the first one is still there
        self.assertEqual((self.root / WORLD / "otservbr.otbm.conflict").read_bytes(), edited)
        self.tool("import", "--from", f"{WORLD}/otservbr.otbm.conflict", "--base", f"{WORLD}/otservbr.otbm")
        self.assertIn("32369,32242 300 ", self.read(THAIS))

    def test_a_damaged_cache_and_a_new_ground_item(self):
        self.tool("build")
        target = self.root / WORLD / "otservbr.otbm"
        built = target.read_bytes()
        for path in (self.root / ".git/worldmap").rglob("*.*" if os.name == "nt" else "*"):
            if path.is_file():
                path.write_bytes(bytes(path.stat().st_size))
        self.tool("build", "--discard")
        self.assertEqual(target.read_bytes(), built)
        (self.root / "data/items/appearances.dat").write_bytes(b"".join(object_entry(number, number in (100, 200)) for number in range(100, 401)))
        self.assertIn("otservbr.otbm", self.tool("build"))
        self.assertIn("already match", self.tool("build"))

    def test_git_merges_towns_and_broken_files_like_any_text(self):
        self.tool("setup")
        town = 'town 8 32369,32241,7 "Thais"\n'
        self.git("checkout", "-q", "-b", "other")
        self.write(f"{WORLD}/map/world.txt", HEADER.replace(town, 'town 2 33170,31800,7 "Edron"\n' + town) + 'waypoint 33170,31800,7 "castle"\n')
        self.write(f"{WORLD}/{EDRON}", CASTLE + "banana\n")
        self.git("commit", "-qam", "other", "--no-verify")
        self.git("checkout", "-q", "main")
        self.write(f"{WORLD}/map/world.txt", HEADER.replace("35143,34812", "40000,40000"))
        self.commit("mine")
        self.assertIn("cannot read 'banana'", self.git("merge", "-m", "merge", "other", code=1))  # the hook checks merges too
        self.git("commit", "-q", "--no-edit", "--no-verify")
        for part in ("size 40000,40000", "Edron", "castle", "Thais"):
            self.assertIn(part, self.read("map/world.txt"))
        self.git("reset", "-q", "--hard", "HEAD~1")
        self.write(f"{WORLD}/{EDRON}", CASTLE + "33172,31800 100\n")
        self.commit("same place")
        self.git("merge", "-m", "merge", "other", code=1)
        self.assertIn("<<<<<<<", self.read(EDRON))
        self.assertIn("banana", self.read(EDRON))

    def test_a_lean_worktree_builds_edits_and_commits(self):
        self.tool("setup", "--lean")
        self.assertEqual(sorted(path.name for path in (self.root / WORLD / "map").iterdir()), ["areas.txt", "world.txt"])
        tree = self.home / "tree"
        self.git("worktree", "add", "-q", str(tree), "-b", "work")
        self.assertFalse((tree / WORLD / THAIS).exists())
        self.assertTrue((tree / WORLD / "otservbr-house.xml").exists())
        self.assertNotIn("Building", self.tool("build") and self.tool("build", root=tree))  # the cache is shared
        self.editor(THAIS, "32369,32242 100 ", "32369,32242 100 300 ", root=tree)
        self.tool("import", root=tree)
        self.assertFalse((tree / WORLD / EDRON).exists())
        self.write("data-otservbr-global/scripts/door.lua", "-- door\n", root=tree)
        self.commit("map and script", root=tree)
        self.assertEqual(self.git("show", "--name-only", "--format=", root=tree).split(), ["data-otservbr-global/scripts/door.lua", f"{WORLD}/{THAIS}"])
        self.assertEqual(self.git("status", "--short", root=tree), "")
        self.assertIn("map/33152-31744 (Edron Castle)", self.tool("open", "33170,31800,7", root=tree))
        self.assertEqual(self.read(EDRON, root=tree), CASTLE)
        self.assertIn("map/32256-32128 (Thais City, Fibula)", self.tool("open", "thais", "city", root=tree))
        self.assertIn("nothing is mapped at 'venore'", self.tool("open", "venore", root=tree, code=1))

    def test_check_finds_mistakes_and_guards_commits(self):
        self.tool("setup")
        self.write(f"{WORLD}/{THAIS}", TEMPLE + "32372,32242 house=9 100 999(uid=1 to=1,1,7) 200(uid=1)\n32373,32242 100\n32374,32242 100\n")
        found = self.tool("check", code=1)
        for part in ("house 9 is not in", "item 999 is not in appearances.dat", "unique id 1 is also at", "leads to 1,1,7",
                     f"{THAIS}: not in the standard form"):
            self.assertIn(part, found)
        self.git("add", "-A")
        self.git("commit", "-q", "-m", "bad", code=1)
        self.write(f"{WORLD}/{THAIS}", TEMPLE + "32373,32242 100\n32374,32242 100\n")
        self.tool("check", "--fix")
        self.assertIn("32373-32374,32242 100\n", self.read(THAIS))
        self.commit("good")

    def test_unique_ids_of_other_files(self):
        self.write(f"{WORLD}/{EDRON}", CASTLE + "33172,31800 200(uid=77)\n")
        self.commit("first")
        self.write(f"{WORLD}/{THAIS}", TEMPLE + "32373,32242 200(uid=77)\n")
        self.git("config", "grep.lineNumber", "true")
        self.assertIn(f"unique id 77 is also at {EDRON}", self.tool("check", "--against", "HEAD", code=1))
        self.write(f"{WORLD}/{THAIS}", TEMPLE + "32373,32242 200(uid=78)\n")
        self.tool("check", "--against", "HEAD")
        self.commit("second")
        self.write(f"{WORLD}/{THAIS}", TEMPLE + "32373-32374,32242 200(uid=78)\n")
        self.assertIn("32373,32242,7: unique id 78 is also at 32374,32242,7", self.tool("check", "--against", "HEAD", code=1))

    def test_names_of_areas(self):
        self.tool("build")
        self.write(f"{WORLD}/map/areas.txt", AREAS + "32400-32240 Nowhere\n32256-32128 Again\n33024-31744\n")
        self.assertIn("already match", self.tool("build"))
        found = self.tool("check", code=1)
        for number in (4, 5, 6):
            self.assertIn(f"map/areas.txt:{number}: expected", found)
        self.write(f"{WORLD}/map/areas.txt", AREAS.replace("Edron Castle", "Castle of Edron"))
        self.write(f"{WORLD}/{EDRON}", CASTLE + "33172,31800 100\n")
        self.write(f"{WORLD}/map/world.txt", HEADER.replace("town 8 32369,32241,7", "town 8 32369,32242,7"))
        self.assertIn('map/world.txt\n  - town 8 32369,32241,7 "Thais"\n  + town 8 32369,32242,7 "Thais"\n', self.tool("diff"))
        self.assertIn("33152-31744 (Castle of Edron)\n  33172,31800,7  + square 100:stone-floor\n", self.tool("diff"))
        self.tool("check")

    def test_show_diff_and_picture(self):
        self.assertIn("32369,32241  flags=pz 100:stone-floor", self.tool("show", "32369,32241,7", "1"))
        self.write(f"{WORLD}/{THAIS}", TEMPLE.replace("32369,32242 100 ", "32369,32242 300 "))
        self.assertIn("32369,32242,7  - 100:stone-floor  + 300:thing\n", self.tool("diff"))
        self.tool("picture", "out.png")
        self.assertEqual((self.root / "out.png").read_bytes()[:8], b"\x89PNG\r\n\x1a\n")

    def test_a_line_says_what_left_and_what_came(self):
        lines = lambda: self.tool("diff").split(" (Thais City, Fibula)\n")[1].splitlines()
        for old, new, line in (
                ("flags=pz 100", "flags=pz,nologout 100", "  32368-32370,32241,7  - flags=pz  + flags=pz,nologout"),
                ("count=3", "count=9", '  32369,32242,7  - 200:thing(aid=5 text="a \\"sign\\"\\n(1)")[201:thing(count=3) 202:thing[203:thing]]'
                                       '  + 200:thing(aid=5 text="a \\"sign\\"\\n(1)")[201:thing(count=9) 202:thing[203:thing]]'),
                ("32368-32370,", "32368-32369,", "  32370,32241,7  - square flags=pz 100:stone-floor"),
                ("32369,32242 100 ", "32369,32242 100 300 300 ", "  32369,32242,7  + 300:thing 300:thing")):
            self.write(f"{WORLD}/{THAIS}", TEMPLE.replace(old, new))
            self.assertEqual(lines()[0], line)
        self.assertEqual(lines()[1:], ["Items: +2 thing (300)", "Changes: 1 squares in 1 files."])
        self.write(f"{WORLD}/{THAIS}", TEMPLE + "32372,32242 100 300 200\n")
        self.commit("two things")
        self.write(f"{WORLD}/{THAIS}", TEMPLE + "32372,32242 100 200 300\n")
        self.assertEqual(lines(), ["  32372,32242,7  other order: 100:stone-floor 200:thing 300:thing", "Changes: 1 squares in 1 files."])

    def test_history_of_a_place(self):
        self.write(f"{WORLD}/{THAIS}", TEMPLE.replace("32369,32242 100 ", "32369,32242 100 300 "))
        self.commit("a thing in Thais")
        self.write(f"{WORLD}/{EDRON}", CASTLE + "33172,31800 100\n")
        self.commit("floor in Edron")
        self.write(f"{WORLD}/{THAIS}", self.read(THAIS) + "32383,32250 100\n")
        titles = lambda *arguments: re.findall(r"^=== (?:\w{10} \d{4}-\d\d-\d\d \d\d:\d\d Test: )?(.+)", self.tool("history", *arguments), re.M)
        self.assertEqual(titles(), ["not committed yet", "floor in Edron", "a thing in Thais", "start"])
        self.assertEqual(titles("thais", "city"), ["not committed yet", "a thing in Thais", "start"])
        self.assertEqual(titles("32369,32242,7"), ["a thing in Thais", "start"])
        self.assertEqual(titles("32384,32250,7", "--radius", "1"), ["not committed yet"])  # the square is in the next file
        self.assertEqual(titles("33172,31800,7", "--since", "2 days ago"), ["floor in Edron"])
        self.assertEqual(titles("33172,31800,8"), [])
        self.assertIn("  32369,32242,7  + 300:thing\nItems: +1 thing (300)\nChanges: 1 squares in 1 files.\n", self.tool("history", "32369,32242,7"))
        self.assertIn("  33171,31800,7  + square empty\nChanges: 1 squares in 1 files.\n", self.tool("history", "33171,31800,7"))  # nothing of its neighbours
        self.write(f"{WORLD}/{EDRON}", "broken\n")
        self.git("add", "-A")
        self.git("commit", "-q", "--no-verify", "-m", "nobody checked this")
        self.git("revert", "--no-commit", "HEAD")
        self.git("commit", "-q", "--no-verify", "-m", "repaired")
        self.assertEqual(titles("edron")[:3], ["repaired", "nobody checked this", "floor in Edron"])
        self.assertIn("nothing is mapped", self.tool("history", "venore", code=1))


if __name__ == "__main__":
    unittest.main()
