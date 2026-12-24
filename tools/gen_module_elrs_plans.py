"""Plans d'implantation du module HF ExpressLRS : page HTML et planches SVG, sur le modèle de ceux de l'écran.

À lancer avec le Python fourni par KiCad (module pcbnew), une fois la carte routée :
    <python de KiCad> tools/gen_module_elrs.py plans
Sorties : hardware/module_elrs_geprc/plans/index.html, plans/*.svg et plans/gabarit_1-1.pdf (feuille A4 à
l'échelle 1, à imprimer à 100 % ; la conversion en PDF demande rsvg-convert, les deux tracés KiCad demandent kicad-cli)

Rien n'est saisi deux fois : les cotes viennent de gen_module_elrs.py (relevés) et de gen_module_elrs_pcb.py
(placement) ; les emprises, les pastilles, les pistes et les vias sont lus dans la carte routée. Seules les
hauteurs (HAUT ci-dessous) et le trajet du câble d'antenne (COAX) sont propres à ce script.

Repère : mm, origine au coin haut gauche de la carte vue de dessus, x vers la droite, y vers le bas.
La vue de dessous est le miroir : x_dessous = 64,5 - x.
"""
import math, os, re, shutil, subprocess, time
import pcbnew
from pcbnew import VECTOR2I, ToMM

import gen_module_elrs as G
import gen_module_elrs_pcb as B
import logo_electrocrea as LOGO

OUT = os.path.join(G.OUT_DIR, 'plans')
RELEVE = '06/12/2026'                    # date du relevé de la baie
W, H, P, R = G.BOARD_W, G.BOARD_H, G.BAY_PITCH, G.CORNER_R
J1X, J1Y, J2X, J2Y = B.J1X, B.J1Y, B.J2X, B.J2Y
MX, MY, CX = B.MX, B.MY, B.CX
MOD = (B.MOD_X1, B.MOD_Y1, B.MOD_X2, B.MOD_Y2)
UFL = B.UFL
TIE = G.TIE_HOLES
TIE_X, TIE_Y = B.TIE_X, B.TIE_Y
TRIM, HO = G.TRIM_TOP, G.ORIG_H          # rabot du haut, hauteur du contour d'origine
TIE_D = 3.2
J1_LAB = ['TXD', 'EN', 'BAT', 'GND', 'RXD', 'ANT']

# Hauteurs (mm). src : doc = fiche ou dimension normalisée du composant, hyp = hypothèse à contrôler
HAUT = {
    'PCB_T': (1.6, 'mes', 'épaisseur de la carte (standard, donnée avec le relevé)'),
    'SOCK_H': (8.5, 'doc', 'supports 2,54 de J1 et J2 : hauteur du corps'),
    'SOCK_TAIL': (3.0, 'doc', 'supports : longueur des queues (1,4 au-dessus de la carte)'),
    'HDR_BODY': (2.54, 'doc', 'barrette 2,54 du module : hauteur du corps'),
    'HDR_SHORT': (3.0, 'doc', 'barrette du module : queue courte'),
    'HDR_LONG': (6.1, 'doc', 'barrette du module : queue longue'),
    'MOD_T': (1.0, 'hyp', 'module GEPRC : épaisseur de sa carte'),
    'MOD_UNDER': (2.5, 'hyp', 'module GEPRC : composants, prise UFL et fiche du cordon, côté carte mère'),
    'L1_H': (3.0, 'doc', 'inductance L1 (FNR4030S) : hauteur'),
    'SMD_H': (1.5, 'doc', 'autres composants CMS : hauteur au plus (0805, SOD-123, SOT-23)'),
    'COAX_D': (1.13, 'hyp', 'cordon UFL : diamètre du câble'),
    'COAX_R': (5.0, 'hyp', 'cordon UFL : rayon de courbure retenu pour dessiner son trajet'),
}
HT = {k: v[0] for k, v in HAUT.items()}
Z_MOD = HT['HDR_BODY'] + HT['MOD_T'] + HT['MOD_UNDER']          # point le plus bas du module, sous la carte
TAIL = HT['SOCK_TAIL'] - HT['PCB_T']
# hauteur nominale des boîtiers CMS, pour l'élévation (empreinte -> mm)
SMD_Z = [(r'^R_0603', 0.55), (r'^C_0603', 0.9), (r'^C_0805', 1.35), (r'^D_SOD-123', 1.25), (r'^Fuse_1206', 1.1),
         (r'^LED_0805', 0.9), (r'^TSOT-23', 1.0), (r'^SOT-23', 1.1), (r'^L_', HT['L1_H'])]

# Câble d'antenne sous la carte, en deux courbes de Bézier : de la prise UFL il file vers la gauche, entre la LED D2
# et les trous du collier, puis tourne d'un quart de cercle pour passer entre les deux trous et sortir par le bas
COAX_R = HT['COAX_R']
COAX_Y = TIE_Y - 2.6
COAX_D3 = (UFL[0] - TIE_X - COAX_R) / 3
COAX = [[UFL, (UFL[0] - COAX_D3, UFL[1]), (TIE_X + COAX_R + COAX_D3, COAX_Y), (TIE_X + COAX_R, COAX_Y)],
        [(TIE_X + COAX_R, COAX_Y), (TIE_X + COAX_R * 0.4477, COAX_Y), (TIE_X, COAX_Y + COAX_R * 0.4477), (TIE_X, COAX_Y + COAX_R)]]

# Rôle de chaque composant, pour les couleurs de la planche 2
ROLE = {'pwr': ['F1', 'D1', 'U1', 'L1', 'C1', 'C2', 'C3', 'C4', 'C5', 'C6', 'C7', 'R6', 'D2'],
        'ena': ['R3', 'R4', 'R5'], 'ser': ['R1', 'R2']}
ROLE_OF = {ref: role for role, refs in ROLE.items() for ref in refs}
POLAR = {'D1': '1', 'D2': '1', 'U1': '1'}        # pastille repérée d'un point (broche 1, cathode)


def nb(v, nd=2):
    """Nombre à la française, sans zéros inutiles."""
    s = '%.*f' % (nd, v)
    if '.' in s:
        s = s.rstrip('0').rstrip('.')
    return '0' if s in ('-0', '') else s.replace('.', ',')


def esc(s):
    return str(s).replace('&', '&amp;').replace('<', '&lt;').replace('>', '&gt;')


def net(name):
    return name[1:] if name.startswith('/') else name


# ---------------------------------------------------------------- lecture de la carte
class Data:
    pass


def box_mm(bb):
    x0, y0 = B.xy(VECTOR2I(bb.GetLeft(), bb.GetTop()))
    x1, y1 = B.xy(VECTOR2I(bb.GetRight(), bb.GetBottom()))
    return (x0, y0, x1, y1)


def load():
    b = pcbnew.LoadBoard(B.PCB)
    d = Data()
    d.fps = {}
    for fp in b.GetFootprints():
        pads = [dict(num=p.GetNumber(), net=net(p.GetNetname()), at=B.xy(p.GetPosition()),
                     box=box_mm(p.GetBoundingBox()), hole=p.HasHole()) for p in fp.Pads()]
        d.fps[fp.GetReference()] = dict(
            box=box_mm(fp.GetCourtyard(pcbnew.B_CrtYd if fp.IsFlipped() else pcbnew.F_CrtYd).BBox()),
            pads=pads, value=fp.GetValue(), name=str(fp.GetFPID().GetLibItemName()), dnp=fp.IsDNP(),
            flipped=fp.IsFlipped(), at=B.xy(fp.GetPosition()))
    d.tracks, d.vias = [], []
    for t in b.GetTracks():
        if t.GetClass() == 'PCB_VIA':
            d.vias.append((B.xy(t.GetPosition()), net(t.GetNetname())))
        else:
            d.tracks.append((B.xy(t.GetStart()), B.xy(t.GetEnd()), ToMM(t.GetWidth()), net(t.GetNetname()),
                             b.GetLayerName(t.GetLayer())))
    d.planes = {}
    for z in b.Zones():
        if not z.GetIsRuleArea():
            z.CalculateFilledArea()
            d.planes[b.GetLayerName(z.GetLayer())] = (z.GetFilledArea() / 1e12,
                                                      z.GetFilledPolysList(z.GetLayer()).OutlineCount())
    comps, _nets = B.read_netlist()
    d.lcsc = {ref: c['lcsc'] for ref, c in comps.items()}
    d.pcb_time = os.path.getmtime(B.PCB)
    return d


def pad(d, ref, num):
    return next(p for p in d.fps[ref]['pads'] if p['num'] == str(num))


def reports():
    """Résultats de l'ERC et du DRC, lus dans les rapports de build/ : (texte, tout à zéro, date du DRC)."""
    bdir = os.path.join(G.OUT_DIR, 'build')
    try:
        erc = open(os.path.join(bdir, 'erc.rpt')).read()
        drc_path = os.path.join(bdir, 'drc.rpt')
        drc = open(drc_path).read()
    except OSError:
        return None
    e = re.search(r'ERC messages: (\d+)\s+Errors (\d+)\s+Warnings (\d+)', erc)
    v = [re.search(pat, drc) for pat in (r'Found (\d+) DRC violations', r'Found (\d+) unconnected pads',
                                         r'Found (\d+) Footprint errors')]
    if not e or not all(v):
        return None
    n = [int(e.group(2)), int(e.group(3))] + [int(m.group(1)) for m in v]
    txt = ('ERC : %d erreur, %d avertissement ; DRC : %d violation, %d pastille non reliée, %d écart avec le schéma'
           % tuple(n))
    return txt, not any(n), os.path.getmtime(drc_path)


# ---------------------------------------------------------------- géométrie
def coax_points(n=80):
    pts = []
    for p0, p1, p2, p3 in COAX:
        for i in range(n + 1):
            t = i / n
            u = 1 - t
            pts.append(tuple(u ** 3 * p0[k] + 3 * u * u * t * p1[k] + 3 * u * t * t * p2[k] + t ** 3 * p3[k] for k in (0, 1)))
    pts.append((TIE_X, H))
    return pts


def overlap(a, b):
    return a[0] < b[2] and b[0] < a[2] and a[1] < b[3] and b[1] < a[3]


def smd(d):
    """Références des composants CMS (ni connecteur, ni trou, ni pont)."""
    return sorted(r for r in d.fps if r[0] not in 'JH' and not r.startswith('JP'))


