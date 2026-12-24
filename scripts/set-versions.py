"""Set the SC-VST version (and the reminder in the release form) and the TimoxVasio release offered by the TimoxVasio SC FX installer.

Usage:
  python scripts/set-versions.py [--version X.Y.Z] [--timoxvasio VERSION --timoxvasio-sha256 HASH]

The minimum TimoxVasio version accepted by the installer (TvMinimum) and the plug-in
(session/EngineCheck.h) is a compatibility floor and is not changed here.
"""
import argparse
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
parser.add_argument("--version", help="SC-VST version, X.Y.Z")
parser.add_argument("--timoxvasio", help="TimoxVasio version offered by the installer, X.Y.Z or X.Y.Z-alpha.N")
parser.add_argument("--timoxvasio-sha256", help="SHA-256 of TimoxVasio-<version>-Setup.exe")
args = parser.parse_args()

if args.version and not re.fullmatch(r"\d+\.\d+\.\d+", args.version):
    sys.exit("--version must be X.Y.Z")
if bool(args.timoxvasio) != bool(args.timoxvasio_sha256):
    sys.exit("--timoxvasio and --timoxvasio-sha256 go together")
if args.timoxvasio and not re.fullmatch(r"\d+\.\d+\.\d+(-alpha\.\d+)?", args.timoxvasio):
    sys.exit("--timoxvasio must be X.Y.Z or X.Y.Z-alpha.N")
if args.timoxvasio_sha256 and not re.fullmatch(r"[0-9a-fA-F]{64}", args.timoxvasio_sha256):
    sys.exit("--timoxvasio-sha256 must be 64 hexadecimal characters")


def edit(name, edits):
    path = ROOT / name
    with path.open(encoding="utf-8", newline="") as source:  # keep the file's line endings
        text = source.read()
    for pattern, replacement in edits:
        text, count = re.subn(pattern, replacement, text, count=1, flags=re.MULTILINE)
        if count != 1:
            sys.exit(f"{name}: pattern not found: {pattern}")
    path.write_bytes(text.encode("utf-8"))


if args.version:
    v = args.version
    edit("CMakeLists.txt", [(r"^(project\(TimoxScFx VERSION )[\d.]+", rf"\g<1>{v}")])
    edit("installer/direct.iss", [(r'^(#define Version ")[^"]*(")', rf"\g<1>{v}\g<2>")])
    edit("installer/timoxvasio-sc-fx.iss", [(r'^(  #define Version ")[^"]*(")', rf"\g<1>{v}\g<2>")])
    # Reminder shown in the "Installeurs Windows (manuel)" form.
    edit(".github/workflows/release.yml", [(r"(Dernière version construite : )\d+\.\d+\.\d+", rf"\g<1>{v}")])
    print(f"SC-VST {v}")
if args.timoxvasio:
    tv, sha = args.timoxvasio, args.timoxvasio_sha256.lower()
    edit("installer/timoxvasio-sc-fx.iss", [
        (r"^(  TvVersion = ')[^']*(';)", rf"\g<1>{tv}\g<2>"),
        (r"^(  TvInstaller = ')[^']*(';)", rf"\g<1>TimoxVasio-{tv}-Setup.exe\g<2>"),
        (r"^(  TvURL = ')[^']*(';)", rf"\g<1>https://github.com/timox/TimoxVasio/releases/download/v{tv}/\g<2>"),
        (r"^(  TvSHA256 = ')[^']*(';)", rf"\g<1>{sha}\g<2>"),
    ])
    print(f"TimoxVasio {tv} ({sha})")
