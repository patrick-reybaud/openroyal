#!/usr/bin/env python3
"""Réglages et modèles d'OpenRoyal : les lire dans une sauvegarde, les porter d'une radio à l'autre.

    openroyal_store.py list sauvegarde.hex|.bin
        liste les enregistrements valables (réglages, mixages, modèles) d'une sauvegarde ou d'une image

    openroyal_store.py migrate sauvegarde.hex|.bin -o memoires.hex
        fabrique l'image de la zone des réglages et modèles du MSP430F2618 (0x1A000-0x1FFFF) à partir d'une
        sauvegarde, quelle que soit la radio dont elle vient : MSP430F149 (zone 0x1200-0x3DFF) ou MSP430F2618.
        C'est ainsi que les mémoires passent de l'ancien microcontrôleur au nouveau.

Un enregistrement occupe un segment de 512 octets et ne dépend pas de sa place (firmware/openroyal/app/store.c) :
signature « EO », version, type, numéro, séquence, longueur, données, CRC-16. Seule la version la plus récente de
chaque enregistrement est reprise ; les segments au rebut ou incomplets sont laissés de côté. Rien n'est converti :
les données sont copiées telles quelles, avec leur CRC d'origine.

Formats acceptés : Intel HEX, ou binaire brut commençant en 0x1000 (61 440 octets pour un MSP430F149, 126 976 pour un
MSP430F2618), tels que les écrit tools/msp430_bmp.py.
"""
import argparse
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', 'firmware', 'openroyal', 'tools'))
from add_crc import crc16, read_hex, write_hex  # noqa: E402
from flashmap import load as load_map  # noqa: E402

SEGMENT = 512
HEADER = 10
PAYLOAD_MAX = 500
KINDS = {1: 'réglages', 2: 'mixages', 3: 'modèle'}


def load_image(path):
    """{adresse: octet} d'une sauvegarde en HEX ou en binaire brut."""
    if path.lower().endswith('.hex'):
        return read_hex(path)
    data = open(path, 'rb').read()
    if len(data) not in (0xF000, 0x1F000):
        sys.exit('%s : %d octets ; un binaire brut fait 61 440 octets (MSP430F149, 0x1000-0xFFFF) ou 126 976 '
                 '(MSP430F2618, 0x1000-0x1FFFF)' % (path, len(data)))
    return {0x1000 + offset: byte for offset, byte in enumerate(data)}


def records(memory):
    """Enregistrements valables de l'image : [(adresse, type, numéro, séquence, segment de 512 octets), ...]."""
    found = []
    for address in sorted({a & ~(SEGMENT - 1) for a in memory}):
        segment = bytes(memory.get(address + offset, 0xFF) for offset in range(SEGMENT))
        length = segment[8] | segment[9] << 8
        if segment[:3] != b'EO\x01' or length > PAYLOAD_MAX:
            continue
        if crc16(segment[:HEADER + length]) != segment[HEADER + length] | segment[HEADER + length + 1] << 8:
            continue
        found.append((address, segment[3], segment[4], segment[6] | segment[7] << 8, segment))
    return found


def latest(found):
    """La version la plus récente de chaque (type, numéro) : la séquence se compare sur 16 bits, comme store.c."""
    best = {}
    for record in found:
        key = record[1], record[2]
        if key not in best or (record[3] - best[key][3]) & 0xFFFF < 0x8000 and record[3] != best[key][3]:
            best[key] = record
    return [best[key] for key in sorted(best)]


def describe(record):
    address, kind, number, sequence, segment = record
    length = segment[8] | segment[9] << 8
    text = '0x%05X  %-9s' % (address, KINDS.get(kind, 'type %d' % kind))
    if kind == 3:
        name = segment[HEADER:HEADER + 16].decode('ascii', errors='replace').rstrip(' \0')
        text += ' mémoire %02d  « %s »' % (number + 1, name)
    return '%s  (%d octets, version %d)' % (text, length, sequence)


def cmd_list(args):
    found = records(load_image(args.file))
    if not found:
        print('aucun enregistrement OpenRoyal dans', args.file)
        return
    kept = {id(record) for record in latest(found)}
    for record in found:
        print(describe(record) + ('' if id(record) in kept else '  [remplacé par une version plus récente]'))


def cmd_migrate(args):
    m = load_map()
    start, end = m['MAP_STORE_START'], m['MAP_FLASH_END']
    kept = latest(records(load_image(args.file)))
    if not kept:
        sys.exit('%s : aucun enregistrement OpenRoyal, rien à porter' % args.file)
    if len(kept) * SEGMENT > end - start:
        sys.exit('%d enregistrements pour %d segments' % (len(kept), (end - start) // SEGMENT))
    if not any(record[1] == 1 for record in kept):
        print('ATTENTION : pas de réglages dans cette sauvegarde ; la radio prendra ses réglages d\'usine '
              '(étalonnage des manches à refaire)')
    memory = {}
    for index, record in enumerate(kept):
        segment = record[4]
        length = segment[8] | segment[9] << 8
        for offset in range(HEADER + length + 2):  # le reste du segment reste vierge
            memory[start + index * SEGMENT + offset] = segment[offset]
        print(describe(record), '->  0x%05X' % (start + index * SEGMENT))
    write_hex(args.output, memory)
    print('%s : %d enregistrements, zone 0x%05X-0x%05X (%d segments libres)'
          % (args.output, len(kept), start, end - 1, (end - start) // SEGMENT - len(kept)))


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = parser.add_subparsers(dest='command', required=True)
    s = sub.add_parser('list')
    s.add_argument('file')
    s.set_defaults(func=cmd_list)
    s = sub.add_parser('migrate')
    s.add_argument('file')
    s.add_argument('-o', '--output', required=True)
    s.set_defaults(func=cmd_migrate)
    args = parser.parse_args()
    args.func(args)


if __name__ == '__main__':
    main()