def checks(d):
    out = []

    def chk(ok, txt):
        out.append(('OK' if ok else 'À VOIR', txt))

    e = W - J2X
    chk(e - P / 2 >= 0.5, 'J2 à %s du bord droit (64,5 − 4,5 − 58) : il reste %s entre le corps du support et le bord'
        % (nb(e), nb(e - P / 2)))
    chk(MOD[0] > 0 and MOD[2] < W and MOD[1] > 0 and MOD[3] < H,
        'module dans la carte : x de %s à %s, y de %s à %s ; %s du bord bas, %s du bord droit'
        % (nb(MOD[0]), nb(MOD[2]), nb(MOD[1]), nb(MOD[3]), nb(H - MOD[3]), nb(W - MOD[2])))
    g2, g4 = d.fps['J2']['box'][0] - MOD[2], MOD[0] - d.fps['J4']['box'][2]
    chk(g2 >= 1.0 and g4 >= 0.5, 'emprise du module à %s de celle de J2 et à %s de celle de J4' % (nb(g2), nb(g4)))
    marg = {r: (fp['box'][1], H - fp['box'][3]) for r, fp in d.fps.items() if r[0] != 'H'}
    rt, rb = min(marg, key=lambda r: marg[r][0]), min(marg, key=lambda r: marg[r][1])
    chk(marg[rt][0] >= 1.0 and marg[rb][1] >= 1.0,
        'carte rabotée de %s en haut et de %s en bas (%s × %s) : au plus près, l\'emprise de %s reste à %s du bord haut '
        'et celle de %s à %s du bord bas' % (nb(TRIM), nb(G.TRIM_BOTTOM), nb(W), nb(H), rt, nb(marg[rt][0]), rb, nb(marg[rb][1])))
    under = [r for r in sorted(d.fps) if r != 'J3' and r[0] != 'H' and overlap(d.fps[r]['box'], MOD)]
    chk(not under, 'aucun composant dans l\'emprise du module' if not under
        else 'composants dans l\'emprise du module : ' + ', '.join(under))
    wall, bridge = H - TIE_Y - TIE_D / 2, TIE[1][0] - TIE[0][0] - TIE_D
    chk(abs(TIE_X - W / 2) < 0.01 and wall >= 2.0 and bridge >= 3.0,
        'trous du collier centrés (axe à %s = 64,5 / 2) ; %s de matière jusqu\'au bord bas, %s entre les deux trous'
        % (nb(TIE_X), nb(wall), nb(bridge)))
    pts = coax_points()
    hit = [r for r in sorted(d.fps) if r != 'J3' and r[0] != 'H'
           and any(d.fps[r]['box'][0] <= x <= d.fps[r]['box'][2] and d.fps[r]['box'][1] <= y <= d.fps[r]['box'][3]
                   for x, y in pts if not (MOD[0] <= x <= MOD[2] and MOD[1] <= y <= MOD[3]))]
    length = sum(math.hypot(b[0] - a[0], b[1] - a[1]) for a, b in zip(pts, pts[1:]))
    chk(not hit, 'câble d\'antenne : %s en ligne droite de la prise UFL au collier, environ %s de câble sous la carte'
        % (nb(math.hypot(UFL[0] - TIE_X, UFL[1] - TIE_Y), 0), nb(length, 0))
        + (' ; aucun composant sur le trajet' if not hit else ' ; passe sur ' + ', '.join(hit)))
    layers = sorted(set(t[4] for t in d.tracks))
    chk(all(fp['flipped'] for fp in d.fps.values()) and layers == ['B.Cu'] and all(v[1] == 'GND' for v in d.vias),
        '%d empreintes, toutes dessous ; %d segments de piste, tous sur le dessous ; %d vias, tous de masse'
        % (len(d.fps), len(d.tracks), len(d.vias)))
    area = W * H - (4 - math.pi) * R * R
    (ft, nt), (fb, _nb) = d.planes['F.Cu'], d.planes['B.Cu']
    chk(ft / area >= 0.9 and nt == 1, 'plans de masse : %d %% de la surface dessus (%s, aucune piste), %d %% dessous'
        % (round(100 * ft / area), 'd\'un seul tenant' if nt == 1 else '%d morceaux' % nt, round(100 * fb / area)))
    rep = reports()
    if rep is None:
        chk(False, 'rapports ERC et DRC absents de build/ : relancer tools/build_module_elrs.sh')
    else:
        txt, clean, when = rep
        fresh = when >= d.pcb_time - 1
        chk(clean and fresh, txt + ' (rapport du %s)' % time.strftime('%d/%m/%Y', time.localtime(when))
            + ('' if fresh else ' — antérieur à la carte : relancer le DRC'))
    chk(Z_MOD <= HT['SOCK_H'], 'module (≈ %s sous la carte) moins haut que les supports (%s) : ≈ %s de garde, '
        'pour une épaisseur de module supposée' % (nb(Z_MOD, 1), nb(HT['SOCK_H']), nb(HT['SOCK_H'] - Z_MOD, 1)))
    chk(False, 'pas du connecteur 3 points non relevé : supposé de 2,54 comme celui du 6 points')
    chk(False, 'place libre dans la baie non relevée : la comparer aux hauteurs de la planche 3 (supports %s ; '
        'module ≈ %s ; L1 %s ; %s de queues de soudure au-dessus)'
        % (nb(HT['SOCK_H']), nb(Z_MOD, 0), nb(HT['L1_H']), nb(TAIL)))
    chk(False, 'contacts de la carte mère : les supports prévus acceptent des broches carrées de 0,64, pas des lames plates')
    return out


# ---------------------------------------------------------------- dessin SVG (mêmes conventions que l'écran)
CSS = """
.ol{fill:none;stroke:#111;stroke-width:.35}
.th{fill:none;stroke:#111;stroke-width:.18}
.hid{fill:none;stroke:#555;stroke-width:.18;stroke-dasharray:1.2 .6}
.ctr{fill:none;stroke:#b3261e;stroke-width:.13;stroke-dasharray:3 .6 .5 .6}
.pcb{fill:#8fbf8a;fill-opacity:.55;stroke:#2e5e2b;stroke-width:.3}
.cmp{fill:#e8e8e8;stroke:#333;stroke-width:.2}
.sock{fill:#4a4f55;stroke:#111;stroke-width:.2}
.hdr{fill:#3d4247;stroke:#111;stroke-width:.2}
.pin{fill:#e0b000;stroke:#6b5200;stroke-width:.12}
.mod{fill:#b9d4ea;stroke:#2b6a99;stroke-width:.25}
.modx{fill:#b9d4ea;fill-opacity:.35;stroke:#2b6a99;stroke-width:.25;stroke-dasharray:1.5 .8}
.ufl{fill:#f1b94a;stroke:#9a6200;stroke-width:.2}
.coax{fill:none;stroke:#c27c00;stroke-width:.9;stroke-linecap:round}
.tie{fill:none;stroke:#7d55c7;stroke-width:.45}
.hole{fill:#fff;stroke:#111;stroke-width:.2}
.bare{fill:#fff;stroke:none}
.ghost{fill:#9e9e9e;fill-opacity:.12;stroke:#757575;stroke-width:.15;stroke-dasharray:.8 .5}
.dl{fill:none;stroke:#333;stroke-width:.13}
.pwr{fill:#f7d4b8;stroke:#8a3b0a;stroke-width:.2}
.ena{fill:#fff0b0;stroke:#8a7000;stroke-width:.2}
.ser{fill:#cfe0f7;stroke:#1565c0;stroke-width:.2}
.jmp{fill:#fff;stroke:#6b5200;stroke-width:.25}
.jpad{fill:#e0b000;stroke:#6b5200;stroke-width:.12}
.jopen{fill:#fff;stroke:#6b5200;stroke-width:.2}
.dot{fill:#111;stroke:none}
.wsig{fill:none;stroke:#1565c0;stroke-width:.4}
.wpwr{fill:none;stroke:#c0262d;stroke-width:.55}
.wgnd{fill:none;stroke:#1b6e2a;stroke-width:.55}
.nsig{fill:#1565c0}.npwr{fill:#c0262d}.ngnd{fill:#1b6e2a}
.bx{fill:#fff;stroke:#333;stroke-width:.22}
text{font-family:Helvetica,Arial,sans-serif;fill:#222}
.t{font-size:2.1px}.ts{font-size:1.6px}.tt{font-size:3px;font-weight:bold}.tv{font-size:2.4px;font-weight:bold}
.tx{font-size:1.2px}
.cut{fill:none;stroke:#000;stroke-width:.2}
.modp{fill:none;stroke:#2b6a99;stroke-width:.2;stroke-dasharray:1.5 .8}
.b{font-weight:bold}.mut{fill:#5b6670}.hyp{fill:#c0262d}.ok{fill:#1b6e2a}.wt{fill:#fff}
"""


def marker(mid, color):
    return ('<marker id="%s" viewBox="0 0 10 10" refX="10" refY="5" markerWidth="1.7" markerHeight="1.7" '
            'orient="auto-start-reverse" markerUnits="userSpaceOnUse"><path d="M0,1.6 L10,5 L0,8.4 z" fill="%s"/></marker>'
            % (mid, color))


class Sheet:
    def __init__(self, w, h, title, mm=False):
        self.w, self.h, self.title, self.el, self.mm = w, h, title, [], mm      # mm : feuille à imprimer, 1 unité = 1 mm

    def add(self, s):
        self.el.append(s)

    def svg(self):
        defs = ('<defs>' + marker('ar', '#333') + marker('arS', '#1565c0') + marker('arP', '#c0262d')
                + marker('arG', '#1b6e2a') + '</defs>')
        frame = ('<rect x="1" y="1" width="%s" height="%s" fill="#fff" stroke="#111" stroke-width=".3"/>'
                 '<text x="4" y="6" class="tt">%s</text>' % (self.w - 2, self.h - 2, esc(self.title)))
        if self.mm:
            return ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 %s %s" width="%smm" height="%smm"><style>%s</style>%s\n%s</svg>'
                    % (self.w, self.h, self.w, self.h, CSS, defs, '\n'.join(self.el)))
        return ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 %s %s" width="%.0f" height="%.0f"><style>%s</style>%s%s\n%s</svg>'
                % (self.w, self.h, self.w * 4, self.h * 4, CSS, defs, frame, '\n'.join(self.el)))

    # --- éléments posés directement sur la feuille (planche de raccordement)
    def text(self, x, y, t, cls='ts', anchor='start'):
        self.add('<text x="%.2f" y="%.2f" class="%s" text-anchor="%s">%s</text>' % (x, y, cls, anchor, esc(t)))

    def rect(self, x0, y0, x1, y1, cls, rx=0):
        self.add('<rect x="%.2f" y="%.2f" width="%.2f" height="%.2f" rx="%s" class="%s"/>' % (x0, y0, x1 - x0, y1 - y0, rx, cls))

    def wire(self, pts, cls, arrow=None):
        end = ' marker-end="url(#%s)"' % arrow if arrow else ''
        self.add('<polyline points="%s" class="%s"%s/>' % (' '.join('%.2f,%.2f' % p for p in pts), cls, end))

    def node(self, x, y, cls):
        self.add('<circle cx="%.2f" cy="%.2f" r=".7" class="%s"/>' % (x, y, cls))

    def box(self, cx, cy, w, h, l1, l2=None, cls='bx'):
        self.rect(cx - w / 2, cy - h / 2, cx + w / 2, cy + h / 2, cls, 0.8)
        if l2 is None:
            self.text(cx, cy + 0.6, l1, 'ts b', 'middle')
        else:
            self.text(cx, cy - 0.5, l1, 'ts b', 'middle')
            self.text(cx, cy + 1.9, l2, 'ts', 'middle')

    def gnd(self, x, y, drop=2.2):
        """Symbole de masse sous le point (x, y)."""
        self.wire([(x, y), (x, y + drop)], 'wgnd')
        for i, half in enumerate((1.8, 1.1, 0.4)):
            self.wire([(x - half, y + drop + i * 0.7), (x + half, y + drop + i * 0.7)], 'wgnd')


