#!/usr/bin/env python3
"""Announce a published GitHub release in Discord.

Reads the JSON of `gh release view TAG --json tagName,url,body` from the standard input. The webhook URL comes from
DISCORD_RELEASE_WEBHOOK and the optional role to mention from DISCORD_RELEASE_ROLE_ID. A long list of changes
continues in more messages.
"""

from __future__ import annotations

import argparse
import http.client
import json
import os
import re
import sys
import textwrap
import time
import urllib.error
import urllib.request


WEBHOOK_RE = re.compile(r"https://(?:\w+\.)?discord(?:app)?\.com/api/webhooks/\d+/[\w-]+", re.ASCII)
CONTRIBUTOR_RE = re.compile(r"^\* @(?P<name>\S+) made their first contribution in ")
CLIENT_RE = re.compile(r"\[(?P<label>Download Tibia Client [^\]]+)\]\((?P<url>https://[^)]+)\)")
TYPE_RE = re.compile(r"^(?P<type>[a-z]+)(?P<scope>\([^)]*\))?(?P<breaking>!?):\s*(?P<text>\S.*)$")

BREAKING = "breaking"
OTHER = "other"
SECTIONS = {BREAKING: "Read before you update", "feat": "New", "fix": "Fixed", "perf": "Faster", OTHER: "Other changes"}
# Discord accepts 4096 characters in the description of a message.
MAX_DESCRIPTION = 4000
MAX_TITLE = 120
MAX_FIELD = 1024
EMBED_COLOR = 0xF5A623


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


def split_pages(blocks: list[tuple[str, list[str]]]) -> list[str]:
    """Join the blocks of (heading, lines) into texts that fit in a message. A heading is repeated when its block continues."""
    pages: list[str] = []
    page = ""
    for heading, lines in blocks:
        for index, line in enumerate(lines):
            if index:
                text = f"{page}\n{line}"
            else:
                text = f"{page}\n\n**{heading}**\n{line}".lstrip()
            if len(text) > MAX_DESCRIPTION:
                pages.append(page)
                text = f"**{heading}{' (continued)' if index else ''}**\n{line}"
            page = text
    if page:
        pages.append(page)
    return pages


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


def classify(title: str) -> tuple[str, str]:
    """Return the section of a pull request and its title without the type."""
    typed = TYPE_RE.match(title)
    if not typed:
        return OTHER, title
    kind = BREAKING if typed["breaking"] else typed["type"]
    # A change in the release process itself is not news for the servers.
    if typed["scope"] == "(release)" or kind not in SECTIONS:
        kind = OTHER
    return kind, typed["text"]


def list_blocks(body: str) -> list[tuple[str, list[str]]]:
    changes: dict[str, list[str]] = {kind: [] for kind in SECTIONS}
    contributors: list[str] = []
    pulls: list[tuple[str, str]] = []
    for line in body.splitlines():
        line = line.strip()
        if contributor := CONTRIBUTOR_RE.match(line):
            contributors.append(contributor["name"])
        elif change := parse_change(line):
            pulls.append(change)

    # The notes group the pull requests by label. The newest ones come first here.
    for title, url in sorted(pulls, key=lambda pull: pull_number(pull[1]), reverse=True):
        kind, text = classify(title)
        changes[kind].append(format_change(text, url))

    blocks = [(heading, changes[kind]) for kind, heading in SECTIONS.items() if changes[kind]]
    if contributors:
        names = textwrap.wrap(", ".join(contributors), 1000, break_long_words=False, break_on_hyphens=False)
        blocks.append(("Welcome to our new contributors", names))
    return blocks


def build_messages(release: dict, role_id: str = "") -> list[dict]:
    version = release["tagName"].removeprefix("v")
    messages = []
    for page in split_pages(list_blocks(release["body"])) or [""]:
        embed = {"title": f"Canary {version} (continued)", "url": release["url"], "color": EMBED_COLOR, "description": page}
        # Only the chosen role is notified, whatever the pull request titles contain.
        messages.append({"content": "", "allowed_mentions": {"parse": []}, "embeds": [embed]})

    first = messages[0]
    first["embeds"][0]["title"] = f"Canary {version} is available"
    first["embeds"][0]["fields"] = [{"name": "Links", "value": build_links(release)}]
    if role_id:
        first["content"] = f"<@&{role_id}>"
        first["allowed_mentions"]["roles"] = [role_id]
    return messages


def send(webhook: str, payload: dict | None, message_id: str = "") -> str:
    """Post a message, or edit the one with the given id. Without a payload, delete it. Returns the id of the message."""
    # The URL is a credential, so it never goes to the log.
    if not WEBHOOK_RE.fullmatch(webhook):
        raise SystemExit("DISCORD_RELEASE_WEBHOOK is not a Discord webhook URL.")
    method, address = "POST", f"{webhook}?wait=true"
    if message_id:
        method, address = "PATCH" if payload else "DELETE", f"{webhook}/messages/{message_id}"
    request = urllib.request.Request(
        address,
        data=json.dumps(payload).encode("utf-8") if payload else None,
        headers={"Content-Type": "application/json", "User-Agent": "canary-release-announcement"},
        method=method,
    )
    try:
        with urllib.request.urlopen(request, timeout=30) as response:
            return json.load(response)["id"] if payload else message_id
    except urllib.error.HTTPError as error:
        detail = error.read().decode("utf-8", "replace")[:500]
        if method == "DELETE" and error.code == 404 and "Unknown Message" in detail:
            return message_id
        raise SystemExit(f"Discord refused the announcement: HTTP {error.code} {detail}") from None
    except (OSError, http.client.HTTPException) as error:
        raise SystemExit(
            f"No answer from Discord: {error}. The message can already be in the channel. "
            "Look for it before another run, and put its id in edit_messages."
        ) from None


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--dry-run", action="store_true", help="print the messages and send nothing")
    parser.add_argument("--edit", default="", help="ids of messages already sent, separated by commas, to edit in this order. The ones left over are deleted")
    args = parser.parse_args()

    role_id = os.environ.get("DISCORD_RELEASE_ROLE_ID", "").strip()
    if role_id and not role_id.isdigit():
        raise SystemExit("DISCORD_RELEASE_ROLE_ID must be the numeric id of the role.")
    sent = [message_id.strip() for message_id in args.edit.split(",") if message_id.strip()]
    if len(set(sent)) != len(sent) or not all(re.fullmatch(r"\d+", message_id, re.ASCII) for message_id in sent):
        raise SystemExit("--edit must have only different message ids separated by commas.")
    messages = build_messages(json.load(sys.stdin), role_id)
    if args.dry_run:
        print(json.dumps(messages, indent=2))
        return 0

    webhook = os.environ.get("DISCORD_RELEASE_WEBHOOK", "").strip()
    if not webhook:
        print("::notice::DISCORD_RELEASE_WEBHOOK is not set. The release was not announced.")
        return 0
    for index, message in enumerate(messages):
        if index:
            time.sleep(1)  # Discord limits how fast a webhook can post.
        edited = sent[index] if index < len(sent) else ""
        message_id = send(webhook, message, edited)
        print(f"Message {index + 1} of {len(messages)} {'edited' if edited else 'sent'}: {message_id}", flush=True)
    # The new text can need fewer messages than the old one.
    for message_id in sent[len(messages) :]:
        time.sleep(1)
        print(f"Message deleted: {send(webhook, None, message_id)}", flush=True)
    print("Release announced in Discord.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
