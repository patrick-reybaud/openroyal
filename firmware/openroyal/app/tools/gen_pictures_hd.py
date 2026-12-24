#!/usr/bin/env python3
"""Génère app/pictures_hd.c : pictogrammes de l'écran Sharp LS027B7DH01, à sa résolution.

Deux familles, toutes deux des dessins propres au projet :
  types de modèles   un par type, dans l'ordre de l'énumération PICTURE_* de icons.h, dans une case de 90 x 60
                     points ; chaque dessin est rogné à son encombrement, la radio le centre dans la case ;
  touches de menu    Setup, Commande, Mixage, Servo, Timer, Mémoire, dans l'ordre des touches, 22 x 22 points :
                     titre des menus et clavier de la page de test. Ils montrent le même sujet que la légende
                     gravée sur chaque touche de la radio, pour qu'on retrouve la touche à l'écran.

Chaque dessin est une fonction qui trace des formes sur une toile, en coordonnées de points de l'écran (décimales
admises, origine en haut à gauche). La toile est calculée huit fois plus fine, puis ramenée aux points de l'écran :
un point est noir quand la forme en couvre la moitié au moins. Les obliques et les courbes en sortent régulières,
sans retouche à la main. Un dessin SYM est vu de dessus, nez en haut : seule sa moitié gauche compte, la droite en
est le reflet.

Format produit : voir « images » dans ../src/hd.c (plages noires par groupe de lignes identiques).

usage: python3 tools/gen_pictures_hd.py > pictures_hd.c
       python3 tools/gen_pictures_hd.py --png planche.png   planche de relecture (nécessite Pillow)
"""
import math
import sys

from PIL import Image, ImageDraw

FINE = 8  # sous-points par point de l'écran
CELL_W, CELL_H = 90, 60
ICON = 22
B, W = 1, 0


class Canvas:
    def __init__(self, width, height):
        self.width, self.height = width, height
        self.image = Image.new('L', (width * FINE, height * FINE), 0)
        self.draw = ImageDraw.Draw(self.image)

    @staticmethod
    def _fine(points):
        return [(x * FINE, y * FINE) for x, y in points]

    def poly(self, points, colour=B):
        self.draw.polygon(self._fine(points), fill=255 * colour)

    def rect(self, x0, y0, x1, y1, colour=B):
        """Bords en coordonnées continues : rect(3, 14, 87, 29) couvre les points 3 à 86, lignes 14 à 28"""
        self.draw.rectangle([x0 * FINE, y0 * FINE, x1 * FINE - 1, y1 * FINE - 1], fill=255 * colour)

    def rounded(self, x0, y0, x1, y1, radius, colour=B):
        self.draw.rounded_rectangle([x0 * FINE, y0 * FINE, x1 * FINE - 1, y1 * FINE - 1], radius=radius * FINE,
                                    fill=255 * colour)

    def oval(self, x0, y0, x1, y1, colour=B):
        self.draw.ellipse([x0 * FINE, y0 * FINE, x1 * FINE - 1, y1 * FINE - 1], fill=255 * colour)

    def disc(self, x, y, radius, colour=B):
        self.oval(x - radius, y - radius, x + radius, y + radius, colour)

    def ring(self, x, y, radius, thickness, colour=B):
        """Anneau : `radius` est le rayon extérieur"""
        middle = radius - thickness / 2
        box = [(x - middle) * FINE, (y - middle) * FINE, (x + middle) * FINE, (y + middle) * FINE]
        half = thickness * FINE / 2
        self.draw.ellipse([box[0] - half, box[1] - half, box[2] + half, box[3] + half], outline=255 * colour,
                          width=int(round(thickness * FINE)))

    def line(self, points, thickness, colour=B, cap=True):
        """Trait d'épaisseur donnée, coudes arrondis ; bouts arrondis si `cap`"""
        fine = self._fine(points)
        radius = thickness * FINE / 2
        self.draw.line(fine, fill=255 * colour, width=int(round(thickness * FINE)), joint='curve')
        for index, (x, y) in enumerate(fine):
            if cap or 0 < index < len(fine) - 1:
                self.draw.ellipse([x - radius, y - radius, x + radius, y + radius], fill=255 * colour)

    def arc(self, x, y, radius, start, end, thickness, colour=B):
        """Arc de cercle, angles en degrés, 0 vers la droite, sens des aiguilles d'une montre"""
        steps = max(8, int(abs(end - start) / 4))
        points = [(x + radius * math.cos(math.radians(start + (end - start) * i / steps)),
                   y + radius * math.sin(math.radians(start + (end - start) * i / steps))) for i in range(steps + 1)]
        self.line(points, thickness, colour)

    def rows(self, symmetric):
        small = self.image.resize((self.width, self.height), Image.BOX)
        pixels = small.load()
        rows = []
        for y in range(self.height):
            row = ['#' if pixels[x, y] >= 128 else '.' for x in range(self.width)]
            if symmetric:
                row[self.width // 2:] = row[:self.width // 2][::-1]
            rows.append(''.join(row))
        return rows


def curve(points, steps=12):
    """Courbe lisse passant par les points donnés (Catmull-Rom), rendue en polygone"""
    out = []
    padded = [points[0]] + list(points) + [points[-1]]
    for i in range(1, len(padded) - 2):
        p0, p1, p2, p3 = padded[i - 1], padded[i], padded[i + 1], padded[i + 2]
        for step in range(steps):
            t = step / steps
            out.append(tuple(0.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t
                                    + (3 * b - a - 3 * c + d) * t ** 3) for a, b, c, d in zip(p0, p1, p2, p3)))
    return out + [points[-1]]