class View:
    """Projection d'un repère modèle (mm) sur la feuille : translation, échelle, miroir."""

    def __init__(self, sh, ox, oy, k=1.0, mirror_w=None, title=None, title_dy=9):
        self.sh, self.ox, self.oy, self.k, self.mw = sh, ox, oy, k, mirror_w
        if title:
            sh.add('<text x="%.2f" y="%.2f" class="tv">%s</text>' % (ox, oy - title_dy, esc(title)))

    def X(self, x):
        return self.ox + self.k * ((self.mw - x) if self.mw is not None else x)

    def Y(self, y):
        return self.oy + self.k * y

    def rect(self, x0, y0, x1, y1, cls, extra=''):
        X0, X1 = sorted((self.X(x0), self.X(x1)))
        Y0, Y1 = sorted((self.Y(y0), self.Y(y1)))
        self.sh.add('<rect x="%.3f" y="%.3f" width="%.3f" height="%.3f" class="%s" %s/>' % (X0, Y0, X1 - X0, Y1 - Y0, cls, extra))

    def line(self, x0, y0, x1, y1, cls='th', extra=''):
        self.sh.add('<line x1="%.3f" y1="%.3f" x2="%.3f" y2="%.3f" class="%s" %s/>'
                    % (self.X(x0), self.Y(y0), self.X(x1), self.Y(y1), cls, extra))

    def circle(self, x, y, r, cls):
        self.sh.add('<circle cx="%.3f" cy="%.3f" r="%.3f" class="%s"/>' % (self.X(x), self.Y(y), r * self.k, cls))

    def curve(self, pts, cls, extra=''):
        """Bézier cubique par ses quatre points."""
        p = ['%.3f,%.3f' % (self.X(x), self.Y(y)) for x, y in pts]
        self.sh.add('<path d="M%s C%s %s %s" class="%s" %s/>' % (p[0], p[1], p[2], p[3], cls, extra))

    def rrect(self, x0, y0, x1, y1, r, cls):
        """Rectangle à coins arrondis (contour de la carte)."""
        X0, X1 = sorted((self.X(x0), self.X(x1)))
        Y0, Y1 = sorted((self.Y(y0), self.Y(y1)))
        self.sh.add('<rect x="%.3f" y="%.3f" width="%.3f" height="%.3f" rx="%.3f" class="%s"/>'
                    % (X0, Y0, X1 - X0, Y1 - Y0, r * self.k, cls))

    def text(self, x, y, t, cls='t', anchor='start', rot=0, dx=0, dy=0):
        X, Y = self.X(x) + dx, self.Y(y) + dy
        tr = ' transform="rotate(%s %.3f %.3f)"' % (rot, X, Y) if rot else ''
        self.sh.add('<text x="%.3f" y="%.3f" class="%s" text-anchor="%s"%s>%s</text>' % (X, Y, cls, anchor, tr, esc(t)))

    def hdim(self, xa, xb, ya, yb, yl, label=None, cls='t'):
        Xa, Xb, Yl = self.X(xa), self.X(xb), self.Y(yl)
        for X, yf in ((Xa, ya), (Xb, yb)):
            Yf = self.Y(yf)
            s = 1 if Yl > Yf else -1
            self.sh.add('<line x1="%.3f" y1="%.3f" x2="%.3f" y2="%.3f" class="dl"/>' % (X, Yf + s * 0.6, X, Yl + s * 1.0))
        lab = label if label is not None else nb(abs(xb - xa))
        L, Rr = sorted((Xa, Xb))
        if Rr - L < 4:
            self.sh.add('<line x1="%.3f" y1="%.3f" x2="%.3f" y2="%.3f" class="dl" marker-end="url(#ar)"/>'
                        '<line x1="%.3f" y1="%.3f" x2="%.3f" y2="%.3f" class="dl" marker-end="url(#ar)"/>'
                        % (L - 3, Yl, L, Yl, Rr + 3, Yl, Rr, Yl))
            self.sh.add('<text x="%.3f" y="%.3f" class="%s">%s</text>' % (Rr + 3.5, Yl + 0.7, cls, esc(lab)))
        else:
            self.sh.add('<line x1="%.3f" y1="%.3f" x2="%.3f" y2="%.3f" class="dl" marker-start="url(#ar)" marker-end="url(#ar)"/>'
                        % (L, Yl, Rr, Yl))
            self.sh.add('<text x="%.3f" y="%.3f" class="%s" text-anchor="middle">%s</text>' % ((L + Rr) / 2, Yl - 0.7, cls, esc(lab)))

    def vdim(self, ya, yb, xa, xb, xl, label=None, cls='t'):
        Ya, Yb, Xl = self.Y(ya), self.Y(yb), self.X(xl)
        for Y, xf in ((Ya, xa), (Yb, xb)):
            Xf = self.X(xf)
            s = 1 if Xl > Xf else -1
            self.sh.add('<line x1="%.3f" y1="%.3f" x2="%.3f" y2="%.3f" class="dl"/>' % (Xf + s * 0.6, Y, Xl + s * 1.0, Y))
        lab = label if label is not None else nb(abs(yb - ya))
        T, Bt = sorted((Ya, Yb))
        if Bt - T < 4:
            self.sh.add('<line x1="%.3f" y1="%.3f" x2="%.3f" y2="%.3f" class="dl" marker-end="url(#ar)"/>'
                        '<line x1="%.3f" y1="%.3f" x2="%.3f" y2="%.3f" class="dl" marker-end="url(#ar)"/>'
                        % (Xl, T - 3, Xl, T, Xl, Bt + 3, Xl, Bt))
            self.sh.add('<text x="%.3f" y="%.3f" class="%s" text-anchor="end">%s</text>' % (Xl - 0.7, T - 3.5, cls, esc(lab)))
        else:
            self.sh.add('<line x1="%.3f" y1="%.3f" x2="%.3f" y2="%.3f" class="dl" marker-start="url(#ar)" marker-end="url(#ar)"/>'
                        % (Xl, T, Xl, Bt))
            self.sh.add('<text x="%.3f" y="%.3f" class="%s" text-anchor="middle" transform="rotate(-90 %.3f %.3f)">%s</text>'
                        % (Xl - 0.7, (T + Bt) / 2, cls, Xl - 0.7, (T + Bt) / 2, esc(lab)))


def legend(sh, x, y, items):
    for i, (cls, txt) in enumerate(items):
        yy = y + i * 3.4
        sh.add('<rect x="%s" y="%s" width="4" height="2.4" class="%s"/><text x="%s" y="%s" class="ts">%s</text>'
               % (x, yy - 2, cls, x + 5.5, yy, esc(txt)))


def notes(sh, x, y, lines, cls='ts', lh=2.55):
    """Lignes de texte ; « ! » en tête : hypothèse (rouge) ; espaces en tête : retrait."""
    for i, t in enumerate(lines):
        c2 = cls + (' hyp' if t.startswith('!') else '')
        t = t.lstrip('!')
        body = t.lstrip(' ')
        sh.add('<text x="%.2f" y="%.2f" class="%s">%s</text>' % (x + 0.5 * (len(t) - len(body)), y + i * lh, c2, esc(body)))


def bay_conn(v, x, y0, n, cls='cmp', pins=True):
    v.rect(x - P / 2, y0 - P / 2, x + P / 2, y0 + (n - 1) * P + P / 2, cls)
    if pins:
        for i in range(n):
            v.circle(x, y0 + i * P, 0.5, 'pin')


def coax(v, tail, width=None):
    """Câble d'antenne en plan : de la prise UFL au collier, puis au-delà du bord bas."""
    extra = 'style="stroke-width:%.2f"' % width if width else ''
    for c in COAX:
        v.curve(c, 'coax', extra)
    v.line(TIE_X, COAX[1][3][1], TIE_X, H + tail, 'coax', extra)
    v.line(TIE[0][0], TIE_Y, TIE[1][0], TIE_Y, 'tie')


# ---------------------------------------------------------------- planches
def plate_cotes(d):
    sh = Sheet(250, 92, 'Planche 1 — Contour d\'origine %s × %s, relevé le %s, et carte rabotée %s × %s'
               % (nb(W), nb(HO), RELEVE, nb(W), nb(H)))
    # --- vue A : le relevé et le rabotage ; ici y est compté depuis le bord haut du contour d'origine
    T = TRIM
    v = View(sh, 30, 34, 1.0, title='Vue de dessus : contour du module d\'origine (tirets) et carte rabotée', title_dy=12)
    v.rrect(0, 0, W, HO, R, 'ghost')
    v.rrect(0, T, W, T + H, R, 'pcb')
    bay_conn(v, J1X, J1Y + T, 6)
    bay_conn(v, J2X, J2Y + T, 3)
    for k, lab in enumerate(J1_LAB):
        v.text(-1.2, J1Y + T + k * P + 0.6, '%d %s' % (k + 1, lab), 'ts', 'end')
    v.text(J1X + 2.1, J1Y + T + 2.5 * P + 0.7, 'J1', 't b')
    v.text(J2X - 2.1, J2Y + T + P + 0.7, 'J2', 't b', 'end')
    v.text(W / 2 + 4, T / 2 + 0.6, 'retiré : %s' % nb(T), 'ts mut', 'middle')
    v.text(W / 2 + 4, T + H + G.TRIM_BOTTOM / 2 + 2.0, 'retiré : %s' % nb(G.TRIM_BOTTOM), 'ts mut', 'middle')
    v.text(W / 2 + 2, T + 4.4, 'carte rabotée : dessus nu,', 'ts', 'middle')
    v.text(W / 2 + 2, T + 6.8, 'connecteurs, module et composants dessous', 'ts', 'middle')
    v.hdim(0, W, 0, 0, -5)
    v.vdim(0, HO, 0, 0, -15)
    v.vdim(0, T, 0, 0, -8)
    v.vdim(T, T + H, 0, 0, -8)
    v.vdim(T + H, HO, 0, 0, -8)
    v.hdim(0, J1X, 5.5, J1Y + T, 5.5)
    v.vdim(0, J1Y + T, 12, J1X, 12)
    v.vdim(J1Y + T, J1Y + T + 5 * P, J1X, J1X, 12, '5 × 2,54')
    v.hdim(J1X, J2X, J1Y + T + 5 * P, J2Y + T + 2 * P, T + H + 3.2, '58 (entraxe)')
    v.vdim(0, J2Y + T, W, J2X, W + 5)
    v.vdim(J2Y + T, J2Y + T + 2 * P, J2X, J2X, W + 5, '')
    v.text(W + 6.2, J2Y + T + P + 0.7, '2 × 2,54', 't hyp')
    v.hdim(J2X, W, J2Y + T + 2 * P, T + H - 3.0, T + H - 3.0, nb(W - J2X))
    v.text(0, HO + 4.5, 'Coins arrondis à R %s (choix). Carte de %s d\'épaisseur.' % (nb(R), nb(HT['PCB_T'])), 'ts')

    # --- vue B : la carte rabotée, alignée sur la vue A ; y compté depuis son bord haut
    v = View(sh, 124, 34 + T, 1.0, title='Carte rabotée : module, prise UFL et collier (par transparence)', title_dy=12 + T)
    v.rrect(0, 0, W, H, R, 'pcb')
    bay_conn(v, J1X, J1Y, 6, 'ghost', False)
    bay_conn(v, J2X, J2Y, 3, 'ghost', False)
    v.rect(B.J4X - P / 2, B.J4Y - 2 * P - P / 2, B.J4X + P / 2, B.J4Y + P / 2, 'ghost')
    v.rect(*MOD, cls='mod')
    for i, (_net, lab) in enumerate(G.MODULE_PADS):
        v.circle(MX - P * i, MY, 0.5, 'pin')
        v.text(MX - P * i, MY + 2.3, lab, 'ts', 'middle')
    v.text(CX, MOD[1] + 7.5, 'GEPRC Nano', 'ts', 'middle')
    v.text(CX, MOD[1] + 9.7, '%s × %s' % (nb(G.MODULE_L), nb(G.MODULE_W)), 'ts', 'middle')
    for hx, hy in TIE:
        v.circle(hx, hy, TIE_D / 2, 'hole')
    coax(v, 2.5)
    v.circle(UFL[0], UFL[1], 1.3, 'ufl')
    v.text(UFL[0] + 1.9, UFL[1] - 0.6, 'UFL', 'ts')
    v.text(44.8, UFL[1] - 1.9, 'câble d\'antenne', 'ts', 'end')
    v.text(TIE[0][0] - 2.2, TIE_Y + 0.6, '2 × Ø %s' % nb(TIE_D), 'ts', 'end')
    v.text(TIE[0][0] - 2.2, TIE_Y + 2.9, 'axe à %s du bord bas' % nb(H - TIE_Y), 'ts', 'end')
    v.hdim(0, MX, 0, MY, -3)
    v.vdim(0, MY, W, MX, W + 4)
    v.vdim(0, UFL[1], W, UFL[0], W + 9, None, 't hyp')
    v.hdim(0, UFL[0], H, UFL[1], H + 3.2, None, 't hyp')
    v.hdim(0, TIE[0][0], H, TIE_Y, H + 7.5)
    v.hdim(TIE[0][0], TIE[1][0], TIE_Y, TIE_Y, H + 7.5)
    v.hdim(TIE[1][0], W, TIE_Y, H, H + 7.5)

    notes(sh, 203, 24, [
        'À gauche, en noir : cotes relevées',
        'sur la radio le %s.' % RELEVE,
        '!Pas du 3 points non relevé :',
        '!supposé de 2,54.',
        '',
        'Le contour d\'origine est plus grand',
        'que nécessaire : la carte en garde',
        'la largeur et la place des deux',
        'connecteurs, rabotée de %s en haut' % nb(T),
        'et de %s en bas.' % nb(G.TRIM_BOTTOM),
        '',
        'À droite : pastille G du module à',
        '%s / %s. Prise UFL en bas à gauche' % (nb(MX), nb(MY)),
        'du module, côté R (vu sur le module).',
        '!Sa place exacte est lue sur photo :',
        '!%s du grand côté, %s du bout.' % (nb(G.MODULE_UFL[0]), nb(G.MODULE_UFL[1])),
        '',
        'Collier : 2 trous Ø %s, entraxe %s,' % (nb(TIE_D), nb(TIE[1][0] - TIE[0][0])),
        'centrés sur la largeur.',
    ])
    legend(sh, 203, 75, [('pcb', 'carte FR4 %s' % nb(HT['PCB_T'])), ('cmp', 'supports de la baie'),
                         ('mod', 'module GEPRC (dessous)'), ('ufl', 'prise UFL, câble'),
                         ('ghost', 'contour d\'origine, rappels')])
    return sh


