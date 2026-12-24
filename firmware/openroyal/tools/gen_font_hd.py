#!/usr/bin/env python3
"""Génère src/font_hd.c : polices de l'écran Sharp LS027B7DH01 (400 x 240), à sa résolution.

Deux polices, tirées de Terminus Font gras (fonts/ter-u28b.bdf et ter-u18b.bdf, licence SIL OFL 1.1, voir
fonts/OFL.TXT) :
  principale  cellule 14 x 28 : ASCII 0x20-0x7E, lettres accentuées, puis les pictogrammes de l'interface, qui sont
              des dessins propres au projet (ci-dessous) ;
  petite      cellule 10 x 18 : chiffres, majuscules et quelques signes, pour les étiquettes.

Format, le même pour les deux : un tableau de mots de 16 bits. Chaque glyphe commence par un mot d'en-tête
(octet bas : première ligne encrée dans la cellule ; octet haut : première colonne encrée), suivi d'un mot par
groupe de lignes identiques : 12 bits de points, celui de gauche en poids fort, puis 4 bits = nombre de lignes - 1.
Une table d'index donne le début de chaque glyphe, et un élément de plus pour la fin du dernier.

usage: python3 tools/gen_font_hd.py > src/font_hd.c
       python3 tools/gen_font_hd.py --png planche.png   planche de relecture
"""
import os
import struct
import sys
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))

ACCENTS = ['é', 'è', 'ê', 'à', 'â', 'ç', 'ù', 'û', 'î', 'ô', '°', 'É', 'È', 'Ê', 'À', 'Ç', 'Ô']
SMALL = '0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ .:-=+?'

# Pictogrammes de l'interface (codes 1 à 13 dans les chaînes, voir app/font_ui.h) : (première ligne, dessin).
# Dessins propres au projet, 12 points de large au plus, placés à partir de la colonne 1 de la cellule.
ICONS = [
    # 1 lien vers un sous-menu
    (7, """
##
####
######
########
##########
############
############
##########
########
######
####
##
"""),
    # 2 retour
    (7, """
..........##
........####
......######
....########
..##########
############
############
..##########
....########
......######
........####
..........##
"""),
    # 3 valeur réglable dans les deux sens
    (5, """
.....##
....####
...######
..########
.##########
############

............
############
.##########
..########
...######
....####
.....##
"""),
    # 4 fait
    (7, """
..........##
.........###
........###
.......###
......###
##...###
###.###
.#####
..###
...#
"""),
    # 5 cadenas fermé
    (4, """
...######
..########
.###....###
.##......##
.##......##
.##......##
############
############
############
#####..#####
#####..#####
#####..#####
############
############
############
"""),
    # 6 cadenas ouvert
    (4, """
...######
..########
.###....###
.##......##
.##
.##
############
############
############
#####..#####
#####..#####
#####..#####
############
############
############
"""),
    # 7 mémoire (dossier)
    (6, """
.#####
#######
############
############
##........##
##........##
##........##
##........##
##........##
##........##
##........##
############
############
"""),
    # 8 chronomètre
    (4, """
....####
.....##
...######
..########
.###....###
.##..##..##
##...##...##
##...##...##
##...#####.#
##...####.##
##........##
.##......##
.###....###
..########
...######
"""),
    # 9 setup (clé)
    (4, """
.##......##
.##......##
.##......##
.###....###
..########
...######
....####
....####
....####
....####
....####
....####
....####
....####
....####
.....##
"""),
    # 10 commande (manche)
    (5, """
....####
...######
...######
....####
.....##
.....##
.....##
.....##
.....##
.....##
...######
..########
############
############
"""),
    # 11 mixage (somme)
    (5, """
############
############
###
.###
..###
...###
....###
....###
...###
..###
.###
###
############
############
"""),
    # 12 servo
    (5, """
.....##
.....##
.....##
############
############
##........##
##...##...##
##..####..##
##..####..##
##...##...##
##........##
############
############
"""),
    # 13 liaison (antenne)
    (5, """
##...##...##
##...##...##
.##..##..##
.##..##..##
..##.##.##
...######
....####
.....##
.....##
.....##
.....##
.....##
.....##
.....##
"""),
]


def load_bdf(path):
    """{code: lignes de la cellule, en chaînes de '#' et '.'}"""
    glyphs = {}
    lines = open(path, encoding='latin-1').read().split('\n')
    box = ascent = None
    i = 0
    while i < len(lines):
        t = lines[i].split()
        if t and t[0] == 'FONTBOUNDINGBOX':
            box = tuple(map(int, t[1:5]))
        elif t and t[0] == 'FONT_ASCENT':
            ascent = int(t[1])
        elif t and t[0] == 'STARTCHAR':
            code = bbx = None
            rows = []
            i += 1
            while not lines[i].startswith('ENDCHAR'):
                u = lines[i].split()
                if u[0] == 'ENCODING':
                    code = int(u[1])
                elif u[0] == 'BBX':
                    bbx = tuple(map(int, u[1:5]))
                elif u[0] == 'BITMAP':
                    i += 1
                    while not lines[i].startswith('ENDCHAR'):
                        rows.append(lines[i].strip())
                        i += 1
                    continue
                i += 1
            w, h, xo, yo = bbx
            grid = [['.'] * box[0] for _ in range(box[1])]
            top = ascent - (yo + h)
            for r, hexrow in enumerate(rows):
                bits = bin(int(hexrow, 16))[2:].zfill(len(hexrow) * 4)
                for c in range(w):
                    if bits[c] == '1':
                        grid[top + r][xo + c] = '#'
            glyphs[code] = [''.join(row) for row in grid]
        i += 1
    return box[0], box[1], glyphs


