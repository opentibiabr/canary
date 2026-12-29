#!/usr/bin/env python3
from __future__ import annotations

import contextlib
import io
import unittest
import urllib.error
from unittest import mock

import announce_release


PULLS = "https://github.com/opentibiabr/canary/pull"


def release(*lines: str) -> dict:
    return {"tagName": "v3.7.0", "url": "https://github.com/opentibiabr/canary/releases/tag/v3.7.0", "body": "\r\n".join(lines)}


class BuildPayloadTest(unittest.TestCase):
    def test_groups_changes_and_links(self) -> None:
        payload = announce_release.build_payload(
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
        embed = payload["embeds"][0]
        self.assertEqual("Canary 3.7.0 is available", embed["title"])
        self.assertEqual(
            f"**New**\n- Add bundles ([#1]({PULLS}/1))\n\n**Fixed**\n- Stop a crash ([#2]({PULLS}/2))\n\n"
            "Other changes: 3\n\nWelcome to our new contributors: one",
            embed["description"],
        )
        self.assertIn("[Download Tibia Client 15.32](https://example.com/client)", embed["fields"][0]["value"])

    def test_large_release_fits_in_discord(self) -> None:
        lines = [f"* {kind}: {'x' * 300} by @a in {PULLS}/{n}" for kind in ("feat", "fix", "perf") for n in range(1000, 1200)]
        lines += [f"* @{'n' * 39} made their first contribution in {PULLS}/1"] * 50
        embed = announce_release.build_payload(release(*lines))["embeds"][0]
        self.assertLessEqual(len(embed["description"]), 4096)
        self.assertLessEqual(len(embed["fields"][0]["value"]), 1024)
        self.assertIn("and 40 more", embed["description"])

    def test_newest_changes_come_first(self) -> None:
        lines = [f"* feat: change {n} {'x' * 90} by @a in {PULLS}/{n}" for n in (*range(1020, 1050), *range(1000, 1020))]
        changes = announce_release.build_payload(release(*lines))["embeds"][0]["description"].splitlines()
        self.assertIn("Change 1049 ", changes[1])
        self.assertIn("Change 1048 ", changes[2])
        self.assertRegex(changes[-1], r"^- and \d+ more$")

    def test_long_client_link_is_left_out(self) -> None:
        body = release(f"[Download Tibia Client 15.32](https://example.com/{'x' * 1000})")
        links = announce_release.build_payload(body)["embeds"][0]["fields"][0]["value"]
        self.assertLessEqual(len(links), 1024)
        self.assertNotIn("example.com", links)
        self.assertIn("[Support the project]", links)

    def test_only_the_role_is_mentioned(self) -> None:
        body = release(f"* feat: greet @everyone by @a in {PULLS}/1")
        self.assertEqual({"parse": [], "roles": []}, announce_release.build_payload(body)["allowed_mentions"])
        payload = announce_release.build_payload(body, "42")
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


if __name__ == "__main__":
    unittest.main()