# ---------------------------------------------------------------------------------------------- types de modèles

def plane_tail(c, y, half, chord, fin_to):
    """Empennage classique : plan fixe arrondi, articulation de la profondeur, dérive"""
    c.rounded(45 - half, y, 45 + half, y + chord, 1.5)
    c.rect(45 - half + 2, y + chord / 2, 45 - 3.5, y + chord / 2 + 1, W)
    c.rect(44, y + chord - 1, 46, fin_to)


def draw_plane(c):
    """Avion : aile haute rectangulaire, pare-brise, deux ailerons, empennage classique"""
    c.line([(32, 2.2), (58, 2.2)], 2.4)                                           # hélice
    c.poly([(43, 2), (47, 2), (49.5, 8), (40.5, 8)])                              # capot
    c.poly([(40.5, 8), (49.5, 8), (49.5, 33), (47, 56), (43, 56), (40.5, 33)])    # fuselage
    c.rounded(3, 14, 87, 29, 3)                                                   # aile
    c.rect(7, 24, 32, 25, W)                                                      # aileron
    c.rect(31, 24, 32, 29, W)
    c.poly([(42, 9.5), (48, 9.5), (47.4, 13), (42.6, 13)], W)                     # pare-brise
    plane_tail(c, 46, 15, 7, 60)


def draw_acro(c):
    """Voltige : grande hélice, aile basse trapézoïdale, verrière en bulle, gouverne de direction détachée"""
    c.line([(27, 2.3), (63, 2.3)], 2.6)
    c.poly([(42.5, 2.5), (47.5, 2.5), (50, 9), (40, 9)])
    c.poly([(40, 9), (50, 9), (50, 30), (47.2, 54), (42.8, 54), (40, 30)])
    c.poly([(4, 21.5), (44, 15), (46, 15), (86, 21.5), (86, 28), (46, 32), (44, 32), (4, 28)])
    c.line([(8, 25.8), (37, 29)], 1.1, W, cap=False)                              # aileron
    c.oval(42.2, 13.5, 47.8, 26, W)                                               # verrière
    c.poly([(31, 44.5), (59, 44.5), (62, 52.5), (28, 52.5)])
    c.rect(30.5, 48.5, 42, 49.5, W)
    c.rect(43.6, 55.5, 46.4, 60)


