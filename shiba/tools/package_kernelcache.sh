#!/usr/bin/env bash
# Rebuild shiba/resources/kernelcache.<machine>-<build> from Apple's IPSW
# without downloading the whole ~12 GB restore image.
#
#   tools/package_kernelcache.sh [machine] [build] [--from <ipsw-url>]
#
# Defaults: iPhone19,2 / 24A446 (iPhone 18 Pro, iOS 27.0.1).
set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
RES="$(cd "$HERE/../resources" && pwd)"
MACHINE="${1:-iPhone19,2}"
BUILD="${2:-24A446}"
URL=""

shift $(( $# >= 2 ? 2 : $# )) || true
while [ $# -gt 0 ]; do
  case "$1" in
    --from) URL="$2"; shift 2 ;;
    *) echo "unknown argument: $1" >&2; exit 2 ;;
  esac
done

if [ -z "$URL" ]; then
  echo "==> querying ipsw.me for $MACHINE $BUILD"
  URL="$(curl -fsSL "https://api.ipsw.me/v4/device/$MACHINE?type=ipsw" \
    | python3 -c "import json,sys
d=json.load(sys.stdin)
for f in d.get('firmwares', []):
    if f.get('buildid') == '$BUILD':
        print(f.get('url', '')); break")"
  if [ -z "$URL" ]; then
    echo "no IPSW for $MACHINE $BUILD on ipsw.me" >&2
    exit 1
  fi
fi

OUT="$RES/kernelcache.$MACHINE-$BUILD"
TMP="$OUT.part"

echo "==> extracting kernelcache member via HTTP range requests"
python3 "$HERE/ipsw_kernelcache.py" "$URL" "$TMP"

echo "==> verifying IM4P payload"
python3 - "$TMP" "$OUT" "$MACHINE" "$BUILD" "$URL" <<'PY'
import hashlib, json, os, struct, sys

tmp, out, machine, build, url = sys.argv[1:6]
raw = open(tmp, "rb").read()
assert raw[:4] == b"0\x84" or raw[:4] == b"\x30\x84" or b"IM4P" in raw[:16], "not an IMG4/IM4P payload"
i = raw.find(b"IM4P")
assert 0 <= i < 4096, "IM4P header missing"
j = raw.find(b"bvx2")
assert 0 < j < 4096, "LZFSE bvx2 stream missing"
size = len(raw)
digest = hashlib.sha256(raw).hexdigest()
decomp_size = None
uuid = None
vmaddr = None
try:
    import lzfse
    dec = lzfse.decompress(raw[j:])
    decomp_size = len(dec)
    assert dec[:4] == b"\xcf\xfa\xed\xfe", "decompressed payload is not a Mach-O"
    ncmds = struct.unpack_from("<I", dec, 16)[0]
    p = 32
    for _ in range(ncmds):
        cmd, cmdsize = struct.unpack_from("<II", dec, p)
        if cmd == 0x80000035:  # LC_FILESET_ENTRY
            v, fo = struct.unpack_from("<QQ", dec, p + 8)
            eidoff = struct.unpack_from("<I", dec, p + 24)[0]
            eid = dec[p + eidoff:p + cmdsize].split(b"\0")[0]
            if eid == b"com.apple.kernel":
                vmaddr = v
                q = fo + 32
                en = struct.unpack_from("<I", dec, fo + 16)[0]
                for _ in range(en):
                    ec, ecsz = struct.unpack_from("<II", dec, q)
                    if ec == 0x1B:  # LC_UUID
                        u = dec[q + 8:q + 24].hex()
                        uuid = f"{u[0:8]}-{u[8:12]}-{u[12:16]}-{u[16:20]}-{u[20:32]}"
                    q += ecsz
        p += cmdsize
except ImportError:
    print("warning: lzfse module missing, skipping deep verification")

os.replace(tmp, out)
manifest = {
    "name": os.path.basename(out),
    "machine": machine,
    "build": build,
    "source_ipsw_url": url,
    "size": size,
    "sha256": digest,
    "img4": "IM4P krnl",
    "lzfse_stream": "bvx2",
}
if decomp_size: manifest["decompressed_size"] = decomp_size
if uuid: manifest["com.apple.kernel.uuid"] = uuid
if vmaddr: manifest["com.apple.kernel.vmaddr"] = hex(vmaddr)
mpath = out + ".manifest.json"
old = {}
if os.path.exists(mpath):
    try: old = json.load(open(mpath))
    except Exception: old = {}
old.update(manifest)
json.dump(old, open(mpath, "w"), indent=2, ensure_ascii=False)
print("==> %s" % out)
print("    size   %d" % size)
print("    sha256 %s" % digest)
if decomp_size: print("    decomp %d" % decomp_size)
if uuid: print("    uuid   %s" % uuid)
if vmaddr: print("    vmaddr %s" % hex(vmaddr))
PY

echo "==> done. Add the file to the Xcode Resources phase if it is a new build."
