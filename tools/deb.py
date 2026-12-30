"""Stage only Mimizc files. No system-wide installation or IME activation."""
import argparse
from pathlib import Path
import shutil
import subprocess
import tempfile
from zipfile import ZipFile


def copy(src, dest, mode=0o644):
    dest.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(src, dest)
    dest.chmod(mode)


def package(src, output, fcitx, shlibs):
    with tempfile.TemporaryDirectory() as temp:
        stage = Path(temp) / "pkg"
        usr = stage / "usr"
        bins = src / "bazel-bin"
        with ZipFile(bins / "unix/mozc.zip") as archive:
            for entry in archive.infolist():
                if entry.is_dir():
                    continue
                name = entry.filename
                if ".." in Path(name).parts or not name.startswith((
                        "usr/lib/mimizc/", "usr/lib/ibus-mimizc/",
                        "usr/share/ibus-mimizc/", "usr/share/icons/mimizc/",
                        "usr/share/ibus/component/mimizc.xml")):
                    continue
                file = Path(archive.extract(entry, stage))
                file.chmod(0o755 if name.startswith("usr/lib/") else 0o644)

        executables = [usr / "lib/mimizc" / ("mimizc_" + tool)
                       for tool in ("server", "renderer", "tool")]
        executables.append(usr / "lib/ibus-mimizc/ibus-engine-mimizc")
        xml = (usr / "share/ibus/component/mimizc.xml").read_text()
        if "org.mimizc.IBus.Mimizc" not in xml or "/usr/lib/ibus-mimizc/ibus-engine-mimizc" not in xml:
            raise ValueError("IBus component and engine do not match")
        if fcitx:
            adapter = src / "unix/fcitx5"
            multiarch = subprocess.check_output(["dpkg-architecture", "-qDEB_HOST_MULTIARCH"],
                                                text=True).strip()
            plugin = usr / "lib" / multiarch / "fcitx5/fcitx5-mimizc.so"
            copy(bins / "unix/fcitx5/fcitx5-mozc.so", plugin, 0o755)
            executables.append(plugin)
            copy(adapter / "mozc-addon.conf", usr / "share/fcitx5/addon/mimizc.conf")
            copy(adapter / "mozc.conf", usr / "share/fcitx5/inputmethod/mimizc.conf")
            for po in (adapter / "po").glob("*.po"):
                target = usr / "share/locale" / po.stem / "LC_MESSAGES/fcitx5-mimizc.mo"
                target.parent.mkdir(parents=True, exist_ok=True)
                subprocess.run(["msgfmt", po, "-o", target], check=True)
            icons = usr / "share/icons/hicolor"
            copy(src / "data/images/unix/ime_product_icon_opensource-32.png",
                 icons / "32x32/apps/fcitx_mimizc.png")
            for icon in (src.parent / "scripts/icons").glob("ui-*.png"):
                copy(icon, icons / "48x48/apps" / ("fcitx_mimizc_" + icon.name[3:]))
        for path in executables:
            with path.open("rb") as stream:
                header = stream.read(4)
            if header != b"\x7fELF":
                raise ValueError(f"Missing ELF binary {path}")
            subprocess.run(["strip", "--strip-unneeded", path], check=True)
        doc = usr / "share/doc/mimizc"
        copy(src.parent / "LICENSE", doc / "copyright")
        copy(src / "data/dictionary_oss/README.txt", doc / "dictionary.txt")
        copy(src / "data/installer/credits_en.html", doc / "credits.html")
        # Use the build distribution's actual ABI dependencies.
        debian = Path(temp) / "debian"
        debian.mkdir()
        (debian / "control").write_text("Source: mimizc\n")
        overrides = ["-L" + str(shlibs.resolve())] if shlibs else []
        deps = subprocess.check_output(["dpkg-shlibdeps", "-O", *overrides, *executables],
                                       cwd=temp, text=True).strip().removeprefix("shlibs:Depends=")
        arch = subprocess.check_output(["dpkg", "--print-architecture"], text=True).strip()
        (stage / "DEBIAN").mkdir()
        frameworks = "ibus | fcitx5" if fcitx else "ibus"
        (stage / "DEBIAN/control").write_text(
            f"Package: mimizc\nVersion: 0.1.0~dev1\nArchitecture: {arch}\n"
            f"Maintainer: Mimizc Project\nDepends: {frameworks}, qt6-qpa-plugins, {deps}\n"
            "Description: Mimizc Japanese input method based on Mozc\n")
        for directory in stage.rglob("*"):
            if directory.is_dir():
                directory.chmod(0o755)
        stage.chmod(0o755)
        (stage / "DEBIAN/control").chmod(0o644)
        output.parent.mkdir(parents=True, exist_ok=True)
        subprocess.run(["dpkg-deb", "--root-owner-group", "-Zxz", "-z3", "--build", stage, output], check=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--src", type=Path, default=Path("build/mozc/src"))
    parser.add_argument("--fcitx5", action="store_true")
    parser.add_argument("--output", type=Path, default=Path("dist/mimizc.deb"))
    parser.add_argument("--shlibs", type=Path, help="shlibs.local for SDK libraries")
    args = parser.parse_args()
    package(args.src.resolve(), args.output, args.fcitx5, args.shlibs)