def draw_hotliner(c):
    """Motoplaneur rapide : cône d'hélice, pales repliées, aile fine en flèche aux saumons pointus"""
    c.poly([(45, 0), (48.6, 8), (41.4, 8)])
    c.line([(40.6, 9), (39.6, 19)], 1.5)                                          # pale repliée le long du nez
    c.poly([(41.5, 8), (48.5, 8), (48.5, 30), (46.6, 58), (43.4, 58), (41.5, 30)])
    c.poly([(45, 17), (86, 31), (90, 37.5), (45, 29), (0, 37.5), (4, 31)])
    c.poly([(33, 48), (57, 48), (61, 54.5), (29, 54.5)])


def draw_delta(c):
    """Aile volante : deux élevons, dérives en bout d'aile, hélice propulsive"""
    c.poly([(45, 1), (87, 45), (87, 52), (3, 52), (3, 45)])
    c.rect(10, 46, 38, 47, W)                                                     # élevon
    c.rect(37, 46, 38, 52, W)
    c.rounded(0, 37, 3, 58, 1.2)                                                  # dérive de bout d'aile
    c.rect(43, 52, 47, 56)
    c.line([(32, 57.6), (58, 57.6)], 2.6)


def glider_body(c, end=58):
    c.oval(41, 0, 49, 15)
    c.poly([(41, 8), (49, 8), (47.6, 26), (46.3, end), (43.7, end), (42.4, 26)])
    c.oval(43, 4, 47, 11.5, W)                                                    # verrière


def draw_glider(c):
    """Planeur : grande aile fine, verrière, fuselage en poutre"""
    glider_body(c)
    c.poly([(0, 23), (2, 20.5), (44, 16), (46, 16), (88, 20.5), (90, 23), (90, 25), (46, 27.5), (44, 27.5), (0, 25)])
    c.rounded(32, 49, 58, 54, 1.5)
    c.rect(44, 53, 46, 60)


def draw_4flaps(c):
    """Planeur à quatre volets : le bord de fuite est coupé en quatre gouvernes"""
    glider_body(c)
    c.poly([(0, 22), (2, 19), (44, 15), (46, 15), (88, 19), (90, 22), (90, 27), (46, 31), (44, 31), (0, 27)])
    c.line([(3, 24.2), (40, 27)], 1.1, W, cap=False)                              # articulation des volets
    c.rect(21, 25, 22, 30, W)                                                     # coupes entre gouvernes
    c.rect(39, 26, 40, 32, W)
    c.rounded(32, 49, 58, 54, 1.5)
    c.rect(44, 53, 46, 60)


def draw_vtail(c):
    """Empennage en V : le planeur vu de dessus, comme les autres ; à la queue, deux plans en flèche, sans dérive"""
    glider_body(c, 49)
    c.poly([(0, 23), (2, 20.5), (44, 16), (46, 16), (88, 20.5), (90, 23), (90, 25), (46, 27.5), (44, 27.5), (0, 25)])
    c.poly([(45, 40), (25.5, 53.4), (24, 55.2), (24, 57.3), (25.5, 58.5), (45, 48)])  # un plan du V, saumon arrondi


def draw_dlg(c):
    """Lancé-main : nacelle courte sur une poutre fine, aile elliptique aux saumons effilés"""
    c.oval(41.2, 2, 48.8, 22)
    c.rect(44, 20, 46, 57)                                                        # poutre
    c.poly([(1, 23.5), (9, 19.5), (44, 15.5), (46, 15.5), (81, 19.5), (89, 23.5), (89, 25), (79, 27), (46, 29.5),
            (44, 29.5), (11, 27), (1, 25)])
    c.rounded(32, 49, 58, 54, 1.5)
    c.rect(44, 53, 46, 60)


