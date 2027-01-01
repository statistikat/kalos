"""Build the submission from four adjacent working trees, including local revisions."""
import hashlib
import io
from pathlib import Path
import subprocess
import sys
import tarfile

root = Path(__file__).resolve().parents[3]
sources = {
    "kalos": "06891353db4245204d9e128770545f37807aa89e",
    "rkalos": "2b370dd56caf470b309f12dab903ddf03adef62c",
    "pykalos": "3e35eec4279f40a8b5debcbaaa5780c663126a20",
    "persephone3": "7b1a5ba61ea199b7252574a5853ebf8677c44b34",
}


# Include only the reviewed additions when packaging before the first
# commit. After a merge these names are ordinary tracked paths.
additions = {
    "kalos": {"paper/jss/" + name for name in (
        "examples/cpp/extraction.cpp", "examples/extraction.R", "examples/vintages.R",
        "examples/reference/Sensitivity.java", "examples/reference/gas-java.csv",
        "examples/reference/mortality-java.csv", "examples/reference/precedence-and-signs.txt",
        "outputs/boundary.tex", "outputs/extraction.csv", "outputs/extraction.txt",
        "outputs/mortality-changes.csv", "outputs/mortality-models.csv",
        "outputs/restrictions.tex", "outputs/routine.tex", "outputs/update.tex",
        "outputs/updates.csv", "outputs/vintages.txt",
    )},
    "rkalos": {"src/rcpp_external_regarima.hpp"},
    "persephone3": {"man/getQualityGrades.Rd"},
    "pykalos": set(),
}


def collect():
    files = {}
    for repo, revision in sources.items():
        def git(*args):
            return subprocess.check_output(["git", "-C", root / repo, *args])
        git("merge-base", "--is-ancestor", revision, "HEAD")
        extra = set(git("ls-files", "-o", "--exclude-standard", "-z").decode().split("\0"))
        unexpected = extra - additions[repo] - {""}
        if unexpected:
            raise ValueError(f"{repo}: review untracked files {sorted(unexpected)}")
        tracked = set(git("ls-files", "-z").decode().split("\0")) - {""}
        for name in sorted(tracked | additions[repo]):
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
