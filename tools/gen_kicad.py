#!/usr/bin/env python3
"""Génère le schéma KiCad « reconstitué » de la carte Royal evo 7 (MPX 4040370).

Le schéma est déduit du firmware (désassemblage ROYALpro 3.56), pas d'un relevé de la carte :
il sert de support aux contrôles de continuité. Chaque bloc porte son niveau de confiance.

usage: python3 tools/gen_kicad.py   ->  hardware/royal_evo7/royal_evo7.kicad_sch
"""
import os, uuid

OUT_DIR = os.path.join(os.path.dirname(__file__), '..', 'hardware', 'royal_evo7')
NS = uuid.UUID('6f0d7a52-0c1e-4f3b-9b57-4040370f1490')
_n = [0]


def uid(tag=''):
    _n[0] += 1
    return str(uuid.uuid5(NS, '%s-%d' % (tag, _n[0])))


ROOT = uid('root')
P = 2.54
FONT = '(effects (font (size 1.27 1.27)))'

# ---------------------------------------------------------------- MCU pins
# (numéro, nom de broche, net, commentaire)
MCU = [
    (1, 'DVCC', '+3V3_MCU'),
    (2, 'P6.3/A3', 'AN_STICK_V2'),
    (3, 'P6.4/A4', 'AN_SLIDER_2'),
    (4, 'P6.5/A5', 'AN_SLIDER_1'),
    (5, 'P6.6/A6', 'MUX_COM'),
    (6, 'P6.7/A7', 'I_SENSE'),
    (7, 'VREF+', 'VREF_1V5'),
    (8, 'XIN', 'XIN'),
    (9, 'XOUT/TCLK', 'XOUT'),
    (10, 'VeREF+', 'VEREF_P'),
    (11, 'VREF-/VeREF-', 'AN_EXTRA'),
    (12, 'P1.0', 'P1_0_NC'),
    (13, 'P1.1', 'P1_1_NC'),
    (14, 'P1.2', 'RC_SENSE'),
    (15, 'P1.3/TA2', 'TRAINER_IN'),
    (16, 'P1.4', 'PWR_SW_SENSE'),
    (17, 'P1.5', 'SLEEP_CTRL'),
    (18, 'P1.6/TA1', 'DIN_PPM_OUT'),
    (19, 'P1.7', 'P1_7_NC'),
    (20, 'P2.0', 'HF_EN'),
    (21, 'P2.1', 'VBAT_MEAS_EN_N'),
    (22, 'P2.2', 'LED'),
    (23, 'P2.3/TA1', 'HF_PPM'),
    (24, 'P2.4', 'ENC1_B'),
    (25, 'P2.5', 'ENC1_A'),
    (26, 'P2.6', 'ENC0_B'),
    (27, 'P2.7', 'ENC0_A'),
    (28, 'P3.0', 'LCD_A0'),
    (29, 'P3.1/SIMO0', 'LCD_SI'),
    (30, 'P3.2', 'LCD_CS'),
    (31, 'P3.3/UCLK0', 'LCD_SCL'),
    (32, 'P3.4/UTXD0', 'DIN_TXD'),
    (33, 'P3.5/URXD0', 'DIN_RXD_DET'),
    (34, 'P3.6/UTXD1', 'HF_TXD'),
    (35, 'P3.7/URXD1', 'HF_RXD'),
    (36, 'P4.0', 'P4_0_NC'),
    (37, 'P4.1', 'P4_1_NC'),
    (38, 'P4.2/TB2', 'BUZZER'),
    (39, 'P4.3', 'P4_3_NC'),
    (40, 'P4.4', 'P4_4_NC'),
    (41, 'P4.5', 'P4_5_NC'),
    (42, 'P4.6', 'P4_6_NC'),
    (43, 'P4.7', 'LCD_RES_PWR'),
    (44, 'P5.0', 'P5_0_NC'),
    (45, 'P5.1', 'P5_1_NC'),
    (46, 'P5.2', 'P5_2_NC'),
    (47, 'P5.3', 'P5_3_NC'),
    (48, 'P5.4', 'P5_4_NC'),
    (49, 'P5.5', 'MUX_A'),
    (50, 'P5.6', 'MUX_B'),
    (51, 'P5.7', 'MUX_C'),
    (52, 'XT2OUT', 'XT2OUT'),
    (53, 'XT2IN', 'XT2IN'),
    (54, 'TDO/TDI', 'JTAG_TDO'),
    (55, 'TDI/TCLK', 'JTAG_TDI'),
    (56, 'TMS', 'JTAG_TMS'),
    (57, 'TCK', 'JTAG_TCK'),
    (58, 'RST/NMI', 'JTAG_RST'),
    (59, 'P6.0/A0', 'AN_STICK_H2'),
    (60, 'P6.1/A1', 'AN_STICK_V1'),
    (61, 'P6.2/A2', 'AN_STICK_H1'),
    (62, 'AVSS', 'GND'),
    (63, 'DVSS', 'GND'),
    (64, 'AVCC', '+3V3_MCU'),
]

