#!/usr/bin/env python3
"""Archive autonome de remise : sources, assets et documentation uniquement."""
from pathlib import Path
import zipfile

root = Path(__file__).resolve().parent.parent
output = root / "INF2705_remise_TP4.zip"
folders = ("src", "inf2705", "imgui","cgltf", "models", "textures", "tools", "docs")
files = [root / "README.md", root / ".gitignore"]
for folder in folders:
    files.extend(p for p in (root / folder).rglob("*")
                 if p.is_file() and "build" not in p.parts
                 and "__pycache__" not in p.parts and ".vs" not in p.parts)
with zipfile.ZipFile(output, "w", zipfile.ZIP_DEFLATED) as archive:
    for file in sorted(files):
        archive.write(file, file.relative_to(root))
with zipfile.ZipFile(output) as archive:
    bad = archive.testzip()
    if bad:
        raise RuntimeError(f"Archive corrompue : {bad}")
print(f"{output.name} : {len(files)} fichiers, {output.stat().st_size / 1048576:.1f} Mio")
