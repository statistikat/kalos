"""Bundle pinned software snapshots with the current paper and benchmark files."""
import hashlib
import io
import json
from pathlib import Path
import subprocess
import sys
import tarfile

root = Path(__file__).resolve().parents[3]
sources = {
    "kalos": "f13aa301276d7cf99d398fa0ac3d3ac73183ff00",
    "rkalos": "1bfec525eb9253bfcd89d39582bd927cecd76754",
    "pykalos": "92af8be15b9b6878181a7fa000425ec352115d86",
    "persephone3": "2af570296f0217cc3f53521a964f51b435df629d",
}
overlays = ("README.md", "paper/jss", "validation/benchmarks/2027-01-01")


def git(repo, *args):
    return subprocess.check_output(["git", "-C", root / repo, *args])


def verify_revisions():
    for repo in ("rkalos", "pykalos"):
        lock = git(repo, "show", sources[repo] + ":core.lock.json")
        pin = json.loads(lock)["commit"]
        if git("kalos", "rev-parse", pin + "^{tree}") != git(
                "kalos", "rev-parse", sources["kalos"] + "^{tree}"):
            raise ValueError(f"{repo}: Kalos source differs from pinned tree {pin}")
    desc = git("persephone3", "show", sources["persephone3"] + ":DESCRIPTION")
    rpin = desc.decode().split("statistikat/rkalos@", 1)[1].split()[0]
    if git("rkalos", "rev-parse", rpin + "^{tree}") != git(
            "rkalos", "rev-parse", sources["rkalos"] + "^{tree}"):
        raise ValueError(f"persephone3: rkalos source differs from pinned tree {rpin}")


def collect():
    # Keep unrelated local edits and untracked build artifacts out of the archive.
    extra = git("kalos", "ls-files", "-o", "--exclude-standard", "--", *overlays)
    if extra:
        raise ValueError(f"Review untracked publication files: {extra.decode()}")
    tracked = git("kalos", "ls-files", "-z", "--", *overlays)
    for name in sorted(tracked.decode().split("\0")):
        if not name:
            continue
        path = root / "kalos" / name
        if path.is_symlink() or not path.is_file():
            raise ValueError(path)
        yield "kalos/" + name, path.read_bytes(), path.stat().st_mode & 0o111

    for repo, revision in sources.items():
        cmd = ["git", "-C", root / repo, "archive", "--format=tar", revision]
        with subprocess.Popen(cmd, stdout=subprocess.PIPE) as archive:
            with tarfile.open(fileobj=archive.stdout, mode="r|") as tree:
                for entry in tree:
                    if entry.isdir():
                        continue
                    if repo == "kalos" and any(entry.name == x or entry.name.startswith(x + "/")
                                               for x in overlays):
                        continue
                    if not entry.isfile():
                        raise ValueError(f"Unsupported member {repo}/{entry.name}")
                    data = tree.extractfile(entry).read()
                    yield f"{repo}/{entry.name}", data, entry.mode & 0o111
            if archive.wait():
                raise RuntimeError(f"Could not read {repo} revision {revision}")


def build(dest):
    verify_revisions()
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
        for name, data, executable in collect():
            hashes.append(f"{hashlib.sha256(data).hexdigest()}  {name}\n")
            add(name, data, executable)
        add("SHA256SUMS", "".join(sorted(hashes)).encode())
    checksum = hashlib.sha256(dest.read_bytes()).hexdigest()
    dest.with_suffix(".xz.sha256").write_text(f"{checksum}  {dest.name}\n")
    print(dest, len(hashes), dest.stat().st_size, checksum)


if __name__ == "__main__":
    build(Path(sys.argv[1]))
