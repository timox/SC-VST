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
    # Optional initial slider positions in physical units, in argument order.
    lines = code.splitlines()
    for line in lines:
        if line.startswith("// @values "):
            bounds = [list(map(float, s.split()[3:])) for s in lines if s.startswith("// @range ")]
            values = list(map(float, line.split()[2:]))
            if len(bounds) != len(values) or not 1 <= len(values) <= 16:
                raise ValueError(f"{name}: expected one value per range")
            normalized = [(v - lo) / (hi - lo) for v, (lo, hi) in zip(values, bounds)]
            if not all(0 <= v <= 1 for v in normalized):
                raise ValueError(f"{name}: value outside range")
            data.extend(b"MAC2" + struct.pack("<I16f", 16, *(normalized + [0.] * (16 - len(values)))))
            break
    try:
        with (args.directory / ("fx-" + name + ".scfx")).open("xb") as preset:
            preset.write(data)
        added += 1
    except FileExistsError:
        pass
print(f"{added} presets added to {args.directory}")