def draw_multi(c):
    """Multirotor : quatre rotors aux coins d'un carré, bras en croix, l'avant marqué"""
    for x, y in ((13, 13), (47, 13), (13, 47), (47, 47)):
        c.ring(x, y, 12.6, 2.2)                                                   # disque balayé par l'hélice
        c.line([(30, 30), (x, y)], 3.4)                                           # bras, jusqu'au moteur
        c.disc(x, y, 3.8)
    c.rounded(21.5, 21.5, 38.5, 38.5, 4)
    c.poly([(30, 24), (35, 30.5), (25, 30.5)], W)                                 # flèche : l'avant


def wheel(c, x, y, radius):
    c.disc(x, y, radius + 1.8, W)                                                 # passage de roue
    c.disc(x, y, radius)
    c.disc(x, y, radius * 0.52, W)
    c.disc(x, y, radius * 0.2)


def draw_car(c):
    """Voiture : coupé de profil, capot long, pavillon fuyant, becquet (dessiné vers la gauche, puis retourné)"""
    body = curve([(2, 38), (2.5, 33), (9, 30.5), (24, 28.5), (33, 27), (44, 19.5), (55, 18.5), (66, 21), (78, 26.5),
                  (86, 27), (88, 30.5), (88, 38)], 10)
    c.poly(body + [(88, 41), (2, 41)])
    c.poly([(78, 26.5), (79, 23.5), (88, 23.5), (88, 25.5), (86, 27)])            # becquet
    c.poly(curve([(35, 27.5), (44.5, 21.5), (54, 20.8), (54, 27.5)], 8), W)       # vitre avant
    c.poly(curve([(56.5, 27.5), (56.5, 20.9), (65, 22.6), (72, 27.5)], 8), W)     # vitre arrière
    c.rect(4, 36, 88, 37, W)                                                      # bas de caisse
    wheel(c, 19, 40, 8)
    wheel(c, 70, 40, 8)


def draw_boat(c):
    """Bateau : vedette à cabine, de profil"""
    c.poly(curve([(3, 33), (40, 33), (70, 32.5), (89, 29), (84, 38), (76, 45)], 10) + [(10, 45), (4, 39)])  # coque
    c.rect(5, 39, 82, 40, W)                                                      # liston
    c.poly([(20, 33), (23, 23), (58, 23), (66, 33)])                              # cabine
    c.rounded(27, 26, 34, 30.5, 1, W)
    c.rounded(37, 26, 44, 30.5, 1, W)
    c.poly([(47, 26), (56, 26), (59.5, 30.5), (47, 30.5)], W)                     # pare-brise
    c.poly([(30, 23), (32, 16), (48, 16), (52, 23)])                              # passerelle
    c.poly([(40, 16), (42.5, 16), (39.5, 7), (37.5, 7)])                          # mât incliné
    c.rounded(33, 5.5, 44, 8, 1.2)                                                # radar


def draw_sailboat(c):
    """Voilier : grand-voile et foc, quille à bulbe, safran"""
    c.poly(curve([(8, 40.5), (30, 41), (60, 41), (84, 39.5), (72, 45.5), (45, 47), (14, 46)], 10))  # coque
    c.rect(41.2, 1, 42.8, 41)                                                     # mât
    c.poly(curve([(40.2, 2.5), (31, 14), (19.5, 30), (13, 37.5)], 10) + [(40.2, 37.5)])           # grand-voile
    c.poly([(44.6, 6), (76, 38), (44.6, 38)])                                     # foc
    c.poly([(42, 46), (50, 46), (48.5, 55), (44.5, 55)])                          # quille
    c.rounded(36, 54, 56, 58.5, 2.2)                                              # bulbe
    c.poly([(15.5, 45.5), (20, 46), (18.5, 54), (15.5, 54)])                      # safran


