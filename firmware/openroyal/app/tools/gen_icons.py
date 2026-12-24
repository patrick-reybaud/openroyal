#!/usr/bin/env python3
"""Génère app/icons.c : pictogrammes des types de modèles (32 x 16), propres au projet.

Un pictogramme par type de modèle, dans l'ordre de l'énumération PICTURE_* de icons.h. Chacun montre ce qui
distingue son type : gouvernes séparées de l'aile par un trait clair, empennage en V, quatre volets, plot de
lancer du lancé-main, rotors, chenilles...

Deux façons d'écrire un dessin, '#' = point allumé :
  SYM   aéronef vu de dessus, nez en haut : on n'écrit que la moitié gauche de chaque ligne, jusqu'à l'axe.
        Le dernier caractère touche l'axe ; la moitié droite est le reflet de la gauche.
  FULL  ligne entière, centrée si elle fait moins de 32 points.
Un troisième texte, facultatif, s'ajoute tel quel par-dessus (détail qui n'existe que d'un côté).

usage: python3 tools/gen_icons.py > icons.c
       python3 tools/gen_icons.py --show             dessins en texte
       python3 tools/gen_icons.py --png planche.png  planche de relecture, agrandie
"""
import struct
import sys
import zlib

WIDTH, HEIGHT = 32, 16
SYM, FULL = 'sym', 'full'

PICTURES = [
    # Avion d'initiation : aile haute rectangulaire, pare-brise, deux ailerons, empennage classique
    ('BASIC', SYM, """
####
#
##
#.
.############
#############
######.######
##
##
#
#
#
#
.####
#####
#
"""),
    # Avion de voltige : grande hélice, aile trapézoïdale, verrière, gouverne de direction détachée
    ('ACRO', SYM, """
#####
#
##
##
.##########
##########.
##########.
...########
......#####
##
#
#
.#####
######
####.#
#
"""),
    # Motoplaneur rapide : cône d'hélice, aile fine en flèche aux saumons pointus
    ('HOTLINER', SYM, """
#
####
#
##
##
..........####
......########
..############
#######...####
###.........##
#
#
#
####
####
#
"""),
    # Aile volante : deux élevons, dérives en bout d'aile, hélice propulsive
    ('DELTA', SYM, """
#
##
#.
###
#####
######
########
#########
###########
############
##############
###############
#..........####
#.#########.###
##
####
"""),
    # Planeur : grande aile fine, verrière, fuselage en poutre
    ('GLIDER', SYM, """
#
##
#.
##
.###############
################
......##########
##
#
#
#
#
#
####
#####
#
"""),
    # Planeur à quatre volets : le bord de fuite est coupé en quatre gouvernes
    ('4FLAPS', SYM, """
#
##
#.
##
.###############
################
################
...............#
.######.######.#
#
#
#
#
####
#####
#
"""),
    # Empennage en V : seul dessin vu de l'arrière, pour que le V se voie
    ('VTAIL', FULL, """
......##................##......
.......##..............##.......
........##............##........
.........##..........##.........
..........##........##..........
...........##......##...........
............##....##............
.............##..##.............
#####.........####.........#####
.########....######....########.
.....######################.....
.........##############.........
.............######.............
..............####..............
"""),
    # Planeur lancé-main : aile courte, poutre fine, plot de lancer au saumon gauche
    ('DLG', SYM, """
#
##
##
.############
#############
....#########
#
#
#
#
#
#
#
####
####
#
""", """
...
..#
..#
..#
..#
"""),
    # Multirotor : quatre rotors en X, avant repéré par la caméra
    ('MULTI', SYM, """
....###.........
...#...#........
..#.....#.......
..#...###.......
..#.....###.....
...#...#..###..#
....###....#####
............####
............####
....###....#####
...#...#..###...
..#.....###.....
..#...###.......
..#.....#.......
...#...#........
....###.........
"""),
    # Voiture : berline de piste, aileron arrière
    ('CAR', FULL, """


...........#########............
..........##...#....##..........
.###.....##....#.....##.........
..#.....##.....#......##........
.#############################..
###############################.
#####.....############.....#####
####..###..##########..###..####
####.#####.##########.#####.####
###.##...##.########.##...##.###
....##.#.##..........##.#.##....
....##...##..........##...##....
.....#####............#####.....
......###..............###......
"""),
    # Bateau à moteur : coque en V, cabine, sillage
    ('BOAT', FULL, """
.............#..................
.............#..................
.............###................
.............#..................
.........##########.............
........##..#..#..##............
.......##...#..#...##...........
##############################..
.############################...
.#..........................#...
..#########################.....
...######################.......

..##....##....##....##....##....
##..####..####..####..####..####

"""),
    # Char : tourelle, canon, chenilles et galets
    ('TANK', FULL, """

...........########.............
..........##########............
..........#####################.
..........#####################.
..........##########............
....########################....
..############################..

..############################..
.##############################.
##...##...##...##...##...##...##
##.#.##.#.##.#.##.#.##.#.##.#.##
##...##...##...##...##...##...##
.##############################.
..############################..
"""),
    # Pelleteuse, de profil : chenilles, cabine, flèche, balancier et godet
    ('DIGGER', FULL, """
....................##..........
...................####.........
..................###.##........
.......######....###...##.......
.......#....#...###.....##......
.......#....#..###.......##.....
..###########.###.........##....
..##############..........###...
..#############..........####...
..############...........###....
....########....................
.##################.............
##..##..##..##..###.............
##..##..##..##..###.............
.##################.............
................................
"""),
    # Voilier, de profil : grand-voile, foc, quille
    ('SAILBOAT', FULL, """
...............#................
..............##.#..............
.............###.##.............
............####.###............
...........#####.####...........
..........######.#####..........
.........#######.######.........
........########.#######........
.......#########.########.......
......##########.#########......
...............#................
....##########################..
.....#######################....
......####################......
..............###...............
............#######.............
"""),
    # Bateau de course, de profil : coque effilée, cockpit, aileron, sillage
    ('RACEBOAT', FULL, """
................................
................................
................................
..#######.......................
...#...#........................
...#...#....#######.............
...#...#..###....####...........
.#############################..
.###########################....
..########################......
...#####################........
....################............
................................
........########...#####........
................................
................................
"""),
]
MORE = ('DIGGER', 'SAILBOAT', 'RACEBOAT')  # avec MODEL_TYPES_MORE, à la place de TANK


