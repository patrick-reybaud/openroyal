#!/usr/bin/env python3
"""Projet KiCad du PCB adaptateur LS027B7DH01 : schéma, symboles, empreintes, modèles 3D, PCB placé et routé.

À lancer avec le Python de KiCad (module pcbnew) :
    /Applications/KiCad/KiCad.app/Contents/Frameworks/Python.framework/Versions/Current/bin/python3 gen_kicad.py
Sortie : kicad/adaptateur_ls027/ (adaptateur_ls027.kicad_pro/.kicad_sch/.kicad_pcb, symboles, empreintes, modèles 3D).

La géométrie (contour avec encoche FPC, verre, fenêtre, positions de J1 et J2) vient de gen_plans.py.
Le routage est tracé par ce script (preroute) : tout au dos, sans via de signal. Freerouting, sans interface, ne sert
qu'à compléter les liaisons que ce tracé laisserait (aucune aujourd'hui). Les plans de masse sont ensuite posés et
remplis, puis le DRC de KiCad est lancé. --freerouting saute le tracé scripté et confie tout à Freerouting (pour comparer). Sorties annexes dans plans/ : 7_pcb_route.svg et rendus 3D (--sans-rendu
pour s'en passer). --sans-routage s'arrête au PCB placé.
Le projet n'est écrit que s'il n'existe pas : une fois le PCB retouché dans KiCad, ce script ne doit plus l'écraser.
Option --force pour régénérer quand même (les retouches seraient perdues).
"""
import os, sys, uuid, json, math, shutil, datetime, subprocess, tempfile

import gen_plans as gp

HERE = os.path.dirname(os.path.abspath(__file__))
PRJ = "adaptateur_ls027"
OUT = os.path.join(HERE, "kicad", PRJ)
LIB = "adaptateur_ls027"
NS = uuid.UUID("6f1b2c3e-0000-4000-8000-1502702701ab")


def uid(*k):
    return str(uuid.uuid5(NS, "/".join(map(str, k))))


ROOT = uid("root")

# ---------------------------------------------------------------- nappe 7 c. (côté radio)
# Brochage relevé le 01/12/2026 sur le connecteur de la carte mère : table NAPPE de gen_plans.py.
# Pastille n de J1 = contact n de la carte mère (nappe type A, J1 à contacts dessous, bouche vers le bas) ;
# write_pcb() vérifie que la pastille 1 est bien à droite vue de face.
NAPPE = {n: net for n, net, *_ in gp.NAPPE}
NAPPE_NOM = {n: (f"{court}_{port.split('/')[0]}_br{br}" if br else net) for n, net, court, br, port, *_ in gp.NAPPE}

# ---------------------------------------------------------------- symboles
# pins : (numéro, nom, type électrique, côté 'L'/'R', rang). Le rang fixe la position verticale.


def sym_def(name, ref, pins, w=10.16, kind="box", power=False, desc=""):
    return dict(name=name, ref=ref, pins=pins, w=w, kind=kind, power=power, desc=desc)


def two_pin(name, ref, kind, desc):
    return sym_def(name, ref, [("1", "~", "passive", "L", 0), ("2", "~", "passive", "R", 0)], 5.08, kind, desc=desc)


SYMS = {
    "R": two_pin("R", "R", "R", "Résistance"),
    "C": two_pin("C", "C", "C", "Condensateur"),
    "TP": sym_def("TP", "TP", [("1", "~", "passive", "L", 0)], 2.54, "TP", desc="Point de test"),
    "PWR_FLAG": sym_def("PWR_FLAG", "#FLG", [("1", "~", "power_out", "L", 0)], 2.54, "FLAG", True, "Drapeau d'alimentation (ERC)"),
    "NAPPE7": sym_def("NAPPE7", "J", [(str(i), NAPPE_NOM[i], "passive", "R", i - 1) for i in range(1, 8)]
                      + [("MP", "MP", "passive", "R", 8)], 27.94,
                      desc="Nappe 7 c. pas 1,0 vers la carte mère (contact n = contact n du connecteur LCD, compté de la gauche, radio vue de dos)"),
    "LS027_FPC": sym_def("LS027_FPC", "J", [
        ("1", "SCLK", "passive", "L", 0), ("2", "SI", "passive", "L", 1), ("3", "SCS", "passive", "L", 2),
        ("4", "EXTCOMIN", "passive", "L", 3), ("5", "DISP", "passive", "L", 4), ("6", "VDDA", "passive", "L", 5),
        ("7", "VDD", "passive", "L", 6), ("8", "EXTMODE", "passive", "L", 7), ("9", "VSS", "passive", "L", 8),
        ("10", "VSSA", "passive", "L", 9), ("MP", "MP", "passive", "L", 10)], 15.24,
        desc="FPC 10 c. pas 0,5 du Sharp LS027B7DH01 (brochage spec LCP-2110015A, tableau 4-1)"),
    "TPS60150": sym_def("TPS60150", "U", [
        ("2", "VIN", "power_in", "L", 0), ("6", "ENA", "input", "L", 2), ("1", "GND", "power_in", "L", 4),
        ("7", "EP", "passive", "L", 5),
        ("3", "VOUT", "power_out", "R", 0), ("4", "CP+", "passive", "R", 2), ("5", "CP-", "passive", "R", 3)], 12.7,
        desc="Pompe de charge 5 V régulée 140 mA, WSON-6 2x2 (TI TPS60150), ENA actif haut sans rappel interne"),
    "74LVC1G14": sym_def("74LVC1G14", "U", [
        ("2", "A", "input", "L", 0), ("1", "NC", "no_connect", "L", 2), ("3", "GND", "power_in", "L", 3),
        ("4", "Y", "output", "R", 0), ("5", "VCC", "power_in", "R", 3)], 10.16,
        desc="Inverseur à trigger de Schmitt, SC-70-5"),
}

P = 2.54


def pin_geom(s, p):
    """Position de l'extrémité de la broche (repère symbole, y vers le haut) et angle KiCad."""
    num, name, et, side, rank = p
    if s["kind"] in ("R", "C"):
        return (-5.08, 0, 0) if side == "L" else (5.08, 0, 180)
    if s["kind"] in ("TP", "FLAG"):
        return (0, -2.54, 90)
    y = -rank * P
    x = -s["w"] / 2 - P if side == "L" else s["w"] / 2 + P
    return (x, y, 0 if side == "L" else 180)


def body_h(s):
    ranks = [p[4] for p in s["pins"]] or [0]
    return max(ranks) * P


def fnt(hide=False, just=None):
    j = f" (justify {just})" if just else ""
    return f'(effects (font (size 1.27 1.27)){j}{" hide" if hide else ""})'


def sym_lib_body(s, full_name):
    n = s["name"]
    L = []
    flags = " (power)" if s["power"] else ""
    pn = " (pin_numbers hide)" if s["kind"] in ("R", "C", "TP", "FLAG") else ""
    pnames = " (pin_names (offset 0) hide)" if s["kind"] in ("R", "C", "TP", "FLAG") else " (pin_names (offset 1.016))"
    bom = "no" if s["power"] else "yes"
    L.append(f'(symbol "{full_name}"{flags}{pn}{pnames} (exclude_from_sim no) (in_bom {bom}) (on_board {bom})')
    hb = body_h(s)
    L.append(f'  (property "Reference" "{s["ref"]}" (at 0 {3.81 if s["kind"] not in ("R","C") else 2.54} 0) {fnt(s["power"])})')
    L.append(f'  (property "Value" "{n}" (at 0 {-hb - 3.81 if s["kind"] not in ("R","C") else -2.54} 0) {fnt()})')
    L.append(f'  (property "Footprint" "" (at 0 0 0) {fnt(True)})')
    L.append(f'  (property "Datasheet" "" (at 0 0 0) {fnt(True)})')
    L.append(f'  (property "Description" "{s["desc"]}" (at 0 0 0) {fnt(True)})')
    g = []
    k = s["kind"]
    if k == "R":
        g.append('(rectangle (start -2.54 -0.889) (end 2.54 0.889) (stroke (width 0.254) (type default)) (fill (type none)))')
    elif k == "C":
        g += ['(polyline (pts (xy -0.508 -1.524) (xy -0.508 1.524)) (stroke (width 0.3) (type default)) (fill (type none)))',
              '(polyline (pts (xy 0.508 -1.524) (xy 0.508 1.524)) (stroke (width 0.3) (type default)) (fill (type none)))',
              '(polyline (pts (xy -2.54 0) (xy -0.508 0)) (stroke (width 0) (type default)) (fill (type none)))',
              '(polyline (pts (xy 0.508 0) (xy 2.54 0)) (stroke (width 0) (type default)) (fill (type none)))']
    elif k == "TP":
        g.append('(circle (center 0 0.762) (radius 0.762) (stroke (width 0) (type default)) (fill (type none)))')
    elif k == "FLAG":
        g.append('(polyline (pts (xy 0 0) (xy 0 1.27) (xy -1.016 1.905) (xy 0 2.54) (xy 1.016 1.905) (xy 0 1.27)) '
                 '(stroke (width 0) (type default)) (fill (type none)))')
    else:
        w = s["w"]
        g.append(f'(rectangle (start {-w/2} {P}) (end {w/2} {-hb - P}) (stroke (width 0.254) (type default)) (fill (type background)))')
    L.append(f'  (symbol "{n}_0_1" ' + " ".join(g) + ')')
    pins = []
    for p in s["pins"]:
        x, y, a = pin_geom(s, p)
        ln = 2.54 if k not in ("TP", "FLAG") else 0
        hide = ""
        pins.append(f'(pin {p[2]} line (at {x} {y} {a}) (length {ln}){hide} (name "{p[1]}" {fnt()}) (number "{p[0]}" {fnt()}))')
    L.append(f'  (symbol "{n}_1_1" ' + " ".join(pins) + ')')
    L.append(')')
    return "\n".join(L)


# ---------------------------------------------------------------- nomenclature
FP_R = "Resistor_SMD:R_0402_1005Metric"
FP_C = "Capacitor_SMD:C_0402_1005Metric"
FP_C6 = "Capacitor_SMD:C_0603_1608Metric"
FP_R6 = "Resistor_SMD:R_0603_1608Metric"
FP = {
    "J1": "Connector_FFC-FPC:Molex_200528-0070_1x07-1MP_P1.00mm_Horizontal",
    "J2": f"{LIB}:Hirose_FH34SRJ-10S-0.5SH_1x10-1MP_P0.50mm_Horizontal",
    "U1": "Package_SON:WSON-6-1EP_2x2mm_P0.65mm_EP1x1.6mm",
    "U2": "Package_TO_SOT_SMD:SOT-353_SC-70-5",
    "TP": "TestPoint:TestPoint_Pad_D1.0mm",
}
MPN = {"J1": "Molex 200528-0070 (contacts dessous, verrou avant, 1,9 mm de haut : 0,3 de plus que le volume de l'ancien PCB, à confirmer)", "J2": "Hirose FH34SRJ-10S-0.5SH(50) (double contact, 1,0 mm, FPC 0,3)",
       "U1": "TPS60150DRVR", "U2": "SN74LVC1G14DCKR"}
# Références du catalogue d'assemblage JLCPCB (code LCSC) des composants montés, contrôlées le 06/12/2026 (type, stock).
# « basic » : sans frais de mise en place ; « extended » : frais par référence. Les composants non posés (DNP) n'en ont pas.
LCSC = {
    "J1": "C6369987",                                   # Molex 2005280070, contacts dessous, 1,9 mm, extended
    "J2": "C324723",                                    # Hirose FH34SRJ-10S-0.5SH(50), double contact, extended
    "U1": "C182429",                                    # TPS60150DRVR, WSON-6 2 x 2, extended
    "C1": "C19666", "C3": "C19666",                     # 4,7 µF 16 V X5R 0603 (CL10A475KO8NNNC), basic
    "C2": "C52923", "C6": "C52923",                     # 1 µF 25 V X5R 0402 (CL05A105KA5NQNC), basic
    "C4": "C1525", "C5": "C1525",                       # 100 nF 16 V X7R 0402, basic
    "R1": "C25741", "R6": "C25741", "R7": "C25741",     # 100 k 1 % 0402, basic
    "R2": "C11702", "R4": "C11702", "R5": "C11702",     # 1 k 1 % 0402, basic
    "R3": "C21190",                                     # 1 k 1 % 0603, basic
    "R8": "C17168", "R10": "C17168",                    # 0 ohm 0402, basic
}

# (ref, symbole, valeur, empreinte, {broche: net}, (x, y) schéma, dnp, (x, y, rot) PCB en vue de face)
PARTS = []


def part(ref, sym, val, fp, nets, sch, pcb, dnp=False, mpn=""):
    PARTS.append(dict(ref=ref, sym=sym, val=val, fp=fp, nets=nets, sch=sch, pcb=pcb, dnp=dnp, mpn=mpn))


# Placement en vue de face (x vers la droite, y vers le bas), tous les composants au dos. Principe :
#  - les quatre signaux quittent J1 par le haut, passent leur résistance série (R2 à R5, au-dessus des pastilles),
#    contournent J1 par la gauche et redescendent sur J2. De l'extérieur vers l'intérieur : DISP, SCS, SI, SCLK ;
#  - l'ordre des contacts de la nappe (CS avant SI) est l'inverse de celui du FPC (SI avant SCS) : SCS passe donc
#    entre les pastilles de R3 (boîtier 0603), qui sert de pont. Aucun via sur ces signaux ;
#  - +3,3 V et RES (pastilles de gauche de J1) sont à l'intérieur de ce faisceau : la pompe U1 est placée là, entre J2
#    et la nappe. Son 5 V rejoint les bornes 6-7 de J2 en passant sous la queue du FPC, au sud de J2 ;
#  - EXTCOMIN (borne 4) est pris entre DISP et SCS : R10 est dans ce couloir, R11 (0603) enjambe DISP vers l'oscillateur ;
#  - le 5 V, EXTMODE et l'oscillateur en option sont à gauche de J2, du côté de ses bornes 6 à 10.
# connecteurs
part("J1", "NAPPE7", "Nappe 7c P1.0", FP["J1"], {**{str(k): v for k, v in NAPPE.items()}, "MP": "GND"}, (55.88, 63.5), None, mpn=MPN["J1"])
part("J2", "LS027_FPC", "LS027B7DH01", FP["J2"],
     {"1": "SCLK", "2": "SI", "3": "SCS", "4": "EXTCOMIN", "5": "DISP", "6": "+5V", "7": "+5V", "8": "EXTMODE",
      "9": "GND", "10": "GND", "MP": "GND"}, (332.74, 63.5), None, mpn=MPN["J2"])
