#!/usr/bin/env python3
"""Convertit une image PBM texte (P1) en PNG agrandi, aux couleurs d'un écran LCD. Bibliothèque standard uniquement.
usage: python3 tools/pbm2png.py image.pbm [facteur]      -> image.png
"""
import struct, sys, zlib

def main():
    path = sys.argv[1]
    scale = int(sys.argv[2]) if len(sys.argv) > 2 else 6
    tokens = open(path).read().split()
    assert tokens[0] == 'P1'
    width, height = int(tokens[1]), int(tokens[2])
    bits = ''.join(tokens[3:])
    on, off, grid = (30, 40, 30), (170, 190, 150), (160, 180, 142)
    rows = []
    for y in range(height):
        line = bytearray()
        for x in range(width):
            lit = bits[y * width + x] == '1'
            for sx in range(scale):
                line += bytes(on if lit else (grid if sx == scale - 1 else off))
        full = bytes([0]) + bytes(line)
        last = bytes([0]) + b''.join(bytes(on if bits[y * width + x] == '1' else grid) * scale for x in range(width))
        rows += [full] * (scale - 1) + [last]
    def chunk(kind, data):
        body = kind + data
        return struct.pack('>I', len(data)) + body + struct.pack('>I', zlib.crc32(body))
    png = (b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', width * scale, height * scale, 8, 2, 0, 0, 0))
           + chunk(b'IDAT', zlib.compress(b''.join(rows))) + chunk(b'IEND', b''))
    out = path.rsplit('.', 1)[0] + '.png'
    open(out, 'wb').write(png)
    print(out)

main()
