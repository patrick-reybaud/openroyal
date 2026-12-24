"""Partie PCB de gen_module_elrs.py : à lancer avec le Python fourni par KiCad (module pcbnew).

    pcb : carte placée (non routée) + export Specctra .dsn pour Freerouting
    ses : reprise du routage Freerouting (.ses), vias et plans de masse, enregistrement
    jlc : nomenclature et fichier de placement au format JLCPCB

Tout est monté sous la carte. Le routage se fait donc sur la couche du dessous, et le dessus, interdit à
Freerouting, reste un plan de masse d'un seul tenant. La masse n'est pas confiée à Freerouting : elle passe par
les deux plans, reliés par des vias. Un via est réservé contre chaque pastille CMS de masse avant le routage,
d'autres sont semés après.

Toutes les coordonnées sont en mm dans la carte, origine en haut à gauche, carte vue de dessus (les composants
du dessous sont donc vus par transparence).
"""
import csv, math, os, re
import pcbnew
from pcbnew import VECTOR2I, FromMM, ToMM

import gen_module_elrs as G
import logo_electrocrea as LOGO

PCB = os.path.join(G.OUT_DIR, G.NAME + '.kicad_pcb')
NET = os.path.join(G.OUT_DIR, 'build', G.NAME + '.net')
DSN = os.path.join(G.OUT_DIR, 'build', G.NAME + '.dsn')
SES = os.path.join(G.OUT_DIR, 'build', G.NAME + '.ses')
JLC_DIR = os.path.join(G.OUT_DIR, 'jlcpcb')
OX, OY = 100.0, 80.0          # position du coin haut gauche de la carte dans la page
DNP = {'J4'}
W, H, P = G.BOARD_W, G.BOARD_H, G.BAY_PITCH
T = G.TRIM_TOP                # rabot du haut : cote d'origine - T = cote dans la carte
VIA_D, VIA_DRILL = 0.8, 0.4
ROUTED, PLANE = pcbnew.B_Cu, pcbnew.F_Cu      # couche des pistes, couche laissée au plan de masse

J1X, J1Y = G.J1_X, G.J1_Y
J2X, J2Y = G.J2_X, G.J2_Y
MX, MY = G.MOD_X, G.MOD_Y                       # pastille G du module ; 5V, T, R à sa gauche
CX = MX - 1.5 * P                               # axe du module
J4X, J4Y = round(CX - 8.4, 2), MY + 2 * P       # embase de service, à gauche du module : G en bas, puis R, T en haut
# contour du module, vu de dessus : pastilles en haut, prise UFL en bas à gauche (côté de la pastille R)
MOD_X1, MOD_X2 = CX - G.MODULE_W / 2, CX + G.MODULE_W / 2
MOD_Y1 = MY - G.MODULE_PAD_EDGE
MOD_Y2 = MOD_Y1 + G.MODULE_L
UFL = (MOD_X1 + G.MODULE_UFL[0], MOD_Y2 - G.MODULE_UFL[1])
TIE_X = sum(h[0] for h in G.TIE_HOLES) / 2
TIE_Y = G.TIE_HOLES[0][1]

