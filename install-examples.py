"""Install the example bank in the shared SC FX preset library, preserving user edits."""
import argparse
import os
from pathlib import Path
import struct

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("directory", nargs="?", type=Path,
                    default=Path(os.environ["LOCALAPPDATA"]) / "TimoxVasio/SC FX/Presets")
args = parser.parse_args()
args.directory.mkdir(parents=True, exist_ok=True)
added = 0
def example_bank():
    root = Path(__file__).parent
    for row in (root / "examples.tsv").read_text(encoding="utf-8").splitlines():
        name, expression, notes = row.split("\t")
        wet = 0.35 if name.startswith(("Echo -", "Espace -")) else 1.0
        yield name, "{ |input| " + expression + " }", notes, wet
    for path in sorted((root / "examples/direct").glob("*.scd")):
        code = path.read_text(encoding="utf-8")
        yield path.stem, code, code.splitlines()[0].removeprefix("// "), 1.0


for name, code, notes, wet in example_bank():
    data = bytearray(b"SCF1" + struct.pack("<Bf", 0, wet))
    for field in (name, code, notes):
        encoded = field.encode("utf-8")
        data.extend(struct.pack("<I", len(encoded)) + encoded)
    try:
        with (args.directory / ("fx-" + name + ".scfx")).open("xb") as preset:
            preset.write(data)
        added += 1
    except FileExistsError:
        pass
print(f"{added} presets added to {args.directory}")
