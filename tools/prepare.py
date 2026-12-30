"""Materialize the pinned upstream and Mimizc changes in a fresh directory."""
import argparse
from pathlib import Path
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[1]
MOZC = "83e3c2bc7dd937cdfaeefc12dffce68a1e4a58bb"
FCITX = "785ed3a861dea1ee54ab0bb8964b21737fd5660e"


def sync_icons(dest):
    images = dest / "src/data/images"
    for name, target in [
        ("mimizc.ico", "win/product_icon.ico"),
        ("mimizc.ico", "win/product_icon_langbar.ico"),
        ("mimizc-128.png", "product_icon_32bpp-128.png"),
        ("mimizc-32.png", "unix/ime_product_icon_opensource-32.png"),
    ]:
        source = ROOT / "assets" / name
        output = images / target
        if not output.exists() or source.read_bytes() != output.read_bytes():
            shutil.copyfile(source, output)


def prepare(dest, fcitx=False, baseline=False, local=None):
    owner, revision = ("fcitx", FCITX) if fcitx else ("google", MOZC)
    remote = local or f"https://github.com/{owner}/mozc.git"
    dest.mkdir(parents=True, exist_ok=False)

    def git(*args):
        subprocess.run(["git", *args], cwd=dest, check=True)

    git("init", "-q")
    git("config", "core.autocrlf", "false")
    git("fetch", "--depth=1", str(remote), revision)
    git("checkout", "--detach", revision)
    if fcitx:
        info = subprocess.check_output(["git", "cat-file", "-p", "HEAD"], cwd=dest)
        if b"parent " + MOZC.encode() not in info.splitlines():
            raise RuntimeError("Fcitx5 fork does not include the selected Mozc revision")
    if not baseline:
        for patch in ["mimizc"] + (["fcitx5"] if fcitx else []):
            git("apply", "--index", str(ROOT / "patches" / (patch + ".patch")))
        shutil.copytree(ROOT / "src/mimizc", dest / "src/mimizc")
        sync_icons(dest)
        git("add", "--", "src/mimizc", "src/data/images")
        git("diff", "--cached", "--check")
    print(f"Prepared {revision} in {dest / 'src'}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--dest", type=Path, default=ROOT / "build/mozc")
    parser.add_argument("--local", type=Path, help="Existing upstream Git repository")
    group = parser.add_mutually_exclusive_group()
    group.add_argument("--fcitx5", action="store_true", help="Also build the Fcitx5 adapter")
    group.add_argument("--baseline", action="store_true", help="Unmodified google/mozc")
    args = parser.parse_args()
    prepare(args.dest.resolve(), args.fcitx5, args.baseline,
            args.local.resolve() if args.local else None)
