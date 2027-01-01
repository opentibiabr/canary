#!/usr/bin/env python3
"""Tests of smoke_test_canary.py. Run this file directly."""

import tempfile
import unittest
from pathlib import Path

import smoke_test_canary


class WholeMapTextTest(unittest.TestCase):
    def setUp(self) -> None:
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.world = Path(folder.name)

    def write(self, path: str, text: str = "") -> None:
        target = self.world / "map" / path
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_text(text, encoding="utf-8")

    def test_a_sparse_checkout_does_not_have_the_whole_text(self):
        self.assertFalse(smoke_test_canary.has_whole_map_text(self.world))
        self.write("world.txt")
        self.write("areas.txt", "# names\n32256-32128 Thais City\n33152-31744 Edron Castle\n")
        self.write("32256-32128/07.map")
        self.assertFalse(smoke_test_canary.has_whole_map_text(self.world))
        self.write("33152-31744/07.map")
        self.assertTrue(smoke_test_canary.has_whole_map_text(self.world))


if __name__ == "__main__":
    unittest.main()
