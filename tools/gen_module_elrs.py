#!/usr/bin/env python3
"""Génère le projet KiCad du module HF « ExpressLRS » pour la baie de la Royal evo / ROYALpro.

La carte prend la place du module HF Multiplex (connecteur 6 points à gauche, 3 points à droite) et porte un
récepteur GEPRC Nano ExpressLRS 2.4G PA100 flashé en émetteur, avec son alimentation 5 V. Tout est monté sous
la carte : connecteurs, module et composants CMS (choisis au catalogue d'assemblage JLCPCB). Le dessus est nu.

usage (dans cet ordre, voir hardware/module_elrs_geprc/README.md) :
    python3 tools/gen_module_elrs.py sch             -> schéma + projet
    <python de KiCad> tools/gen_module_elrs.py pcb   -> carte placée + fichier Specctra pour Freerouting
    <python de KiCad> tools/gen_module_elrs.py ses   -> reprise du routage, vias et plans de masse
    <python de KiCad> tools/gen_module_elrs.py jlc   -> nomenclature et fichier de placement JLCPCB
    <python de KiCad> tools/gen_module_elrs.py plans -> plans d'implantation (plans/index.html), voir gen_module_elrs_plans.py
ou, pour tout enchaîner : tools/build_module_elrs.sh

Les cotes et le brochage relevés sur la radio sont regroupés ci-dessous.
"""
import math, os, re, sys, uuid

HERE = os.path.dirname(os.path.abspath(__file__))
OUT_DIR = os.path.normpath(os.path.join(HERE, '..', 'hardware', 'module_elrs_geprc'))
NAME = 'module_elrs_geprc'
REV = '0.3'
DATE = '2026-12-07'
KICAD_SHARE = '/Applications/KiCad/KiCad.app/Contents/SharedSupport'
SYM_DIR = os.path.join(KICAD_SHARE, 'symbols')
FP_DIR = os.path.join(KICAD_SHARE, 'footprints')

# ======================================================================================
# Relevés du 06/12/2026 sur le module d'origine (vu de dessus, connecteurs dessous ; cotes en mm)
# ======================================================================================
ORIG_W, ORIG_H = 64.5, 40.5     # contour du module d'origine ; épaisseur 1,6 mm
BAY_PITCH = 2.54                # pas des deux connecteurs (celui du 3 points est supposé identique)
J1_X, J1_YO = 4.5, 14.0         # broche 1 (en haut) du 6 points : 4,5 du bord gauche, 14 du bord haut d'origine
BAY_DX = 58.0                   # entraxe entre les deux connecteurs
J2_YO = 18.5                    # broche du haut du 3 points : 18,5 du bord haut d'origine

# ======================================================================================
# Contour de la carte (v0.3). Le contour d'origine est surdimensionné : montage validé sur gabarit le 06/12/2026,
# la carte garde la largeur et la place des connecteurs, mais elle est rabotée en haut et en bas.
# À partir d'ici, toutes les cotes en y sont comptées depuis le bord haut de la carte rabotée.
# ======================================================================================
# Haut : il reste 4 mm entre le bord et l'axe des pastilles du module, pour la piste qui les contourne par le haut
# (T du module vers J4). Freerouting garde ses pistes loin du bord : en dessous de 3,75 mm, une piste de 0,5 mm
# n'y passait plus (essais du 06/12/2026). Bas : limité par les trous du collier, à tenir à l'écart de la LED D2.
TRIM_TOP, TRIM_BOTTOM = 9.0, 8.0           # ce qui est retiré en haut et en bas du contour d'origine
BOARD_W, BOARD_H = ORIG_W, ORIG_H - TRIM_TOP - TRIM_BOTTOM
CORNER_R = 1.0                  # rayon des coins (choix, pas un relevé)
J1_Y = J1_YO - TRIM_TOP
J2_X, J2_Y = J1_X + BAY_DX, J2_YO - TRIM_TOP

# Connecteur 6 points, de la broche 1 (en haut) à la broche 6 : (net, ce qui a été relevé)
BAY_J1 = [
    ('HF_TXD', 'série radio -> module (µC par une résistance)'),
    ('HF_EN', 'validation HF (µC + prise DIN)'),
    ('VBAT', '+ batterie après l\'interrupteur'),
    ('GND', 'masse'),
    ('HF_RXD', 'série module -> radio (1 kΩ + diode SOT23 à la masse)'),
    ('HF_ANT', 'fil vers l\'antenne d\'origine : non utilisé'),
]

