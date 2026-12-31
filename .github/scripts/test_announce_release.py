#!/usr/bin/env python3
from __future__ import annotations

import contextlib
import http.client
import io
import json
import re
import sys
import unittest
import urllib.error
from unittest import mock

import announce_release


PULLS = "https://github.com/opentibiabr/canary/pull"


def release(*lines: str) -> dict:
    return {"tagName": "v3.7.0", "url": "https://github.com/opentibiabr/canary/releases/tag/v3.7.0", "body": "\r\n".join(lines)}


class BuildMessagesTest(unittest.TestCase):
    def test_groups_changes_and_links(self) -> None:
        messages = announce_release.build_messages(
            release(
                "### [Download Tibia Client 15.32](https://example.com/client)",
                "## What's Changed",
                f"* feat(store): add bundles by @one in {PULLS}/1",
                f"* fix: stop a crash by @two in {PULLS}/2",
                f"* docs: explain a thing by @two in {PULLS}/3",
                f"* A title without a type by @two in {PULLS}/4",
                f"* feat(release): change the workflow by @two in {PULLS}/5",
                "## New Contributors",
                f"* @one made their first contribution in {PULLS}/1",
            )
        )
        self.assertEqual(1, len(messages))
        embed = messages[0]["embeds"][0]
        self.assertEqual("Canary 3.7.0 is available", embed["title"])
        self.assertEqual(
            f"**New**\n- Add bundles ([#1]({PULLS}/1))\n\n**Fixed**\n- Stop a crash ([#2]({PULLS}/2))\n\n"
            f"**Other changes**\n- Change the workflow ([#5]({PULLS}/5))\n- A title without a type ([#4]({PULLS}/4))\n"
            f"- Explain a thing ([#3]({PULLS}/3))\n\n**Welcome to our new contributors**\none",
            embed["description"],
        )
        self.assertIn("[Download Tibia Client 15.32](https://example.com/client)", embed["fields"][0]["value"])

    def test_breaking_changes_come_first(self) -> None:
        message = announce_release.build_messages(
            release(
                f"* feat: add bundles by @one in {PULLS}/3",
                f"* refactor(events)!: move the scripts by @one in {PULLS}/1",
                f"* fix!: rename a key by @one in {PULLS}/2",
                f"* feat(release)!: change the workflow by @one in {PULLS}/4",
            )
        )[0]
        self.assertEqual(
            f"**Read before you update**\n- Rename a key ([#2]({PULLS}/2))\n- Move the scripts ([#1]({PULLS}/1))\n\n"
            f"**New**\n- Add bundles ([#3]({PULLS}/3))\n\n**Other changes**\n- Change the workflow ([#4]({PULLS}/4))",
            message["embeds"][0]["description"],
        )

    def test_large_release_continues_in_more_messages(self) -> None:
        numbers = range(1000, 1600)
        kinds = ("feat", "fix", "perf", "docs")
        lines = [f"* {kinds[n % 4]}: {'x' * (n % 300 + 1)} by @a in {PULLS}/{n}" for n in numbers]
        lines += [f"* @{'n' * 35}{n} made their first contribution in {PULLS}/1" for n in numbers]
        messages = announce_release.build_messages(release(*lines), "42")
        embeds = [message["embeds"][0] for message in messages]
        for embed in embeds:
            self.assertLessEqual(len(embed["description"]), 4096)
            self.assertTrue(embed["description"].startswith("**"))
        text = "\n".join(embed["description"] for embed in embeds)
        self.assertEqual([str(n) for n in numbers], sorted(re.findall(r"\[#(\d+)\]", text)))
        self.assertEqual([str(n) for n in numbers], re.findall(r"n{35}(\d+)", text))
        self.assertIn("**Fixed (continued)**", text)
        self.assertEqual("Canary 3.7.0 (continued)", embeds[1]["title"])
        self.assertEqual(["<@&42>"] + [""] * (len(messages) - 1), [message["content"] for message in messages])
        self.assertTrue(all(message["allowed_mentions"] == {"parse": []} for message in messages[1:]))

    def test_newest_changes_come_first(self) -> None:
        body = release(*(f"* feat: change {n} by @a in {PULLS}/{n}" for n in (2, 3, 1)))
        changes = announce_release.build_messages(body)[0]["embeds"][0]["description"]
        self.assertEqual(["3", "2", "1"], re.findall(r"Change (\d)", changes))

    def test_release_without_changes(self) -> None:
        self.assertEqual(1, len(announce_release.build_messages(release("Only a text."))))

    def test_long_client_link_is_left_out(self) -> None:
        body = release(f"[Download Tibia Client 15.32](https://example.com/{'x' * 1000})")
        links = announce_release.build_messages(body)[0]["embeds"][0]["fields"][0]["value"]
        self.assertLessEqual(len(links), 1024)
        self.assertNotIn("example.com", links)
        self.assertIn("[Support the project]", links)

    def test_only_the_role_is_mentioned(self) -> None:
        body = release(f"* feat: greet @everyone by @a in {PULLS}/1")
        self.assertEqual({"parse": []}, announce_release.build_messages(body)[0]["allowed_mentions"])
        payload = announce_release.build_messages(body, "42")[0]
        self.assertEqual("<@&42>", payload["content"])
        self.assertEqual({"parse": [], "roles": ["42"]}, payload["allowed_mentions"])


