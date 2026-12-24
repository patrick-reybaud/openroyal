#!/usr/bin/env python3
"""Plans d'implantation du LCD Sharp LS027B7DH01 à la place de l'écran d'origine (v0.3).

Toutes les cotes partent du tableau PARAMS ci-dessous. Une cote corrigée => relancer :
    python3 gen_plans.py
Sorties : plans/*.svg, plans/index.html, kicad/*.kicad_pcb, dxf/*.dxf

Repère commun (mm) : vue de FACE (côté utilisateur), origine au coin haut-gauche
du logement de l'écran d'origine dans la coque (64 × 47,3), x vers la droite, y vers le bas.
La vue de DERRIÈRE est le miroir : x_derriere = W0 - x_face.
Profondeur z : 0 = face avant du verre = face avant de l'écran d'origine (appui sur la
fenêtre), z croît vers l'arrière.

v0.3 : plus d'entretoise. Le PCB adaptateur (FR4 1,0) a le contour de l'écran d'origine
et se cale dans le logement de la coque ; le verre Sharp est collé dessus, 0,61 sous la
butée haute : sa zone active est centrée sur la fenêtre (56 × 36,5, à 2 du haut).
J1 (nappe 7 c.) est à 18 du coude de la nappe, comme la soudure d'origine.
Verre 1,64 + adhésif + PCB 1,0 = 2,70 = épaisseur de l'écran d'origine : le dos du PCB
tombe là où était la face avant du PCB d'origine, dont le volume reçoit les connecteurs.
Cotes Sharp : figure 8-1 de la spec LCP-2110015A.
"""
import math, os

HERE = os.path.dirname(os.path.abspath(__file__))
MARK_DATE = "2026-12-07"      # date sérigraphiée sur les cartes (adaptateur, gabarit), à changer à chaque révision
# Sérigraphie des cartes : en anglais uniquement, aucun texte en français.

# ---------------------------------------------------------------- paramètres
# src : "mes" = relevé utilisateur, "doc" = spec Sharp LCP-2110015A (texte ou figure 8-1),
#       "fig" = lu à l'échelle sur la figure 8-1 (non coté), "hyp" = hypothèse ou choix de conception
PARAMS = {
    # écran d'origine et coque (relevés)
    "W0": (64.0, "mes", "logement de l'écran d'origine : largeur"),
    "H0": (47.3, "mes", "logement de l'écran d'origine : hauteur"),
    "E0": (2.7, "mes", "épaisseur écran d'origine (verre seul)"),
    "PCB0_Y": (10.0, "mes", "PCB d'origine : décalage depuis le haut"),
    "PCB0_H": (35.0, "mes", "PCB d'origine : hauteur (largeur 64)"),
    "PCB0_T": (1.6, "mes", "PCB d'origine : épaisseur"),
    "WIN_W": (56.0, "mes", "fenêtre de la coque : largeur"),
    "WIN_H": (36.5, "mes", "fenêtre de la coque : hauteur"),
    "WIN_T": (2.0, "mes", "fenêtre : marge entre le haut de l'écran d'origine et le haut de la fenêtre"),
    "WIN_XC": (32.0, "hyp", "fenêtre : axe vertical (supposée centrée en largeur)"),
    "NAP_XR": (46.0, "mes", "nappe 7 c. : axe depuis le bord DROIT vu de derrière"),
    "NAP_Y": (40.0, "mes", "nappe 7 c. : coude (sortie) depuis le haut"),
    "NAP_W": (8.0, "mes", "nappe 7 c. : largeur"),
    "NAP_N": (7, "mes", "nappe : nombre de contacts"),
    "NAP_P": (1.0, "mes", "nappe : pas"),
    "NAP_SOLD": (3.0, "hyp", "nappe d'origine : longueur de la zone soudée"),
    "NAP_FREE": (18.0, "mes", "nappe : longueur à plat entre la connexion (soudure d'origine, bouche de J1) et le coude"),
    "NAP_L0": (180.0, "mes", "nappe d'origine : longueur"),
    "NAP_L": (203.0, "doc", "nappe neuve : longueur (FFC type A, GCT 10-07-A-0203-C-4-08-4-T)"),
    # Sharp LS027B7DH01 (spec, figure 8-1)
    "GW": (62.8, "doc", "verre Sharp : largeur (± 0,2)"),
    "GH": (42.82, "doc", "verre Sharp : hauteur (± 0,2)"),
    "GT": (1.64, "doc", "verre Sharp : épaisseur 0,23 + 0,7 + 0,6 + 0,11 (polariseur, verre CF, verre TFT, film)"),
    "AAW": (58.8, "doc", "zone active : largeur (400 × 0,147)"),
    "AAH": (35.28, "doc", "zone active : hauteur (240 × 0,147)"),
    "AA_L": (2.0, "doc", "zone active : marge gauche dans le verre (± 0,15)"),
    "AA_T": (2.0, "doc", "zone active : marge haute dans le verre (± 0,15)"),
    "FPC_XC": (31.4, "doc", "FPC : axe depuis le bord gauche du verre (± 0,15, = centre actif)"),
    "FPC_W": (9.47, "doc", "FPC : largeur dans la zone de pliage (36,135 − 26,665)"),
    "FPC_BA": (6.06, "doc", "FPC : longueur de la zone de pliage depuis le verre"),
    "FPC_TW": (5.5, "doc", "FPC : largeur de la queue (± 0,05)"),
    "FPC_STIF": (4.0, "doc", "FPC : raidisseur PI en bout de queue"),
    "FPC_TT": (0.3, "doc", "FPC : épaisseur de la queue raidie (± 0,03)"),
    "FPC_L": (13.6, "fig", "FPC : longueur depuis le bord du verre (lue à l'échelle)"),
    "LEDGE": (2.0, "fig", "verre Sharp : bas du verre TFT non couvert par le verre CF, où le FPC est collé (STEP gregdavill, freecad/ref)"),
    "CF_IT": (0.3, "fig", "verre Sharp : retrait du verre CF en haut (STEP gregdavill)"),
    "CF_IS": (0.45, "fig", "verre Sharp : retrait du verre CF sur chaque côté (STEP gregdavill)"),
    "FPC_Z": (0.88, "doc", "FPC : sortie sous la face avant (polariseur 0,23 + verre CF 0,7 - ½ FPC : collé sur la face avant du verre TFT)"),
    "FPC_T": (0.1, "hyp", "FPC : épaisseur dans la zone de pliage"),
    "FPC_BEND_MIN": (0.8, "doc", "pliage FPC : début de zone depuis le bord du verre"),
    "FPC_BEND_MAX": (6.0, "doc", "pliage FPC : fin de zone"),
    "FPC_RMIN": (0.45, "doc", "rayon intérieur mini du pli"),
    # connecteurs (encombrements types, à remplacer par les références retenues)
    "J2_INS": (3.0, "hyp", "J2 : longueur de queue engagée dans le connecteur"),
    "J2_W": (8.0, "doc", "J2 Hirose FH34SRJ-10S-0.5SH(50) (double contact, FPC 0,3) : largeur (boîtier 7,0 + courtyard)"),
    "J2_D": (3.8, "doc", "J2 : profondeur, actionneur compris"),
    "J2_H": (1.0, "doc", "J2 : hauteur"),
    "J1_W": (14.6, "doc", "J1 Molex 200528-0070 (7 c. 1,0, BackFlip, contacts dessous) : largeur (courtyard KiCad)"),
    "J1_D": (6.6, "doc", "J1 : profondeur (courtyard KiCad)"),
    "J1_H": (1.9, "doc", "J1 : hauteur (Molex) — 0,3 de plus que le volume de l'ancien PCB"),
    # choix de conception
    "GY": (0.61, "hyp", "verre Sharp : haut du verre sous le haut du logement, zone active centrée sur la fenêtre (2 + 36,5/2 − 2 − 35,28/2)"),
    "PCB_T": (1.0, "hyp", "PCB adaptateur : épaisseur FR4"),
    "PCB_CLR": (0.1, "hyp", "PCB adaptateur : jeu dans le logement, par côté"),
    "PCB_R": (0.5, "hyp", "PCB adaptateur : rayon des angles (angles du logement)"),
    "ADH_T": (0.058, "hyp", "adhésif transfert verre / PCB (type 3M 467MP)"),
    "SLOT_M": (0.5, "hyp", "encoche FPC : jeu par côté"),
    "SLOT_GAP": (0.4, "hyp", "encoche FPC : fond 0,4 sous le bas du verre, ouverte jusqu'au bord bas du PCB"),
    "NOTCH_R": (0.5, "hyp", "encoche FPC : rayon des angles du fond (fraise Ø 1)"),
    "JIG_T": (1.6, "hyp", "gabarit de collage : épaisseur FR4"),
    "JIG_CLR": (0.1, "hyp", "gabarit : jeu autour du verre, par côté"),
    "JIG_EXT": (5.0, "hyp", "gabarit : dépasse le PCB de 5 en haut (barre solide au-dessus du verre)"),
    "FPC_BEND": (0.8, "hyp", "pli n°1 à 0,8 mm du verre"),
    "FPC_R": (0.6, "hyp", "rayon du pli (fibre neutre)"),
    "J1_RB": (1.0, "hyp", "nappe 7 c. : rayon du coude"),
    "J1_INS": (3.5, "hyp", "J1 : longueur de nappe engagée dans le connecteur"),
    "J1_PAD": (5.65, "doc", "J1 : axe des pastilles de signal depuis le bord bouche de l'enveloppe (empreinte KiCad Molex 200528)"),
}
P = {k: v[0] for k, v in PARAMS.items()}

# ---------------------------------------------------------------- géométrie dérivée
W0, H0 = P["W0"], P["H0"]
GX = (W0 - P["GW"]) / 2
GY = P["GY"]
G = (GX, GY, GX + P["GW"], GY + P["GH"])
AA = (GX + P["AA_L"], GY + P["AA_T"], GX + P["AA_L"] + P["AAW"], GY + P["AA_T"] + P["AAH"])
AA_C = ((AA[0] + AA[2]) / 2, (AA[1] + AA[3]) / 2)
WIN = (P["WIN_XC"] - P["WIN_W"] / 2, P["WIN_T"], P["WIN_XC"] + P["WIN_W"] / 2, P["WIN_T"] + P["WIN_H"])
GY_CENTRE = (WIN[1] + WIN[3]) / 2 - P["AA_T"] - P["AAH"] / 2
FPC_X = GX + P["FPC_XC"]
PCB0 = (0.0, P["PCB0_Y"], W0, P["PCB0_Y"] + P["PCB0_H"])          # PCB d'origine
pc = P["PCB_CLR"]
PCB = (pc, pc, W0 - pc, H0 - pc)                                   # nouveau PCB, contour du logement
COMP = (PCB0[0] + 0.5, PCB0[1] + 0.5, PCB0[2] - 0.5, PCB0[3] - 0.5)   # zone composants = volume du PCB d'origine
NAP_XF = P["NAP_XR"]                    # axe nappe vu de face (46 du bord droit vu de derrière)
SLOT = (FPC_X - P["FPC_W"] / 2 - P["SLOT_M"], G[3] + P["SLOT_GAP"],    # encoche FPC, ouverte vers le bas
        FPC_X + P["FPC_W"] / 2 + P["SLOT_M"], H0 - P["PCB_CLR"])
jc = P["JIG_CLR"]
JIG_OPEN = (G[0] - jc, G[1] - jc, G[2] + jc, G[3] + jc)
JIG = (PCB[0], PCB[1] - P["JIG_EXT"], PCB[2], PCB[3])               # côtés et bas affleurants au PCB
# profondeurs (z = 0 face avant du verre)
a = P["ADH_T"]
Z_G_R = P["GT"]
Z_PCB_F = Z_G_R + a
Z_PCB_R = Z_PCB_F + P["PCB_T"]
Z_ORIG_G = P["E0"]
Z_ORIG_R = P["E0"] + P["PCB0_T"]
Z_FPC = P["FPC_Z"]
# parcours FPC (fibre neutre) : sortie verre -> pli 1 -> traversée de l'encoche -> pli 2 -> dos du PCB
R = P["FPC_R"]; tF = P["FPC_T"]
y_b1 = G[3] + P["FPC_BEND"]
y_v = y_b1 + R
z_back = Z_PCB_R + tF / 2
FPC_LEN_USED_FIXED = P["FPC_BEND"] + math.pi * R / 2 + (z_back - R - (Z_FPC + R)) + math.pi * R / 2
y_tail_end = y_b1 - (P["FPC_L"] - FPC_LEN_USED_FIXED)
J2_ENTRY = y_tail_end + P["J2_INS"]
J2 = (FPC_X - P["J2_W"] / 2, J2_ENTRY - P["J2_D"], FPC_X + P["J2_W"] / 2, J2_ENTRY)
J1_ENTRY = P["NAP_Y"] - P["NAP_FREE"]
J1 = (NAP_XF - P["J1_W"] / 2, J1_ENTRY - P["J1_D"], NAP_XF + P["J1_W"] / 2, J1_ENTRY)
FPC_OUTER_Y = y_v + tF / 2