# 5 V : pompe de charge, validée par LCD_RES_PWR (haut avant l'init de l'écran, bas à l'arrêt)
part("U1", "TPS60150", "TPS60150DRV", FP["U1"], {"2": "+3V3", "6": "LCD_RES_PWR", "1": "GND", "7": "GND",
     "3": "+5V", "4": "CP_P", "5": "CP_N"}, (125.73, 63.5), (38.7, 32.3, 180), mpn=MPN["U1"])
part("C1", "C", "4.7u 10V X5R", FP_C6, {"1": "+3V3", "2": "GND"}, (165.1, 55.88), (40.9, 31.05, 90))
part("C2", "C", "1u 10V", FP_C, {"1": "CP_P", "2": "CP_N"}, (165.1, 66.04), (36.6, 32.6, 90))
part("C3", "C", "4.7u 10V X5R", FP_C6, {"1": "+5V", "2": "GND"}, (165.1, 76.2), (40.9, 34.2, 270))
part("R1", "R", "100k", FP_R, {"1": "LCD_RES_PWR", "2": "GND"}, (165.1, 86.36), (37.3, 29.9, 180))
# liaison série : 1 k en série (limite le courant si l'écran est hors tension), rappels au repos
part("R2", "R", "1k", FP_R, {"1": "LCD_SCL", "2": "SCLK"}, (226.06, 50.8), (44.9, 14.05, 90))
part("R3", "R", "1k", FP_R6, {"1": "LCD_SI", "2": "SI"}, (226.06, 60.96), (46.5, 12.2, 180))       # 0603 : SCS passe dessous
part("R4", "R", "1k", FP_R, {"1": "LCD_CS", "2": "SCS"}, (226.06, 71.12), (46.0, 14.05, 90))
part("R5", "R", "1k", FP_R, {"1": "LCD_A0", "2": "DISP"}, (226.06, 81.28), (48.1, 14.05, 90))
part("R6", "R", "100k", FP_R, {"1": "SCS", "2": "GND"}, (226.06, 96.52), (34.49, 29.4, 180))
part("R7", "R", "100k", FP_R, {"1": "DISP", "2": "GND"}, (226.06, 106.68), (49.7, 12.4, 0))
# découplage recommandé par Sharp (figure 9-1) : DISP 0,1 µF, VDDA 0,1 µF, VDD 1 µF
part("C4", "C", "100n", FP_C, {"1": "DISP", "2": "GND"}, (226.06, 116.84), (49.7, 11.2, 0))
part("C5", "C", "100n", FP_C, {"1": "+5V", "2": "GND"}, (279.4, 106.68), (30.72, 30.55, 180))
part("C6", "C", "1u 10V", FP_C, {"1": "+5V", "2": "GND"}, (279.4, 116.84), (30.72, 31.65, 180))
# inversion COM : par défaut logicielle (EXTMODE = L, bit M1) ; option matérielle (EXTMODE = H + oscillateur)
part("R8", "R", "0", FP_R, {"1": "EXTMODE", "2": "GND"}, (68.58, 172.72), (28.1, 31.6, 0))
part("R9", "R", "0", FP_R, {"1": "EXTMODE", "2": "+5V"}, (68.58, 182.88), (27.59, 30.0, 90), dnp=True)
part("R10", "R", "0", FP_R, {"1": "EXTCOMIN", "2": "GND"}, (68.58, 193.04), (33.35, 30.95, 90))
part("R11", "R", "0", FP_R6, {"1": "OSC", "2": "EXTCOMIN"}, (68.58, 203.2), (32.25, 27.95, 0), dnp=True)   # 0603 : DISP passe dessous
part("U2", "74LVC1G14", "74LVC1G14", FP["U2"], {"2": "OSC_RC", "1": None, "3": "GND", "4": "OSC", "5": "+5V"},
     (139.7, 180.34), (26.0, 26.8, 0), dnp=True, mpn=MPN["U2"])
part("R12", "R", "1M", FP_R, {"1": "OSC", "2": "OSC_RC"}, (190.5, 172.72), (26.0, 24.5, 180), dnp=True)
part("C7", "C", "1u 10V", FP_C, {"1": "OSC_RC", "2": "GND"}, (190.5, 182.88), (23.4, 26.3, 270), dnp=True)
part("C8", "C", "100n", FP_C, {"1": "+5V", "2": "GND"}, (190.5, 193.04), (28.0, 28.5, 0), dnp=True)
# points de test, drapeaux ERC
part("TP1", "TP", "+5V", FP["TP"], {"1": "+5V"}, (279.4, 180.34), (26.7, 33.6, 0))
part("TP2", "TP", "GND", FP["TP"], {"1": "GND"}, (292.1, 180.34), (23.5, 33.6, 0))
part("#FLG1", "PWR_FLAG", "PWR_FLAG", "", {"1": "GND"}, (304.8, 180.34), None)
part("#FLG2", "PWR_FLAG", "PWR_FLAG", "", {"1": "+3V3"}, (317.5, 180.34), None)

NOTES = [
    "Adaptateur Sharp LS027B7DH01 (400 x 240, mémoire) à la place de l'écran ST7565 132 x 64 — v0.3, PCB routé",
    "",
    "FPC de l'écran (J2) : pastille n = borne n du FPC Sharp. Écran vu de face, FPC en bas, la borne 1 est à droite",
    "(spec Sharp, figure 8-1) ; le FPC replié au dos garde cet ordre. J2 est à double contact : le côté des contacts est indifférent.",
    "Nappe 7 c. (J1) : brochage relevé le 01/12/2026. Contact 1 = contact de gauche du connecteur LCD de la carte mère,",
    "radio vue de dos ; ses contacts sont côté haut de la radio. 1 GND, 2 A0 (br. 28), 3 SI (29), 4 CS (30), 5 SCL (31),",
    "6 RES (43), 7 +3,3 V. Nappe neuve : FFC 7 c. pas 1,0 type A (contacts du même côté), 203 mm, GCT 10-07-A-0203-C-4-08-4-T.",
    "J1 : contacts dessous, bouche vers le bas -> pastille n = contact n. Avec une nappe type D, l'ordre s'inverserait.",
    "Logique 3,3 V du MSP430 : VIH mini du Sharp = 2,7 V, VIL maxi = 0,15 V -> liaison directe (pas de translateur).",
    "R2-R5 (1 k) limitent le courant injecté si l'écran est hors tension pendant que le MSP430 pilote ses lignes.",
    "",
    "Alimentation : U1 (TPS60150, 80 µA à vide) fait le 5 V (VDD = VDDA, montent ensemble) à partir du 3,3 V de la nappe.",
    "LCD_RES_PWR (P4.7) valide U1 : haut avant l'init de l'écran, bas à l'arrêt (R1 le tient bas au repos).",
    "Séquence Sharp (6-2) : 5 V -> effacement mémoire (M2) -> DISP haut ; à l'arrêt : DISP bas -> effacement -> 5 V coupé,",
    "puis toutes les entrées à 0 V (une entrée ne doit pas dépasser VDD).",
    "",
    "Inversion COM, montage par défaut : R8 et R10 posés, EXTMODE = EXTCOMIN = 0 V ; le firmware inverse le bit M1",
    "(VCOM) à chaque envoi, au moins 1 fois par seconde (fCOM 0,5 à 10 Hz).",
    "Option matérielle : retirer R8 et R10, poser R9, R11, U2, R12, C7, C8 -> EXTMODE = 5 V, EXTCOMIN = oscillateur",
    "environ 1,4 Hz (T = 0,71 RC, de 1,1 à 1,8 Hz avec les seuils du LVC1G14 à 5 V), alimenté par le 5 V : à 0 V quand",
    "l'écran est éteint, comme l'exige la séquence. Consommation de U2 à mesurer (entrée en permanence entre ses seuils).",
    "",
    "Hauteur maxi des composants : 1,6 (volume de l'ancien PCB). Face avant (côté verre) : plan de masse, aucun composant.",
    "PCB : 2 couches, FR4 1,0 mm. Dos : composants, pistes et plan de masse. Chaque pastille de masse a son via vers le plan avant.",
]


def sym_instance(p):
    s = SYMS[p["sym"]]
    X, Y = p["sch"]
    u = uid("sym", p["ref"])
    hb = body_h(s)
    is_flag = p["sym"] == "PWR_FLAG"
    in_bom = not is_flag and p["sym"] != "TP"
    if s["kind"] in ("R", "C"):
        rpos, vpos = (X, Y - 2.54), (X, Y + 2.54)
    elif s["kind"] in ("TP", "FLAG"):
        rpos, vpos = (X, Y - 3.81), (X, Y - 5.08)
    else:
        rpos, vpos = (X, Y - 3.81 - 1.27), (X, Y + hb + 3.81 + 1.27)
    fpv = p["fp"]
    L = [f'(symbol (lib_id "{LIB}:{s["name"]}") (at {X} {Y} 0) (unit 1) (exclude_from_sim no) '
         f'(in_bom {"yes" if in_bom else "no"}) (on_board {"no" if is_flag else "yes"}) (dnp {"yes" if p["dnp"] else "no"}) (uuid "{u}")',
         f'  (property "Reference" "{p["ref"]}" (at {rpos[0]} {rpos[1]} 0) {fnt(is_flag)})',
         f'  (property "Value" "{p["val"]}" (at {vpos[0]} {vpos[1]} 0) {fnt(is_flag)})',
         f'  (property "Footprint" "{fpv}" (at {X} {Y} 0) {fnt(True)})',
         f'  (property "Datasheet" "" (at {X} {Y} 0) {fnt(True)})',
         f'  (property "Description" "{s["desc"]}" (at {X} {Y} 0) {fnt(True)})']
    if p["mpn"]:
        L.append(f'  (property "MPN" "{p["mpn"]}" (at {X} {Y} 0) {fnt(True)})')
    if p["ref"] in LCSC:
        L.append(f'  (property "LCSC" "{LCSC[p["ref"]]}" (at {X} {Y} 0) {fnt(True)})')
    for pin in s["pins"]:
        L.append(f'  (pin "{pin[0]}" (uuid "{uid("pin", p["ref"], pin[0])}"))')
    L.append(f'  (instances (project "{PRJ}" (path "/{ROOT}" (reference "{p["ref"]}") (unit 1))))')
    L.append(')')
    return "\n".join(L)


def wiring(p):
    """Fil court + étiquette de net au bout de chaque broche (ou croix de non-connexion)."""
    s = SYMS[p["sym"]]
    X, Y = p["sch"]
    out = []
    for pin in s["pins"]:
        net = p["nets"].get(pin[0])
        x, y, a = pin_geom(s, pin)
        ex, ey = X + x, Y - y                      # extrémité de broche, repère schéma (y vers le bas)
        if net is None:
            out.append(f'(no_connect (at {ex:.2f} {ey:.2f}) (uuid "{uid("nc", p["ref"], pin[0])}"))')
            continue
        d = {0: (-1, 0), 180: (1, 0), 90: (0, 1), 270: (0, -1)}[a]
        lx, ly = ex + d[0] * P, ey + d[1] * P
        out.append(f'(wire (pts (xy {ex:.2f} {ey:.2f}) (xy {lx:.2f} {ly:.2f})) (stroke (width 0) (type default)) '
                   f'(uuid "{uid("w", p["ref"], pin[0])}"))')
        ang, just = {(-1, 0): (180, "right bottom"), (1, 0): (0, "left bottom"),
                     (0, 1): (270, "right bottom"), (0, -1): (90, "left bottom")}[d]
        out.append(f'(global_label "{net}" (shape passive) (at {lx:.2f} {ly:.2f} {ang}) (fields_autoplaced yes) '
                   f'{fnt(False, just.split()[0])} (uuid "{uid("l", p["ref"], pin[0])}") '
                   f'(property "Intersheetrefs" "${{INTERSHEET_REFS}}" (at {lx:.2f} {ly:.2f} 0) {fnt(True)}))')
    return out


def write_sch():
    today = datetime.date.today().isoformat()
    L = ['(kicad_sch (version 20231120) (generator "gen_kicad") (generator_version "8.0")',
         f'  (uuid "{ROOT}")', '  (paper "A3")',
         f'  (title_block (title "Adaptateur LCD Sharp LS027B7DH01") (date "{today}") (rev "{REV}") '
         f'(comment 1 "Généré par gen_kicad.py — nappe 7 c. : brochage relevé le 01/12/2026"))',
         '  (lib_symbols']
    for s in SYMS.values():
        L.append(sym_lib_body(s, f"{LIB}:{s['name']}"))
    L.append('  )')
    blocks = [("NAPPE RADIO (J1)", 30.48, 45.72), ("ALIMENTATION 5 V (U1)", 110.49, 45.72),
              ("LIAISON SÉRIE, RAPPELS, DÉCOUPLAGE", 210.82, 38.1), ("ÉCRAN LS027B7DH01 (J2)", 314.96, 45.72),
              ("INVERSION COM (options)", 50.8, 160.02), ("TESTS", 274.32, 165.1)]
    for t, x, y in blocks:
        L.append(f'(text "{t}" (exclude_from_sim no) (at {x} {y} 0) (effects (font (size 2 2) (thickness 0.4) bold) (justify left bottom)) '
                 f'(uuid "{uid("t", t)}"))')
    note = "\\n".join(n.replace('"', "'") for n in NOTES)
    L.append(f'(text "{note}" (exclude_from_sim no) (at 30.48 228.6 0) (effects (font (size 1.4 1.4)) (justify left top)) '
             f'(uuid "{uid("notes")}"))')
    for p in PARTS:
        L.append(sym_instance(p))
        L += wiring(p)
    L.append('  (sheet_instances (path "/" (page "1")))')
    L.append(')')
    open(os.path.join(OUT, PRJ + ".kicad_sch"), "w").write("\n".join(L) + "\n")


# ---------------------------------------------------------------- empreinte du projet : Hirose FH34SRJ-10S-0.5SH(50)
# Plan Hirose FH34 (01/03/2023), p. 5 et 8. Repère : x = 0 au milieu des signaux, y = 0 sur le bord extérieur
# des pastilles de signal (côté actionneur), y croissant vers la bouche du FPC.
# Numérotation des pastilles = bornes du FPC Sharp, PCB monté : J2 est au dos, bouche vers le bas, et la borne 1 du FPC
# arrive à droite vue de face (figure 8-1 de la spec Sharp). La pastille 1 est donc à x = -2,25 dans ce repère ;
# write_pcb() vérifie la position obtenue sur la carte.
FH34 = "Hirose_FH34SRJ-10S-0.5SH_1x10-1MP_P0.50mm_Horizontal"
SHAPES = LIB + ".3dshapes"
J2_MOUTH = 3.75          # y de la bouche du FPC dans le repère de l'empreinte