# ---------------------------------------------------------------- blocs périphériques
# nom lib, référence, valeur, [(num, nom, net)] gauche, [(...)] droite, note
BLOCKS = [
    ('LCD_ST7565', 'LCD1', 'LCD 132x64 (ST7565)', [
        ('1', 'SI', 'LCD_SI'), ('2', 'SCL', 'LCD_SCL'), ('3', 'A0', 'LCD_A0'),
        ('4', 'CS', 'LCD_CS'), ('5', 'RES/PWR', 'LCD_RES_PWR'), ('6', 'GND', 'GND')], [],
     'CONFIRME (code) : SPI ecriture seule,\nA0=0 commande / 1 donnee.\nA VERIFIER : polarite CS (haut pendant\nl\'envoi), role exact de P4.7 (reset/alim).\nNumeros de broches = logiques.'),
    ('MUX_8_1', 'U2', 'MUX analogique 8:1 (4051 ?)', [
        ('11', 'A', 'MUX_A'), ('10', 'B', 'MUX_B'), ('9', 'C', 'MUX_C'), ('3', 'COM', 'MUX_COM'),
        ('8', 'GND', 'GND')], [
        ('13', 'Y0', 'SW_LADDER_0'), ('14', 'Y1', 'SW_LADDER_1'), ('15', 'Y2', 'SW_LADDER_2'),
        ('12', 'Y3', 'SW_LADDER_3'), ('1', 'Y4', 'KEY_LADDER_A'), ('5', 'Y5', 'KEY_LADDER_B'),
        ('2', 'Y6', 'KEYPAD_LADDER'), ('4', 'Y7', 'VBAT_SW_DIV')],
     'CONFIRME (code) : 8 voies lues sur A6,\nadresse = P5.5(A) P5.6(B) P5.7(C).\nHYPOTHESE : boitier type 74HC4051\n(brochage 4051 indique).\nY0,Y2 : 2 inters 3 positions chacun\nY1,Y3 : 3 inters 2 positions + 1 touche\nY4,Y5 : touches digi-adjusteurs\nY6 : clavier (1 touche a la fois, 15 codes)\nY7 : tension batterie apres interrupteur'),
    ('ENCODER', 'ENC0', 'Digi-adjusteur 1', [
        ('1', 'A', 'ENC0_A'), ('2', 'B', 'ENC0_B'), ('3', 'COM', 'GND')], [],
     'CONFIRME (code) : quadrature sur P2.6/P2.7\n(interruptions). A VERIFIER : gauche/droite,\nA/B, commun a GND ou VCC.'),
    ('ENCODER', 'ENC1', 'Digi-adjusteur 2', [
        ('1', 'A', 'ENC1_A'), ('2', 'B', 'ENC1_B'), ('3', 'COM', 'GND')], [],
     'CONFIRME (code) : quadrature sur P2.4/P2.5.'),
    ('BUZZER', 'BZ1', 'Buzzer piezo', [('1', '+', 'BUZZER'), ('2', '-', 'GND')], [],
     'CONFIRME (code) : signal carre Timer B\n(TB2), frequence variable.\nA VERIFIER : transistor de commande.'),
    ('LED', 'D1', 'LED etat HF', [('1', 'A/K', 'LED'), ('2', 'K/A', 'GND')], [],
     'CONFIRME (code) : clignote avec la HF.\nA VERIFIER : polarite, resistance.'),
    ('XTAL', 'Y1', 'Quartz 8 MHz', [('1', '1', 'XT2IN'), ('2', '2', 'XT2OUT')], [],
     'CONFIRME (code) : XT2 = 8 MHz\n(bauds 19200/115200, PPM 0,5 us).'),
    ('CONN_HF', 'J1', 'Baie module HF', [
        ('1', 'HF_EN/DET', 'HF_EN'), ('2', 'PPM', 'HF_PPM'), ('3', 'TXD (radio->module)', 'HF_TXD'),
        ('4', 'RXD (module->radio)', 'HF_RXD'), ('5', '+BAT commute', 'VBAT_SW'), ('6', 'GND', 'GND')], [],
     'CONFIRME (code) : 4 signaux logiques.\nHF_EN : sortie (haut = HF active), relue\nen entree pour detecter le module.\nPPM (Timer A / TA1) OU serie 19200 puis\n115200 bauds selon le module.\nA RELEVER : numeros de broches reels.'),
    ('CONN_DIN', 'J2', 'Prise multifonction', [
        ('1', 'Signal sortie (PPM)', 'DIN_PPM_OUT'), ('2', 'Signal sortie (serie)', 'DIN_TXD'),
        ('3', 'Signal entree (ecolage)', 'TRAINER_IN'), ('4', 'Detection PC / RXD', 'DIN_RXD_DET'),
        ('5', '+BAT / charge', 'VBAT'), ('6', 'GND', 'GND')], [],
     'CONFIRME (code) : PPM sortie sur P1.6,\ntrame serie 38400 bauds sur P3.4,\ncapture ecolage sur P1.3, P3.5 lue au\ndemarrage (haut = PC connecte).\nHYPOTHESE : P1.6 et P3.4 rejoignent la\nmeme broche de la prise (resistances) ;\nidem P1.3 / P3.5. A VERIFIER.'),
    ('CONN_JTAG', 'J3', 'JTAG MSP430 (TI 14 br.)', [
        ('1', 'TDO', 'JTAG_TDO'), ('3', 'TDI', 'JTAG_TDI'), ('5', 'TMS', 'JTAG_TMS'),
        ('7', 'TCK', 'JTAG_TCK'), ('11', 'RST', 'JTAG_RST'), ('2', 'VCC', '+3V3_MCU'), ('9', 'GND', 'GND')], [],
     'Brochage du connecteur TI standard.\nA RELEVER : connecteur ou pastilles\nreellement presents sur la carte.'),
    ('STICKS', 'RV1', 'Manches + curseurs', [
        ('1', 'Manche horizontal 1', 'AN_STICK_H1'), ('2', 'Manche vertical 1', 'AN_STICK_V1'),
        ('3', 'Manche horizontal 2', 'AN_STICK_H2'), ('4', 'Manche vertical 2', 'AN_STICK_V2'),
        ('5', 'Curseur 1', 'AN_SLIDER_1'), ('6', 'Curseur 2', 'AN_SLIDER_2'),
        ('7', 'Entree analogique option', 'AN_EXTRA'), ('8', 'Mesure RC (option manche)', 'RC_SENSE')], [],
     'CONFIRME (code) : A2/A0 = axes horizontaux,\nA1/A3 = axes verticaux (table des modes 1-4),\nA5/A4 = curseurs.\nA VERIFIER : quel manche (gauche/droit),\ncablage du curseur des potentiometres.\nHYPOTHESES : broche 11 = entree analogique\nsupplementaire ; P1.2 = mesure par temps RC\n(touches de manche ?).'),
    ('POWER', 'PS1', 'Alimentation / batterie', [
        ('1', 'Detection inter M/A', 'PWR_SW_SENSE'), ('2', 'Validation mesure Vbat (actif bas)', 'VBAT_MEAS_EN_N'),
        ('3', 'Pont diviseur Vbat commute', 'VBAT_SW_DIV'), ('4', 'Mesure courant batterie', 'I_SENSE'),
        ('5', 'Commande veille', 'SLEEP_CTRL'), ('6', 'Ref. 1,5 V (condensateur)', 'VREF_1V5'),
        ('7', '+BAT permanent', 'VBAT'), ('8', '+BAT commute', 'VBAT_SW'), ('9', '+3V3 MCU', '+3V3_MCU'),
        ('10', 'GND', 'GND')], [],
     'CONFIRME (code) : le MSP430 reste alimente\nradio eteinte (comptage des mAh).\nP1.4 haut = interrupteur sur marche.\nA7 mesure avec la reference interne 1,5 V.\nHYPOTHESES : P2.1 bas = pont diviseur actif ;\nP1.5 haut en veille = coupure d\'une\nalimentation peripherique ; shunt + ampli\nsur A7. Composants a relever.'),
]


