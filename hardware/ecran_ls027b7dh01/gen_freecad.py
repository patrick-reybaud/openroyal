#!/usr/bin/env python3
"""Projet FreeCAD de l'implantation du Sharp LS027B7DH01 dans le logement de l'écran d'origine.

À lancer avec FreeCAD (interface, pour les couleurs et les vues) :
    /Applications/FreeCAD.app/Contents/MacOS/FreeCAD gen_freecad.py
ou sans interface (géométrie, contrôles, coupes et STEP, sans couleurs) :
    /Applications/FreeCAD.app/Contents/Resources/bin/freecadcmd gen_freecad.py

Sorties dans freecad/ :
    ls027_ensemble.FCStd   document FreeCAD : feuille Parametres, coque (hypothèse), écran d'origine,
                           LS027B7DH01 (verres, zone active, FPC plié), adhésif, PCB adaptateur, nappe, gabarit
    ls027_ensemble.step    même ensemble en STEP (pièces visibles)
    ls027b7dh01.step       l'écran Sharp seul, FPC plié compris (modèle 3D de LCD1 dans KiCad)
    nappe_neuve.step       la nappe 7 c. neuve (modèle 3D de LCD1 dans KiCad)
    pcb_adaptateur.step    PCB routé et composants, exporté par KiCad
    coupes_3d.svg          coupes A-A (axe FPC) et B-B (axe nappe) tirées du modèle 3D
    vue_*.png              vues (seulement avec l'interface)

Repère FreeCAD : X = x des plans, Y = H0 - y (Y vers le haut, origine au coin bas-gauche du logement),
Z = -z (Z = 0 sur la face avant du verre, l'écran regarde vers +Z ; vue « Dessus » = vue de face).
Les volumes simples (coque, écran d'origine, couches de verre, adhésif) suivent la feuille Parametres par
des expressions. Le FPC plié, le PCB et le gabarit sont des formes fixes : relancer ce script après une
modification de gen_plans.py ou du PCB.
"""
import os, sys, math, shutil, subprocess, tempfile, re

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import FreeCAD as App
import Part
import gen_plans as gp
import gen_kicad as gk

GUI = App.GuiUp
OUT = os.path.join(HERE, "freecad")
KICAD_PRJ = os.path.join(HERE, "kicad", "adaptateur_ls027")
KICAD_CLI = shutil.which("kicad-cli") or "/Applications/KiCad/KiCad.app/Contents/MacOS/kicad-cli"
V = App.Vector
H0 = gp.H0

# ---------------------------------------------------------------- paramètres
# Paramètres de gen_plans.py, plus les hypothèses propres au modèle 3D.
EXTRA = {
    "CASE_T": (1.5, "hyp", "coque : épaisseur de la face avant autour de la fenêtre (non relevée)"),
    "WALL": (1.2, "hyp", "coque : épaisseur des bords du logement (non relevée)"),
    "POCKET_D": (gp.P["E0"] + gp.P["PCB0_T"], "hyp", "coque : profondeur du logement = dos du PCB d'origine (non relevée)"),
    "POL_T": (0.23, "doc", "LS027 : polariseur avant"),
    "CF_T": (0.7, "doc", "LS027 : verre avant (CF), plus petit que le verre TFT"),
    "TFT_T": (0.6, "doc", "LS027 : verre arrière (TFT), 62,8 × 42,82 ; le FPC est collé sur sa face avant, en bas"),
    "REAR_T": (0.11, "doc", "LS027 : film arrière"),
    "FPC_BOND": (1.2, "hyp", "FPC : longueur collée sur le verre TFT"),
    "NAP_T": (0.1, "hyp", "nappe 7 c. : épaisseur du FFC"),
    "NAP_TAIL": (10.0, "hyp", "nappe 7 c. : longueur dessinée après le coude, vers la carte mère"),
    "NAP_ENG": (3.5, "doc", "nappe 7 c. : longueur engagée dans J1"),
    "J2_SLOT_Z": (0.35, "hyp", "J2 : dessous du FPC dans la fente, au-dessus du dos du PCB (fente 0,3 à 0,7, FPC 0,3)"),
    "J1_SLOT_Z": (0.62, "hyp", "J1 : dessous de la nappe dans la fente, au-dessus du dos du PCB (fente 0,55 à 1,0)"),
    "RAMP_L": (1.5, "hyp", "montée du FPC et de la nappe du PCB à la fente du connecteur, devant la bouche"),
}
PARAMS = dict(gp.PARAMS)
PARAMS.update(EXTRA)
PV = {k: v[0] for k, v in PARAMS.items()}
assert abs(PV["POL_T"] + PV["CF_T"] + PV["TFT_T"] + PV["REAR_T"] - PV["GT"]) < 1e-6

