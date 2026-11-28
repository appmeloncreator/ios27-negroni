#!/usr/bin/env bash
# Wait for the "macOS kernel build" run of one commit and print its result.
#   scripts/watch-ci.sh [COMMIT]   (default: HEAD)
# Exactly one run is selected (the newest for the full commit hash), so the run id passed to the API is
# always a single number; transient API errors are retried instead of ending the wait.
set -uo pipefail
REPO=appmeloncreator/ios27-negroni
WORKFLOW="macOS kernel build"
sha=$(git -C "$(dirname "$0")/.." rev-parse "${1:-HEAD}") || { echo "unknown commit ${1:-HEAD}" >&2; exit 2; }
echo "commit $sha"

id=""
for _ in $(seq 1 90); do   # up to 30 min for the run to appear
  id=$(gh run list -R "$REPO" -w "$WORKFLOW" -L 20 --json databaseId,headSha,createdAt \
        --jq "[.[] | select(.headSha == \"$sha\")] | sort_by(.createdAt) | last | .databaseId // empty" 2>/dev/null)
  [[ "$id" =~ ^[0-9]+$ ]] && break
  id=""; sleep 20
done
[ -n "$id" ] || { echo "no run for $sha" >&2; exit 3; }
echo "run $id https://github.com/$REPO/actions/runs/$id"

status=""
while :; do
  status=$(gh run view "$id" -R "$REPO" --json status --jq .status 2>/dev/null) || { sleep 30; continue; }
  [ "$status" = completed ] && break
  sleep 60
done
conclusion=$(gh run view "$id" -R "$REPO" --json conclusion --jq .conclusion)
echo "conclusion $conclusion"
gh run view "$id" -R "$REPO" --json jobs --jq '.jobs[].steps[] | select(.conclusion == "failure") | "FAILED: " + .name'
[ "$conclusion" = success ]