def plate_implantation(d):
    sh = Sheet(250, 112, 'Planche 2 — Implantation, vue de dessous : tout est monté sur cette face')
    k = 2.4
    v = View(sh, 12, 26, k, mirror_w=W, title='Vue de dessous, carte retournée : J1 passe à droite, le bord bas reste en bas', title_dy=7)
    v.rrect(0, 0, W, H, R, 'pcb')
    for hx, hy in TIE:
        v.circle(hx, hy, TIE_D / 2, 'hole')
    v.rect(*MOD, cls='modx')
    v.text(CX, MOD[1] + 7.1, 'GEPRC Nano ELRS', 'ts b', 'middle')
    v.text(CX, MOD[1] + 8.3, '2.4G PA100', 'ts b', 'middle')
    v.text(CX, MOD[1] + 9.9, 'sur barrette (J3),', 'ts', 'middle')
    v.text(CX, MOD[1] + 11.0, 'face UFL visible', 'ts', 'middle')
    coax(v, 1.6, HT['COAX_D'] * k)
    v.circle(UFL[0], UFL[1], 1.3, 'ufl')
    v.text(UFL[0], UFL[1] - 1.75, 'UFL', 'ts', 'middle')
    v.text(TIE[1][0] + 2.1, TIE_Y + 0.25, 'collier', 'ts', 'end')
    v.text(TIE[0][0] - 2.1, TIE_Y + 0.25, '2 × Ø %s' % nb(TIE_D), 'ts')
    v.text(TIE_X - 1.0, H + 1.5, 'câble d\'antenne, vers le bas', 'ts')
    v.text(W / 2, -0.7, 'bord haut', 'ts mut', 'middle')

    for ref in sorted(d.fps):
        fp = d.fps[ref]
        x0, y0, x1, y1 = fp['box']
        cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
        if ref[0] == 'H':
            continue
        if ref in ('J1', 'J2', 'J3', 'J4'):
            px = [p['at'][0] for p in fp['pads']]
            py = [p['at'][1] for p in fp['pads']]
            body = (min(px) - P / 2, min(py) - P / 2, max(px) + P / 2, max(py) + P / 2)
            v.rect(*body, cls='ghost' if fp['dnp'] else 'cmp')
            for p in fp['pads']:
                v.circle(p['at'][0], p['at'][1], 0.45, 'pin')
            if fp['dnp']:
                v.line(body[0], body[1], body[2], body[3], 'hid')
                v.line(body[0], body[3], body[2], body[1], 'hid')
            continue
        if ref.startswith('JP'):
            v.rect(x0, y0, x1, y1, 'jmp')
            for p in fp['pads']:
                v.rect(*p['box'], cls='jpad')
            if len(fp['pads']) == 3:                 # pont fermé d'origine : les pastilles 1 et 2 n'en font qu'une
                a, c = pad(d, ref, 1)['box'], pad(d, ref, 2)['box']
                v.rect(min(a[0], c[0]), min(a[1], c[1]), max(a[2], c[2]), max(a[3], c[3]), 'jpad')
            ox, oy = B.REFPOS.get(ref, (0, 0))
            v.text(fp['at'][0] + ox, fp['at'][1] + oy + 0.25, ref, 'ts b', 'middle')
            continue
        v.rect(x0, y0, x1, y1, ROLE_OF.get(ref, 'cmp'))
        v.text(cx, cy + 0.25, ref, 'ts', 'middle')
        if ref in POLAR:
            p = pad(d, ref, POLAR[ref])
            v.circle(x0 + 0.4 if p['at'][0] < cx else x1 - 0.4, min(max(p['at'][1], y0 + 0.4), y1 - 0.4), 0.2, 'dot')

    # repères des connecteurs et des ponts, comme sur la sérigraphie du dessous
    for i, lab in enumerate(J1_LAB):
        v.text(-0.8, J1Y + i * P + 0.25, '%d %s' % (i + 1, lab), 'ts')
    v.text(J1X, J1Y - 2.0, 'J1', 't b', 'middle')
    v.text(J2X, J2Y - 2.0, 'J2', 't b', 'middle')
    v.text(W + 0.8, J2Y + P + 0.25, 'masse', 'ts', 'end')
    for i, (_net, lab) in enumerate(G.MODULE_PADS):
        v.text(MX - P * i, MY + 2.2, lab, 'ts', 'middle')
    v.text(CX, MY - 1.75, 'J3', 'ts b', 'middle')
    for i, lab in enumerate(['G', 'R', 'T']):
        v.text(B.J4X + 1.75, B.J4Y - P * i + 0.25, lab, 'ts', 'end')
    v.text(B.J4X, B.J4Y + 2.3, 'J4', 'ts b', 'middle')
    en, on = pad(d, 'JP1', 1)['at'], pad(d, 'JP1', 3)['at']
    v.text(en[0] - 2.1, en[1] + 0.7, 'EN', 'ts', 'middle')
    v.text(on[0] - 2.6, on[1] + 0.15, 'ON', 'ts', 'middle')

    n_smd = sum(1 for r in smd(d) if d.lcsc.get(r))
    notes(sh, 180, 22, [
        'Carte retournée, composants vers soi :',
        'c\'est la face que JLCPCB équipe.',
        '',
        'Montés par JLCPCB : %d composants CMS.' % n_smd,
        'À souder à la main, par le dessus :',
        'J1 (support 1 × 6), J2 (support 1 × 3),',
        'J3 (barrette 1 × 4 du module).',
        'J4 (barré) : non monté, prises de mesure',
        'T, R et masse du module.',
        '',
        'Ponts de soudure, état d\'origine en doré :',
        'JP1 côté EN : le 5 V suit la broche 2.',
        '     Côté ON : 5 V permanent (essais).',
        'JP3 ouvert : broche 6 en l\'air.',
        '',
        'Point noir : broche 1 de U1, cathode de',
        'D1 et de D2.',
        '',
        'Aucun composant sous le module ni sur le',
        'trajet du câble : il part de la prise UFL,',
        'longe le bas de la carte sous la LED D2,',
        'puis tourne (rayon %s) pour passer sous le' % nb(HT['COAX_R']),
        'collier et sortir par le bas.',
    ])
    legend(sh, 180, 86, [('pwr', 'alimentation 5 V : fusible, diode, abaisseur, LED'),
                         ('ena', 'validation du 5 V par la broche 2'),
                         ('ser', 'liaisons série : résistances de 470 Ω'),
                         ('jmp', 'ponts de soudure'),
                         ('cmp', 'connecteurs (soudés à la main)'),
                         ('modx', 'emprise du module GEPRC'),
                         ('ufl', 'prise UFL et câble d\'antenne')])
    return sh


def smd_height(name):
    for pat, z in SMD_Z:
        if re.match(pat, name):
            return z
    return 1.0


