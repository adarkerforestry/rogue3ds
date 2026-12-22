"""Makes build/<id>/<id>-3ds.zip, ready to unpack onto an SD card: python tools/package.py GAME.json
Run it after tools/build.py. The zip holds 3ds/<id>/<id>.3dsx, and the files of the json's optional
"package": {"files": {"name in zip": "path relative to the json"}, "folders": ["empty folder/"]}.
Names in the zip are put under 3ds/<id>/.
"""
import hashlib
import json
import pathlib
import sys
import zipfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
sys.dont_write_bytecode = True


def main():
    if len(sys.argv) != 2:
        raise SystemExit(__doc__)
    path = pathlib.Path(sys.argv[1]).resolve()
    game = json.loads(path.read_text(encoding="utf-8"))
    name = game["id"]
    folder = "3ds/%s/" % name
    spec = game.get("package", {})
    build = ROOT / "build" / name
    # Made here so the console needn't: each took it 12 seconds on a large, nearly full card.
    empty = [folder + f for f in spec.get("folders", [])]
    files = {build / (name + ".3dsx"): folder + name + ".3dsx"}
    files.update({path.parent / source: folder + target for target, source in spec.get("files", {}).items()})
    target = build / (name + "-3ds.zip")
    with zipfile.ZipFile(target, "w", zipfile.ZIP_DEFLATED) as package:
        for entry in empty:
            package.writestr(zipfile.ZipInfo(entry, (1985, 1, 1, 0, 0, 0)), b"")
        for source, entry in files.items():
            # A fixed date, so the same files always give the same zip.
            info = zipfile.ZipInfo(entry, (1985, 1, 1, 0, 0, 0))
            info.compress_type = zipfile.ZIP_DEFLATED
            package.writestr(info, source.read_bytes())
    print("%s  SHA-256 %s" % (target.relative_to(ROOT), hashlib.sha256(target.read_bytes()).hexdigest()))


if __name__ == "__main__":
    main()