COL = {  # couleurs RVB (0-1) et transparence (0-100)
    "coque": ((0.25, 0.27, 0.30), 70), "orig": ((0.80, 0.60, 0.55), 75), "pol": ((0.20, 0.22, 0.25), 40),
    "cf": ((0.72, 0.85, 0.95), 55), "tft": ((0.60, 0.78, 0.92), 30), "rear": ((0.75, 0.75, 0.72), 0),
    "aa": ((0.10, 0.55, 0.25), 0), "fpc": ((0.85, 0.55, 0.10), 0), "stif": ((0.70, 0.40, 0.05), 0),
    "adh": ((0.95, 0.95, 0.85), 60), "nap": ((0.80, 0.35, 0.15), 0), "jig": ((0.78, 0.70, 0.50), 30),
}


# ---------------------------------------------------------------- outils géométriques (repère des plans -> FreeCAD)
def P3(x, y, z=0.0):
    return V(x, H0 - y, -z)


def box(x0, y0, z0, x1, y1, z1):
    """Parallélépipède donné dans le repère des plans (x, y vers le bas, z vers l'arrière)."""
    xa, xb = sorted((x0, x1)); ya, yb = sorted((y0, y1)); za, zb = sorted((z0, z1))
    return Part.makeBox(xb - xa, yb - ya, zb - za, P3(xa, yb, zb))


def segs_face(segs, z):
    """Contour fermé de gen_plans (M/L/A) -> face plane à la profondeur z."""
    edges, cur, start = [], None, None
    for s in segs:
        if s[0] == 'M':
            cur = start = (s[1], s[2])
        elif s[0] == 'L':
            p = (s[1], s[2])
            if p != cur:
                edges.append(Part.LineSegment(P3(*cur, z), P3(*p, z)).toShape())
            cur = p
        else:
            p = (s[3], s[4])
            edges.append(Part.Arc(P3(*cur, z), P3(s[1], s[2], z), P3(*p, z)).toShape())
            cur = p
    if cur != start:
        edges.append(Part.LineSegment(P3(*cur, z), P3(*start, z)).toShape())
    return Part.Face(Part.Wire(Part.__sortEdges__(edges)))


def slab(segs, z0, z1):
    return segs_face(segs, z0).extrude(V(0, 0, -(z1 - z0)))


def bend(x0, x1, yc, zc, r, t, a0, a1):
    """Pli : secteur annulaire (rayon moyen r, épaisseur t) autour de l'axe X passant par (yc, zc) du repère des plans.
    Angles en degrés dans le plan FreeCAD (Y, Z) : 0 = +Y, 90 = +Z."""
    C = P3(x0, yc, zc)
    def pt(rr, a):
        a = math.radians(a)
        return C + V(0, rr * math.cos(a), rr * math.sin(a))
    ri, ro, am = r - t / 2, r + t / 2, (a0 + a1) / 2
    e = [Part.Arc(pt(ro, a0), pt(ro, am), pt(ro, a1)).toShape(), Part.LineSegment(pt(ro, a1), pt(ri, a1)).toShape(),
         Part.Arc(pt(ri, a1), pt(ri, am), pt(ri, a0)).toShape(), Part.LineSegment(pt(ri, a0), pt(ro, a0)).toShape()]
    return Part.Face(Part.Wire(e)).extrude(V(x1 - x0, 0, 0))


def ramp(x0, x1, y0, y1, z0, z1, t):
    """Bande d'épaisseur t (dessous à z0 en y0, à z1 en y1), de x0 à x1 : montée d'une nappe vers un connecteur."""
    pts = [P3(x0, y0, z0), P3(x0, y1, z1), P3(x0, y1, z1 + t), P3(x0, y0, z0 + t), P3(x0, y0, z0)]
    return Part.Face(Part.makePolygon(pts)).extrude(V(x1 - x0, 0, 0))


