#!/usr/bin/env bash
# A failing job publishes what it saw as annotations on its own check run.
#
# Why not just read the Actions log: it lives on results-receiver.actions.githubusercontent.com,
# and the machine this port is developed from has no route there, so `gh run view --log`
# returns an error and a red cross here would carry no information at all. Annotations
# come and go through api.github.com, which does reach, and `gh api
# /repos/.../check-runs/<id>/annotations` reads them back — VERIFIED on the run of
# 2026-12-27, which is how the two failures of Milestone 1 were localised to
# "the CMake configure step" and "the ninja build step" without their text.
#
# Nothing here is needed to play the game, and nothing but a log line ever leaves
# the build machine.
set -uo pipefail

log="${1:-ci.log}"
phase="${GITHUB_JOB:-ci}"

# Escapes, then the lines worth reading: the build tool's own error lines with a
# little context, and the tail, which is where the reason usually sits.
{
  if [[ -f "$log" ]]; then
    sed -e 's/\x1b\[[0-9;]*[a-zA-Z]//g' -e 's/\x1b\[([0-9;]*)[a-zA-Z]//g' "$log"
  else
    echo "(no ${log}: the job failed before any phase wrote one)"
  fi
} > /tmp/ci-clean.log

mapfile -t picks < <(
  grep -nE '(^| )(CMake Error|CMake Warning|FAILED: |ninja: error|error: |undefined reference|could not find|Could not find|gradle\.|What went wrong|FAILURE: |== NDK: )' /tmp/ci-clean.log \
    | awk -F: '{print $1}' | tail -n 40 > /tmp/ci-hits.log
  # The tail first: if the cap below is reached, the lines that survive should be
  # the ones describing where the build stopped, not its earliest warning.
  tail -n 14 /tmp/ci-clean.log
  echo '--- error lines, with context'
  while read -r n; do sed -n "$((n > 2 ? n - 2 : 1)),$((n + 1))p" /tmp/ci-clean.log; done < /tmp/ci-hits.log
)

# One annotation per interesting line, deduplicated, capped: the API stores these
# and a long CMake failure has hundreds of repeated lines.
seen_file=/tmp/ci-seen.txt
: > "$seen_file"
count=0
for line in "${picks[@]}"; do
  line="${line//$'\r'/}"
  [[ -z "${line// /}" ]] && continue
  # A workflow command must be one line, and # and % would be parsed as data.
  line=$(printf '%s' "$line" | tr '\n' ' ' | cut -c1-400)
  key=$(printf '%s' "$line" | cksum)
  grep -qxF "$key" "$seen_file" && continue
  echo "$key" >> "$seen_file"
  echo "::error file=ci.log,line=$((count + 1))::${phase}: ${line}"
  count=$((count + 1))
  (( count >= 25 )) && break
done
echo "report-failure: published ${count} lines of ${log} as annotations"

# Second channel, best effort: a comment on the commit. The workflow's own token is
# not always allowed to write one (that call came back with exit code 4, which is
# how gh answers an HTTP error), and a failed attempt must not hide the annotations.
if [[ -n "${GITHUB_SHA:-}" && -n "${GITHUB_REPOSITORY:-}" ]]; then
  {
    echo "CI log for \`${phase}\`:"
    echo
    echo '```text'
    tail -n 120 /tmp/ci-clean.log
    echo '```'
  } > /tmp/ci-report.md
  tail -c 60000 /tmp/ci-report.md > /tmp/ci-report.small.md && mv /tmp/ci-report.small.md /tmp/ci-report.md
  gh api -X POST "repos/${GITHUB_REPOSITORY}/commits/${GITHUB_SHA}/comments" \
    -f body="$(cat /tmp/ci-report.md)" --jq .html_url || echo "report-failure: the commit comment was refused; the annotations above are the report"
fi
exit 0