# GEPRC Nano ExpressLRS 2.4G PA100 : 17 x 11 mm, 4 pastilles au pas de 2,54 sur un petit côté.
# Face étiquetée (ESP8285) contre la carte, prise UFL visible. Le câble d'antenne sort par le bas de la carte
# (par le haut il gênerait les manches) : pastilles en haut, prise UFL en bas. Vu de dessus à travers la carte,
# les pastilles se lisent R, T, 5V, G de gauche à droite et la prise UFL est en bas à gauche, du côté de R.
# Brochage et coin de la prise UFL contrôlés sur le module le 07/12/2026 (les photos laissaient croire au côté de G).
MODULE_PADS = [('GND', 'G'), ('+5V', '5V'), ('ELRS_TX', 'T'), ('ELRS_RX', 'R')]   # broches 1 à 4 de J3
MODULE_L, MODULE_W = 17.0, 11.0
MODULE_PAD_EDGE = 0.9           # axe des pastilles -> petit côté du module
MODULE_UFL = (1.5, 2.1)         # axe de la prise UFL -> grand côté (celui de R), -> petit côté opposé aux pastilles
MOD_X, MOD_Y = 55.3, 13.0 - TRIM_TOP   # pastille G (broche 1 de J3) dans la carte ; les trois autres à sa gauche
# deux trous de 3,2 mm pour le collier du câble d'antenne : près du bord bas, centrés sur la largeur de la carte
TIE_EDGE = 3.9                  # axe des trous -> bord bas (2,3 de matière sous les trous)
TIE_HOLES = [(BOARD_W / 2 - 3.7, BOARD_H - TIE_EDGE), (BOARD_W / 2 + 3.7, BOARD_H - TIE_EDGE)]


# ======================================================================================
# Petit lecteur d'expressions S
# ======================================================================================
_TOK = re.compile(r'"(?:\\.|[^"\\])*"|\(|\)|[^\s()]+')


def sx_parse(text):
    stack = [[]]
    for m in _TOK.finditer(text):
        t = m.group(0)
        if t == '(':
            stack.append([])
        elif t == ')':
            x = stack.pop()
            stack[-1].append(x)
        else:
            stack[-1].append(t)
    return stack[0]


def sx_dump(x):
    if isinstance(x, list):
        return '(' + ' '.join(sx_dump(i) for i in x) + ')'
    return x


def sx_find(node, name):
    return [c for c in node if isinstance(c, list) and c and c[0] == name]


def q(s):
    return '"%s"' % str(s).replace('\\', '\\\\').replace('"', '\\"').replace('\n', '\\n')


def unq(s):
    return s[1:-1] if s.startswith('"') else s


NS = uuid.UUID('7e1b2c5a-93d4-4b7e-8a10-0e1ec5a100e5')
_n = [0]


def uid(tag=''):
    _n[0] += 1
    return str(uuid.uuid5(NS, '%s-%d' % (tag, _n[0])))


def fixed_uid(tag):
    return str(uuid.uuid5(NS, 'fixed-' + tag))


# ======================================================================================
# Schéma
# ======================================================================================
FONT = '(effects (font (size 1.27 1.27))%s)'
_libs = {}


def lib_symbol(lib_id):
    """Renvoie (texte à insérer dans lib_symbols, {numéro: (x, y, angle)})."""
    lib, name = lib_id.split(':')
    if lib not in _libs:
        _libs[lib] = sx_parse(open(os.path.join(SYM_DIR, lib + '.kicad_sym')).read())[0]
    syms = {unq(s[1]): s for s in sx_find(_libs[lib], 'symbol')}
    s = syms[name]
    ext = sx_find(s, 'extends')
    if ext:
        parent = syms[unq(ext[0][1])]
        pname = unq(parent[1])
        body = [c for c in parent[2:] if not (isinstance(c, list) and c[0] in ('property', 'symbol'))]
        body += sx_find(s, 'property')
        for u in sx_find(parent, 'symbol'):
            body.append(['symbol', q(unq(u[1]).replace(pname, name, 1))] + u[2:])
        s = ['symbol', q(name)] + body
    pins = {}
    for u in sx_find(s, 'symbol'):
        for p in sx_find(u, 'pin'):
            at = sx_find(p, 'at')[0]
            pins[unq(sx_find(p, 'number')[0][1])] = (float(at[1]), float(at[2]), float(at[3]))
    out = ['symbol', q(lib_id)] + s[2:]
    return sx_dump(out), pins


