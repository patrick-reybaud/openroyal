#!/usr/bin/env python3
"""Fabrique le script d'édition de liens de l'application pour le MSP430F2618, à partir de celui de TI.

    gen_ld.py msp430f2618.ld src/flashmap.h > app.ld

Le script de TI place un programme seul dans la puce. Ici l'application partage la flash avec le chargeur et les
données (src/flashmap.h) :
  - la partie basse (ROM) va de MAP_APP_LOW_START au descripteur de l'application ;
  - ses vecteurs d'interruption sont dans sa propre table, en MAP_APP_VECTORS, où le chargeur vient les lire ;
    le « vecteur de reset » de l'application en est le dernier mot : c'est son point d'entrée ;
  - la partie haute (HIROM) s'arrête au début des réglages et modèles ;
  - la RAM commence après les deux mots de la demande au chargeur ;
  - la signature du chargeur d'usine (BSLSIGNATURE) n'est pas à l'application.
Le reste du script de TI (sections, symboles des périphériques) est repris tel quel.
"""
import re
import sys

sys.path.insert(0, __import__('os').path.dirname(__import__('os').path.abspath(__file__)))
from flashmap import load


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    m = load(sys.argv[2])
    ram_start = m['MAP_BOOT_REQUEST'] + 4
    regions = {
        'RAM': (ram_start, m['MAP_RAM_END'] - ram_start),
        'ROM (rx)': (m['MAP_APP_LOW_START'], m['MAP_APP_INFO'] - m['MAP_APP_LOW_START']),
        'HIROM (rx)': (m['MAP_APP_HIGH_START'], m['MAP_STORE_START'] - m['MAP_APP_HIGH_START']),
        'RESETVEC': (m['MAP_APP_VECTORS'] + 62, 2),
    }
    for number in range(1, 32):
        regions['VECT%d' % number] = (m['MAP_APP_VECTORS'] + 2 * (number - 1), 2)
    done = set()
    out = []
    for line in open(sys.argv[1], encoding='utf-8'):
        if 'BSLSIGNATURE' in line or '.bslsignature' in line:
            continue
        match = re.match(r'(\s*)([A-Z0-9_]+(?: \(rx\))?)(\s*): ORIGIN = \S+, LENGTH = \S+', line)
        if match and match.group(2) in regions:
            origin, length = regions[match.group(2)]
            line = '%s%s%s: ORIGIN = 0x%05X, LENGTH = 0x%04X\n' % (match.group(1), match.group(2), match.group(3), origin, length)
            done.add(match.group(2))
        out.append(line)
    missing = set(regions) - done
    if missing:
        sys.exit('gen_ld.py : régions introuvables dans %s : %s' % (sys.argv[1], ', '.join(sorted(missing))))
    sys.stdout.write('/* Fabriqué par tools/gen_ld.py à partir du script de TI et de src/flashmap.h : ne pas modifier. */\n')
    sys.stdout.write(''.join(out))


if __name__ == '__main__':
    main()