# ---------------------------------------------------------------- nappe 7 c. : brochage relevé le 01/12/2026
# Contact 1 = contact de GAUCHE du connecteur de la carte mère, radio vue de dos, capot arrière retiré.
# Ce connecteur est vertical (insertion en force) ; ses contacts sont sur la paroi côté HAUT de la radio.
# (contact, net, nom court, broche MSP430, port, rôle d'origine (ST7565), rôle sur l'adaptateur, remarque)
NAPPE = [
    (1, "GND", "GND", None, "", "masse", "9 VSS, 10 VSSA", ""),
    (2, "LCD_A0", "A0", 28, "P3.0", "A0 : 0 = commande, 1 = donnée", "5 DISP",
     "libre sur le Sharp ; DISP sert à respecter la séquence de mise sous tension (§ 6-2) ; C4 0,1 µF"),
    (3, "LCD_SI", "SI", 29, "P3.1/SIMO0", "données SPI", "2 SI",
     "adresses et données envoyées bit de poids faible en premier : inversion des octets dans le firmware"),
    (4, "LCD_CS", "CS", 30, "P3.2", "sélection, haute pendant chaque envoi", "3 SCS", "active à l'état haut, comme à l'origine"),
    (5, "LCD_SCL", "SCL", 31, "P3.3/UCLK0", "horloge SPI, 500 kHz", "1 SCLK", "la spec donne 1 MHz typ., 2 MHz maxi : à essayer"),
    (6, "LCD_RES_PWR", "RES", 43, "P4.7", "RES : haut avant l'init, bas à l'arrêt", "validation de la pompe de charge 5 V (U1)",
     "coupe le 5 V à l'arrêt ; R1 la tient à 0 au repos"),
    (7, "+3V3", "3,3 V", None, "", "alimentation 3,3 V", "entrée de la pompe de charge → 6 VDDA, 7 VDD (5 V)",
     "TPS60150 ; C5 0,1 µF, C6 1 µF"),
]
# J1 (contacts dessous, bouche vers le bas, nappe type A) : le conducteur du contact 1 de la carte mère arrive
# à DROITE vu de face, donc à gauche vu de dos. Pastille n de J1 = contact n de la carte mère (vérifié par gen_kicad.py).
NAP_NEED = P["NAP_L0"] + P["J1_INS"] + (Z_ORIG_R - Z_PCB_R)


def j1_pad_x(n):
    """x (vue de face) de la pastille n de J1."""
    return NAP_XF + ((P["NAP_N"] - 1) / 2 - (n - 1)) * P["NAP_P"]


def j2_pad_x(n):
    """x (vue de face) de la pastille n de J2 = borne n du FPC Sharp.
    Figure 8-1 de la spec : écran vu de face, FPC en bas, la borne 1 est à DROITE (10 bornes au pas de 0,5).
    Le pli du FPC vers l'arrière se fait autour d'un axe horizontal : il conserve les x."""
    return FPC_X + 2.25 - (n - 1) * 0.5
PIX = 0.147
VIS_PX = (math.floor((min(WIN[2], AA[2]) - max(WIN[0], AA[0])) / PIX + 1e-6), math.floor((min(WIN[3], AA[3]) - max(WIN[1], AA[1])) / PIX + 1e-6))


def checks():
    out = []
    def chk(ok, txt):
        out.append(("OK" if ok else "À VOIR", txt))
    chk(abs(Z_PCB_R - P["E0"]) <= 0.1, f"verre + adhésif + PCB = {Z_PCB_R:.2f} mm pour {P['E0']:.2f} à l'origine")
    chk(AA[1] >= WIN[1] and AA[3] <= WIN[3],
        f"zone active entière en hauteur dans la fenêtre : {AA[1]-WIN[1]:.2f} en haut, {WIN[3]-AA[3]:.2f} en bas"
        f" (centrage parfait pour GY = {GY_CENTRE:.2f})")
    chk(True, f"en largeur, la fenêtre ({P['WIN_W']:.1f}) masque {AA[0]-WIN[0]:+.2f} / {WIN[2]-AA[2]:+.2f} mm de zone active :"
              f" {VIS_PX[0]:.0f} × {VIS_PX[1]:.0f} pixels visibles")
    chk(G[3] + P["FPC_BEND"] + R + tF / 2 <= PCB[3] - 1.0, f"pli FPC dans le logement : y maxi {FPC_OUTER_Y:.2f}")
    chk(P["FPC_BEND_MIN"] <= P["FPC_BEND"] <= P["FPC_BEND_MAX"], "pli FPC dans la zone autorisée 0,8–6,0 mm")
    chk(R - tF / 2 >= P["FPC_RMIN"], f"rayon intérieur du pli {R - tF/2:.2f} ≥ 0,45 mm")
    chk(z_back - R - (Z_FPC + R) >= 0, f"traversée du PCB entre les deux plis : {z_back - R - (Z_FPC + R):.2f} mm")
    chk(y_v - tF / 2 - SLOT[1] >= 0.5,
        f"FPC dans l'encoche : {y_v - tF/2 - SLOT[1]:.2f} sous son fond, {P['SLOT_M']:.2f} de jeu par côté")
    chk(SLOT[1] > G[3], f"verre porté par le PCB jusqu'à son bord bas (fond de l'encoche {P['SLOT_GAP']:.1f} plus bas)")
    chk(COMP[1] <= J2[1] and J2[3] <= COMP[3], f"J2 dans la zone composants (y {J2[1]:.1f} → {J2[3]:.1f})")
    chk(COMP[1] <= J1[1] and J1[3] <= COMP[3], f"J1 dans la zone composants (y {J1[1]:.1f} → {J1[3]:.1f})")
    chk(J1[0] > J2[2] + 1.0 or J1[2] < J2[0] - 1.0, f"J1 et J2 séparés de {min(abs(J1[0]-J2[2]), abs(J2[0]-J1[2])):.1f} mm")
    chk(max(P["J1_H"], P["J2_H"]) <= P["PCB0_T"], f"connecteurs ≤ {P['PCB0_T']:.1f} mm : J1 {P['J1_H']:.2f}, J2 {P['J2_H']:.2f}"
        + ("" if max(P["J1_H"], P["J2_H"]) <= P["PCB0_T"] else " — dépasse le volume du PCB d'origine : place derrière à confirmer"))
    mou = P["NAP_L"] - NAP_NEED
    chk(0 <= mou <= 25, f"nappe neuve {P['NAP_L']:.0f} mm pour {NAP_NEED:.1f} nécessaires (origine {P['NAP_L0']:.0f} + {P['J1_INS']:.1f} engagés"
        f" dans J1 + {Z_ORIG_R - Z_PCB_R:.1f} de recul du dos du PCB) : {mou:.1f} de mou à loger")
    return out


def f(v, nd=2):
    s = f"{v:.{nd}f}".rstrip("0").rstrip(".")
    return s.replace(".", ",").replace("-0", "0") if s not in ("-0",) else "0"


# ---------------------------------------------------------------- dessin SVG
CSS = """
.ol{fill:none;stroke:#111;stroke-width:.35}
.th{fill:none;stroke:#111;stroke-width:.18}
.hid{fill:none;stroke:#555;stroke-width:.18;stroke-dasharray:1.2 .6}
.ctr{fill:none;stroke:#b3261e;stroke-width:.13;stroke-dasharray:3 .6 .5 .6}
.glass{fill:#dbeaf6;stroke:#2b6a99;stroke-width:.25}
.aa{fill:#c7e6c9;stroke:#2d7a3a;stroke-width:.2}
.pcb{fill:#8fbf8a;fill-opacity:.55;stroke:#2e5e2b;stroke-width:.3}
.pcbx{fill:none;stroke:#2e5e2b;stroke-width:.25;stroke-dasharray:1.5 .8}
.fpc{fill:#f1b94a;stroke:#9a6200;stroke-width:.2}
.fpcl{fill:none;stroke:#c27c00;stroke-width:.35}
.nap{fill:#f08a4b;stroke:#8a3b0a;stroke-width:.2}
.napl{fill:none;stroke:#d4581b;stroke-width:.4}
.ring{fill:#c9b98f;stroke:#5b4a1d;stroke-width:.25}
.mask{fill:#2c2c2c;fill-opacity:.88;stroke:#000;stroke-width:.25}
.cmp{fill:#e8e8e8;stroke:#333;stroke-width:.2}
.zone{fill:#fff3c4;fill-opacity:.6;stroke:#a08400;stroke-width:.15;stroke-dasharray:1 .5}
.hole{fill:#fff;stroke:#111;stroke-width:.2}
.win{fill:none;stroke:#7b1fa2;stroke-width:.45;stroke-dasharray:2 .8}
.silk{fill:none;stroke:#fff;stroke-width:.35}
.fpcx{fill:#f1b94a;fill-opacity:.55;stroke:#9a6200;stroke-width:.2;stroke-dasharray:1 .5}
.ghost{fill:#9e9e9e;fill-opacity:.12;stroke:#757575;stroke-width:.15;stroke-dasharray:.8 .5}
.glass2{fill:#b9d4ea;stroke:#2b6a99;stroke-width:.15}
.bare{fill:#fff;stroke:none}
.glassl{stroke:#2b6a99;stroke-width:.15;fill:none}
.tape{fill:#7d55c7;stroke:none}
.case{fill:#cfd8dc;stroke:#607d8b;stroke-width:.2}
.dl{fill:none;stroke:#333;stroke-width:.13}
text{font-family:Helvetica,Arial,sans-serif;fill:#222}
.t{font-size:2.1px}.ts{font-size:1.6px}.tt{font-size:3px;font-weight:bold}.tv{font-size:2.4px;font-weight:bold}
.hyp{fill:#c0262d}.ok{fill:#1b6e2a}.wt{fill:#fff}
.ct{fill:#e0b000;stroke:#6b5200;stroke-width:.12}
.ctf{fill:none;stroke:#1565c0;stroke-width:.32}
.blk{fill:#3d4247;stroke:#111;stroke-width:.2}
.mcu{fill:#555b61;stroke:#111;stroke-width:.2}
"""


class Sheet:
    def __init__(self, w, h, title):
        self.w, self.h, self.title, self.el = w, h, title, []

    def add(self, s):
        self.el.append(s)

    def svg(self):
        defs = ('<defs><marker id="ar" viewBox="0 0 10 10" refX="10" refY="5" markerWidth="1.7" markerHeight="1.7" '
                'orient="auto-start-reverse" markerUnits="userSpaceOnUse"><path d="M0,1.6 L10,5 L0,8.4 z" fill="#333" '
                'transform="scale(1)"/></marker>'
                '<pattern id="hat" width="1.2" height="1.2" patternUnits="userSpaceOnUse" patternTransform="rotate(45)">'
                '<line x1="0" y1="0" x2="0" y2="1.2" stroke="#8a3b0a" stroke-width=".25"/></pattern></defs>')
        frame = (f'<rect x="1" y="1" width="{self.w-2}" height="{self.h-2}" fill="#fff" stroke="#111" stroke-width=".3"/>'
                 f'<text x="4" y="6" class="tt">{esc(self.title)}</text>')
        body = "\n".join(self.el)
        return (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {self.w} {self.h}" '
                f'width="{self.w*4:.0f}" height="{self.h*4:.0f}"><style>{CSS}</style>{defs}{frame}\n{body}</svg>')


def esc(s):
    return str(s).replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")