def q(s):
    return '"%s"' % s.replace('\\', '\\\\').replace('"', '\\"').replace('\n', '\\n')


def lib_symbol(name, left, right, width):
    rows = max(len(left), len(right), 1)
    h = (rows + 1) * P
    top = h / 2
    s = ['(symbol %s (pin_names (offset 1.016)) (exclude_from_sim no) (in_bom yes) (on_board yes)' % q('royal:' + name)]
    for prop, val, yy, hide in (('Reference', 'U', top + 2.54, False), ('Value', name, -top - 2.54, False),
                                ('Footprint', '', 0, True), ('Datasheet', '', 0, True), ('Description', '', 0, True)):
        s.append('(property %s %s (at 0 %.2f 0) (effects (font (size 1.27 1.27))%s))' % (q(prop), q(val), yy, ' (hide yes)' if hide else ''))
    s.append('(symbol %s (rectangle (start %.2f %.2f) (end %.2f %.2f) (stroke (width 0.254) (type default)) (fill (type background))))'
             % (q(name + '_0_1'), -width / 2, top, width / 2, -top))
    s.append('(symbol %s' % q(name + '_1_1'))
    pos = {}
    for side, pins in (('L', left), ('R', right)):
        for i, (num, pname, _net) in enumerate(pins):
            y = top - (i + 1) * P
            x = (-width / 2 - P) if side == 'L' else (width / 2 + P)
            ang = 0 if side == 'L' else 180
            s.append('(pin passive line (at %.2f %.2f %d) (length 2.54) (name %s %s) (number %s %s))'
                     % (x, y, ang, q(pname), FONT, q(str(num)), FONT))
            pos[str(num)] = (x, y, side)
    s.append('))')
    return '\n'.join(s), pos, h


