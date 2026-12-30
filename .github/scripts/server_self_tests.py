"""Start the self tests of data/selftest in a server and read their report from its log.

The guide is docs/development/self-tests.md. The option --self-tests of smoke_test_canary.py uses this module.
"""

import re
from dataclasses import dataclass, field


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

RECORD_START = re.compile(r"^\[\d{4}-\d{2}-\d{2} [\d:.]+\] ", re.MULTILINE)
PROBLEM = re.compile(r"^\[[^\]]+\](?: \[thread \d+\])? \[(?:warning|error|critical)\] ")
REPORT_LINE = re.compile(r"^\[[^\]]+\](?: \[thread \d+\])? \[info\] \[selftest\] ([A-Z]+) (.*?)\s*$")


def build_start_script(name: str, suites: str) -> str:
    if not re.fullmatch(r"[\w ,-]+", suites):
        raise ValueError(f"Invalid list of self test suites: '{suites}'")
    return START_SCRIPT % {"name": name, "suites": suites}


@dataclass
class SelfTestReport:
    lines: list[str] = field(default_factory=list)
    failures: list[str] = field(default_factory=list)
    # The tests that began and did not end.
    unfinished: list[str] = field(default_factory=list)
    # The log lines that a test announced and the server did not write.
    missing_logs: list[str] = field(default_factory=list)
    has_started: bool = False
    is_done: bool = False
    # What the server wrote besides the report and the announced lines.
    other_log: str = ""

    def problems(self) -> list[str]:
        problems = list(self.failures)
        problems += [f"The server did not write the expected line: {text}" for text in self.missing_logs]
        if not self.has_started:
            problems.append("The self tests did not start")
        elif not self.is_done:
            running = ", ".join(self.unfinished) or "none"
            problems.append(f"The self tests did not finish. Tests that were running: {running}")
        return problems


def split_records(log_text: str) -> list[str]:
    """One text for each message of the log. A message, such as a script error, can have many lines."""
    starts = [match.start() for match in RECORD_START.finditer(log_text)]
    if not starts or starts[0] != 0:
        starts.insert(0, 0)
    return [log_text[start:end] for start, end in zip(starts, [*starts[1:], len(log_text)])]


def read_report(log_text: str) -> SelfTestReport:
    report = SelfTestReport()
    announced: list[str] = []
    others: list[str] = []
    for record in split_records(log_text):
        match = REPORT_LINE.match(record)
        if match is None:
            others.append(record)
            continue

        kind, text = match.groups()
        if kind == "RUN":
            report.unfinished.append(text)
            continue
        report.lines.append(f"{kind} {text}")
        if kind == "START":
            report.has_started = True
        elif kind == "DONE":
            report.is_done = True
        elif kind == "EXPECT":
            announced.append(text)
        else:
            report.unfinished = [name for name in report.unfinished if not text.startswith((f"{name} (", f"{name}: "))]
            if kind == "FAIL":
                report.failures.append(text)

    for announcement in announced:
        expected = announcement.split(": ", 1)[1]
        found = next((record for record in others if PROBLEM.match(record) and expected in record), None)
        if found is None:
            report.missing_logs.append(announcement)
        else:
            others.remove(found)

    report.other_log = "".join(others)
    return report
