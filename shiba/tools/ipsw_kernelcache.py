#!/usr/bin/env python3
"""Remote-extract a kernelcache from an Apple IPSW with HTTP range requests.

No full 12 GB download: reads the ZIP64 central directory over Range requests,
finds the kernelcache member (BuildManifest path KernelCache), streams only
that member, verifies its ZIP CRC and writes the IMG4 file.

Usage:
  ipsw_kernelcache.py <ipsw-url> <out-file> [--name-substr kernelcache] [--list]
"""
import argparse
import io
import os
import struct
import sys
import time
import urllib.request
import zlib

CHUNK = 8 * 1024 * 1024


class RangeReader:
    def __init__(self, url):
        self.url = url
        self.pos = 0
        req = urllib.request.Request(url, method="HEAD")
        with urllib.request.urlopen(req, timeout=60) as r:
            self.size = int(r.headers["Content-Length"])
            self.accept_ranges = r.headers.get("Accept-Ranges", "")
            # Some CDNs expose the length of the range they serve.
            if r.headers.get("Content-Range"):
                self.size = int(r.headers["Content-Range"].split("/")[-1])

    def read(self, offset, length):
        if length <= 0:
            return b""
        req = urllib.request.Request(self.url)
        req.add_header("Range", "bytes=%d-%d" % (offset, offset + length - 1))
        last = None
        for attempt in range(6):
            try:
                with urllib.request.urlopen(req, timeout=180) as r:
                    data = r.read()
                if len(data) != length:
                    raise IOError("short range read %d != %d" % (len(data), length))
                return data
            except Exception as exc:  # retry with backoff
                last = exc
                time.sleep(1.5 * (attempt + 1))
        raise IOError("range read failed: %s" % last)


def find_eocd(tail):
    # EOCD signature 0x06054b50; comment length is the last 2 bytes of the record.
    idx = tail.rfind(b"PK\x05\x06")
    while idx >= 0:
        if idx + 22 <= len(tail):
            comment_len = struct.unpack_from("<H", tail, idx + 20)[0]
            if idx + 22 + comment_len == len(tail):
                return idx
        idx = tail.rfind(b"PK\x05\x06", 0, idx)
    return -1


def read_central_directory(rr):
    tail_len = min(rr.size, 66 * 1024)
    tail = rr.read(rr.size - tail_len, tail_len)
    eocd = find_eocd(tail)
    if eocd < 0:
        raise SystemExit("EOCD not found")
    (disk, cd_disk, n_disk, n_total, cd_size, cd_offset, _clen) = struct.unpack_from(
        "<HHHHIIH", tail, eocd + 4
    )
    zip64 = False
    if cd_offset == 0xFFFFFFFF or cd_size == 0xFFFFFFFF or n_total == 0xFFFF:
        loc_off = eocd - 20
        if loc_off >= 0 and tail[loc_off : loc_off + 4] == b"PK\x06\x07":
            z64_off = struct.unpack_from("<Q", tail, loc_off + 8)[0]
            rec = rr.read(z64_off, 56)
            if rec[:4] != b"PK\x06\x06":
                raise SystemExit("bad ZIP64 EOCD")
            n_total = struct.unpack_from("<Q", rec, 32)[0]
            cd_size = struct.unpack_from("<Q", rec, 40)[0]
            cd_offset = struct.unpack_from("<Q", rec, 48)[0]
            zip64 = True
    cd = b""
    for off in range(0, cd_size, 64 * 1024 * 1024):
        cd += rr.read(cd_offset + off, min(64 * 1024 * 1024, cd_size - off))
    entries = []
    p = 0
    while p + 46 <= len(cd):
        if cd[p : p + 4] != b"PK\x01\x02":
            raise SystemExit("central directory corrupted at %d" % p)
        (
            ver_made,
            ver_need,
            flags,
            method,
            mtime,
            mdate,
            crc,
            csize,
            usize,
            fnlen,
            extralen,
            commentlen,
            diskstart,
            iattr,
            eattr,
            lho,
        ) = struct.unpack_from("<HHHHHHIIIHHHHHII", cd, p + 4)
        name = cd[p + 46 : p + 46 + fnlen].decode("utf-8", "replace")
        extra = cd[p + 46 + fnlen : p + 46 + fnlen + extralen]
        if csize == 0xFFFFFFFF or usize == 0xFFFFFFFF or lho == 0xFFFFFFFF:
            q = 0
            while q + 4 <= len(extra):
                eid, esz = struct.unpack_from("<HH", extra, q)
                body = extra[q + 4 : q + 4 + esz]
                if eid == 0x0001:
                    r = 0
                    if usize == 0xFFFFFFFF:
                        usize = struct.unpack_from("<Q", body, r)[0]
                        r += 8
                    if csize == 0xFFFFFFFF:
                        csize = struct.unpack_from("<Q", body, r)[0]
                        r += 8
                    if lho == 0xFFFFFFFF:
                        lho = struct.unpack_from("<Q", body, r)[0]
                        r += 8
                q += 4 + esz
        entries.append(
            dict(name=name, method=method, crc=crc, csize=csize, usize=usize, lho=lho)
        )
        p += 46 + fnlen + extralen + commentlen
    return entries