def write_fp_lib():
    d = os.path.join(OUT, LIB + ".pretty")
    os.makedirs(d, exist_ok=True)
    ln = lambda a, b, lay, w: (f'  (fp_line (start {a[0]} {a[1]}) (end {b[0]} {b[1]}) '
                               f'(stroke (width {w}) (type solid)) (layer "{lay}"))')
    L = [f'(footprint "{FH34}" (version 20240108) (generator "gen_kicad") (layer "F.Cu")',
         '  (descr "Hirose FH34SRJ 0,5 mm, 10 c., double contact, verrou arrière rotatif, hauteur 1,0, FPC 0,3 x 5,5 '
         '(plan FH34 2023-03-01, p.5). Pastilles numérotées comme les bornes du FPC Sharp LS027B7DH01 replié au dos. '
         'Contour du boîtier déduit des cotes de référence : à vérifier")',
         '  (tags "FPC FH34SRJ 0.5mm 10P dual contact")',
         '  (property "Reference" "REF**" (at 0 -1.4 0) (layer "F.SilkS") (effects (font (size 0.8 0.8) (thickness 0.12))))',
         '  (property "Value" "FH34SRJ-10S-0.5SH(50)" (at 0 5.0 0) (layer "F.Fab") (effects (font (size 0.6 0.6) (thickness 0.09))))',
         '  (attr smd)']
    # boîtier (F.Fab) : 7,0 de large, de y -0,05 à 3,75 ; bouche du FPC en y = 3,75
    L += [ln(a, b, "F.Fab", 0.1) for a, b in (((-3.5, -0.05), (3.5, -0.05)), ((3.5, -0.05), (3.5, J2_MOUTH)),
                                                 ((3.5, J2_MOUTH), (-3.5, J2_MOUTH)), ((-3.5, J2_MOUTH), (-3.5, -0.05)))]
    L.append('  (fp_text user "${REFERENCE}" (at 0 2.2 0) (layer "F.Fab") (effects (font (size 0.6 0.6) (thickness 0.09))))')
    L.append('  (fp_text user "bouche FPC" (at 0 4.4 0) (layer "F.Fab") (effects (font (size 0.4 0.4) (thickness 0.06))))')
    # sérigraphie : côtés (hors pastilles) et repère de la borne 1
    L += [ln((sx * 3.75, 0.0), (sx * 3.75, 2.25), "F.SilkS", 0.12) for sx in (-1, 1)]
    L += [ln(a, b, "F.SilkS", 0.12) for a, b in (((-2.25, -0.35), (-1.95, -0.75)), ((-1.95, -0.75), (-2.55, -0.75)),
                                                    ((-2.55, -0.75), (-2.25, -0.35)))]
    L.append('  (fp_rect (start -4.0 -1.0) (end 4.0 4.3) (stroke (width 0.05) (type solid)) (fill none) (layer "F.CrtYd"))')
    for n in range(1, 11):
        x = -2.25 + (n - 1) * 0.5
        L.append(f'  (pad "{n}" smd rect (at {x:.2f} 0.4) (size 0.3 0.8) (layers "F.Cu" "F.Paste" "F.Mask"))')
    for x in (-3.25, 3.25):
        L.append(f'  (pad "MP" smd rect (at {x} 2.9) (size 0.4 0.8) (layers "F.Cu" "F.Paste" "F.Mask"))')
    L.append(f'  (model "${{KIPRJMOD}}/{SHAPES}/{MODELS["J2"]}" (offset (xyz 0 0 0)) (scale (xyz 1 1 1)) (rotate (xyz 0 0 0)))')
    L.append(')')
    open(os.path.join(d, FH34 + ".kicad_mod"), "w").write("\n".join(L) + "\n")
    # LCD1 : écran, FPC plié et nappe en 3D seulement. Origine au coin bas-gauche du logement (x, y - H0 des plans).
    G = gp.G
    L = [f'(footprint "{LCD_FP}" (version 20240108) (generator "gen_kicad") (layer "F.Cu")',
         '  (descr "Sharp LS027B7DH01 collé sur la face avant, FPC replié vers J2 et nappe 7 c. neuve : modèles 3D de '
         'gen_freecad.py, sans pastille. Origine au coin bas-gauche du logement de l\'écran d\'origine")',
         '  (tags "LCD Sharp memory 3D")',
         f'  (property "Reference" "LCD**" (at {G[0] + 2:.2f} {G[1] - gp.H0 + 3:.2f} 0) (layer "F.Fab") hide '
         '(effects (font (size 1 1) (thickness 0.15))))',
         f'  (property "Value" "LS027B7DH01" (at {gp.W0 / 2:.2f} {G[1] - gp.H0 + 3:.2f} 0) (layer "F.Fab") hide '
         '(effects (font (size 1 1) (thickness 0.15))))',
         '  (attr board_only exclude_from_pos_files exclude_from_bom)']
    L += [ln((a[0], a[1] - gp.H0), (c[0], c[1] - gp.H0), "F.Fab", 0.1) for a, c in
          (((G[0], G[1]), (G[2], G[1])), ((G[2], G[1]), (G[2], G[3])), ((G[2], G[3]), (G[0], G[3])), ((G[0], G[3]), (G[0], G[1])))]
    L.append(f'  (fp_text user "verre LS027B7DH01" (at {G[0] + 6:.2f} {G[3] - gp.H0 - 1.2:.2f} 0) (layer "F.Fab") '
             '(effects (font (size 0.8 0.8) (thickness 0.1))))')
    for m in LCD_MODELS:
        L.append(f'  (model "{m}" (offset (xyz 0 0 {gp.Z_PCB_F:.4f})) (scale (xyz 1 1 1)) (rotate (xyz 0 0 0)))')
    L.append(')')
    open(os.path.join(d, LCD_FP + ".kicad_mod"), "w").write("\n".join(L) + "\n")
    open(os.path.join(OUT, "fp-lib-table"), "w").write(
        '(fp_lib_table\n  (version 7)\n'
        f'  (lib (name "{LIB}") (type "KiCad") (uri "${{KIPRJMOD}}/{LIB}.pretty") (options "") (descr "Empreintes du projet"))\n)\n')


# ---------------------------------------------------------------- modèles 3D des connecteurs
# Volumes simplifiés (VRML, 1 unité = 2,54 mm, convention KiCad), dans le repère de l'empreinte : x, y (vers le bas), z.
# La bibliothèque KiCad installée n'a pas de modèle pour le Molex 200528-0070 ; le FH34SRJ est une empreinte du projet.
MODELS = {"J1": "Molex_200528-0070.wrl", "J2": "Hirose_FH34SRJ-10S-0.5SH.wrl"}
# écran Sharp (couches du verre, FPC plié, raidisseur) et nappe neuve, exportés par gen_freecad.py ; absents tant que
# gen_freecad.py n'a pas tourné (KiCad les ignore alors).
LCD_FP = "LS027B7DH01_assemblage_3D"
LCD_MODELS = ["${KIPRJMOD}/../../freecad/ls027b7dh01.step", "${KIPRJMOD}/../../freecad/nappe_neuve.step"]
IVOIRE, NOIR, METAL = (0.86, 0.84, 0.76), (0.09, 0.09, 0.10), (0.78, 0.76, 0.70)


def wrl_write(path, boxes):
    L = ["#VRML V2.0 utf8", "# généré par gen_kicad.py"]
    for (x0, y0, z0, x1, y1, z1), (r, g, bl) in boxes:
        X0, X1 = sorted((x0, x1)); Y0, Y1 = sorted((-y0, -y1)); Z0, Z1 = sorted((z0, z1))
        pts = [(X0, Y0, Z0), (X1, Y0, Z0), (X1, Y1, Z0), (X0, Y1, Z0), (X0, Y0, Z1), (X1, Y0, Z1), (X1, Y1, Z1), (X0, Y1, Z1)]
        L.append("Shape { appearance Appearance { material Material { diffuseColor %.2f %.2f %.2f specularColor 0.25 0.25 0.25 "
                 "ambientIntensity 0.3 shininess 0.3 } }" % (r, g, bl))
        L.append("  geometry IndexedFaceSet { solid TRUE coord Coordinate { point [ %s ] }"
                 % ", ".join("%.4f %.4f %.4f" % (x / 2.54, y / 2.54, z / 2.54) for x, y, z in pts))
        L.append("    coordIndex [ 0,3,2,1,-1, 4,5,6,7,-1, 0,1,5,4,-1, 1,2,6,5,-1, 2,3,7,6,-1, 3,0,4,7,-1 ] } }")
    open(path, "w").write("\n".join(L) + "\n")


def connector_boxes():
    """Volumes simplifiés de J1 et J2 : {ref: [((x0, y0, z0, x1, y1, z1), couleur), ...]} dans le repère de l'empreinte
    (mm, y vers le bas, z au-dessus du PCB). Servent au VRML de KiCad et au modèle FreeCAD (gen_freecad.py)."""
    # J1 Molex 200528-0070 (contour F.Fab de l'empreinte KiCad) : corps 12,2 x 3,95 x 1,9, oreilles arrière ;
    # verrou à l'avant (bouche côté y+) au-dessus de la fente de la nappe (z 0,55 à 1,0), contacts dessous.
    j1 = [((-6.1, -0.71, 0, 6.1, 0.6, 1.9), IVOIRE),                                     # corps, butée de la nappe
          ((-6.1, 0.6, 0, -4.3, 2.2, 1.9), IVOIRE), ((4.3, 0.6, 0, 6.1, 2.2, 1.9), IVOIRE),     # flancs (fente 8,6)
          ((-4.3, 0.6, 0, 4.3, 2.2, 0.55), IVOIRE), ((-4.3, 0.6, 1.0, 4.3, 2.2, 1.9), IVOIRE),  # plancher, toit
          ((-6.1, -1.06, 0, -5.55, -0.71, 1.9), IVOIRE), ((5.55, -1.06, 0, 6.1, -0.71, 1.9), IVOIRE),   # oreilles
          ((-6.1, 2.2, 0, -5.3, 2.89, 1.9), IVOIRE), ((5.3, 2.2, 0, 6.1, 2.89, 1.9), IVOIRE),         # joues de la bouche
          ((-5.3, 2.2, 0, 5.3, 3.3, 0.55), IVOIRE),                                      # lèvre inférieure
          ((-5.3, 2.2, 1.0, 5.3, 4.19, 1.9), NOIR)]                                       # verrou (fermé)
    j1 += [((x - 0.15, -1.41, 0, x + 0.15, -0.71, 0.2), METAL) for x in range(-3, 4)]  # pattes sur les pastilles
    j1 += [((x - 0.15, 0.8, 0.55, x + 0.15, 3.1, 0.62), METAL) for x in range(-3, 4)]  # contacts dans la fente
    j1 += [((s * 6.1, 1.14, 0, s * 6.8, 2.44, 0.2), METAL) for s in (-1, 1)]           # pattes de maintien
    j1 += [((s * 6.1, 1.14, 0, s * 6.18, 2.44, 1.4), METAL) for s in (-1, 1)]
    # J2 Hirose FH34SRJ-10S-0.5SH (plan FH34 2023) : corps 7,0 x 3,8 x 1,0 ; verrou à l'arrière (côté pastilles, fermé),
    # fente du FPC 5,7 x 0,4 ouverte côté y+ (bouche), contacts dessus et dessous (double contact).
    sx = [-2.25 + 0.5 * i for i in range(10)]
    j2 = [((-3.5, 1.1, 0, 3.5, J2_MOUTH, 0.3), IVOIRE),                                 # plancher de la fente
          ((-3.5, 1.1, 0.7, 3.5, J2_MOUTH, 1.0), IVOIRE),                               # toit
          ((-3.5, 1.1, 0.3, -2.85, J2_MOUTH, 0.7), IVOIRE), ((2.85, 1.1, 0.3, 3.5, J2_MOUTH, 0.7), IVOIRE),  # flancs
          ((-3.5, -0.05, 0, 3.5, 1.1, 0.3), IVOIRE),                                    # arrière, sous le verrou
          ((-3.5, -0.05, 0.3, 3.5, 0.5, 0.7), IVOIRE),                                  # butée du FPC
          ((-3.5, 0.5, 0.3, -2.85, 1.1, 0.7), IVOIRE), ((2.85, 0.5, 0.3, 3.5, 1.1, 0.7), IVOIRE),
          ((-3.3, -0.05, 0.7, 3.3, 1.1, 1.0), NOIR)]                                     # verrou (fermé)
    j2 += [((x - 0.1, -0.3, 0, x + 0.1, 0.7, 0.12), METAL) for x in sx]                 # pattes sur les pastilles
    j2 += [((x - 0.1, 0.6, 0.3, x + 0.1, 3.4, 0.35), METAL) for x in sx]                # contacts du dessous
    j2 += [((x - 0.1, 0.6, 0.65, x + 0.1, 3.4, 0.7), METAL) for x in sx]                # contacts du dessus
    j2 += [((s * 3.05, 2.5, 0, s * 3.5, 3.3, 0.15), METAL) for s in (-1, 1)]           # pattes de maintien
    j2 += [((s * 3.5, 2.5, 0, s * 3.58, 3.3, 0.8), METAL) for s in (-1, 1)]
    return {"J1": j1, "J2": j2}


def write_models():
    d = os.path.join(OUT, SHAPES)
    os.makedirs(d, exist_ok=True)
    for ref, boxes in connector_boxes().items():
        wrl_write(os.path.join(d, MODELS[ref]), boxes)


def write_lib():
    L = ['(kicad_symbol_lib (version 20231120) (generator "gen_kicad") (generator_version "8.0")']
    for s in SYMS.values():
        L.append(sym_lib_body(s, s["name"]))
    L.append(')')
    open(os.path.join(OUT, LIB + ".kicad_sym"), "w").write("\n".join(L) + "\n")
    open(os.path.join(OUT, "sym-lib-table"), "w").write(
        '(sym_lib_table\n  (version 7)\n'
        f'  (lib (name "{LIB}") (type "KiCad") (uri "${{KIPRJMOD}}/{LIB}.kicad_sym") (options "") (descr "Symboles du projet"))\n)\n')


# ---------------------------------------------------------------- règles de la carte
CLR = 0.15                       # isolement cuivre-cuivre
W_SIG, W_PWR = 0.2, 0.3          # pistes : signaux, alimentations et masse
VIA_D, VIA_H = 0.6, 0.3          # vias traversants
EDGE = 0.3                       # cuivre au bord de carte
Z_CLR, Z_MIN = 0.25, 0.2         # plans de masse : isolement, largeur mini
CLASSES = {"Alim": ("+5V", "+3V3", "CP_P", "CP_N"), "GND": ("GND",)}


