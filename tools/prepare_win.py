"""Prepare or update a pinned Windows tree without resetting its working files."""
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

from prepare import MOZC, ROOT, prepare


def sync_windows(dest):
    if not dest.exists():
        prepare(dest)
    if not (dest / ".git").is_dir():
        raise SystemExit("Not a prepared Mozc tree. Use a fresh MOZC_DIR.")

    def git(*args, **kwargs):
        return subprocess.check_output(["git", *args], cwd=dest, **kwargs)

    if git("rev-parse", "HEAD").decode().strip() != MOZC:
        raise SystemExit("Unexpected Mozc revision. Use a fresh MOZC_DIR.")

    patch = (ROOT / "patches/mimizc.patch").read_bytes()
    saved = dest / ".git/mimizc-applied.patch"

    def applied(data):
        return subprocess.run(
            ["git", "apply", "--reverse", "--check", "-"], cwd=dest,
            input=data, stderr=subprocess.DEVNULL,
        ).returncode == 0

    previous = saved.read_bytes() if saved.exists() else None
    # A newer patch may also remove hunks. In that case its reverse check
    # alone could pass while obsolete changes remain in the tree.
    changed = previous is not None and previous != patch
    if changed or not applied(patch):
        # Legacy builds have no marker. Look for an applied prefix ending
        # at a complete file diff, never skip a failed hunk.
        if previous is None and (dest / "src/mimizc").is_dir():
            offsets = [m.start() for m in re.finditer(rb"(?m)^diff --git ", patch)]
            for offset in reversed(offsets):
                if offset and applied(patch[:offset]):
                    previous = patch[:offset]
                    break
        if not previous or previous == patch or not applied(previous):
            raise SystemExit("Cannot identify applied patch. Check local edits or use a fresh MOZC_DIR.")

        # Reconstruct both versions using a private index, leaving the
        # prepared tree's index and unrelated local edits intact.
        with tempfile.TemporaryDirectory() as tmp:
            env = dict(os.environ, GIT_INDEX_FILE=str(Path(tmp) / "index"))

            def tree(data):
                git("read-tree", "HEAD", env=env)
                git("apply", "--cached", "-", input=data, env=env)
                return git("write-tree", env=env).decode().strip()

            delta = git("diff", "--binary", "--no-renames", tree(previous), tree(patch))
            if delta:
                git("apply", "--check", "-", input=delta)
                git("apply", "-", input=delta)
        git("apply", "--reverse", "--check", "-", input=patch)
        print(f"Updated Mimizc patch in {dest}")
    if previous != patch:
        saved.write_bytes(patch)


if __name__ == "__main__":
    sync_windows(Path(sys.argv[1]).resolve())