# ref -> (x, y, orientation). Orientation : None = connecteur, déduite de EXPECT ;
# (pastille, côté) = cette pastille est du côté indiqué par rapport au centre (L, R, U, D, ou un coin UL, UR…).
PLACE = {
    'J1': (J1X, J1Y, None), 'J2': (J2X, J2Y, None), 'J3': (MX, MY, None), 'J4': (J4X, J4Y, None),
    'H1': G.TIE_HOLES[0] + (0,), 'H2': G.TIE_HOLES[1] + (0,),
    # côté baie : séries en ligne avec les broches 1 et 2, pont de la broche 6
    'R1': (8.6, J1Y, ('1', 'L')), 'R3': (8.175, J1Y + P, ('1', 'L')), 'JP3': (8.6, J1Y + 5 * P, ('1', 'L')),
    # alimentation : de la broche 3 vers la droite. HF_EN passe sous F1, entre ses pastilles.
    'F1': (9.0, J1Y + 2 * P, ('1', 'L')), 'D1': (14.6, J1Y + 2 * P, ('2', 'L')),
    'U1': (24.0, 20.0 - T, ('3', 'UL')), 'C1': (24.0, 16.7 - T, ('1', 'L')), 'C2': (24.0, 14.8 - T, ('1', 'L')),
    'C3': (26.0, 22.7 - T, ('1', 'L')), 'L1': (30.0, 19.8 - T, ('1', 'L')),
    'C4': (34.0, 19.8 - T, ('2', 'U')), 'C5': (36.3, 19.8 - T, ('2', 'U')),
    'R6': (34.4, 23.8 - T, ('1', 'L')), 'D2': (38.2, 23.8 - T, ('2', 'L')),
    # validation du 5 V, sous la ligne d'alimentation
    'JP1': (14.0, 23.0 - T, ('1', 'D')), 'R5': (17.2, 21.3 - T, ('1', 'L')), 'R4': (20.8, 23.0 - T, ('1', 'U')),
    # module : rien au-dessus des pastilles, pour que le bord haut passe près de la barrette. La résistance du
    # retour série est à gauche de J4, le découplage à droite du module, au-dessus de J2 ; rien sous le module.
    # Pastilles +5 V de C6 et C7 vers le bas : leur piste passe sous la pastille G. Par-dessus, entre la pastille
    # et le bord, Freerouting échoue une fois sur trois (il garde ses pistes loin du bord).
    'R2': (J4X - 3.8, MY, ('1', 'R')),
    'C7': (MOD_X2 + 1.5, MY, ('1', 'D')), 'C6': (MOD_X2 + 3.6, MY, ('1', 'D')),
}
# position attendue de la pastille 1 et de la dernière (contrôle des cotes relevées et de l'orientation)
EXPECT = {
    'J1': ((J1X, J1Y), (J1X, J1Y + 5 * P)),
    'J2': ((J2X, J2Y), (J2X, J2Y + 2 * P)),
    'J3': ((MX, MY), (MX - 3 * P, MY)),
    'J4': ((J4X, J4Y), (J4X, J4Y - 2 * P)),
}
# via de masse collé à une pastille CMS : (référence, pastille, côté où poser le via)
GND_VIAS = [
    ('U1', '4', 'U'), ('C1', '2', 'R'), ('C2', '2', 'R'), ('C4', '2', 'U'), ('C5', '2', 'U'),
    ('C6', '2', 'U'), ('C7', '2', 'U'), ('R4', '2', 'D'), ('JP3', '2', 'R'), ('D2', '1', 'R'),
]
# texte de référence : décalage par rapport au centre de l'empreinte (mm) ; absent = masqué
REFPOS = {
    'R1': (0, -1.5), 'R3': (2.9, 0), 'F1': (0, 1.95), 'D1': (0, -1.95), 'JP3': (0, 2.0),
    'JP1': (2.7, 2.0), 'R5': (0.4, 1.5), 'R4': (0, 3.2),
    'U1': (0, 4.6), 'C1': (-2.9, 0), 'C2': (-2.7, 0), 'C3': (2.9, 0.6), 'L1': (0, -2.9), 'C4': (0, -3.6), 'C5': (0, -3.6),
    'R6': (0, 1.5), 'D2': (0, 1.7),
    'R2': (-3.0, 0), 'C6': (2.3, 0), 'C7': (0, 3.7),
    'J4': (0, 2.3),
}
SIDES = {'L': (-1, 0), 'R': (1, 0), 'U': (0, -1), 'D': (0, 1), 'UL': (-1, -1), 'UR': (1, -1), 'DL': (-1, 1), 'DR': (1, 1)}


def mm(x, y):
    return VECTOR2I(FromMM(OX + x), FromMM(OY + y))


def xy(v):
    """Position pcbnew -> mm dans la carte."""
    return (ToMM(v.x) - OX, ToMM(v.y) - OY)


