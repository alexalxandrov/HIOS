#!/usr/bin/env bash
# Verify the immutable source revisions of a seL4 17.0.0 workspace.
# Read-only: does not fetch, checkout, reset, build, install, or write files.
set -Eeuo pipefail

usage() {
  printf 'Usage: %s {test|proof} WORKSPACE\n' "$0" >&2
  printf '  test  = seL4Test 17.0.0 manifest workspace\n' >&2
  printf '  proof = seL4 verification 17.0.0 manifest workspace\n' >&2
}

if [[ $# -ne 2 ]]; then
  usage
  exit 2
fi

MODE="$1"
WORKSPACE_INPUT="$2"
if [[ "$MODE" != "test" && "$MODE" != "proof" ]]; then
  usage
  exit 2
fi
if [[ ! -d "$WORKSPACE_INPUT" ]]; then
  printf 'ERROR: workspace directory does not exist.\n' >&2
  exit 2
fi

WORKSPACE="$(cd -- "$WORKSPACE_INPUT" && pwd -P)"
FAILURES=0

fail() {
  printf 'FAIL: %s\n' "$1" >&2
  FAILURES=$((FAILURES + 1))
}

check_repo() {
  local label="$1"
  local relative="$2"
  local expected="$3"
  local path
  local actual
  path="$WORKSPACE/$relative"

  if [[ ! -d "$path" ]]; then
    fail "$label: missing directory $relative"
    return
  fi
  actual="$(git -C "$path" rev-parse --verify HEAD 2>/dev/null || true)"
  if [[ -z "$actual" ]]; then
    fail "$label: not a Git checkout ($relative)"
    return
  fi
  if [[ "$actual" != "$expected" ]]; then
    fail "$label: expected $expected, got $actual"
  else
    printf 'OK: %s HEAD %s\n' "$label" "$actual"
  fi
  local worktree_status
  if ! worktree_status="$(git -C "$path" status --porcelain=v1 --untracked-files=all --ignored=matching 2>/dev/null)"; then
    fail "$label: cannot inspect tracked, untracked, and ignored paths ($relative)"
    return
  fi
  if [[ -n "$worktree_status" ]]; then
    fail "$label: tracked, untracked, or ignored paths are present ($relative)"
  else
    printf 'OK: %s worktree has no tracked changes, untracked files, or ignored inputs\\n' "$label"
  fi
}

check_manifest_blob() {
  local relative="$1"
  local manifest_file="$2"
  local expected="$3"
  local actual
  actual="$(git -C "$WORKSPACE/$relative" rev-parse --verify "HEAD:$manifest_file" 2>/dev/null || true)"
  if [[ "$actual" != "$expected" ]]; then
    fail "manifest blob $manifest_file: expected $expected, got ${actual:-missing}"
  else
    printf 'OK: manifest blob %s %s\n' "$manifest_file" "$actual"
  fi
}


check_local_manifests() {
  local directory="$WORKSPACE/.repo/local_manifests"
  local entry
  if [[ ! -d "$directory" ]]; then
    return
  fi
  entry="$(find "$directory" -mindepth 1 -print -quit 2>/dev/null || true)"
  if [[ -n "$entry" ]]; then
    fail "local repo manifests are present; review them before trusting the source lock"
  else
    printf 'OK: no local repo manifest overrides\n'
  fi
}

printf 'HIOS seL4 source lock verification\n'
printf 'Mode: %s\nWorkspace: %s\n\n' "$MODE" "$WORKSPACE"
check_local_manifests

if [[ "$MODE" == "test" ]]; then
  check_repo "seL4Test manifest" ".repo/manifests" "655b1f2a67de058571b5f653688aa55440745192"
  check_manifest_blob ".repo/manifests" "default.xml" "e9881ad6906efe85c161b1bad9b6be7c83f8e789"

  check_repo "musllibc" "projects/musllibc" "b0005f86fecbd6d0257b15363a5b013446914265"
  check_repo "nanopb" "tools/nanopb" "cad3c18ef15a663e30e3e43e3a752b66378adec1"
  check_repo "OpenSBI" "tools/opensbi" "234ed8e427f4d92903123199f6590d144e0d9351"
  check_repo "seL4 kernel" "kernel" "62e345c240a15671484530b4e6e069ce266c28d7"
  check_repo "seL4_libs" "projects/seL4_libs" "262a34dcb2f3285be01df9e5404d911132d567a6"
  check_repo "seL4_tools" "tools/seL4" "6493e0c6fab360eb81a8115a49c9ca7bc280c48a"
  check_repo "sel4_projects_libs" "projects/sel4_projects_libs" "b9137c0d905ce966a02b1c9a0c6c0e4beb48223b"
  check_repo "sel4runtime" "projects/sel4runtime" "86489cf6efab9f314964e79468c036e9035394c7"
  check_repo "sel4test" "projects/sel4test" "f27e4f4cdd020ef9b37f15ded76a3b38477761f0"
  check_repo "util_libs" "projects/util_libs" "ef49a397b7044fc38b609a99a8c6265a97913b8e"
else
  check_repo "verification manifest" ".repo/manifests" "769124de60692b1ad9f52596a1db439f4fccd8f6"
  check_manifest_blob ".repo/manifests" "17.0.0.xml" "f8e6053a6440ed5157131c97f128a2f5892ed78e"

  check_repo "HOL4" "HOL4" "ab03cec5200c8b23f9ba60c5cea958cfcd0cd158"
  check_repo "graph-refine" "graph-refine" "33d94bbdd6448ada368d4d925935e8cfdf7d93b4"
  check_repo "Isabelle" "isabelle" "e64f55a6b7d0e803f73f13e346e7630f3f021dc8"
  check_repo "l4v" "l4v" "12c300e75bb0ca0c82f76496fafacd7e614c0aba"
  check_repo "Poly/ML" "HOL4/polyml" "bf2020d077bfbb1c5911dcef20bd275c95da7162"
  check_repo "seL4 kernel (proof workspace)" "seL4" "62e345c240a15671484530b4e6e069ce266c28d7"
fi

printf '\n'
if [[ "$FAILURES" -ne 0 ]]; then
  printf 'SOURCE LOCK FAILED: %s check(s) failed. No files were changed.\n' "$FAILURES" >&2
  exit 1
fi

printf 'SOURCE LOCK PASS: all expected repository commits and manifest blobs match.\n'
printf 'Note: this checks pinned HEADs and tracked modifications only; it does not verify release signatures, untracked files, build outputs, or proof validity.\n'
printf 'No network access or filesystem writes were performed by this script.\n'
