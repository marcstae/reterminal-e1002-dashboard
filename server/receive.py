"""Accept a locally verified manifest and ciphertext on SSH stdin. No firmware keys on the server."""
import fcntl
import json
import os
import re
import sys
from pathlib import Path
from tempfile import NamedTemporaryFile


def activate(path, data):
    with NamedTemporaryFile(dir=path.parent, delete=False) as tmp:
        tmp.write(data)
        tmp.flush()
        os.fsync(tmp.fileno())
    os.replace(tmp.name, path)


folder = Path(sys.argv[1])
count = int(sys.argv[2])
if not 65 <= count <= 4096:
    sys.exit("Ungültige Manifestgrösse")
raw = sys.stdin.buffer.read(count)
m = json.loads(raw[64:])
version, size = m["version"], m["size"]
if (m["project"] != "eink-dashboard" or m["board"] != "reterminal-e1002" or
        m.get("layout") != "s3-32-2x480000-v1" or type(version) is not int or not 0 < version < 2**32 or
        m["file"] != f"fw-{version}.enc" or type(size) is not int or not 0 < size <= 0x480000):
    sys.exit("Ungültiges Paket")
image = sys.stdin.buffer.read(size + 17)
if len(raw) != count or len(image) != size + 16:
    sys.exit("Übertragung unvollständig")

folder.mkdir(mode=0o700, parents=True, exist_ok=True)
manifest = folder / "manifest.bin"
firmware = folder / m["file"]
with (folder / ".lock").open("a") as lock:
    fcntl.flock(lock, fcntl.LOCK_EX)
    if manifest.exists():
        old = manifest.read_bytes()
        if old != raw and json.loads(old[64:])["version"] >= version:
            sys.exit("Gleiche oder neuere Version auf dem Server")
    if firmware.exists():
        if firmware.read_bytes() != image:
            sys.exit("Versionsnummer bereits vergeben")
    else:
        activate(firmware, image)
    activate(manifest, raw)
    previous = [p for p in folder.glob("fw-*.enc") if re.fullmatch(r"fw-[0-9]{1,10}\.enc", p.name)
                and int(p.stem[3:]) < version]
    for obsolete in sorted(previous, key=lambda p: int(p.stem[3:]), reverse=True)[2:]:
        obsolete.unlink()
