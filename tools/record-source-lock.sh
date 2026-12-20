#!/usr/bin/env bash
# Record exact Git revisions for a multi-repository source workspace.
# Read-only inspection; writes only the requested local Markdown lock file.
set -Eeuo pipefail
umask 077

if [[ $# -lt 1 || $# -gt 2 ]]; then
  printf 'Usage: %s WORKSPACE [OUTPUT]\n' "$0" >&2
  exit 2
fi

WORKSPACE_INPUT="$1"
if [[ ! -d "$WORKSPACE_INPUT" ]]; then
  printf 'Workspace directory does not exist.\n' >&2
  exit 2
fi
WORKSPACE="$(cd -- "$WORKSPACE_INPUT" && pwd -P)"
OUTPUT="${2:-${WORKSPACE}/HIOS-source-lock.md}"
mkdir -p -- "$(dirname -- "$OUTPUT")"
TMP="${OUTPUT}.tmp.$$"
trap 'rm -f -- "$TMP"' EXIT

{
  printf '# HIOS source workspace lock\n\n'
  printf -- '- Collected (UTC): %s\n' "$(date -u '+%Y-%m-%dT%H:%M:%SZ')"
  printf -- '- Workspace label: %s\n' "$(basename -- "$WORKSPACE")"
  printf -- '- Method: read-only Git metadata inspection\n'
  printf -- '- No fetch, checkout, reset, update, build or package operation performed\n\n'
  printf '| Relative repository path | Origin URL (sanitized) | Commit SHA | Branch | Working tree |\n'
  printf '|---|---|---|---|---|\n'
} > "$TMP"

count=0
while IFS= read -r -d '' marker; do
  repo_dir="$(dirname -- "$marker")"
  top="$(git -C "$repo_dir" rev-parse --show-toplevel 2>/dev/null || true)"
  [[ -n "$top" ]] || continue
  top="$(cd -- "$top" && pwd -P)"
  repo_real="$(cd -- "$repo_dir" && pwd -P)"
  [[ "$top" == "$repo_real" ]] || continue

  relative="${repo_real#"$WORKSPACE"/}"
  [[ "$relative" != "$repo_real" ]] || relative="."
  remote="$(git -C "$repo_real" remote get-url origin 2>/dev/null || printf 'no origin remote')"
  remote="$(printf '%s' "$remote" | sed -E \
    -e 's#(https?://)[^/@]+:[^/@]+@#\\1[REDACTED]@#' \
    -e 's#([?&](access_token|token|password)=)[^&[:space:]]+#\\1[REDACTED]#Ig')"
  remote="${remote//|/\\|}"
  relative="${relative//|/\\|}"
  commit="$(git -C "$repo_real" rev-parse --verify HEAD 2>/dev/null || printf 'UNKNOWN')"
  branch="$(git -C "$repo_real" symbolic-ref --quiet --short HEAD 2>/dev/null || printf 'DETACHED')"
  dirty_count="$(git -C "$repo_real" status --porcelain 2>/dev/null | wc -l | tr -d ' ')"
  if [[ "${dirty_count:-0}" == "0" ]]; then
    state="clean"
  else
    state="DIRTY (${dirty_count} paths)"
  fi

  printf '| %s | %s | %s | %s | %s |\n' \
    "$relative" "$remote" "$commit" "$branch" "$state" >> "$TMP"
  count=$((count + 1))
done < <(find "$WORKSPACE" -mindepth 1 \( -type d -name .git -o -type f -name .git \) -print0)

if [[ "$count" -eq 0 ]]; then
  printf 'No Git repositories found under the workspace.\n' >&2
  exit 1
fi

printf '\nTotal repositories recorded: %s\n' "$count" >> "$TMP"
printf '\nReview all remote URLs and dirty flags before sharing this report.\n' >> "$TMP"
mv -- "$TMP" "$OUTPUT"
trap - EXIT
chmod 600 "$OUTPUT"
printf 'Source lock written to: %s\n' "$OUTPUT"
printf 'Repositories recorded: %s\n' "$count"
