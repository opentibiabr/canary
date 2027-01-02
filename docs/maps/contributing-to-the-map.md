# Change the map and send it: step by step

This guide is for people who know the map editor and never used Git. At the end, your change is a pull request on GitHub. You need no C++ and no server.

How it works, in short:

1. The map lives in the repository as many small text files. Nobody sends an `.otbm` file.
2. A tool turns the text into `otservbr.otbm`. You open that file in the map editor, as always.
3. After you save, the same tool writes only what you changed back to the text.
4. You send the changed text. Others can see every square you touched, and two people can work on the map at the same time.

The whole reference, with every command, is in [The world map as text](world-source.md).

## Install once

| Program | For what |
| --- | --- |
| [GitHub account](https://github.com/signup) | Your changes are sent in your name |
| [GitHub Desktop](https://desktop.github.com) | Downloads the project and sends your changes, with buttons |
| [Git](https://git-scm.com/downloads) | The map tool needs it. Accept the options that the installer suggests |
| [Python](https://www.python.org/downloads) 3.10 or newer | Runs the map tool. On Windows, download the **standalone installer** (the **Windows installer (64-bit)** of the newest version in [this list](https://www.python.org/downloads/windows/)) and tick **Add python.exe to PATH** on its first screen |
| [Canary Map Editor](https://github.com/opentibiabr/remeres-map-editor/releases/latest) | Opens the map |
| [Client files](https://github.com/dudantas/tibia-client/releases/latest) | The editor shows the items with them. Download the file whose name starts with `tibia-client` and extract it |

Close and open GitHub Desktop again after installing Git and Python.

## Get the project once

1. Open <https://github.com/opentibiabr/canary> and press **Fork**, then **Create fork**. This is your own copy on GitHub.
2. In GitHub Desktop: **File > Clone repository**, choose `your-name/canary` and press **Clone**. It takes some minutes.
3. When it asks how you plan to use the fork, choose **To contribute to the parent project**.
4. Press **Repository > Open in Command Prompt** (or **Terminal**). A black window opens in the right folder. Type this and press Enter:

   ```sh
   python tools/worldmap setup
   ```

On Linux and macOS, type `python3` instead of `python` in every command of this guide.

## Every time you change the map

### 1. Start from the newest map

1. Open your fork on GitHub, in the browser. Press **Sync fork**, then **Update branch** if the button appears. Without this, your copy stays old.
2. In GitHub Desktop, choose the branch `main` and press **Fetch origin**. Press **Pull origin** if the button appears.
3. **Branch > New branch**. Give it a short name that says what you will do, such as `fix-thais-bridge`. Choose **upstream/main** if it asks where to start.

One branch is one change. For another change, make another branch.

### 2. Build the map

In the black window:

```sh
python tools/worldmap build
```

The first time takes about a minute. Later it takes seconds. If the folder already had an `otservbr.otbm`, the first build keeps it as `otservbr.otbm.before-build`.

### 3. Edit

1. Open `data-otservbr-global/world/otservbr.otbm` in the map editor. If it asks for the client, choose the folder of the client files.
2. Make your change and save with **File > Save**. Do not use another name or folder.

Change only what you came to change. Ten small pull requests are accepted faster than one big one.

### 4. Write the change to the text

```sh
python tools/worldmap import --all
python tools/worldmap check
```

`import` shows what you changed, such as:

```text
32256-32128 (Thais City, Thais Surroundings)
  32369,32241,7  + 3035:platinum-coin(count=5)
Items: +1 platinum coin (3035)
Changes: 1 squares in 1 files.
```

If it says `No changes`, the editor has already written your change to the text. Run `python tools/worldmap diff --all` to see the same list.

`+` is what came to the square and `-` is what left it. **Read this list.** If it has places that you did not touch, do not send it: see [Something went wrong](#something-went-wrong).

`check` looks for mistakes, such as an item that does not exist. Fix the lines that start with `error`.

### 5. Save it in Git

In GitHub Desktop, the **Changes** tab shows the changed files:

- `.map` files in `world/map`: your change. Keep them ticked.
- `otservbr-monster.xml`, `otservbr-npc.xml`, `otservbr-house.xml`, `otservbr-zones.xml`: keep them ticked only if you changed creatures, NPCs, houses or zones. The editor writes these files again every time, even with no change.

Below, write what you did in the first box, such as `fix(map): repair the bridge north of Thais`, and press **Commit**. If you left files without a tick, right-click them after the commit and choose **Discard changes**.

### 6. Send it

1. Press **Publish branch** (or **Push origin**).
2. Press **Preview Pull Request**, then **Create pull request**. The browser opens.
3. Say what you changed, the position (`x,y,z`), and how you know that it is right. Add a picture of the map before and after, and a picture of the real game when you have one.
4. Press **Create pull request**.

GitHub then checks the map and starts a server with it. In your first pull request, the checks may wait until a maintainer allows them. That is normal. Green is good. If it is red, open the check and read the last lines, or ask in the pull request.

Someone will review it. To change something they ask for, choose the same branch in GitHub Desktop, repeat steps 2, 3, 4 and 5 and press **Push origin**. The pull request updates by itself.

## Which changes are welcome

- Mistakes: missing or wrong walls, holes, blocked paths, wrong borders, wrong item.
- Places that are missing or differ from the real game, with a picture or a link that shows how it is.

Send only your own work. Do not copy from the map of another server or from a map whose author did not allow it. For a whole new area, open an issue first and ask, so that nobody does it twice.

## Try it in the game

It is not required, but it is the best test. With your own [server](../README.md), start it in this folder after step 4 and go to the place with `/pos x,y,z`. The command needs a character of the game master group. The [Docker quickstart](../docker/quickstart-for-beginners.md) does not help here: its image has the map of the version it was made from.

## With an AI assistant

An AI agent that works in the project folder (such as Claude Code, Codex, Copilot or Cursor) can read and change the text of the map. Tell it to follow the instructions of this project:

```text
Read .agents/skills/world-map/SKILL.md and follow it.
At 32369,32241,7 in Thais the bridge has a hole. Show me the squares around it,
tell me what is wrong, and fix only that. Then run the check and show me what changed.
```

It is good at small and repeated work: finding an item or a teleport, fixing one square, replacing a wrong item in an area, explaining a list of changes. It does not see the game. It will invent a new area if you let it, so draw new places in the editor.

Always open the result in the editor before you send it. Close the map in the editor while the AI works, then build and open it again. A pull request made with AI needs a [self-review report](../development/self-review.md).

## Something went wrong

| What happened | What to do |
| --- | --- |
| `python` is not recognized, or the Microsoft Store opens | Install Python again with the standalone installer and **Add python.exe to PATH** ticked, then open a new black window |
| `can't open file ... tools/worldmap` | The black window is in another folder. Open it from GitHub Desktop: **Repository > Open in Command Prompt** |
| `build` says that the map was saved and not imported | If you saved an edit in the editor, it is still only in the `.otbm`: run `python tools/worldmap import` to keep it. If you did not edit it, the file is another map, such as one that an older server downloaded: run `python tools/worldmap build --discard`. Do not import that one, it can undo the work of other people |
| The list shows places you did not touch, or you want to start again | In GitHub Desktop, right-click the changed files and choose **Discard changes**. Then run `python tools/worldmap build --discard`. This throws away everything that has no commit |
| The editor shows unknown items | The client files are older than the map. Download the [latest](https://github.com/dudantas/tibia-client/releases/latest) |
| GitHub says that the branch has conflicts | Someone changed the same squares. Say so in the pull request and ask for help |

If it is something else, ask in the pull request or on [Discord](https://discord.com/invite/gvTj5sh9Mp). Copy the whole text of the black window. Nothing that you do in your fork can break the project.