def plate_hauteurs(d):
    sh = Sheet(250, 118, 'Planche 3 — Hauteurs : ce qui dépasse sous la carte et au-dessus')
    T, k = HT['PCB_T'], 2.0
    zb, zm = HT['HDR_BODY'], HT['HDR_BODY'] + HT['MOD_T']

    # --- élévation A : depuis le bord bas (x horizontal, comme en vue de dessus)
    v = View(sh, 18, 40, k, title='Vue depuis le bord bas (dessus de la carte en haut)', title_dy=14)
    v.line(-3, HT['SOCK_H'], W + 3, HT['SOCK_H'], 'ctr')
    v.text(W / 2 - 8, HT['SOCK_H'] + 1.3, 'plan d\'appui des supports, %s sous la carte' % nb(HT['SOCK_H']), 'ts', 'middle')
    for ref in smd(d):
        x0, _y0, x1, _y1 = d.fps[ref]['box']
        v.rect(x0 + 0.25, 0, x1 - 0.25, smd_height(d.fps[ref]['name']), 'cmp')
    for x, n in ((J1X, 1), (J2X, 1)):
        v.rect(x - P / 2, 0, x + P / 2, HT['SOCK_H'], 'sock')
        v.rect(x - 0.32, -T - TAIL, x + 0.32, -T, 'pin')
    v.rect(MX - 3 * P - P / 2, 0, MX + P / 2, zb, 'hdr')
    for i in range(4):
        v.rect(MX - i * P - 0.32, -T - TAIL, MX - i * P + 0.32, -T, 'pin')
        v.rect(MX - i * P - 0.32, zm, MX - i * P + 0.32, zb + HT['HDR_SHORT'], 'pin')
    v.rect(MOD[0], zb, MOD[2], zm, 'mod')
    v.rect(UFL[0] - 1.3, zm, UFL[0] + 1.3, Z_MOD, 'ufl')
    v.rect(0, -T, W, 0, 'pcb')
    for hx, _hy in TIE:
        v.rect(hx - TIE_D / 2, -T, hx + TIE_D / 2, 0, 'bare')
        v.line(hx - TIE_D / 2, -T, hx - TIE_D / 2, 0, 'th')
        v.line(hx + TIE_D / 2, -T, hx + TIE_D / 2, 0, 'th')
    v.text(J1X, HT['SOCK_H'] + 1.3, 'J1', 'ts b', 'middle')
    v.text(J2X, HT['SOCK_H'] + 1.3, 'J2', 'ts b', 'middle')
    v.text(30.0, HT['L1_H'] + 1.1, 'L1 : %s' % nb(HT['L1_H']), 'ts b', 'middle')
    v.text(14.0, 2.6, 'autres CMS : %s au plus' % nb(HT['SMD_H']), 'ts', 'middle')
    v.text(TIE_X, -T - 0.6, 'trous du collier', 'ts', 'middle')
    v.text(18, -T - 0.6, 'dessus nu, carte de %s' % nb(T), 'ts', 'middle')
    v.text(MOD[0] - 3.6, 1.7, 'barrette %s' % nb(zb), 'ts', 'end')
    v.text(MOD[0] - 3.6, zm + 0.1, 'module', 'ts', 'end')
    v.text(UFL[0], Z_MOD + 1.1, 'UFL', 'ts', 'middle')
    v.vdim(0, HT['SOCK_H'], J1X - P / 2, J1X - P / 2, -3.5)
    v.vdim(0, Z_MOD, MOD[0], MOD[0], MOD[0] - 1.6, '≈ %s' % nb(Z_MOD, 0), 't hyp')
    v.vdim(-T - TAIL, -T, J2X + 0.32, J2X + 0.32, W + 4.5, nb(TAIL))

    # --- élévation B : de côté, connecteurs de la baie retirés
    v = View(sh, 18, 91, k, title='Vue de côté, J1 et J2 retirés : module, collier et sortie du câble', title_dy=12)
    v.rect(MY - P / 2, 0, MY + P / 2, zb, 'hdr')
    v.rect(MY - 0.32, -T - TAIL, MY + 0.32, -T, 'pin')
    v.rect(MY - 0.32, zm, MY + 0.32, zb + HT['HDR_SHORT'], 'pin')
    v.rect(MOD[1] + 3.2, zb - 1.0, MOD[3] - 1.5, zb, 'ghost')
    v.rect(MOD[1] + 3.2, zm, UFL[1] - 2.2, zm + 1.2, 'ghost')
    v.rect(MOD[1], zb, MOD[3], zm, 'mod')
    v.rect(UFL[1] - 1.3, zm, UFL[1] + 1.3, Z_MOD, 'ufl')
    cz = HT['COAX_D'] / 2 + 0.1
    cw = 'style="stroke-width:%.2f"' % (HT['COAX_D'] * k)
    v.line(TIE_Y - 2.2, cz, H + 4, cz, 'coax', cw)       # le câble arrive de côté : seule sa sortie est dans ce plan
    v.rect(0, -T, H, 0, 'pcb')
    v.line(TIE_Y - TIE_D / 2, -T, TIE_Y - TIE_D / 2, 0, 'hid')
    v.line(TIE_Y + TIE_D / 2, -T, TIE_Y + TIE_D / 2, 0, 'hid')
    v.rect(TIE_Y - 1.25, -T - 0.5, TIE_Y + 1.25, 2 * cz + 0.3, 'tie', 'rx="1"')
    v.text(MY, -T - TAIL - 0.5, 'barrette J3', 'ts', 'middle')
    v.text((MOD[1] + MOD[3]) / 2 - 1.6, 1.05, 'ESP8285, contre la carte', 'ts', 'middle')
    v.text((MOD[1] + UFL[1]) / 2 + 0.3, zm + 2.4, 'SX1281, ampli', 'ts', 'middle')
    v.text(UFL[1], Z_MOD + 1.1, 'UFL', 'ts', 'middle')
    v.text(TIE_Y, -T - 1.0, 'collier', 'ts', 'middle')
    v.text(H + 4.6, cz + 0.3, 'antenne', 'ts')
    v.text(0, -T - 0.6, 'bord haut', 'ts mut')
    v.text(H + 0.8, -T - 0.6, 'bord bas', 'ts mut')
    v.vdim(0, Z_MOD, 0, MOD[1], -3.5, '≈ %s' % nb(Z_MOD, 0), 't hyp')
    v.hdim(0, MOD[1], 0, zm, 9.2)
    v.hdim(MOD[1], MOD[3], zm, zm, 9.2)
    v.hdim(MOD[3], H, zm, 0, 9.2)
    v.hdim(TIE_Y, H, 2 * cz + 0.3, 0, 7.0)

    notes(sh, 164, 28, [
        'Sous la carte, du plus haut au plus bas :',
        '  supports J1 et J2 (2,54 standard) : %s' % nb(HT['SOCK_H']),
        '!  module sur sa barrette : ≈ %s' % nb(Z_MOD, 0),
        '!    barrette %s + carte du module ≈ %s' % (nb(zb), nb(HT['MOD_T'])),
        '!    + prise UFL et fiche du cordon ≈ %s' % nb(HT['MOD_UNDER']),
        '  inductance L1 : %s' % nb(HT['L1_H']),
        '  autres composants CMS : %s au plus' % nb(HT['SMD_H']),
        '',
        'Rien ne descend plus bas que les supports :',
        '!le module s\'arrête ≈ %s avant leur plan d\'appui.' % nb(HT['SOCK_H'] - Z_MOD, 1),
        '',
        'Au-dessus : queues de soudure de J1, J2 et J3,',
        '%s si on ne les recoupe pas.' % nb(TAIL),
        '',
        'Barrette du module (queues %s et %s) :' % (nb(HT['HDR_SHORT']), nb(HT['HDR_LONG'])),
        'queue courte dans le module, queue longue à',
        'travers la carte, recoupée au-dessus. Montée',
        'dans l\'autre sens, %s de broche dépasse sous le' % nb(HT['HDR_LONG'] - HT['MOD_T']),
        'module, plus bas que les supports.',
    ])
    notes(sh, 164, 81, [
        '!Place libre dans la baie non relevée : la',
        '!comparer à ces hauteurs, ou à celles du',
        '!module d\'origine avec ses connecteurs.',
        '',
        'Le câble part de la prise UFL vers la gauche,',
        'remonte contre la carte, passe sous le collier',
        'et sort par le bord bas (planche 2). La tête',
        'du collier se place dessus ou dessous.',
    ])
    legend(sh, 118, 86, [('sock', 'supports J1, J2'), ('hdr', 'barrette du module'), ('mod', 'carte du module'),
                         ('ufl', 'prise UFL, câble'), ('cmp', 'composants CMS'), ('pin', 'queues de soudure')])
    return sh


def plate_raccordement(d):
    sh = Sheet(250, 142, 'Planche 4 — Raccordement : de la baie (J1) au module, broche par broche')
    val = {r: d.fps[r]['value'] for r in d.fps}
    ohm = lambda r: val[r].replace('k', ' k') + ('Ω' if val[r][-1] == 'k' else ' Ω')
    y1, y2on, y2, y3, y4, y5, y6 = 30, 44, 54, 72, 96, 110, 124
    xp, xm = 11, 217

    # connecteur de la baie et module
    sh.rect(8, 23, 14, 131, 'cmp', 1)
    sh.text(11, 21.4, 'J1', 't b', 'middle')
    for n, (y, lab) in enumerate(zip((y1, y2, y3, y4, y5, y6), [b[0] for b in G.BAY_J1]), 1):
        sh.add('<circle cx="%s" cy="%s" r="1.3" class="pin"/>' % (xp, y))
        sh.text(5.6, y + 0.6, str(n), 't b', 'end')
        cls = 'ts b ' + ('npwr' if lab == 'VBAT' else 'ngnd' if lab == 'GND' else 'nsig')
        sh.text(16, y - 1.4, lab, cls)
    sh.rect(213, 23, 245, 118, 'mod', 1)
    sh.text(229, 21.4, 'module GEPRC Nano PA100', 'ts b', 'middle')
    for y, lab, role in ((y1, 'R', 'entrée série (GPIO3)'), (y3, '5V', 'alimentation'), (y4, 'G', 'masse'),
                         (y5, 'T', 'sortie série (GPIO1)')):
        sh.add('<circle cx="%s" cy="%s" r="1.3" class="pin"/>' % (xm, y))
        sh.text(220.5, y + 0.7, lab, 't b')
        sh.text(226, y + 0.6, role, 'ts')

    # broche 1 : série radio -> module
    sh.wire([(xp + 1.3, y1), (26, y1)], 'wsig')
    sh.box(36, y1, 20, 7, 'R1', ohm('R1'))
    sh.wire([(46, y1), (xm - 1.3, y1)], 'wsig', 'arS')
    sh.text(130, y1 - 1.4, 'ELRS_RX', 'ts b nsig', 'middle')
    sh.text(130, y1 + 3.0, 'série radio → module (CRSF), niveaux 3,3 V des deux côtés', 'ts mut', 'middle')

    # broche 2 : validation du 5 V
    sh.wire([(xp + 1.3, y2), (26, y2)], 'wsig')
    sh.box(36, y2, 20, 7, 'R3', ohm('R3'))
    sh.wire([(46, y2), (64, y2)], 'wsig')
    sh.rect(22, y2on - 2, 30, y2on + 2, 'bx', 2)
    sh.text(26, y2on + 0.6, 'VIN', 'ts b npwr', 'middle')
    sh.wire([(30, y2on), (36, y2on)], 'wpwr')
    sh.box(46, y2on, 20, 7, 'R5', ohm('R5'))
    sh.wire([(56, y2on), (64, y2on)], 'wpwr')
    ymid = (y2on + y2) / 2
    sh.rect(64, y2on - 2, 72, y2on + 2, 'jopen', 0.8)
    sh.rect(64, ymid - 2, 72, y2 + 2, 'jpad', 0.8)
    sh.wire([(64, ymid + 2.5), (72, ymid + 2.5)], 'dl')
    sh.text(68, y2on - 3.2, 'JP1', 'ts b', 'middle')
    sh.text(73.2, y2on - 0.4, 'ON', 'ts')
    sh.text(73.2, y2 + 2.6, 'EN', 'ts b')
    sh.wire([(72, ymid), (100, ymid), (100, y3 - 6)], 'wsig', 'arS')
    sh.text(101.2, ymid - 1.4, 'BUCK_EN : haut = 5 V en service', 'ts b nsig')
    sh.node(87, ymid, 'nsig')
    sh.wire([(87, ymid), (87, 55.5)], 'wsig')
    sh.box(87, 59, 20, 7, 'R4', ohm('R4'))
    sh.gnd(87, 62.5, 1.2)

    # broche 3 : alimentation
    sh.wire([(xp + 1.3, y3), (26, y3)], 'wpwr')
    sh.box(36, y3, 20, 7, 'F1', 'réarmable ' + val['F1'].split()[0].replace('A', ' A'))
    sh.wire([(46, y3), (52, y3)], 'wpwr')
    sh.box(62, y3, 20, 7, 'D1', val['D1'] + ' (Schottky)')
    sh.wire([(72, y3), (94, y3)], 'wpwr', 'arP')
    sh.text(83, y3 + 3.2, 'VIN', 'ts b npwr', 'middle')
    sh.rect(94, y3 - 6, 130, y3 + 6, 'pwr', 0.8)
    sh.text(112, y3 - 1.8, 'U1 ' + val['U1'], 'ts b', 'middle')
    sh.text(112, y3 + 0.7, 'abaisseur 5 V fixe', 'ts', 'middle')
    sh.text(112, y3 + 3.2, 'L1 %s, C1 à C5' % val['L1'].split()[0].replace('µH', ' µH'), 'ts', 'middle')
    sh.wire([(130, y3), (xm - 1.3, y3)], 'wpwr', 'arP')
    sh.text(172, y3 - 1.4, '+5V', 'ts b npwr', 'middle')
    sh.node(150, y3, 'npwr')
    sh.wire([(150, y3), (150, 78.5)], 'wpwr')
    sh.box(150, 82, 28, 7, 'R6 %s + D2' % ohm('R6'), 'LED verte : 5 V présent')
    sh.gnd(150, 85.5, 1.2)
    sh.node(196, y3, 'npwr')
    sh.wire([(196, y3), (196, 78.5)], 'wpwr')
    sh.box(196, 82, 28, 7, 'C6 + C7', 'découplage du module')
    sh.gnd(196, 85.5, 1.2)

    # broche 4 : masse
    sh.wire([(xp + 1.3, y4), (102, y4)], 'wgnd')
    sh.box(120, y4, 36, 7, 'J2, 3 broches', 'toutes à la masse')
    sh.wire([(138, y4), (xm - 1.3, y4)], 'wgnd')
    sh.text(60, y4 - 1.4, 'plans de masse des deux faces', 'ts mut', 'middle')

    # broche 5 : série module -> radio
    sh.wire([(xm - 1.3, y5), (202, y5)], 'wsig')
    sh.box(192, y5, 20, 7, 'R2', ohm('R2'))
    sh.wire([(182, y5), (xp + 1.3, y5)], 'wsig', 'arS')
    sh.text(207.5, y5 - 1.4, 'ELRS_TX', 'ts b nsig', 'middle')
    sh.text(100, y5 + 3.0, 'série module → radio (CRSF), sans inversion ; sur la carte mère : 1 kΩ en série, '
            'puis une diode de protection vers la masse', 'ts mut', 'middle')

    # broche 6 : fil d'antenne d'origine
    sh.wire([(xp + 1.3, y6), (27, y6)], 'wsig')
    sh.rect(27, y6 - 2, 32, y6 + 2, 'jopen', 0.8)
    sh.rect(34, y6 - 2, 39, y6 + 2, 'jopen', 0.8)
    sh.text(33, y6 - 3.2, 'JP3 (ouvert)', 'ts b', 'middle')
    sh.wire([(39, y6), (46, y6)], 'wgnd')
    sh.gnd(46, y6, 1.2)
    sh.text(52, y6 + 0.6, 'fil qui longe l\'antenne d\'origine : inutile en 2,4 GHz, laissé en l\'air', 'ts mut')

    notes(sh, 160, 124, [
        'Pont de soudure JP1 : en doré, la liaison faite à la fabrication.',
        'JP1 sur ON : le 5 V est présent dès que la radio est allumée.',
        'J4 (non monté) reprend T, R et la masse du module.',
    ])
    for i, (cls, txt) in enumerate((('wsig', 'signal'), ('wpwr', 'alimentation'), ('wgnd', 'masse'))):
        x = 160 + i * 28
        sh.wire([(x, 135), (x + 7, 135)], cls)
        sh.text(x + 8.5, 135.6, txt, 'ts')
    return sh


