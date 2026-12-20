"""Package the staged plugin and verify notices before artifact upload."""

from pathlib import Path
import subprocess
import sys
from zipfile import ZipFile


def header(path):
    # Both source headers start with a notice followed by a blank line.
    notice, separator, _ = Path(path).read_bytes().partition(b"\n\n")
    if not separator or b"Copyright" not in notice or b"Permission" not in notice:
        sys.exit(f"Check the notice format in {path}")
    return notice


plugin, platform = sys.argv[1:]
license_bytes = Path("LICENSE").read_bytes()
if not license_bytes.strip() or license_bytes != subprocess.check_output(["git", "show", "HEAD:LICENSE"]):
    sys.exit("Expected the non-empty LICENSE from the checked-out commit")

dpf = Path("dpf/LICENSE").read_bytes()
if not dpf.strip():
    sys.exit("Empty DPF license")
notices = b"\n\n".join([
    b"DPF", dpf,
    b"ResizeHandle.hpp", header(f"plugins/{plugin}/ResizeHandle.hpp"),
    b"NanoVG", header("dpf/dgl/src/nanovg/nanovg.h"),
]) + b"\n"
files = {"LICENSE": license_bytes, "THIRD-PARTY-NOTICES.txt": notices}
for name, data in files.items():
    (Path("dist") / platform / name).write_bytes(data)

archive = f"{plugin}-{platform}.zip"
if platform == "macos-universal":
    command = ["ditto", "-c", "-k", "--keepParent", platform, archive]
else:
    command = ["zip", "-r", archive, platform]
subprocess.run(command, cwd="dist", check=True)

with ZipFile(Path("dist") / archive) as package:
    for name, data in files.items():
        entry = f"{platform}/{name}"
        if package.namelist().count(entry) != 1 or package.read(entry) != data:
            sys.exit(f"Missing, duplicate or mismatched {entry} in {archive}")