def read_netlist():
    r = G.sx_parse(open(NET).read())[0]
    comps, nets = {}, {}
    for c in G.sx_find(G.sx_find(r, 'components')[0], 'comp'):
        ref = G.unq(G.sx_find(c, 'ref')[0][1])
        props = {G.unq(G.sx_find(p, 'name')[0][1]): G.unq(G.sx_find(p, 'value')[0][1])
                 for p in G.sx_find(c, 'property') if G.sx_find(p, 'value')}
        comps[ref] = dict(value=G.unq(G.sx_find(c, 'value')[0][1]),
                          footprint=G.unq(G.sx_find(c, 'footprint')[0][1]),
                          uuid=G.unq(G.sx_find(c, 'tstamps')[0][1]),
                          lcsc=props.get('LCSC', ''))
    for n in G.sx_find(G.sx_find(r, 'nets')[0], 'net'):
        name = G.unq(G.sx_find(n, 'name')[0][1])
        for node in G.sx_find(n, 'node'):
            nets[(G.unq(G.sx_find(node, 'ref')[0][1]), G.unq(G.sx_find(node, 'pin')[0][1]))] = name
    return comps, nets


def text(board, s, x, y, size=1.0, layer=pcbnew.F_SilkS, angle=0, thick=None):
    """Texte de sérigraphie ; sur une couche du dessous il est écrit en miroir, donc lisible carte retournée."""
    t = pcbnew.PCB_TEXT(board)
    t.SetText(s)
    t.SetLayer(layer)
    t.SetPosition(mm(x, y))
    t.SetTextSize(VECTOR2I(FromMM(size), FromMM(size)))
    t.SetTextThickness(FromMM(thick or max(0.12, size * 0.15)))
    t.SetTextAngleDegrees(angle)
    if layer in (pcbnew.B_SilkS, pcbnew.B_Fab):
        t.SetMirrored(True)
    board.Add(t)
    return t


def both(board, s, x, y, size=1.0):
    """Même texte sur les deux faces."""
    text(board, s, x, y, size)
    text(board, s, x, y, size, layer=pcbnew.B_SilkS)


def under(board, s, x, y, size=0.8):
    return text(board, s, x, y, size, layer=pcbnew.B_SilkS)


def line(board, x1, y1, x2, y2, layer, w=0.1):
    s = pcbnew.PCB_SHAPE(board)
    s.SetShape(pcbnew.SHAPE_T_SEGMENT)
    s.SetStart(mm(x1, y1))
    s.SetEnd(mm(x2, y2))
    s.SetLayer(layer)
    s.SetWidth(FromMM(w))
    board.Add(s)


def rect(board, x1, y1, x2, y2, layer, w=0.1):
    for a, b in (((x1, y1), (x2, y1)), ((x2, y1), (x2, y2)), ((x2, y2), (x1, y2)), ((x1, y2), (x1, y1))):
        line(board, a[0], a[1], b[0], b[1], layer, w)


def circle(board, x, y, r, layer, w=0.1):
    s = pcbnew.PCB_SHAPE(board)
    s.SetShape(pcbnew.SHAPE_T_CIRCLE)
    s.SetCenter(mm(x, y))
    s.SetEnd(mm(x + r, y))
    s.SetLayer(layer)
    s.SetWidth(FromMM(w))
    board.Add(s)


def outline(board):
    """Contour de la carte, à coins arrondis."""
    r = G.CORNER_R
    for a, b in (((r, 0), (W - r, 0)), ((W, r), (W, H - r)), ((W - r, H), (r, H)), ((0, H - r), (0, r))):
        line(board, a[0], a[1], b[0], b[1], pcbnew.Edge_Cuts, 0.1)
    k = r * (1 - math.sqrt(0.5))
    for (sx, sy), (ex, ey), (mx_, my_) in (
            ((0, r), (r, 0), (k, k)), ((W - r, 0), (W, r), (W - k, k)),
            ((W, H - r), (W - r, H), (W - k, H - k)), ((r, H), (0, H - r), (k, H - k))):
        s = pcbnew.PCB_SHAPE(board)
        s.SetShape(pcbnew.SHAPE_T_ARC)
        s.SetArcGeometry(mm(sx, sy), mm(mx_, my_), mm(ex, ey))
        s.SetLayer(pcbnew.Edge_Cuts)
        s.SetWidth(FromMM(0.1))
        board.Add(s)


def orient(fp, spec, x, y):
    """Tourne l'empreinte pour que la pastille désignée soit du côté voulu."""
    num, side = spec
    for r in (0, 90, 180, 270):
        fp.SetOrientationDegrees(r)
        px, py = xy(fp.FindPadByNumber(num).GetPosition())
        got = tuple(0 if abs(d) < 0.05 else (1 if d > 0 else -1) for d in (px - x, py - y))
        if got == SIDES[side]:
            return
    raise AssertionError('orientation introuvable : %s %s' % (fp.GetReference(), spec))


