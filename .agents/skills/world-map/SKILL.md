---
name: world-map
description: Read, search, explain, edit and check the Canary world map, which is text in data-otservbr-global/world/map. Use for map bugs, wrong or missing tiles and items, teleports, a question about a position, a review of a map change, or help for a person who edits the map in the map editor.
---

# World map

The world map is text in Git. `tools/worldmap` builds `otservbr.otbm` from it and writes edits of the map editor back. Format and commands: `docs/maps/world-source.md`. Steps for a person who never used Git: `docs/maps/contributing-to-the-map.md`.

The person may be new to all of this. Use short sentences, run the commands for them, and say what you changed by position.

## Before you change anything

1. Run `git status`. Stay off `main`: create a branch.
2. Run `python tools/worldmap build` (`python3` on Linux and macOS). If it refuses because the map was saved and not imported, run `import` first: that is work of the person. Never use `build --discard` without asking; it throws that work away.
3. Ask the person to close the map in the editor. What they save later from the old map still counts as their edit.

## Find and read

Do not read whole map files or search the whole folder into the chat: the text has about 190 MB.

- `python tools/worldmap open thais` or `open 32369,32241,7`: the folders of a place.
- `python tools/worldmap show 32369,32241,7 5`: the squares around a position, with item names. Use this first.
- `python tools/worldmap history 32369,32241,7 --radius 5`: who changed it and why.
- `git grep -n -E "pattern" -- data-otservbr-global/world/map/32256-32128`: search inside one folder.
- Item names are in `data/items/items.xml`.

A position such as 32369,32241,7 is in the folder whose name is the largest multiple of 128 not above each number, `32256-32128`, and in the file of the floor, `07.map`. Floor 7 is the ground, smaller is higher, 8 and more is underground.

## Edit

- One line is one square or a run of equal neighbours: `32369-32372,32240 flags=pz 409`. To change one square of a run, split the run. Each square appears once in a file.
- Items are in stacking order, the ground first, then borders, walls and the rest. Keep the order and the attributes (`aid`, `uid`, `to`, contents in `[ ]`) of everything that you were not asked to change.
- Scripts use action ids, unique ids and positions. Before you move or remove a square that has one, or a teleport, door, lever or chest, search `data-otservbr-global` and `data` for the id and the position.
- Take item ids from squares near it that already look right. Never guess an id by its name, and never write one that is not in the map or in `items.xml`.
- Change only the squares asked for. Do not reorder, clean or "improve" the rest.
- For many squares, write a small script that uses `parse` and `render` of `tools/worldmap/otbm.py`, and do not commit the script.
- Creatures, NPCs, houses and zones are in the XML files beside the map. A new house square needs the house in `otservbr-house.xml`.

## Evidence

- The real game decides: an official picture or page, the map that the official client shows, a screenshot or recording of the real game. Ask the person for one when there is none. Say which one you used, with its link or origin.
- A wiki helps to find the place. It does not prove a single square.
- Never take squares from the map of another server, and never name one as the source.
- You do not see the game. For each square, know whether it was **seen** in the evidence, **copied** from the same pattern beside it, or **guessed**. Say so, and do not send guessed squares as finished work.
- Do not invent an area. A new place is drawn in the editor by a person. If they ask you for a draft anyway, keep it out of the pull request until they corrected it in the editor and compared it with the real place.

## Check and hand over

1. `python tools/worldmap check --fix`, then `python tools/worldmap check`: no errors. Read the notes too.
2. `python tools/worldmap diff`: every square in the list must be one that was asked for. Undo the others.
3. `python tools/worldmap build`, and ask the person to look at the place in the editor. `python tools/worldmap picture out.png` draws before and after; do not commit the picture.
4. Report the positions, what left and what came, the evidence, and what is a guess or was not tested.
5. Commit as `fix(map): ...` or `feat(map): ...`, without an `.otbm` file. In the pull request, fill in the "AI assistance" section and add the self-review report (`docs/development/self-review.md`).

## Review a map change

Run `python tools/worldmap diff main` and look for: squares far from the stated place, lost attributes or container contents, lost house numbers or `pz` flags, a changed teleport target, holes in a floor, blocked paths, XML changes that the description does not mention, and no evidence for what the real place looks like.