def lines_of(drawing):
    rows = drawing.split('\n')[1:-1]  # les lignes vides du haut comptent : elles placent le dessin
    assert len(rows) <= HEIGHT, len(rows)
    return rows + [''] * (HEIGHT - len(rows))


def rows_of(picture):
    name, mode, drawing = picture[:3]
    out = []
    for row in lines_of(drawing):
        if mode == SYM:
            assert len(row) <= WIDTH // 2, (name, row)
            half = '.' * (WIDTH // 2 - len(row)) + row
            out.append(half + half[::-1])
        else:
            assert len(row) <= WIDTH, (name, row)
            left = (WIDTH - len(row)) // 2
            out.append('.' * left + row + '.' * (WIDTH - len(row) - left))
    if len(picture) > 3:
        for y, row in enumerate(lines_of(picture[3])):
            assert len(row) <= WIDTH, (name, row)
            row = row + '.' * (WIDTH - len(row))
            out[y] = ''.join('#' if '#' in pair else '.' for pair in zip(out[y], row))
    return out


def write_png(path, columns=4, scale=8, pad=3):
    """Planche de relecture : chaque dessin agrandi, puis à la taille de l'écran (2 points par point)."""
    small = 2
    cell_w = WIDTH * scale + 2 * pad * scale
    cell_h = HEIGHT * scale + HEIGHT * small + 3 * pad * scale
    lines = (len(PICTURES) + columns - 1) // columns
    width, height = columns * cell_w, lines * cell_h
    pixels = [bytearray([235]) * width for _ in range(height)]
    for index, picture in enumerate(PICTURES):
        rows = rows_of(picture)
        ox, oy = (index % columns) * cell_w + pad * scale, (index // columns) * cell_h + pad * scale
        for y in range(HEIGHT):
            for x in range(WIDTH):
                shade = 20 if rows[y][x] == '#' else 215 if (x + y) % 2 else 225
                for dy in range(scale):
                    for dx in range(scale):
                        pixels[oy + y * scale + dy][ox + x * scale + dx] = shade
                if rows[y][x] == '#':
                    sx, sy = ox + (WIDTH * (scale - small)) // 2, oy + HEIGHT * scale + pad * scale
                    for dy in range(small):
                        for dx in range(small):
                            pixels[sy + y * small + dy][sx + x * small + dx] = 20
    raw = b''.join(b'\0' + bytes(row) for row in pixels)

    def chunk(tag, data):
        return struct.pack('>I', len(data)) + tag + data + struct.pack('>I', zlib.crc32(tag + data))

    with open(path, 'wb') as f:
        f.write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', width, height, 8, 0, 0, 0, 0))
                + chunk(b'IDAT', zlib.compress(raw)) + chunk(b'IEND', b''))


def main():
    if '--show' in sys.argv:
        for picture in PICTURES:
            print(picture[0])
            print('\n'.join(rows_of(picture)))
        return
    if '--png' in sys.argv:
        write_png(sys.argv[sys.argv.index('--png') + 1])
        return
    print('/* Fichier généré par tools/gen_icons.py - ne pas modifier à la main. */')
    print('#include "icons.h"')
    print()
    print('const uint16_t model_pictures[PICTURE_COUNT][PICTURE_WIDTH] = {')

    def emit(picture):
        rows = rows_of(picture)
        columns = [sum(1 << y for y in range(HEIGHT) if rows[y][x] == '#') for x in range(WIDTH)]
        print('\t[PICTURE_%s] = {' % picture[0])
        for start in range(0, WIDTH, 8):
            print('\t\t' + ' '.join('0x%04x,' % value for value in columns[start:start + 8]))
        print('\t},')
    for picture in PICTURES:
        if picture[0] != 'TANK' and picture[0] not in MORE:
            emit(picture)
    print('#if MODEL_TYPES_MORE')
    for picture in PICTURES:
        if picture[0] in MORE:
            emit(picture)
    print('#else')
    for picture in PICTURES:
        if picture[0] == 'TANK':
            emit(picture)
    print('#endif')
    print('};')


if __name__ == '__main__':
    main()