def gnd_via_points(board):
    """[(pastille, (x, y) du via)] : via posé contre la pastille, du côté demandé."""
    out = []
    for ref, num, side in GND_VIAS:
        pad = board.FindFootprintByReference(ref).FindPadByNumber(num)
        assert pad.GetNetname() == 'GND', (ref, num, pad.GetNetname())
        bb = pad.GetBoundingBox()
        px, py = xy(pad.GetPosition())
        dx, dy = SIDES[side]
        half = ToMM(bb.GetWidth()) / 2 if dx else ToMM(bb.GetHeight()) / 2
        d = half + VIA_D / 2 + 0.1
        out.append((pad, (round(px + dx * d, 3), round(py + dy * d, 3))))
    return out


def add_via(board, x, y, net):
    v = pcbnew.PCB_VIA(board)
    v.SetPosition(mm(x, y))
    v.SetWidth(pcbnew.F_Cu, FromMM(VIA_D))
    v.SetDrill(FromMM(VIA_DRILL))
    v.SetLayerPair(pcbnew.F_Cu, pcbnew.B_Cu)
    v.SetNet(net)
    board.Add(v)
    return v


def add_track(board, a, b, net, layer, width=0.4):
    t = pcbnew.PCB_TRACK(board)
    t.SetStart(mm(*a))
    t.SetEnd(mm(*b))
    t.SetWidth(FromMM(width))
    t.SetLayer(layer)
    t.SetNet(net)
    board.Add(t)


def patch_dsn(board):
    """Retire la masse du routage, réserve la place des vias de masse et interdit la couche du plan."""
    s = open(DSN).read()
    s, n = re.subn(r'\(net GND\s+\(pins[^)]*\)\s*\)', '(net GND)', s)
    assert n == 1, 'net GND introuvable dans le DSN'
    keep = []
    vias = gnd_via_points(board)
    for _pad, (x, y) in vias:
        r = VIA_D / 2 + 0.25
        pts = ' '.join('%d %d' % (round((OX + x + r * math.cos(a)) * 1000), round(-(OY + y + r * math.sin(a)) * 1000))
                       for a in [2 * math.pi * i / 16 for i in range(17)])
        for layer in ('F.Cu', 'B.Cu'):
            keep.append('    (keepout "" (polygon %s 0 %s))' % (layer, pts))
    for k in range(5):            # pas de piste entre deux broches de J1
        y1, y2 = J1Y + P * k + 0.9, J1Y + P * (k + 1) - 0.9
        pts = ' '.join('%d %d' % (round((OX + x) * 1000), round(-(OY + y) * 1000))
                       for x, y in ((J1X - 0.6, y1), (J1X + 0.6, y1), (J1X + 0.6, y2), (J1X - 0.6, y2), (J1X - 0.6, y1)))
        keep.append('    (keepout "" (polygon %s 0 %s))' % (board.GetLayerName(ROUTED), pts))
    box = ' '.join('%d %d' % (round((OX + x) * 1000), round(-(OY + y) * 1000))
                   for x, y in ((0, 0), (W, 0), (W, H), (0, H), (0, 0)))
    keep.append('    (keepout "" (polygon %s 0 %s))' % (board.GetLayerName(PLANE), box))
    i = s.index('    (via "Via')
    s = s[:i] + '\n'.join(keep) + '\n' + s[i:]
    open(DSN, 'w').write(s)
    return len(vias)


