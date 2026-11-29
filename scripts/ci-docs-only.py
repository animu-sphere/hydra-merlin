"""Emit a GitHub Actions output only after checking the full tree diff."""

import json
import os
from pathlib import Path
import re
import subprocess
import sys


ROOT_DOCS = {
    b".github/PULL_REQUEST_TEMPLATE.md",
    b"CHANGELOG.md",
    b"CODE_OF_CONDUCT.md",
    b"CONTRIBUTING.md",
    b"README.md",
    b"SECURITY.md",
}


def git(*args: str) -> bytes:
    return subprocess.check_output(["git", *args])


def docs_only() -> bool:
    event_name = os.environ["GITHUB_EVENT_NAME"]
    if event_name not in {"pull_request", "push"}:
        return False

    event = json.loads(Path(os.environ["GITHUB_EVENT_PATH"]).read_text(encoding="utf-8"))
    base = (
        event["pull_request"]["base"]["sha"]
        if event_name == "pull_request"
        else event["before"]
    )
    if not re.fullmatch(r"[0-9a-f]{40}", base) or base == "0" * 40:
        return False

    if event_name == "pull_request":
        # The default checkout is the PR merge commit. Its first parent is the
        # tested base, so a shallow fetch is sufficient even for a long PR.
        if git("rev-parse", "--verify", "HEAD^1").strip() != base.encode():
            return False
    elif subprocess.run(
        ["git", "cat-file", "-e", f"{base}^{{commit}}"],
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
    ).returncode:
        git("fetch", "--no-tags", "--depth=1", "origin", base)

    # A rename between code and docs must classify both paths. NUL separators
    # also preserve whitespace and the original bytes of file names.
    changed = git("diff", "--name-only", "--no-renames", "-z", base, "HEAD", "--")
    paths = [path for path in changed.split(b"\0") if path]
    return bool(paths) and all(path.startswith(b"docs/") or path in ROOT_DOCS for path in paths)


if __name__ == "__main__":
    try:
        result = docs_only()
    except (KeyError, OSError, TypeError, ValueError, subprocess.CalledProcessError) as error:
        print(f"Running full CI because change scope could not be determined ({error})", file=sys.stderr)
        result = False
    print(f"docs_only={str(result).lower()}")