class View:
    """Projection d'un repère modèle (mm) sur la feuille : translation, échelle, miroir."""

    def __init__(self, sh, ox, oy, k=1.0, mirror_w=None, title=None):
        self.sh, self.ox, self.oy, self.k, self.mw = sh, ox, oy, k, mirror_w
        if title:
            sh.add(f'<text x="{ox:.2f}" y="{oy-9:.2f}" class="tv">{esc(title)}</text>')

    def X(self, x):
        return self.ox + self.k * ((self.mw - x) if self.mw is not None else x)

    def Y(self, y):
        return self.oy + self.k * y

    def rect(self, x0, y0, x1, y1, cls, extra=""):
        X0, X1 = sorted((self.X(x0), self.X(x1)))
        Y0, Y1 = sorted((self.Y(y0), self.Y(y1)))
        self.sh.add(f'<rect x="{X0:.3f}" y="{Y0:.3f}" width="{X1-X0:.3f}" height="{Y1-Y0:.3f}" class="{cls}" {extra}/>')

    def line(self, x0, y0, x1, y1, cls="th"):
        self.sh.add(f'<line x1="{self.X(x0):.3f}" y1="{self.Y(y0):.3f}" x2="{self.X(x1):.3f}" y2="{self.Y(y1):.3f}" class="{cls}"/>')

    def circle(self, x, y, r, cls):
        self.sh.add(f'<circle cx="{self.X(x):.3f}" cy="{self.Y(y):.3f}" r="{r*self.k:.3f}" class="{cls}"/>')

    def path(self, segs, cls, close=True):
        """segs : [('M',x,y), ('L',x,y), ('A',xm,ym,x,y)] — arc par trois points."""
        d, cur = [], None
        for s in segs:
            if s[0] in "ML":
                d.append(f"{s[0]}{self.X(s[1]):.3f},{self.Y(s[2]):.3f}")
                cur = (s[1], s[2])
            else:
                _, xm, ym, xe, ye = s
                (cx, cy), r = circ3(cur, (xm, ym), (xe, ye))
                a = (self.X(cur[0]), self.Y(cur[1])); b = (self.X(xm), self.Y(ym)); e = (self.X(xe), self.Y(ye))
                cr = (b[0] - a[0]) * (e[1] - b[1]) - (b[1] - a[1]) * (e[0] - b[0])
                sweep = 1 if cr > 0 else 0
                d.append(f"A{r*self.k:.3f},{r*self.k:.3f} 0 0 {sweep} {e[0]:.3f},{e[1]:.3f}")
                cur = (xe, ye)
        if close:
            d.append("Z")
        self.sh.add(f'<path d="{" ".join(d)}" class="{cls}"/>')

    def text(self, x, y, t, cls="t", anchor="start", rot=0, dx=0, dy=0):
        X, Y = self.X(x) + dx, self.Y(y) + dy
        tr = f' transform="rotate({rot} {X:.3f} {Y:.3f})"' if rot else ""
        self.sh.add(f'<text x="{X:.3f}" y="{Y:.3f}" class="{cls}" text-anchor="{anchor}"{tr}>{esc(t)}</text>')

    def hdim(self, xa, xb, ya, yb, yl, label=None, cls="t"):
        Xa, Xb, Yl = self.X(xa), self.X(xb), self.Y(yl)
        for X, yf in ((Xa, ya), (Xb, yb)):
            Yf = self.Y(yf)
            s = 1 if Yl > Yf else -1
            self.sh.add(f'<line x1="{X:.3f}" y1="{Yf + s*0.6:.3f}" x2="{X:.3f}" y2="{Yl + s*1.0:.3f}" class="dl"/>')
        lab = label if label is not None else f(abs(xb - xa))
        L, Rr = sorted((Xa, Xb))
        if Rr - L < 4:
            self.sh.add(f'<line x1="{L-3:.3f}" y1="{Yl:.3f}" x2="{L:.3f}" y2="{Yl:.3f}" class="dl" marker-end="url(#ar)"/>'
                        f'<line x1="{Rr+3:.3f}" y1="{Yl:.3f}" x2="{Rr:.3f}" y2="{Yl:.3f}" class="dl" marker-end="url(#ar)"/>')
            self.sh.add(f'<text x="{Rr+3.5:.3f}" y="{Yl+0.7:.3f}" class="{cls}">{esc(lab)}</text>')
        else:
            self.sh.add(f'<line x1="{L:.3f}" y1="{Yl:.3f}" x2="{Rr:.3f}" y2="{Yl:.3f}" class="dl" marker-start="url(#ar)" marker-end="url(#ar)"/>')
            self.sh.add(f'<text x="{(L+Rr)/2:.3f}" y="{Yl-0.7:.3f}" class="{cls}" text-anchor="middle">{esc(lab)}</text>')

    def vdim(self, ya, yb, xa, xb, xl, label=None, cls="t"):
        Ya, Yb, Xl = self.Y(ya), self.Y(yb), self.X(xl)
        for Y, xf in ((Ya, xa), (Yb, xb)):
            Xf = self.X(xf)
            s = 1 if Xl > Xf else -1
            self.sh.add(f'<line x1="{Xf + s*0.6:.3f}" y1="{Y:.3f}" x2="{Xl + s*1.0:.3f}" y2="{Y:.3f}" class="dl"/>')
        lab = label if label is not None else f(abs(yb - ya))
        T, B = sorted((Ya, Yb))
        if B - T < 4:
            self.sh.add(f'<line x1="{Xl:.3f}" y1="{T-3:.3f}" x2="{Xl:.3f}" y2="{T:.3f}" class="dl" marker-end="url(#ar)"/>'
                        f'<line x1="{Xl:.3f}" y1="{B+3:.3f}" x2="{Xl:.3f}" y2="{B:.3f}" class="dl" marker-end="url(#ar)"/>')
            self.sh.add(f'<text x="{Xl-0.7:.3f}" y="{T-3.5:.3f}" class="{cls}" text-anchor="end">{esc(lab)}</text>')
        else:
            self.sh.add(f'<line x1="{Xl:.3f}" y1="{T:.3f}" x2="{Xl:.3f}" y2="{B:.3f}" class="dl" marker-start="url(#ar)" marker-end="url(#ar)"/>')
            self.sh.add(f'<text x="{Xl-0.7:.3f}" y="{(T+B)/2:.3f}" class="{cls}" text-anchor="middle" '
                        f'transform="rotate(-90 {Xl-0.7:.3f} {(T+B)/2:.3f})">{esc(lab)}</text>')


def circ3(a, b, cc):
    ax, ay = a; bx, by = b; cx, cy = cc
    d = 2 * (ax * (by - cy) + bx * (cy - ay) + cx * (ay - by))
    ux = ((ax*ax + ay*ay) * (by - cy) + (bx*bx + by*by) * (cy - ay) + (cx*cx + cy*cy) * (ay - by)) / d
    uy = ((ax*ax + ay*ay) * (cx - bx) + (bx*bx + by*by) * (ax - cx) + (cx*cx + cy*cy) * (bx - ax)) / d
    return (ux, uy), math.hypot(ax - ux, ay - uy)


def qarc(cx, cy, r, a0, a1):
    """Arc de a0 à a1 (degrés, repère y vers le bas) -> segment ('A', mid, end)."""
    am = math.radians((a0 + a1) / 2); ae = math.radians(a1)
    return ('A', cx + r * math.cos(am), cy + r * math.sin(am), cx + r * math.cos(ae), cy + r * math.sin(ae))


def rr_segs(x0, y0, x1, y1, r):
    """Rectangle à coins arrondis (contour fermé)."""
    k = r * (1 - math.sqrt(0.5))
    return [('M', x0 + r, y0), ('L', x1 - r, y0), ('A', x1 - k, y0 + k, x1, y0 + r),
            ('L', x1, y1 - r), ('A', x1 - k, y1 - k, x1 - r, y1),
            ('L', x0 + r, y1), ('A', x0 + k, y1 - k, x0, y1 - r),
            ('L', x0, y0 + r), ('A', x0 + k, y0 + k, x0 + r, y0)]



def legend(sh, x, y, items):
    for i, (cls, txt) in enumerate(items):
        yy = y + i * 3.4
        sh.add(f'<rect x="{x}" y="{yy-2}" width="4" height="2.4" class="{cls}"/>'
               f'<text x="{x+5.5}" y="{yy}" class="ts">{esc(txt)}</text>')


def notes(sh, x, y, lines, cls="ts", lh=2.4):
    for i, t in enumerate(lines):
        c2 = cls + (" hyp" if t.startswith("!") else "")
        sh.add(f'<text x="{x}" y="{y + i*lh:.2f}" class="{c2}">{esc(t.lstrip("!"))}</text>')



# ---------------------------------------------------------------- KiCad / DXF
def segs_to_prims(segs):
    """-> liste de ('line', p0, p1) / ('arc', p0, pm, p1)."""
    out, cur, start = [], None, None
    for s in segs:
        if s[0] == 'M':
            cur = start = (s[1], s[2])
        elif s[0] == 'L':
            p = (s[1], s[2])
            if cur != p:
                out.append(('line', cur, p))
            cur = p
        else:
            p = (s[3], s[4])
            out.append(('arc', cur, (s[1], s[2]), p))
            cur = p
    return out


KI_LAYERS = """	(layers
		(0 "F.Cu" signal)
		(31 "B.Cu" signal)
		(32 "B.Adhes" user "B.Adhesive")
		(33 "F.Adhes" user "F.Adhesive")
		(34 "B.Paste" user)
		(35 "F.Paste" user)
		(36 "B.SilkS" user "B.Silkscreen")
		(37 "F.SilkS" user "F.Silkscreen")
		(38 "B.Mask" user)
		(39 "F.Mask" user)
		(40 "Dwgs.User" user "User.Drawings")
		(41 "Cmts.User" user "User.Comments")
		(42 "Eco1.User" user "User.Eco1")
		(43 "Eco2.User" user "User.Eco2")
		(44 "Edge.Cuts" user)
		(45 "Margin" user)
		(46 "B.CrtYd" user "B.Courtyard")
		(47 "F.CrtYd" user "F.Courtyard")
		(48 "B.Fab" user)
		(49 "F.Fab" user)
	)"""
OX, OY = 100.0, 80.0


def ki_prims(prims, layer, w=0.1):
    out = []
    for p in prims:
        if p[0] == 'line':
            (a, b) = p[1], p[2]
            out.append(f'\t(gr_line (start {OX+a[0]:.4f} {OY+a[1]:.4f}) (end {OX+b[0]:.4f} {OY+b[1]:.4f}) '
                       f'(stroke (width {w}) (type solid)) (layer "{layer}"))')
        else:
            a, mm, b = p[1], p[2], p[3]
            out.append(f'\t(gr_arc (start {OX+a[0]:.4f} {OY+a[1]:.4f}) (mid {OX+mm[0]:.4f} {OY+mm[1]:.4f}) '
                       f'(end {OX+b[0]:.4f} {OY+b[1]:.4f}) (stroke (width {w}) (type solid)) (layer "{layer}"))')
    return out


def ki_rect(r, layer, w=0.1):
    return ki_prims(segs_to_prims([('M', r[0], r[1]), ('L', r[2], r[1]), ('L', r[2], r[3]), ('L', r[0], r[3]), ('L', r[0], r[1])]), layer, w)


def ki_text(x, y, t, layer="Cmts.User", size=1.0):
    t = t.replace('"', "'")
    return [f'\t(gr_text "{t}" (at {OX+x:.3f} {OY+y:.3f} 0) (layer "{layer}") '
            f'(effects (font (size {size} {size}) (thickness {size*0.15:.3f})) (justify left)))']


def ki_poly(pts, layer):
    """Polygone plein (sérigraphie du logo)."""
    xy = " ".join(f"(xy {OX+x:.4f} {OY+y:.4f})" for x, y in pts)
    return [f'\t(gr_poly (pts {xy}) (stroke (width 0) (type solid)) (fill solid) (layer "{layer}"))']


def ki_logo(x, y, h, layer, mirror=False):
    """Logo Electro Créa (tools/logo_electrocrea.py), bloc centré en (x, y), haut de h mm."""
    import sys
    sys.path.insert(0, os.path.join(HERE, "..", "..", "tools"))
    import logo_electrocrea
    return [l for poly in logo_electrocrea.polygons(x, y, h, mirror) for l in ki_poly(poly, layer)]


def ki_board(name, thickness, body):
    return "\n".join([
        "(kicad_pcb", "\t(version 20240108)", '\t(generator "gen_plans")', '\t(generator_version "8.0")',
        f"\t(general (thickness {thickness}) (legacy_teardrops no))", '\t(paper "A4")', KI_LAYERS,
        "\t(setup (pad_to_mask_clearance 0) (allow_soldermask_bridges_in_footprints no))",
        '\t(net 0 "")', *body, ")", ""])


def rect_segs(r):
    return [('M', r[0], r[1]), ('L', r[2], r[1]), ('L', r[2], r[3]), ('L', r[0], r[3]), ('L', r[0], r[1])]


def dxf_write(path, prims_by_layer, H):
    """DXF R12 minimal, y vers le haut (y_dxf = H - y)."""
    L = ["0", "SECTION", "2", "HEADER", "9", "$ACADVER", "1", "AC1009", "9", "$INSUNITS", "70", "4", "0", "ENDSEC",
         "0", "SECTION", "2", "ENTITIES"]
    for layer, prims in prims_by_layer.items():
        for p in prims:
            if p[0] == 'line':
                a, b = p[1], p[2]
                L += ["0", "LINE", "8", layer, "10", f"{a[0]:.4f}", "20", f"{H-a[1]:.4f}", "30", "0",
                      "11", f"{b[0]:.4f}", "21", f"{H-b[1]:.4f}", "31", "0"]
            else:
                a, mm, b = [(q[0], H - q[1]) for q in p[1:]]
                (cx, cy), r = circ3(a, mm, b)
                ang = lambda q: math.degrees(math.atan2(q[1] - cy, q[0] - cx)) % 360
                aa, am, ab = ang(a), ang(mm), ang(b)
                ccw = (am - aa) % 360 < (ab - aa) % 360
                s0, s1 = (aa, ab) if ccw else (ab, aa)
                L += ["0", "ARC", "8", layer, "10", f"{cx:.4f}", "20", f"{cy:.4f}", "30", "0", "40", f"{r:.4f}",
                      "50", f"{s0:.4f}", "51", f"{s1:.4f}"]
    L += ["0", "ENDSEC", "0", "EOF"]
    with open(path, "w") as fh:
        fh.write("\n".join(L) + "\n")




def rounded_corner(xc, yc, r, dir_in, dir_out):
    """Raccord R entre deux segments perpendiculaires au point (xc, yc).
    dir_in : direction d'arrivée, dir_out : direction de départ (vecteurs unitaires)."""
    p0 = (xc - dir_in[0] * r, yc - dir_in[1] * r)
    p1 = (xc + dir_out[0] * r, yc + dir_out[1] * r)
    cx, cy = p0[0] + dir_out[0] * r, p0[1] + dir_out[1] * r
    k = r / math.sqrt(2)
    mx = cx - (dir_out[0] - dir_in[0]) * k
    my = cy - (dir_out[1] - dir_in[1]) * k
    return [('L', *p0), ('A', mx, my, *p1)]





def pocket_segs(x0, y0, x1, y1, tb_w, tb_d, tab=None):
    """Ouverture rectangulaire avec dégagements d'angle (T-bone verticaux, R = tb_w/2)
    et, en option, une languette vers le bas tab = (n0, n1, y_fond) pour le FPC."""
    r = tb_w / 2
    t0, t1 = y0 - tb_d, y1 + tb_d
    s = [('M', x0 + tb_w, y0), ('L', x0 + tb_w, t0 + r), ('A', x0 + r, t0, x0, t0 + r),
         ('L', x0, t1 - r), ('A', x0 + r, t1, x0 + tb_w, t1 - r), ('L', x0 + tb_w, y1)]
    if tab:
        n0, n1, yf = tab
        s += [('L', n0, y1)] + rounded_corner(n0, yf, 0.5, (0, 1), (1, 0)) + \
             rounded_corner(n1, yf, 0.5, (1, 0), (0, -1)) + [('L', n1, y1)]
    s += [('L', x1 - tb_w, y1), ('L', x1 - tb_w, t1 - r), ('A', x1 - r, t1, x1, t1 - r),
          ('L', x1, t0 + r), ('A', x1 - r, t0, x1 - tb_w, t0 + r), ('L', x1 - tb_w, y0), ('L', x0 + tb_w, y0)]
    return s