def r2(v):
    return round(v + 0.0, 2)


class Sym:
    def __init__(self, x, y, rot, mirror, pins):
        self.x, self.y, self.rot, self.mirror, self.pins = x, y, rot, mirror, pins

    def pin(self, n):
        px, py, _ = self.pins[str(n)]
        if self.mirror:
            px = -px
        a = math.radians(self.rot)
        rx = px * math.cos(a) - py * math.sin(a)
        ry = px * math.sin(a) + py * math.cos(a)
        return (r2(self.x + rx), r2(self.y - ry))

    def out(self, n):
        """Direction (dx, dy) à l'écran en s'éloignant du corps."""
        ang = self.pins[str(n)][2]
        if self.mirror:
            ang = 180 - ang
        a = math.radians(ang + 180 + self.rot)
        return (int(round(math.cos(a))), int(round(-math.sin(a))))


class Sch:
    def __init__(self):
        self.libs, self.items, self.expected = {}, [], {}
        self.root = fixed_uid('root')
        self.npwr = 0
        self.symbols = {}

    def _lib(self, lib_id):
        if lib_id not in self.libs:
            self.libs[lib_id] = lib_symbol(lib_id)
        return self.libs[lib_id][1]

    def sym(self, lib_id, ref, value, x, y, rot=0, mirror=False, fp='', ref_at=None, val_at=None,
            hide_value=False, dnp=False, power=False, extra=None, bom=True):
        pins = self._lib(lib_id)
        s = Sym(x, y, rot, mirror, pins)
        vert = rot in (90, 270)
        tang = 90 if vert else 0     # texte horizontal à l'écran quel que soit le sens du symbole

        def prop(name, val, at, hide, just=''):
            if at is None:
                at = (0, 0, '')
            dx, dy, j = at
            j = j or just
            eff = FONT % ((' (justify %s)' % j if j else '') + (' (hide yes)' if hide else ''))
            return '(property %s %s (at %.2f %.2f %d) %s)' % (q(name), q(val), x + dx, y + dy, tang, eff)

        u = fixed_uid('sym-' + ref)
        o = ['(symbol (lib_id %s) (at %.2f %.2f %d)%s (unit 1) (exclude_from_sim no) (in_bom %s) (on_board %s) (dnp %s) (uuid %s)'
             % (q(lib_id), x, y, rot, ' (mirror y)' if mirror else '', 'no' if (power or not bom) else 'yes',
                'no' if power else 'yes', 'yes' if dnp else 'no', q(u))]
        o.append(prop('Reference', ref, ref_at or (0, -3.81, ''), power))
        o.append(prop('Value', value, val_at or (0, 3.81, ''), hide_value))
        o.append(prop('Footprint', fp, None, True))
        o.append(prop('Datasheet', '', None, True))
        o.append(prop('Description', '', None, True))
        for k, v in (extra or {}).items():
            o.append(prop(k, v, None, True))
        for n in pins:
            o.append('(pin %s (uuid %s))' % (q(n), q(uid(ref + n))))
        o.append('(instances (project %s (path %s (reference %s) (unit 1)))))' % (q(NAME), q('/' + self.root), q(ref)))
        self.items.append('\n'.join(o))
        if not power:
            self.symbols[ref] = (s, u)
        return s

    def wire(self, *pts):
        for a, b in zip(pts, pts[1:]):
            if a != b:
                self.items.append('(wire (pts (xy %.2f %.2f) (xy %.2f %.2f)) (stroke (width 0) (type default)) (uuid %s))'
                                  % (a[0], a[1], b[0], b[1], q(uid('w'))))

    def junction(self, p):
        self.items.append('(junction (at %.2f %.2f) (diameter 0) (color 0 0 0 0) (uuid %s))' % (p[0], p[1], q(uid('j'))))

    def nc(self, p):
        self.items.append('(no_connect (at %.2f %.2f) (uuid %s))' % (p[0], p[1], q(uid('nc'))))

    def label(self, name, p, d=(1, 0)):
        ang, just = {(1, 0): (0, 'left bottom'), (-1, 0): (180, 'right bottom'),
                     (0, -1): (90, 'left bottom'), (0, 1): (270, 'right bottom')}[d]
        self.items.append('(label %s (at %.2f %.2f %d) (effects (font (size 1.27 1.27)) (justify %s)) (uuid %s))'
                          % (q(name), p[0], p[1], ang, just, q(uid('l'))))

    def power(self, name, p, d):
        """Symbole d'alimentation en p, dessiné dans la direction d."""
        self.npwr += 1
        if name == 'GND':
            rot = {(0, 1): 0, (1, 0): 90, (0, -1): 180, (-1, 0): 270}[d]
        else:
            rot = {(0, -1): 0, (-1, 0): 90, (0, 1): 180, (1, 0): 270}[d]
        if d[0]:
            vat = (d[0] * 6.0, 0, '')
        else:
            vat = (0, d[1] * (4.4 if name == 'GND' else 4.2), '')
        self.sym('power:' + name, '#PWR%02d' % self.npwr, name, p[0], p[1], rot, val_at=vat, power=True,
                 hide_value=(name == 'GND'))

    def flag(self, p):
        self.npwr += 1
        self.sym('power:PWR_FLAG', '#FLG%02d' % self.npwr, 'PWR_FLAG', p[0], p[1], 0, val_at=(0, -5.0, ''), power=True)

    def net(self, s, pin, name, length=2.54):
        """Relie la broche au net par un court fil et une étiquette (ou un symbole d'alimentation)."""
        p, d = s.pin(pin), s.out(pin)
        e = (r2(p[0] + d[0] * length), r2(p[1] + d[1] * length))
        self.wire(p, e)
        self.at(e, name, d)

    def at(self, p, name, d):
        if name in ('GND', '+5V'):
            self.power(name, p, d)
        else:
            self.label(name, p, d)

    def text(self, t, x, y, size=1.27, bold=False):
        self.items.append('(text %s (exclude_from_sim no) (at %.2f %.2f 0) (effects (font (size %.2f %.2f)%s) (justify left top)) (uuid %s))'
                          % (q(t), x, y, size, size, ' (bold yes)' if bold else '', q(uid('t'))))

    def rect(self, x1, y1, x2, y2, title):
        self.items.append('(rectangle (start %.2f %.2f) (end %.2f %.2f) (stroke (width 0) (type dash)) (fill (type none)) (uuid %s))'
                          % (x1, y1, x2, y2, q(uid('r'))))
        self.text(title, x1 + 1.5, y1 + 1.5, 2.0, True)

    def write(self, path):
        out = ['(kicad_sch (version 20250114) (generator "eeschema") (generator_version "9.0") (uuid %s) (paper "A3")' % q(self.root),
               '(title_block (title "Module HF ExpressLRS pour baie Multiplex Royal evo / ROYALpro") (date "%s") (rev "%s")'
               ' (company "OpenRoyal")'
               ' (comment 1 "GEPRC Nano ExpressLRS 2.4G PA100 (flashé en émetteur) + abaisseur 5 V")'
               ' (comment 2 "Cotes et brochage de la baie relevés le 06/12/2026 ; assemblage CMS JLCPCB"))' % (DATE, REV),
               '(lib_symbols', '\n'.join(v[0] for v in self.libs.values()), ')',
               '\n'.join(self.items),
               '(sheet_instances (path "/" (page "1")))', '(embedded_fonts no))']
        with open(path, 'w') as f:
            f.write('\n'.join(out) + '\n')


