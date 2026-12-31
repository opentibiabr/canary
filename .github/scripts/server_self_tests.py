"""Start the self tests of data/selftest in a server and read their report from its log.

The guide is docs/development/self-tests.md. The option --self-tests of smoke_test_canary.py uses this module.
"""

import re
from dataclasses import dataclass, field
from pathlib import Path

RUNNER_PATH = Path(__file__).resolve().parents[2] / "data/selftest/runner.lua"

START_SCRIPT = """-- Temporary file of .github/scripts/smoke_test_canary.py. Do not keep it.
local event = GlobalEvent("%(name)s")

function event.onStartup()
	local function start()
		if Game.getGameState() ~= GAME_STATE_NORMAL then
			addEvent(start, 1000)
			return
		end
		dofile(CORE_DIRECTORY .. "/selftest/runner.lua")
		local suites, problem = SelfTest.select("%(suites)s")
		if not suites then
			logger.error("[selftest] {}", problem)
			return
		end
		SelfTest.run(suites, { verbose = true })
	end
	addEvent(start, 1000)
	return true
end

event:register()
"""

# The rates of the server during the self tests. With 1, which is the default, nobody sees a rate that is ignored or applied twice.
# The amounts of the regeneration have a larger one, because they are small and the test accepts a difference of 1.
CONFIG = {
    "rateSkill": "3",
    "rateAttackSpeed": "2.0",
    "rateHealthRegen": "3.0",
    "rateHealthRegenSpeed": "2.0",
    "rateManaRegen": "3.0",
    "rateManaRegenSpeed": "2.0",
    "rateSoulRegenSpeed": "2.0",
}

RECORD_START = re.compile(r"^\[\d{4}-\d{2}-\d{2} [\d:.]+\] ", re.MULTILINE)
PROBLEM = re.compile(r"^\[[^\]]+\](?: \[thread \d+\])? \[(?:warning|error|critical)\] ")
REPORT_LINE = re.compile(r"^\[[^\]]+\](?: \[thread \d+\])? \[info\] \[selftest\] ([A-Z]+) (.*?)\s*$")
COUNTERS = re.compile(r"passed=(\d+) failed=(\d+) skipped=(\d+)")
NEEDS_CLIENT = " (needs a client)"


def read_suite_names() -> list[str]:
    """The suites of the server. The name of each one is also the name of its file."""
    files = re.search(r"^local suiteFiles = \{(.*?)^\}", RUNNER_PATH.read_text(encoding="utf-8"), re.MULTILINE | re.DOTALL)
    names = re.findall(r'"([^"]+)"', files[1]) if files else []
    if not names:
        raise RuntimeError(f"The list suiteFiles was not found in {RUNNER_PATH}")
    return names


def build_start_script(name: str, suites: str) -> str:
    if not re.fullmatch(r"[\w ,-]+", suites):
        raise ValueError(f"Invalid list of self test suites: '{suites}'")
    # The same words as SelfTest.select of the runner.
    known = ["all", "full", *read_suite_names()]
    for word in re.findall(r"[^\s,]+", suites.lower()):
        if word not in known:
            raise ValueError(f"There is no self test suite with the name '{word}'. The names are: {', '.join(known)}")
    return START_SCRIPT % {"name": name, "suites": suites}


@dataclass
class SelfTestReport:
    lines: list[str] = field(default_factory=list)
    failures: list[str] = field(default_factory=list)
    # The tests that did not run and that do not need a client. Nothing else may be missing in the server of the CI.
    skips: list[str] = field(default_factory=list)
    # The tests that began and did not end.
    unfinished: list[str] = field(default_factory=list)
    # The log lines that a test announced and the server did not write.
    missing_logs: list[str] = field(default_factory=list)
    has_started: bool = False
    is_done: bool = False
    # How many PASS, FAIL and SKIP the last line of the report has, and how many of these lines there are.
    counters: tuple[int, ...] = (0, 0, 0)
    counted: tuple[int, ...] = (0, 0, 0)
    # What the server wrote besides the report and the announced lines.
    other_log: str = ""

    def problems(self) -> list[str]:
        problems = list(self.failures)
        problems += [f"A test did not run: {text}" for text in self.skips]
        problems += [f"The server did not write the expected line: {text}" for text in self.missing_logs]
        if not self.has_started:
            problems.append("The self tests did not start")
        elif not self.is_done:
            running = ", ".join(self.unfinished) or "none"
            problems.append(f"The self tests did not finish. Tests that were running: {running}")
        elif self.counters != self.counted:
            problems.append(f"The report counts {self.counters} passed, failed and skipped tests, but the log has {self.counted}")
        return problems


def split_records(log_text: str) -> list[str]:
    """One text for each message of the log. A message, such as a script error, can have many lines."""
    starts = [match.start() for match in RECORD_START.finditer(log_text)]
    if not starts or starts[0] != 0:
        starts.insert(0, 0)
    return [log_text[start:end] for start, end in zip(starts, [*starts[1:], len(log_text)])]


def read_report(log_text: str) -> SelfTestReport:
    report = SelfTestReport()
    # Each announcement, and how many of the other records came before it.
    announced: list[tuple[str, int]] = []
    others: list[str] = []
    kinds: list[str] = []
    for record in split_records(log_text):
        # Text without a date, such as a print of a script or the beginning of the other log, follows the line in the same record.
        line, _, rest = record.partition("\n")
        match = REPORT_LINE.match(line)
        if match is None:
            others.append(record)
            continue
        if rest.strip():
            others.append(rest)

        kind, text = match.groups()
        if kind == "RUN":
            report.unfinished.append(text)
            continue
        report.lines.append(f"{kind} {text}")
        kinds.append(kind)
        if kind == "START":
            report.has_started = True
        elif kind == "DONE":
            # The line can still be incomplete.
            if counters := COUNTERS.fullmatch(text):
                report.is_done = True
                report.counters = tuple(int(number) for number in counters.groups())
        elif kind == "EXPECT":
            # The runner refuses a name with ": ", so the first one ends the name. The line can still be incomplete.
            if ": " in text:
                announced.append((text, len(others)))
        else:
            # A name can begin with the name of another test, so the longest one is the right one.
            names = [name for name in report.unfinished if text.startswith((f"{name} (", f"{name}: "))]
            if names:
                report.unfinished.remove(max(names, key=len))
            if kind == "FAIL":
                report.failures.append(text)
            # The mark comes before the first ": ", and the reason of the test comes after it.
            elif kind == "SKIP" and not text.split(": ", 1)[0].endswith(NEEDS_CLIENT):
                report.skips.append(text)
    report.counted = tuple(kinds.count(kind) for kind in ("PASS", "FAIL", "SKIP"))

    for announcement, first in announced:
        expected = announcement.split(": ", 1)[1]
        found = next((index for index in range(first, len(others)) if PROBLEM.match(others[index]) and expected in others[index]), None)
        if found is None:
            report.missing_logs.append(announcement)
        else:
            others[found] = ""

    report.other_log = "".join(others)
    return report
