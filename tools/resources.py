"""resources.py 1.2.1 | Prepare the pinned TOML header at build time.
The application icon is checked in under assets/ and requires no build-time extraction.
"""
import hashlib
from pathlib import Path
import urllib.request

build = Path("build")
header = build / "toml.hpp"
digest = "6b5172ad4dd6519aec67b919181fa7a38a2234131e5b2afa232dfe444819783e"
if not header.exists():
    with urllib.request.urlopen(
        "https://raw.githubusercontent.com/marzer/tomlplusplus/"
        "30172438cee64926dc41fdd9c11fb3ba5b2ba9de/toml.hpp", timeout=45
    ) as response:
        payload = response.read(600000)
    if hashlib.sha256(payload).hexdigest() != digest:
        raise ValueError("Unexpected toml++ download")
    header.write_bytes(payload)
if hashlib.sha256(header.read_bytes()).hexdigest() != digest:
    raise ValueError("Check build/toml.hpp")
source = header.read_text(encoding="utf-8")
license_text = source[source.index("// MIT License"):source.index("//-----", source.index("// MIT License"))]
(build / "toml-license.txt").write_text(license_text, encoding="utf-8")