FP = {
    'R': 'Resistor_SMD:R_0603_1608Metric',
    'C06': 'Capacitor_SMD:C_0603_1608Metric',
    'C08': 'Capacitor_SMD:C_0805_2012Metric',
    'L': 'Inductor_SMD:L_Changjiang_FNR4030S',
    'D': 'Diode_SMD:D_SOD-123',
    'F': 'Fuse:Fuse_1206_3216Metric',
    'LED': 'LED_SMD:LED_0805_2012Metric',
    'U': 'Package_TO_SOT_SMD:TSOT-23-6',
    'JPO': 'Jumper:SolderJumper-2_P1.3mm_Open_RoundedPad1.0x1.5mm',
    'JP3': 'Jumper:SolderJumper-3_P1.3mm_Bridged12_RoundedPad1.0x1.5mm',
    'S6': 'Connector_PinSocket_2.54mm:PinSocket_1x06_P2.54mm_Vertical',
    'S3': 'Connector_PinSocket_2.54mm:PinSocket_1x03_P2.54mm_Vertical',
    'H4': 'Connector_PinHeader_2.54mm:PinHeader_1x04_P2.54mm_Vertical',
    'H3': 'Connector_PinHeader_2.54mm:PinHeader_1x03_P2.54mm_Vertical',
    'HOLE': 'MountingHole:MountingHole_3.2mm_M3',
}
# Références du catalogue d'assemblage JLCPCB (code LCSC), contrôlées le 06/12/2026 : type et stock.
# « basic » : sans frais de mise en place ; « extended » : 3 $ par référence.
LCSC = {
    '470': 'C23179', '1k': 'C21190', '10k': 'C25804', '100k': 'C25803',   # 0603 1 %, basic
    '100nF 50V': 'C14663',          # 0603 X7R, basic
    '10µF 25V': 'C15850',           # 0805 X5R, basic
    '22µF 25V': 'C45783',           # 0805 X5R, basic
    'B5819W': 'C8598',              # Schottky 40 V 1 A SOD-123, basic
    'verte': 'C2297',               # KT-0805G, basic
    'AP63205WU': 'C2071056',        # AP63205WU-7, TSOT-26, extended
    '6,8µH 1,7A': 'C167876',        # FNR4030S6R8MT, 4 x 4 x 3 mm blindée, extended
    '0,75A 16V': 'C883128',         # BSMD1206-075-16V, fusible réarmable 1206, extended
}
LCSC_EXTENDED = {'C2071056', 'C167876', 'C883128'}
RIGHT, LEFT, UP, DOWN = (1, 0), (-1, 0), (0, -1), (0, 1)
V_REF, V_VAL = (2.3, -1.27, 'left'), (2.3, 1.27, 'left')      # composant vertical : textes à droite
H_REF, H_VAL = (0, -2.3, ''), (0, 2.5, '')                    # composant horizontal : textes dessus / dessous


