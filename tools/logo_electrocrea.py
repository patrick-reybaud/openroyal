#!/usr/bin/env python3
"""Logo Electro Créa pour la sérigraphie des PCB : bobine + « ELECTRO CREA ».

    python3 tools/logo_electrocrea.py build [chemin/electroCrea.svg]
        vectorise le logo (rsvg-convert, sips, potrace) dans hardware/lib/logo_electrocrea/logo_electrocrea.json
        et écrit la bibliothèque d'empreintes hardware/lib/logo_electrocrea/electro_crea.pretty ;
    python3 tools/logo_electrocrea.py preview
        écrit un aperçu SVG du logo tel qu'il sera sérigraphié (polygones simples, fentes comprises).

Depuis un générateur de PCB :
    import logo_electrocrea as L
    for poly in L.polygons(x, y, h, mirror=True):   # bloc centré en (x, y), haut de h mm, y vers le bas
        ...                                         # poly = [(x, y), ...] polygone simple, à remplir

Le SVG source contient aussi un nom et un numéro de téléphone : seuls la bobine et la ligne « ELECTRO CREA »
sont gardées. Les évidements (centre de la bobine, intérieur des lettres) sont reliés au contour par une fente
de largeur nulle, comme le fait bitmap2component : KiCad ne connaît que des polygones simples.
"""
import json, math, os, re, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
LIBDIR = os.path.join(ROOT, "hardware", "lib", "logo_electrocrea")
DATA = os.path.join(LIBDIR, "logo_electrocrea.json")
SRC = os.path.expanduser("~/Documents/Administratif/Electro-Créa/electroCrea.svg")
TEXT_RATIO = 0.30      # hauteur des lettres / diamètre de la bobine (0,22 sur le logo d'origine : grossi pour la lisibilité)
GAP = 0.12             # espace entre la bobine et le texte, en diamètres de bobine


# ---------------------------------------------------------------- géométrie
def _dp(pts, eps):
    """Douglas-Peucker sur un anneau fermé (premier point non répété)."""
    if len(pts) < 4:
        return pts
    far = max(range(len(pts)), key=lambda i: (pts[i][0] - pts[0][0]) ** 2 + (pts[i][1] - pts[0][1]) ** 2)
    ring = pts + [pts[0]]
    out = _dp_open(ring, 0, far, eps) + _dp_open(ring, far, len(ring) - 1, eps)[1:]
    return out[:-1]


def _dp_open(pts, a, b, eps):
    """Douglas-Peucker sur la portion pts[a..b] (bornes gardées)."""
    (ax, ay), (bx, by) = pts[a], pts[b]
    dx, dy = bx - ax, by - ay
    n = math.hypot(dx, dy) or 1e-12
    imax, dmax = -1, -1.0
    for i in range(a + 1, b):
        px, py = pts[i]
        d = abs(dy * (px - ax) - dx * (py - ay)) / n
        if d > dmax:
            imax, dmax = i, d
    if imax >= 0 and dmax > eps:
        return _dp_open(pts, a, imax, eps)[:-1] + _dp_open(pts, imax, b, eps)
    return [pts[a], pts[b]]


def _cross(o, a, b):
    return (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0])


def _seg_hit(p1, p2, q1, q2):
    """Intersection propre de deux segments (les extrémités communes ne comptent pas)."""
    if p1 in (q1, q2) or p2 in (q1, q2):
        return False
    d1, d2 = _cross(q1, q2, p1), _cross(q1, q2, p2)
    d3, d4 = _cross(p1, p2, q1), _cross(p1, p2, q2)
    return (d1 > 0) != (d2 > 0) and (d3 > 0) != (d4 > 0)


def _edges(ring):
    return [(ring[i], ring[(i + 1) % len(ring)]) for i in range(len(ring))]