def around(rect, r, n0, n1):
    """Contour extérieur d'un rectangle à angles R, parcouru depuis (n0, bas) vers la gauche,
    tout autour, jusqu'à (n1, bas) : sert aux contours avec une encoche ouverte vers le bas."""
    x0, y0, x1, y1 = rect
    k = r * (1 - math.sqrt(0.5))
    return [('L', x0 + r, y1), ('A', x0 + k, y1 - k, x0, y1 - r), ('L', x0, y0 + r), ('A', x0 + k, y0 + k, x0 + r, y0),
            ('L', x1 - r, y0), ('A', x1 - k, y0 + k, x1, y0 + r), ('L', x1, y1 - r), ('A', x1 - k, y1 - k, x1 - r, y1),
            ('L', n1, y1)]


def pcb_outline():
    """PCB : contour du logement avec l'encoche FPC ouverte vers le bas (un seul contour)."""
    n0, yt, n1, yb = SLOT
    rn = P["NOTCH_R"]
    return ([('M', n0, yb)] + around(PCB, P["PCB_R"], n0, n1) + [('L', n1, yt + rn)]
            + rounded_corner(n1, yt, rn, (0, -1), (-1, 0)) + rounded_corner(n0, yt, rn, (-1, 0), (0, 1))
            + [('L', n0, yb)])


def jig_outline():
    """Gabarit : un seul contour en C. L'ouverture du verre (dégagements d'angle) rejoint
    le bord bas par l'encoche du FPC."""
    x0, y0, x1, y1 = JIG_OPEN
    tb_w, tb_d = 1.0, 0.6
    r = tb_w / 2
    t0, t1 = y0 - tb_d, y1 + tb_d
    n0, _, n1, yb = SLOT
    return ([('M', n1, yb), ('L', n1, y1), ('L', x1 - tb_w, y1), ('L', x1 - tb_w, t1 - r), ('A', x1 - r, t1, x1, t1 - r),
             ('L', x1, t0 + r), ('A', x1 - r, t0, x1 - tb_w, t0 + r), ('L', x1 - tb_w, y0),
             ('L', x0 + tb_w, y0), ('L', x0 + tb_w, t0 + r), ('A', x0 + r, t0, x0, t0 + r),
             ('L', x0, t1 - r), ('A', x0 + r, t1, x0 + tb_w, t1 - r), ('L', x0 + tb_w, y1),
             ('L', n0, y1), ('L', n0, yb)]
            + around(JIG, P["PCB_R"], n0, n1))


def evenodd(sh):
    sh.el[-1] = sh.el[-1].replace('<path ', '<path fill-rule="evenodd" ', 1)


def fpc_front(v, cls="fpc"):
    """FPC déplié vu de face (contour simplifié : zone de pliage puis queue)."""
    w2, t2 = P["FPC_W"] / 2, P["FPC_TW"] / 2
    yb = G[3] + P["FPC_BA"]
    v.path([('M', FPC_X - w2, G[3]), ('L', FPC_X + w2, G[3]), ('L', FPC_X + w2, yb), ('L', FPC_X + t2, yb + 0.8),
            ('L', FPC_X + t2, G[3] + P["FPC_L"]), ('L', FPC_X - t2, G[3] + P["FPC_L"]), ('L', FPC_X - t2, yb + 0.8),
            ('L', FPC_X - w2, yb), ('L', FPC_X - w2, G[3])], cls)


# ---------------------------------------------------------------- planches
def plate_origine():
    sh = Sheet(250, 124, "Planche 1 — Écran d'origine : verre 64 × 47,3 × 2,7, PCB collé 64 × 35 × 1,6, nappe 7 contacts pas 1,0")
    ys1 = P["NAP_Y"] - P["NAP_FREE"]
    ys0 = ys1 - P["NAP_SOLD"]
    v = View(sh, 14, 30, 1, title="Vue de face (côté utilisateur)")
    v.rect(0, 0, W0, H0, "glass")
    v.rect(*PCB0, "pcbx")
    v.rect(*WIN, "win")
    v.text(WIN[0] + 1, WIN[1] + 3, "fenêtre de la coque 56 × 36,5", "ts")
    v.text(WIN[0] + 1, WIN[1] + 5.4, "(centrée en largeur : supposé)", "ts hyp")
    v.line(NAP_XF, PCB0[1] - 2, NAP_XF, H0 + 2, "ctr")
    v.hdim(0, W0, 0, 0, -2.5)
    v.vdim(0, H0, 0, 0, -3)
    v.vdim(0, WIN[1], WIN[0], WIN[0], W0 + 3)
    v.vdim(WIN[1], WIN[3], WIN[2], WIN[2], W0 + 3)
    v.hdim(WIN[0], WIN[2], WIN[3], WIN[3], H0 + 9)
    v.hdim(0, NAP_XF, H0, H0, H0 + 4.5, f"{f(NAP_XF)} (axe nappe)")
    # derrière
    v = View(sh, 106, 30, 1, mirror_w=W0, title="Vue de derrière")
    v.rect(0, 0, W0, H0, "glass")
    v.rect(*PCB0, "pcb")
    x0n, x1n = NAP_XF - P["NAP_W"] / 2, NAP_XF + P["NAP_W"] / 2
    v.rect(x0n, ys0, x1n, P["NAP_Y"], "nap")
    v.rect(x0n, ys0, x1n, ys1, "", 'fill="url(#hat)"')
    for i in range(P["NAP_N"]):
        xc = NAP_XF + (i - (P["NAP_N"] - 1) / 2) * P["NAP_P"]
        v.line(xc, ys0 + 0.3, xc, P["NAP_Y"], "napl")
    v.text(x0n - 1, (ys0 + ys1) / 2 + 0.7, "soudure (longueur supposée)", "ts hyp")
    v.text(x0n - 1, P["NAP_Y"] + 0.7, "coude vers l'arrière → carte mère", "ts")
    v.line(NAP_XF, PCB0[1] - 2, NAP_XF, H0 + 2, "ctr")
    v.line(-2, P["NAP_Y"], W0 + 2, P["NAP_Y"], "ctr")
    v.hdim(0, NAP_XF, H0, H0, H0 + 10, f"{f(P['NAP_XR'])} (axe, depuis le bord droit)")
    v.hdim(x0n, x1n, P["NAP_Y"], P["NAP_Y"], H0 + 4, f"{f(P['NAP_W'])}")
    v.vdim(0, PCB0[1], W0, W0, W0 + 4)
    v.vdim(PCB0[1], PCB0[3], W0, W0, W0 + 4)
    v.vdim(PCB0[3], H0, W0, W0, W0 + 4)
    v.vdim(0, P["NAP_Y"], 0, NAP_XF, -4, f"{f(P['NAP_Y'])} coude de la nappe")
    v.vdim(ys1, P["NAP_Y"], x0n, x0n, x0n - 4, f(P["NAP_FREE"]))
    v.text(W0 - 42, PCB0[1] + 20, "PCB 64 × 35 × 1,6 collé", "t", "middle")
    v.text(W0 - 42, PCB0[1] + 23, "(décalé de 10 du haut)", "ts", "middle")
    # coupe
    k = 1.5
    v = View(sh, 196, 30, k, title="Coupe axe nappe, 1,5 : 1")
    e0 = P["E0"]
    v.rect(-3, -3, -0.2, WIN[1], "case"); v.rect(-3, WIN[3], -0.2, H0 + 3, "case")
    v.rect(-3, -3, 6.5, -0.2, "case"); v.rect(-3, H0 + 0.2, 6.5, H0 + 3, "case")
    v.rect(0, 0, e0, H0, "glass")
    v.rect(e0, PCB0[1], e0 + P["PCB0_T"], PCB0[3], "pcb")
    zc = e0 + P["PCB0_T"] + 0.1
    rb = P["J1_RB"]
    v.rect(zc - 0.1, ys0, zc + 0.15, ys1, "nap")
    v.path([('M', zc, ys0), ('L', zc, P["NAP_Y"] - rb), qarc(zc + rb, P["NAP_Y"] - rb, rb, 180, 90),
            ('L', zc + rb + 5, P["NAP_Y"])], "napl", False)
    v.text(zc + rb + 5.5, P["NAP_Y"] + 0.6, "vers carte mère", "ts")
    v.hdim(0, e0, H0, H0, H0 + 4.5, f(e0))
    v.hdim(e0, e0 + P["PCB0_T"], PCB0[1], PCB0[1], PCB0[1] - 3, "1,6")
    v.vdim(0, P["NAP_Y"], 0, zc + rb, -5, f(P["NAP_Y"]))
    v.text(-3, H0 + 9, "coque : fenêtre et bords du logement", "ts")
    notes(sh, 14, 106, [
        "Relevés : logement 64 × 47,3, écran 2,7 d'épaisseur ; PCB 64 × 35 × 1,6 à 10 du haut ; nappe 8 mm, 7 contacts pas 1,0, axe à 46 du bord droit vu de derrière,",
        "soudée en haut, à plat vers le bas, coudée vers l'arrière à 40 du haut ; fenêtre 56 × 36,5 dont le haut est à 2 du haut de l'écran. Les bords du logement dépassent l'écran.",
        "!À relever : position de la fenêtre en largeur ; profondeur des bords du logement ; ce qui maintient l'écran par l'arrière ; ordre des 7 signaux et tension.",
    ])
    return sh


def plate_implantation():
    sh = Sheet(250, 132, "Planche 2 — LS027B7DH01 calé sur la fenêtre (vue de face, cotes Sharp figure 8-1)")
    v = View(sh, 24, 34, 1.45)
    sh.add('<text x="24" y="19" class="tv">Vue de face, 1,45 : 1</text>')
    v.rect(0, 0, W0, H0, "hid")
    v.rect(*G, "glass")
    v.rect(*AA, "aa")
    v.rect(FPC_X - P["FPC_W"] / 2, G[3], FPC_X + P["FPC_W"] / 2, G[3] + P["FPC_BA"], "fpcx")
    v.rect(*WIN, "win")
    v.line(AA_C[0], -3, AA_C[0], H0 + 7, "ctr")
    v.line(-3, AA_C[1], W0 + 3, AA_C[1], "ctr")
    v.text(AA_C[0], AA_C[1] - 6, "zone active 400 × 240 pts, 58,8 × 35,28", "t", "middle")
    v.text(AA_C[0], AA_C[1] - 3, f"visibles dans la fenêtre : {VIS_PX[0]:.0f} × {VIS_PX[1]:.0f} pts", "t", "middle")
    v.text(FPC_X + P["FPC_W"] / 2 + 1, G[3] + 2.0, "FPC, zone de pliage (la queue est repliée derrière)", "ts")
    v.hdim(WIN[0], AA[0], WIN[1], AA[1], -3)
    v.hdim(AA[2], WIN[2], AA[1], WIN[1], -3)
    v.hdim(WIN[0], WIN[2], WIN[1], WIN[1], -7, "56 fenêtre")
    v.hdim(0, G[0], H0, G[3], H0 + 6)
    v.hdim(G[0], G[2], G[3], G[3], H0 + 10, "62,8 verre")
    v.hdim(0, W0, H0, H0, H0 + 14, "64 logement")
    v.hdim(G[0], FPC_X, G[3], G[3], H0 + 6, f"{f(P['FPC_XC'])} axe FPC et zone active")
    v.hdim(FPC_X - P["FPC_W"] / 2, FPC_X + P["FPC_W"] / 2, G[3] + P["FPC_BA"], G[3] + P["FPC_BA"], G[3] + P["FPC_BA"] + 1.2)
    v.vdim(0, G[1], G[0], G[0], -4)
    v.vdim(G[1], AA[1], G[0], AA[0], -9)
    v.vdim(WIN[1], AA[1], WIN[0], AA[0], -4)
    v.vdim(AA[1], AA[3], AA[0], AA[0], -4)
    v.vdim(AA[3], WIN[3], AA[0], WIN[0], -4)
    v.vdim(G[1], G[3], G[2], G[2], W0 + 4, "42,82 verre")
    v.vdim(0, WIN[1], W0, WIN[2], W0 + 9)
    v.vdim(G[3], G[3] + P["FPC_BA"], G[2], FPC_X, W0 + 9, f"{f(P['FPC_BA'])} zone de pliage")
    legend(sh, 140, 28, [("hid", "logement de l'écran d'origine 64 × 47,3"), ("win", "fenêtre de la coque 56 × 36,5"),
                         ("glass", "verre Sharp 62,8 × 42,82 × 1,64"), ("aa", "zone active 58,8 × 35,28"),
                         ("fpcx", "FPC 10 c. pas 0,5")])
    notes(sh, 140, 49, [
        "Calage retenu :",
        f"• verre centré en largeur ({f(GX)} de jeu de chaque côté), son haut",
        f"  à {f(GY)} sous le haut du logement ;",
        f"• zone active dans la fenêtre : {f(AA[1]-WIN[1])} en haut, {f(WIN[3]-AA[3])} en bas.",
        f"  Centrage exact pour un décalage de {f(GY_CENTRE)} ({f((WIN[3]-WIN[1]-P['AAH'])/2)} de chaque côté).",
        f"• en largeur la zone active déborde la fenêtre de {f(WIN[0]-AA[0])} de chaque côté :",
        f"  {f((WIN[0]-AA[0])/PIX, 1)} colonnes cachées à gauche et à droite.",
        "",
        "Cotes Sharp (fig. 8-1) : zone active à 2,0 ± 0,15 du bord gauche",
        "et du haut du verre ; FPC centré sur 31,4 ± 0,15, 9,47 de large",
        "sur 6,06 (zone de pliage), puis queue de 5,5 à raidisseur PI.",
        "Tolérances verre ± 0,2 : la position vient du gabarit de collage.",
        "",
        "!Fenêtre supposée centrée en largeur : à confirmer.",
        "!Longueur du FPC 13,6 lue à l'échelle (non cotée) : à mesurer.",
        "",
        "Firmware : 380 colonnes utiles. 132 × 64 d'origine × 2 = 264 × 128 ;",
        "× 3 (396) ne tient plus en largeur.",
    ], "ts", 2.55)
    return sh