def instance(name, ref, value, x, y, pos, nets, top):
    s = ['(symbol (lib_id %s) (at %.2f %.2f 0) (unit 1) (exclude_from_sim no) (in_bom yes) (on_board yes) (dnp no) (uuid %s)'
         % (q('royal:' + name), x, y, q(uid(ref)))]
    s.append('(property "Reference" %s (at %.2f %.2f 0) %s)' % (q(ref), x, y - top - 3.81, FONT))
    s.append('(property "Value" %s (at %.2f %.2f 0) %s)' % (q(value), x, y - top - 1.5, FONT))
    for prop in ('Footprint', 'Datasheet', 'Description'):
        s.append('(property %s "" (at %.2f %.2f 0) (effects (font (size 1.27 1.27)) (hide yes)))' % (q(prop), x, y))
    for num in pos:
        s.append('(pin %s (uuid %s))' % (q(num), q(uid(ref + num))))
    s.append('(instances (project "royal_evo7" (path %s (reference %s) (unit 1)))))' % (q('/' + ROOT), q(ref)))
    out = ['\n'.join(s)]
    for num, (px, py, side) in pos.items():
        net = nets[num]
        gx, gy = x + px, y - py
        ang, just = (180, 'right') if side == 'L' else (0, 'left')
        out.append('(global_label %s (shape bidirectional) (at %.2f %.2f %d) (effects (font (size 1.27 1.27)) (justify %s)) (uuid %s)'
                   ' (property "Intersheetrefs" "${INTERSHEET_REFS}" (at 0 0 0) (effects (font (size 1.27 1.27)) (hide yes))))'
                   % (q(net), gx, gy, ang, just, q(uid('gl'))))
    return '\n'.join(out)


