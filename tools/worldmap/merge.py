"""Three-way merge by square instead of by line, for Git and for maps saved by the editor."""
from pathlib import Path
import subprocess
import tempfile

import otbm


def merge_lines(base, ours, theirs, names=("ours", "theirs")):
    """The usual merge of Git, for text that is not a grid of squares."""
    with tempfile.TemporaryDirectory() as folder:
        paths = [Path(folder, name) for name in ("ours", "base", "theirs")]
        for path, text in zip(paths, (ours, base, theirs)):
            path.write_bytes(text.encode())
        result = subprocess.run(["git", "merge-file", "-p", "-L", names[0], "-L", "base", "-L", names[1], *map(str, paths)],
                                stdout=subprocess.PIPE)
    return result.stdout.decode(), ["both sides changed the same lines"] if result.returncode else []


def merge(path, base, ours, theirs, names=("ours", "theirs")):
    """Texts of one file -> (merged text, [description of each conflict])."""
    if ours == theirs or theirs == base:
        return ours, []
    if ours == base:
        return theirs, []
    if path.endswith(".txt"):
        return merge_lines(base, ours, theirs, names)
    old, mine, other = (otbm.parse(text, path) for text in (base, ours, theirs))
    result, conflicts = dict(mine), {}
    for key in old.keys() | mine.keys() | other.keys():
        before, here, there = old.get(key), mine.get(key), other.get(key)
        if here == there or there == before:
            continue
        if here == before:
            if there is None:
                del result[key]
            else:
                result[key] = there
        else:
            conflicts[key] = here, there
    text = otbm.render(result, path)
    if not conflicts:
        return text, []
    # The file keeps our side; the markers at its end show both, and every command refuses them until someone chooses.
    described = []
    for key, sides in sorted(conflicts.items()):
        place = f"{key[1]},{key[0]}"
        sides = [side or "(removed)" for side in sides]
        described.append(f"{place}: {names[0]} {sides[0]} | {names[1]} {sides[1]}")
        text += f"<<<<<<< {names[0]}\n{place} {sides[0]}\n=======\n{place} {sides[1]}\n>>>>>>> {names[1]}\n"
    return text, described
