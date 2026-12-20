"""resources.py 1.2.0 | Prepare pinned TOML header and original CPython icons.
Run at build time with Windows CPython. Preserve every native icon image,
including its alpha channel, instead of resampling a small shell thumbnail.
"""
import ctypes as c
import hashlib
from pathlib import Path
import struct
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

kernel = c.WinDLL("kernel32", use_last_error=True)
kernel.FindResourceW.restype = kernel.LoadResource.restype = kernel.LockResource.restype = c.c_void_p


def resource(name, kind):
    item = c.c_void_p(kernel.FindResourceW(None, name, kind))
    if not item:
        raise c.WinError(c.get_last_error())
    raw = c.c_void_p(kernel.LoadResource(None, item))
    return c.string_at(kernel.LockResource(raw), kernel.SizeofResource(None, item))


groups = []
callback_type = c.WINFUNCTYPE(c.c_int, c.c_void_p, c.c_void_p, c.c_void_p, c.c_ssize_t)


@callback_type
def collect(module, kind, name, param):
    groups.append(resource(c.c_void_p(name), 14))
    return 1


kernel.EnumResourceNamesW(None, 14, collect, 0)
group = groups[0]
count = struct.unpack_from("<H", group, 4)[0]
entries = bytearray(group[:6])
images = bytearray()
sizes = set()
for i in range(count):
    offset = 6 + 14*i
    image = resource(struct.unpack_from("<H", group, offset+12)[0], 3)
    entries.extend(group[offset:offset+12])
    entries.extend(struct.pack("<I", 6 + count*16 + len(images)))
    images.extend(image)
    sizes.add(group[offset] or 256)
print("Python icon resolutions", sorted(sizes))
assert {16, 32, 48} <= sizes
(build / "python.ico").write_bytes(entries+images)
