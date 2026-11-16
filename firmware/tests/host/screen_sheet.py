#!/usr/bin/python3
# SPDX-License-Identifier: MPL-2.0
# Copyright (C) 2026 Mark Gutierrez
# Contact sheet of screen_preview's frames (stdlib only): screen_sheet.py out.png a.png b.png ... [--cols N]
import struct, sys, zlib
def readpng(p):
    d = open(p, 'rb').read(); i = 8; idat = b''
    while i < len(d):
        n = struct.unpack('>I', d[i:i + 4])[0]; t = d[i + 4:i + 8]
        if t == b'IHDR': w, h = struct.unpack('>II', d[i + 8:i + 16])
        if t == b'IDAT': idat += d[i + 8:i + 8 + n]
        i += 12 + n
    raw = zlib.decompress(idat)
    return w, h, [raw[y * (1 + w * 3) + 1:(y + 1) * (1 + w * 3)] for y in range(h)]
def main(a):
    cols = 3
    if '--cols' in a:
        k = a.index('--cols'); cols = int(a[k + 1]); del a[k:k + 2]
    out, names = a[0], a[1:]
    ims = [readpng(n) for n in names]; w, h = ims[0][0], ims[0][1]; g = 4
    rn = (len(ims) + cols - 1) // cols; W = cols * w + (cols - 1) * g; H = rn * h + (rn - 1) * g
    cv = [bytearray(b'\x30\x30\x30' * W) for _ in range(H)]
    for k, (iw, ih, rows) in enumerate(ims):
        ox = (k % cols) * (w + g); oy = (k // cols) * (h + g)
        for y in range(ih): cv[oy + y][ox * 3:(ox + iw) * 3] = rows[y]
    raw = b''.join(b'\x00' + bytes(r) for r in cv)
    ch = lambda t, d: struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xffffffff)
    open(out, 'wb').write(b'\x89PNG\r\n\x1a\n' + ch(b'IHDR', struct.pack('>IIBBBBB', W, H, 8, 2, 0, 0, 0)) +
                          ch(b'IDAT', zlib.compress(raw, 6)) + ch(b'IEND', b''))
main(sys.argv[1:])
