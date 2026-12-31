"""Build the submission from four adjacent working trees, including local revisions."""
import hashlib
import io
from pathlib import Path
import subprocess
import sys
import tarfile

root = Path(__file__).resolve().parents[3]
sources = {
    "kalos": "382f39ba837a7edc74ecf94d36d1f0cbed94b346",
    "rkalos": "61cdb7670222c460e2037c6aa02bcea9849e5687",
    "pykalos": "3e35eec4279f40a8b5debcbaaa5780c663126a20",
    "persephone3": "7b1a5ba61ea199b7252574a5853ebf8677c44b34",
}


def collect():
    files = {}
    for repo, revision in sources.items():
        def git(*args):
            return subprocess.check_output(["git", "-C", root / repo, *args])
        if git("rev-parse", "HEAD").decode().strip() != revision:
            raise ValueError(f"{repo}: expected base {revision}")
        for name in git("ls-files", "-co", "--exclude-standard", "-z").decode().split("\0"):
            if not name:
                continue
            path = root / repo / name
            if path.is_symlink():
                raise ValueError(path)
            if path.is_file():
                files[path.relative_to(root).as_posix()] = path
    return files


def build(dest):
    files = collect()
    hashes = []
    with tarfile.open(dest, "w:xz", preset=7) as tar:
        def add(name, data, executable=False):
            entry = tarfile.TarInfo(name)
            entry.mode = 0o755 if executable else 0o644
            entry.size = len(data)
            tar.addfile(entry, io.BytesIO(data))
        guide = (root / "kalos/paper/jss/README.md").read_bytes()
        add("README.md", guide)
        hashes.append(f"{hashlib.sha256(guide).hexdigest()}  README.md\n")
        for name, path in sorted(files.items(), key=lambda p: (p[1].suffix, p[0])):
            data = path.read_bytes()
            hashes.append(f"{hashlib.sha256(data).hexdigest()}  {name}\n")
            add(name, data, path.stat().st_mode & 0o111)
        add("SHA256SUMS", "".join(sorted(hashes)).encode())
    checksum = hashlib.sha256(dest.read_bytes()).hexdigest()
    dest.with_suffix(".xz.sha256").write_text(f"{checksum}  {dest.name}\n")
    print(dest, len(hashes), dest.stat().st_size, checksum)


if __name__ == "__main__":
    build(Path(sys.argv[1]))
