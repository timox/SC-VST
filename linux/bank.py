"""Compile the trusted example sources at build time. Never evaluate project data."""
from pathlib import Path
import tempfile, os, struct, subprocess, sys, shutil

here = Path(__file__).resolve().parent
dest = Path(sys.argv[1]).resolve()
dest.mkdir(parents=True, exist_ok=True)
with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp)
    subprocess.run([sys.executable, here.parent/'install-examples.py', root],
                   env={**os.environ,'LOCALAPPDATA':tmp}, check=True)
    subprocess.run([sys.argv[2], root], check=True)
    files = sorted(root.glob('fx-*.scfx'))
    for i, file in enumerate(files):
        data = file.read_bytes()
        offset = 13 + struct.unpack_from('<I',data,9)[0]
        size = struct.unpack_from('<I',data,offset)[0]
        (root/f'{i}.scd').write_bytes(data[offset+4:offset+4+size])
    subprocess.run(['sclang','-D','-u','0',here/'bank.scd',root,str(len(files))],
                   timeout=90,check=True)
    for i, file in enumerate(files):
        shutil.copyfile(root/f'fx{i}.scsyndef', dest/f'{i}.scsyndef')
        shutil.copyfile(file, dest/f'{i}.scfx')
    print(f'{len(files)} compiled presets')
