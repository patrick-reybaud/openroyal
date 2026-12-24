#!/usr/bin/env python3
"""Partage de la mémoire du MSP430F2618, lu dans src/flashmap.h : la seule définition de ces adresses.

    from flashmap import load
    m = load()            # {'MAP_APP_LOW_START': 0x3100, ...}

En ligne de commande, affiche la carte :  python3 flashmap.py [chemin/flashmap.h]
"""
import os
import re
import sys

DEFAULT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'src', 'flashmap.h')


def load(path=None):
    """Valeurs de tous les `#define NOM 0x...` du fichier, et MAP_APP_ENTRY qui s'en déduit."""
    values = {}
    for line in open(path or DEFAULT, encoding='utf-8'):
        match = re.match(r'#define\s+(\w+)\s+(0x[0-9A-Fa-f]+)\b', line)
        if match:
            values[match.group(1)] = int(match.group(2), 16)
    needed = ('MAP_RAM_START', 'MAP_RAM_END', 'MAP_APP_LOW_START', 'MAP_APP_INFO', 'MAP_APP_VECTORS', 'MAP_BOOT_START',
              'MAP_APP_HIGH_START', 'MAP_STORE_START', 'MAP_FLASH_END', 'MAP_SEGMENT', 'MAP_APP_MAGIC', 'MAP_BOOT_REQUEST')
    missing = [name for name in needed if name not in values]
    if missing:
        raise SystemExit('%s : valeurs absentes : %s' % (path or DEFAULT, ', '.join(missing)))
    values['MAP_APP_ENTRY'] = values['MAP_APP_VECTORS'] + 62
    if not (values['MAP_APP_LOW_START'] < values['MAP_APP_INFO'] < values['MAP_APP_VECTORS'] < values['MAP_BOOT_START']
            <= 0xFFC0 < values['MAP_APP_HIGH_START'] < values['MAP_STORE_START'] < values['MAP_FLASH_END']):
        raise SystemExit('%s : adresses dans le désordre' % (path or DEFAULT))
    if values['MAP_APP_VECTORS'] + 64 != values['MAP_BOOT_START'] or values['MAP_APP_INFO'] + 8 != values['MAP_APP_VECTORS']:
        raise SystemExit('%s : le descripteur et les vecteurs de l\'application doivent précéder le chargeur' % (path or DEFAULT))
    for name in ('MAP_BOOT_START', 'MAP_APP_HIGH_START', 'MAP_STORE_START', 'MAP_FLASH_END'):
        if values[name] % values['MAP_SEGMENT']:
            raise SystemExit('%s : %s n\'est pas une limite de segment' % (path or DEFAULT, name))
    return values


def app_ranges(m):
    """Plages que l'application peut occuper : [(début, fin exclue), ...]."""
    return [(m['MAP_APP_LOW_START'], m['MAP_BOOT_START']), (m['MAP_APP_HIGH_START'], m['MAP_STORE_START'])]


def store_range(m):
    return (m['MAP_STORE_START'], m['MAP_FLASH_END'])


def boot_range(m):
    return (m['MAP_BOOT_START'], 0x10000)


if __name__ == '__main__':
    m = load(sys.argv[1] if len(sys.argv) > 1 else None)
    for name, (lo, hi) in (('application, partie basse', (m['MAP_APP_LOW_START'], m['MAP_BOOT_START'])),
                           ('chargeur', boot_range(m)),
                           ('application, partie haute', (m['MAP_APP_HIGH_START'], m['MAP_STORE_START'])),
                           ('réglages et modèles', store_range(m))):
        print('0x%05X-0x%05X  %6d octets  %s' % (lo, hi - 1, hi - lo, name))