# ---------------------------------------------------------------- formes calculées
def fpc_shapes():
    """FPC Sharp plié : collé sur le bord du verre TFT, pli vers l'arrière à 0,8 du verre, traversée de l'encoche,
    pli vers le haut, remontée sur le dos du PCB jusque dans J2. Large de FPC_W sur FPC_BA depuis le verre, puis FPC_TW."""
    P, G, R, t = gp.P, gp.G, gp.R, gp.tF
    xw0, xw1 = gp.FPC_X - P["FPC_W"] / 2, gp.FPC_X + P["FPC_W"] / 2
    xn0, xn1 = gp.FPC_X - P["FPC_TW"] / 2, gp.FPC_X + P["FPC_TW"] / 2
    zf, zb = gp.Z_FPC, gp.z_back
    y_wide_end = (gp.y_v - R) - (P["FPC_BA"] - gp.FPC_LEN_USED_FIXED)    # fin de la partie large, sur le dos du PCB
    parts = [
        box(xw0, G[3] - PV["FPC_BOND"], zf - t / 2, xw1, G[3], zf + t / 2),           # collé sur le verre TFT
        box(xw0, G[3], zf - t / 2, xw1, gp.y_b1, zf + t / 2),                          # sortie du verre
        bend(xw0, xw1, gp.y_b1, zf + R, R, t, 90, 180),                                 # pli 1 vers l'arrière
        box(xw0, gp.y_v - t / 2, zf + R, xw1, gp.y_v + t / 2, zb - R),                  # traversée de l'encoche
        bend(xw0, xw1, gp.y_v - R, zb - R, R, t, 180, 270),                             # pli 2 vers le haut
        box(xw0, y_wide_end, zb - t / 2, xw1, gp.y_v - R, zb + t / 2),                  # partie large sur le dos du PCB
    ]
    # queue : posée sur le PCB, puis montée (avant le raidisseur, rigide) jusqu'à la fente de J2, où entre la partie raidie
    zs, z0 = gp.Z_PCB_R + PV["J2_SLOT_Z"], gp.Z_PCB_R
    y_stif = gp.y_tail_end + P["FPC_STIF"]
    y_r0 = y_stif + PV["RAMP_L"]
    if y_r0 < y_wide_end - 0.8:
        parts.append(box(xn0, y_r0, z0, xn1, y_wide_end, z0 + t))                         # queue sur le PCB
    parts.append(ramp(xn0, xn1, y_r0, y_stif, z0, zs, t))                                # montée
    parts.append(box(xn0, gp.y_tail_end, zs, xn1, y_stif, zs + t))                       # partie raidie
    stif = box(xn0, gp.y_tail_end, zs + t, xn1, y_stif, zs + P["FPC_TT"])
    return parts[0].multiFuse(parts[1:]).removeSplitter(), stif


def nappe_shape(z_surface, y_start):
    """Nappe 7 c. couchée sur une face arrière (z_surface) depuis y_start, coudée vers l'arrière à NAP_Y."""
    P = gp.P
    x0, x1 = gp.NAP_XF - P["NAP_W"] / 2, gp.NAP_XF + P["NAP_W"] / 2
    t, rb = PV["NAP_T"], P["J1_RB"]
    zn = z_surface + t / 2
    yc, zc = P["NAP_Y"] - rb, zn + rb
    y_m = gp.J1_ENTRY                                    # devant la bouche de J1 : montée vers la fente
    zs = z_surface + PV["J1_SLOT_Z"]
    a = box(x0, y_m + PV["RAMP_L"], zn - t / 2, x1, yc, zn + t / 2)
    r = ramp(x0, x1, y_m + PV["RAMP_L"], y_m, z_surface, zs, t)
    e = box(x0, y_start, zs, x1, y_m, zs + t)            # partie engagée dans J1
    b = bend(x0, x1, yc, zc, rb, t, 90, 180)
    c = box(x0, P["NAP_Y"] - t / 2, zc, x1, P["NAP_Y"] + t / 2, zc + PV["NAP_TAIL"])
    return a.multiFuse([r, e, b, c]).removeSplitter()


def connector_step_twins(dst_dir):
    """STEP des volumes simplifiés de J1 et J2 (mêmes boîtes que les VRML de gen_kicad.py), pour l'export STEP de KiCad."""
    import Import
    for ref, boxes in gk.connector_boxes().items():
        doc = App.newDocument("tmp_" + ref)
        objs = []
        for i, ((x0, y0, z0, x1, y1, z1), col) in enumerate(boxes):
            xa, xb = sorted((x0, x1)); ya, yb = sorted((-y0, -y1)); za, zb = sorted((z0, z1))
            o = doc.addObject("Part::Feature", f"{ref}_{i}")
            o.Shape = Part.makeBox(xb - xa, yb - ya, zb - za, V(xa, ya, za))
            if GUI:
                o.ViewObject.ShapeAppearance = (App.Material(DiffuseColor=col),)
            objs.append(o)
        doc.recompute()
        path = os.path.join(dst_dir, os.path.splitext(gk.MODELS[ref])[0] + ".step")
        if GUI:
            import ImportGui
            ImportGui.export(objs, path)
        else:
            Import.export(objs, path)
        App.closeDocument(doc.Name)


