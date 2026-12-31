#!/usr/bin/env python3
"""Tests of server_self_tests.py. Run this file directly."""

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
                "[info] [selftest] SKIP a > two (needs a client): use /selftest",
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

    def test_text_without_a_date_does_not_hide_a_line(self):
        start = log("[info] [selftest] START tests=1 suites=a")
        failure = log("[info] [selftest] FAIL a > one (3 ms): a.lua:5: expected 1, got 2")
        done = log("[info] [selftest] DONE passed=0 failed=1 skipped=0")

        report = server_self_tests.read_report(start + failure + "a print\nin two lines\n" + done)
        self.assertEqual(report.problems(), ["a > one (3 ms): a.lua:5: expected 1, got 2"])
        self.assertEqual(report.other_log, "a print\nin two lines\n")

        # The text of the other log comes after the last line.
        report = server_self_tests.read_report(start + failure + done + "\nsome text of stderr\n")
        self.assertTrue(report.is_done)
        self.assertEqual(report.other_log, "\nsome text of stderr\n")

    def test_the_counters_find_a_line_that_was_lost(self):
        start = log("[info] [selftest] START tests=1 suites=a")
        failure = log("[info] [selftest] FAIL a > one (3 ms): a.lua:5: expected 1, got 2")
        report = server_self_tests.read_report(start + "a text " + failure + log("[info] [selftest] DONE passed=0 failed=1 skipped=0"))
        self.assertEqual(report.failures, [])
        self.assertEqual(
            report.problems(),
            ["The report counts (0, 1, 0) passed, failed and skipped tests, but the log has (0, 0, 0)"],
        )

    def test_an_incomplete_last_line_is_not_the_end(self):
        report = server_self_tests.read_report(log("[info] [selftest] START tests=1 suites=a", "[info] [selftest] DONE passed=0 fai"))
        self.assertFalse(report.is_done)

    def test_only_a_test_that_needs_a_client_can_be_skipped(self):
        report = server_self_tests.read_report(
            log(
                "[info] [selftest] START tests=1 suites=a",
                "[info] [selftest] SKIP a > one: the map has no free place near a temple",
                "[info] [selftest] DONE passed=0 failed=0 skipped=1",
            )
        )
        self.assertEqual(report.problems(), ["A test did not run: a > one: the map has no free place near a temple"])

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

    def test_a_name_that_begins_with_another_name_is_another_test(self):
        report = server_self_tests.read_report(
            log(
                "[info] [selftest] START tests=2 suites=a",
                "[info] [selftest] RUN a > one",
                "[info] [selftest] RUN a > one (variant)",
                "[info] [selftest] PASS a > one (variant) (3 ms)",
            )
        )
        self.assertEqual(report.unfinished, ["a > one"])

    def test_a_run_that_did_not_start_is_a_problem(self):
        self.assertEqual(server_self_tests.read_report(log("[info] server online!")).problems(), ["The self tests did not start"])

    def test_an_announcement_allows_one_line(self):
        start = log("[info] [selftest] START tests=1 suites=a", "[info] [selftest] EXPECT a > one: old event")
        done = log("[info] [selftest] PASS a > one (3 ms)", "[info] [selftest] DONE passed=1 failed=0 skipped=0")
        warning = log("[warning] old event\nin many lines", "[thread 7] [error] another problem")

        report = server_self_tests.read_report(start + warning + done)
        self.assertEqual(report.problems(), [])
        self.assertEqual(report.other_log, log("[thread 7] [error] another problem"))

        report = server_self_tests.read_report(start + done)
        self.assertEqual(report.problems(), ["The server did not write the expected line: a > one: old event"])

        report = server_self_tests.read_report(start + log("[info] old event") + done)
        self.assertEqual(len(report.missing_logs), 1, "a line of the level info is not a problem of the server")

    def test_the_reason_of_a_skip_does_not_say_that_it_needs_a_client(self):
        report = server_self_tests.read_report(
            log(
                "[info] [selftest] START tests=2 suites=a",
                "[info] [selftest] SKIP a > one (needs a client): use the talkaction",
                "[info] [selftest] SKIP a > two: no map (needs a client): retry",
                "[info] [selftest] DONE passed=0 failed=0 skipped=2",
            )
        )
        self.assertEqual(report.skips, ["a > two: no map (needs a client): retry"])

    def test_a_line_before_the_announcement_is_another_problem(self):
        warning = log("[warning] old event")
        report = server_self_tests.read_report(
            log("[info] [selftest] START tests=1 suites=a")
            + warning
            + log(
                "[info] [selftest] EXPECT a > one: old event",
                "[info] [selftest] PASS a > one (3 ms)",
                "[info] [selftest] DONE passed=1 failed=0 skipped=0",
            )
        )
        self.assertEqual(report.problems(), ["The server did not write the expected line: a > one: old event"])
        self.assertEqual(report.other_log, warning)

    def test_an_incomplete_announcement_is_not_an_error(self):
        report = server_self_tests.read_report(log("[info] [selftest] START tests=1 suites=a", "[info] [selftest] EXPECT a > on"))
        self.assertEqual(report.missing_logs, [])

    def test_the_announced_line_can_have_a_colon(self):
        report = server_self_tests.read_report(
            log(
                "[info] [selftest] START tests=1 suites=a",
                "[info] [selftest] RUN a > a bad value",
                "[info] [selftest] EXPECT a > a bad value: event: old",
                "[warning] event: old",
                "[info] [selftest] PASS a > a bad value (3 ms)",
                "[info] [selftest] DONE passed=1 failed=0 skipped=0",
            )
        )
        self.assertEqual(report.problems(), [])

    def test_the_names_of_the_suites_cannot_have_code(self):
        self.assertIn('SelfTest.select("conditions, vocations")', server_self_tests.build_start_script("name", "conditions, vocations"))
        with self.assertRaises(ValueError):
            server_self_tests.build_start_script("name", '") os.exit() --')

    def test_only_suites_of_the_runner_are_accepted(self):
        names = server_self_tests.read_suite_names()
        files = (server_self_tests.RUNNER_PATH.parent / "suites").glob("*.lua")
        self.assertEqual(sorted(names), sorted(path.stem for path in files))
        for suites in ("all", "full", "Conditions,  vocations", "all, raids", ",".join(names)):
            self.assertIn(f'SelfTest.select("{suites}")', server_self_tests.build_start_script("name", suites))
        for suites in ("conditons", "conditions, vocation", "all raid"):
            with self.assertRaises(ValueError):
                server_self_tests.build_start_script("name", suites)


if __name__ == "__main__":
    unittest.main()
