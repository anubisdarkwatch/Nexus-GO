"""Package a mesh_nexus_l2_pro build for manual flashing and the web flasher.

Usage: python l2-pro/package.py BUILD_DIR BOOT_APP0 OUT_DIR VERSION

Writes Mesh-Nexus-L2-Pro-vVERSION-FLASH-0x0.bin (bootloader, partition table,
otadata and app merged from 0x0, NVS left erased like the v0.4.0 image),
L2.nx (zlib of that image, the web flasher's format) and catalog-entry.json
with the SHA-256 and length that catalog.js expects.
"""
import hashlib, json, struct, sys, zlib
from pathlib import Path

build, boot_app0, out, version = Path(sys.argv[1]), Path(sys.argv[2]), Path(sys.argv[3]), sys.argv[4]
# Meshtastic names the app firmware-<env>-<version>.bin next to its .factory.bin.
apps = [build / "firmware.bin"] if (build / "firmware.bin").exists() else sorted(
    p for p in build.glob("firmware-*.bin") if not p.name.endswith((".factory.bin", ".ota.bin")))
assert len(apps) == 1, apps
app = apps[0]
parts = [(0x0, build / "bootloader.bin"), (0x8000, build / "partitions.bin"),
         (0xE000, boot_app0), (0x10000, app)]
end = max(off + p.stat().st_size for off, p in parts)
image = bytearray(b"\xff" * end)
for off, path in parts:
    data = path.read_bytes()
    image[off:off + len(data)] = data

# Same checks as the flasher's engine.js identify() and assemble().
assert image[0] == 0xE9 and image[0x10000] == 0xE9, "missing ESP image headers"
assert image[0x8000:0x8002] == b"\xaa\x50", "missing partition table"
entries = {}
for i in range(0x8000, 0x8C00, 32):
    e = image[i:i + 32]
    if e[:2] != b"\xaa\x50":
        break
    entries[e[12:28].rstrip(b"\0").decode()] = struct.unpack("<II", e[4:12])
assert entries.get("nvs", (0,))[0] == 0x9000 and entries.get("app0", (0,))[0] == 0x10000, entries
n = struct.unpack_from("<I", image, 0x10000 + 28)[0]
text = image[0x10000 + 32:0x10000 + 32 + n].decode("latin-1")
for marker in ("[NEXUS MT]", "[NEXUS MC]", "BLE pairing", "MeshCore v%u", "v" + version):
    assert marker in text, "firmware identifier missing: " + marker

out.mkdir(parents=True, exist_ok=True)
merged = out / f"Mesh-Nexus-L2-Pro-v{version}-FLASH-0x0.bin"
merged.write_bytes(image)
packed = zlib.compress(bytes(image), 9)
(out / "L2.nx").write_bytes(packed)
entry = {"sha": hashlib.sha256(packed).hexdigest(), "len": len(image), "slots": [], "version": version,
         "merged_sha256": hashlib.sha256(image).hexdigest()}
(out / "catalog-entry.json").write_text(json.dumps(entry, indent=1) + "\n")
(out / f"Mesh-Nexus-L2-Pro-v{version}-app-0x10000.bin").write_bytes(app.read_bytes())
print(json.dumps(entry, indent=1))
