#!/usr/bin/env python3
"""Tests of the report reader in server_self_tests.py. Run this file directly."""

import unittest

import server_self_tests


def log(*messages: str) -> str:
    return "".join(f"[2026-01-02 03:04:05.678] {message} \n" for message in messages)


class ReadReportTest(unittest.TestCase):
    def test_a_good_run_has_no_problems(self):
        report = server_self_tests.read_report(
            log(
                "[info] server online!",
                "[info] [selftest] START tests=2 suites=a",
                "[info] [selftest] RUN a > one",
                "[info] [selftest] PASS a > one (3 ms)",
                "[info] [selftest] RUN a > two",
                "[info] [selftest] SKIP a > two: it needs a client",
                "[info] [selftest] DONE passed=1 failed=0 skipped=1",
            )
        )
        self.assertEqual(report.problems(), [])
        self.assertEqual(report.other_log, log("[info] server online!"))
        self.assertEqual(len(report.lines), 4)

    def test_a_failure_is_a_problem(self):
        report = server_self_tests.read_report(
            log(
                "[info] [selftest] START tests=1 suites=a",
                "[info] [selftest] FAIL a > one (3 ms): a.lua:5: expected 1, got 2",
                "[info] [selftest] DONE passed=0 failed=1 skipped=0",
            )
        )
        self.assertEqual(report.problems(), ["a > one (3 ms): a.lua:5: expected 1, got 2"])

    def test_a_run_without_an_end_names_the_tests_that_were_running(self):
        report = server_self_tests.read_report(
            log(
                "[info] [selftest] START tests=2 suites=a",
                "[info] [selftest] RUN a > one",
                "[info] [selftest] RUN a > one more",
                "[info] [selftest] PASS a > one (3 ms)",
            )
        )
        self.assertEqual(report.problems(), ["The self tests did not finish. Tests that were running: a > one more"])

    def test_a_run_that_did_not_start_is_a_problem(self):
        self.assertEqual(server_self_tests.read_report(log("[info] server online!")).problems(), ["The self tests did not start"])

    def test_an_announcement_allows_one_line(self):
        start = log("[info] [selftest] START tests=1 suites=a", "[info] [selftest] EXPECT a > one: old event")
        done = log("[info] [selftest] DONE passed=1 failed=0 skipped=0")
        warning = log("[warning] old event\nin many lines", "[thread 7] [error] another problem")

        report = server_self_tests.read_report(start + warning + done)
        self.assertEqual(report.problems(), [])
        self.assertEqual(report.other_log, log("[thread 7] [error] another problem"))

        report = server_self_tests.read_report(start + done)
        self.assertEqual(report.problems(), ["The server did not write the expected line: a > one: old event"])

        report = server_self_tests.read_report(start + log("[info] old event") + done)
        self.assertEqual(len(report.missing_logs), 1, "a line of the level info is not a problem of the server")

    def test_the_names_of_the_suites_cannot_have_code(self):
        self.assertIn('SelfTest.select("conditions, vocations")', server_self_tests.build_start_script("name", "conditions, vocations"))
        with self.assertRaises(ValueError):
            server_self_tests.build_start_script("name", '") os.exit() --')


if __name__ == "__main__":
    unittest.main()