def write_pro():
    def cls(name, w, prio):
        return {"name": name, "clearance": CLR, "track_width": w, "via_diameter": VIA_D, "via_drill": VIA_H,
                "diff_pair_width": 0.2, "diff_pair_gap": 0.25, "wire_width": 6, "bus_width": 12, "line_style": 0,
                "microvia_diameter": 0.3, "microvia_drill": 0.1, "pcb_color": "rgba(0, 0, 0, 0.000)",
                "schematic_color": "rgba(0, 0, 0, 0.000)", "priority": prio}
    pro = {
        "board": {"design_settings": {
            "rules": {"min_clearance": CLR, "min_track_width": 0.15, "min_via_diameter": 0.5, "min_via_annular_width": 0.13,
                      "min_through_hole_diameter": 0.3, "min_hole_to_hole": 0.25, "min_hole_clearance": 0.2,
                      "min_copper_edge_clearance": EDGE, "min_resolved_spokes": 1},
            "track_widths": [0.0, W_SIG, W_PWR],
            "via_dimensions": [{"diameter": 0.0, "drill": 0.0}, {"diameter": VIA_D, "drill": VIA_H}]}},
        "meta": {"filename": PRJ + ".kicad_pro", "version": 1},
        "net_settings": {"classes": [cls("Default", W_SIG, 2147483647), cls("Alim", W_PWR, 0), cls("GND", W_PWR, 1)],
                         "netclass_patterns": [{"netclass": c, "pattern": n} for c, nets in CLASSES.items() for n in nets],
                         "meta": {"version": 3}},
        "sheets": [[ROOT, "Root"]],
    }
    open(os.path.join(OUT, PRJ + ".kicad_pro"), "w").write(json.dumps(pro, indent=2) + "\n")


# ---------------------------------------------------------------- PCB
KICAD = "/Applications/KiCad/KiCad.app/Contents"
FPDIR = KICAD + "/SharedSupport/footprints"
KICAD_CLI = KICAD + "/MacOS/kicad-cli"
FR_JAR = "/Applications/freerouting.app/Contents/app/freerouting-executable.jar"   # Freerouting 2.4.1 d'origine
PCB_FILE = os.path.join(OUT, PRJ + ".kicad_pcb")
FR_DIR = os.path.join(OUT, "freerouting")

# connecteurs : (rotation, x du centre, y de la bouche, y de la bouche dans l'empreinte) en vue de face ; bouche vers le bas
# Sur la face B, KiCad stocke une empreinte retournée comme un miroir haut/bas : orientation 0 = miroir vertical,
# orientation 180 = miroir gauche/droite. Bouche voulue vers le bas (+y) dans les deux cas.
# J1 (Molex 200528) : verrou à l'AVANT (« Front Flip » sur la fiche Molex de la série sœur 200529 et 5,30 de profondeur
# dans le tableau de la série), malgré le « BackFlip » de la description KiCad. La bouche est donc côté verrou (y+ de
# l'empreinte), à l'opposé des pastilles de signal -> 180 ; pastille 1 à droite vue de face. Calé sur l'enveloppe
# (courtyard), comme sur la planche 3. À vérifier pièce en main ou sur le plan Molex 2005280070_sd.
# J2 (FH34SRJ) : bouche côté pastilles de maintien (y+ de l'empreinte) -> 180 ; calé sur le bord du boîtier.
CONN_PLACE = {"J1": (180, gp.NAP_XF, gp.J1_ENTRY, None), "J2": (180, gp.FPC_X, gp.J2_ENTRY, J2_MOUTH)}
PAD_X = {"J1": (gp.j1_pad_x, 7), "J2": (gp.j2_pad_x, 10)}       # x attendu de chaque pastille, vue de face

# Cuivre interdit au dos sous le corps des connecteurs (pistes, vias et plan) : faute d'avoir pu lire sur leurs plans
# si le dessous des boîtiers laisse des contacts à nu. (x0, y0, x1, y1) en vue de face.
NO_CU = {"J1": (41.5, 17.1, 50.5, 21.4), "J2": (29.2, 34.25, 34.8, 36.9)}

# Masse : un via vers le plan de la face avant à côté de chaque pastille de masse, posé AVANT le routage (le routeur
# les contourne). Par défaut dans l'axe du composant, côté extérieur ; sinon position imposée (None = celle de la pastille).
GND_VIA = {("R1", "2"): (36.95, 28.95), ("R6", "2"): (33.4, 29.5), ("R10", "2"): (33.4, 29.5),
           ("C1", "2"): (39.95, None), ("R8", "2"): (29.34, 31.65),
           ("U1", "7"): (38.7, 34.1), ("U2", "3"): (None, 25.35), ("J1", "1"): (49.95, 15.0), ("J2", "10"): (28.15, None)}
GND_LINK = [(("U1", "1"), (38.8, None)), (("J2", "9"), ("J2", "10"))]      # masse : broche 1 de U1 -> sa semelle ; bornes 9-10 de J2
GND_VIA_DIST = {FP_R: 0.9, FP_C: 0.9, FP_C6: 1.1}
STITCH = 8.0                     # pas de la grille de vias de couture entre les deux plans


def pcbnew_mod():
    import pcbnew
    return pcbnew


def rule_area(b, r, name, footprints=False, copper=False):
    """Zone de règles au dos : interdite aux composants, ou à tout cuivre (pistes, vias, plan)."""
    pcbnew = pcbnew_mod()
    z = pcbnew.ZONE(b); z.SetIsRuleArea(True); z.SetLayer(pcbnew.B_Cu)
    z.SetDoNotAllowFootprints(footprints); z.SetDoNotAllowPads(False)
    z.SetDoNotAllowTracks(copper); z.SetDoNotAllowVias(copper); z.SetDoNotAllowZoneFills(copper)
    z.SetZoneName(name)
    ol = z.Outline(); ol.NewOutline()
    for (x, y) in ((r[0], r[1]), (r[2], r[1]), (r[2], r[3]), (r[0], r[3])):
        ol.Append(pcbnew.FromMM(gp.OX + x), pcbnew.FromMM(gp.OY + y))
    b.Add(z)


def build_board():
    """Carte placée : contour, repères, empreintes, zones interdites. Ni piste ni plan."""
    pcbnew = pcbnew_mod()
    from pcbnew import VECTOR2I, FromMM
    OX, OY = gp.OX, gp.OY

    def V(x, y):
        return VECTOR2I(FromMM(OX + x), FromMM(OY + y))

    b = pcbnew.BOARD()
    b.SetCopperLayerCount(2)
    ls = pcbnew.LSET()
    for lay in (pcbnew.F_Cu, pcbnew.B_Cu, pcbnew.F_Paste, pcbnew.B_Paste, pcbnew.F_SilkS, pcbnew.B_SilkS, pcbnew.F_Mask,
                pcbnew.B_Mask, pcbnew.Dwgs_User, pcbnew.Cmts_User, pcbnew.Edge_Cuts, pcbnew.Margin, pcbnew.F_CrtYd,
                pcbnew.B_CrtYd, pcbnew.F_Fab, pcbnew.B_Fab):
        ls.AddLayer(lay)
    b.SetEnabledLayers(ls); b.SetVisibleLayers(ls)
    ds = b.GetDesignSettings()
    ds.SetBoardThickness(FromMM(gp.P["PCB_T"]))
    tb = b.GetTitleBlock()
    tb.SetTitle("Adaptateur LCD Sharp LS027B7DH01"); tb.SetRevision(REV); tb.SetDate(datetime.date.today().isoformat())
    tb.SetComment(0, "Généré par gen_kicad.py — routage Freerouting, plans de masse sur les deux faces")

    def shape(prims, layer, w=0.1):
        for pr in prims:
            sh = pcbnew.PCB_SHAPE(b)
            if pr[0] == 'line':
                sh.SetShape(pcbnew.SHAPE_T_SEGMENT); sh.SetStart(V(*pr[1])); sh.SetEnd(V(*pr[2]))
            else:
                sh.SetShape(pcbnew.SHAPE_T_ARC); sh.SetArcGeometry(V(*pr[1]), V(*pr[2]), V(*pr[3]))
            sh.SetLayer(layer); sh.SetWidth(FromMM(w)); b.Add(sh)

    def rect(r, layer, w=0.1):
        x0, y0, x1, y1 = r
        shape(gp.segs_to_prims([('M', x0, y0), ('L', x1, y0), ('L', x1, y1), ('L', x0, y1), ('L', x0, y0)]), layer, w)

    def text(x, y, t, layer, size=1.0, mirror=False):
        tx = pcbnew.PCB_TEXT(b); tx.SetText(t); tx.SetPosition(V(x, y)); tx.SetLayer(layer)
        tx.SetTextSize(VECTOR2I(FromMM(size), FromMM(size))); tx.SetTextThickness(FromMM(max(0.15, size * 0.15)))   # 0,15 mini : trait le plus fin garanti lisible par JLCPCB
        if mirror:
            tx.SetMirrored(True)
        b.Add(tx)

    # contour (encoche FPC comprise), repères du verre, références mécaniques
    shape(gp.segs_to_prims(gp.pcb_outline()), pcbnew.Edge_Cuts)
    G = gp.G
    for (cx, cy, sx, sy) in ((G[0], G[1], 1, 1), (G[2], G[1], -1, 1), (G[0], G[3], 1, -1), (G[2], G[3], -1, -1)):
        shape(gp.segs_to_prims([('M', cx, cy + sy * 2), ('L', cx, cy), ('L', cx + sx * 2, cy)]), pcbnew.F_SilkS, 0.15)
    for r in ((0, 0, gp.W0, gp.H0), G, gp.AA, gp.WIN):
        rect(r, pcbnew.Dwgs_User, 0.05)
    text(gp.W0 / 2, -3, "Dwgs.User : logement 64x47,3 / verre / zone active / fenêtre (vue de face)", pcbnew.Dwgs_User, 0.8)
    fx0, fx1 = gp.FPC_X - gp.P["FPC_TW"] / 2, gp.FPC_X + gp.P["FPC_TW"] / 2
    nx0, nx1 = gp.NAP_XF - gp.P["NAP_W"] / 2, gp.NAP_XF + gp.P["NAP_W"] / 2
    rect((fx0, gp.y_tail_end, fx1, gp.SLOT[1]), pcbnew.B_Fab, 0.05)
    rect((nx0, gp.J1_ENTRY, nx1, gp.P["NAP_Y"]), pcbnew.B_Fab, 0.05)
    text(gp.FPC_X, gp.SLOT[1] - 1.2, "FPC", pcbnew.B_Fab, 0.8, True)
    text(gp.NAP_XF, gp.P["NAP_Y"] - 1.5, "NAPPE 7c", pcbnew.B_Fab, 0.8, True)
    text(gp.W0 / 2, gp.G[1] + 6, f"LS027B7DH01 - adapter v{REV}", pcbnew.F_SilkS, 1.0)
    text(12.0, 40.5, f"LS027 adapter v{REV}", pcbnew.B_SilkS, 1.0, True)
    text(12.0, 42.2, gp.MARK_DATE, pcbnew.B_SilkS, 0.8, True)
    # logo Electro Créa au dos, entre les rangées de vias de couture y = 4 et y = 12
    sys.path.insert(0, os.path.join(HERE, "..", "..", "tools"))
    import logo_electrocrea
    grp = pcbnew.PCB_GROUP(b); grp.SetName("logo_electro_crea"); b.Add(grp)
    for poly in logo_electrocrea.polygons(LOGO_X, LOGO_Y, LOGO_H, mirror=True):
        sh = pcbnew.PCB_SHAPE(b); sh.SetShape(pcbnew.SHAPE_T_POLY)
        sh.SetPolyPoints([V(px, py) for px, py in poly]); sh.SetFilled(True); sh.SetWidth(0)
        sh.SetLayer(pcbnew.B_SilkS); b.Add(sh); grp.AddItem(sh)
    for x, y, t in SILK:
        text(x, y, t, pcbnew.B_SilkS, 0.8, True)

    nets = {}
    for p in PARTS:
        for n in p["nets"].values():
            if n and n not in nets:
                ni = pcbnew.NETINFO_ITEM(b, n); b.Add(ni); nets[n] = ni

    for ref, r in NO_CU.items():
        rule_area(b, r, f"SOUS_{ref}", copper=True)

    def load(fpid):
        lib, name = fpid.split(":")
        fp = pcbnew.FootprintLoad(os.path.join(OUT if lib == LIB else FPDIR, lib + ".pretty"), name)
        fp.SetFPID(pcbnew.LIB_ID(lib, name))
        return fp

    def crtyd(fp):
        bb = fp.GetCourtyard(pcbnew.B_CrtYd).BBox()
        return (pcbnew.ToMM(bb.GetLeft()) - OX, pcbnew.ToMM(bb.GetTop()) - OY,
                pcbnew.ToMM(bb.GetRight()) - OX, pcbnew.ToMM(bb.GetBottom()) - OY)

    for p in PARTS:
        if not p["fp"]:
            continue
        fp = load(p["fp"])
        ref = p["ref"]
        fp.SetReference(ref); fp.SetValue(p["val"])
        fp.SetPath(pcbnew.KIID_PATH(f"/{uid('sym', ref)}"))
        fp.SetSheetfile(PRJ + ".kicad_sch"); fp.SetSheetname("Root")
        if p["dnp"]:
            fp.SetDNP(True)
        if ref in MODELS:                              # modèle 3D du projet à la place de celui de la bibliothèque
            fp.Models().clear()
            m = pcbnew.FP_3DMODEL(); m.m_Filename = f"${{KIPRJMOD}}/{SHAPES}/{MODELS[ref]}"; m.m_Show = True
            fp.Models().push_back(m)
        b.Add(fp)
        fp.SetPosition(V(0, 0))
        fp.Flip(fp.GetPosition(), pcbnew.FLIP_DIRECTION_LEFT_RIGHT)       # toutes les empreintes sur la face arrière (B)
        if ref in CONN_PLACE:
            rot, cx, mouth, fy = CONN_PLACE[ref]
            fp.SetOrientationDegrees(rot)
            if fy is None:
                bx = crtyd(fp)
                fp.Move(V(cx - (bx[0] + bx[2]) / 2, mouth - bx[3]) - V(0, 0))
            else:
                fp.SetPosition(V(cx, mouth - fy))
        else:
            x, y, rot = p["pcb"]
            fp.SetOrientationDegrees(rot)
            fp.SetPosition(V(x, y))
        # repères : en sérigraphie pour les connecteurs seulement (carte dense), sur B.Fab pour tous
        if ref in REF_AT:
            fp.Reference().SetPosition(V(*REF_AT[ref]))
        else:
            fp.Reference().SetVisible(False)
        fp.Value().SetVisible(False)
        fp.SetField("Description", SYMS[p["sym"]]["desc"])
        if p["mpn"]:
            fp.SetField("MPN", p["mpn"]); fp.GetField("MPN").SetVisible(False)
        if ref in LCSC:
            fp.SetField("LCSC", LCSC[ref]); fp.GetField("LCSC").SetVisible(False)
        for pad in fp.Pads():
            num = pad.GetNumber()
            n = p["nets"].get(num)
            if n:
                pad.SetNet(nets[n])
            elif num in p["nets"]:                      # broche non connectée (croix au schéma)
                pname = next(q[1] for q in SYMS[p["sym"]]["pins"] if q[0] == num)
                nc = f"unconnected-({ref}-{pname}-Pad{num})"
                ni = pcbnew.NETINFO_ITEM(b, nc); b.Add(ni); pad.SetNet(ni)

    # ordre des contacts des deux connecteurs : J1 nappe type A (contact 1 à droite vue de face), J2 FPC Sharp replié
    for ref, (fx, n_max) in PAD_X.items():
        xs = {pad.GetNumber(): pcbnew.ToMM(pad.GetPosition().x) - OX for pad in b.FindFootprintByReference(ref).Pads()}
        for n in range(1, n_max + 1):
            if abs(xs[str(n)] - fx(n)) > 0.01:
                sys.exit(f"{ref} : pastille {n} à x = {xs[str(n)]:.2f}, attendue à {fx(n):.2f} (vue de face) : orientation à revoir")

    # écran, FPC plié et nappe neuve : modèles 3D seuls, sur une empreinte sans pastille (hors BOM, hors placement,
    # ignorée par le contrôle schéma/PCB). Posée en face avant au coin bas-gauche du logement : le repère FreeCAD
    # (X = x, Y = H0 - y) coïncide alors avec celui des modèles KiCad, et Z = 0 (face avant du verre) est à Z_PCB_F
    # au-dessus de la face avant du PCB.
    lcd = load(f"{LIB}:{LCD_FP}")
    lcd.SetReference("LCD1"); lcd.SetValue("LS027B7DH01")
    b.Add(lcd)
    lcd.SetPosition(V(0, gp.H0))
    return b