def draw_raceboat(c):
    """Bateau de course : coque basse et effilée, cockpit en bulle, aileron arrière, sillage"""
    c.poly(curve([(8, 31), (34, 30.6), (64, 29.2), (89, 24.5)], 10) + curve([(89, 24.5), (76, 33), (56, 39.5), (34, 41)], 10)
           + [(9, 41), (8, 31)])                                                  # coque
    c.poly(curve([(28, 30.8), (35, 24), (48, 23.6), (60, 29.4)], 10))             # cockpit
    c.poly(curve([(37, 29.6), (40, 26.2), (47.5, 26), (53, 29.4)], 8), W)         # verrière
    c.line([(12, 35.6), (64, 34)], 1.2, W, cap=False)                             # filet de coque
    c.rounded(4, 20.5, 22, 23, 1.2)                                               # aileron arrière
    c.rect(9, 22, 10.6, 31)
    c.rect(16.4, 22, 18, 31)
    c.rect(22, 45.6, 44, 46.8)                                                    # sillage
    c.rect(49, 45.6, 62, 46.8)


def draw_excavator(c):
    """Pelleteuse : chenilles, tourelle à cabine, flèche, balancier et godet"""
    c.rounded(3, 46, 53, 59, 6.5)                                                 # chenille
    c.rounded(5.4, 48.4, 50.6, 56.6, 4.1, W)
    for x in (10, 19.3, 28, 36.7, 46):
        c.disc(x, 52.5, 3)                                                        # galets
    c.rect(12, 41.5, 42, 46)                                                      # couronne
    c.poly([(3, 41.5), (3, 30), (22, 30), (22, 17), (40, 17), (45, 30), (45, 41.5)])  # tourelle et cabine
    c.poly([(25.5, 20), (38, 20), (41.4, 29.5), (25.5, 29.5)], W)                 # vitre
    c.rect(5.5, 33, 19, 34.2, W)                                                  # capot moteur
    c.line([(41, 31), (58, 7)], 5.2)                                              # flèche
    c.line([(58, 7), (78, 27)], 3.8)                                              # balancier
    c.line([(45, 36), (52, 19)], 1.8)                                             # vérin
    c.poly(curve([(75, 25), (82.5, 27), (86, 33), (84, 41.5)], 8) + [(71.5, 40), (77, 35), (74, 29)])  # godet


MODELS = [
    ('BASIC', True, draw_plane), ('ACRO', True, draw_acro), ('HOTLINER', True, draw_hotliner),
    ('DELTA', True, draw_delta), ('GLIDER', True, draw_glider), ('4FLAPS', True, draw_4flaps),
    ('VTAIL', True, draw_vtail), ('DLG', False, draw_dlg), ('MULTI', True, draw_multi),
    ('CAR', False, draw_car, True), ('BOAT', False, draw_boat), ('DIGGER', False, draw_excavator),
    ('SAILBOAT', False, draw_sailboat), ('RACEBOAT', False, draw_raceboat),
]
MODEL_SIZES = {'MULTI': (60, 60)}  # toile propre à un dessin ; les autres prennent la case entière


# ---------------------------------------------------------------------------------------------- touches de menu

def icon_setup(c):
    """Clé plate en diagonale : mâchoire ouverte en haut à gauche, œil en bas à droite"""
    c.line([(6, 6), (16.5, 16.5)], 3.6, cap=False)
    c.disc(5.6, 5.6, 5)
    c.poly([(7.5, 5.1), (0.3, -2.1), (-2.1, 0.3), (5.1, 7.5)], W)                 # ouverture de la mâchoire
    c.disc(17, 17, 4.4)
    c.disc(17, 17, 1.8, W)


def icon_control(c):
    """Manche : poignée renflée sur son socle"""
    c.poly(curve([(9.2, 3), (8.6, 6.5), (10, 15.5)], 8) + curve([(12, 15.5), (13.4, 6.5), (12.8, 3)], 8))
    c.disc(11, 3.8, 2.9)
    c.poly(curve([(1.5, 20.5), (6.5, 18.6), (9.6, 15)], 8) + curve([(12.4, 15), (15.5, 18.6), (20.5, 20.5)], 8))
    c.rect(1.5, 19.3, 20.5, 21)


