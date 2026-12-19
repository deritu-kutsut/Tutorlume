#!/usr/bin/env python3
"""Builds one downloadable package per editor into dist/release/. Standard library only; nothing is published.

    python tools/package.py                                     # all packages that need no editor
    python tools/package.py --unreal "C:/Program Files/Epic Games/UE_5.8"   # also the precompiled Unreal plugin

The Roblox plugin needs `lune` on PATH. The native libraries are the ones bundled with the Unity package.
"""
from __future__ import annotations

import argparse
import gzip
import hashlib
import io
import json
import re
import shutil
import subprocess
import sys
import tarfile
import tempfile
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "dist" / "release"
UNITY = ROOT / "hosts/unity/com.dalytria.tutorlume.tutorial"
UNREAL = ROOT / "hosts/unreal/TutorlumeTutorial"
NATIVES = [UNITY / "Editor/Plugins" / p for p in (
    "Windows/x86_64/tutorlume_tutorial.dll", "Linux/x86_64/libtutorlume_tutorial.so", "macOS/libtutorlume_tutorial.dylib")]
VERSION = json.loads((UNITY / "package.json").read_text(encoding="utf-8"))["version"]
STAMP = (2026, 1, 1, 0, 0, 0)  # fixed, so the same sources give the same archive


def tree(folder: Path, prefix: str) -> dict[str, Path]:
    return {f"{prefix}/{f.relative_to(folder).as_posix()}": f
            for f in sorted(folder.rglob("*")) if f.is_file() and "__pycache__" not in f.parts and f.suffix != ".pdb"}


def files(*paths: str) -> dict[str, Path]:
    return {p: ROOT / p for p in paths}


def without_build_paths(data: bytes) -> bytes:
    """Windows binaries record full .pdb and source paths, which name the user who built them: keep file names only."""
    return re.sub(rb"[A-Za-z]:\\[^\x00]*\\([^\x00\\]+\.(?:pdb|cpp|h|inl))(?=\x00)",
                  lambda m: m.group(1).ljust(len(m.group(0)), b"\x00"), data)


def write_zip(name: str, entries: dict, readme: str = "") -> Path:
    target = OUT / f"{name}.zip"
    entries = dict(entries)
    entries.setdefault("LICENSE", ROOT / "LICENSE")
    leaked = [a for a in entries if "tests/fixtures" in a or ".es." in a or a.endswith(".es")]
    if leaked:
        sys.exit(f"{name}: test fixtures and Spanish tables are never packaged: {', '.join(sorted(leaked))}")
    if readme:
        entries["README.txt"] = readme.replace("\n", "\r\n").encode("utf-8")
    with zipfile.ZipFile(target, "w", zipfile.ZIP_DEFLATED) as archive:
        for arc, source in sorted(entries.items()):
            info = zipfile.ZipInfo(arc, STAMP)
            info.compress_type = zipfile.ZIP_DEFLATED
            info.external_attr = 0o644 << 16
            data = source if isinstance(source, bytes) else source.read_bytes()
            if arc.endswith((".dll", ".exe")):
                data = without_build_paths(data)
            if str(Path.home()).encode() in data:
                sys.exit(f"{name}: {arc} contains the path of your home folder; not packaging it")
            archive.writestr(info, data)
    return target


def unity() -> Path:
    """A UPM tarball: Package Manager > + > Add package from tarball."""
    target = OUT / f"com.dalytria.tutorlume.tutorial-{VERSION}.tgz"
    entries = tree(UNITY, "package")
    leaked = [a for a in entries if "tests/fixtures" in a or ".es." in a or a.endswith(".es") or (a.endswith(".ui.json") and not a.endswith("/tutorlume.en.ui.json"))]
    if leaked:
        sys.exit(f"unity: test fixtures and non-English tables are never packaged: {', '.join(sorted(leaked))}")
    buffer = io.BytesIO()
    with tarfile.open(fileobj=buffer, mode="w", format=tarfile.GNU_FORMAT) as archive:
        for arc, source in entries.items():
            data = source.read_bytes()
            info = tarfile.TarInfo(arc)
            info.size, info.mode = len(data), 0o644
            archive.addfile(info, io.BytesIO(data))
    target.write_bytes(gzip.compress(buffer.getvalue(), mtime=0))
    return target