def plate_route(d):
    """PCB routé vu de dessous : pistes, vias, pastilles, repères et signaux des connecteurs."""
    X = lambda x: W - x
    k, mg = 22, 6.5
    L = ['<svg xmlns="http://www.w3.org/2000/svg" viewBox="%s -6 %s %s" width="%.0f" height="%.0f" '
         'font-family="Helvetica,Arial,sans-serif">' % (-mg, W + 2 * mg, H + 9, (W + 2 * mg) * k, (H + 9) * k),
         '<rect x="%s" y="-6" width="%s" height="%s" fill="#fff"/>' % (-mg, W + 2 * mg, H + 9),
         '<text x="0" y="-3.9" font-size="1.5" font-weight="bold" fill="#1d2329">Planche 5 — Carte routée, vue de dessous '
         '(côté composants) — v%s</text>' % G.REV,
         '<text x="0" y="-2.5" font-size="0.85" fill="#5b6670">Bleu : signaux (0,3). Rouge : alimentation (0,5). Vert : masse '
         '(pastilles, sorties, vias vers le plan du dessus).</text>',
         '<text x="0" y="-1.3" font-size="0.85" fill="#5b6670">Tirets : emprise du module GEPRC. Barré : non monté. '
         'Le dessus est un plan de masse plein, sans piste ; le dessous est rempli de masse entre les pistes.</text>',
         '<rect x="0" y="0" width="%s" height="%s" rx="%s" fill="#f3f6f1" stroke="#1d2329" stroke-width="0.12"/>' % (W, H, R)]
    L.append('<rect x="%.2f" y="%.2f" width="%.2f" height="%.2f" fill="none" stroke="#2b6a99" stroke-width="0.08" '
             'stroke-dasharray="0.5 0.3"/>' % (X(MOD[2]), MOD[1], MOD[2] - MOD[0], MOD[3] - MOD[1]))
    L.append('<circle cx="%.2f" cy="%.2f" r="1.3" fill="none" stroke="#9a6200" stroke-width="0.08" stroke-dasharray="0.5 0.3"/>'
             '<text x="%.2f" y="%.2f" font-size="0.75" fill="#9a6200" text-anchor="end">UFL</text>' % (X(UFL[0]), UFL[1], X(UFL[0]) - 1.6, UFL[1] + 0.25))
    for hx, hy in TIE:
        L.append('<circle cx="%.2f" cy="%.2f" r="%s" fill="#fff" stroke="#1d2329" stroke-width="0.1"/>' % (X(hx), hy, TIE_D / 2))
    for ref, fp in sorted(d.fps.items()):
        if ref[0] == 'H':
            continue
        x0, y0, x1, y1 = fp['box']
        L.append('<rect x="%.2f" y="%.2f" width="%.2f" height="%.2f" fill="none" stroke="#9aa4ad" stroke-width="0.05"/>'
                 % (X(x1), y0, x1 - x0, y1 - y0))
        if fp['dnp']:
            L.append('<line x1="%.2f" y1="%.2f" x2="%.2f" y2="%.2f" stroke="#9aa4ad" stroke-width="0.05"/>' % (X(x1), y0, X(x0), y1))
        for p in fp['pads']:
            a0, c0, a1, c1 = p['box']
            col = '#58b368' if p['net'] == 'GND' else '#8a929a'
            if p['hole']:
                L.append('<circle cx="%.3f" cy="%.3f" r="%.3f" fill="%s"/><circle cx="%.3f" cy="%.3f" r="0.45" fill="#fff"/>'
                         % (X(p['at'][0]), p['at'][1], (a1 - a0) / 2, col, X(p['at'][0]), p['at'][1]))
            else:
                L.append('<rect x="%.3f" y="%.3f" width="%.3f" height="%.3f" fill="%s"/>' % (X(a1), c0, a1 - a0, c1 - c0, col))
    for (a, c, w, n, _layer) in d.tracks:
        col = '#1f8a36' if n == 'GND' else ('#d02020' if w >= 0.45 else '#1450c8')
        L.append('<line x1="%.3f" y1="%.3f" x2="%.3f" y2="%.3f" stroke="%s" stroke-width="%s" stroke-linecap="round"/>'
                 % (X(a[0]), a[1], X(c[0]), c[1], col, w))
    for (at, _n) in d.vias:
        L.append('<circle cx="%.3f" cy="%.3f" r="%s" fill="#bfe6c5" stroke="#1f8a36" stroke-width="0.06"/>'
                 '<circle cx="%.3f" cy="%.3f" r="%s" fill="#fff"/>' % (X(at[0]), at[1], B.VIA_D / 2, X(at[0]), at[1], B.VIA_DRILL / 2))
    for ref, fp in sorted(d.fps.items()):
        x0, y0, x1, y1 = fp['box']
        if ref[0] == 'H':
            continue
        if ref in ('J1', 'J2', 'J3', 'J4'):
            continue
        L.append('<text x="%.2f" y="%.2f" font-size="0.62" fill="#1d2329">%s</text>' % (X(x1) + 0.05, y0 - 0.12, ref))
    for p in d.fps['J1']['pads']:
        L.append('<text x="%.2f" y="%.2f" font-size="0.8" fill="#1d2329">%s %s</text>' % (W + 0.4, p['at'][1] + 0.28, p['num'], p['net']))
    L.append('<text x="%.2f" y="%.2f" font-size="1.1" font-weight="bold" fill="#1d2329">J1</text>' % (W + 0.4, J1Y - 1.6))
    L.append('<text x="%.2f" y="%.2f" font-size="1.1" font-weight="bold" fill="#1d2329" text-anchor="middle">J2</text>' % (X(J2X), J2Y - 2.1))
    L.append('<text x="-0.4" y="%.2f" font-size="0.8" fill="#1d2329" text-anchor="end">GND × 3</text>' % (J2Y + P + 0.28))
    for p in d.fps['J3']['pads']:
        lab = dict((n, l) for n, l in G.MODULE_PADS)[p['net'] if p['net'] in ('GND', '+5V') else p['net']]
        L.append('<text x="%.2f" y="%.2f" font-size="0.8" fill="#1d2329" text-anchor="middle">%s</text>' % (X(p['at'][0]), p['at'][1] + 2.3, lab))
    L.append('<text x="%.2f" y="%.2f" font-size="0.9" font-weight="bold" fill="#1d2329" text-anchor="middle">J3 — module GEPRC</text>'
             % (X(CX), MOD[1] + 12.2))
    for p in d.fps['J4']['pads']:
        L.append('<text x="%.2f" y="%.2f" font-size="0.7" fill="#1d2329">%s</text>'
                 % (X(p['at'][0]) + 1.5, p['at'][1] + 0.25, {'GND': 'G', 'ELRS_RX': 'R', 'ELRS_TX': 'T'}[p['net']]))
    L.append('<text x="%.2f" y="%.2f" font-size="0.62" fill="#1d2329" text-anchor="middle">J4</text>' % (X(B.J4X), B.J4Y + 2.3))
    L.append('<text x="%.2f" y="%.2f" font-size="0.75" fill="#1d2329" text-anchor="middle">collier</text>' % (X(TIE_X), TIE_Y - 2.3))
    L.append('</svg>')
    return '\n'.join(L) + '\n'


def kicad_plot(name, layers, mirror=False):
    """Tracé KiCad noir et blanc d'un jeu de couches, à l'échelle 1 : (largeur, hauteur, viewBox, contenu SVG) ou None."""
    cli = shutil.which('kicad-cli') or '/Applications/KiCad/KiCad.app/Contents/MacOS/kicad-cli'
    if not os.path.exists(cli):
        return None
    out = os.path.join(G.OUT_DIR, 'build', 'gabarit_%s.svg' % name)
    cmd = ([cli, 'pcb', 'export', 'svg', '--layers', layers, '--mode-single', '--page-size-mode', '2',
            '--exclude-drawing-sheet', '--black-and-white'] + (['--mirror'] if mirror else []) + ['-o', out, B.PCB])
    if subprocess.run(cmd, capture_output=True, text=True).returncode or not os.path.exists(out):
        return None
    s = open(out).read()
    m = re.search(r'<svg\b[^>]*>', s)
    tag = m.group(0)
    w, h = (float(re.search(r'\b%s="([\d.]+)mm"' % k, tag).group(1)) for k in ('width', 'height'))
    return w, h, re.search(r'viewBox="([^"]+)"', tag).group(1), s[m.end():s.rindex('</svg>')]