def icon_mixer(c):
    """Somme"""
    c.poly([(3, 1.5), (19, 1.5), (19, 6), (17, 6), (17, 4.4), (8.2, 4.4), (13.6, 11), (8.2, 17.6), (17, 17.6),
            (17, 16), (19, 16), (19, 20.5), (3, 20.5), (3, 18.6), (9.4, 11), (3, 3.4)])


def icon_servo(c):
    """Servo vu de côté : boîtier, pattes de fixation, palonnier sur son axe"""
    c.rounded(4, 9, 18, 21, 2)                                                    # boîtier
    c.rounded(6, 11, 16, 19, 1, W)
    c.rect(1.5, 8, 20.5, 10.4)                                                    # pattes de fixation
    c.rect(4, 15.3, 18, 16.7)                                                     # joint du fond
    c.rect(11.5, 4.6, 15.5, 8)                                                    # axe de sortie
    c.line([(4.2, 5.3), (18.4, 2.6)], 2.2)                                        # palonnier


def icon_timer(c):
    """Chronomètre : boîtier rond, couronne, bouton, aiguille"""
    c.ring(11, 12.6, 8.6, 2.2)
    c.rect(9.4, 0.5, 12.6, 4.4)
    c.line([(17.4, 5), (18.9, 3.5)], 2)
    c.line([(11, 12.6), (11, 7.6)], 1.8)
    c.line([(11, 12.6), (14.4, 14.8)], 1.8)


def icon_memory(c):
    """Dossier ouvert"""
    c.poly([(1.5, 19.5), (1.5, 3), (8.2, 3), (10.2, 5.6), (17.5, 5.6), (17.5, 9.2), (15.5, 9.2), (15.5, 7.6),
            (9.2, 7.6), (7.2, 5), (3.5, 5), (3.5, 19.5)])                         # dos et onglet
    c.poly([(1.5, 19.8), (5.6, 9.4), (21.2, 9.4), (17.2, 19.8)])                  # rabat
    c.poly([(4.5, 17.8), (7, 11.4), (18.3, 11.4), (15.8, 17.8)], W)


ICONS = [('SETUP', icon_setup), ('CONTROL', icon_control), ('MIXER', icon_mixer), ('SERVO', icon_servo),
         ('TIMER', icon_timer), ('MEMORY', icon_memory)]


# ---------------------------------------------------------------------------------------------- rendu et format

def rows_of_model(model):
    name, symmetric, function = model[:3]
    width, height = MODEL_SIZES.get(name, (CELL_W, CELL_H))
    canvas = Canvas(width, height)
    function(canvas)
    rows = crop(canvas.rows(symmetric), symmetric)
    return [row[::-1] for row in rows] if len(model) > 3 and model[3] else rows  # dessiné vers la gauche, retourné


def rows_of_icon(icon):
    canvas = Canvas(ICON, ICON)
    icon[1](canvas)
    return canvas.rows(False)  # non rognés : tous à la même place dans leur case


def crop(rows, symmetric):
    """Rogne à l'encombrement du dessin ; un dessin symétrique reste centré sur son axe"""
    inked = [y for y, row in enumerate(rows) if '#' in row]
    rows = rows[inked[0]:inked[-1] + 1]
    left = min(row.index('#') for row in rows if '#' in row)
    right = max(row.rindex('#') for row in rows if '#' in row)
    if symmetric:
        left = min(left, len(rows[0]) - 1 - right)
        right = len(rows[0]) - 1 - left
    return [row[left:right + 1] for row in rows]


def spans_of(row):
    spans, start = [], None
    for x, c in enumerate(row + '.'):
        if c == '#' and start is None:
            start = x
        elif c != '#' and start is not None:
            spans.append((start, x - start))
            start = None
    return spans