def unreal(engine: Path) -> Path:
    """Precompiled for one engine version, so Blueprint-only projects can use it."""
    build = json.loads((engine / "Engine/Build/Build.version").read_text(encoding="utf-8"))
    version = f"{build['MajorVersion']}.{build['MinorVersion']}"
    work = Path(tempfile.mkdtemp(prefix="tutorlume-ue-"))  # outside the repository: UAT deletes folders in it
    config = UNREAL / "Config"
    had_config = config.exists()
    subprocess.run([str(engine / "Engine/Build/BatchFiles/RunUAT.bat"), "BuildPlugin",
                    f"-Plugin={UNREAL / 'TutorlumeTutorial.uplugin'}", f"-Package={work / 'TutorlumeTutorial'}",
                    "-TargetPlatforms=Win64", "-Rocket"], check=True)
    if not had_config and config.is_dir():
        for written in config.iterdir():  # UAT writes an empty FilterPlugin.ini into the source plugin
            written.unlink()
        config.chmod(0o777)  # folders under Documents can carry the read-only attribute, which blocks rmdir
        config.rmdir()
    entries = tree(work / "TutorlumeTutorial", "TutorlumeTutorial")
    entries = {a: s for a, s in entries.items() if "/Intermediate/" not in a}
    entries.update(tree(UNREAL / "Binaries/ThirdParty", "TutorlumeTutorial/Binaries/ThirdParty"))
    target = write_zip(f"tutorlume-unreal-{version}-win64-{VERSION}", entries, f"""Tutorlume Tutorials {VERSION} for Unreal Engine {version} (Windows 64-bit)

1. Copy the TutorlumeTutorial folder into <YourProject>/Plugins/.
2. Open the project, then Tools > Tutorlume Tutorials.
""")
    shutil.rmtree(work, ignore_errors=True)
    return target


def godot() -> Path:
    addon = ROOT / "hosts/godot/addons/tutorlume"
    entries = {a: s for a, s in tree(addon, "addons/tutorlume").items() if not a.endswith((".uid", ".import"))}
    return write_zip(f"tutorlume-godot-{VERSION}", entries, f"""Tutorlume Tutorials {VERSION} for Godot 4

1. Copy the addons/tutorlume folder into your project.
2. Project > Project Settings > Plugins: enable Tutorlume. The dock opens on the right.
""")


def roblox() -> Path:
    subprocess.run(["lune", "run", "hosts/roblox/build"], cwd=ROOT, check=True)
    return write_zip(f"tutorlume-roblox-{VERSION}", {"TutorlumeTutorial.rbxmx": ROOT / "dist/TutorlumeTutorial.rbxmx"}, f"""Tutorlume Tutorials {VERSION} for Roblox Studio

1. In Studio: Plugins tab > Plugins Folder. Copy TutorlumeTutorial.rbxmx there.
2. Restart Studio and use the Tutorlume toolbar button.
""")


def core_client_files() -> dict[str, Path]:
    """What the Python hosts need, laid out as in the repository so their relative paths keep working."""
    entries = {f"build/{lib.name}": lib for lib in NATIVES}
    entries.update(files("hosts/jasper/jasper_host.py"))
    entries.update(tree(ROOT / "examples", "examples"))
    return entries


def jasper() -> Path:
    entries = core_client_files()
    entries.update(files("hosts/jasper/README.md"))
    return write_zip(f"tutorlume-jasper-{VERSION}", entries, f"""Tutorlume Tutorials {VERSION} for JasperEngine (needs Python 3.9 or newer)

Open your project in the editor with its MCP server on:
    jasperengine-editor-cmd --mcp-port 47615
Then, from this folder:
    python hosts/jasper/jasper_host.py --editor <path to jasperengine-editor-cmd> --port 47615 --tutorial examples/first-object.tutorial.json

Details and limits: hosts/jasper/README.md
""")


def mine_imator() -> Path:
    entries = core_client_files()
    entries.update(tree(ROOT / "hosts/mine-imator", "hosts/mine-imator"))
    return write_zip(f"tutorlume-mine-imator-experimental-{VERSION}", entries, f"""Tutorlume Tutorials {VERSION} for Mine-imator (EXPERIMENTAL, needs Python 3.9 or newer)

Mine-imator has no plugin API: this needs a patched build with the bridge in hosts/mine-imator/bridge/.
Read hosts/mine-imator/README.md first.
""")


def authoring() -> Path:
    entries = {f"authoring/{n}": ROOT / "authoring" / n for n in ("index.html", "app.js", "model.js", "README.md")}
    return write_zip(f"tutorlume-authoring-{VERSION}", entries, f"""Tutorlume authoring tool {VERSION}

Open authoring/index.html in a web browser. It runs locally; nothing is uploaded.
""")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--unreal", type=Path, help="Unreal Engine folder; builds the precompiled plugin too")
    options = parser.parse_args()
    missing = [str(lib) for lib in NATIVES if not lib.is_file()]
    if missing:
        sys.exit("missing native libraries: " + ", ".join(missing))
    OUT.mkdir(parents=True, exist_ok=True)
    built = [unity(), godot(), roblox(), jasper(), mine_imator(), authoring()]
    if options.unreal:
        built.append(unreal(options.unreal))
    sums = "".join(f"{hashlib.sha256(p.read_bytes()).hexdigest()}  {p.name}\n" for p in sorted(OUT.iterdir()) if p.suffix in (".zip", ".tgz"))
    (OUT / "SHA256SUMS.txt").write_text(sums, encoding="utf-8", newline="\n")
    for path in built:
        print(f"{path.stat().st_size:>10}  {path.relative_to(ROOT).as_posix()}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