def plate_gabarit(d):
    """Feuille A4 à l'échelle 1 : gabarit à découper, tracés des deux faces et règles de contrôle de l'échelle."""
    sh = Sheet(210, 297, '', mm=True)
    sh.text(15, 19, 'OpenRoyal — module ELRS v%s pour la baie Royal evo / ROYALpro — carte à l\'échelle 1:1' % G.REV, 'tt')
    sh.text(15, 24.5, 'Carte du %s. Imprimer à 100 %%, sans ajustement à la page. Contrôle : chacune des deux règles '
            'doit mesurer exactement 100 mm.' % G.DATE, 't')
    # règles de contrôle : une par axe
    x0, y0 = 15, 33
    sh.wire([(x0, y0), (x0 + 100, y0)], 'th')
    for i in range(101):
        sh.wire([(x0 + i, y0), (x0 + i, y0 + (2.4 if i % 10 == 0 else 1.6 if i % 5 == 0 else 0.9))], 'th')
        if i % 10 == 0:
            sh.text(x0 + i, y0 + 4.6, str(i), 'ts', 'middle')
    xv, yv = 195, 70
    sh.wire([(xv, yv), (xv, yv + 100)], 'th')
    for i in range(101):
        sh.wire([(xv, yv + i), (xv - (2.4 if i % 10 == 0 else 1.6 if i % 5 == 0 else 0.9), yv + i)], 'th')
        if i % 10 == 0:
            sh.text(xv - 3.2, yv + i + 0.6, str(i), 'ts', 'end')

    # 1. gabarit à découper, avec le contour du module d'origine en rappel
    ox = 22
    v = View(sh, ox, 80, 1.0, title='1. Gabarit à découper : vue de dessus, telle que la carte se pose dans la baie', title_dy=18)
    v.rrect(0, -TRIM, W, HO - TRIM, R, 'hid')
    v.text(W / 2, -TRIM + 2.4, 'contour du module d\'origine, %s × %s' % (nb(W), nb(HO)), 'tx mut', 'middle')
    v.rrect(0, 0, W, H, R, 'cut')
    bay_conn(v, J1X, J1Y, 6, 'ghost', False)
    bay_conn(v, J2X, J2Y, 3, 'ghost', False)
    holes = [(J1X, J1Y + i * P, 0.5) for i in range(6)] + [(J2X, J2Y + i * P, 0.5) for i in range(3)]
    holes += [(hx, hy, TIE_D / 2) for hx, hy in TIE]
    for x, y, r in holes:
        v.line(x - r - 0.9, y, x + r + 0.9, y, 'dl')
        v.line(x, y - r - 0.9, x, y + r + 0.9, 'dl')
        v.circle(x, y, r, 'hole')
    for i, lab in enumerate(J1_LAB):
        v.text(J1X + 2.3, J1Y + i * P + 0.45, '%d %s' % (i + 1, lab), 'tx')
    v.text(J1X, J1Y - 2.4, 'J1', 'ts b', 'middle')
    v.text(J2X - 0.3, J2Y - 2.4, 'J2', 'ts b', 'middle')
    v.rect(*MOD, cls='modp')
    for i, (_net, lab) in enumerate(G.MODULE_PADS):
        v.circle(MX - P * i, MY, 0.5, 'hole')
        v.text(MX - P * i, MY + 2.0, lab, 'tx', 'middle')
    for i in range(3):
        v.circle(B.J4X, B.J4Y - P * i, 0.5, 'hole')
    v.text(B.J4X, B.J4Y + 2.2, 'J4', 'tx', 'middle')
    v.text(CX, MOD[1] + 7.3, 'module GEPRC', 'tx', 'middle')
    v.text(CX, MOD[1] + 8.9, '(dessous)', 'tx', 'middle')
    v.circle(UFL[0], UFL[1], 1.3, 'modp')
    v.text(UFL[0] + 1.8, UFL[1] + 0.45, 'UFL', 'tx')
    v.text(TIE_X, TIE_Y - 2.6, 'collier', 'tx', 'middle')
    v.text(26, 2.6, 'HAUT', 'ts mut', 'middle')
    v.text(3, H - 1.4, 'BAS : sortie du câble d\'antenne', 'tx mut')
    v.text(26, 10.6, 'DESSUS', 'tv mut', 'middle')
    v.hdim(0, W, -TRIM, -TRIM, -TRIM - 4)
    v.vdim(0, H, 0, 0, -4)
    notes(sh, 96, 73, [
        'Découper sur le trait plein et percer les croix de J1 et de J2 (Ø 1).',
        'Poser le gabarit sur les broches de la baie, face imprimée vers soi.',
        '',
        'À contrôler :',
        '  les neuf broches tombent dans les trous ;',
        '  sous le rectangle en tirets bleus (module GEPRC, environ 6 mm',
        '  de haut) et sous la prise UFL, rien ne dépasse de la carte mère ;',
        '  le câble d\'antenne peut sortir par le bas, entre les deux trous',
        '  du collier (Ø %s).' % nb(TIE_D),
        '',
        'Tirets noirs : contour du module d\'origine. La carte est rabotée',
        'de %s mm en haut et de %s mm en bas.' % (nb(TRIM), nb(G.TRIM_BOTTOM)),
    ], 't', 3.6)

    # 2 et 3. tracés KiCad des deux faces
    for name, layers, mirror, oy, title, txt in (
            ('dessus', 'F.Mask,F.SilkS,Edge.Cuts', False, 136, '2. Dessus : sérigraphie et pastilles (tracé KiCad)',
             ['Face nue : plan de masse, sérigraphie, soudures des', 'connecteurs et de la barrette du module.', '',
              'Les deux disques noirs sont les trous du collier.']),
            ('dessous', 'B.Mask,B.SilkS,Edge.Cuts', True, 180, '3. Dessous, carte retournée : composants, sérigraphie et pastilles (tracé KiCad)',
             ['Face des composants, vue carte retournée : J1 est à droite.', '',
              'Poser les pièces sur leurs pastilles pour contrôler les', 'empreintes : supports 1 × 6 et 1 × 3, barrette du module,',
              'inductance L1, composants CMS.'])):
        sh.text(ox, oy - 6, title, 'tv')
        plot = kicad_plot(name, layers, mirror)
        if plot:
            sh.add('<svg x="%s" y="%s" width="%.4f" height="%.4f" viewBox="%s" overflow="visible">%s</svg>' % ((ox, oy) + plot))
        else:
            sh.rect(ox, oy, ox + W, oy + H, 'cut', R)
            sh.text(ox + W / 2, oy + H / 2, 'tracé absent : kicad-cli introuvable', 'ts hyp', 'middle')
        notes(sh, 96, oy + 3, txt, 't', 3.6)
    return sh


def write_gabarit(d):
    """Écrit plans/gabarit_1-1.svg et, si rsvg-convert est installé, plans/gabarit_1-1.pdf. Renvoie le fichier à imprimer."""
    svg = os.path.join(OUT, 'gabarit_1-1.svg')
    open(svg, 'w').write(plate_gabarit(d).svg())
    conv = shutil.which('rsvg-convert') or '/opt/homebrew/bin/rsvg-convert'
    pdf = os.path.join(OUT, 'gabarit_1-1.pdf')
    if os.path.exists(conv) and subprocess.run([conv, '-f', 'pdf', '-o', pdf, svg]).returncode == 0:
        return pdf
    if os.path.exists(pdf):
        os.remove(pdf)
    return svg


# ---------------------------------------------------------------- HTML
BOITIER = [(r'^[RC]_(\d{4})_', r'\1'), (r'^Fuse_(\d{4})_', r'\1'), (r'^LED_(\d{4})_', r'\1'), (r'^D_(SOD-123)', r'\1'),
           (r'^L_Changjiang_(FNR4030S)', r'\1, 4 × 4 × 3'), (r'^(TSOT-23-6)', r'\1'), (r'^(SOT-23)', r'\1'),
           (r'^PinSocket_1x0(\d)_', r'support 1 × \1 au pas de 2,54'), (r'^PinHeader_1x0(\d)_', r'barrette 1 × \1 au pas de 2,54'),
           (r'^SolderJumper-(\d)_', r'pont de soudure, \1 pastilles'), (r'^MountingHole_3.2mm', 'trou Ø 3,2 non métallisé')]


def boitier(name):
    for pat, rep in BOITIER:
        m = re.match(pat, name)
        if m:
            return m.expand(rep)
    return name


def refkey(r):
    return (re.sub(r'\d', '', r), int(re.sub(r'\D', '', r) or 0))


def bom_rows(d):
    groups = {}
    for ref in sorted(d.fps, key=refkey):
        fp = d.fps[ref]
        lcsc = d.lcsc.get(ref, '')
        if lcsc and not fp['dnp']:
            how = 'JLCPCB, face du dessous'
        elif ref[0] == 'H':
            how = 'perçage'
        elif ref.startswith('JP'):
            how = 'aucun composant'
        elif fp['dnp']:
            how = 'non monté'
        else:
            how = 'à la main, soudé par le dessus'
        groups.setdefault((refkey(ref)[0], fp['value'], fp['name'], lcsc, how), []).append(ref)
    rows = ''
    for (_p, value, name, lcsc, how), refs in groups.items():
        kind = '' if not lcsc else ('extended' if lcsc in G.LCSC_EXTENDED else 'basic')
        rows += ('<tr class="%s"><td>%s</td><td>%s</td><td>%s</td><td>%s</td><td>%s</td><td>%s</td></tr>'
                 % ('ext' if kind == 'extended' else '', ', '.join(refs), esc(value), esc(boitier(name)),
                    '<code>%s</code>' % lcsc if lcsc else '—', kind or '—', how))
    return rows


def params():
    rows = [
        ('ORIG_W', G.ORIG_W, 'mes', 'contour du module d\'origine : largeur, gardée pour la carte'),
        ('ORIG_H', HO, 'mes', 'contour du module d\'origine : hauteur'),
        ('TRIM_TOP', TRIM, 'cho', 'rabotage : ce qui est retiré en haut du contour d\'origine'),
        ('TRIM_BOTTOM', G.TRIM_BOTTOM, 'cho', 'rabotage : ce qui est retiré en bas'),
        ('BOARD_H', H, 'cho', 'hauteur de la carte (%s − %s − %s)' % (nb(HO), nb(TRIM), nb(G.TRIM_BOTTOM))),
        ('CORNER_R', R, 'cho', 'rayon des coins'),
        ('J1_X', J1X, 'mes', 'J1 (6 points) : broche 1 → bord gauche'),
        ('J1_YO', G.J1_YO, 'mes', 'J1 : broche 1 (la plus haute) → bord haut d\'origine ; %s du bord haut de la carte' % nb(J1Y)),
        ('BAY_PITCH', P, 'mes', 'J1 : pas des broches'),
        ('BAY_DX', G.BAY_DX, 'mes', 'entraxe J1 – J2'),
        ('J2_YO', G.J2_YO, 'mes', 'J2 (3 points) : broche du haut → bord haut d\'origine ; %s du bord haut de la carte' % nb(J2Y)),
        ('J2_PITCH', P, 'hyp', 'J2 : pas des broches, non relevé, supposé égal à celui de J1'),
        ('MODULE_L', G.MODULE_L, 'doc', 'module GEPRC : longueur (fiche produit)'),
        ('MODULE_W', G.MODULE_W, 'doc', 'module GEPRC : largeur'),
        ('MODULE_PAD_EDGE', G.MODULE_PAD_EDGE, 'fig', 'module : axe des pastilles → petit côté'),
        ('MODULE_UFL', '%s / %s' % (nb(G.MODULE_UFL[0]), nb(G.MODULE_UFL[1])), 'fig',
         'module : axe de la prise UFL → grand côté (celui de la pastille R) / → petit côté opposé aux pastilles'),
        ('MOD_X', MX, 'cho', 'pastille G du module → bord gauche'),
        ('MOD_Y', MY, 'cho', 'pastille G du module → bord haut de la carte'),
        ('TIE_HOLES x', '%s / %s' % (nb(TIE[0][0]), nb(TIE[1][0])), 'cho', 'trous du collier → bord gauche (centrés sur la largeur)'),
        ('TIE_EDGE', G.TIE_EDGE, 'cho', 'trous du collier : axe → bord bas'),
        ('TIE_D', TIE_D, 'cho', 'trous du collier : diamètre'),
    ] + [(key, v, s, txt) for key, (v, s, txt) in HAUT.items()]
    src = {'mes': 'relevé', 'doc': 'fabricant', 'fig': 'lu sur photo', 'hyp': 'hypothèse', 'cho': 'choix'}
    return ''.join('<tr class="%s"><td><code>%s</code></td><td>%s</td><td>%s</td><td>%s</td></tr>'
                   % (s, key, nb(v, 3) if isinstance(v, (int, float)) else v, src[s], esc(txt)) for key, v, s, txt in rows)


J1_ROWS = [
    ('1', 'TXD', 'HF_TXD', 'vers le microcontrôleur, par une résistance', 'relevé : P5.6 (patte 50) — firmware : P3.6, TXD1 (patte 34)',
     'R1 470 Ω → pastille R du module'),
    ('2', 'EN', 'HF_EN', 'vers le microcontrôleur et une broche de la prise DIN (la 3ᵉ en sens trigonométrique depuis le détrompeur du bas)',
     'relevé : P4.0 (patte 36) — firmware : P2.0 (patte 20)', 'R3 10 kΩ → JP1 → validation de l\'abaisseur 5 V'),
    ('3', 'BAT', 'VBAT', '+ batterie, après l\'interrupteur marche/arrêt', '—', 'F1 → D1 → U1 → +5 V du module'),
    ('4', 'GND', 'GND', 'masse', '—', 'plans de masse des deux faces'),
    ('5', 'RXD', 'HF_RXD', 'vers le microcontrôleur, par une résistance de 1 kΩ ; côté microcontrôleur, un SOT23 marqué WT9 est en '
     'dérivation entre la piste et la masse (protection), sans rien inverser',
     'relevé : P5.7 (patte 51) — firmware : P3.7, RXD1 (patte 35)', 'R2 470 Ω ← pastille T du module'),
    ('6', 'ANT', 'HF_ANT', 'fil qui longe l\'antenne d\'origine ; rôle non établi', '—', 'non utilisée ; JP3 (ouvert) peut la mettre à la masse'),
]