def encode(rows):
    """Octets d'une image : voir le format dans ../src/hd.c"""
    width = len(rows[0])
    assert width < 128, width
    mirrored = width % 2 == 0 and all(row == row[::-1] for row in rows)
    if mirrored:
        rows = [row[:width // 2] for row in rows]
    out = [(width // 2) | 0x80 if mirrored else width, len(rows)]
    groups = []
    for row in rows:
        spans = spans_of(row)
        assert len(spans) <= 15, row
        if groups and groups[-1][0] == spans and groups[-1][1] < 16:
            groups[-1][1] += 1
        else:
            groups.append([spans, 1])
    for spans, count in groups:
        out.append(len(spans) | (count - 1) << 4)
        for start, length in spans:
            out += [start, length]
    return out


def write_png(path, scale=4, pad=6, columns=5):
    """Planche de relecture : chaque dessin centré dans sa case, agrandi, puis à la taille de l'écran"""
    cells = [(rows_of_model(model), CELL_W, CELL_H) for model in MODELS]
    cells += [(rows_of_icon(icon), ICON, ICON) for icon in ICONS]
    cell_w, cell_h = CELL_W + 2 * pad, CELL_H + 2 * pad
    lines = (len(cells) + columns - 1) // columns
    big = Image.new('L', (columns * cell_w, lines * cell_h), 225)
    pixels = big.load()
    for index, (rows, width, height) in enumerate(cells):
        ox = (index % columns) * cell_w + pad + (CELL_W - len(rows[0])) // 2
        oy = (index // columns) * cell_h + pad + (CELL_H - len(rows)) // 2
        fx, fy = (index % columns) * cell_w + pad + (CELL_W - width) // 2, (index // columns) * cell_h + pad + (CELL_H - height) // 2
        for y in range(height):
            for x in range(width):
                pixels[fx + x, fy + y] = 238                                      # la case, en clair
        for y, row in enumerate(rows):
            for x, c in enumerate(row):
                if c == '#':
                    pixels[ox + x, oy + y] = 20
    sheet = Image.new('L', (big.width * scale, big.height * scale + big.height + pad), 225)
    sheet.paste(big.resize((big.width * scale, big.height * scale), Image.NEAREST), (0, 0))
    sheet.paste(big, (0, big.height * scale + pad))
    sheet.save(path)


def emit(name, data):
    print()
    print('static const uint8_t %s[] = {' % name)
    for start in range(0, len(data), 20):
        print('\t' + ' '.join('%d,' % value for value in data[start:start + 20]))
    print('};')


def main():
    if '--png' in sys.argv:
        write_png(sys.argv[sys.argv.index('--png') + 1])
        return
    print('/* Fichier généré par tools/gen_pictures_hd.py - ne pas modifier à la main. */')
    print('#include "pictures_hd.h"')
    total = 0
    for model in MODELS:
        data = encode(rows_of_model(model))
        total += len(data)
        emit('picture_%s' % model[0].lower(), data)
    icons = 0
    for icon in ICONS:
        data = encode(rows_of_icon(icon))
        icons += len(data)
        emit('icon_%s' % icon[0].lower(), data)
    print()
    print('const uint8_t *const pictures_hd[PICTURE_COUNT] = {')
    for model in MODELS:
        print('\t[PICTURE_%s] = picture_%s,' % (model[0], model[0].lower()))
    print('};')
    print()
    print('const uint8_t *const menu_icons_hd[MENU_ICONS] = {')
    print('\t' + ' '.join('icon_%s,' % icon[0].lower() for icon in ICONS))
    print('};')
    sys.stderr.write('pictures_hd : %d octets de modèles, %d de touches de menu\n' % (total + 2 * len(MODELS),
                                                                                    icons + 2 * len(ICONS)))


if __name__ == '__main__':
    main()
