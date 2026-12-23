"""Builds a game for the 3DS: build/<id>/<id>.3dsx

python tools/build.py GAME.json [--jobs N] [--out FOLDER] [--verbose]
--out is the folder for everything made (default build/<id>); the atlas is shared in build/atlas.
A file is compiled again only when it, a header under engine, compat or the game's folder, the json or this
file is newer than its object, or its command line changed (kept in a .cmd file beside the object).

GAME.json: {"id", "title", "subtitle" (the long description), "author", "version",
  "icon": {"glyph": "@", "shade": [150, 96, 40], "back": [14, 12, 22]},      optional
  "sources": [the game's C files, the adapter], "include": [folders], "defines": ["NAME", "NAME=\\"x\\""],
  "core": {"sources": [globs], "exclude": [file names], "include": [folders], "defines": [...],  optional:
           "per_file": {"main.c": ["-Dmain=rogue_main"]},                       a game's own old code,
           "rules": "rules.py"}}                                                 built loosely
All paths are relative to the json. rules.py runs as `python -I rules.py OUTFOLDER` and writes patched copies of
some or all core sources; a copy with the same name replaces the original.
Needs devkitARM, libctru, citro3d, picasso, smdhtool and 3dsxtool: set DEVKITPRO, or have it in one of the
places below.
"""
import argparse
import concurrent.futures
import glob
import json
import os
import pathlib
import shutil
import struct
import subprocess
import sys
import zlib

sys.dont_write_bytecode = True
HERE = pathlib.Path(__file__).resolve().parent
PLACES = [os.environ.get("DEVKITPRO", ""), "C:/msys64/opt/devkitpro", "C:/devkitPro", "/opt/devkitpro"]
CPU = ["-march=armv6k", "-mtune=mpcore", "-mfloat-abi=hard", "-mtp=soft"]
COMMON = CPU + ["-std=gnu11", "-O2", "-g", "-mword-relocations", "-ffunction-sections", "-D__3DS__"]
STRICT = ["-Wall", "-Wextra", "-Werror", "-Wno-format-truncation"]      # long text is cut on purpose
# Old games count on numbers wrapping around, on char having a sign and on common symbols; modern compilers
# promise none of it.
LOOSE = ["-w", "-fwrapv", "-fsigned-char", "-fno-builtin", "-fno-common", "-Wno-return-mismatch",
         "-Wno-incompatible-pointer-types"]
ENGINE_DIRS = ["core", "view", "ui", "app"]
NEEDS_COMPAT = ("dc_terminal.c", "dc_host.c", "dc_from_term.c")     # the engine files that use the curses names
HEADERS = (".h", ".hpp", ".inc", ".pica")


def find_devkitpro():
    for place in PLACES:
        if place and (pathlib.Path(place) / "devkitARM").is_dir():
            return pathlib.Path(place)
    raise SystemExit("devkitPro not found: set DEVKITPRO to its folder")