def comp_fps(b):
    """Empreintes des composants (sans LCD1, qui ne porte que les modèles 3D de l'écran et de la nappe)."""
    return [f for f in b.GetFootprints() if f.GetReference() != "LCD1"]


class Geo:
    """Accès aux positions en vue de face (mm) d'une carte chargée."""

    def __init__(self, b):
        self.pcbnew = pcbnew_mod()
        self.b = b
        self.OX, self.OY = gp.OX, gp.OY

    def V(self, x, y):
        return self.pcbnew.VECTOR2I(self.pcbnew.FromMM(self.OX + x), self.pcbnew.FromMM(self.OY + y))

    def xy(self, v):
        return (self.pcbnew.ToMM(v.x) - self.OX, self.pcbnew.ToMM(v.y) - self.OY)

    def pad(self, ref, num):
        """Pastille (la plus grande si plusieurs portent ce numéro)."""
        pads = [p for p in self.b.FindFootprintByReference(ref).Pads() if p.GetNumber() == num]
        return max(pads, key=lambda p: p.GetBoundingBox().GetWidth() * p.GetBoundingBox().GetHeight())

    def box(self, item, grow=0.0):
        bb = item.GetBoundingBox()
        x0, y0 = self.xy(self.pcbnew.VECTOR2I(bb.GetLeft(), bb.GetTop()))
        x1, y1 = self.xy(self.pcbnew.VECTOR2I(bb.GetRight(), bb.GetBottom()))
        return (x0 - grow, y0 - grow, x1 + grow, y1 + grow)


def add_track(g, net, a, c, w, locked=False):
    pcbnew = g.pcbnew
    t = pcbnew.PCB_TRACK(g.b); t.SetStart(g.V(*a)); t.SetEnd(g.V(*c)); t.SetWidth(pcbnew.FromMM(w))
    t.SetLayer(pcbnew.B_Cu); t.SetNet(net); t.SetLocked(locked); g.b.Add(t)


def add_via(g, net, at, locked=False):
    pcbnew = g.pcbnew
    v = pcbnew.PCB_VIA(g.b); v.SetViaType(pcbnew.VIATYPE_THROUGH); v.SetPosition(g.V(*at))
    v.SetLayerPair(pcbnew.F_Cu, pcbnew.B_Cu); v.SetWidth(pcbnew.F_Cu, pcbnew.FromMM(VIA_D)); v.SetDrill(pcbnew.FromMM(VIA_H))
    v.SetNet(net); v.SetLocked(locked); g.b.Add(v)


def gnd_fanout(g):
    """Vias de masse à côté des pastilles de masse, et liaisons entre pastilles de masse voisines. Verrouillés."""
    gnd = g.b.FindNet("GND")
    done = set()
    for p in PARTS:
        if not p["fp"] or p["pcb"] is None and p["ref"] not in ("J1", "J2"):
            continue
        fp = g.b.FindFootprintByReference(p["ref"])
        for num, n in p["nets"].items():
            if n != "GND":
                continue
            key = (p["ref"], num)
            px, py = g.xy(g.pad(*key).GetPosition())
            if key in GND_VIA:
                vx, vy = GND_VIA[key]
                vx, vy = (px if vx is None else vx), (py if vy is None else vy)
            elif p["fp"] in GND_VIA_DIST:              # 2 pastilles : via dans l'axe, à l'opposé de l'autre pastille
                other = next(q for q in fp.Pads() if q.GetNumber() != num)
                ox, oy = g.xy(other.GetPosition())
                d = math.hypot(px - ox, py - oy)
                k = GND_VIA_DIST[p["fp"]] / d
                vx, vy = px + (px - ox) * k, py + (py - oy) * k
            else:
                continue                               # pastilles de maintien, TP2 : reliées par le plan du dos
            add_track(g, gnd, (px, py), (vx, vy), W_PWR, True)
            at = (round(vx, 3), round(vy, 3))
            if at not in done:
                add_via(g, gnd, at, True); done.add(at)
    for a, c in GND_LINK:
        pa = g.xy(g.pad(*a).GetPosition())
        pc = g.xy(g.pad(*c).GetPosition()) if isinstance(c[0], str) else (pa[0] if c[0] is None else c[0], pa[1] if c[1] is None else c[1])
        add_track(g, gnd, pa, pc, W_SIG, True)


def set_netclasses(b):
    """Classes de nets posées explicitement sur la carte chargée (l'export Specctra ne lit pas toujours celles du projet)."""
    pcbnew = pcbnew_mod()
    F = pcbnew.FromMM
    ns = b.GetDesignSettings().m_NetSettings

    def setup(nc, w):
        nc.SetClearance(F(CLR)); nc.SetTrackWidth(F(w)); nc.SetViaDiameter(F(VIA_D)); nc.SetViaDrill(F(VIA_H))
    setup(ns.GetDefaultNetclass(), W_SIG)
    ns.ClearNetclassPatternAssignments()
    for name, nets in CLASSES.items():
        nc = pcbnew.NETCLASS(name); setup(nc, W_PWR); ns.SetNetclass(name, nc)
        for n in nets:
            ns.SetNetclassPatternAssignment(n, name)
    ns.RecomputeEffectiveNetclasses()
    b.SynchronizeNetsAndNetClasses(True)


def preroute(g):
    """Tracé scripté, tout au dos, sans via. Coordonnées en vue de face ; les extrémités sont lues sur les pastilles."""
    def P(ref, num):
        return g.xy(g.pad(ref, num).GetPosition())

    def line(net, w, *pts):
        n = g.b.FindNet(net)
        for a, c in zip(pts, pts[1:]):
            if math.hypot(a[0] - c[0], a[1] - c[1]) > 1e-4:
                add_track(g, n, a, c, w, True)

    def bus(net, w, start, y_h, x_v, d, *end):
        """De start (x, y) : horizontale y_h vers la gauche, chanfrein de d à 45°, verticale x_v vers le bas, puis end."""
        line(net, w, *start, (x_v + d, y_h), (x_v, y_h + d), *end)

    s, pw = W_SIG, W_PWR
    # nappe -> résistances série
    j = {n: P("J1", str(n)) for n in range(1, 8)}
    line("LCD_SCL", s, j[5], (j[5][0], 15.45), (P("R2", "1")[0], 15.2), P("R2", "1"))
    line("LCD_CS", s, j[4], P("R4", "1"))
    line("LCD_A0", s, j[2], (j[2][0], 15.45), (P("R5", "1")[0], 15.2), P("R5", "1"))
    r3 = P("R3", "1")
    line("LCD_SI", s, j[3], (j[3][0], 12.9), (r3[0], 12.9 - (r3[0] - j[3][0])), r3)
    # faisceau : sorties des résistances -> J2, de l'extérieur vers l'intérieur DISP, SCS, SI, SCLK
    e = {n: P("J2", str(n)) for n in range(1, 11)}
    yj = e[1][1]

    def down(x_v, n, y_d):               # fin du parcours : verticale x_v, chanfrein, entrée sur la borne n de J2
        return ((x_v, y_d - (x_v - e[n][0])), (e[n][0], y_d), e[n])

    a = P("R5", "2")
    bus("DISP", s, [a, (a[0], 11.1), (a[0] - 0.3, 10.8)], 10.8, e[5][0], 8.0, e[5])
    line("DISP", s, (a[0], P("R7", "1")[1]), P("R7", "1"))
    line("DISP", s, (a[0], P("C4", "1")[1]), P("C4", "1"))
    a = P("R4", "2")
    r6 = P("R6", "1")                    # SCS : sous R3 (entre ses pastilles), puis par la pastille de R6
    bus("SCS", s, [a, (a[0], 13.25), (46.5, 12.75), (46.5, 11.6), (46.2, 11.3)], 11.3, r6[0], 5.5, *down(r6[0], 3, 32.75))
    a = P("R3", "2")
    bus("SI", s, [a], a[1], 35.6, 4.8, *down(35.6, 2, 32.95))
    a = P("R2", "2")
    bus("SCLK", s, [a, (a[0], 13.2), (a[0] - 0.3, 12.9)], 12.9, 36.1, 4.4, *down(36.1, 1, 33.15))
    # validation de la pompe et 3,3 V : à l'intérieur du faisceau
    ena, r1 = P("U1", "6"), P("R1", "1")
    bus("LCD_RES_PWR", s, [j[6], (j[6][0], 15.3), (j[6][0] - 0.3, 15.0)], 15.0, r1[0], 1.4, r1, (ena[0], r1[1] + 0.3), ena)
    c1, vin = P("C1", "1"), P("U1", "2")
    bus("+3V3", pw, [j[7], (j[7][0], 15.8), (j[7][0] - 0.3, 15.5)], 15.5, 38.5, 1.0,
        (38.5, 26.6), (39.4, 27.5), (40.95, 27.5), (41.85, 28.4), (41.85, c1[1] - 0.325), (41.525, c1[1]), c1)
    line("+3V3", pw, c1, (c1[0] - 0.425, vin[1] - 0.05), (vin[0], vin[1] - 0.05))
    # pompe de charge
    cn, cp, u4, u5 = P("C2", "2"), P("C2", "1"), P("U1", "4"), P("U1", "5")
    line("CP_N", pw, cn, (37.3, cn[1]), (37.3 + (u5[1] - cn[1]), u5[1]), u5)
    line("CP_P", pw, cp, (37.35, cp[1]), (37.35 + (cp[1] - u4[1]), u4[1]), u4)
    # 5 V : sortie de U1, C3, puis par le sud de J2 (sous la queue du FPC) jusqu'aux bornes 6-7 et aux options
    vo, c3 = P("U1", "3"), P("C3", "1")
    line("+5V", pw, vo, (40.0, vo[1]), (40.0 + (c3[1] - vo[1]), c3[1]), c3)
    x5 = (e[6][0] + e[7][0]) / 2
    tp, r9 = P("TP1", "1"), P("R9", "2")
    line("+5V", pw, (40.0, vo[1]), (40.0, 36.2), (37.8, 38.4), (tp[0] + 0.8, 38.4), (tp[0], 37.6), tp, (tp[0], 29.9),
         (tp[0] + 0.3, 29.6), (x5 - 0.3, 29.6), (x5, 29.9), (x5, yj))
    line("+5V", pw, e[7], e[6])
    for ref in ("C5", "C6"):
        line("+5V", pw, P(ref, "1"), (x5, P(ref, "1")[1]))
    line("+5V", pw, (r9[0], 29.6), r9)
    vcc, c8 = P("U2", "5"), P("C8", "1")
    line("+5V", pw, (tp[0], 29.9), (tp[0], 28.0), (vcc[0], 28.0 - (vcc[0] - tp[0])), vcc)
    line("+5V", pw, (tp[0], c8[1]), c8)
    # options d'inversion COM
    r8, r9a = P("R8", "1"), P("R9", "1")
    line("EXTMODE", s, e[8], (e[8][0], 32.9), (e[8][0] - 0.15, 32.75), (r8[0] + 0.21, 32.75), (r8[0], 32.54), r8, r9a)
    r10, r11 = P("R10", "1"), P("R11", "2")
    line("EXTCOMIN", s, e[4], (e[4][0], r11[1] + 0.75), (r11[0], r11[1] + 0.75 - (r11[0] - e[4][0])), r11)
    line("EXTCOMIN", s, (e[4][0], r10[1]), r10)
    osc, y4, r12 = P("R11", "1"), P("U2", "4"), P("R12", "1")
    line("OSC", s, osc, (osc[0] - 0.65, 27.3), (28.4, 27.3), (27.9, 26.8), (27.9, y4[1] + 0.35), (27.55, y4[1]), y4,
         (y4[0], 25.2), (r12[0], 25.2 - (y4[0] - r12[0])), r12)
    rc, c7, a2 = P("R12", "2"), P("C7", "1"), P("U2", "2")
    line("OSC_RC", s, rc, (c7[0], rc[1]), c7)
    line("OSC_RC", s, (24.3, rc[1]), (24.3, a2[1] - 0.3), (24.6, a2[1]), a2)


def find_java():
    """Java 25 ou plus pour le JAR de Freerouting 2.4.1."""
    for j in ("/opt/homebrew/opt/openjdk/bin/java", "/opt/homebrew/opt/openjdk@25/bin/java", shutil.which("java")):
        if j and os.path.exists(j):
            out = subprocess.run([j, "-version"], capture_output=True, text=True).stderr
            try:
                if int(out.split('"')[1].split(".")[0]) >= 25:
                    return j
            except (IndexError, ValueError):
                pass
    sys.exit("Freerouting : pas de Java 25 ou plus trouvé")