def export_pcb_step(path):
    """PCB routé et composants en STEP, par kicad-cli, sur une copie du projet où J1 et J2 ont un STEP jumeau du VRML.
    Origine utilisateur = origine des plans (gp.OX, gp.OY) : X = x, Y = -y, Z = 0 sur la face arrière du PCB."""
    tmp = tempfile.mkdtemp(prefix="ls027_step_")
    try:
        prj = os.path.join(tmp, "prj")
        shutil.copytree(KICAD_PRJ, prj, ignore=shutil.ignore_patterns("*.kicad_prl", "*-backups", "*.lck"))
        connector_step_twins(os.path.join(KICAD_PRJ, gk.SHAPES))      # gardés dans le projet (export STEP depuis KiCad)
        for ref in ("J1", "J2"):
            f = os.path.splitext(gk.MODELS[ref])[0] + ".step"
            shutil.copy(os.path.join(KICAD_PRJ, gk.SHAPES, f), os.path.join(prj, gk.SHAPES, f))
        # l'empreinte LCD1 porte l'écran et la nappe exportés ici même : hors de l'export du PCB (sinon en double)
        pcb = os.path.join(prj, "adaptateur_ls027.kicad_pcb")
        txt = open(pcb).read()
        for m in gk.LCD_MODELS:
            txt = txt.replace(f'"{m}"', '"${KIPRJMOD}/absent_hors_export.step"')
        open(pcb, "w").write(txt)
        cmd = [KICAD_CLI, "pcb", "export", "step", "--force", "--subst-models", "--include-tracks", "--include-pads",
               "--include-silkscreen", "--user-origin", f"{gp.OX}x{gp.OY}mm", "-o", path,
               os.path.join(prj, "adaptateur_ls027.kicad_pcb")]
        r = subprocess.run(cmd, capture_output=True, text=True)
        if r.returncode != 0 or not os.path.exists(path):
            raise RuntimeError("export STEP KiCad : " + r.stdout[-800:] + r.stderr[-800:])
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