def pcb():
    comps, nets = read_netlist()
    missing = set(comps) - set(PLACE)
    assert not missing, 'composants sans position : %s' % missing
    if os.path.exists(PCB):
        os.remove(PCB)
    board = pcbnew.NewBoard(PCB)
    netinfo = {}
    for name in sorted(set(nets.values())):
        ni = pcbnew.NETINFO_ITEM(board, name)
        board.Add(ni)
        netinfo[name] = ni

    for ref, c in sorted(comps.items()):
        lib, name = c['footprint'].split(':')
        fp = pcbnew.FootprintLoad(os.path.join(G.FP_DIR, lib + '.pretty'), name)
        fp.SetFPID(pcbnew.LIB_ID(lib, name))
        fp.SetReference(ref)
        fp.SetValue(c['value'])
        fp.SetPath(pcbnew.KIID_PATH('/' + c['uuid']))
        x, y, spec = PLACE[ref]
        board.Add(fp)
        fp.SetPosition(mm(x, y))
        fp.Flip(mm(x, y), pcbnew.FLIP_DIRECTION_LEFT_RIGHT)         # tout est sous la carte
        if spec is None:          # connecteur : chercher l'orientation qui met ses broches aux cotes voulues
            want = EXPECT[ref]
            last = str(len(list(fp.Pads())))
            for r in (0, 90, 180, 270):
                fp.SetOrientationDegrees(r)
                pads = {p.GetNumber(): xy(p.GetPosition()) for p in fp.Pads()}
                ok = all(abs(pads[n][0] - w[0]) < 0.01 and abs(pads[n][1] - w[1]) < 0.01
                         for n, w in (('1', want[0]), (last, want[1])))
                if ok:
                    break
            assert ok, ref
        elif isinstance(spec, tuple):
            orient(fp, spec, x, y)
        else:
            fp.SetOrientationDegrees(spec)
        if ref in DNP:
            fp.SetDNP(True)
        if c['lcsc']:
            fp.SetField('LCSC', c['lcsc'])
            fp.GetField('LCSC').SetVisible(False)
        for pad in fp.Pads():
            n = nets.get((ref, pad.GetNumber()))
            if n:
                pad.SetNet(netinfo[n])
        fp.Reference().SetTextSize(VECTOR2I(FromMM(0.8), FromMM(0.8)))
        fp.Reference().SetTextThickness(FromMM(0.13))
        if ref in REFPOS:
            fp.Reference().SetPosition(mm(x + REFPOS[ref][0], y + REFPOS[ref][1]))
            fp.Reference().SetTextAngleDegrees(0)
        else:
            fp.Reference().SetVisible(False)

    outline(board)

    # ---- sérigraphie, en anglais. Les deux faces : broches de la baie
    for k, lab in enumerate(['TXD', 'EN', 'BAT', 'GND', 'RXD', 'ANT']):
        both(board, lab, 1.85, J1Y + P * k, 0.8)
    both(board, '1', J1X, J1Y - 2.4, 1.0)
    both(board, 'J1', J1X, J1Y + 5 * P + 2.6, 1.0)
    both(board, 'J2', J2X - 0.2, J2Y + 2 * P + 2.6, 1.0)
    both(board, 'GND', J2X - 0.5, J2Y - 2.4, 0.8)
    both(board, 'cable tie', TIE_X + 9.2, TIE_Y + 0.2, 0.8)        # à droite des trous

    # ---- dessus (nu) : repères de ce qui est monté dessous, noms des pastilles à souder ou à mesurer
    for cx, sx in ((MOD_X1, 1), (MOD_X2, -1)):
        line(board, cx, MOD_Y2, cx + sx * 2.0, MOD_Y2, pcbnew.F_SilkS, 0.12)
        line(board, cx, MOD_Y2, cx, MOD_Y2 - 2.0, pcbnew.F_SilkS, 0.12)
        line(board, cx, MOD_Y1, cx, MOD_Y1 + 2.0, pcbnew.F_SilkS, 0.12)
    text(board, 'GEPRC ELRS', CX, MOD_Y1 + 8.5, 1.0)
    circle(board, UFL[0], UFL[1], 1.3, pcbnew.F_SilkS, 0.12)
    text(board, 'UFL', UFL[0] + 3.0, UFL[1], 0.8)
    for i, (_net, lab) in enumerate(G.MODULE_PADS):
        text(board, lab, MX - P * i, MY - 1.7, 0.8)
    for i, lab in enumerate(['G', 'R', 'T']):
        text(board, lab, J4X - 1.9, J4Y - P * i, 0.8)
    text(board, 'J4', J4X, J4Y + 2.3, 0.8)
    text(board, 'OpenRoyal', TITLE_X, 10.8, 1.2)                # titre au centre, sous le logo, au-dessus des trous du collier
    text(board, 'ELRS module v%s' % G.REV, TITLE_X, 12.8, 1.0)
    text(board, 'Royal evo / ROYALpro shield', TITLE_X, 14.6, 0.8)

    # ---- dessous : pont de validation (côté fermé d'origine : EN), module, titre
    under(board, 'EN', 11.2, 25.4 - T)
    under(board, 'ON', 11.4, 21.6 - T)
    under(board, '5V', 41.3, 25.4 - T)
    for a, b in (((MOD_X1, MOD_Y1), (MOD_X1, MOD_Y2)), ((MOD_X1, MOD_Y2), (MOD_X2, MOD_Y2)), ((MOD_X2, MOD_Y2), (MOD_X2, MOD_Y1))):
        line(board, a[0], a[1], b[0], b[1], pcbnew.B_SilkS, 0.12)     # contour ouvert côté barrette
    rect(board, MOD_X1, MOD_Y1, MOD_X2, MOD_Y2, pcbnew.B_Fab, 0.1)
    circle(board, UFL[0], UFL[1], 1.3, pcbnew.B_SilkS, 0.12)
    circle(board, UFL[0], UFL[1], 1.3, pcbnew.B_Fab, 0.1)
    under(board, 'UFL', UFL[0] + 3.2, UFL[1])
    under(board, 'GEPRC ELRS', CX, MOD_Y1 + 6.3, 1.0)
    under(board, 'Nano PA100', CX, MOD_Y1 + 8.1, 1.0)
    under(board, 'UFL side', CX, MOD_Y1 + 10.3)
    under(board, 'visible', CX, MOD_Y1 + 11.6)
    for i, (_net, lab) in enumerate(G.MODULE_PADS):
        under(board, lab, MX - P * i, MY + 2.4)
    under(board, 'OpenRoyal ELRS v%s' % G.REV, UNDER_X, H - 4.2, 0.9)   # titre en bas à gauche des trous du collier
    add_marquage(board)

    os.makedirs(os.path.dirname(DSN), exist_ok=True)
    pcbnew.SaveBoard(PCB, board)
    board = pcbnew.LoadBoard(PCB)
    if os.path.exists(DSN):
        os.remove(DSN)
    ok = pcbnew.ExportSpecctraDSN(board, DSN)
    n = patch_dsn(board) if ok else 0
    print('carte placée :', len(comps), 'empreintes, toutes dessous ; DSN', 'ok' if ok else 'ECHEC',
          '; vias de masse réservés :', n)