def autoroute(g):
    """Export Specctra, Freerouting sans interface (GND exclu : plans + vias), réimport de la session."""
    pcbnew = g.pcbnew
    os.makedirs(FR_DIR, exist_ok=True)
    dsn, ses, log = (os.path.join(FR_DIR, PRJ + e) for e in (".dsn", ".ses", ".log"))
    for f in (dsn, ses, log):
        if os.path.exists(f):
            os.remove(f)
    if not pcbnew.ExportSpecctraDSN(g.b, dsn):
        sys.exit("export Specctra refusé par KiCad")
    profil = tempfile.mkdtemp(prefix="freerouting_")     # profil à part : les réglages de l'utilisateur ne sont pas touchés
    cmd = [find_java(), "-Djava.awt.headless=true", "-jar", FR_JAR, f"--user_data_path={profil}",
           "-de", dsn, "-do", ses, "--gui.enabled=false", "--router.enabled=true",
           "--router.fanout.enabled=false", "--router.optimizer.enabled=true", "--router.max_passes=60",
           "--router.max_threads=1", "--router.ignore_net_classes=GND", f"--router.via_costs={FR_VIA_COST}",
           f"--router.copper_to_edge_clearance_um={int(EDGE * 1000)}",
           "--router.layers.routable=true,true",
           f"--router.scoring.preferred_direction_trace_cost={FR_FRONT_COST},1",
           f"--router.scoring.undesired_direction_trace_cost={FR_FRONT_COST},1",
           "--usage_and_diagnostic_data.disable_analytics=true", "--logging.file.enabled=false"]
    with open(log, "w") as lg:
        lg.write(" ".join(cmd) + "\n\n"); lg.flush()
        subprocess.run(cmd, cwd=FR_DIR, stdout=lg, stderr=subprocess.STDOUT, timeout=1800)
    shutil.rmtree(profil, ignore_errors=True)
    if not os.path.exists(ses):
        sys.exit(f"Freerouting n'a pas produit de session : voir {log}")
    if not pcbnew.ImportSpecctraSES(g.b, ses):
        sys.exit("import de la session Specctra refusé par KiCad")
    # la masse n'est pas routée par Freerouting : on repose telle quelle la sortie des pastilles de masse
    for t in list(g.b.GetTracks()):
        if t.GetNetname() == "GND":
            g.b.Remove(t)
    gnd_fanout(g)


def add_zones(g):
    """Plans de masse pleins sur les deux faces."""
    pcbnew = g.pcbnew
    F = pcbnew.FromMM
    for layer, name in ((pcbnew.F_Cu, "GND_avant"), (pcbnew.B_Cu, "GND_dos")):
        z = pcbnew.ZONE(g.b); z.SetLayer(layer); z.SetNet(g.b.FindNet("GND")); z.SetZoneName(name)
        z.SetLocalClearance(F(Z_CLR)); z.SetMinThickness(F(Z_MIN))
        z.SetPadConnection(pcbnew.ZONE_CONNECTION_THERMAL); z.SetThermalReliefGap(F(0.25)); z.SetThermalReliefSpokeWidth(F(0.3))
        z.SetIslandRemovalMode(pcbnew.ISLAND_REMOVAL_MODE_ALWAYS)
        ol = z.Outline(); ol.NewOutline()
        for (x, y) in ((-1, -1), (gp.W0 + 1, -1), (gp.W0 + 1, gp.H0 + 1), (-1, gp.H0 + 1)):
            ol.Append(F(g.OX + x), F(g.OY + y))
        g.b.Add(z)


def stitch(g):
    """Vias de couture entre les deux plans, sur une grille, là où rien ne gêne."""
    pcbnew = g.pcbnew
    gnd = g.b.FindNet("GND")
    r = VIA_D / 2
    segs, vias, boxes = [], [], []
    for t in g.b.GetTracks():
        if t.GetClass() == "PCB_VIA":
            vias.append(g.xy(t.GetPosition()))
        else:
            segs.append((g.xy(t.GetStart()), g.xy(t.GetEnd()), pcbnew.ToMM(t.GetWidth()) / 2))
    for fp in comp_fps(g.b):
        bb = fp.GetCourtyard(pcbnew.B_CrtYd).BBox()
        x0, y0 = g.xy(pcbnew.VECTOR2I(bb.GetLeft(), bb.GetTop())); x1, y1 = g.xy(pcbnew.VECTOR2I(bb.GetRight(), bb.GetBottom()))
        boxes.append((x0, y0, x1, y1))
    boxes += list(NO_CU.values())
    sl = gp.SLOT
    boxes.append((sl[0], sl[1], sl[2], gp.H0))          # encoche FPC

    def d_seg(p, a, c):
        (px, py), (ax, ay), (cx, cy) = p, a, c
        dx, dy = cx - ax, cy - ay
        t = 0 if dx == dy == 0 else max(0, min(1, ((px - ax) * dx + (py - ay) * dy) / (dx * dx + dy * dy)))
        return math.hypot(px - ax - t * dx, py - ay - t * dy)

    def d_box(p, bx):
        return math.hypot(max(bx[0] - p[0], 0, p[0] - bx[2]), max(bx[1] - p[1], 0, p[1] - bx[3]))

    n = 0
    m = EDGE + r + 0.4
    x = 4.0
    while x <= gp.W0 - 4.0 + 1e-6:
        y = 4.0
        while y <= gp.H0 - 3.0 + 1e-6:
            p = (x, y)
            ok = (gp.PCB[0] + m <= x <= gp.PCB[2] - m and gp.PCB[1] + m <= y <= gp.PCB[3] - m
                  and all(d_seg(p, a, c) >= hw + r + 0.3 for a, c, hw in segs)
                  and all(math.hypot(x - vx, y - vy) >= 1.5 for vx, vy in vias)
                  and all(d_box(p, bx) >= r + 0.3 for bx in boxes))
            if ok:
                add_via(g, gnd, p); vias.append(p); n += 1
            y += STITCH
        x += STITCH
    return n


def drc():
    """DRC KiCad avec contrôle de cohérence schéma/PCB ; renvoie (violations, non connectés, écarts de cohérence)."""
    rep = os.path.join(tempfile.gettempdir(), PRJ + "_drc.json")
    subprocess.run([KICAD_CLI, "pcb", "drc", "--format", "json", "--schematic-parity", "--severity-all", "-o", rep, PCB_FILE],
                   capture_output=True, text=True)
    d = json.load(open(rep))
    return d.get("violations", []), d.get("unconnected_items", []), d.get("schematic_parity", [])


def set_stackup(path):
    """Empilage : FR4 1,0 mm, 2 couches de 35 µm, vernis des deux côtés (non accessible par l'API Python : inséré dans le fichier).
    Finition HASL sans plomb : chez JLCPCB, l'ENIG exclut l'assemblage « Economic », et « Standard » ajoute des rails
    (carte < 70 mm) dont les restes gêneraient l'ajustement dans le logement (0,1 mm de jeu par côté)."""
    core = gp.P["PCB_T"] - 2 * 0.035 - 2 * 0.01
    st = f"""\t\t(stackup
\t\t\t(layer "F.SilkS" (type "Top Silk Screen"))
\t\t\t(layer "F.Paste" (type "Top Solder Paste"))
\t\t\t(layer "F.Mask" (type "Top Solder Mask") (thickness 0.01))
\t\t\t(layer "F.Cu" (type "copper") (thickness 0.035))
\t\t\t(layer "dielectric 1" (type "core") (thickness {core:.2f}) (material "FR4") (epsilon_r 4.5) (loss_tangent 0.02))
\t\t\t(layer "B.Cu" (type "copper") (thickness 0.035))
\t\t\t(layer "B.Mask" (type "Bottom Solder Mask") (thickness 0.01))
\t\t\t(layer "B.Paste" (type "Bottom Solder Paste"))
\t\t\t(layer "B.SilkS" (type "Bottom Silk Screen"))
\t\t\t(copper_finish "HAL lead-free")
\t\t\t(dielectric_constraints no)
\t\t)
"""
    s = open(path).read()
    if "(stackup" in s:
        return
    i = s.index("\t(setup\n") + len("\t(setup\n")
    open(path, "w").write(s[:i] + st + s[i:])


def write_pcb(route=True, scripted=True):
    pcbnew = pcbnew_mod()
    build_board().Save(PCB_FILE)
    set_stackup(PCB_FILE)
    b = pcbnew.LoadBoard(PCB_FILE)        # rechargée avec son projet
    set_netclasses(b)
    g = Geo(b)
    gnd_fanout(g)
    left = None
    shutil.rmtree(FR_DIR, ignore_errors=True)
    if route:
        if scripted:
            preroute(g)
        add_zones(g)                      # la masse se referme par les plans : on compte ce qui reste, plans remplis
        pcbnew.ZONE_FILLER(b).Fill(b.Zones())
        b.Save(PCB_FILE)
        left = len(drc()[1])              # liaisons non routées d'après le DRC de KiCad
        for z in [z for z in b.Zones() if not z.GetIsRuleArea()]:
            b.Remove(z)                   # les plans ne partent pas chez Freerouting
        if left:
            autoroute(g)
    # zones interdites aux composants : FPC rabattu et nappe couchés sur le dos du PCB (posées après l'export Specctra,
    # qui les transmettrait comme interdites aux pistes)
    fx0, fx1 = gp.FPC_X - gp.P["FPC_TW"] / 2, gp.FPC_X + gp.P["FPC_TW"] / 2
    nx0, nx1 = gp.NAP_XF - gp.P["NAP_W"] / 2, gp.NAP_XF + gp.P["NAP_W"] / 2
    rule_area(b, (fx0 - 0.5, gp.J2_ENTRY + 0.6, fx1 + 0.5, gp.PCB[3]), "FPC_LCD", footprints=True)
    rule_area(b, (nx0 - 0.3, gp.J1_ENTRY, nx1 + 0.3, gp.PCB[3]), "NAPPE", footprints=True)
    add_zones(g)
    n = stitch(g)
    for t in b.GetTracks():
        t.SetLocked(False)                # verrous utiles au seul routeur : la carte reste retouchable dans KiCad
    pcbnew.ZONE_FILLER(b).Fill(b.Zones())
    b.Save(PCB_FILE)
    tr = [t for t in b.GetTracks()]
    nv = sum(1 for t in tr if t.GetClass() == "PCB_VIA")
    front = sum(1 for t in tr if t.GetClass() != "PCB_VIA" and t.GetLayer() == pcbnew.F_Cu)
    if left is not None:
        print(f"tracé scripté : {left} liaison(s) laissée(s) à Freerouting")
    print(f"pistes : {len(tr) - nv} segments dont {front} sur la face avant ; vias : {nv} dont {n} de couture")


def write_overview():
    """plans/7_pcb_route.svg : PCB routé vu de dos (côté composants), pistes, vias, repères et nets."""
    pcbnew = pcbnew_mod()
    b = pcbnew.LoadBoard(PCB_FILE)
    g = Geo(b)
    W, H = gp.W0, gp.H0
    X = lambda x: W - x                                  # vue de dos : miroir gauche/droite
    k = 22
    L = [f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="-2 -5 {W + 4} {H + 9}" width="{(W + 4) * k:.0f}" height="{(H + 9) * k:.0f}" '
         'font-family="Helvetica,Arial,sans-serif">', f'<rect x="-2" y="-5" width="{W + 4}" height="{H + 9}" fill="#fff"/>',
         f'<text x="0" y="-2.6" font-size="1.5" font-weight="bold" fill="#1d2329">Planche 7 — PCB adaptateur routé, vu de dos '
         f'(côté composants) — v{REV}</text>',
         '<text x="0" y="-1.3" font-size="0.85" fill="#5b6670">Bleu : pistes au dos (0,2 signaux, 0,3 alimentations). Vert : masse '
         '(pastilles, sorties, vias vers le plan de la face avant).</text>',
         '<text x="0" y="-0.2" font-size="0.85" fill="#5b6670">Tirets : zones sans cuivre sous J1 et J2, zones sans composant '
         '(nappe, FPC). Barré : composant non monté. Face avant : plan de masse plein, aucune piste.</text>']
    pts = []
    for pr in gp.segs_to_prims(gp.pcb_outline()):
        pts += [pr[1], pr[2] if pr[0] == 'line' else pr[3]]
    L.append('<polygon points="%s" fill="#f3f6f1" stroke="#1d2329" stroke-width="0.12"/>' % " ".join(f"{X(x):.3f},{y:.3f}" for x, y in pts))
    for z in b.Zones():
        if z.GetIsRuleArea():
            x0, y0, x1, y1 = g.box(z)
            L.append(f'<rect x="{X(x1):.2f}" y="{y0:.2f}" width="{x1 - x0:.2f}" height="{y1 - y0:.2f}" fill="none" stroke="#b07cc0" '
                     'stroke-width="0.07" stroke-dasharray="0.4 0.3"/>')
    for fp in comp_fps(b):
        bb = fp.GetCourtyard(pcbnew.B_CrtYd).BBox()
        x0, y0 = g.xy(pcbnew.VECTOR2I(bb.GetLeft(), bb.GetTop())); x1, y1 = g.xy(pcbnew.VECTOR2I(bb.GetRight(), bb.GetBottom()))
        L.append(f'<rect x="{X(x1):.2f}" y="{y0:.2f}" width="{x1 - x0:.2f}" height="{y1 - y0:.2f}" fill="none" stroke="#9aa4ad" stroke-width="0.05"/>')
        if fp.IsDNP():
            L.append(f'<line x1="{X(x1):.2f}" y1="{y0:.2f}" x2="{X(x0):.2f}" y2="{y1:.2f}" stroke="#9aa4ad" stroke-width="0.05"/>')
        for pad in fp.Pads():
            if not pad.IsOnLayer(pcbnew.B_Cu):
                continue
            a0, c0, a1, c1 = g.box(pad)
            L.append(f'<rect x="{X(a1):.3f}" y="{c0:.3f}" width="{a1 - a0:.3f}" height="{c1 - c0:.3f}" '
                     f'fill="{"#58b368" if pad.GetNetname() == "GND" else "#8a929a"}"/>')
    for t in b.GetTracks():
        if t.GetClass() != "PCB_VIA":
            (x0, y0), (x1, y1) = g.xy(t.GetStart()), g.xy(t.GetEnd())
            col = "#1f8a36" if t.GetNetname() == "GND" else ("#1450c8" if t.GetLayer() == pcbnew.B_Cu else "#d02020")
            L.append(f'<line x1="{X(x0):.3f}" y1="{y0:.3f}" x2="{X(x1):.3f}" y2="{y1:.3f}" stroke="{col}" '
                     f'stroke-width="{pcbnew.ToMM(t.GetWidth())}" stroke-linecap="round"/>')
    for t in b.GetTracks():
        if t.GetClass() == "PCB_VIA":
            x, y = g.xy(t.GetPosition())
            L.append(f'<circle cx="{X(x):.3f}" cy="{y:.3f}" r="{VIA_D / 2}" fill="#bfe6c5" stroke="#1f8a36" stroke-width="0.06"/>'
                     f'<circle cx="{X(x):.3f}" cy="{y:.3f}" r="{VIA_H / 2}" fill="#fff"/>')
    for fp in comp_fps(b):
        ref = fp.GetReference()
        bb = fp.GetCourtyard(pcbnew.B_CrtYd).BBox()
        x0, y0 = g.xy(pcbnew.VECTOR2I(bb.GetLeft(), bb.GetTop())); x1, y1 = g.xy(pcbnew.VECTOR2I(bb.GetRight(), bb.GetBottom()))
        if ref in ("J1", "J2"):
            L.append(f'<text x="{X(x1) + 0.1:.2f}" y="{y0 - 0.2:.2f}" font-size="1.1" font-weight="bold" fill="#1d2329">{ref}</text>')
            for pad in fp.Pads():
                if pad.GetNumber().isdigit():
                    x, y = g.xy(pad.GetPosition())
                    L.append(f'<text x="{X(x):.3f}" y="{y + 0.9:.3f}" font-size="0.42" fill="#1d2329" transform="rotate(90 {X(x):.3f} {y + 0.9:.3f})">'
                             f'{pad.GetNumber()} {pad.GetNetname().replace("LCD_", "")}</text>')
        else:
            L.append(f'<text x="{X(x1) + 0.05:.2f}" y="{y0 - 0.12:.2f}" font-size="0.55" fill="#1d2329">{ref}</text>')
    L.append('</svg>')
    out = os.path.join(HERE, "plans", "7_pcb_route.svg")
    open(out, "w").write("\n".join(L) + "\n")
    return out