def gen_sch():
    S = Sch()

    def part(lib_id, ref, value, x, y, rot=0, fp='', **kw):
        """Composant monté par JLCPCB : ajoute le champ LCSC d'après sa valeur."""
        return S.sym(lib_id, ref, value, x, y, rot, fp=fp, extra={'LCSC': LCSC[value]}, **kw)

    # ------------------------------------------------------------------ A. baie Multiplex
    S.rect(15.24, 33.02, 139.7, 111.76, 'A. Baie HF Multiplex (supports femelles sous la carte)')
    j1 = S.sym('Connector_Generic:Conn_01x06', 'J1', 'Baie 6 br.', 35.56, 55.88, mirror=True, fp=FP['S6'],
               ref_at=(-1.27, -10.16, ''), val_at=(-1.27, 10.8, ''))
    for k, (net, note) in enumerate(BAY_J1):
        S.net(j1, k + 1, net, 5.08)
        S.text('%d : %s' % (k + 1, note), 58.42, j1.pin(k + 1)[1] - 1.0)
    S.text('Broche 1 en haut, carte vue de dessus. Relevé du 06/12/2026 ; les broches du\n'
           'microcontrôleur sont à recompter (voir README) : sans effet sur cette carte.', 20.32, 68.58)

    j2 = S.sym('Connector_Generic:Conn_01x03', 'J2', 'Baie 3 br.', 35.56, 88.9, mirror=True, fp=FP['S3'],
               ref_at=(-1.27, -6.35, ''), val_at=(-1.27, 6.9, ''))
    xb = 45.72
    for n in (1, 2, 3):
        S.wire(j2.pin(n), (xb, j2.pin(n)[1]))
    S.wire((xb, j2.pin(1)[1]), (xb, j2.pin(3)[1]))
    S.junction((xb, j2.pin(2)[1]))
    S.wire((xb, j2.pin(2)[1]), (xb + 5.08, j2.pin(2)[1]))
    S.power('GND', (xb + 5.08, j2.pin(2)[1]), RIGHT)
    S.text('Les trois broches sont à la masse sur la carte mère :\nmaintien mécanique et seconde liaison de masse.', 58.42, 86.6)

    jp3 = S.sym('Jumper:SolderJumper_2_Open', 'JP3', 'ouvert', 43.18, 104.14, fp=FP['JPO'], ref_at=(0, -2.4, ''),
                hide_value=True, bom=False)
    S.net(jp3, 1, 'HF_ANT')
    S.net(jp3, 2, 'GND')
    S.text('JP3 (ouvert) : met la broche 6 à la masse si un essai\nmontre que c\'est utile. Sans objet en 2,4 GHz.', 58.42, 102.4)

    # ------------------------------------------------------------------ B. alimentation
    bx = 45.72
    S.rect(144.78, 33.02, 312.42, 111.76, 'B. Alimentation 5 V (abaisseur, 6 à 9 V en entrée)')
    Y = 50.8
    f1 = part('Device:Polyfuse', 'F1', '0,75A 16V', bx + 113.03, Y, 90, fp=FP['F'], ref_at=H_REF, val_at=H_VAL)
    d1 = part('Device:D_Schottky', 'D1', 'B5819W', bx + 125.73, Y, 180, fp=FP['D'], ref_at=H_REF, val_at=H_VAL)
    u1 = part('Regulator_Switching:AP63205WU', 'U1', 'AP63205WU', bx + 172.72, 53.34, fp=FP['U'],
              ref_at=(-5.08, -8.9, ''), val_at=(3.81, -8.9, ''))
    c1 = part('Device:C', 'C1', '10µF 25V', bx + 134.62, 58.42, fp=FP['C08'], ref_at=V_REF, val_at=V_VAL)
    c2 = part('Device:C', 'C2', '100nF 50V', bx + 149.86, 58.42, fp=FP['C06'], ref_at=V_REF, val_at=V_VAL)
    start = (bx + 104.14, Y)
    S.label('VBAT', start, LEFT)
    S.wire(start, f1.pin(1))
    S.wire(f1.pin(2), d1.pin(2))
    xs = [d1.pin(1)[0], bx + 134.62, bx + 142.24, bx + 149.86, bx + 157.48, u1.pin(3)[0]]
    S.wire(*[(x, Y) for x in xs])
    S.label('VIN', (bx + 142.24, Y), UP)
    for c in (c1, c2):
        S.wire((c.x, Y), c.pin(1))
        S.junction((c.x, Y))
        S.net(c, 2, 'GND')
    S.flag((bx + 157.48, Y))
    S.net(u1, 2, 'BUCK_EN')
    S.net(u1, 4, 'GND')
    gf = (bx + 109.22, 60.96)
    S.flag(gf)
    S.wire(gf, (gf[0], gf[1] + 2.54))
    S.power('GND', (gf[0], gf[1] + 2.54), DOWN)
    # sortie
    c3 = part('Device:C', 'C3', '100nF 50V', bx + 191.77, 53.34, 90, fp=FP['C06'], ref_at=(0, 5.6, ''), val_at=(0, 7.7, ''))
    l1 = part('Device:L', 'L1', '6,8µH 1,7A', bx + 201.93, Y, 90, fp=FP['L'], ref_at=H_REF, val_at=(0, 2.0, ''))
    S.wire(u1.pin(5), (bx + 195.58, Y), l1.pin(1))
    S.wire(u1.pin(6), c3.pin(1))
    S.wire(c3.pin(2), (bx + 195.58, Y))
    S.junction((bx + 195.58, Y))
    S.net(u1, 1, '+5V')
    c4 = part('Device:C', 'C4', '22µF 25V', bx + 210.82, 58.42, fp=FP['C08'], ref_at=V_REF, val_at=V_VAL)
    c5 = part('Device:C', 'C5', '22µF 25V', bx + 226.06, 58.42, fp=FP['C08'], ref_at=V_REF, val_at=V_VAL)
    r6 = part('Device:R', 'R6', '1k', bx + 246.38, 58.42, fp=FP['R'], ref_at=V_REF, val_at=V_VAL)
    d2 = part('Device:LED', 'D2', 'verte', bx + 246.38, 67.31, 90, fp=FP['LED'], ref_at=(5.0, -1.27, ''), val_at=(5.6, 1.27, ''))
    xs = [l1.pin(2)[0], c4.x, c5.x, bx + 238.76, r6.x, bx + 252.73]
    S.wire(*[(x, Y) for x in xs])
    for c in (c4, c5):
        S.wire((c.x, Y), c.pin(1))
        S.junction((c.x, Y))
        S.net(c, 2, 'GND')
    S.flag((bx + 238.76, Y))
    S.wire((r6.x, Y), r6.pin(1))
    S.junction((r6.x, Y))
    S.wire(r6.pin(2), d2.pin(2))
    S.net(d2, 1, 'GND')
    S.power('+5V', (bx + 252.73, Y), RIGHT)
    S.text('AP63205 : 5 V fixe, 2 A, 1,1 MHz. Inductance et condensateurs :\nvaleurs type de la fiche Diodes Inc. pour 5 V en sortie.', bx + 165.1, 74.93)

    # validation du 5 V
    ye = 88.9
    r3 = part('Device:R', 'R3', '10k', bx + 125.73, ye, 90, fp=FP['R'], ref_at=H_REF, val_at=H_VAL)
    jp1 = S.sym('Jumper:SolderJumper_3_Bridged12', 'JP1', '1-2', bx + 139.7, ye, fp=FP['JP3'],
                ref_at=(0, -3.3, ''), hide_value=True, bom=False)
    r5 = part('Device:R', 'R5', '100k', bx + 153.67, ye, 90, fp=FP['R'], ref_at=H_REF, val_at=H_VAL)
    r4 = part('Device:R', 'R4', '100k', bx + 139.7, 101.6, fp=FP['R'], ref_at=V_REF, val_at=V_VAL)
    S.net(r3, 1, 'HF_EN')
    S.wire(r3.pin(2), jp1.pin(1))
    S.wire(jp1.pin(3), r5.pin(1))
    S.net(r5, 2, 'VIN')
    node = (bx + 139.7, 95.25)
    S.wire(jp1.pin(2), node, r4.pin(1))
    S.wire(node, (bx + 144.78, 95.25))
    S.junction(node)
    S.label('BUCK_EN', (bx + 144.78, 95.25), RIGHT)
    S.net(r4, 2, 'GND')
    S.text('JP1 : 1-2 (d\'origine) = 5 V commandé par la broche 2 de la baie (haut = HF en marche) ;\n'
           '2-3 = 5 V présent dès que la radio est allumée (essais sur table).', bx + 165.1, 86.36)

    # ------------------------------------------------------------------ C. module + liaison série
    S.rect(144.78, 116.84, 312.42, 177.8, 'C. Module GEPRC Nano ExpressLRS 2.4G PA100 et liaison série CRSF')
    cx = bx + 120.65
    r1 = part('Device:R', 'R1', '470', cx, 132.08, 90, fp=FP['R'], ref_at=H_REF, val_at=H_VAL)
    S.net(r1, 1, 'HF_TXD')
    S.net(r1, 2, 'ELRS_RX')
    r2 = part('Device:R', 'R2', '470', cx, 144.78, 90, fp=FP['R'], ref_at=H_REF, val_at=H_VAL)
    S.net(r2, 1, 'ELRS_TX')
    S.net(r2, 2, 'HF_RXD')
    S.text('Retour direct, sans inverseur : sur la carte mère, la broche 5 va au\n'
           'microcontrôleur par 1 kΩ, avec une diode de protection (SOT23) vers la\n'
           'masse. Relevé du 06/12/2026.', cx - 12.7, 152.4)

    j3 = S.sym('Connector_Generic:Conn_01x04', 'J3', 'GEPRC Nano PA100', bx + 215.9, 137.16, fp=FP['H4'],
               ref_at=(1.27, -7.6, ''), val_at=(1.27, 8.3, ''))
    for i, (net, _name) in enumerate(MODULE_PADS):
        S.net(j3, i + 1, net, 12.7 if net in ('GND', '+5V') else 2.54)
    S.text('Pastilles du récepteur : G, 5V, T, R\n(sérigraphie de la face ESP8285).\nModule sous la carte, cette face\ncontre la carte, prise UFL visible.', bx + 221.0, 131.0)
    c6 = part('Device:C', 'C6', '22µF 25V', bx + 165.1, 139.7, fp=FP['C08'], ref_at=V_REF, val_at=V_VAL)
    c7 = part('Device:C', 'C7', '100nF 50V', bx + 180.34, 139.7, fp=FP['C06'], ref_at=V_REF, val_at=V_VAL)
    for c in (c6, c7):
        S.net(c, 1, '+5V')
        S.net(c, 2, 'GND')
    j4 = S.sym('Connector_Generic:Conn_01x03', 'J4', 'UART service', bx + 215.9, 162.56, fp=FP['H3'], dnp=True,
               ref_at=(1.27, -5.1, ''), val_at=(1.27, 5.8, ''))
    S.net(j4, 1, 'GND', 12.7)
    S.net(j4, 2, 'ELRS_RX')
    S.net(j4, 3, 'ELRS_TX')
    S.text('Non monté : accès direct aux\npastilles R et T (adaptateur\nUSB-série, analyseur logique).', bx + 221.0, 159.0)

    # ------------------------------------------------------------------ D. mécanique
    S.rect(15.24, 116.84, 139.7, 144.78, 'D. Mécanique')
    for i in (0, 1):
        S.sym('Mechanical:MountingHole', 'H%d' % (i + 1), 'collier', 30.48 + 20.32 * i, 132.08, fp=FP['HOLE'],
              ref_at=(0, -5.0, ''), val_at=(0, 4.6, ''), bom=False)
    S.text('Deux trous de 3,2 mm pour le collier qui\nmaintient le câble d\'antenne (UFL) sur la carte.', 71.12, 129.54)

    # ------------------------------------------------------------------ notes
    S.text(
        'Principe\n'
        '- La carte remplace le module HF Multiplex : J1 (6 points) et J2 (3 points) s\'enfichent sur les broches\n'
        '  de la carte mère. Contour %s x %s mm (celui d\'origine, 64,5 x 40,5, raboté en haut et en bas), 1,6 mm.\n'
        % (('%g' % BOARD_W).replace('.', ','), ('%g' % BOARD_H).replace('.', ',')) +
        '- Le récepteur GEPRC (ESP8285 + SX1281, 100 mW), flashé en émetteur ExpressLRS, est soudé par une\n'
        '  barrette 4 points (J3). Il parle CRSF en 3,3 V, non inversé, sur R et T.\n'
        '- Alimentation : + batterie commuté (broche 3) -> fusible réarmable -> diode -> abaisseur 5 V.\n'
        '- Tout est sous la carte : connecteurs, module et composants CMS. Les CMS sont montés par JLCPCB\n'
        '  (champ LCSC) ; J1 à J4 et le module sont soudés à la main, par le dessus. JP1 et JP3 sont des ponts\n'
        '  de soudure, sans composant. Le câble d\'antenne sort par le bas de la carte.\n\n'
        'Voir hardware/module_elrs_geprc/README.md.',
        15.24, 152.4, 1.5)

    os.makedirs(OUT_DIR, exist_ok=True)
    S.write(os.path.join(OUT_DIR, NAME + '.kicad_sch'))
    with open(os.path.join(OUT_DIR, NAME + '.kicad_pro'), 'w') as f:
        f.write(PROJECT_JSON)
    print('schéma :', len(S.symbols), 'composants')