def text(t, x, y, size=1.27):
    return ('(text %s (exclude_from_sim no) (at %.2f %.2f 0) (effects (font (size %.2f %.2f)) (justify left top)) (uuid %s))'
            % (q(t), x, y, size, size, q(uid('t'))))


def main():
    libs, body = [], []
    # --- MCU : broches 1..32 à gauche, 64..33 à droite (vue type DIP)
    left = [(n, nm, net) for n, nm, net in MCU[:32]]
    right = [(n, nm, net) for n, nm, net in reversed(MCU[32:])]
    lib, pos, h = lib_symbol('MSP430F149', left, right, 40.64)
    libs.append(lib)
    nets = {str(n): net for n, _nm, net in MCU}
    body.append(instance('MSP430F149', 'U1', 'MSP430F149 (LQFP-64)', 160.02, 149.86, pos, nets, h / 2))

    done = {'MSP430F149'}
    # colonnes de blocs : gauche et droite du MCU
    cols = [(55.88, 27.94), (275.59, 27.94), (372.11, 27.94)]
    col_y = [c[1] for c in cols]
    order = [0, 1, 2, 2, 2, 2, 2, 1, 0, 2, 0, 1]
    for (name, ref, value, l, r, note), ci in zip(BLOCKS, order):
        width = 45.72
        lib, pos, h = lib_symbol(name, l, r, width)
        if name not in done:
            libs.append(lib); done.add(name)
        x = cols[ci][0]
        y = col_y[ci] + h / 2 + 7.62
        y = round(y / 1.27) * 1.27
        nets = {str(n): net for n, _nm, net in l + r}
        body.append(instance(name, ref, value, x, y, pos, nets, h / 2))
        nlines = note.count('\n') + 1
        body.append(text(note, x - width / 2, y + h / 2 + 2.54))
        col_y[ci] = y + h / 2 + 2.54 + nlines * 2.2 + 7.62

    title = ('Royal evo 7 / ROYALpro 7 - carte MPX 4040370 - schema RECONSTITUE a partir du firmware\n'
             'Ce n\'est PAS un releve de la carte : seules les liaisons vers le MSP430 sont deduites du code (ROYALpro 3.56).\n'
             'Les composants passifs, regulateurs, transistors et numeros de broches des connecteurs restent a relever.\n'
             'Broches *_NC : sorties jamais pilotees par le firmware (probablement non connectees - a verifier).')
    body.append(text(title, 95.0, 13.0, 1.8))

    sch = ['(kicad_sch (version 20231120) (generator "eeschema") (generator_version "8.0") (uuid %s) (paper "A3")' % q(ROOT),
           '(title_block (title "Royal evo 7 - carte 4040370 (reconstitution)") (rev "0.1") (company "Workspace_Multiplex")'
           ' (comment 1 "Deduit du desassemblage RoyPro7_3v56FR.bin - a valider par controles de continuite"))',
           '(lib_symbols', '\n'.join(libs), ')', '\n'.join(body),
           '(sheet_instances (path "/" (page "1"))))']
    os.makedirs(OUT_DIR, exist_ok=True)
    with open(os.path.join(OUT_DIR, 'royal_evo7.kicad_sch'), 'w') as f:
        f.write('\n'.join(sch) + '\n')
    with open(os.path.join(OUT_DIR, 'royal_evo7.kicad_pro'), 'w') as f:
        f.write('{\n  "meta": {\n    "filename": "royal_evo7.kicad_pro",\n    "version": 1\n  }\n}\n')
    print('ok', len(MCU), 'broches MCU,', len(BLOCKS), 'blocs')


if __name__ == '__main__':
    main()