def plate_pcb():
    sh = Sheet(250, 126, f"Planche 3 — PCB adaptateur FR4 {f(P['PCB_T'])} au contour du logement : il cale le verre et porte les connecteurs")
    v = View(sh, 14, 30, 1.0, title="Face avant (côté verre)")
    v.path(pcb_outline(), "pcb"); evenodd(sh)
    v.rect(*G, "silk")
    v.rect(*AA, "hid")
    v.text(W0 / 2, G[1] + 8, "verre collé ici (adhésif transfert 0,058)", "ts", "middle")
    v.text(W0 / 2, G[1] + 10.4, "repères de sérigraphie aux 4 coins", "ts", "middle")
    v.text(W0 / 2, G[1] + 14, "cuivre plein (masse), aucun composant", "ts", "middle")
    v.hdim(0, PCB[0], 0, PCB[1], -2.5)
    v.hdim(PCB[0], PCB[2], PCB[1], PCB[1], -2.5)
    v.vdim(PCB[1], PCB[3], PCB[0], PCB[0], -3)
    v.hdim(PCB[0], SLOT[0], PCB[3], SLOT[3], H0 + 4)
    v.hdim(SLOT[0], SLOT[2], SLOT[3], SLOT[3], H0 + 4)
    v.text(SLOT[2] + 1, SLOT[1] + 1.4, f"fond à {f(SLOT[1]-G[3])} sous le verre, ouverte vers le bas", "ts")
    v.vdim(PCB[1], G[1], G[2], G[2], W0 + 8)
    v.text(SLOT[0] - 0.5, SLOT[1] + 1.4, "encoche FPC", "ts", "end")
    v.text(1, H0 + 9.5, f"angles R {f(P['PCB_R'])} ; jeu {f(pc)} par côté dans le logement 64 × 47,3", "ts")

    v = View(sh, 104, 30, 1.0, mirror_w=W0, title="Face arrière (composants)")
    v.path(pcb_outline(), "pcb"); evenodd(sh)
    v.rect(*COMP, "zone")
    v.text(W0 - 46, COMP[1] + 3, "zone composants = volume du PCB d'origine", "ts", "middle")
    v.text(W0 - 46, COMP[1] + 5.4, f"hauteur ≤ {f(P['PCB0_T'])} (de z {f(Z_PCB_R)} à {f(Z_ORIG_R)})", "ts", "middle")
    v.text(W0 - 46, COMP[1] + 8, "pompe de charge 5 V, C 0,1 / 0,1 / 1 µF,", "ts", "middle")
    v.text(W0 - 46, COMP[1] + 10.4, "ponts EXTMODE", "ts", "middle")
    fx0, fx1 = FPC_X - P["FPC_TW"] / 2, FPC_X + P["FPC_TW"] / 2
    v.rect(fx0, y_tail_end, fx1, y_v, "fpc")
    v.rect(*J2, "cmp")
    v.text(FPC_X, (J2[1] + J2[3]) / 2 + 0.7, "J2", "t", "middle")
    nx0, nx1 = NAP_XF - P["NAP_W"] / 2, NAP_XF + P["NAP_W"] / 2
    v.rect(nx0, J1_ENTRY - 2.5, nx1, P["NAP_Y"], "nap")
    v.rect(*J1, "cmp")
    v.text(NAP_XF, (J1[1] + J1[3]) / 2 + 0.7, "J1", "t", "middle")
    v.line(nx0 - 2, P["NAP_Y"], nx1 + 2, P["NAP_Y"], "ctr")
    v.line(NAP_XF, COMP[1], NAP_XF, H0 + 2, "ctr")
    v.line(FPC_X, COMP[1], FPC_X, H0 + 2, "ctr")
    v.hdim(0, NAP_XF, PCB[3], H0, H0 + 4, f"{f(P['NAP_XR'])} (depuis le bord droit)")
    v.hdim(0, FPC_X, PCB[3], H0, H0 + 8, f"{f(FPC_X)}")
    v.vdim(0, J1_ENTRY, J1[2], J1[2], -3, f"{f(J1_ENTRY)}")
    v.vdim(J1_ENTRY, P["NAP_Y"], J1[2], J1[2], -3, f(P["NAP_FREE"]))
    v.vdim(0, J2_ENTRY, J2[0], J2[0], -8, f"{f(J2_ENTRY)}", "t hyp")
    v.vdim(0, COMP[1], W0, W0, W0 + 3)

    notes(sh, 186, 30, [
        "J1 — vers la carte mère :",
        "Molex 200528-0070, FFC 7 c. pas 1,0,",
        "contacts dessous, verrou à l'avant,",
        f"bouche vers le bas, {f(P['NAP_FREE'])} au-dessus",
        "du coude d'origine (y 40).",
        f"!{f(P['J1_H'])} de haut : place à confirmer.",
        "Brochage et nappe : planche 6.",
        "",
        "J2 — FPC Sharp replié au dos à",
        "travers l'encoche : 10 c. pas 0,5 à",
        "double contact : Hirose FH34SRJ-",
        "10S-0.5SH(50), 1,0 de haut, FPC 0,3.",
        f"Bouche à y = {f(J2_ENTRY)}, d'après",
        f"L = {f(P['FPC_L'])} et {f(P['J2_INS'])} engagés.",
        "!L lue à l'échelle : à mesurer",
        "!sur l'écran avant fabrication.",
        "",
        f"Nappe neuve : FFC type A de {f(P['NAP_L'])}",
        f"pour {f(NAP_NEED, 1)} nécessaires :",
        f"{f(P['NAP_L'] - NAP_NEED, 1)} de mou à loger.",
    ], "ts", 2.55)
    legend(sh, 186, 86, [("pcb", f"PCB FR4 {f(P['PCB_T'])}"), ("silk", "sérigraphie : place du verre"),
                         ("fpc", "FPC Sharp rabattu"), ("nap", "nappe 7 c."), ("cmp", "connecteurs (type)")])
    return sh


def plate_gabarit():
    sh = Sheet(250, 124, f"Planche 4 — Gabarit de collage FR4 {f(P['JIG_T'])} (outillage, retiré après collage) et montage")
    v = View(sh, 16, 46, 1.0, title="Gabarit posé sur la face avant du PCB")
    v.path(jig_outline(), "ring")
    v.rect(*PCB, "hid")
    v.rect(*G, "hid")
    v.hdim(PCB[0], JIG_OPEN[0], JIG[1], JIG_OPEN[1], JIG[1] - 2.5)
    v.hdim(JIG_OPEN[0], JIG_OPEN[2], JIG_OPEN[1], JIG_OPEN[1], JIG[1] - 2.5)
    v.vdim(JIG[1], PCB[1], JIG[0], PCB[0], -3)
    v.vdim(PCB[1], JIG_OPEN[1], PCB[0], JIG_OPEN[0], -6.5)
    v.vdim(JIG_OPEN[1], JIG_OPEN[3], JIG_OPEN[0], JIG_OPEN[0], -3)
    v.hdim(SLOT[0], SLOT[2], SLOT[3], SLOT[3], H0 + 4)
    v.text(W0 / 2, H0 / 2 - 2, f"ouverture = verre + {f(jc)} par côté", "ts", "middle")
    v.text(W0 / 2, H0 / 2 + 0.5, f"côtés et bas = ceux du PCB, {f(P['JIG_EXT'])} de plus en haut :", "ts", "middle")
    v.text(W0 / 2, H0 / 2 + 3, "on aligne les bords gauche et bas contre une équerre", "ts", "middle")
    v.text(W0 / 2, H0 / 2 + 6.5, "dégagements d'angle R 0,5 : les angles vifs", "ts", "middle")
    v.text(W0 / 2, H0 / 2 + 9, "du verre ne portent pas", "ts", "middle")
    notes(sh, 100, 26, [
        "Montage :",
        "1. PCB adaptateur câblé (J1, J2, pompe de charge). Nettoyer la face avant à l'IPA.",
        "2. Poser le gabarit sur la face avant du PCB, bords gauche et bas alignés contre une équerre.",
        "3. Poser l'adhésif transfert (0,058, type 3M 467MP) sur le PCB dans l'ouverture,",
        "   en laissant libre l'encoche du FPC.",
        "4. Glisser la queue du FPC dans l'encoche par le bas, vers l'arrière, sans le plier",
        "   à moins de 0,8 mm du verre ni vers le polariseur (spec Sharp 8-2).",
        "5. Descendre le verre dans l'ouverture, face d'affichage vers l'avant, puis presser",
        "   uniformément (pas en un point : la spec limite la contrainte sur le verre).",
        "6. Retirer le gabarit. Rabattre le FPC sur le dos du PCB et l'insérer dans J2 :",
        "   c'est l'unique pliage (Sharp : 3 au plus).",
        "7. Brancher la nappe 7 c. dans J1 et mettre l'ensemble dans le logement de la coque,",
        "   verre contre la fenêtre. Les bords du logement tiennent le PCB, qui tient le verre.",
        "",
        "Pourquoi un gabarit et pas une entretoise :",
        "le contour du PCB est celui du logement, c'est lui qui positionne l'ensemble dans",
        "la coque. Le gabarit ne sert qu'à poser le verre au bon endroit sur le PCB, puis il",
        "est réutilisable pour l'exemplaire suivant. La précision vient des contours fraisés",
        "(± 0,1 à ± 0,2 selon le fabricant), comme pour la sérigraphie de repérage.",
        "",
        "!À vérifier : ce qui maintient l'écran d'origine par l'arrière. Le dos du nouveau PCB",
        f"!est à z = {f(Z_PCB_R)}, contre {f(Z_ORIG_R)} pour le PCB d'origine : si un appui arrière existait sur le",
        "!PCB d'origine, prévoir une cale (mousse 1,5 ou entretoises sur la zone composants).",
        "!Si la fenêtre laisse voir des bords du verre : film noir adhésif 0,05 (Sharp : pilotes",
        f"!à protéger de la lumière). Zone active centrée : {f(AA[1]-WIN[1])} de bordure inactive visible en haut",
        f"!et {f(WIN[3]-AA[3])} en bas.",
    ], "ts", 2.65)
    return sh