def fracture(outer, holes):
    """Polygone à trous -> polygone simple : chaque trou est relié au contour par une fente aller-retour."""
    outer = list(outer)
    holes = sorted((list(h) for h in holes), key=lambda h: -max(p[0] for p in h))
    for k, h in enumerate(holes):
        others = [e for hh in holes[k + 1:] for e in _edges(hh)]
        best = None
        cands = []
        for j, hp in enumerate(h):
            for i, op in enumerate(outer):
                cands.append(((hp[0] - op[0]) ** 2 + (hp[1] - op[1]) ** 2, i, j))
        cands.sort()
        edges = _edges(outer) + _edges(h) + others
        for d, i, j in cands[:4000]:
            a, b = outer[i], h[j]
            if not any(_seg_hit(a, b, e0, e1) for e0, e1 in edges):
                best = (i, j)
                break
        if best is None:
            raise RuntimeError("fente introuvable pour un évidement du logo")
        i, j = best
        outer = outer[:i + 1] + h[j:] + h[:j + 1] + outer[i:]
    return outer


# ---------------------------------------------------------------- construction depuis le SVG
def build(src=SRC):
    import shutil
    for tool in ("rsvg-convert", "sips", "potrace"):
        if not shutil.which(tool):
            sys.exit(f"{tool} introuvable")
    svg = open(src, encoding="utf-8").read()
    head = svg[:svg.index(">", svg.index("<svg")) + 1]
    vb = [float(v) for v in re.search(r'viewBox="([^"]*)"', head).group(1).split()]
    paths = {re.search(r'id="([^"]*)"', p).group(1): p for p in re.findall(r"<path\b.*?/>", svg, re.S)}
    width_px = 8000
    s = width_px / vb[2]
    img_h = round(vb[3] * s)
    tmp = tempfile.mkdtemp(prefix="logo_ec_")
    out = {}
    for key, pid in (("reel", "path6"), ("text", "path2")):
        f_svg, f_png, f_bmp, f_js = (os.path.join(tmp, key + e) for e in (".svg", ".png", ".bmp", ".json"))
        open(f_svg, "w", encoding="utf-8").write(head + paths[pid] + "</svg>")
        subprocess.run(["rsvg-convert", "-w", str(width_px), "-b", "white", f_svg, "-o", f_png], check=True)
        subprocess.run(["sips", "-s", "format", "bmp", f_png, "--out", f_bmp], check=True, capture_output=True)
        subprocess.run(["potrace", "-b", "geojson", "-k", "0.5", "-t", "4", "-a", "0", "-o", f_js, f_bmp], check=True)
        polys = []
        for feat in json.load(open(f_js))["features"]:
            rings = []
            for ring in feat["geometry"]["coordinates"]:
                pts = [(x / s, (img_h - y) / s) for x, y in ring]
                if pts[0] == pts[-1]:
                    pts = pts[:-1]
                rings.append(_dp(pts, 0.008))
            polys.append(rings)
        out[key] = polys
    # texte : seule la première ligne (ELECTRO CREA) ; le nom et le téléphone sont plus bas
    ymin = min(p[1] for poly in out["text"] for p in poly[0])
    cap = 7.0                                    # hauteur de la bande de la première ligne, en unités du SVG
    out["text"] = [poly for poly in out["text"] if max(p[1] for p in poly[0]) < ymin + cap]
    os.makedirs(LIBDIR, exist_ok=True)
    json.dump({"source": os.path.basename(src), "unit": "unité du SVG (mm), y vers le bas",
               "reel": out["reel"], "text": out["text"]}, open(DATA, "w"), separators=(",", ":"))
    write_footprints()
    print(f"{DATA} : bobine {len(out['reel'])} formes, texte {len(out['text'])} formes")


# ---------------------------------------------------------------- mise en page
def _bbox(polys):
    xs = [p[0] for poly in polys for p in poly[0]]
    ys = [p[1] for poly in polys for p in poly[0]]
    return min(xs), min(ys), max(xs), max(ys)