class SendTest(unittest.TestCase):
    WEBHOOK = "https://discord.com/api/webhooks/1/not-a-real-token"

    def test_refuses_another_address(self) -> None:
        for address in ("https://example.com/api/webhooks/1/token", self.WEBHOOK + "\u00e9"):
            with mock.patch("urllib.request.urlopen") as urlopen, self.assertRaises(SystemExit) as raised:
                announce_release.send(address, {})
            urlopen.assert_not_called()
            self.assertNotIn(address, str(raised.exception))

    def test_failure_does_not_show_the_webhook(self) -> None:
        error = urllib.error.HTTPError(self.WEBHOOK, 404, "Not Found", None, io.BytesIO(b'{"message": "Unknown Webhook"}'))
        output = io.StringIO()
        with mock.patch("urllib.request.urlopen", side_effect=error), contextlib.redirect_stdout(output):
            with self.assertRaises(SystemExit) as raised:
                announce_release.send(self.WEBHOOK, {})
        self.assertIn("Unknown Webhook", str(raised.exception))
        self.assertNotIn("not-a-real-token", str(raised.exception) + output.getvalue())

    def run_main(self, *arguments: str) -> tuple[list[tuple[str, str]], list[str]]:
        """Returns the requests and the ids in the log. The new messages get the ids 101, 102..."""
        lines = [f"* fix: {'x' * 100} by @a in {PULLS}/{n}" for n in range(1000, 1050)]
        requests: list[tuple[str, str]] = []
        output = io.StringIO()

        def urlopen(request, timeout):
            requests.append((request.get_method(), request.full_url.removeprefix(self.WEBHOOK)))
            if request.get_method() == "DELETE":
                return io.BytesIO()
            edited = request.full_url.rpartition("/messages/")[2]
            return io.BytesIO(json.dumps({"id": edited if edited.isdigit() else str(100 + len(requests))}).encode())

        with (
            mock.patch.dict("os.environ", {"DISCORD_RELEASE_WEBHOOK": self.WEBHOOK, "DISCORD_RELEASE_ROLE_ID": ""}),
            mock.patch.object(sys, "argv", ["announce_release.py", *arguments]),
            mock.patch.object(sys, "stdin", io.StringIO(json.dumps(release(*lines)))),
            mock.patch("urllib.request.urlopen", side_effect=urlopen),
            mock.patch("time.sleep"),
            contextlib.redirect_stdout(output),
        ):
            announce_release.main()
        return requests, re.findall(r": (\d+)$", output.getvalue(), re.MULTILINE)

    def test_sends_every_message(self) -> None:
        self.assertEqual(([("POST", "?wait=true")] * 3, ["101", "102", "103"]), self.run_main())

    def test_edits_the_messages_already_sent(self) -> None:
        requests = [("PATCH", "/messages/7"), ("POST", "?wait=true"), ("POST", "?wait=true")]
        self.assertEqual((requests, ["7", "102", "103"]), self.run_main("--edit", "7"))

    def test_deletes_the_messages_left_over(self) -> None:
        requests = [("PATCH", "/messages/1"), ("PATCH", "/messages/2"), ("PATCH", "/messages/3"), ("DELETE", "/messages/4")]
        self.assertEqual((requests, ["1", "2", "3", "4"]), self.run_main("--edit", "1,2,3,4"))

    def test_refuses_wrong_ids(self) -> None:
        for ids in ("../7", "1,2,3,1"):
            with self.assertRaises(SystemExit):
                self.run_main("--edit", ids)

    def test_only_an_absent_message_counts_as_deleted(self) -> None:
        for answer, deleted in ((b'{"message": "Unknown Message"}', True), (b'{"message": "Unknown Webhook"}', False)):
            error = urllib.error.HTTPError(self.WEBHOOK, 404, "Not Found", None, io.BytesIO(answer))
            with mock.patch("urllib.request.urlopen", side_effect=error):
                if deleted:
                    self.assertEqual("7", announce_release.send(self.WEBHOOK, None, "7"))
                else:
                    with self.assertRaises(SystemExit):
                        announce_release.send(self.WEBHOOK, None, "7")

    def test_lost_answer_asks_to_look_in_the_channel(self) -> None:
        for error in (TimeoutError("timed out"), urllib.error.URLError("no route"), http.client.IncompleteRead(b"")):
            with mock.patch("urllib.request.urlopen", side_effect=error), self.assertRaises(SystemExit) as raised:
                announce_release.send(self.WEBHOOK, {"content": "x"})
            self.assertIn("already be in the channel", str(raised.exception))
            self.assertNotIn("not-a-real-token", str(raised.exception))


if __name__ == "__main__":
    unittest.main()