def render_3d():
    """Rendus 3D par KiCad (kicad-cli pcb render) dans plans/ : dos, face avant, vue en perspective du dos."""
    out = []
    for name, args in (("pcb_3d_dos.png", ["--side", "bottom", "--zoom", "0.95"]),
                       ("pcb_3d_face.png", ["--side", "top", "--zoom", "0.95"]),
                       ("pcb_3d_perspective.png", ["--side", "bottom", "--perspective", "--rotate", "-38,0,-22", "--zoom", "0.9"]),
                       ("pcb_3d_fpc.png", ["--side", "bottom", "--perspective", "--rotate", "-60,0,-20", "--zoom", "2.6",
                                           "--pivot", "0,-2.3,0"])):
        f = os.path.join(HERE, "plans", name)
        r = subprocess.run([KICAD_CLI, "pcb", "render", "--quality", "high", "--background", "opaque", "-w", "2400", "-h", "1700",
                            *args, "-o", f, PCB_FILE], capture_output=True, text=True)
        if r.returncode == 0 and os.path.exists(f):
            out.append(f)
    return out


def write_schema_svg():
    """plans/8_schema.svg : schéma exporté par KiCad (cartouche compris)."""
    tmp = tempfile.mkdtemp(prefix="sch_svg_")
    try:
        r = subprocess.run([KICAD_CLI, "sch", "export", "svg", "-o", tmp, os.path.join(OUT, PRJ + ".kicad_sch")],
                           capture_output=True, text=True)
        svgs = [f for f in os.listdir(tmp) if f.endswith(".svg")]
        if r.returncode != 0 or not svgs:
            raise RuntimeError("export SVG du schéma : " + r.stdout[-600:] + r.stderr[-600:])
        out = os.path.join(HERE, "plans", "8_schema.svg")
        shutil.copy(os.path.join(tmp, svgs[0]), out)
        return out
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


def _arc_cmd(p0, pm, p1):
    """Arc SVG passant par p0, pm, p1 (coordonnées déjà transformées) : commande « A » depuis p0."""
    (ax, ay), (bx, by), (cx, cy) = p0, pm, p1
    d = 2 * (ax * (by - cy) + bx * (cy - ay) + cx * (ay - by))
    ux = ((ax * ax + ay * ay) * (by - cy) + (bx * bx + by * by) * (cy - ay) + (cx * cx + cy * cy) * (ay - by)) / d
    uy = ((ax * ax + ay * ay) * (cx - bx) + (bx * bx + by * by) * (ax - cx) + (cx * cx + cy * cy) * (bx - ax)) / d
    r = math.hypot(ax - ux, ay - uy)
    sweep = 1 if (bx - ax) * (cy - ay) - (by - ay) * (cx - ax) > 0 else 0
    return f"A {r:.4f} {r:.4f} 0 0 {sweep} {cx:.4f} {cy:.4f}"


def _segs_path(segs, T):
    """Contour gen_plans (M/L/A) -> attribut d d'un chemin SVG, après la transformation T(x, y)."""
    out, cur = [], None
    for s in segs:
        if s[0] == 'M':
            cur = T(s[1], s[2]); out.append(f"M {cur[0]:.4f} {cur[1]:.4f}")
        elif s[0] == 'L':
            cur = T(s[1], s[2]); out.append(f"L {cur[0]:.4f} {cur[1]:.4f}")
        else:
            pm, p1 = T(s[1], s[2]), T(s[3], s[4])
            out.append(_arc_cmd(cur, pm, p1)); cur = p1
    return " ".join(out) + " Z"


