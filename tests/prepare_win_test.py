"""Exercise incremental Windows patch updates against a disposable Git tree."""
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import prepare_win


class PrepareWindowsTest(unittest.TestCase):
    def test_upgrade_and_conflict(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "patches").mkdir()
            current = root / "patches/mimizc.patch"
            dest = root / "mozc"
            (dest / "src/mimizc").mkdir(parents=True)

            def git(*args):
                return subprocess.check_output(["git", *args], cwd=dest)

            git("init", "-q")
            git("config", "core.autocrlf", "false")
            a, b = dest / "a", dest / "b"
            a.write_bytes(b"base\n")
            b.write_bytes(b"base\n")
            git("add", "a", "b")
            git("-c", "user.name=Test", "-c", "user.email=test@example.org",
                "commit", "-qm", "base")
            revision = git("rev-parse", "HEAD").decode().strip()
            a.write_bytes(b"first\n")
            first = git("diff", "--", "a")
            b.write_bytes(b"second\n")
            current.write_bytes(first + git("diff", "--", "b"))
            b.write_bytes(b"base\n")
            git("add", "a")
            index = git("write-tree")
            with patch.multiple(prepare_win, ROOT=root, MOZC=revision):
                prepare_win.sync_windows(dest)
                prepare_win.sync_windows(dest)
                self.assertEqual(b.read_bytes(), b"second\n")
                self.assertEqual(git("write-tree"), index)
                current.write_bytes(first)
                prepare_win.sync_windows(dest)
                self.assertEqual(b.read_bytes(), b"base\n")
                current.write_bytes(first.replace(b"+first", b"+third"))
                prepare_win.sync_windows(dest)
                self.assertEqual(a.read_bytes(), b"third\n")
                a.write_bytes(b"local edit\n")
                with self.assertRaises(SystemExit):
                    prepare_win.sync_windows(dest)
                self.assertEqual(a.read_bytes(), b"local edit\n")


if __name__ == "__main__":
    unittest.main()