MARK_GROUP = 'marquage_electro_crea'
LOGO_X, LOGO_Y, LOGO_H = 22.0, 5.0, 5.0       # logo Electro Créa sur le dessus nu : centre et hauteur (mm)
TITLE_X, UNDER_X = 22.0, 18.0                 # axe du titre du dessus, axe du titre et de la date du dessous


def add_marquage(board):
    """Logo Electro Créa sur le dessus, date sous le titre du dessous ; le tout dans un groupe, pour pouvoir le refaire."""
    grp = pcbnew.PCB_GROUP(board)
    grp.SetName(MARK_GROUP)
    board.Add(grp)
    for poly in LOGO.polygons(LOGO_X, LOGO_Y, LOGO_H):
        sh = pcbnew.PCB_SHAPE(board)
        sh.SetShape(pcbnew.SHAPE_T_POLY)
        sh.SetPolyPoints([mm(x, y) for x, y in poly])
        sh.SetFilled(True)
        sh.SetWidth(0)
        sh.SetLayer(pcbnew.F_SilkS)
        board.Add(sh)
        grp.AddItem(sh)
    grp.AddItem(under(board, G.DATE, UNDER_X, H - 2.5))


def marquage():
    """Refait le marquage (logo, date) de la carte existante sans toucher au placement ni au routage.
    Retire aussi l'ancien texte JLCJLCJLCJLC (emplacement du n° de commande JLCPCB)."""
    board = pcbnew.LoadBoard(PCB)
    # Delete et non Remove : avec Remove, Python libère l'objet retiré et la mémoire de KiCad se corrompt (plantage)
    for grp in list(board.Groups()):
        if grp.GetName() == MARK_GROUP:
            for it in list(grp.GetItems()):
                board.Delete(it)
            board.Delete(grp)
    old = [d for d in board.GetDrawings() if d.GetClass() == 'PCB_TEXT' and d.GetLayer() == pcbnew.B_SilkS
           and d.GetText() in ('JLCJLCJLCJLC', G.DATE)]
    for d in old:
        board.Delete(d)
    add_marquage(board)
    pcbnew.SaveBoard(PCB, board)
    print('marquage refait :', PCB)