# ---------------------------------------------------------------- document
def build():
    os.makedirs(OUT, exist_ok=True)
    for d in list(App.listDocuments()):
        if d.startswith("LS027"):
            App.closeDocument(d)
    doc = App.newDocument("LS027_ensemble")
    doc.Label = "LS027B7DH01 dans le logement de l'écran d'origine"

    # feuille de paramètres
    sh = doc.addObject("Spreadsheet::Sheet", "Parametres")
    sh.Label = "Parametres"
    for c, t in zip("ABCD", ("Nom", "Valeur (mm)", "Source", "Description")):
        sh.set(f"{c}1", t)
    srcs = {"mes": "relevé", "doc": "spec Sharp / constructeur", "fig": "lu à l'échelle", "hyp": "hypothèse"}
    for i, (k, (v, src, desc)) in enumerate(PARAMS.items(), start=2):
        sh.set(f"A{i}", k); sh.set(f"B{i}", repr(float(v))); sh.setAlias(f"B{i}", k)
        sh.set(f"C{i}", srcs.get(src, src)); sh.set(f"D{i}", "'" + desc)
    doc.recompute()
    names = set(PARAMS)

    def ex(e):
        return re.sub(r"\b([A-Za-z_][A-Za-z0-9_]*)\b", lambda m: "Parametres." + m.group(1) if m.group(1) in names else m.group(1), e)

    def val(e):
        return float(eval(e, {"__builtins__": {}}, dict(PV)))

    groups = {}

    def group(key, label):
        g = doc.addObject("App::DocumentObjectGroup", key); g.Label = label; groups[key] = g
        return g

    style = {}

    def pbox(grp, name, label, x0, y0, z0, w, h, d, col):
        """Boîte pilotée par la feuille : coin (x0, y0, z0) et dimensions (w en x, h en y, d en z) du repère des plans."""
        o = doc.addObject("Part::Box", name); o.Label = label
        o.Length, o.Width, o.Height = val(w), val(h), val(d)
        o.Placement.Base = V(val(x0), H0 - val(y0) - val(h), -val(z0) - val(d))
        o.setExpression("Length", ex(w)); o.setExpression("Width", ex(h)); o.setExpression("Height", ex(d))
        o.setExpression(".Placement.Base.x", ex(x0))
        o.setExpression(".Placement.Base.y", ex(f"H0 - ({y0}) - ({h})"))
        o.setExpression(".Placement.Base.z", ex(f"-({z0}) - ({d})"))
        if grp is not None:
            grp.addObject(o)
        style[o.Name] = col
        return o

    def feat(grp, name, label, shape, col):
        o = doc.addObject("Part::Feature", name); o.Label = label; o.Shape = shape
        grp.addObject(o); style[o.Name] = col
        return o

    def cut(grp, name, label, base, tool, col):
        o = doc.addObject("Part::Cut", name); o.Label = label; o.Base = base; o.Tool = tool
        grp.addObject(o); style[o.Name] = col
        return o

    # coque (hypothèse locale : face avant percée de la fenêtre, bords du logement)
    g = group("Coque", "Coque (hypothèse locale)")
    plate = pbox(None, "Coque_plaque", "plaque avant", "-4", "-4", "-CASE_T", "W0 + 8", "H0 + 8", "CASE_T", COL["coque"])
    win = pbox(None, "Coque_fenetre", "fenêtre (outil)", "WIN_XC - WIN_W / 2", "WIN_T", "-CASE_T - 1", "WIN_W", "WIN_H", "CASE_T + 2", COL["coque"])
    cut(g, "Coque_face", "Face avant et fenêtre 56 × 36,5", plate, win, COL["coque"])
    outer = pbox(None, "Coque_ext", "bords (extérieur)", "-WALL", "-WALL", "0", "W0 + 2 * WALL", "H0 + 2 * WALL", "POCKET_D", COL["coque"])
    inner = pbox(None, "Coque_int", "logement (outil)", "0", "0", "-1", "W0", "H0", "POCKET_D + 2", COL["coque"])
    cut(g, "Coque_bords", "Bords du logement 64 × 47,3", outer, inner, COL["coque"])

    # écran d'origine (référence, caché)
    g = group("Origine", "Écran d'origine (référence)")
    pbox(g, "Orig_ecran", "Écran d'origine 64 × 47,3 × 2,7", "0", "0", "0", "W0", "H0", "E0", COL["orig"])
    pbox(g, "Orig_pcb", "PCB d'origine 64 × 35 × 1,6", "0", "PCB0_Y", "E0", "W0", "PCB0_H", "PCB0_T", COL["orig"])
    ys0 = gp.P["NAP_Y"] - gp.P["NAP_FREE"] - gp.P["NAP_SOLD"]
    feat(g, "Orig_nappe", "Nappe d'origine (soudée)", nappe_shape(gp.Z_ORIG_R, ys0), COL["nap"])

    # LS027B7DH01 (modèle d'après la figure 8-1 et le texte de la spec)
    g = group("LS027", "Sharp LS027B7DH01")
    gx, gy = "(W0 - GW) / 2", "GY"
    # Le verre TFT (arrière) a la taille du verre ; le verre CF (avant) est en retrait, surtout en bas (LEDGE),
    # où le FPC est collé sur la face avant du TFT : FPC_Z = 0,23 + 0,7 - ½ FPC = 0,88, comme sur la figure 8-1.
    cx, cy, cw, chh = f"{gx} + CF_IS", "GY + CF_IT", "GW - 2 * CF_IS", "GH - CF_IT - LEDGE"
    pbox(g, "LS_polariseur", "Polariseur avant 0,23", cx, cy, "0", cw, chh, "POL_T", COL["pol"])
    pbox(g, "LS_verre_avant", "Verre avant (CF) 0,7", cx, cy, "POL_T", cw, chh, "CF_T", COL["cf"])
    pbox(g, "LS_verre_arriere", "Verre arrière (TFT) 0,6", gx, gy, "POL_T + CF_T", "GW", "GH", "TFT_T", COL["tft"])
    pbox(g, "LS_film_arriere", "Film arrière 0,11", gx, gy, "POL_T + CF_T + TFT_T", "GW", "GH", "REAR_T", COL["rear"])
    pbox(g, "LS_zone_active", "Zone active 58,8 × 35,28 (repère visuel)", f"{gx} + AA_L", "GY + AA_T", "-0.01", "AAW", "AAH", "0.02", COL["aa"])
    fpc, stif = fpc_shapes()
    feat(g, "LS_FPC", "FPC 10 c. plié", fpc, COL["fpc"])
    feat(g, "LS_FPC_raidisseur", "FPC : raidisseur de la queue (côté simplifié)", stif, COL["stif"])

    # adhésif
    g = group("Collage", "Adhésif transfert")
    pbox(g, "Adhesif", "Adhésif 3M 467MP 0,058", gx, gy, "GT", "GW", "GH", "ADH_T", COL["adh"])

    # modèle tiers trouvé (référence de contrôle, caché), recalé sur le verre TFT
    g = group("Reference", "Modèle trouvé (gregdavill, CERN-OHL-P), caché")
    ref = Part.read(os.path.join(OUT, "ref", "LS027B7DH01_gregdavill.step"))
    ref.rotate(V(0, 0, 0), V(0, 0, 1), -90)          # son X (hauteur, FPC vers +X) devient -Y ; sa face avant reste +Z
    tft = max(ref.Solids, key=lambda so: so.BoundBox.XLength * so.BoundBox.YLength).BoundBox
    ref.translate(V(gp.G[0] - tft.XMin, (H0 - gp.G[1]) - tft.YMax, -(PV["POL_T"] + PV["CF_T"] + PV["TFT_T"]) - tft.ZMin))
    feat(g, "Ref_gregdavill", "LS027B7DH01 (STEP gregdavill, sans polariseur)", ref, COL["cf"])

    # PCB adaptateur (STEP KiCad)
    g = group("PCB", "PCB adaptateur (KiCad)")
    pcb_step = os.path.join(OUT, "pcb_adaptateur.step")
    export_pcb_step(pcb_step)
    before = set(o.Name for o in doc.Objects)
    if GUI:
        import ImportGui
        ImportGui.insert(pcb_step, doc.Name)
    else:
        import Import
        Import.insert(pcb_step, doc.Name)
    new = [o for o in doc.Objects if o.Name not in before]
    tops = [o for o in new if not any(o in p.OutList for p in new)]
    # recalage : X = x, Y_step = -y -> Y = H0 + Y_step ; en z, le milieu du corps du PCB sur celui des plans
    board = [o for o in new if o.isDerivedFrom("Part::Feature") and o.Label.endswith("_PCB")][0]
    bb = board.Shape.BoundBox
    dz = -(gp.Z_PCB_F + gp.Z_PCB_R) / 2 - (bb.ZMin + bb.ZMax) / 2
    for o in tops:
        o.Placement = App.Placement(V(0, H0, dz), App.Rotation()).multiply(o.Placement)
        g.addObject(o)

    # nappe neuve
    g = group("Nappe", "Nappe 7 c. neuve")
    feat(g, "Nappe_neuve", "FFC 7 c. pas 1,0 (J1 → carte mère)",
         nappe_shape(gp.Z_PCB_R, gp.J1_ENTRY - PV["NAP_ENG"]), COL["nap"])

    # outillage
    g = group("Outillage", "Outillage (caché)")
    feat(g, "Gabarit", "Gabarit de collage FR4 1,6", slab(gp.jig_outline(), gp.Z_PCB_F - gp.P["JIG_T"], gp.Z_PCB_F), COL["jig"])

    doc.recompute()
    return doc, groups, style, tops


