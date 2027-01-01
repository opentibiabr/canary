# The world map as text

The world map is text files in Git. The server and the map editor still open the usual `otservbr.otbm`; it is built from the text, and Git ignores it. A map change and the script that needs it go in the same commit and the same pull request, and two people can work on the same area.

Creatures, NPCs, houses and zones stay in the XML files that the editor saves next to the map: `otservbr-monster.xml`, `otservbr-npc.xml`, `otservbr-house.xml` and `otservbr-zones.xml`.

You do not need any of this to run a server: [it builds the map by itself](#the-server-builds-it-too). The tool below is for changing the map.

New to Git? Follow [Change the map and send it: step by step](contributing-to-the-map.md). This page is the full reference.

[`tools/worldmap`](../../tools/worldmap/__main__.py) goes both ways. It needs Git and Python 3.10 or newer, and nothing else.

## First time in a clone

```sh
python tools/worldmap setup
python tools/worldmap build
```

`setup` teaches Git to merge the map square by square and checks every commit and merge that touches it. It is needed once per clone, and all worktrees share it. The first `build` takes about a minute. Later ones reuse the parts that did not change and take seconds, also in other worktrees.

If `otservbr.otbm` was already there, for example from a release, the first build keeps it as `otservbr.otbm.before-build`. Delete it when you no longer need it.

Run `build` again after every pull or branch change, before you open the editor. When nothing changed it takes a second and says so.

## The server builds it too

At every start the server looks at the sizes and dates of the text files:

| What it finds | What it does |
| --- | --- |
| Nothing changed | Opens `otservbr.otbm` at once. The look takes a fraction of a second |
| The text changed, or there is no `otservbr.otbm` | Builds the map and opens it. It takes seconds, needs no Python and gives the same file as `build` |
| `otservbr.otbm` has changes of the editor that were not imported | Opens it as it is and says so in the log. Nothing is overwritten |
| `otservbr.otbm` did not come from this text, such as one that was downloaded | The same. Move the file to another folder to get the map of the text |
| The text has a mistake, or a merge of Git left conflict markers in it | Says in the log which file is wrong, with the line when the mistake is in one, and opens the last map. If there is none, the server does not start until the text is fixed, or starts without a map when `worldConfiguration` is `"legacy"`. It does not download one |
| The last `import` ended in a conflict | Opens the map that you saved and says so in the log. The list that `import` printed and the markers in the text show the squares. Choose, then run `build` |
| The text is not there, or places of it are hidden | Opens the map that is there. If there is none, says so in the log, or downloads the one of `mapDownloadUrl` when `toggleDownloadMap` is on in `config.lua` |

The server reads the text only when it has to build. A map that it opens as it is, such as one with changes of the editor, hides a mistake in the text until the next build. `python tools/worldmap check` can find it earlier.

Only the map named `otservbr` has a text. The server and the tool keep what they built in `otservbr.otbm.state`, next to the map, so each one knows what the other did. Git ignores that file too.

## Change the map

1. `python tools/worldmap build`
2. Open `data-otservbr-global/world/otservbr.otbm` in the map editor, edit and save as usual.
3. `python tools/worldmap import` writes what you changed to the text and lists it, see [What changed](#what-changed).
4. `python tools/worldmap check`, then commit the changed files together with your scripts and the XML files that the editor saved.

Import before you edit the text of the same place by hand. If the server built the map from text that was never in Git, and that text changes again before the import, the tool has nothing left to compare with.

Import compares the saved map with the last build, not with the newest text. If you pulled other changes while the editor was open, both stay. If the same square changed on both sides, the file gets conflict markers, the command names the square, and nothing builds until someone chooses. The next build then keeps the saved map as `otservbr.otbm.conflict`, in case the choice was wrong.

`build` refuses to replace a map that was saved and not imported. `build --discard` builds again and replaces it anyway.

Small changes need no editor: edit the text and build.

The [Docker quickstart](../../docker/DOCKER.md) has the text in its image, and the server builds the map at the first start of each new container. Each release builds its map from the text.

## Let the editor do it

Remere's Map Editor can run steps 1 and 3 by itself when its Preferences > Editor has a Commands box:

| Field | Value |
| --- | --- |
| Before opening | `python ../../tools/worldmap build` |
| After saving | `python ../../tools/worldmap import --all` |
| Only for maps | `*/data-otservbr-global/world/otservbr.otbm` |

Opening the map then always opens the newest text, and every save also writes the text. The Command Output window lists what that save changed, and a click on a line goes to the square. The commands run in the folder of the map, so the same three values work in every clone and worktree that has this tool. With other servers on the same computer, make the last one narrower, such as `*/my-server/data-otservbr-global/world/otservbr.otbm`.

## What changed

The text in Git is the record of the map. `import`, `diff` and `history` read it and show the same list: `-` is what left a square and `+` is what came, with equal neighbours on one line. `square` means the whole square, `other order` the same items stacked differently. Houses are listed at their entry. The totals at the end say what the whole change added to the world and took from it, so something that only moved is not there.

```text
=== 5c0e7a9d21 2026-12-16 14:02 Maria: feat(maps): new floor at the fountain of Thais
32256-32128 (Thais City, Thais Surroundings)
  32376,32232,7  - square house=2918 flags=pz 4515:grass 1281:framework-wall 2605:blackboard
  32370-32373,32236,7  - 409:white-marble-floor  + 410:black-marble-floor
  32371,32237,7  + 2469:box[3031:gold-coin(count=5)]
Items: +4 black marble floor (410), -4 white marble floor (409), -1 blackboard (2605), +1 box (2469), -1 framework wall (1281), +1 gold coin (3031), -1 grass (4515)
Changes: 6 squares in 1 files.
```

- `python tools/worldmap history thais` lists every commit that changed an area: who, when and what. `history 32369,32241,7 --radius 5` does it for a few squares, `history` alone for the whole world, and `--since "2 weeks ago"` limits it. What has no commit yet comes first.
- `python tools/worldmap diff` is what has no commit yet. `diff <commit>`, with the commit that `git merge-base HEAD main` prints, is everything on this branch. `diff main` also shows, in reverse, what others changed on `main` since the branch started.
- `data-otservbr-global/world/otservbr-changes.log` is the diary of your computer: every import with its time, your name and the branch, also those you later threw away. It is not in Git.

Long lists stop at 40 lines; `--all` shows the rest.

## The files

Every 128x128 place of the world has a folder, and all its floors are in there:

```text
world/map/
  areas.txt         the areas in each folder, such as 32256-32128 Thais City, Thais Surroundings
  world.txt         size, towns and waypoints
  32256-32128/      starts at 32256,32128
    07.map            ground floor
    08.map            first floor underground
```

To find a place, search `areas.txt` or ask for it: `python tools/worldmap open port hope`. The folders have a position and not a name because areas touch and overlap: the position says where every square belongs, and nobody has to decide it. The names come from the map of the official client. Some folders, mostly caves and quest rooms, have none yet; add a line when you know one. The server does not read the names, so changing them is always safe.

In `07.map` one line is one square, or a run of equal neighbours:

```text
# area 32256,32128,7 size 128
32368,32240 flags=pz 410
32369-32372,32240 house=12 flags=pz 409 1949(to=32000,32001,7 aid=1000) 2469[3031(count=100) 3035]
```

Items are in stacking order, the ground first. Attributes follow an item in `( )` and the contents of a container in `[ ]`. `empty` is a square without items.

The editor counts the size of every house again on each save, and its versions do not count alike. The size sets the price of a house, so an import keeps the old one for every house whose squares did not change since the last commit. The small maps in `custom`, `quest`, `annual_events` and `world_changes` are still OTBM files.

## Other commands

| Command | What it does |
| --- | --- |
| `open thais`, `open 32369,32241,7` | The folders of an area or of a position |
| `show 32369,32241,7 5` | Squares around a position, with item names |
| `diff`, `diff A`, `diff A B` | What changed since the last commit, against a commit or branch, or between two revisions |
| `history thais`, `history 32369,32241,7` | Who changed an area or a square, when, and what |
| `picture out.png` | Before, after and what changed on this branch, one row per map file |
| `check` | Unknown items, houses that do not exist, repeated unique ids and teleports that lead nowhere, in what this branch changed |
| `check --all` | The same for the whole world; takes minutes |
| `check --fix` | Rewrites files edited by hand in the standard form |
| `import --from new.otbm --base old.otbm` | Applies the difference between two other maps, such as two public releases. With the wrong `--base` it also undoes newer work, so read the list it prints |

## Less disk space

The text takes about 190 MB in every worktree. `python tools/worldmap setup --lean` hides it in the current worktree and in the ones created from it, once every map change has a commit. Build, import, diff, merge and commit work the same, and an import puts only the files it changes on disk. To edit hidden text by hand, bring an area or a position back with all its floors:

```sh
python tools/worldmap open thais
```

`git sparse-checkout disable` brings everything back.

## When something goes wrong

- **A merge leaves a conflict in a map file.** The file has your version of each disputed square, and both versions between markers at the end. Put the line you want in its place, delete the markers, run `check --fix`, and `git add --sparse` the file. If the markers are in the middle of the text, `setup` was never run in that clone: abort the merge, run it and merge again.
- **A merge stops with `failed to execute internal merge`.** The Python that ran `setup` is gone, or the branch has no `tools/worldmap`. Nothing was merged; run `setup` again and merge again.
## Checks of the tool

```sh
python tools/worldmap/test_worldmap.py
```

The tests use small maps in temporary repositories. A change of the OTBM writer must also keep the real map identical: after a build, open it in the editor, save without editing, and `import` has to report no changes.

The server has its own writer in `src/map/world_map_text.cpp` and `src/map/world_map_build.cpp`. A change of the text format or of the OTBM writer goes in both, with the same bytes. When the same text gives another map than before, also raise the recipe version in both, so that existing maps are built again. `WorldMapBuildTest` compares a small map with the bytes of the tool.

In a pull request, the World Map workflow runs these tests and `check` on the changed squares, and writes what changed in its summary. The Linux build then lets the server build the whole map, starts it, and compares the file with the one of the tool.