def gnd_zones(board, gnd):
    """Plans de masse : renvoie (plan de la couche routée, plan de la couche libre)."""
    zones = {}
    for layer in (pcbnew.F_Cu, pcbnew.B_Cu):
        z = pcbnew.ZONE(board)
        z.SetLayer(layer)
        z.SetNet(gnd)
        z.SetZoneName('GND')
        o = z.Outline()
        o.NewOutline()
        for x, y in ((0, 0), (W, 0), (W, H), (0, H)):
            o.Append(FromMM(OX + x), FromMM(OY + y))
        z.SetLocalClearance(FromMM(0.3))
        z.SetMinThickness(FromMM(0.25))
        z.SetThermalReliefGap(FromMM(0.3))
        z.SetThermalReliefSpokeWidth(FromMM(0.5))
        z.SetPadConnection(pcbnew.ZONE_CONNECTION_THT_THERMAL)   # CMS : pleine ; traversants : freins thermiques
        z.SetIslandRemovalMode(pcbnew.ISLAND_REMOVAL_MODE_ALWAYS)
        board.Add(z)
        zones[layer] = z
    return zones[ROUTED], zones[PLANE]


def fill(board):
    pcbnew.ZONE_FILLER(board).Fill(board.Zones())


def free_spot(board):
    """Renvoie un test : le point (x, y) peut-il recevoir un via de masse (hors composants, trous et vias) ?"""
    boxes = []
    for fp in board.GetFootprints():
        if fp.GetReference().startswith('H'):
            continue
        bb = fp.GetCourtyard(pcbnew.B_CrtYd if fp.IsFlipped() else pcbnew.F_CrtYd).BBox()
        if bb.GetWidth() > 0:
            boxes.append((ToMM(bb.GetLeft()) - OX - 0.3, ToMM(bb.GetTop()) - OY - 0.3,
                          ToMM(bb.GetRight()) - OX + 0.3, ToMM(bb.GetBottom()) - OY + 0.3))
    taken = [xy(t.GetPosition()) for t in board.GetTracks() if t.Type() == pcbnew.PCB_VIA_T]
    taken += [xy(p.GetPosition()) for fp in board.GetFootprints() for p in fp.Pads() if p.HasHole()]

    def ok(x, y, dist):
        return (not any(b[0] <= x <= b[2] and b[1] <= y <= b[3] for b in boxes)
                and not any(math.hypot(x - t[0], y - t[1]) < dist for t in taken))
    return ok, taken


RING = [(0, 0)] + [((VIA_D / 2 + 0.35) * math.cos(a), (VIA_D / 2 + 0.35) * math.sin(a))
                   for a in [2 * math.pi * i / 12 for i in range(12)]]


def inside(polys, x, y):
    return all(p.Contains(mm(x + dx, y + dy)) for p in polys for dx, dy in RING)


def stitch(board, gnd, zones, step=6.0):
    """Sème des vias de masse là où les deux plans existent, hors des composants."""
    fills = [z.GetFilledPolysList(z.GetLayer()) for z in zones]
    ok, taken = free_spot(board)
    added = []
    nx, ny = round((W - 4) / step), round((H - 4) / step)
    for i in range(nx + 1):
        for j in range(ny + 1):
            x = 2.0 + (W - 4.0) * i / nx
            y = 2.0 + (H - 4.0) * j / ny
            if ok(x, y, 2.2) and inside(fills, x, y):
                add_via(board, x, y, gnd)
                taken.append((x, y))
                added.append((x, y))
    return added


def rescue_islands(board, gnd, routed, plane, grid=0.5, limit=30):
    """Relie au plan de masse les îlots de cuivre que les pistes ont isolés sur la couche routée : un via par îlot."""
    added = []
    for _ in range(limit):
        linked = pcbnew.SHAPE_POLY_SET(routed.GetFilledPolysList(ROUTED))
        routed.SetIslandRemovalMode(pcbnew.ISLAND_REMOVAL_MODE_NEVER)
        fill(board)
        every = routed.GetFilledPolysList(ROUTED)
        other = plane.GetFilledPolysList(PLANE)
        ok, _taken = free_spot(board)
        spot = None
        for i in range(int((W - 2) / grid) + 1):
            for j in range(int((H - 2) / grid) + 1):
                x, y = 1.0 + i * grid, 1.0 + j * grid
                if not linked.Contains(mm(x, y)) and ok(x, y, 1.5) and inside([every, other], x, y):
                    spot = (x, y)
                    break
            if spot:
                break
        routed.SetIslandRemovalMode(pcbnew.ISLAND_REMOVAL_MODE_ALWAYS)
        if spot:
            add_via(board, spot[0], spot[1], gnd)
            added.append(spot)
        fill(board)
        if not spot:
            break
    return added