class Build:
    def __init__(self, args):
        self.args = args
        self.root = args.root
        self.json = args.game.resolve()
        self.base = self.json.parent
        self.game = json.loads(self.json.read_text(encoding="utf-8"))
        for key in ("id", "title", "subtitle", "author", "version", "sources"):
            if key not in self.game:
                raise SystemExit("%s: no \"%s\"" % (self.json.name, key))
        self.id = self.game["id"]
        self.out = (args.out or self.root / "build" / self.id).resolve()
        self.atlas = self.root / "build" / "atlas" / "atlas.c"
        self.objects = self.out / "objects"
        self.objects.mkdir(parents=True, exist_ok=True)
        self.core = self.game.get("core")
        self.home = find_devkitpro()
        self.tools, self.ctru = self.home / "tools" / "bin", self.home / "libctru"
        self.cc = [str(self.home / "devkitARM" / "bin" / "arm-none-eabi-gcc")]
        self.newest_header = 0.0
        self.header_text = ""

    # -- small helpers
    def path(self, place):
        """As the compiler gets it: relative to the repo when it can be, with forward slashes."""
        place = pathlib.Path(os.path.abspath(place))
        try:
            return place.relative_to(self.root).as_posix()
        except ValueError:
            return place.as_posix()

    def run(self, command, show=True):
        command = [str(part) for part in command]
        done = subprocess.run(command, capture_output=True, text=True, cwd=self.root)
        if done.returncode != 0:
            return False, "%s%s" % (done.stdout, done.stderr)
        return True, done.stdout + done.stderr

    def must(self, command):
        ok, text = self.run(command)
        if not ok:
            raise SystemExit("%s\n%s" % (" ".join(str(part) for part in command), text))
        return text

    def scan_headers(self, folders):
        """Newest time of any header in the folders, and whether one of them uses BUILD_ID."""
        for folder in folders:
            for where, _, names in os.walk(folder):
                for name in names:
                    if name.endswith(HEADERS):
                        full = os.path.join(where, name)
                        self.newest_header = max(self.newest_header, os.path.getmtime(full))
                        if name.endswith(".h") and "BUILD_ID" in pathlib.Path(full).read_text(errors="replace"):
                            self.header_text = "BUILD_ID"

    def build_id(self):
        if not (self.root / ".git").exists():       # a downloaded copy has no commit to name
            return "source"
        words = [self.must(["git", "-C", self.root, "rev-parse", "--short", "HEAD"]).strip()]
        places = [p for p in ("engine", "compat", "tools", "games", "vendor") if (self.root / p).exists()]
        if self.must(["git", "-C", self.root, "status", "--porcelain", "--", *places]).strip():
            words.append("+changes")
        return "".join(words)

    # -- the parts of a build
    def engine_sources(self):
        engine = self.root / "engine"
        files = []
        for folder in ENGINE_DIRS:
            files += sorted((engine / folder).glob("*.c"))
        files += sorted((engine / "plat" / "3ds").glob("*.c"))
        return [f for f in files if f.name != "dc_mark.c"]

    def core_files(self):
        """The old game's sources: from the globs, minus the excluded, patched ones in place of the originals."""
        core = self.core
        found = []
        for pattern in core["sources"]:
            found += [pathlib.Path(p) for p in sorted(glob.glob(str(self.base / pattern), recursive=True))]
        found = [f for f in found if f.name not in core.get("exclude", [])]
        patched = {}
        if core.get("rules"):
            fixes = self.out / "fixes"
            fresh = self.out / "fixes_new"
            shutil.rmtree(fresh, ignore_errors=True)
            fresh.mkdir(parents=True)
            self.must([sys.executable, "-I", self.base / core["rules"], fresh])
            fixes.mkdir(exist_ok=True)
            for name in {p.name for p in fixes.iterdir()} - {p.name for p in fresh.iterdir()}:
                (fixes / name).unlink()
            for new in fresh.iterdir():     # keep the time of a copy that did not change: it needs no new object
                old = fixes / new.name
                if not old.exists() or old.read_bytes() != new.read_bytes():
                    shutil.copyfile(new, old)
            shutil.rmtree(fresh, ignore_errors=True)
            patched = {p.name: p for p in fixes.iterdir() if p.suffix == ".c"}
            for name in set(patched) - {f.name for f in found}:
                print("note: rules.py wrote %s, which is not a core source: left out" % name)
        return [(patched.get(f.name, f), f) for f in found]

    def jobs(self, build_id):
        """Every compile as (source, object, command) in link order, plus the pieces of the link."""
        root, game = self.root, self.game
        include = lambda folders: ["-I" + self.path(self.base / f) for f in folders]    # noqa: E731
        mine = ["-I" + self.path(root / "engine" / d) for d in ENGINE_DIRS] + ["-I" + self.path(root / "engine/plat")]
        mine += ["-I" + self.path(self.out), "-I" + str(self.ctru / "include")]
        game_include = include(game.get("include", []))
        defines = ["-D" + d for d in game.get("defines", [])]
        defines += ["-DBUILD_ID=\"%s\"" % build_id]
        strict = COMMON + STRICT + defines
        core_include = include(self.core.get("include", [])) if self.core else []
        work, begin, end, middle, rest = [], None, None, [], []

        def add(source, name, command, bucket):
            target = self.objects / (name + ".o")
            work.append((source, target, command + ["-c", self.path(source), "-o", self.path(target)]))
            bucket.append(target)
            return target
        mark = self.root / "engine" / "core" / "dc_mark.c"
        marks = []
        for which in ("begin", "end"):
            marks.append(add(mark, which, [*self.cc, *COMMON, "-DDC_MARK=" + which, *mine], []))
        if self.core:
            for source, original in self.core_files():
                relative = original.relative_to(self.base).as_posix() if original.is_relative_to(self.base) \
                    else original.name
                extra = self.core.get("per_file", {}).get(original.name, [])
                command = [*self.cc, *COMMON, *LOOSE, "-I" + self.path(root / "compat"),
                           "-I" + self.path(root / "engine/core"), "-I" + self.path(original.parent),
                           *include(self.core.get("include", [])), *["-D" + d for d in self.core.get("defines", [])],
                           *extra, "-include", self.path(root / "compat/dc_rename.h")]
                add(source, "core__" + relative.replace("/", "__"), command, middle)
        for source in self.engine_sources():
            relative = source.relative_to(root / "engine").as_posix()
            compat = ["-I" + self.path(root / "compat")] if source.name in NEEDS_COMPAT else []
            add(source, "engine__" + relative.replace("/", "__"),
                [*self.cc, *strict, *compat, *mine, *game_include], rest)
        self.make_atlas()
        add(self.atlas, "atlas", [*self.cc, *strict, *mine], rest)
        compat = ["-I" + self.path(root / "compat")]
        for name in game["sources"]:
            source = (self.base / name).resolve()
            relative = source.relative_to(self.base).as_posix() if source.is_relative_to(self.base) else source.name
            add(source, "game__" + relative.replace("/", "__"),
                [*self.cc, *strict, *compat, *core_include, *mine, *game_include], rest)
        return work, marks, middle, rest

    def make_atlas(self):
        sources = [HERE / "make_atlas.py", HERE / "pack_pc_font.py", self.root / "engine/view/dc_atlas.h",
                   *(self.root / "vendor").rglob("*.bdf")]
        if self.atlas.is_file() and self.atlas.stat().st_mtime >= max(p.stat().st_mtime for p in sources):
            return
        self.atlas.parent.mkdir(parents=True, exist_ok=True)
        part = self.atlas.with_suffix(".tmp")
        self.must([sys.executable, "-I", HERE / "make_atlas.py", part])
        os.replace(part, self.atlas)

    def compile_all(self, work):
        """Compiles what is out of date; returns whether anything was."""
        json_time = max(self.json.stat().st_mtime, pathlib.Path(__file__).stat().st_mtime, self.newest_header,
                        (self.out / "quad_shbin.h").stat().st_mtime)
        todo = []
        for source, target, command in work:
            # BUILD_ID changes with every commit: it counts only for files that show it somewhere.
            uses = self.header_text or "BUILD_ID" in source.read_text(errors="replace")
            stamp = "\n".join(c for c in command if uses or not c.startswith("-DBUILD_ID="))
            stamp_file = target.with_suffix(".cmd")
            if (target.is_file() and target.stat().st_mtime >= max(source.stat().st_mtime, json_time)
                    and stamp_file.is_file() and stamp_file.read_text() == stamp):
                continue
            todo.append((source, target, command, stamp, stamp_file))

        def compile_one(item):
            source, target, command, stamp, stamp_file = item
            stamp_file.unlink(missing_ok=True)
            target.unlink(missing_ok=True)
            ok, text = self.run(command)
            if ok:
                stamp_file.write_text(stamp)
            return ok, source, command, text
        with concurrent.futures.ThreadPoolExecutor(self.args.jobs) as pool:
            results = list(pool.map(compile_one, todo))
        failed = [r for r in results if not r[0]]
        for _, source, command, text in failed:
            print("\n=== %s" % self.path(source), file=sys.stderr)
            if self.args.verbose:
                print(" ".join(command), file=sys.stderr)
            print(text.rstrip(), file=sys.stderr)
        if failed:
            raise SystemExit("%d of %d files did not compile" % (len(failed), len(todo)))
        print("compiled %d of %d files" % (len(todo), len(work)))
        return bool(todo)

    def link(self, objects, again, result, extra, libs):
        stamp_file = result.with_suffix(".link")
        stamp = "\n".join([*map(str, extra), *map(str, objects), *libs])
        if (not again and result.is_file() and stamp_file.is_file() and stamp_file.read_text() == stamp):
            return False
        stamp_file.unlink(missing_ok=True)
        self.must([*self.cc, *extra, *map(self.path, objects), *libs, "-o", self.path(result)])
        stamp_file.write_text(stamp)
        return True

    def shader(self):
        pica = self.root / "engine" / "plat" / "3ds" / "quad.v.pica"
        header = self.out / "quad_shbin.h"
        if header.is_file() and header.stat().st_mtime >= pica.stat().st_mtime:
            return
        self.must([self.tools / "picasso", "-o", self.out / "quad.shbin", pica])
        shader = (self.out / "quad.shbin").read_bytes()
        words = struct.unpack("<%dI" % (len(shader) // 4), shader)
        header.write_text("#include <3ds/types.h>\nstatic const u32 quad_shbin_size = %d;\nstatic const u32 quad_shbin[] = {\n%s\n};\n"
                          % (len(shader), ", ".join("0x%x" % word for word in words)))

    def icon(self, path):
        """The game's glyph, raised above a floor of dots. Drawn from the same font as the game."""
        sys.path.insert(0, str(HERE))
        import make_atlas
        spec = self.game.get("icon", {})
        shade, back = spec.get("shade", [150, 96, 40]), spec.get("back", [14, 12, 22])
        glyphs = make_atlas.read_bdf(make_atlas.ST, 8, 16)
        times, size = 3, 48
        pixels = bytearray(bytes(back) * (size * size))

        def put(x, y, color):
            if 0 <= x < size and 0 <= y < size:
                pixels[(y * size + x) * 3:(y * size + x) * 3 + 3] = bytes(color)
        dots = [min(255, c + d) for c, d in zip(back, (60, 58, 74))]
        for cy in range(4, size, 10):
            for cx in range(4, size, 10):
                for i in range(4):
                    put(cx + i % 2, cy + i // 2, dots)
        glyph = glyphs[ord(spec.get("glyph", "@"))]
        ink = [(x, y) for y in range(16 * times) for x in range(8 * times) if glyph[y // times][x // times]]
        left, top = min(p[0] for p in ink), min(p[1] for p in ink)
        width, height = max(p[0] for p in ink) - left + 1, max(p[1] for p in ink) - top + 1
        for depth in range(7, -1, -1):
            color = (255, 255, 255) if depth == 0 else [max(0, round(c * (1 - depth * 0.094))) for c in shade]
            for x, y in ink:
                put((size - width) // 2 + x - left + depth // 2 - 1, (size - height) // 2 + y - top + depth // 2 - 1,
                    color)
        rows = b"".join(b"\0" + bytes(pixels[y * size * 3:(y + 1) * size * 3]) for y in range(size))

        def chunk(kind, data):
            return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
        path.write_bytes(bytes([137, 80, 78, 71, 13, 10, 26, 10]) + chunk(b"IHDR", struct.pack(">IIBBBBB", size, size, 8, 2, 0, 0, 0))
                         + chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))

    def finish(self, objects, again):
        out, name, game = self.out, self.id, self.game
        elf, icon, result = out / (name + ".elf"), out / (name + "_icon.png"), out / (name + ".3dsx")
        self.link(objects, again, elf, ["-specs=3dsx.specs", *CPU, "-g", "-Wl,-Map=" + self.path(out / (name + ".map"))],
                  ["-L" + str(self.ctru / "lib"), "-lcitro3d", "-lctru", "-lm"])
        self.icon(icon)
        self.must([self.tools / "smdhtool", "--create", game["title"][:64], game["subtitle"][:128], game["author"][:64],
                   icon, out / (name + ".smdh")])
        self.must([self.tools / "3dsxtool", elf, result, "--smdh=" + str(out / (name + ".smdh"))])
        return result


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("game", type=pathlib.Path)
    parser.add_argument("--jobs", type=int, default=6)
    parser.add_argument("--out", type=pathlib.Path, help="folder for the results (default build/<id>)")
    parser.add_argument("--verbose", "-v", action="store_true", help="show the command of a failed compile")
    parser.add_argument("--root", type=pathlib.Path, default=HERE.parent, help=argparse.SUPPRESS)
    args = parser.parse_args()
    args.root = args.root.resolve()
    build = Build(args)
    build.scan_headers([build.root / "engine", build.root / "compat", build.base])
    build.shader()
    build_id = build.build_id()
    work, marks, middle, rest = build.jobs(build_id)
    again = build.compile_all(work)
    # The old game's files stay together between the two marks: everything between is cleared for a new game.
    objects = [marks[0], *middle, marks[1], *rest]
    result = build.finish(objects, again)
    print("%s: %d bytes, version %s (%s)" % (build.path(result), result.stat().st_size, build.game["version"], build_id))


if __name__ == "__main__":
    main()
