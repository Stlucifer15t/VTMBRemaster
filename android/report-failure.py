#!/usr/bin/env python3
"""Publish a failing CI job's own log as check-run annotations.

Why not just read the Actions log: it lives on results-receiver.actions.githubusercontent.com
and the machine this port is developed from has no route there, so `gh run view --log` errors out
and a red cross would carry no information at all. Annotations are served by api.github.com, which
does reach, and `gh api /repos/{owner}/{repo}/check-runs/{id}/annotations` reads them back.
VERIFIED on the runs of 2026-12-27, which is how Milestone 1's first two causes were found.

The first version of this script put the log's tail before its error lines and gave each
annotation a counting number as its line, which sorted them wrongly and buried the end of the
build — where the answer was — under warning noise from earlier files. So: real line numbers,
chronological, last lines first in priority, and an explicit count so a reader can tell whether
the log stopped early (a killed process) or ended on its own (a reported error).

Nothing here is needed to play the game; nothing but a log line ever leaves the build machine.
"""

import os
import re
import sys

MAX_ANNOTATIONS = 45
MAX_CHARS = 500

ANSI = re.compile(r"\x1b\[[0-9;?]*[ -/]*[@-~]")

# The lines a human wants even when they are far above the end of the log.
# Marks whose answer is not on their own line.
LOUD = re.compile(r"FAILED:|CMake Error|What went wrong|Stack trace|PLEASE submit")

PROGRESS = re.compile(r"^\[\d+/\d+\] (Building|Consolidating|Generating depfile|Scanning|Writing|Automatic)")

HIT = re.compile(
    r"(^|[\s/])(error|Error|ERROR):"
    r"|FAILED: "
    r"|ninja: build stopped"
    r"|ninja: error"
    r"|CMake Error"
    r"|undefined reference"
    r"|ld\.lld"
    r"|collect2: error"
    r"|No such file or directory"
    r"|Could NOT find"
    r"|cannot find"
    r"|Command killed|Killed|out of memory|Killed process"
    r"|What went wrong|FAILURE: Build"
    r"|^== (NDK|library|APK|Gradle)"
)


def clean(text: str) -> str:
    text = ANSI.sub("", text)
    text = text.replace("\r", "").rstrip()
    # A workflow command must stay on one line, and these would be parsed as data.
    text = text.replace("#", "%23").replace("\n", " ")
    return text[:MAX_CHARS]


def main() -> int:
    log = sys.argv[1] if len(sys.argv) > 1 else "ci.log"
    job = os.environ.get("GITHUB_JOB", "ci")

    try:
        with open(log, "r", encoding="utf-8", errors="replace") as handle:
            lines = handle.read().splitlines()
    except OSError:
        lines = []

    total = len(lines)

    # Two groups, then merge by line number so the annotations read as the log did:
    # the tail, because it says what the build was doing when it stopped, and the
    # failure lines wherever they are, because ninja prints a killed command's output
    # as soon as it notices and then keeps compiling the rest.
    window = (n for n in range(max(1, total - 90), total + 1) if lines[n - 1].strip())
    # Ninja's progress lines are what a long build ends on, and they say nothing:
    # keep the last words that are not one, unless the very last line is one (then the
    # build stopped in the middle of a command, which is itself the answer).
    tail = [n for n in window if not PROGRESS.search(lines[n - 1])]
    if total and PROGRESS.search(lines[-1]):
        tail = [total - 1, total]
    tail = set(tail[-22:])
    hits = [n for n, line in enumerate(lines, 1) if HIT.search(line) and n not in tail]
    errs = set()
    for number in hits[-20:]:
        # A hit gets a little room behind it: ninja writes "FAILED: <output>", then the
        # whole command on one line, and only then what the compiler said — so the
        # sentence that matters is three or four lines below the line that matched.
        back = 1 if not LOUD.search(lines[number - 1]) else 2
        forward = 8 if LOUD.search(lines[number - 1]) else 1
        errs.update(
            n for n in range(max(1, number - back), min(total, number + forward) + 1)
            if lines[n - 1].strip() and not PROGRESS.search(lines[n - 1])
        )

    keep = sorted(errs | tail)[:MAX_ANNOTATIONS]

    def emit(number: int, text: str) -> None:
        print(f"::error file={log},line={number}::{job}: {clean(text)}")

    if not total:
        emit(1, f"no {log} was written: the job failed before a phase produced output")
        return 0

    # One line about the log itself: a log that stops at a warning with no error above
    # it means the compiler process was killed, not that it disagreed.
    emit(max(1, total - 90), f"[{total} lines in {log}]")
    for number in keep:
        emit(number, lines[number - 1])

    print(f"report-failure: {len(dict.fromkeys(keep))} of {total} lines published as annotations")
    return 0


if __name__ == "__main__":
    sys.exit(main())