def _netclass(name, width, priority):
    return '''      {
        "name": "%s",
        "clearance": 0.2,
        "track_width": %s,
        "via_diameter": 0.8,
        "via_drill": 0.4,
        "bus_width": 12,
        "wire_width": 6,
        "diff_pair_gap": 0.25,
        "diff_pair_via_gap": 0.25,
        "diff_pair_width": 0.2,
        "line_style": 0,
        "microvia_diameter": 0.3,
        "microvia_drill": 0.1,
        "pcb_color": "rgba(0, 0, 0, 0.000)",
        "schematic_color": "rgba(0, 0, 0, 0.000)",
        "priority": %d
      }''' % (name, width, priority)


POWER_NETS = ['/VBAT', '/VIN', '+5V', 'GND', 'Net-(D1-A)', 'Net-(U1-SW)']

# Règles : capacités standard de JLCPCB (2 couches, 1,6 mm), prises avec de la marge.
PROJECT_JSON = '''{
  "board": {
    "design_settings": {
      "rules": {
        "min_clearance": 0.2,
        "min_copper_edge_clearance": 0.3,
        "min_hole_clearance": 0.25,
        "min_hole_to_hole": 0.5,
        "min_through_hole_diameter": 0.3,
        "min_track_width": 0.2,
        "min_via_annular_width": 0.15,
        "min_via_diameter": 0.6
      },
      "track_widths": [0.0, 0.3, 0.5, 0.8],
      "via_dimensions": [{"diameter": 0.0, "drill": 0.0}, {"diameter": 0.8, "drill": 0.4}]
    }
  },
  "meta": {
    "filename": "%s.kicad_pro",
    "version": 3
  },
  "net_settings": {
    "classes": [
%s,
%s
    ],
    "meta": {"version": 4},
    "net_colors": null,
    "netclass_assignments": null,
    "netclass_patterns": [
%s
    ]
  },
  "schematic": {
    "legacy_lib_dir": "",
    "legacy_lib_list": []
  },
  "sheets": [],
  "text_variables": {}
}
''' % (NAME, _netclass('Default', 0.3, 2147483647), _netclass('Puissance', 0.5, 0),
       ',\n'.join('      {"netclass": "Puissance", "pattern": "%s"}' % n for n in POWER_NETS))

if __name__ == '__main__':
    cmd = sys.argv[1] if len(sys.argv) > 1 else 'sch'
    if cmd == 'sch':
        gen_sch()
    else:
        sys.path.insert(0, HERE)
        if cmd == 'plans':
            import gen_module_elrs_plans as P
        else:
            import gen_module_elrs_pcb as P
        getattr(P, cmd)()
