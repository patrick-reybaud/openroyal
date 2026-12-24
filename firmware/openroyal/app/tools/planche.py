#!/usr/bin/env python3
"""Réunit des écrans PBM du simulateur dans une planche PNG, pour relecture.

usage: planche.py sortie.png [colonnes] image.pbm...
"""
import struct
import sys
import zlib

PAD = 6


def load(path):
    lines = open(path).read().split('\n')
    width, height = map(int, lines[1].split())
    return [[int(c) for c in row[:width]] for row in lines[2:2 + height]]


def main():
    out, args = sys.argv[1], sys.argv[2:]
    cols = int(args.pop(0)) if args and args[0].isdigit() else 3
    images = [load(path) for path in args]
    W, H = len(images[0][0]), len(images[0])  # 132 x 64 (écran d'origine) ou 400 x 240 (écran Sharp)
    SCALE = 3 if W < 200 else 1
    rows = (len(images) + cols - 1) // cols
    width, height = cols * (W + PAD) + PAD, rows * (H + PAD) + PAD
    pixels = [[200] * width for _ in range(height)]
    for index, image in enumerate(images):
        ox, oy = PAD + (index % cols) * (W + PAD), PAD + (index // cols) * (H + PAD)
        for y in range(H):
            for x in range(W):
                pixels[oy + y][ox + x] = 20 if image[y][x] else 235
    raw = b''
    for row in pixels:
        line = bytes(value for value in row for _ in range(SCALE))
        raw += (b'\0' + line) * SCALE

    def chunk(tag, data):
        return struct.pack('>I', len(data)) + tag + data + struct.pack('>I', zlib.crc32(tag + data))

    with open(out, 'wb') as f:
        f.write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', width * SCALE, height * SCALE, 8, 0, 0, 0, 0))
                + chunk(b'IDAT', zlib.compress(raw)) + chunk(b'IEND', b''))


if __name__ == '__main__':
    main()