def plate_coupes():
    sh = Sheet(250, 126, "Planche 5 — Coupes (z : profondeur depuis la face avant du verre = face avant d'origine)")

    def coque(v, ylo, yhi, zmax):
        v.rect(-2.5, ylo, -0.2, WIN[1], "case") if WIN[1] > ylo else None
        v.rect(-2.5, max(WIN[3], ylo), -0.2, yhi, "case") if WIN[3] < yhi else None
        if yhi >= H0:
            v.rect(-2.5, H0 + 0.2, zmax, yhi + 2, "case")
        if ylo <= 0:
            v.rect(-2.5, ylo - 2, zmax, -0.2, "case")

    def ghost(v, ylo, yhi):
        v.rect(0, max(0, ylo), Z_ORIG_G, min(H0, yhi), "ghost")
        v.rect(Z_ORIG_G, max(PCB0[1], ylo), Z_ORIG_R, min(PCB0[3], yhi), "ghost")

    def stack(v, ylo, yhi, cut_slot):
        v.rect(0, max(G[1], ylo), Z_G_R, min(G[3], yhi), "glass")
        v.rect(Z_G_R, max(G[1], ylo), Z_PCB_F, min(G[3], yhi), "tape")
        if cut_slot:
            v.rect(Z_PCB_F, max(PCB[1], ylo), Z_PCB_R, SLOT[1], "pcb")
        else:
            v.rect(Z_PCB_F, max(PCB[1], ylo), Z_PCB_R, min(PCB[3], yhi), "pcb")

    # vue d'ensemble A-A
    k = 1.5
    v = View(sh, 18, 30, k, title=f"Coupe A-A (x = {f(FPC_X)}), 1,5 : 1")
    coque(v, -1, H0, 6.0)
    ghost(v, 0, H0)
    stack(v, 0, H0, True)
    v.rect(0, AA[1], 0.35, AA[3], "aa")
    v.rect(Z_PCB_R, J2[1], Z_PCB_R + P["J2_H"], J2[3], "cmp")
    v.path([('M', Z_FPC, G[3] - 0.6), ('L', Z_FPC, y_b1), qarc(Z_FPC + R, y_b1, R, 180, 90),
            ('L', z_back - R, y_v), qarc(z_back - R, y_v - R, R, 90, 0), ('L', z_back, y_tail_end)], "fpcl", False)
    v.vdim(-0.2, WIN[1], -2.5, -2.5, -4.5, f(WIN[1]))
    v.vdim(WIN[1], AA[1], -0.2, 0, -4.5, f(AA[1] - WIN[1]))
    v.vdim(AA[3], WIN[3], 0, -0.2, -4.5, f(WIN[3] - AA[3]))
    v.hdim(0, Z_PCB_R, PCB[3], PCB[3], H0 + 5.5, f(Z_PCB_R))
    v.text(7.5, 6, "verre", "ts"); v.text(7.5, 8.4, "PCB 1,0", "ts")
    v.text(7.5, 10.8, "volume d'origine", "ts hyp")
    v.text(Z_PCB_R + 1.6, (J2[1] + J2[3]) / 2 + 0.6, "J2", "ts")
    v.text(-2.5, H0 + 9.5, "coque : fenêtre, bords du logement", "ts")

    # détail FPC
    k = 4
    y0 = 40.5
    v = View(sh, 64, 30 - k * y0, k)
    sh.add(f'<text x="64" y="21" class="tv">Détail A-A : FPC, 4 : 1</text>')
    yhi = H0 + 0.9
    sh.add(f'<clipPath id="ca"><rect x="{v.X(-2.6):.2f}" y="{v.Y(y0):.2f}" width="{k*9.6:.2f}" height="{k*(yhi-y0):.2f}"/></clipPath><g clip-path="url(#ca)">')
    coque(v, y0 - 2, H0, 7.0)
    ghost(v, y0 - 2, H0)
    stack(v, y0 - 2, H0, True)
    # bas du verre : le verre CF et le polariseur s'arrêtent LEDGE avant le bord ; le FPC est collé sur le verre TFT
    v.rect(-0.05, G[3] - P["LEDGE"], Z_FPC - tF / 2, G[3] + 0.05, "bare")
    v.line(Z_FPC - tF / 2, G[3] - P["LEDGE"], Z_FPC - tF / 2, G[3], "glassl")
    v.path([('M', Z_FPC, G[3] - 1.4), ('L', Z_FPC, y_b1), qarc(Z_FPC + R, y_b1, R, 180, 90),
            ('L', z_back - R, y_v), qarc(z_back - R, y_v - R, R, 90, 0), ('L', z_back, y0 - 2)], "fpcl", False)
    sh.add('</g>')
    v.vdim(G[3], y_b1, Z_FPC, Z_FPC, -1.2, f(P["FPC_BEND"]), "ts")
    v.vdim(G[3], SLOT[1], Z_PCB_R, Z_PCB_R, Z_PCB_R + 2.0, f(SLOT[1] - G[3]), "ts")
    v.hdim(0, Z_FPC, y0, y0, y0 - 0.6, f(Z_FPC), "ts")
    v.text(Z_FPC + 0.4, H0 + 2.0, f"plis R {f(R)} (spec ≥ 0,45)", "ts")
    v.text(Z_PCB_R + 0.3, y0 + 1.6, "FPC sur le dos du PCB → J2", "ts")

    # B-B
    y0b = math.floor(J1[1] - 1.5)          # la fenêtre de la coupe commence au-dessus de J1
    k = 2.5
    v = View(sh, 118, 30 - k * y0b, k)
    sh.add(f'<text x="118" y="21" class="tv">Coupe B-B (x = {f(NAP_XF)}, axe nappe), {f(k)} : 1</text>')
    sh.add(f'<clipPath id="cb"><rect x="{v.X(-2.6):.2f}" y="{v.Y(y0b):.2f}" width="{k*11:.2f}" height="{k*(yhi-y0b):.2f}"/></clipPath><g clip-path="url(#cb)">')
    coque(v, y0b - 2, H0, 9.0)
    ghost(v, y0b - 2, H0)
    stack(v, y0b - 2, H0, False)
    v.rect(Z_PCB_R, J1[1], Z_PCB_R + P["J1_H"], J1[3], "cmp")
    zn = Z_PCB_R + 0.5
    rb = P["J1_RB"]
    v.path([('M', zn, J1[1] + 1.5), ('L', zn, P["NAP_Y"] - rb), qarc(zn + rb, P["NAP_Y"] - rb, rb, 180, 90),
            ('L', zn + 9, P["NAP_Y"])], "napl", False)
    sh.add('</g>')
    v.text(Z_PCB_R + P["J1_H"] + 0.3, (J1[1] + J1[3]) / 2, "J1", "t")
    v.text(zn + 2.2, P["NAP_Y"] - 0.5, "→ carte mère", "ts")
    v.vdim(J1[3], P["NAP_Y"], Z_PCB_R + P["J1_H"], zn, Z_PCB_R + P["J1_H"] + 5.5, f(P["NAP_FREE"]), "ts")
    v.hdim(Z_PCB_R, Z_PCB_R + P["J1_H"], J1[1], J1[1], J1[1] - 0.8, f(P["J1_H"]), "ts")
    v.hdim(Z_PCB_R, Z_ORIG_R, y0b, y0b, y0b - 0.6, f(Z_ORIG_R - Z_PCB_R), "ts")

    rows = [("verre Sharp", f(0), f(Z_G_R)), ("adhésif transfert", f(Z_G_R), f(Z_PCB_F)),
            ("PCB adaptateur", f(Z_PCB_F), f(Z_PCB_R)), ("connecteurs, pompe", f(Z_PCB_R), f"≤ {f(Z_ORIG_R)}"),
            ("— origine : verre", "0", f(Z_ORIG_G)), ("— origine : PCB", f(Z_ORIG_G), f(Z_ORIG_R))]
    x, y = 186, 26
    sh.add(f'<text x="{x}" y="{y}" class="tv">Empilage (z en mm)</text>')
    for i, (aa_, b, cc) in enumerate(rows):
        yy = y + 5 + i * 3
        sh.add(f'<text x="{x}" y="{yy}" class="ts">{esc(aa_)}</text><text x="{x+36}" y="{yy}" class="ts">{b}</text><text x="{x+48}" y="{yy}" class="ts">{cc}</text>')
    notes(sh, x, y + 26, [
        "Le verre est exactement à la place",
        "de la face avant d'origine ; le dos",
        f"du PCB ({f(Z_PCB_R)}) tombe sur la face",
        f"avant du PCB d'origine ({f(Z_ORIG_G)}).",
        "",
        "FPC : sort à 0,88 sous la face avant",
        "(sur le verre arrière), plié vers",
        "l'arrière à 0,8 du verre, traverse",
        "l'encoche du PCB et remonte sur",
        "son dos. Il dépasse le dos du PCB",
        f"de {f(z_back + tF/2 - Z_PCB_R)} seulement sous y = 45.",
    ], "ts", 2.6)
    legend(sh, x, 96, [("glass", "verre"), ("tape", "adhésif"), ("pcb", "PCB adaptateur"), ("ghost", "volume d'origine"),
                        ("case", "coque"), ("aa", "zone active")])
    return sh



def plate_nappe():
    sh = Sheet(250, 158, "Planche 6 — Nappe 7 contacts : carte mère → J1 (radio vue de dos, capot arrière retiré)")
    N = P["NAP_N"]

    def T(x, y, t, cls="ts", anchor="start", rot=0):
        tr = f' transform="rotate({rot} {x:.2f} {y:.2f})"' if rot else ""
        sh.add(f'<text x="{x:.2f}" y="{y:.2f}" class="{cls}" text-anchor="{anchor}"{tr}>{esc(t)}</text>')

    def R(x0, y0, x1, y1, cls):
        sh.add(f'<rect x="{x0:.2f}" y="{y0:.2f}" width="{x1-x0:.2f}" height="{y1-y0:.2f}" class="{cls}"/>')

    def Ln(x0, y0, x1, y1, cls="dl", arrow=False):
        m = ' marker-end="url(#ar)"' if arrow else ""
        sh.add(f'<line x1="{x0:.2f}" y1="{y0:.2f}" x2="{x1:.2f}" y2="{y1:.2f}" class="{cls}"{m}/>')

    # ---------------- A. vue de dos de la radio (schéma de principe)
    T(8, 14, "A. Radio vue de dos, capot retiré (schéma de principe, sans échelle)", "tv")
    sh.add('<rect x="8" y="22" width="98" height="96" rx="9" class="case"/>')
    T(57, 20.6, "HAUT de la radio", "ts", "middle")
    T(10.5, 70, "gauche", "ts", "start", -90)
    T(104.5, 70, "droite", "ts", "end", 90)
    ka = 0.62
    va = View(sh, 24.8, 28, ka, mirror_w=W0)
    va.rect(-1.2, -1.2, W0 + 1.2, H0 + 1.2, "ghost")
    va.rect(*PCB, "pcb")
    nx0, nx1 = NAP_XF - P["NAP_W"] / 2, NAP_XF + P["NAP_W"] / 2
    xa0, xa1 = va.X(nx1), va.X(nx0)                      # nappe, en x feuille (vue miroir)
    ym = 86.0                                            # haut du connecteur de la carte mère
    R(22, 76, 96, 112, "pcb")
    T(94.5, 110.5, "carte mère (au dos de la radio)", "ts", "end")
    R(60, 86, 74, 100, "mcu")
    T(67, 92.4, "MSP430", "ts wt", "middle"); T(67, 94.8, "F149", "ts wt", "middle")
    T(67, 102.6, "br. 28–31, 43", "ts", "middle")
    R(xa0, va.Y(J1_ENTRY - 2), xa1, ym + 1.2, "nap")
    va.rect(*J1, "cmp")
    va.text(NAP_XF, (J1[1] + J1[3]) / 2 + 0.8, "J1", "ts", "middle")
    va.text(W0 / 2 - 14, 8, "PCB adaptateur, vu de dos", "ts", "middle")
    va.text(W0 / 2 - 14, 12, "(écran en façade)", "ts", "middle")
    Ln(xa0 - 2, va.Y(P["NAP_Y"]), xa1 + 2, va.Y(P["NAP_Y"]), "ctr")
    T(xa1 + 3, va.Y(P["NAP_Y"]) - 0.4, "coude : la nappe part", "ts")
    T(xa1 + 3, va.Y(P["NAP_Y"]) + 1.9, "vers l'arrière", "ts")
    cx = (xa0 + xa1) / 2
    R(cx - 6.5, ym, cx + 6.5, ym + 4.2, "blk")
    for i in range(N):
        xc = cx + (i - (N - 1) / 2) * 1.55
        R(xc - 0.45, ym + 0.3, xc + 0.45, ym + 1.5, "ct")
    T(cx - 7.6, ym + 3.0, "1", "t", "end"); T(cx + 7.6, ym + 3.0, "7", "t")
    Ln(cx + 22, ym - 5, cx + 4.2, ym + 0.6, "dl", True)
    T(cx + 22.6, ym - 6.6, "connecteur LCD, partie gauche de la carte :", "ts")
    T(cx + 22.6, ym - 4.3, "vertical, nappe insérée en force,", "ts")
    T(cx + 22.6, ym - 2.0, "contacts sur la paroi côté HAUT", "ts")
    T(xa1 + 3, 68, f"nappe {N} c., pas {f(P['NAP_P'])}", "ts")
    T(xa1 + 3, 70.4, f"origine {f(P['NAP_L0'])} mm, neuve {f(P['NAP_L'])} mm", "ts")
    notes(sh, 8, 124, [
        "Contact 1 = contact de gauche du connecteur de la carte mère, radio vue de dos.",
        "Le conducteur 1 arrive à gauche sur J1 vu de dos (à droite vu de face) : pastille n de J1 = contact n.",
        "!Emplacement de l'écran et trajet de la nappe indicatifs : seuls comptent le côté des contacts",
        "!à chaque bout et le type de nappe (A : contacts du même côté).",
    ], "ts", 2.5)

    # ---------------- B. connecteur de la carte mère, détail et brochage
    T(114, 14, "B. Connecteur de la carte mère, vu de dos", "tv")
    bx, by, pas = 131.0, 27.0, 6.0
    R(bx - 7, by, bx + 6 * pas + 7, by + 11, "blk")
    R(bx - 4.5, by + 3.2, bx + 6 * pas + 4.5, by + 8.2, "hole")
    R(bx - 4, by + 5.2, bx + 6 * pas + 4, by + 6.3, "nap")
    T(bx + 6 * pas + 8.5, by + 6.5, "nappe en coupe", "ts")
    T(bx + 3 * pas, by - 4.6, "HAUT de la radio", "ts", "middle")
    Ln(bx + 3 * pas + 12, by - 3.6, bx + 3 * pas + 12, by - 6.6, "dl", True)
    for n, net, court, br, port, *_ in NAPPE:
        xc = bx + (n - 1) * pas
        R(xc - 1.5, by + 2.2, xc + 1.5, by + 5.2, "ct")
        T(xc, by - 1.2, str(n), "t", "middle")
        T(xc, by + 14.6, court, "ts", "middle")
        T(xc, by + 17.4, f"br. {br}" if br else "—", "ts", "middle")
        T(xc, by + 20.2, port.split("/")[0] if port else "—", "ts", "middle")
    for dy, lab in ((-1.2, "contact"), (14.6, "signal"), (17.4, "MSP430"), (20.2, "port")):
        T(bx - 8.5, by + dy, lab, "ts", "end")
    T(bx + 6 * pas + 8.5, by + 3.2, "contacts sur la paroi haute", "ts")
    T(114, by + 26, "Face contacts de la nappe tournée vers le haut de la radio.", "ts")
    # tableau
    tx, ty = 114, 60
    T(tx, ty, "contact", "ts"); T(tx + 11, ty, "signal", "ts"); T(tx + 24, ty, "origine (ST7565)", "ts")
    T(tx + 70, ty, "sur l'adaptateur (LS027B7DH01)", "ts")
    Ln(tx, ty + 0.9, tx + 130, ty + 0.9)
    for i, (n, net, court, br, port, orig, dev, _) in enumerate(NAPPE):
        yy = ty + 3.6 + i * 2.75
        T(tx + 3, yy, str(n), "ts", "middle"); T(tx + 11, yy, court, "ts")
        T(tx + 24, yy, orig, "ts"); T(tx + 70, yy, dev, "ts")

    # ---------------- C. coupe de principe : côté des contacts
    cy0 = 84
    T(114, cy0, "C. Coupe de principe (vue de côté) : face contacts", "tv")
    vc = View(sh, 0, 0, 1.0)
    T(117, cy0 + 5, "AVANT (utilisateur)", "ts"); T(183, cy0 + 5, "ARRIÈRE (capot)", "ts", "end")
    Ln(180, cy0 + 16, 180, cy0 + 10, "dl", True); T(181, cy0 + 12, "haut", "ts")
    gx = 122.0                                           # face avant du verre
    R(gx, cy0 + 9, gx + 2.0, cy0 + 37, "glass")
    R(gx + 2.2, cy0 + 9, gx + 3.6, cy0 + 37, "pcb")
    zp = gx + 3.6                                        # dos du PCB adaptateur
    R(zp, cy0 + 17, zp + 2.4, cy0 + 23, "cmp")
    T(zp + 3.2, cy0 + 20.6, "J1, contacts dessous", "ts")
    T(gx - 1, cy0 + 8, "verre + PCB adaptateur", "ts")
    R(152, cy0 + 40, 153.6, cy0 + 62, "pcb")
    T(151, cy0 + 60, "carte mère", "ts", "end")
    R(153.6, cy0 + 46, 159, cy0 + 52, "blk")
    T(160, cy0 + 56, "connecteur vertical", "ts")
    r, e = 2.0, 0.6
    xr, yl, yh, xv = 168.0, cy0 + 49.0, cy0 + 34.0, zp + 0.9
    vc.path([('M', 155, yl), ('L', xr - r, yl), qarc(xr - r, yl - r, r, 90, 0), ('L', xr, yh + r),
             qarc(xr - r, yh + r, r, 0, -90), ('L', xv + r, yh), qarc(xv + r, yh - r, r, 90, 180), ('L', xv, cy0 + 20)],
            "napl", False)
    vc.path([('M', 155, yl - e), ('L', xr - r, yl - e), qarc(xr - r, yl - r, r - e, 90, 0), ('L', xr - e, yh + r),
             qarc(xr - r, yh + r, r - e, 0, -90), ('L', xv + r, yh + e), qarc(xv + r, yh - r, r + e, 90, 180),
             ('L', xv - e, cy0 + 20)], "ctf", False)
    T(xr + 2, yl + 0.5, "contacts vers", "ts"); T(xr + 2, yl + 2.8, "le haut", "ts")
    T(xv + 3.4, yh - 3.2, "contacts vers le PCB", "ts")
    T(140, yh + 3.2, "nappe (trajet indicatif)", "ts", "middle")
    legend(sh, 117, cy0 + 60, [("nap", "nappe"), ])
    sh.add(f'<line x1="117" y1="{cy0 + 62.6}" x2="121" y2="{cy0 + 62.6}" class="ctf"/>'
           f'<text x="122.5" y="{cy0 + 63.4}" class="ts">face contacts</text>')

    # ---------------- D. nappe à plat
    T(190, cy0, "D. Nappe neuve à plat : type A", "tv")
    dx0, dx1, dy0, dp = 194.0, 240.0, cy0 + 9.0, 1.7
    R(dx0, dy0, dx1, dy0 + (N + 1) * dp - dp * 0.3, "nap")
    for n in range(1, N + 1):
        yy = dy0 + n * dp - dp * 0.15
        Ln(dx0 + 6, yy, dx1 - 6, yy, "napl")
        R(dx0 + 0.3, yy - 0.45, dx0 + 6, yy + 0.45, "ct"); R(dx1 - 6, yy - 0.45, dx1 - 0.3, yy + 0.45, "ct")
        if n in (1, N):
            T(dx0 - 1, yy + 0.55, str(n), "ts", "end"); T(dx1 + 1, yy + 0.55, str(n), "ts")
    R((dx0 + dx1) / 2 - 1.2, dy0 - 0.6, (dx0 + dx1) / 2 + 1.2, dy0 + (N + 1) * dp + 0.3, "hole")
    yb = dy0 + (N + 1) * dp + 2.4
    T(dx0, yb, "côté carte mère", "ts"); T(dx1, yb, "côté J1", "ts", "end")
    notes(sh, 190, yb + 3.2, [
        f"{N} conducteurs, pas {f(P['NAP_P'])}, {f(P['NAP_L'])} mm,",
        "contacts du même côté aux deux bouts",
        "(4 mm dénudés), raidisseurs au dos.",
        "GCT 10-07-A-0203-C-4-08-4-T.",
    ], "ts", 2.4)

    # ---------------- E. J1 sur le dos du PCB
    ey = cy0 + 43
    T(190, ey, "E. J1 vu de dos", "tv")
    ke = 2.4
    ve = View(sh, 166.5, ey + 4 - ke * J1[1], ke, mirror_w=W0)
    ve.rect(nx0, J1_ENTRY - P["J1_INS"], nx1, J1_ENTRY + 2.6, "nap")
    ve.rect(*J1, "cmp")
    yp = J1_ENTRY - P["J1_PAD"]
    for n, net, court, *_ in NAPPE:
        xp = j1_pad_x(n)
        ve.rect(xp - 0.2, yp - 0.5, xp + 0.2, yp + 0.5, "ct")
        ve.text(xp, yp - 0.9, str(n), "ts", "middle")
        ve.text(xp, yp + 1.0, court, "ts", "start", 90, dx=-0.55)
    ve.text(J1[0] - 0.6, J1_ENTRY - 0.3, "bouche (verrou)", "ts")
    ve.text(J1[0] - 0.6, J1_ENTRY + 1.3, "nappe, contacts", "ts")
    ve.text(J1[0] - 0.6, J1_ENTRY + 2.3, "vers le PCB", "ts")
    return sh


