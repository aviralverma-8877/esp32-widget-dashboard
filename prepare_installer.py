"""Refresh the GitHub Pages image after running merge.sh."""
from pathlib import Path
import hashlib
import subprocess

root = Path(__file__).resolve().parent
image = (root / "dashboard.bin").read_bytes()
if image[0x1000] != 0xe9 or image[0x10000] != 0xe9 or set(image[0x9000:0xe000]) != {255}:
    raise ValueError("Expected merged ESP32 image with blank NVS settings")
digest = hashlib.sha256(image).hexdigest()
version = subprocess.check_output(["git", "log", "-1", "--format=%h", "--", "dashboard.bin"], cwd=root, text=True).strip()
if subprocess.run(["git","diff","--quiet","HEAD","--","dashboard.bin"],cwd=root).returncode:
    version = digest[:8]
(root / "docs/dashboard.bin").write_bytes(image)
(root / "docs/release.js").write_text(f'export const sha256 = "{digest}";\nexport const version = "{version}";\n')
