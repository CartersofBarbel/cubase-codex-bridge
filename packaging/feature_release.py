"""Prepare a public Windows feature preview from a tested, committed tree."""
from pathlib import Path
import argparse
import hashlib
import json
import os
import re
import shutil
import subprocess
import zipfile

ROOT = Path(__file__).resolve().parents[1]
MOD = "cubays-timeline/mod.json"
BASE = "https://github.com/CartersofBarbel/cubase-codex-bridge"


def git(*args):
    return subprocess.check_output(["git", *args], cwd=ROOT, encoding="utf-8").strip()


def version(text):
    raw = json.loads(text)["version"]
    if not re.fullmatch(r"(0|[1-9][0-9]*)(\.(0|[1-9][0-9]*)){2}", raw):
        raise ValueError("Expected X.Y.Z in the bridge manifest")
    return raw


def feature_upgrade(old, new):
    previous, current = (tuple(map(int, v.split("."))) for v in (old, new))
    return current[:2] > previous[:2] and current[2] == 0


def changes(path, v):
    text = (ROOT / "cubays-timeline" / path).read_text("utf-8")
    section = text.split("## " + v + " - ", 1)[1].split("\n## ", 1)[0]
    body = section.split("\n", 1)[1].strip()
    if not body:
        raise ValueError(f"Missing changelog for {v}")
    return body


def notes(v):
    bundle = f"{BASE}/releases/download/v{v}/Cubase-Bridge-{v}-Windows-x64.zip"
    page = f"{BASE}/blob/v{v}"
    return f"""## 中文

**Cubase Bridge {v} 预览版** · [Windows x64 完整包]({bundle}) · [安装和使用说明]({page}/README.md)

{changes("CHANGELOG.zh-CN.md", v)}

## English

**Cubase Bridge {v} preview** · [Windows x64 bundle]({bundle}) · [Setup and usage]({page}/README.en.md)

{changes("CHANGELOG.md", v)}
"""


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def prepare(bundle, output, v):
    tag = f"v{v}"
    output.mkdir(parents=True, exist_ok=False)
    for name in (f"Cubase-Bridge-{v}-Windows-x64.zip", f"cubays_bridge-{v}.zip"):
        archive = bundle / name
        checksum = bundle / (name + ".sha256")
        if checksum.read_text("ascii").strip() != digest(archive) + "  " + name:
            raise ValueError(f"Package checksum failed for {name}")
        for src in (archive, checksum):
            shutil.copyfile(src, output / src.name)
    source = output / f"Cubase-Bridge-{v}-source.zip"
    # Git objects only. Never traverse a workspace, user profile or local backup.
    git("archive", "--format=zip", f"--prefix=Cubase-Bridge-{v}/", "-o", str(source), "HEAD")
    with zipfile.ZipFile(source) as z:
        if z.testzip() or z.comment.decode("ascii") != git("rev-parse", "HEAD"):
            raise ValueError("Invalid source archive")
        for item in z.namelist():
            p = Path(item.lower())
            if (p.suffix in {".cpr", ".npr", ".bak", ".wav", ".mid", ".midi", ".mp3", ".flac",
                             ".ogg", ".m4a", ".vsqx", ".dll", ".exe", ".zip", ".key", ".pem"} or
                p.name in {"config.toml", "write-target.txt", "auth.json"} or p.name.startswith(".env")):
                raise ValueError("Unexpected private or binary file in the public source")
    Path(str(source) + ".sha256").write_text(digest(source) + "  " + source.name + "\n", "ascii", newline="\n")
    (output / "notes.md").write_text(notes(v), encoding="utf-8", newline="\n")
    print(f"Checked {tag} preview assets for {git('rev-parse', 'HEAD')}")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--before", required=True)
    parser.add_argument("--bundle", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    if not re.fullmatch("[0-9a-f]{40}", args.before):
        raise ValueError("Expected a push base commit")
    old = version(git("show", f"{args.before}:{MOD}"))
    v = version(git("show", f"HEAD:{MOD}"))
    if git("status", "--porcelain", "--untracked-files=no"):
        raise ValueError("Tracked files changed during the build")
    prepare(args.bundle.resolve(), args.out.resolve(), v)
    new_feature = feature_upgrade(old, v)
    # A maintainer can publish locally tested binaries with a pre-existing tag.
    existing = git("tag", "--list", f"v{v}")
    publish = new_feature and not existing
    print(f"Feature upgrade: {new_feature}, tag present: {bool(existing)}, publish: {publish}")
    if "GITHUB_OUTPUT" in os.environ:
        with open(os.environ["GITHUB_OUTPUT"], "a", encoding="utf-8") as out:
            print(f"version={v}", file=out)
            print(f"publish={str(publish).lower()}", file=out)


if __name__ == "__main__":
    main()