# ---------------------------------------------------------------- HTML
def html(plates):
    rows = "".join(f"<tr class='{s}'><td><code>{k}</code></td><td>{f(v, 3) if isinstance(v, float) else v}</td>"
                   f"<td>{ {'mes':'relevé','doc':'spec Sharp','fig':'figure 8-1 (à l’échelle)','hyp':'hypothèse / choix'}[s] }</td><td>{esc(d)}</td></tr>"
                   for k, (v, s, d) in PARAMS.items())
    ck = "".join(f"<li class='{'ok' if s=='OK' else 'warn'}'><b>{s}</b> {esc(t)}</li>" for s, t in checks())
    figs = "".join(f"<figure>{p.svg()}</figure>" for p in plates)
    nap = "".join(f"<tr><td>{n}</td><td>{esc(court)} (<code>{net}</code>)</td><td>{f'broche {br}, {port}' if br else '—'}</td>"
                  f"<td>{esc(orig)}</td><td>{esc(dev)}</td><td>{esc(rem)}</td></tr>"
                  for n, net, court, br, port, orig, dev, rem in NAPPE)
    pdir = os.path.join(HERE, "plans")
    vues = [(n, t) for n, t in (("7_pcb_route.svg", "PCB routé vu de dos : pistes, vias, repères et signaux"),
                                ("pcb_3d_dos.png", "Vue 3D KiCad, dos (côté composants) : FPC replié dans J2, nappe dans J1"),
                                ("pcb_3d_perspective.png", "Vue 3D KiCad, dos en perspective"),
                                ("pcb_3d_fpc.png", "Vue 3D KiCad : FPC Sharp plié dans l'encoche, monté dans la fente de J2"),
                                ("pcb_3d_face.png", "Vue 3D KiCad, face avant : écran LS027B7DH01 collé sur le PCB"))
            if os.path.exists(os.path.join(pdir, n))]
    schema = "" if not os.path.exists(os.path.join(pdir, "8_schema.svg")) else (
        "<h2>Schéma (projet KiCad <code>kicad/adaptateur_ls027</code>)</h2>"
        "<p>Exporté par <code>gen_kicad.py</code>. J1 : nappe 7 c. de la radio ; U1 : pompe de charge 5 V ; R2 à R5 en série sur "
        "les signaux ; J2 : FPC Sharp, borne n sur la pastille n (tableau 4-1 de la spec : 1 SCLK, 2 SI, 3 SCS, 4 EXTCOMIN, "
        "5 DISP, 6 VDDA, 7 VDD, 8 EXTMODE, 9 VSS, 10 VSSA). Composants barrés : option d'inversion COM matérielle, non posée. "
        "<a href='8_schema.svg'>Ouvrir le schéma seul</a>.</p>"
        "<figure><img src='8_schema.svg' alt='Schéma de l’adaptateur'><figcaption>Schéma de l'adaptateur v0.3</figcaption></figure>")
    controle = "" if not os.path.exists(os.path.join(pdir, "controle_1-1.pdf")) else (
        "<h2>Contrôle à l'échelle 1</h2>"
        "<p><a href='controle_1-1.pdf'>controle_1-1.pdf</a> (A4, produit par <code>gen_kicad.py</code>) : à imprimer à 100 %, "
        "sans ajustement à la page, puis vérifier les règles de 100 et 50 mm. Vue de face : l'écran posé face visible sur le "
        "contour du verre, FPC déplié, avec les plis, la bouche de J2 et le bout du FPC reportés ; le gabarit posé sur son "
        "contour. Vue de dos : le PCB nu sur son contour, le FPC replié jusqu'à J2 et la nappe jusqu'à J1.</p>"
        "<figure><img src='controle_1-1.svg' alt='Planche de contrôle 1:1'><figcaption>Planche de contrôle (aperçu, "
        "pas à l'échelle à l'écran)</figcaption></figure>")
    fpc_ctrl = (
        "<h2>Montage de l'écran : contrôle du FPC et de J2</h2><ul>"
        f"<li><b>Pliage.</b> Deux plis de 90° vers l'arrière, rayon {f(R)} sur la fibre neutre (intérieur {f(R - tF / 2)} ; spec ≥ 0,45). "
        f"Pli 1 à {f(P['FPC_BEND'])} du verre, pli 2 terminé à {f(FPC_LEN_USED_FIXED)} : tout est dans la zone autorisée 0,8–6,0. "
        f"Traversée de l'encoche à {f(y_v - tF / 2 - SLOT[1])} sous son fond, {f(P['SLOT_M'])} de jeu par côté, pli au plus bas à "
        f"y = {f(FPC_OUTER_Y)} (logement : {f(H0)}). Pas de pli vers le polariseur (remarque 8-1).</li>"
        f"<li><b>Position de J2.</b> Queue de {f(P['FPC_L'])} depuis le verre, {f(FPC_LEN_USED_FIXED)} pris par les plis : le bout arrive à "
        f"y = {f(y_tail_end)}, la bouche de J2 est à y = {f(J2_ENTRY)} pour {f(P['J2_INS'])} engagés. "
        "<span class='hypt'>La longueur du FPC n'est pas cotée par Sharp : 13,6 relevé à l'échelle sur la figure 8-1 "
        "(13,65 au second relevé). À mesurer sur l'écran avec la planche 1:1 ; si le FPC est plus court, J2 doit remonter "
        "d'autant.</span> Aucun composant sous la partie large du FPC replié.</li>"
        "<li><b>Brochage.</b> Tableau 4-1 de la spec Sharp, vérifié pastille par pastille sur le PCB : borne n du FPC sur la "
        "pastille n de J2 ; vu de face, la borne 1 (SCLK) est à droite (figure 8-1), le pli autour d'un axe horizontal garde "
        "les x, donc vue de dos elle est à gauche de J2.</li>"
        "<li><b>Connecteur.</b> Hirose FH34SRJ-10S-0.5SH(50) (LCSC C324723), double contact, 1,0 de haut : FPC 0,3 ± 0,03 et "
        "5,5 ± 0,05 (Sharp : 0,3 ± 0,03 et 5,5 ± 0,05), contact 1 à 0,5 du bord (Sharp 0,5 ± 0,1), raidisseur ≥ 2,5 (Sharp 4). "
        "Une fois replié, les contacts du FPC regardent le PCB : ce sont les contacts du dessous de J2 qui travaillent ; Sharp "
        "recommande des connecteurs contacts dessous (FPC déplié) ou dessus (CFP-4510, FPC replié) : le double contact couvre "
        "les deux cas. Les encoches R0,6 du FPC Sharp ne servent pas sur le FH34.</li></ul>")
    pcb = "" if not vues else (
        "<h2>PCB routé (projet KiCad <code>kicad/adaptateur_ls027</code>)</h2>"
        "<p>Deux couches, FR4 1,0 mm. Tous les composants, toutes les pistes et un plan de masse sont au dos ; la face avant, "
        "contre le verre, est un plan de masse plein. Chaque pastille de masse a son via vers ce plan. Images produites par "
        "<code>gen_kicad.py</code> ; relancer ensuite <code>gen_plans.py</code> pour les reprendre ici.</p>"
        + "".join(f"<figure><img src='{n}' alt='{esc(t)}'><figcaption>{esc(t)}</figcaption></figure>" for n, t in vues))
    marquage = (
        "<h2>Marquage</h2>"
        "<p>Adaptateur, au dos : logo Electro Créa (bobine et « ELECTRO CREA », 27,3 × 6 mm, entre deux rangées de vias de couture), "
        f"« LS027 adapter v0.3 » et la date <b>{MARK_DATE}</b>. Gabarit de collage, bande haute : logo et "
        f"« LS027 bonding jig - {MARK_DATE} » (sérigraphie en anglais uniquement). La date est <code>MARK_DATE</code> dans <code>gen_plans.py</code> ; "
        "le logo vient de <code>tools/logo_electrocrea.py</code> (bibliothèque <code>hardware/lib/logo_electrocrea</code>, "
        "empreintes de 4, 6 et 10 mm).</p>"
        "<p>Aucun emplacement <code>JLCJLCJLCJLC</code> : à la commande JLCPCB, laisser « Mark on PCB » sur « Remove Mark » "
        "(anciennement « Remove Order Number »), sinon le numéro de commande est imprimé à un endroit choisi par le fabricant.</p>")
    fdir = os.path.join(HERE, "freecad")
    fvues = [(n, t) for n, t in (("vue_face.png", "FreeCAD, vue de face : fenêtre de la coque (hypothèse) et zone active"),
                                 ("vue_dos.png", "FreeCAD, vue de dos : PCB, FPC plié, nappe"),
                                 ("vue_perspective_dos.png", "FreeCAD, dos en perspective"),
                                 ("coupes_3d.svg", "Coupes du modèle 3D (empilement verre, adhésif, PCB, connecteurs)"))
             if os.path.exists(os.path.join(fdir, n))]
    freecad = "" if not fvues else (
        "<h2>Modèle 3D (projet FreeCAD <code>freecad/ls027_ensemble.FCStd</code>)</h2>"
        "<p>Généré par <code>gen_freecad.py</code> à partir de la géométrie de ce script et du PCB exporté par KiCad. "
        "Repère : X = x des plans, Y = 47,3 − y, Z = −z (face avant du verre à Z = 0). La feuille <code>Parametres</code> "
        "reprend tous les paramètres ci-dessous. Coque modélisée en hypothèse : aucun modèle de la radio n'est publié.</p>"
        "<p>Empilement du verre, de l'avant vers l'arrière : polariseur 0,23 ; verre CF 0,7 (retraits 0,3 en haut, 0,45 sur "
        "les côtés, 2,0 en bas) ; verre TFT 0,6 ; film arrière 0,11. Le FPC est collé sur la face avant du verre TFT, "
        "d'où sa sortie à 0,88. Le modèle de Greg Davill (CERN-OHL-P-2.0, <code>freecad/ref</code>) sert de contrôle : "
        "écarts de 0,05 au plus.</p>"
        "<p>Contrôles : aucune interférence ; seuls les contacts de J1 et J2 sont en appui sur la nappe et le FPC, qui "
        "montent de la face du PCB jusqu'à la fente des connecteurs. PCB KiCad recalé à 0,01 près. "
        "<span class='hypt'>À voir : J1 descend à z = 4,64, 0,34 derrière le dos du PCB d'origine (4,30).</span> "
        "L'écran, le FPC plié et la nappe sont aussi exportés pour la vue 3D de KiCad (empreinte LCD1).</p>"
        + "".join(f"<figure><img src='../freecad/{n}' alt='{esc(t)}'><figcaption>{esc(t)}</figcaption></figure>"
                  for n, t in fvues))
    eclairage = (
        "<h2>Éclairage (évaluation)</h2><ul>"
        "<li><b>Rétroéclairage : non.</b> Écran réflectif, transmission 0,25 % : il faudrait environ 12 000 cd/m² derrière "
        "pour 30 cd/m² devant, et le PCB est collé au dos du verre.</li>"
        "<li><b>Éclairage frontal : possible</b> avec la version Azumo 11103 (film guide de lumière de 0,05 collé en usine, "
        "une LED, 10 mA typ.). Contraste allumé 10 à 14. Épaisseur 2,08 au lieu de 1,64 (+0,44) : PCB de 0,6 pour garder "
        "le dos à 2,70, sinon le dos recule. Longueur 64,4 au lieu de 62,8 : 0,4 de trop pour le logement de 64, à reprendre "
        "d'un côté. LED alimentée depuis le +5 V (environ 200 Ω), commutée en PWM par un MOSFET N. "
        "<span class='hypt'>Plan Azumo préliminaire : obtenir le CAD avant de commander.</span></li>"
        "<li><b>Guide de lumière artisanal : déconseillé</b> (+0,5 à 1 mm, contraste ramené vers 3, points chauds).</li></ul>")
    return f"""<!doctype html><html lang="fr"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>Implantation LS027B7DH01</title>
<style>
:root{{--bg:#eef0f2;--fg:#1d2329;--mut:#5b6670;--card:#fff;--line:#d4d9de;--hyp:#c0262d;--ok:#1b6e2a}}
@media (prefers-color-scheme:dark){{:root:not([data-theme=light]){{--bg:#16191c;--fg:#e4e7ea;--mut:#9aa4ad;--card:#21262b;--line:#353c43;--hyp:#ff7b74;--ok:#6fd38a}}}}
:root[data-theme=dark]{{--bg:#16191c;--fg:#e4e7ea;--mut:#9aa4ad;--card:#21262b;--line:#353c43;--hyp:#ff7b74;--ok:#6fd38a}}
body{{margin:0;background:var(--bg);color:var(--fg);font:15px/1.5 system-ui,-apple-system,Segoe UI,sans-serif}}
main{{max-width:1180px;margin:0 auto;padding:24px 16px 60px}}
h1{{font-size:22px;margin:0 0 4px}} h2{{font-size:17px;margin:32px 0 8px}} p{{color:var(--mut);margin:4px 0 12px}}
figure{{margin:0 0 18px;background:#fff;border:1px solid var(--line);border-radius:6px;overflow:auto}}
figure svg,figure img{{display:block;width:100%;height:auto;min-width:720px}} figcaption{{padding:6px 10px;color:#5b6670;font-size:13px;border-top:1px solid #d4d9de}}
table{{border-collapse:collapse;width:100%;background:var(--card);font-size:13px}}
td,th{{border-bottom:1px solid var(--line);padding:4px 8px;text-align:left;vertical-align:top}}
tr.hyp td:nth-child(3),tr.fig td:nth-child(3){{color:var(--hyp);font-weight:600}} tr.mes td:nth-child(3){{color:var(--ok)}}
.tw{{overflow-x:auto}} ul{{padding-left:18px}} li{{margin:0 0 6px}} .hypt{{color:var(--hyp);font-weight:600}} li.warn b{{color:var(--hyp)}} li.ok b{{color:var(--ok)}}
</style></head><body><main>
<h1>Implantation du LCD Sharp LS027B7DH01 à la place de l'écran d'origine</h1>
<p>Plans générés par <code>hardware/ecran_ls027b7dh01/gen_plans.py</code>. Cotes en mm. En rouge : hypothèses à confirmer (figure 8-1 Sharp non lue, relevés manquants).</p>
{figs}
<h2>Raccordement : brochage de la nappe 7 contacts (relevé du 01/12/2026)</h2>
<p>Contact 1 = contact de gauche du connecteur de la carte mère, radio vue de dos, capot arrière retiré. Ce connecteur est vertical,
la nappe s'y insère en force et ses contacts sont sur la paroi côté haut de la radio. Sur J1, la pastille n porte le contact n.</p>
<div class="tw"><table><tr><th>contact</th><th>signal</th><th>MSP430F149</th><th>rôle d'origine (ST7565)</th><th>sur l'adaptateur (LS027B7DH01)</th><th>remarque</th></tr>
{nap}
<tr><td>—</td><td>—</td><td>—</td><td>—</td><td>8 EXTMODE → VSS ; 4 EXTCOMIN → VSS</td><td>inversion COM par le bit M1 envoyé par le firmware ; ponts pour passer en inversion matérielle</td></tr></table></div>
<p>Nappe neuve : FFC 7 conducteurs au pas de 1,0, type A (contacts du même côté aux deux bouts), {f(P['NAP_L'])} mm, par exemple GCT 10-07-A-0203-C-4-08-4-T.
J1 : Molex 200528-0070, contacts dessous, bouche vers le bas. Avec une nappe de type D (contacts opposés), il faudrait un connecteur à contacts dessus et l'ordre des pastilles s'inverserait.</p>
<p>FPC de l'écran sur J2 : la pastille n porte la borne n du FPC Sharp. Écran vu de face, FPC en bas, la borne 1 (SCLK) est à droite
(figure 8-1 de la spec) ; le FPC replié derrière le PCB garde cet ordre. Vu de dos, la borne 1 est donc à gauche de J2.</p>
{fpc_ctrl}
{schema}
{pcb}
{controle}
{marquage}
{freecad}
{eclairage}
<p>RAM du MSP430F149 : 2 Ko, une image 400 × 240 occupe 12 000 octets. Le rendu se fait donc ligne par ligne (50 octets), comme le rendu page par page actuel.</p>
<h2>Contrôles géométriques</h2><ul>{ck}</ul>
<h2>Paramètres</h2><div class="tw"><table><tr><th>clé</th><th>valeur</th><th>source</th><th>désignation</th></tr>{rows}</table></div>
</main></body></html>"""




