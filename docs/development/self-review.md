# Self-review with the Agent Toolkit

`/self-review` is a skill for AI coding agents. A second agent, which did not see how the change was
made, looks for problems in your branch before a maintainer reviews it. You decide what to do with each
finding, and the skill writes a short report.

Canary requires the report when AI wrote code in the pull request. The
[contributing guide](../../CONTRIBUTING.md#self-review-report) lists the exceptions. It does not replace
testing or the review by a maintainer.

The skill belongs to the [Agent Toolkit](https://github.com/eai-org/agent-toolkit) (MIT),
and the idea comes from [AzerothCore](https://www.azerothcore.org/wiki/agentic-engineering). Canary
only keeps its own [rules](../../.agents/docs/self-review-rules.md), which the skill reads by itself.

## Install

Only two skills are needed: `self-review` and `fresh-eyes-review`, which the first one uses. Run this
outside the Canary folder. On Windows, use Git Bash.

```sh
git clone https://github.com/eai-org/agent-toolkit.git
cd agent-toolkit
```

For Codex and other agents that read `~/.agents/skills`:

```sh
mkdir -p ~/.agents/skills
cp -R skills/self-review skills/fresh-eyes-review ~/.agents/skills/
```

For Claude Code:

```sh
mkdir -p ~/.claude/skills
cp -R skills/self-review skills/fresh-eyes-review ~/.claude/skills/
```

To update, run `git pull` in that clone, delete the two installed folders and copy them again.

The toolkit also has an `install.sh`. It installs every skill and, for Claude Code, a hook that updates
them each day. Use `--no-auto-update` if you do not want the hook.

## Use

1. Commit your work. The review needs a commit, so uncommitted changes stop it.
2. In the Canary folder, start a new session and run `/self-review` in Claude Code or `$self-review` in
   Codex. Use a strong model: weak models miss problems and report false ones.
   The agent first says which branch it compares with. It must be `main` of opentibiabr/canary. If you
   work in a fork, add the main repository once, so an old `main` in your fork is not used:
   `git remote add upstream https://github.com/opentibiabr/canary.git`
3. For each finding, choose one:
   - **fix**: the agent changes the code. Read the change and test it again.
   - **dismiss**: the finding is wrong or does not matter here. Give a reason a maintainer can check.
   - **defer**: it is real, but belongs to another pull request or issue.
4. If something was fixed, commit it when the agent asks. A new round then checks the fixes, at most
   three rounds per run.
5. Check that the commit after **Reviewed** in the report is the last code commit you pushed. If a
   later commit is not in the review, run the skill once more, except for the small changes listed in
   the contributing guide.
6. Paste the newest report into the pull request. It is in `.agents/plans/<name>/`, which Git ignores:
   `<name>.SELF-REVIEW.md`, then `-2`, `-3` and so on.

Tip: open the pull request as a draft before the review. The skill then also checks its title and
description. Without a pull request it checks only the code and the commit titles.

A small change usually needs one or two rounds. Each round uses your own agent plan or credits.
It also copies the repository to the temporary folder of your system: about 250 MB with a normal clone,
much more if your clone has many remotes. You can delete these copies after the review.

If you push more code later, run it again, except for the small changes listed in the contributing guide.
It usually reviews only what changed, but can review everything after a rebase or a merge of `main`.