def data_offset(rr, e):
    hdr = rr.read(e["lho"], 30)
    if hdr[:4] != b"PK\x03\x04":
        raise SystemExit("bad local header for %s" % e["name"])
    fnlen, extralen = struct.unpack_from("<HH", hdr, 26)
    return e["lho"] + 30 + fnlen + extralen


def extract(rr, e, out_path):
    off = data_offset(rr, e)
    total = e["csize"]
    decomp = zlib.decompressobj(-15) if e["method"] == 8 else None
    crc = 0
    written = 0
    tmp = out_path + ".part"
    with open(tmp, "wb") as f:
        done = 0
        t0 = time.time()
        while done < total:
            n = min(CHUNK, total - done)
            chunk = rr.read(off + done, n)
            done += n
            if e["method"] == 8:
                data = decomp.decompress(chunk)
            elif e["method"] == 0:
                data = chunk
            else:
                raise SystemExit("unsupported zip method %d" % e["method"])
            crc = zlib.crc32(data, crc)
            f.write(data)
            written += len(data)
            if done % (64 * 1024 * 1024) < CHUNK:
                rate = done / max(1e-6, time.time() - t0) / (1024 * 1024)
                print(
                    "  %.1f/%.1f MiB (%.1f MiB/s)"
                    % (done / 1048576, total / 1048576, rate),
                    flush=True,
                )
        if decomp is not None:
            tail_data = decomp.flush()
            f.write(tail_data)
            written += len(tail_data)
            if not decomp.eof:
                raise SystemExit("deflate stream ended early")
    crc &= 0xFFFFFFFF
    if crc != e["crc"]:
        os.unlink(tmp)
        raise SystemExit(
            "CRC mismatch: got %08x expected %08x" % (crc, e["crc"])
        )
    if written != e["usize"]:
        os.unlink(tmp)
        raise SystemExit("size mismatch: got %d expected %d" % (written, e["usize"]))
    os.replace(tmp, out_path)
    return written


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("url")
    ap.add_argument("out", nargs="?")
    ap.add_argument("--name-substr", default="kernelcache")
    ap.add_argument("--list", action="store_true")
    args = ap.parse_args()

    rr = RangeReader(args.url)
    print("IPSW size: %.2f GiB" % (rr.size / 1073741824), flush=True)
    entries = read_central_directory(rr)
    matches = [e for e in entries if args.name_substr.lower() in e["name"].lower()]
    if args.list or not args.out:
        for e in sorted(matches, key=lambda e: e["name"]):
            print(
                "%-60s method=%d csize=%.1f MiB usize=%.1f MiB"
                % (e["name"], e["method"], e["csize"] / 1048576, e["usize"] / 1048576)
            )
        if not args.out:
            return
    if not matches:
        raise SystemExit("no ZIP entry matching %r" % args.name_substr)
    # Prefer the exact release kernelcache name (no .development / .research).
    matches.sort(key=lambda e: (len(e["name"]), e["name"]))
    target = matches[0]
    print(
        "extracting %s (%.1f MiB compressed)"
        % (target["name"], target["csize"] / 1048576),
        flush=True,
    )
    n = extract(rr, target, args.out)
    print("wrote %s (%d bytes), CRC32 %08x OK" % (args.out, n, target["crc"]))
    with open(args.out, "rb") as f:
        head = f.read(64)
    print("head:", head[:48])


if __name__ == "__main__":
    sys.exit(main())