# ---------------------------------------------------------------- fichiers CAO
def write_cad():
    os.makedirs(os.path.join(HERE, "kicad"), exist_ok=True)
    os.makedirs(os.path.join(HERE, "dxf"), exist_ok=True)
    for old in ("c1_cadre", "c2_fond", "c1_masque", "c2_entretoise"):
        for ext, d in ((".kicad_pcb", "kicad"), (".dxf", "dxf")):
            pth = os.path.join(HERE, d, old + ext)
            if os.path.exists(pth):
                os.remove(pth)
    outline = segs_to_prims(pcb_outline())
    # PCB adaptateur
    fx0, fx1 = FPC_X - P["FPC_TW"] / 2, FPC_X + P["FPC_TW"] / 2
    nx0, nx1 = NAP_XF - P["NAP_W"] / 2, NAP_XF + P["NAP_W"] / 2
    marks = []
    L = 2.0
    for (cx, cy, sx, sy) in ((G[0], G[1], 1, 1), (G[2], G[1], -1, 1), (G[0], G[3], 1, -1), (G[2], G[3], -1, -1)):
        marks += segs_to_prims([('M', cx, cy + sy * L), ('L', cx, cy), ('L', cx + sx * L, cy)])
    body = (ki_prims(outline, "Edge.Cuts")
            + ki_prims(marks, "F.SilkS", 0.15)
            + ki_rect(COMP, "B.Fab", 0.05)
            + ki_rect(J1, "B.CrtYd", 0.05) + ki_rect(J2, "B.CrtYd", 0.05)
            + ki_rect((fx0, y_tail_end, fx1, SLOT[1]), "B.Fab") + ki_rect((nx0, J1_ENTRY, nx1, P["NAP_Y"]), "B.Fab")
            + ki_prims(segs_to_prims([('M', nx0 - 2, P["NAP_Y"]), ('L', nx1 + 2, P["NAP_Y"])]), "Dwgs.User")
            + ki_rect((0, 0, W0, H0), "Dwgs.User") + ki_rect(G, "Dwgs.User") + ki_rect(AA, "Dwgs.User")
            + ki_rect(WIN, "Dwgs.User")
            + ki_text(J1[0], J1[1] - 1, "J1 7c pas 1,0 bouche vers le bas (dos), h<=1,6", "Cmts.User", 0.8)
            + ki_text(J2[0] - 6, J2[1] - 1, "J2 10c pas 0,5 double contact (dos)", "Cmts.User", 0.8)
            + ki_text(COMP[0] + 1, COMP[1] + 1.5, "zone composants (dos) : volume du PCB d'origine, h<=1,6", "Cmts.User", 0.8)
            + ki_text(0, -2, f"PCB adaptateur LS027B7DH01 FR4 {P['PCB_T']} mm - vue de face (KiCad), composants au dos"))
    open(os.path.join(HERE, "kicad", "pcb_adaptateur.kicad_pcb"), "w").write(ki_board("pcb", P["PCB_T"], body))
    dxf_write(os.path.join(HERE, "dxf", "pcb_adaptateur.dxf"), {"EDGE": outline}, H0)
    old = os.path.join(HERE, "kicad", "pcb_adaptateur_contour.kicad_pcb")
    if os.path.exists(old):
        os.remove(old)
    old = os.path.join(HERE, "dxf", "pcb_adaptateur_contour.dxf")
    if os.path.exists(old):
        os.remove(old)
    # gabarit
    jig = segs_to_prims(jig_outline())
    yb = (JIG[1] + JIG_OPEN[1] - 0.6) / 2          # milieu de la bande haute, au-dessus des dégagements d'angle
    body = ki_prims(jig, "Edge.Cuts") + ki_rect(G, "Dwgs.User") + \
        ki_text(0, -7, f"Gabarit de collage FR4 {P['JIG_T']} mm, sans cuivre - vue de face, outillage") + \
        ki_logo(10.5, yb, 3.2, "F.SilkS") + ki_text(20.5, yb, f"LS027 bonding jig - {MARK_DATE}", "F.SilkS", 1.0)
    open(os.path.join(HERE, "kicad", "gabarit_collage.kicad_pcb"), "w").write(ki_board("jig", P["JIG_T"], body))
    dxf_write(os.path.join(HERE, "dxf", "gabarit_collage.dxf"), {"EDGE": jig}, H0)


def main():
    os.makedirs(os.path.join(HERE, "plans"), exist_ok=True)
    plates = [plate_origine(), plate_implantation(), plate_pcb(), plate_gabarit(), plate_coupes(), plate_nappe()]
    names = ["1_ecran_origine", "2_implantation_ls027", "3_pcb_adaptateur", "4_gabarit_montage", "5_coupes", "6_nappe_brochage"]
    for old in ("4_cadre_calage.svg",):
        pth = os.path.join(HERE, "plans", old)
        if os.path.exists(pth):
            os.remove(pth)
    for n, p in zip(names, plates):
        open(os.path.join(HERE, "plans", n + ".svg"), "w").write(p.svg())
    open(os.path.join(HERE, "plans", "index.html"), "w").write(html(plates))
    write_cad()
    for s, t in checks():
        print(f"[{s}] {t}")
    print(f"AA : x {f(AA[0])}–{f(AA[2])}, y {f(AA[1])}–{f(AA[3])} ; J2 bouche y {f(J2_ENTRY)} ; J1 bouche y {f(J1_ENTRY)}")


if __name__ == "__main__":
    main()
