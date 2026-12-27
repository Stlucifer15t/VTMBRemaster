#!/usr/bin/env bash
# A failing job writes what it saw onto its own commit.
#
# The Actions log lives on results-receiver.actions.githubusercontent.com, which the
# machine this port is developed from cannot reach, so `gh run view --log` is not an
# option; commit comments come and go through api.github.com, which can. Nothing
# here is needed to play the game, and nothing but a log line ever reaches it.
set -uo pipefail

log="${1:-ci.log}"
sha="${GITHUB_SHA:-$(git rev-parse HEAD)}"
repo="${GITHUB_REPOSITORY:?GITHUB_REPOSITORY must be set}"
job="${GITHUB_JOB:-job}"
run="${GITHUB_RUN_ID:-0}"

{
  echo "CI log for the \`${job}\` job of run \`${run}\`:"
  echo
  echo '```text'
  if [[ -f "$log" ]]; then
    tail -n 150 "$log" | sed -e 's/\x1b\[[0-9;]*m//g' -e 's/\x1b\[([0-9;]*)[a-zA-Z]//g' | cut -c1-300
  else
    echo "(no ${log} was written: the job failed before a phase ran)"
  fi
  echo '```'
} > /tmp/ci-report.md

size=$(wc -c < /tmp/ci-report.md)
if (( size > 60000 )); then
  tail -c 55000 /tmp/ci-report.md > /tmp/ci-report.small.md
  mv /tmp/ci-report.small.md /tmp/ci-report.md
fi

gh api -X POST "repos/${repo}/commits/${sha}/comments" -f body="$(cat /tmp/ci-report.md)" --jq .html_url
