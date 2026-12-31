#!/usr/bin/env python3
"""Regression tests for source-lock rejection of untracked and ignored inputs."""
from __future__ import annotations

import json
import os
import subprocess
import tempfile
import unittest
from pathlib import Path


REPOSITORY = Path(__file__).resolve().parents[1]
VALIDATOR = REPOSITORY / "tools" / "verify-sel4-source-lock.sh"

TEST_COMMITS = {
    ".repo/manifests": "655b1f2a67de058571b5f653688aa55440745192",
    "projects/musllibc": "b0005f86fecbd6d0257b15363a5b013446914265",
    "tools/nanopb": "cad3c18ef15a663e30e3e43e3a752b66378adec1",
    "tools/opensbi": "234ed8e427f4d92903123199f6590d144e0d9351",
    "kernel": "62e345c240a15671484530b4e6e069ce266c28d7",
    "projects/seL4_libs": "262a34dcb2f3285be01df9e5404d911132d567a6",
    "tools/seL4": "6493e0c6fab360eb81a8115a49c9ca7bc280c48a",
    "projects/sel4_projects_libs": "b9137c0d905ce966a02b1c9a0c6c0e4beb48223b",
    "projects/sel4runtime": "86489cf6efab9f314964e79468c036e9035394c7",
    "projects/sel4test": "f27e4f4cdd020ef9b37f15ded76a3b38477761f0",
    "projects/util_libs": "ef49a397b7044fc38b609a99a8c6265a97913b8e",
}
MANIFEST_BLOBS = {
    "HEAD:default.xml": "e9881ad6906efe85c161b1bad9b6be7c83f8e789",
    "HEAD:17.0.0.xml": "f8e6053a6440ed5157131c97f128a2f5892ed78e",
}

MOCK_GIT = r"""#!/usr/bin/env python3
import json
import os
import sys
from pathlib import Path

args = sys.argv[1:]
if len(args) < 3 or args[0] != "-C":
    raise SystemExit(98)
workspace = Path(os.environ["MOCK_WORKSPACE"]).resolve()
repo = Path(args[1]).resolve()
try:
    relative = repo.relative_to(workspace).as_posix()
except ValueError:
    raise SystemExit(99)
operation = args[2:]
expected = json.loads(os.environ["MOCK_EXPECTED_COMMITS"])
if operation[:2] == ["rev-parse", "--verify"]:
    target = operation[2] if len(operation) > 2 else ""
    if target == "HEAD":
        value = expected.get(relative)
    else:
        value = {
            "HEAD:default.xml": "e9881ad6906efe85c161b1bad9b6be7c83f8e789",
            "HEAD:17.0.0.xml": "f8e6053a6440ed5157131c97f128a2f5892ed78e",
        }.get(target)
    if value is None:
        raise SystemExit(1)
    print(value)
    raise SystemExit(0)
if operation and operation[0] == "status":
    if "--untracked-files=all" not in operation or "--ignored=matching" not in operation:
        raise SystemExit(97)
    if relative == os.environ.get("MOCK_DIRTY_REPO"):
        if os.environ.get("MOCK_DIRTY_KIND") == "ignored":
            print("!! injected-ignored-input")
        else:
            print("?? injected-untracked-input")
    raise SystemExit(0)
if operation and operation[0] == "diff":
    raise SystemExit(0)
raise SystemExit(96)
"""


class SourceLockValidatorTests(unittest.TestCase):
    def setUp(self) -> None:
        self.temp = tempfile.TemporaryDirectory()
        self.root = Path(self.temp.name)
        self.workspace = self.root / "workspace"
        self.bin_dir = self.root / "bin"
        self.workspace.mkdir()
        self.bin_dir.mkdir()
        for relative in TEST_COMMITS:
            (self.workspace / relative).mkdir(parents=True, exist_ok=True)
        self.fake_git = self.bin_dir / "git"
        self.fake_git.write_text(MOCK_GIT, encoding="utf-8")
        self.fake_git.chmod(0o755)

    def tearDown(self) -> None:
        self.temp.cleanup()

    def run_validator(self, *, dirty_repo: str = "", dirty_kind: str = "") -> subprocess.CompletedProcess[str]:
        env = os.environ.copy()
        env["PATH"] = f"{self.bin_dir}{os.pathsep}{env.get('PATH', os.defpath)}"
        env["MOCK_WORKSPACE"] = str(self.workspace)
        env["MOCK_EXPECTED_COMMITS"] = json.dumps(TEST_COMMITS)
        env["MOCK_DIRTY_REPO"] = dirty_repo
        env["MOCK_DIRTY_KIND"] = dirty_kind
        return subprocess.run(
            ["bash", str(VALIDATOR), "test", str(self.workspace)],
            check=False,
            capture_output=True,
            text=True,
            env=env,
        )

    def test_clean_pinned_workspace_passes(self) -> None:
        result = self.run_validator()
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("SOURCE LOCK PASS", result.stdout)

    def test_untracked_source_input_is_rejected(self) -> None:
        result = self.run_validator(dirty_repo="kernel", dirty_kind="untracked")
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("untracked, or ignored paths are present (kernel)", result.stderr)

    def test_ignored_source_input_is_rejected(self) -> None:
        result = self.run_validator(dirty_repo="projects/musllibc", dirty_kind="ignored")
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("untracked, or ignored paths are present (projects/musllibc)", result.stderr)

    def test_local_manifest_override_is_rejected(self) -> None:
        overrides = self.workspace / ".repo" / "local_manifests"
        overrides.mkdir(parents=True)
        (overrides / "override.xml").write_text("<manifest/>\n", encoding="utf-8")
        result = self.run_validator()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("local repo manifests are present", result.stderr)


if __name__ == "__main__":
    unittest.main()