def icon_cell(top, drawing, width=14, height=28):
    rows = drawing.split('\n')[1:-1]
    assert top + len(rows) <= height
    cell = ['.' * width] * top
    for row in rows:
        assert len(row) <= 12, row
        cell.append(('.' + row.replace(' ', '.')).ljust(width, '.'))
    return cell + ['.' * width] * (height - len(cell))


def encode(cell):
    """Mots de 16 bits d'un glyphe : en-tête, puis groupes de lignes identiques"""
    inked = [y for y, row in enumerate(cell) if '#' in row]
    if not inked:
        return [0]
    columns = [x for x in range(len(cell[0])) if any(row[x] == '#' for row in cell)]
    left = columns[0]
    assert columns[-1] - left < 12, cell
    words = [inked[0] | left << 8]
    runs = []
    for row in cell[inked[0]:inked[-1] + 1]:
        bits = sum(1 << (15 - x) for x in range(12) if left + x < len(row) and row[left + x] == '#')
        if runs and runs[-1][0] == bits and runs[-1][1] < 16:
            runs[-1][1] += 1
        else:
            runs.append([bits, 1])
    return words + [bits | (count - 1) for bits, count in runs]


def fonts():
    _, _, big = load_bdf(os.path.join(HERE, 'fonts', 'ter-u28b.bdf'))
    _, _, small = load_bdf(os.path.join(HERE, 'fonts', 'ter-u18b.bdf'))
    main_cells = [big[code] for code in range(0x20, 0x7f)] + [big[ord(c)] for c in ACCENTS]
    main_cells += [icon_cell(top, drawing) for top, drawing in ICONS]
    small_cells = [small[ord(c)] for c in SMALL]
    return main_cells, small_cells


def write_png(path, main_cells, small_cells, scale=3):
    per_line = 25
    lines = (len(main_cells) + per_line - 1) // per_line
    width = per_line * 17 * scale
    height = (lines * 30 + 2 * 20 + 10) * scale
    pixels = [bytearray([225]) * width for _ in range(height)]

    def put(cell, ox, oy):
        for y, row in enumerate(cell):
            for x, c in enumerate(row):
                if c == '#':
                    for dy in range(scale):
                        for dx in range(scale):
                            pixels[(oy + y) * scale + dy][(ox + x) * scale + dx] = 20
    for index, cell in enumerate(main_cells):
        put(cell, (index % per_line) * 17 + 1, (index // per_line) * 30 + 1)
    for index, cell in enumerate(small_cells):
        put(cell, (index % 36) * 11 + 1, lines * 30 + 6 + (index // 36) * 20)
    raw = b''.join(b'\0' + bytes(row) for row in pixels)

    def chunk(tag, data):
        return struct.pack('>I', len(data)) + tag + data + struct.pack('>I', zlib.crc32(tag + data))
    with open(path, 'wb') as f:
        f.write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', width, height, 8, 0, 0, 0, 0))
                + chunk(b'IDAT', zlib.compress(raw)) + chunk(b'IEND', b''))


def main():
    main_cells, small_cells = fonts()
    if '--png' in sys.argv:
        write_png(sys.argv[sys.argv.index('--png') + 1], main_cells, small_cells)
        return
    data, indexes = [], []
    for cells in (main_cells, small_cells):
        index = []
        for cell in cells:
            index.append(len(data))
            data += encode(cell)
        index.append(len(data))
        indexes.append(index)
    print('/* Fichier généré par tools/gen_font_hd.py - ne pas modifier à la main.')
    print(' *')
    print(' * Lettres, chiffres et signes : dérivés de Terminus Font (gras, 28 et 18 points),')
    print(' * Copyright (C) 2020 Dimitar Toshkov Zhekov, licence SIL Open Font License 1.1 (tools/fonts/OFL.TXT).')
    print(' * Pictogrammes : dessins propres au projet. Format : voir tools/gen_font_hd.py. */')
    print('#include "font_hd.h"')
    print()
    print('const uint16_t font_hd_data[] = {')
    for start in range(0, len(data), 12):
        print('\t' + ' '.join('0x%04x,' % word for word in data[start:start + 12]))
    print('};')
    for name, index in zip(('main', 'small'), indexes):
        print()
        print('const uint16_t font_hd_%s[] = {' % name)
        for start in range(0, len(index), 16):
            print('\t' + ' '.join('%d,' % value for value in index[start:start + 16]))
        print('};')
    print()
    print('/* Lettres accentuées : code Latin-1 de chaque glyphe ajouté après 0x7E */')
    print('const uint8_t font_hd_latin1[FONT_HD_ACCENTS] = {%s};' % ', '.join('0x%02x' % ord(c) for c in ACCENTS))
    sys.stderr.write('font_hd : %d mots de dessin, %d + %d glyphes, %d octets en tout\n' % (
        len(data), len(main_cells), len(small_cells),
        2 * (len(data) + len(indexes[0]) + len(indexes[1])) + len(ACCENTS)))


if __name__ == '__main__':
    main()