def html(plates, d):
    figs = ''.join('<figure>%s</figure>' % p.svg() for p in plates)
    ck = ''.join('<li class="%s"><b>%s</b> %s</li>' % ('ok' if s == 'OK' else 'warn', s, esc(t)) for s, t in checks(d))
    j1 = ''.join('<tr><td>%s</td><td>%s (<code>%s</code>)</td><td>%s</td><td>%s</td><td>%s</td></tr>'
                 % (n, lab, nt, esc(rel), esc(mcu), esc(use)) for n, lab, nt, rel, mcu, use in J1_ROWS)
    vues = [(n, t) for n, t in (
        ('5_pcb_route.svg', 'Carte routée vue de dessous : pistes, vias, repères et signaux'),
        ('../%s_3d_dessous.png' % G.NAME, 'Vue 3D KiCad, dessous (côté composants) ; le module GEPRC n\'a pas de modèle 3D, seule sa barrette apparaît'),
        ('pcb_3d_perspective.png', 'Vue 3D KiCad, dessous en perspective'),
        ('../%s_3d_dessus.png' % G.NAME, 'Vue 3D KiCad, dessus : plan de masse, sérigraphie et soudures des connecteurs'))
            if os.path.exists(os.path.join(OUT, n))]
    imgs = ''.join('<figure><img src="%s" alt="%s"><figcaption>%s</figcaption></figure>' % (n, esc(t), esc(t)) for n, t in vues)
    lw, lh = LOGO.size(B.LOGO_H)
    n_smd = sum(1 for r in smd(d) if d.lcsc.get(r))
    n_ref = len(set(d.lcsc[r] for r in smd(d) if d.lcsc.get(r)))
    return """<!doctype html><html lang="fr"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>Implantation module ELRS</title>
<style>
:root{--bg:#eef0f2;--fg:#1d2329;--mut:#5b6670;--card:#fff;--line:#d4d9de;--hyp:#c0262d;--ok:#1b6e2a}
@media (prefers-color-scheme:dark){:root:not([data-theme=light]){--bg:#16191c;--fg:#e4e7ea;--mut:#9aa4ad;--card:#21262b;--line:#353c43;--hyp:#ff7b74;--ok:#6fd38a}}
:root[data-theme=dark]{--bg:#16191c;--fg:#e4e7ea;--mut:#9aa4ad;--card:#21262b;--line:#353c43;--hyp:#ff7b74;--ok:#6fd38a}
body{margin:0;background:var(--bg);color:var(--fg);font:15px/1.5 system-ui,-apple-system,Segoe UI,sans-serif}
main{max-width:1180px;margin:0 auto;padding:24px 16px 60px}
h1{font-size:22px;margin:0 0 4px} h2{font-size:17px;margin:32px 0 8px} p{color:var(--mut);margin:4px 0 12px}
a{color:inherit}
figure{margin:0 0 18px;background:#fff;border:1px solid var(--line);border-radius:6px;overflow:auto}
figure svg,figure img{display:block;width:100%%;height:auto;min-width:720px} figcaption{padding:6px 10px;color:#5b6670;font-size:13px;border-top:1px solid #d4d9de}
table{border-collapse:collapse;width:100%%;background:var(--card);font-size:13px}
td,th{border-bottom:1px solid var(--line);padding:4px 8px;text-align:left;vertical-align:top}
tr.hyp td:nth-child(3),tr.fig td:nth-child(3){color:var(--hyp);font-weight:600} tr.mes td:nth-child(3){color:var(--ok)}
tr.ext td:nth-child(5){color:var(--hyp);font-weight:600}
.tw{overflow-x:auto} ul{padding-left:18px} li{margin:0 0 6px} .hypt{color:var(--hyp);font-weight:600} li.warn b{color:var(--hyp)} li.ok b{color:var(--ok)}
</style></head><body><main>
<h1>Module HF ExpressLRS pour la baie de la Royal evo / ROYALpro : plans d'implantation (v%(rev)s)</h1>
<p>Plans générés par <code>tools/gen_module_elrs_plans.py</code> à partir des cotes de <code>gen_module_elrs.py</code> et de la carte routée.
Cotes en mm. En rouge : hypothèses à confirmer (pas du 3 points, épaisseur du module, place de la prise UFL). Carte jamais fabriquée.</p>
<p>Depuis la v0.3, la carte ne reprend plus tout le contour du module d'origine (%(w)s × %(ho)s), plus grand que nécessaire : elle en garde la largeur
et la place des deux connecteurs, rabotée de %(trim)s mm en haut et de %(trimb)s mm en bas, soit %(w)s × %(h)s mm. Le montage a été validé le %(releve)s sur le gabarit en papier de la v0.2.</p>
<p>Voir aussi : <a href="../%(name)s.pdf">schéma</a>, cuivre et sérigraphie du <a href="../%(name)s_pcb_dessus.pdf">dessus</a> et du
<a href="../%(name)s_pcb_dessous.pdf">dessous</a>, dossier de fabrication <code>jlcpcb/</code>, et le <code>README.md</code> du dossier pour le principe et les essais à faire.
Pour contrôler la carte dans la radio avant de la commander : <a href="gabarit_1-1.pdf">gabarit à l'échelle 1:1</a>, une feuille A4 à imprimer à 100 %%.</p>
%(figs)s
<h2>Raccordement : brochage de la baie (relevé du %(releve)s)</h2>
<p>Carte vue de dessus, en place dans la radio : J1 est à gauche, sa broche 1 en haut. Sur la carte, la sérigraphie des deux faces porte les noms courts.</p>
<div class="tw"><table><tr><th>broche de J1</th><th>signal</th><th>relevé sur la carte mère</th><th>MSP430F149</th><th>sur la carte ELRS</th></tr>
%(j1)s</table></div>
<p><span class="hypt">Broches du microcontrôleur à recompter.</span> Les trois pattes relevées (50, 36, 51) sont exactement 16 rangs après celles que le firmware
pilote pour la baie (34, 20, 35), soit un côté du boîtier : le comptage est sans doute parti du mauvais coin. La carte est la même dans les deux cas ;
c'est le firmware qui en dépend.</p>
<p>Broche 5, relevé complété le %(releve)s : la résistance série va droit au microcontrôleur. Le SOT23 a sa patte seule sur cette piste, une patte à la masse
et la dernière sans piste visible : c'est le câblage d'une diode de protection, probablement une Zener (le marquage W9 désigne une BZX84C4V3, 4,3 V, chez
ON Semiconductor, une 5,1 V chez d'autres fabricants ; le T serait un code de date). Rien n'est inversé : la pastille T du module va à la broche 5
par R2, sans inverseur (celui de la première v0.2 a été retiré). La résistance série mesure 1 kΩ : avec R2 et la capacité de la diode (450 pF au plus),
la constante de temps est d'environ 0,66 µs, sans effet à 115 200 bauds (bit de 8,7 µs) et acceptable à 400 000 (bit de 2,5 µs).</p>
<p>J2 (3 points, à droite) : les trois broches vont au plan de masse. Module GEPRC (J3) : pastilles G, 5V, T, R, la pastille G est carrée ;
brochage et coin de la prise UFL (au bout opposé aux pastilles, du côté de R) contrôlés sur le module le 07/12/2026 ;
T est la sortie série du module (GPIO1 de l'ESP8285), R son entrée (GPIO3). J4 (non monté) reprend T, R et la masse pour un adaptateur USB-série ou un analyseur logique.</p>
<h2>Ponts de soudure</h2>
<div class="tw"><table><tr><th>pont</th><th>état d'origine</th><th>autre position</th></tr>
<tr><td>JP1</td><td>fermé côté <b>EN</b> : le 5 V n'existe que si la broche 2 de la baie est à l'état haut (R3 10 kΩ en série, R4 100 kΩ au rappel : une broche en l'air coupe le module)</td><td>côté <b>ON</b> : 5 V présent dès que la radio est allumée, pour les essais sur table</td></tr>
<tr><td>JP3</td><td><b>ouvert</b> : broche 6 en l'air</td><td>fermé : broche 6 à la masse (essai)</td></tr></table></div>
<p>Les deux ponts et la LED D2 sont sous la carte : pour changer un pont ou voir la LED, il faut sortir la carte de la baie.</p>
<h2>Carte routée (projet KiCad <code>%(name)s</code>)</h2>
<p>Deux couches, FR4 1,6 mm, %(w)s × %(h)s mm. Toutes les empreintes et toutes les pistes sont dessous ; le dessus, interdit au routeur, est un plan de masse plein.
Le dessous est lui aussi rempli de masse entre les pistes ; les deux plans sont reliés par %(nvia)d vias. Routage par Freerouting : il change à chaque génération complète,
ces images sont celles de la carte présente dans le dossier.</p>
%(imgs)s
<h2>Marquage</h2>
<p>La sérigraphie est en anglais. Dessus : logo Electro Créa (bobine et « ELECTRO CREA », %(lw)s × %(lh)s mm), « OpenRoyal », « ELRS module v%(rev)s » et
« Royal evo / ROYALpro shield ». Dessous : « OpenRoyal ELRS v%(rev)s » et la date <b>%(date)s</b>. La date est <code>DATE</code> dans <code>gen_module_elrs.py</code> ;
le logo vient de <code>tools/logo_electrocrea.py</code>. Pour ne refaire que le marquage, sans rerouter : <code>tools/build_module_elrs.sh --marquage</code>.</p>
<p>Aucun emplacement <code>JLCJLCJLCJLC</code> : à la commande JLCPCB, choisir l'option « Remove Order Number », sinon le numéro de commande est imprimé à un endroit choisi par le fabricant.</p>
<h2>Nomenclature</h2>
<p>Assemblage JLCPCB d'une seule face, celle du dessous : %(nsmd)d composants, %(nref)d références, dont trois « extended » (frais de mise en place par référence).
Fichiers à déposer : <code>jlcpcb/%(name)s_gerbers.zip</code>, <code>_bom.csv</code>, <code>_cpl.csv</code>.
L'orientation de U1, D1 et D2 a été contrôlée dans l'aperçu de placement de JLCPCB le 07/12/2026.</p>
<div class="tw"><table><tr><th>repères</th><th>valeur</th><th>boîtier</th><th>code LCSC</th><th>catalogue</th><th>montage</th></tr>
%(bom)s</table></div>
<h2>Contrôles</h2><ul>%(ck)s</ul>
<h2>À vérifier avant de commander</h2><ul>
<li class="warn"><b>µC</b> recompter les pattes du microcontrôleur depuis le repère de la patte 1 et confirmer 34 / 20 / 35.</li>
<li class="warn"><b>Module</b> essayer sur table, module seul, le flashage d'un récepteur en émetteur (« RX as TX ») avant de le souder : ni la procédure ni la polarité n'ont pu être confirmées.</li>
<li class="warn"><b>Câble</b> vérifier que le cordon d'antenne passe entre le module et la carte mère sans être pincé.</li></ul>
<h2>Paramètres</h2><div class="tw"><table><tr><th>clé</th><th>valeur</th><th>source</th><th>désignation</th></tr>%(params)s</table></div>
</main></body></html>""" % dict(rev=G.REV, name=G.NAME, figs=figs, releve=RELEVE, j1=j1, nvia=len(d.vias), imgs=imgs,
                               lw=nb(lw, 1), lh=nb(lh, 1), date=G.DATE, w=nb(W), h=nb(H), ho=nb(HO), trim=nb(TRIM), trimb=nb(G.TRIM_BOTTOM), nsmd=n_smd, nref=n_ref, bom=bom_rows(d), ck=ck,
                               params=params())


def main():
    os.makedirs(OUT, exist_ok=True)
    d = load()
    plates = [plate_cotes(d), plate_implantation(d), plate_hauteurs(d), plate_raccordement(d)]
    names = ['1_cotes', '2_implantation_dessous', '3_hauteurs', '4_raccordement']
    for n, p in zip(names, plates):
        open(os.path.join(OUT, n + '.svg'), 'w').write(p.svg())
    open(os.path.join(OUT, '5_pcb_route.svg'), 'w').write(plate_route(d))
    gabarit = write_gabarit(d)
    open(os.path.join(OUT, 'index.html'), 'w').write(html(plates, d))
    todo = [t for s, t in checks(d) if s != 'OK']
    print('plans : %s (%d planches) ; contrôles : %d OK, %d à voir' % (os.path.join(OUT, 'index.html'), len(names) + 1,
                                                                    len(checks(d)) - len(todo), len(todo)))
    print('gabarit à l\'échelle 1 : %s' % gabarit)


plans = main