# ---------------------------------------------------------------- contrôles
def leaf_shapes(doc, groups, tops):
    """(libellé, forme placée) des pièces physiques, pour les contrôles et les coupes."""
    out = []
    for key in ("Coque", "LS027", "Collage", "Nappe"):
        for o in groups[key].Group:
            if o.Name != "LS_zone_active":
                out.append((key, o.Label, o.Shape))
    for top in tops:
        for o in [top] + top.OutListRecursive:
            if o.isDerivedFrom("Part::Feature") and not o.OutList and o.Shape.Volume > 1e-6:
                s = o.Shape.copy()
                s.Placement = o.getGlobalPlacement()
                out.append(("PCB", o.Label, s))
    return out


def checks(doc, groups, tops):
    res = []
    solids = leaf_shapes(doc, groups, tops)
    # chevauchements attendus : le FPC dans J2, la nappe dans J1, le FPC collé contre le verre TFT
    expected = [("LS_FPC", "J2"), ("FPC", "J2"), ("FFC", "J1")]
    bad = []
    for i in range(len(solids)):
        for j in range(i + 1, len(solids)):
            ga, la, a = solids[i]; gb, lb, b = solids[j]
            if ga == gb == "PCB" and ("adaptateur_ls027_" in la or "adaptateur_ls027_" in lb):
                continue                      # cuivre, vias, sérigraphie et corps du PCB : une seule pièce
            if la[:3] in ("J1_", "J2_") and la[:3] == lb[:3]:
                continue                      # volumes d'un même connecteur
            if not a.BoundBox.intersect(b.BoundBox):
                continue
            v = a.common(b).Volume
            if v > 1e-3:
                ok = any((p in la and q in lb) or (p in lb and q in la) for p, q in expected)
                (res if ok else bad).append((v, la, lb, ok))
    zmin = min(s.BoundBox.ZMin for g, l, s in solids if g == "PCB")
    board = [s for g, l, s in solids if g == "PCB" and l.endswith("_PCB")][0].BoundBox
    deepest = [(l, s.BoundBox.ZMin) for g, l, s in solids if g == "PCB" and s.BoundBox.ZMin < -PV["POCKET_D"] + 1e-6]
    pcb_bb = App.BoundBox()
    for g, l, s in solids:
        if g == "PCB":
            pcb_bb.add(s.BoundBox)
    lines = []
    lines.append(("OK" if not bad else "À VOIR",
                  "interférences : " + ("aucune hors chevauchements attendus" if not bad else
                                         "; ".join(f"{la} / {lb} {v:.3f} mm³" for v, la, lb, _ in bad))))
    agg = {}
    for v, la, lb, _ in res:                  # par pièce et par connecteur : contacts en appui sur le FPC ou la nappe
        k = (la, lb[:2]) if lb[:3] in ("J1_", "J2_") else (lb, la[:2])
        n, vv = agg.get(k, (0, 0.0)); agg[k] = (n + 1, vv + v)
    for (la, c), (n, v) in sorted(agg.items()):
        lines.append(("OK", f"contact attendu : {la} / {c}, {n} volume(s) du connecteur, {v:.2f} mm³ "
                            "(contacts en appui ; décalage de 0,045 du corps de carte exporté par KiCad)"))
    lines.append(("OK" if abs(pcb_bb.XMin - gp.PCB[0]) < 0.05 and abs(pcb_bb.XMax - gp.PCB[2]) < 0.05 else "À VOIR",
                  f"PCB KiCad recalé : X {pcb_bb.XMin:.2f}..{pcb_bb.XMax:.2f} (plans {gp.PCB[0]:.2f}..{gp.PCB[2]:.2f}), "
                  f"corps Z {board.ZMax:.3f}..{board.ZMin:.3f} (plans {-gp.Z_PCB_F:.3f}..{-gp.Z_PCB_R:.3f})"))
    lines.append(("OK" if not deepest else "À VOIR",
                  f"profondeur : point le plus en arrière à z = {-zmin:.2f} pour {PV['POCKET_D']:.2f} au dos du PCB d'origine"
                  + ("" if not deepest else " — dépassent : " + ", ".join(sorted(set(l for l, z in deepest))))))
    return lines


