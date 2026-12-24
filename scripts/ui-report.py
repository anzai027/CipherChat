"""为离线网页整理真实截图和迭代记录。"""
import argparse
import json
import re
from pathlib import Path

root = Path(__file__).resolve().parents[1]
site = root / "docs" / "ui-redesign"
pattern = re.compile(r"\[([^\]]+)\]\(screenshots/([\w/-]+)\.webp\)")
pairs = {13: (1, 2), 18: (1, 4), 23: (0, 2), 24: (0, 2)}
limits = [15, 15, 10, 10, 10, 10, 10, 5, 5, 10]


def rounds():
    data = []
    source = (site / "iterations.md").read_text(encoding="utf-8")
    for n, section in enumerate(re.split(r"(?m)^## (?=\d+ · )", source)[1:], 1):
        title, raw = section.split("\n", 1)
        if not title.startswith(f"{n:02d} · "):
            raise ValueError(title)
        gallery = pattern.findall(raw)
        pair = pairs.get(n, (0, 1))
        if max(pair) >= len(gallery):
            raise ValueError(f"Missing comparison for {title}")
        for _, photo in gallery:
            image = site / "screenshots" / (photo + ".webp")
            if not image.is_file() or image.stat().st_size < 100:
                raise FileNotFoundError(photo)
        mark = re.search(r"自评 ([\d/]+)，合计 (\d+)。", raw)
        scores = list(map(int, mark[1].split("/")))
        if (len(scores) != len(limits) or sum(scores) != int(mark[2]) or
                any(s > m for s, m in zip(scores, limits))):
            raise ValueError(f"Invalid rating for {title}")
        plain = re.sub(r"\[([^\]]+)\]\([^)]+\)", r"\1", raw).replace(chr(96), "")
        notes = [line[2:] for line in plain.splitlines() if line.startswith("- ")]
        notes[-1] = re.sub(r"^自评 [\d/]+，合计 \d+。", "", notes[-1])
        data.append(dict(title=title[5:], pair=pair, gallery=gallery, notes=notes, scores=scores))
    if len(data) < 6:
        raise ValueError("Missing reviews")
    return data


def verify(folder, rows):
    def data(filename):
        source = (folder / filename).read_text(encoding="utf-8")
        return {m[1]: json.JSONDecoder().raw_decode(source, m.end())[0]
                for m in re.finditer(r"(?m)^const (\w+) =\s*", source)}

    used = set()

    def check(name):
        path = (folder / name).resolve()
        if not path.is_relative_to(folder.resolve()) or not path.is_file() or not path.stat().st_size:
            raise ValueError(f"Unavailable local link: {name}")
        if name in used:
            return
        used.add(name)
        with path.open("rb") as file:
            head = file.read(16)
        if (name.endswith(".webp") and head[8:12] != b"WEBP" or
                name.endswith(".png") and head[:4] != b"\x89PNG" or
                name.endswith(".mp4") and head[4:8] != b"ftyp"):
            raise ValueError(f"Unexpected data: {name}")

    def photo(key):
        check(key if "." in key else "screenshots/" + key + ".webp")

    for key in ("index.html", "report.css", "report.js", "rounds.js", "gallery.js", "extended.js", "brand.png"):
        check(key)
    for row in rows:
        for _, key in row["gallery"]:
            photo(key)
    catalog = data("gallery.js")
    extra = data("extended.js")["extended"]
    for group in catalog["compare"]:
        for _, left, right, _ in group:
            photo(left)
            photo(right)
    for collection in (catalog["gallery"], extra.get("gallery", {}), extra.get("matrix", {})):
        for group in collection.values():
            for _, key in group:
                photo(key)
    for _, path, _, poster in catalog["films"] + extra.get("clips", []):
        check(path)
        photo(poster)
    for _, path in catalog["links"] + extra.get("links", []):
        check(path)
    for source in ("screenshots", "videos", "captures", "matrix"):
        for file in (folder / source).rglob("*"):
            if file.is_file() and file.relative_to(folder).as_posix() not in used:
                raise ValueError(f"Unlisted media file: {file.name}")
    for suffix in (".png", ".webp", ".mp4"):
        print(suffix, sum(name.endswith(suffix) for name in used))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true", help="只核对已有网页数据")
    parser.add_argument("--copy", type=Path, help="同时检查独立存放的本地报告")
    args = parser.parse_args()
    output = site / "rounds.js"
    rows = rounds()
    body = "const rounds = [\n" + ",\n".join(
        json.dumps(item, ensure_ascii=False, separators=(",", ":")) for item in rows
    ) + "\n]\n"
    if args.check or args.copy:
        if output.read_text(encoding="utf-8") != body:
            raise ValueError("Regenerate rounds.js")
        verify(site, rows)
        if args.copy:
            if (args.copy / "rounds.js").read_text(encoding="utf-8") != body:
                raise ValueError("Local copy does not match rounds.js")
            verify(args.copy, rows)
    else:
        output.write_text(body, encoding="utf-8")
    print(f"{len(rows)} rounds, {len(set(image for row in rows for _, image in row['gallery']))} captures")


if __name__ == "__main__":
    main()
