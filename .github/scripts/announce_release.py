#!/usr/bin/env python3
"""Announce a published GitHub release in Discord.

Reads the JSON of `gh release view TAG --json tagName,url,body` from the standard input. The webhook URL comes from
DISCORD_RELEASE_WEBHOOK and the optional role to mention from DISCORD_RELEASE_ROLE_ID.
"""

from __future__ import annotations

import argparse
import json
import os
import re
import sys
import urllib.error
import urllib.request


WEBHOOK_RE = re.compile(r"https://(?:\w+\.)?discord(?:app)?\.com/api/webhooks/\d+/[\w-]+", re.ASCII)
CONTRIBUTOR_RE = re.compile(r"^\* @(?P<name>\S+) made their first contribution in ")
CLIENT_RE = re.compile(r"\[(?P<label>Download Tibia Client [^\]]+)\]\((?P<url>https://[^)]+)\)")
# Changes in the release process itself, such as "feat(release): ...", only count as other changes.
TYPE_RE = re.compile(r"^(?P<type>[a-z]+)(?!\(release\))(?:\([^)]*\))?!?:\s*(?P<text>\S.*)$")

# Commit type, heading and space of each list. Discord accepts 4096 characters in the whole description.
SECTIONS = (
    ("feat", "New", 1800),
    ("fix", "Fixed", 1300),
    ("perf", "Faster", 400),
)
MAX_CONTRIBUTORS = 10
MAX_TITLE = 120
MAX_FIELD = 1024
EMBED_COLOR = 0xF5A623


def list_changes(entries: list[str], limit: int) -> str:
    lines: list[str] = []
    used = 0
    for entry in entries:
        if used + len(entry) + 1 > limit:
            break
        lines.append(entry)
        used += len(entry) + 1
    hidden = len(entries) - len(lines)
    if hidden:
        lines.append(f"- and {hidden} more")
    return "\n".join(lines)


def pull_number(url: str) -> int:
    return int(url.rpartition("/")[2])


def parse_change(line: str) -> tuple[str, str] | None:
    """Split "* title by @author in URL" into the title and the URL of the pull request."""
    if not line.startswith("* "):
        return None
    head, _, url = line[2:].rpartition(" in ")
    title, _, _ = head.rpartition(" by @")
    if not title or not url.startswith("https://") or not url.rpartition("/pull/")[2].isdigit():
        return None
    return title, url


def format_change(text: str, url: str) -> str:
    text = text[0].upper() + text[1:]
    if len(text) > MAX_TITLE:
        text = text[: MAX_TITLE - 3].rstrip() + "..."
    return f"- {text} ([#{pull_number(url)}]({url}))"


def welcome(contributors: list[str]) -> str:
    text = "Welcome to our new contributors: " + ", ".join(contributors[:MAX_CONTRIBUTORS])
    hidden = len(contributors) - MAX_CONTRIBUTORS
    return f"{text} and {hidden} more" if hidden > 0 else text


def build_links(release: dict) -> str:
    links = [
        f"[Release and downloads]({release['url']})",
        "[Documentation](https://docs.opentibiabr.com/home/welcome)",
        "[Support the project](https://docs.opentibiabr.com/home/donate)",
    ]
    if client := CLIENT_RE.search(release["body"]):
        link = f"[{client['label']}]({client['url']})"
        if len("\n".join([*links, link])) <= MAX_FIELD:
            links.insert(1, link)
    return "\n".join(links)


def build_payload(release: dict, role_id: str = "") -> dict:
    changes: dict[str, list[str]] = {kind: [] for kind, _, _ in SECTIONS}
    contributors: list[str] = []
    pulls: list[tuple[str, str]] = []
    others = 0
    for line in release["body"].splitlines():
        line = line.strip()
        if contributor := CONTRIBUTOR_RE.match(line):
            contributors.append(contributor["name"])
            continue
        if change := parse_change(line):
            pulls.append(change)

    # The notes group the pull requests by label. The newest ones come first here, so a full list hides the oldest.
    for title, url in sorted(pulls, key=lambda pull: pull_number(pull[1]), reverse=True):
        typed = TYPE_RE.match(title)
        if typed and typed["type"] in changes:
            changes[typed["type"]].append(format_change(typed["text"], url))
        else:
            others += 1

    parts = [f"**{heading}**\n{list_changes(changes[kind], limit)}" for kind, heading, limit in SECTIONS if changes[kind]]
    if others:
        parts.append(f"Other changes: {others}")
    if contributors:
        parts.append(welcome(contributors))

    return {
        "content": f"<@&{role_id}>" if role_id else "",
        # Only the chosen role is notified, whatever the pull request titles contain.
        "allowed_mentions": {"parse": [], "roles": [role_id] if role_id else []},
        "embeds": [
            {
                "title": f"Canary {release['tagName'].removeprefix('v')} is available",
                "url": release["url"],
                "color": EMBED_COLOR,
                "description": "\n\n".join(parts),
                "fields": [{"name": "Links", "value": build_links(release)}],
            }
        ],
    }


def send(webhook: str, payload: dict) -> None:
    # The URL is a credential, so it never goes to the log.
    if not WEBHOOK_RE.fullmatch(webhook):
        raise SystemExit("DISCORD_RELEASE_WEBHOOK is not a Discord webhook URL.")
    request = urllib.request.Request(
        f"{webhook}?wait=true",
        data=json.dumps(payload).encode("utf-8"),
        headers={"Content-Type": "application/json", "User-Agent": "canary-release-announcement"},
    )
    try:
        urllib.request.urlopen(request, timeout=30).close()
    except urllib.error.HTTPError as error:
        detail = error.read().decode("utf-8", "replace")[:500]
        raise SystemExit(f"Discord refused the announcement: HTTP {error.code} {detail}") from None
    except urllib.error.URLError as error:
        raise SystemExit(f"Discord could not be reached: {error.reason}") from None


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--dry-run", action="store_true", help="print the message and send nothing")
    args = parser.parse_args()

    role_id = os.environ.get("DISCORD_RELEASE_ROLE_ID", "").strip()
    if role_id and not role_id.isdigit():
        raise SystemExit("DISCORD_RELEASE_ROLE_ID must be the numeric id of the role.")
    payload = build_payload(json.load(sys.stdin), role_id)
    if args.dry_run:
        print(json.dumps(payload, indent=2))
        return 0

    webhook = os.environ.get("DISCORD_RELEASE_WEBHOOK", "").strip()
    if not webhook:
        print("::notice::DISCORD_RELEASE_WEBHOOK is not set. The release was not announced.")
        return 0
    send(webhook, payload)
    print("Release announced in Discord.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