# ---------------------------------------------------------------- coupes
def section_svg(solids, path):
    """Coupes A-A (x = axe FPC) et B-B (x = axe nappe), en vue de côté : y vers le bas, z vers la droite."""
    colors = {"Coque": "#8a9098", "LS027": "#9cc3e4", "Collage": "#efe6a8", "PCB": "#3d8a4a", "Nappe": "#d0602a"}
    special = {"FPC": "#f09a20", "raidisseur": "#b06a10", "Polariseur": "#3a4048", "J1_": "#e6dfcc", "J2_": "#e6dfcc",
               "Verre arri": "#6fa3cf", "Film": "#c8c8c0"}
    k = 9.0
    cuts = [("A-A", gp.FPC_X, f"x = {gp.FPC_X:.1f} : axe du FPC et de J2"),
            ("B-B", gp.NAP_XF, f"x = {gp.NAP_XF:.1f} : axe de la nappe et de J1")]
    zlo, zhi, ylo, yhi = -2.5, 16.0, -2.5, H0 + 2.5
    cw = (zhi - zlo) * k + 190
    W, H = 2 * cw + 40, (yhi - ylo) * k + 170
    L = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{W:.0f}" height="{H:.0f}" viewBox="0 0 {W:.0f} {H:.0f}" '
         f'font-family="Helvetica,Arial,sans-serif">', '<rect width="100%" height="100%" fill="#ffffff"/>']
    for n, (name, xc, txt) in enumerate(cuts):
        ox, oy = 40 + n * cw, 110
        L.append(f'<text x="{ox}" y="26" font-size="16" font-weight="bold">Coupe {name}</text>')
        L.append(f'<text x="{ox}" y="44" font-size="9.5">{txt}</text>')
        L.append(f'<text x="{ox}" y="56" font-size="9.5">échelle {k:.0f} : 1, tirée du modèle 3D</text>')
        def X(z):
            return ox + (z - zlo) * k
        def Y(y):
            return oy + (y - ylo) * k
        for g, label, sh in solids:
            if not (sh.BoundBox.XMin - 1e-6 <= xc <= sh.BoundBox.XMax + 1e-6):
                continue
            col = colors.get(g, "#999999")
            for key, c in special.items():
                if key in label:
                    col = c
            for sol in sh.Solids:
                try:
                    wires = sol.slice(V(1, 0, 0), xc)
                except Exception:
                    continue
                for w in wires:
                    pts = w.discretize(Deflection=0.005)
                    d = " ".join(f"{X(-p.z):.2f},{Y(H0 - p.y):.2f}" for p in pts)
                    L.append(f'<polygon points="{d}" fill="{col}" stroke="#202020" stroke-width="0.35"/>')
        marks = [(0, "0 face avant"), (gp.Z_G_R, f"{gp.Z_G_R:.2f} dos du verre"), (gp.Z_PCB_R, f"{gp.Z_PCB_R:.2f} dos du PCB"),
                 (PV["POCKET_D"], f"{PV['POCKET_D']:.2f} dos d'origine")]
        for m, (zz, t) in enumerate(marks):
            yt = oy - 34 + m * 9
            L.append(f'<line x1="{X(zz):.1f}" y1="{yt + 2}" x2="{X(zz):.1f}" y2="{Y(yhi):.1f}" stroke="#c03030" '
                     f'stroke-width="0.5" stroke-dasharray="3,3"/>')
            L.append(f'<text x="{X(zz) + 3:.1f}" y="{yt}" font-size="8.5" fill="#c03030">z {t}</text>')
        L.append(f'<text x="{ox}" y="{Y(yhi) + 16:.1f}" font-size="8.5">avant (fenêtre) à gauche, arrière à droite, y vers le bas</text>')
    leg = [("#8a9098", "coque (hypothèse)"), ("#3a4048", "polariseur"), ("#9cc3e4", "verre avant"), ("#6fa3cf", "verre arrière"),
           ("#efe6a8", "adhésif"), ("#3d8a4a", "PCB et composants"), ("#e6dfcc", "J1, J2"), ("#f09a20", "FPC"), ("#d0602a", "nappe")]
    for m, (c, t) in enumerate(leg):
        x, yl = 40 + (m % 5) * ((W - 80) / 5), H - 42 + (m // 5) * 16
        L.append(f'<rect x="{x:.0f}" y="{yl:.0f}" width="12" height="9" fill="{c}" stroke="#202020" stroke-width="0.4"/>'
                 f'<text x="{x + 16:.0f}" y="{yl + 8:.0f}" font-size="9">{t}</text>')
    L.append('</svg>')
    open(path, "w").write("\n".join(L))


# ---------------------------------------------------------------- présentation (interface)
def apply_style(doc, groups, style, tops):
    if not GUI:
        return
    import FreeCADGui as Gui
    for name, (rgb, tr) in style.items():
        o = doc.getObject(name)
        vo = o.ViewObject
        vo.ShapeAppearance = (App.Material(DiffuseColor=rgb),)
        vo.Transparency = tr
    for name in ("Coque_plaque", "Coque_fenetre", "Coque_ext", "Coque_int"):
        doc.getObject(name).ViewObject.Visibility = False
    for key in ("Origine", "Outillage", "Reference"):
        for o in groups[key].Group:
            o.ViewObject.Visibility = False


def views(doc, groups):
    if not GUI:
        return
    import FreeCADGui as Gui
    Gui.activateWorkbench("PartWorkbench")
    gd = Gui.getDocument(doc.Name)
    v = gd.activeView()
    if hasattr(v, "setAnimationEnabled"):
        v.setAnimationEnabled(False)          # sinon les captures partent pendant la rotation de la caméra
    coque = [o for o in groups["Coque"].Group]
    def shot(name, fn, hide=()):
        for o in hide:
            o.ViewObject.Visibility = False
        fn(); v.fitAll()
        for _ in range(5):
            Gui.updateGui()
        for _ in range(2):                    # la première image après un changement d'affichage sort parfois vide
            v.saveImage(os.path.join(OUT, name), 1600, 1100, "White")
        for o in hide:
            o.ViewObject.Visibility = True
    shot("vue_face.png", v.viewTop)
    shot("vue_dos.png", lambda: v.setCameraOrientation(App.Rotation(V(0, 1, 0), 180).Q), coque)
    shot("vue_perspective_dos.png", lambda: v.setCameraOrientation(App.Rotation(V(1, 1, 0), 225).Q), coque)
    v.viewIsometric(); v.fitAll()


def main():
    doc, groups, style, tops = build()
    for s, t in checks(doc, groups, tops):
        print(f"[{s}] {t}")
    solids = leaf_shapes(doc, groups, tops)
    section_svg(solids, os.path.join(OUT, "coupes_3d.svg"))
    apply_style(doc, groups, style, tops)
    # STEP : ensemble visible et écran seul
    vis = [o for k in ("Coque", "LS027", "Collage", "PCB", "Nappe") for o in groups[k].Group]
    ls = groups["LS027"].Group
    if GUI:
        import ImportGui as Exp
    else:
        import Import as Exp
    Exp.export(vis, os.path.join(OUT, "ls027_ensemble.step"))
    Exp.export(ls, os.path.join(OUT, "ls027b7dh01.step"))
    Exp.export(groups["Nappe"].Group, os.path.join(OUT, "nappe_neuve.step"))     # modèles 3D de LCD1 dans KiCad
    path = os.path.join(OUT, "ls027_ensemble.FCStd")
    if os.path.exists(path):
        os.remove(path)                       # pas de copie .FCBak à chaque génération
    doc.saveAs(path)
    views(doc, groups)
    doc.save()
    for f in os.listdir(OUT):
        if f.endswith(".FCBak"):
            os.remove(os.path.join(OUT, f))
    print("écrit :", ", ".join(sorted(os.listdir(OUT))))


main()
if GUI and os.environ.get("LS027_QUIT", "1") == "1":
    os._exit(0)