def ses():
    board = pcbnew.LoadBoard(PCB)
    ok = pcbnew.ImportSpecctraSES(board, SES)
    assert ok, 'import SES'
    routed = len(list(board.GetTracks()))
    stray = [t for t in board.GetTracks() if t.GetLayer() != ROUTED or t.Type() == pcbnew.PCB_VIA_T]
    assert not stray, 'Freerouting a utilisé la couche réservée au plan de masse'
    gnd = board.FindNet('GND')
    for pad, (x, y) in gnd_via_points(board):
        add_via(board, x, y, gnd)
        add_track(board, xy(pad.GetPosition()), (x, y), gnd, ROUTED)
    zones = gnd_zones(board, gnd)
    fill(board)
    extra = stitch(board, gnd, zones)
    fill(board)
    isl = rescue_islands(board, gnd, *zones)
    pcbnew.SaveBoard(PCB, board)
    print('routage repris : %d segments, tous sur le dessous ; vias de masse : %d contre les pastilles, %d semés, %d pour les îlots'
          % (routed, len(GND_VIAS), len(extra), len(isl)))


# Écart entre l'angle 0 de KiCad et celui des bobines de JLCPCB, par famille de boîtier (degrés).
# TSOT-23-6 : valeur contrôlée le 07/12/2026 dans l'aperçu de placement de JLCPCB, pour U1 (AP63205WU-7, C2071056) ;
# avec 180, le boîtier y apparaissait tourné d'un quart de tour, avec 270 la broche 1 était à l'opposé.
# SOT-23 : valeur habituelle, non contrôlée.
JLC_ROT = [(r'^TSOT-23', 90), (r'^SOT-23', 180)]


def jlc():
    """Nomenclature (BOM) et placement (CPL) des composants CMS, au format JLCPCB."""
    comps, _nets = read_netlist()
    board = pcbnew.LoadBoard(PCB)
    os.makedirs(JLC_DIR, exist_ok=True)
    groups, cpl = {}, []
    for fp in sorted(board.GetFootprints(), key=lambda f: (re.sub(r'\d', '', f.GetReference()), int(re.sub(r'\D', '', f.GetReference()) or 0))):
        ref = fp.GetReference()
        lcsc = comps.get(ref, {}).get('lcsc')
        if not lcsc or fp.IsDNP():
            continue
        assert fp.IsFlipped(), ref
        name = str(fp.GetFPID().GetLibItemName())
        groups.setdefault((comps[ref]['value'], name, lcsc), []).append(ref)
        # face du dessous : JLCPCB compte l'angle carte retournée, et la correction de boîtier change de signe
        rot = 180 - fp.GetOrientationDegrees()
        for pat, d in JLC_ROT:
            if re.match(pat, name):
                rot -= d
                break
        pos = fp.GetPosition()
        cpl.append((ref, '%.3fmm' % ToMM(pos.x), '%.3fmm' % -ToMM(pos.y), 'Bottom', '%g' % (rot % 360)))
    with open(os.path.join(JLC_DIR, G.NAME + '_bom.csv'), 'w', newline='') as f:
        w = csv.writer(f)
        w.writerow(['Comment', 'Designator', 'Footprint', 'LCSC Part #'])
        for (value, name, lcsc), refs in groups.items():
            w.writerow([value, ','.join(refs), name, lcsc])
    with open(os.path.join(JLC_DIR, G.NAME + '_cpl.csv'), 'w', newline='') as f:
        w = csv.writer(f)
        w.writerow(['Designator', 'Mid X', 'Mid Y', 'Layer', 'Rotation'])
        w.writerows(cpl)
    print('JLCPCB : %d composants sur la face du dessous, %d références' % (len(cpl), len(groups)))