def write_controle_1_1():
    """plans/controle_1-1.svg et .pdf : planche A4 à l'échelle 1, à imprimer à 100 % pour contrôler l'écran, son FPC,
    le PCB et le gabarit pièces en main. Vue de face (écran posé face visible, FPC déplié) et vue de dos (FPC replié)."""
    pcbnew = pcbnew_mod()
    b = pcbnew.LoadBoard(PCB_FILE)
    g = Geo(b)
    P, W, H, G = gp.P, gp.W0, gp.H0, gp.G
    X1, Y1 = 22.0, 52.0                     # vue de face : coin haut-gauche du logement sur la feuille
    X2, Y2 = 22.0, 132.0                    # vue de dos
    F = lambda x, y: (X1 + x, Y1 + y)
    D = lambda x, y: (X2 + (W - x), Y2 + y)   # vue de dos : miroir gauche/droite
    L = ['<svg xmlns="http://www.w3.org/2000/svg" width="210mm" height="297mm" viewBox="0 0 210 297" '
         'font-family="Helvetica,Arial,sans-serif">', '<rect width="210" height="297" fill="#fff"/>',
         '<style>.t{font-size:2.2px;fill:#1d2329}.s{font-size:1.5px;fill:#3c464f}.h{font-size:3.6px;font-weight:bold;fill:#1d2329}'
         '.k{font-size:2.6px;font-weight:bold;fill:#1d2329}.r{font-size:1.6px;fill:#c0262d;font-weight:bold}</style>']
    def rect(T, r, st, extra=""):
        (a, c), (e, f_) = T(r[0], r[1]), T(r[2], r[3])
        L.append(f'<rect x="{min(a, e):.4f}" y="{min(c, f_):.4f}" width="{abs(e - a):.4f}" height="{abs(f_ - c):.4f}" {st} {extra}/>')
    def line(T, a, c, st):
        (x0, y0), (x1, y1) = T(*a), T(*c)
        L.append(f'<line x1="{x0:.4f}" y1="{y0:.4f}" x2="{x1:.4f}" y2="{y1:.4f}" {st}/>')
    def poly(T, pts, st):
        L.append('<polygon points="%s" %s/>' % (" ".join("%.4f,%.4f" % T(*p) for p in pts), st))
    def text(T, x, y, t, cls="s", anchor="start", dx=0.0):
        px, py = T(x, y)
        L.append(f'<text x="{px + dx:.3f}" y="{py:.3f}" class="{cls}" text-anchor="{anchor}">{t}</text>')
    thin = 'fill="none" stroke="#1d2329" stroke-width="0.12"'
    dash = lambda col, w=0.15: f'fill="none" stroke="{col}" stroke-width="{w}" stroke-dasharray="0.8 0.5"'
    full = lambda col, w=0.18: f'fill="none" stroke="{col}" stroke-width="{w}"'
    BLEU, VERT, ORANGE, ROUGE, BRUN, GRIS = "#1f6fc0", "#1b8a36", "#d9820f", "#c0262d", "#8a4b20", "#8a929a"
    # en-tête
    L.append(f'<text x="14" y="16" class="h">Contrôle à l\'échelle 1 — adaptateur LS027B7DH01 v{REV} — {gp.MARK_DATE}</text>')
    L.append('<text x="14" y="21.5" class="t">Imprimer à 100 % (taille réelle), sans « ajuster à la page ». Vérifier d\'abord les '
             'règles : 100 mm et 50 mm exactement.</text>')
    L.append('<text x="14" y="25.5" class="t">Vue de face : poser l\'écran Sharp face visible sur le contour bleu, FPC déplié vers le '
             'bas ; poser le gabarit sur le contour pointillé.</text>')
    L.append('<text x="14" y="29.5" class="t">Vue de dos : poser le PCB nu, composants vers soi ; le FPC replié doit arriver à la '
             'bouche de J2 (trait rouge) et s\'y engager de 3,0.</text>')
    # règles
    def ruler(x0, y0, n, vertical=False):
        for i in range(n + 1):
            l = 3.0 if i % 10 == 0 else (2.0 if i % 5 == 0 else 1.2)
            if vertical:
                L.append(f'<line x1="{x0}" y1="{y0 + i}" x2="{x0 + l}" y2="{y0 + i}" stroke="#1d2329" stroke-width="0.1"/>')
                if i % 10 == 0:
                    L.append(f'<text x="{x0 + 3.6}" y="{y0 + i + 0.6}" class="s">{i}</text>')
            else:
                L.append(f'<line x1="{x0 + i}" y1="{y0}" x2="{x0 + i}" y2="{y0 - l}" stroke="#1d2329" stroke-width="0.1"/>')
                if i % 10 == 0:
                    L.append(f'<text x="{x0 + i}" y="{y0 - 3.6}" class="s" text-anchor="middle">{i}</text>')
        if vertical:
            L.append(f'<line x1="{x0}" y1="{y0}" x2="{x0}" y2="{y0 + n}" stroke="#1d2329" stroke-width="0.12"/>')
        else:
            L.append(f'<line x1="{x0}" y1="{y0}" x2="{x0 + n}" y2="{y0}" stroke="#1d2329" stroke-width="0.12"/>')
    ruler(14, 40, 100)
    ruler(192, 52, 50, vertical=True)
    L.append('<text x="118" y="40.6" class="s">mm (100)</text>')

    # ---------------- vue de face
    L.append(f'<text x="{X1}" y="{Y1 - 7.5}" class="k">Vue de face (côté verre)</text>')
    rect(F, (gp.JIG[0], gp.JIG[1], gp.JIG[2], gp.JIG[3]), dash("#9a7b3c", 0.12))
    rect(F, gp.JIG_OPEN, dash("#9a7b3c", 0.12))
    text(F, gp.JIG[2] + 1.0, gp.JIG[1] + 1.5, "gabarit (contour,", "s"); text(F, gp.JIG[2] + 1.0, gp.JIG[1] + 3.3, "ouverture)", "s")
    rect(F, (0, 0, W, H), thin)
    text(F, W + 1.0, H - 0.3, "logement 64 × 47,3", "s")
    L.append(f'<path d="{_segs_path(gp.pcb_outline(), F)}" {full("#1d2329", 0.22)}/>')
    rect(F, gp.WIN, dash(GRIS, 0.12)); text(F, gp.WIN[0] + 0.6, gp.WIN[3] + 1.9, "fenêtre de la coque 56 × 36,5", "s")
    rect(F, G, full(BLEU, 0.25)); text(F, G[0] + 0.6, G[3] - 1.0, "verre Sharp 62,8 × 42,82", "s")
    rect(F, gp.AA, dash(VERT, 0.15)); text(F, gp.AA[0] + 0.6, gp.AA[3] - 1.0, "zone active 58,8 × 35,28", "s")
    # FPC déplié, vu de face : zone de pliage (9,47 sur 6,06), biseau, queue 5,5, raidisseur 4 en bout
    xc, w2, t2 = gp.FPC_X, P["FPC_W"] / 2, P["FPC_TW"] / 2
    yb, ye = G[3] + P["FPC_BA"], G[3] + P["FPC_L"]
    poly(F, [(xc - w2, G[3]), (xc + w2, G[3]), (xc + w2, yb), (xc + t2, yb + 0.8), (xc + t2, ye), (xc - t2, ye),
             (xc - t2, yb + 0.8), (xc - w2, yb)], 'fill="#fbe6c8" stroke="#d9820f" stroke-width="0.18"')
    rect(F, (xc - t2, ye - P["FPC_STIF"], xc + t2, ye), 'fill="#f2c98d" stroke="none"')
    used = gp.FPC_LEN_USED_FIXED
    marks = [(P["FPC_BEND"], "pli 1 (0,8 du verre)"), (P["FPC_BEND"] + math.pi * gp.R / 2, ""),
             (used - math.pi * gp.R / 2, "pli 2"), (used, ""),
             (P["FPC_L"] - P["J2_INS"], f"bouche de J2 ({gp.f(P['FPC_L'] - P['J2_INS'])} du verre)")]
    for d, lab in marks:
        col = ROUGE if "J2" in lab else ORANGE
        line(F, (xc - w2 - 1.0, G[3] + d), (xc + w2 + 1.0, G[3] + d), full(col, 0.12))
        if lab:
            text(F, xc + w2 + 1.4, G[3] + d + 0.5, lab, "s")
    line(F, (xc - t2 - 1.5, ye), (xc + t2 + 1.5, ye), full(ROUGE, 0.2))
    text(F, xc + t2 + 2.0, ye + 0.5, f"bout du FPC : {gp.f(P['FPC_L'])} du verre (lu à l'échelle, À MESURER)", "r")
    text(F, xc - t2 - 0.6, ye - 1.2, "raidisseur 4", "s", "end")
    text(F, gp.j2_pad_x(1), ye + 2.2, "borne 1", "s", "middle")
    text(F, gp.j2_pad_x(10), ye + 2.2, "10", "s", "middle")

    # ---------------- vue de dos
    L.append(f'<text x="{X2}" y="{Y2 - 3.0}" class="k">Vue de dos (côté composants)</text>')
    rect(D, (0, 0, W, H), thin)
    L.append(f'<path d="{_segs_path(gp.pcb_outline(), D)}" fill="#f3f6f1" stroke="#1d2329" stroke-width="0.22"/>')
    rect(D, G, dash(BLEU, 0.15)); text(D, G[2] - 0.6, G[1] + 1.9, "verre (devant le PCB)", "s")
    for d in b.GetDrawings():                                           # logo et marquage (polygones de B.SilkS)
        if d.GetLayer() == pcbnew.B_SilkS and d.GetClass() == "PCB_SHAPE" and d.GetShape() == pcbnew.SHAPE_T_POLY:
            pts = [g.xy(pcbnew.VECTOR2I(p.x, p.y)) for p in d.GetPolyShape().Outline(0).CPoints()]
            poly(D, pts, 'fill="#c9ced3" stroke="none"')
    for t in b.GetTracks():
        if t.GetClass() != "PCB_VIA" and t.GetLayer() == pcbnew.B_Cu:
            line(D, g.xy(t.GetStart()), g.xy(t.GetEnd()),
                 f'stroke="#9cc0ea" stroke-width="{pcbnew.ToMM(t.GetWidth()):.2f}" stroke-linecap="round"')
    for fp in comp_fps(b):
        bb = fp.GetCourtyard(pcbnew.B_CrtYd).BBox()
        x0, y0 = g.xy(pcbnew.VECTOR2I(bb.GetLeft(), bb.GetTop())); x1, y1 = g.xy(pcbnew.VECTOR2I(bb.GetRight(), bb.GetBottom()))
        rect(D, (x0, y0, x1, y1), full("#5b6670" if fp.GetReference() in ("J1", "J2") else GRIS, 0.1))
        for pad in fp.Pads():
            a0, c0, a1, c1 = g.box(pad)
            rect(D, (a0, c0, a1, c1), 'fill="#5b6670" stroke="none"')
        if fp.GetReference() in ("J1", "J2"):
            text(D, x1, y0 - 0.35, fp.GetReference(), "t")
    for t in b.GetTracks():
        if t.GetClass() == "PCB_VIA":
            x, y = D(*g.xy(t.GetPosition()))
            L.append(f'<circle cx="{x:.3f}" cy="{y:.3f}" r="{VIA_D / 2}" fill="none" stroke="{GRIS}" stroke-width="0.08"/>')
    # FPC replié sur le dos : partie large, biseau, queue jusqu'au bout dans J2 ; raidisseur hachuré
    y2 = gp.y_v - gp.R                                         # fin du pli 2, sur le dos du PCB
    yw = y2 - (P["FPC_BA"] - used)
    st_fpc = 'fill="#fbe6c8" fill-opacity="0.75" stroke="#d9820f" stroke-width="0.2"'
    poly(D, [(xc - w2, gp.y_v + gp.tF / 2), (xc + w2, gp.y_v + gp.tF / 2), (xc + w2, yw), (xc + t2, yw - 0.8),
             (xc + t2, gp.y_tail_end), (xc - t2, gp.y_tail_end), (xc - t2, yw - 0.8), (xc - w2, yw)], st_fpc)
    rect(D, (xc - t2, gp.y_tail_end, xc + t2, gp.y_tail_end + P["FPC_STIF"]), 'fill="#f2c98d" fill-opacity="0.8" stroke="none"')
    line(D, (gp.J2[0] - 1.0, gp.J2_ENTRY), (gp.J2[2] + 1.0, gp.J2_ENTRY), full(ROUGE, 0.25))
    text(D, gp.J2[0] - 1.4, gp.J2_ENTRY + 0.5, f"bouche J2 (y = {gp.f(gp.J2_ENTRY)})", "r")
    text(D, gp.j2_pad_x(1), gp.J2_ENTRY + 2.2, "1", "s", "middle")
    text(D, xc + w2 + 0.8, y2 - 0.6, "FPC replié", "s", "end")
    # nappe 7 c. : engagée dans J1, couchée jusqu'au coude
    nx0, nx1 = gp.NAP_XF - P["NAP_W"] / 2, gp.NAP_XF + P["NAP_W"] / 2
    rect(D, (nx0, gp.J1_ENTRY - P["J1_INS"], nx1, P["NAP_Y"]), 'fill="#e7c4ad" fill-opacity="0.6" stroke="#8a4b20" stroke-width="0.18"')
    line(D, (gp.J1[0] - 1.0, gp.J1_ENTRY), (gp.J1[2] + 1.0, gp.J1_ENTRY), full(ROUGE, 0.25))
    text(D, nx0 - 0.8, gp.J1_ENTRY + 2.2, f"bouche J1 (y = {gp.f(gp.J1_ENTRY)})", "r")
    text(D, gp.NAP_XF, P["NAP_Y"] - 1.0, "nappe 7 c. → coude", "s", "middle")
    text(D, gp.j1_pad_x(1), gp.J1_ENTRY + 4.2, "1", "s", "middle")
    # légende
    yl = 200.0
    leg = [(BLEU, "verre Sharp (62,8 × 42,82)"), (VERT, "zone active"), (ORANGE, "FPC Sharp, raidisseur foncé"),
           (ROUGE, "bouches des connecteurs, bout du FPC"), (BRUN, "nappe 7 c."), ("#9a7b3c", "gabarit de collage"),
           (GRIS, "fenêtre de la coque, composants, vias")]
    for i, (col, lab) in enumerate(leg):
        x = 14 + (i % 2) * 92; y = yl + (i // 2) * 4.2
        L.append(f'<rect x="{x}" y="{y - 2}" width="5" height="2.2" fill="{col}"/>')
        L.append(f'<text x="{x + 6.5}" y="{y}" class="t">{lab}</text>')
    notes = [f"Cotes de la spec Sharp LCP-2110015A (figure 8-1). Longueur du FPC ({gp.f(P['FPC_L'])}) et engagement dans J2 "
             f"({gp.f(P['J2_INS'])}) : hypothèses.",
             "Si le FPC réel est plus court, la bouche de J2 devra remonter d'autant ; plus long, le FPC fera un léger ventre.",
             f"Plis : rayon {gp.f(gp.R)} (intérieur {gp.f(gp.R - gp.tF / 2)}, spec ≥ 0,45), dans la zone 0,8–6,0 du verre. "
             "Encoche du PCB : 10,47 de large, fond à 0,4 sous le verre.",
             "J2 Hirose FH34SRJ-10S-0.5SH(50), double contact, FPC 0,3 × 5,5 ; J1 Molex 200528-0070, contacts dessous."]
    for i, n in enumerate(notes):
        L.append(f'<text x="14" y="{219 + i * 4.0}" class="s">{n}</text>')
    L.append(f'<text x="14" y="240" class="s">Généré par gen_kicad.py depuis {PRJ}.kicad_pcb et gen_plans.py.</text>')
    L.append('</svg>')
    svg = os.path.join(HERE, "plans", "controle_1-1.svg")
    open(svg, "w").write("\n".join(L) + "\n")
    pdf = os.path.join(HERE, "plans", "controle_1-1.pdf")
    subprocess.run(["rsvg-convert", "-f", "pdf", "-o", pdf, svg], check=True)
    return pdf


REV = "0.3"
LOGO_X, LOGO_Y, LOGO_H = 32.0, 8.0, 6.0      # logo Electro Créa au dos (vue de face), centre et hauteur
REF_AT = {"J1": (55.0, 18.6), "J2": (37.6, 36.4)}          # repères J1/J2 en sérigraphie, hors des pastilles
SILK = [(26.7, 35.3, "+5V"), (23.5, 35.3, "GND"), (51.0, 15.3, "1"), (41.9, 14.5, "7")]   # points de test, contacts 1 et 7 de J1
FR_VIA_COST = 200          # Freerouting : coût d'un via (50 par défaut) -> peu de changements de face
FR_FRONT_COST = 2.5        # coût relatif d'une piste sur la face avant (plan de masse à garder le plus plein possible)


# ---------------------------------------------------------------- dossier de fabrication JLCPCB
JLC_DIR = os.path.join(HERE, "jlcpcb")
# Écart entre l'angle 0 de KiCad et celui des bobines JLCPCB, par empreinte (degrés). Aperçu de placement du 06/12/2026 :
# aucun écart pour J1, J2 et U1 (broche 1 du modèle JLCPCB du côté de celle de l'empreinte) ; passifs non polarisés.
JLC_ROT = {}
# Empreintes dont l'origine est loin du corps : le placement donne le centre de leurs pastilles. Relevé sur l'aperçu
# JLCPCB du 06/12/2026 : avec l'origine, le modèle de J2 était décalé de 1,65 mm vers les contacts, celui de J1 de 0,5 mm.
JLC_PAD_CENTER = {"Hirose_FH34SRJ-10S-0.5SH_1x10-1MP_P0.50mm_Horizontal", "Molex_200528-0070_1x07-1MP_P1.00mm_Horizontal"}


def write_jlc():
    """Gerbers, perçages, nomenclature (BOM) et placement (CPL) au format JLCPCB, d'après le PCB existant (non modifié)."""
    import csv, re, zipfile
    pcbnew = pcbnew_mod()
    shutil.rmtree(JLC_DIR, ignore_errors=True)
    gdir = os.path.join(JLC_DIR, "gerbers")
    os.makedirs(gdir)
    run = lambda *a: subprocess.run(["kicad-cli", "pcb", "export", *a, PCB_FILE], check=True, capture_output=True)
    run("gerbers", "-o", gdir + "/", "--no-x2", "--subtract-soldermask",
        "--layers", "F.Cu,B.Cu,F.Paste,B.Paste,F.SilkS,B.SilkS,F.Mask,B.Mask,Edge.Cuts")
    run("drill", "-o", gdir + "/", "--format", "excellon", "--drill-origin", "absolute", "--excellon-units", "mm",
        "--excellon-zeros-format", "decimal", "--excellon-separate-th")
    for f in os.listdir(gdir):
        if f.endswith(".gbrjob"):
            os.remove(os.path.join(gdir, f))
    with zipfile.ZipFile(os.path.join(JLC_DIR, PRJ + "_gerbers.zip"), "w", zipfile.ZIP_DEFLATED) as z:
        for f in sorted(os.listdir(gdir)):
            z.write(os.path.join(gdir, f), f)
    b = pcbnew.LoadBoard(PCB_FILE)
    M = pcbnew.ToMM
    key = lambda f: (re.sub(r"\d", "", f.GetReference()), int(re.sub(r"\D", "", f.GetReference()) or 0))
    groups, cpl, posees = {}, [], set()
    for fp in sorted(b.GetFootprints(), key=key):
        ref = fp.GetReference()
        if fp.IsDNP() or fp.IsExcludedFromPosFiles() or fp.IsExcludedFromBOM():
            continue
        lcsc = LCSC.get(ref)
        assert lcsc, f"{ref} monté mais sans référence LCSC"
        assert fp.IsFlipped(), f"{ref} : tous les composants sont au dos"
        posees.add(ref)
        name = str(fp.GetFPID().GetLibItemName())
        groups.setdefault((fp.GetValue(), name, lcsc), []).append(ref)
        # face du dessous : JLCPCB compte l'angle carte retournée, la correction de boîtier change de signe
        rot = (180 - fp.GetOrientationDegrees() - JLC_ROT.get(name, 0)) % 360
        pos = fp.GetPosition()
        if name in JLC_PAD_CENTER:          # origine de l'empreinte loin du corps : centre des pastilles
            bb = None
            for pad in fp.Pads():
                pb = pad.GetBoundingBox()
                if bb is None:
                    bb = pb
                else:
                    bb.Merge(pb)
            pos = bb.GetCenter()
        cpl.append((ref, f"{M(pos.x):.3f}mm", f"{-M(pos.y):.3f}mm", "Bottom", f"{rot:g}"))
    assert posees == set(LCSC), f"LCSC sans composant monté : {set(LCSC) - posees}"
    with open(os.path.join(JLC_DIR, PRJ + "_bom.csv"), "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(["Comment", "Designator", "Footprint", "LCSC Part #"])
        for (value, name, lcsc), refs in groups.items():
            w.writerow([value, ",".join(refs), name, lcsc])
    with open(os.path.join(JLC_DIR, PRJ + "_cpl.csv"), "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(["Designator", "Mid X", "Mid Y", "Layer", "Rotation"])
        w.writerows(cpl)
    print(f"JLCPCB : {len(cpl)} composants au dos, {len(groups)} références -> {os.path.relpath(JLC_DIR, HERE)}/")
    return JLC_DIR


def main():
    force = "--force" in sys.argv
    if "--jlc" in sys.argv:                 # dossier de fabrication seul, d'après le PCB existant
        write_jlc()
        return
    if "--rendus" in sys.argv:              # sorties annexes seules, sur le PCB existant (ni régénération ni routage)
        write_models()
        print("vue d'ensemble :", os.path.relpath(write_overview(), HERE))
        print("schéma :", os.path.relpath(write_schema_svg(), HERE))
        print("contrôle 1:1 :", os.path.relpath(write_controle_1_1(), HERE))
        print("rendus 3D :", ", ".join(os.path.relpath(f, HERE) for f in render_3d()))
        return
    if os.path.exists(PCB_FILE) and not force:
        sys.exit(f"{OUT} existe déjà : rien n'est écrasé (le PCB y a peut-être été retouché). --force pour régénérer.")
    os.makedirs(OUT, exist_ok=True)
    write_models(); write_fp_lib(); write_lib(); write_sch(); write_pro()
    write_pcb(route="--sans-routage" not in sys.argv, scripted="--freerouting" not in sys.argv)
    v, u, par = drc()
    print(f"DRC : {len(v)} violation(s), {len(u)} liaison(s) non routée(s), {len(par)} écart(s) schéma/PCB")
    for it in v + u + par:
        pos = it.get("items", [{}])[0].get("pos", {})
        print(f"  [{it.get('severity', '?')}] {it.get('type', '?')} : {it.get('description', '')} "
              f"@ ({pos.get('x', 0) - gp.OX:.2f}, {pos.get('y', 0) - gp.OY:.2f}) "
              + " / ".join(i.get("description", "") for i in it.get("items", [])))
    print("vue d'ensemble :", os.path.relpath(write_overview(), HERE))
    print("schéma :", os.path.relpath(write_schema_svg(), HERE))
    print("contrôle 1:1 :", os.path.relpath(write_controle_1_1(), HERE))
    write_jlc()
    if "--sans-rendu" not in sys.argv:
        print("rendus 3D :", ", ".join(os.path.relpath(f, HERE) for f in render_3d()))


if __name__ == "__main__":
    main()