def layout():
    """Bloc normalisé : bobine de diamètre 1 à gauche, texte centré verticalement. -> (polygones à trous, largeur)."""
    d = json.load(open(DATA))
    rx0, ry0, rx1, ry1 = _bbox(d["reel"])
    tx0, ty0, tx1, ty1 = _bbox(d["text"])
    kr = 1.0 / (ry1 - ry0)
    kt = TEXT_RATIO / (ty1 - ty0)
    ox = 1.0 * (rx1 - rx0) * kr + GAP
    polys = [[[((x - rx0) * kr, (y - ry0) * kr) for x, y in ring] for ring in poly] for poly in d["reel"]]
    polys += [[[(ox + (x - tx0) * kt, 0.5 - TEXT_RATIO / 2 + (y - ty0) * kt) for x, y in ring] for ring in poly]
              for poly in d["text"]]
    width = ox + (tx1 - tx0) * kt
    return polys, width


def size(h):
    """Encombrement (largeur, hauteur) en mm du bloc de hauteur h."""
    return layout()[1] * h, h


def polygons(x, y, h, mirror=False):
    """Polygones simples du bloc centré en (x, y), haut de h mm (y vers le bas). mirror : face du dessous."""
    polys, w = layout()
    out = []
    for poly in polys:
        rings = [[((px - w / 2) * h, (py - 0.5) * h) for px, py in ring] for ring in poly]
        simple = fracture(rings[0], rings[1:]) if len(rings) > 1 else rings[0]
        out.append([(x + (-px if mirror else px), y + py) for px, py in simple])
    return out


# ---------------------------------------------------------------- empreintes et aperçu
def write_footprints():
    pretty = os.path.join(LIBDIR, "electro_crea.pretty")
    os.makedirs(pretty, exist_ok=True)
    for h in (4, 6, 10):
        name = f"Logo_ElectroCrea_H{h}mm"
        w, _ = size(h)
        L = [f'(footprint "{name}" (version 20240108) (generator "logo_electrocrea") (layer "F.Cu")',
             f'  (descr "Logo Electro Crea (bobine + texte), {w:.1f} x {h} mm, sérigraphie")',
             '  (attr board_only exclude_from_pos_files exclude_from_bom)',
             f'  (property "Reference" "G***" (at 0 {h / 2 + 1:.2f} 0) (layer "F.SilkS") hide (effects (font (size 1 1) (thickness 0.15))))',
             f'  (property "Value" "{name}" (at 0 {h / 2 + 2.5:.2f} 0) (layer "F.Fab") hide (effects (font (size 1 1) (thickness 0.15))))']
        for poly in polygons(0, 0, h):
            pts = " ".join(f"(xy {px:.4f} {py:.4f})" for px, py in poly)
            L.append(f'  (fp_poly (pts {pts}) (stroke (width 0) (type solid)) (fill solid) (layer "F.SilkS"))')
        L.append(")")
        open(os.path.join(pretty, name + ".kicad_mod"), "w").write("\n".join(L) + "\n")


def preview(path=None):
    path = path or os.path.join(LIBDIR, "apercu.svg")
    h = 10.0
    polys = polygons(0, 0, h)
    w, _ = size(h)
    k = 20
    L = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{(w + 4) * k:.0f}" height="{(h + 4) * k:.0f}">',
         '<rect width="100%" height="100%" fill="#2f4a2f"/>']
    for poly in polys:
        pts = " ".join(f"{(px + w / 2 + 2) * k:.2f},{(py + h / 2 + 2) * k:.2f}" for px, py in poly)
        L.append(f'<polygon points="{pts}" fill="#f4f4f0"/>')
    L.append("</svg>")
    open(path, "w").write("\n".join(L))
    print(path)


if __name__ == "__main__":
    cmd = sys.argv[1] if len(sys.argv) > 1 else "preview"
    if cmd == "build":
        build(sys.argv[2] if len(sys.argv) > 2 else SRC)
    else:
        preview()
