"""Build the submission from four adjacent working trees, including local revisions."""
import hashlib
import io
from pathlib import Path
import subprocess
import sys
import tarfile

root = Path(__file__).resolve().parents[3]
sources = {
    "kalos": "e831ac3b20a506571ec739df50d0d64661f133c7",
    "rkalos": "fb398e94ad51277610622667297c052dd36d51c7",
    "pykalos": "67d2da28b084a2ed803da78a11365c1c28f7d616",
    "persephone3": "b1faa2c3210a2a29b998e2b69ec6d143e261eeba",
}


def collect():
    files = {}
    for repo, revision in sources.items():
        def git(*args):
            return subprocess.check_output(["git", "-C", root / repo, *args])
        git("merge-base", "--is-ancestor", revision, "HEAD")
        extra = set(git("ls-files", "-o", "--exclude-standard", "-z").decode().split("\0"))
        unexpected = extra - {""}
        if unexpected:
            raise ValueError(f"{repo}: review untracked files {sorted(unexpected)}")
        tracked = set(git("ls-files", "-z").decode().split("\0")) - {""}
        for name in sorted(tracked):
            path = root / repo / name
            if path.is_symlink() or not path.is_file():
                raise ValueError(path)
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
