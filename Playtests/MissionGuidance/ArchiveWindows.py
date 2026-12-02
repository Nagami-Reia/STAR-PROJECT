"""Make a shareable ZIP from the staged Windows Shipping build and its cooked English."""
import argparse
import csv
import hashlib
import json
import os
import shutil
import tempfile
import zipfile
from pathlib import Path


def stream_digest(source):
    digest = hashlib.sha256()
    while block := source.read(1024 * 1024):
        digest.update(block)
    return digest.hexdigest().upper()


def sha256(path):
    with path.open("rb") as source:
        return stream_digest(source)


def staged_files(root):
    files = {}
    for kind in ("NonUFSFiles", "DebugFiles"):
        manifest = root / f"Manifest_{kind}_Win64.txt"
        if kind == "DebugFiles" and not manifest.exists():
            continue
        for line in manifest.read_text(encoding="utf-8-sig").splitlines():
            relative = Path(line.split("\t", 1)[0])
            if relative.suffix.lower() == ".pdb":
                continue
            path = (root / relative).resolve()
            files[path.relative_to(root).as_posix()] = path
    for path in (root / "StarProject/Content/Paks").rglob("*"):
        if path.is_file():
            files[path.relative_to(root).as_posix()] = path
    return files


def write_zip(path, files, documents, expected):
    with zipfile.ZipFile(path, mode="w", compression=zipfile.ZIP_DEFLATED) as archive:
        for name in sorted(files.keys() | documents.keys()):
            entry = zipfile.ZipInfo(name)
            entry.compress_type = zipfile.ZIP_DEFLATED
            entry.create_system = 3
            entry.external_attr = 0o100644 << 16
            if name in documents:
                archive.writestr(entry, documents[name].encode("utf-8"))
                continue
            entry.file_size = files[name].stat().st_size
            with files[name].open("rb") as source, archive.open(entry, "w") as dest:
                shutil.copyfileobj(source, dest, length=1024 * 1024)
    with zipfile.ZipFile(path) as archive:
        corrupt = archive.testzip()
        if corrupt:
            raise ValueError(f"ZIP checksum failed for {corrupt}")
        for name, digest in expected.items():
            with archive.open(name) as source:
                if stream_digest(source) != digest:
                    raise ValueError(f"Archived bytes differ from the build identity for {name}")


def package(windows, identity_file, release_csv, output):
    root = windows.resolve(strict=True)
    identity = json.loads(identity_file.read_text(encoding="utf-8-sig"))
    if identity["configuration"] != "Windows Shipping" or identity["cookedTable"] != "Release.csv":
        raise ValueError("Use the Shipping identity for the cooked Release.csv")
    files = staged_files(root)
    if sha256(release_csv) != identity["tableSHA256"]:
        raise ValueError("Release.csv differs from the cooked English in the build identity")
    expected = {
        "StarProject.exe": identity["launcherSHA256"],
        "StarProject/Binaries/Win64/" + identity["gameBinary"]: identity["executableSHA256"],
        "StarProject/Content/Paks/StarProject-Windows.pak": identity["pakSHA256"],
    }
    with release_csv.open(encoding="utf-8-sig", newline="") as source:
        strings = {row["Key"]: row["SourceString"] for row in csv.DictReader(source)}
    documents = {}
    for heading, prefix in (("Controls", "Keys."), ("Credits", "Credits.")):
        lines = [text for key, text in strings.items() if key.startswith(prefix)]
        if not lines:
            raise ValueError(f"The cooked table contains no {heading.lower()}")
        if heading == "Credits":
            lines.extend(["", "Astronaut motion capture from Epic Games' Game Animation Sample.",
                          "https://www.fab.com/listings/880e319a-a59e-4ed2-b268-b32dac7fa016",
                          "", "Walking and running reference motion from the Carnegie Mellon University Motion Capture Database.",
                          "The database was created with funding from NSF EIA-0196217. https://mocap.cs.cmu.edu/"])
        documents[heading + ".txt"] = "\r\n".join([strings["Menu." + heading], "", *lines, ""])
    details = {key: identity[key] for key in ("configuration", "engine", "sourceRevision")}
    if identity.get("changedGameInputs"):
        details["changedGameInputs"] = identity["changedGameInputs"]
    details["filesSHA256"] = expected
    documents["BuildIdentity.json"] = json.dumps(details, indent=2) + "\n"

    output = output.resolve()
    if output.exists():
        raise FileExistsError(output)
    output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile(dir=output.parent, suffix=".partial", delete=False) as temp:
        partial = Path(temp.name)
    try:
        write_zip(partial, files, documents, expected)
        os.rename(partial, output)
    finally:
        partial.unlink(missing_ok=True)
    print(f"{sha256(output)}  {output.name}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("windows", type=Path, help="Windows directory created by PackageWindows.ps1")
    parser.add_argument("identity", type=Path, help="Shipping build identity JSON")
    parser.add_argument("release_csv", type=Path, help="Release.csv extracted from the cooked package")
    parser.add_argument("output", type=Path, help="New ZIP file")
    args = parser.parse_args()
    package(args.windows, args.identity, args.release_csv, args.output)
