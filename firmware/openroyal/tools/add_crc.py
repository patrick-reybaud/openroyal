#!/usr/bin/env python3
"""Range dans une image Intel HEX du firmware complet la somme de contrôle de son programme.

    add_crc.py image.hex debut                               MSP430F149
    add_crc.py image.hex --f2618 [flashmap.h] [--sans-vecteurs]  MSP430F2618

La somme est un CRC-16 (polynôme 0x1021, départ 0xFFFF : celui de app/store.c) ; un octet absent de l'image vaut
0xFF, comme dans la flash effacée. L'autotest de mise en marche (app/boot.c) refait le calcul et compare.

MSP430F149 : la somme couvre le programme, de `debut` (PROGRAM_START de app/platform.h, 0x3E00) à 0xFFDD, et elle est
écrite en 0xFFDE, juste avant les vecteurs d'interruption.

MSP430F2618 : l'application occupe deux zones (src/flashmap.h). Un descripteur de 8 octets est écrit en MAP_APP_INFO,
juste avant ses vecteurs :
    signature « OR » (0x524F), fin de la partie basse occupée, taille de la partie haute occupée, CRC-16
Le CRC couvre la partie basse occupée, la partie haute occupée, les 64 octets des vecteurs, puis les 6 premiers
octets du descripteur. Le chargeur ne démarre qu'une application qui porte la signature ; l'outil de flashage écrit
le dernier segment de la partie basse (descripteur et vecteurs) en dernier, après avoir vérifié tout le reste.
L'image est aussi contrôlée : rien hors des zones de l'application, et tous les vecteurs présents (le chargeur
relaie chaque interruption vers la table de l'application, une case vide enverrait le processeur n'importe où).
--sans-vecteurs lève ce dernier contrôle, pour l'image du banc de mesure, qui tourne sans interruption.
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

CRC_AT_F149 = 0xFFDE


def crc16(data, crc=0xFFFF):
    for byte in data:
        crc ^= byte << 8
        for _ in range(8):
            crc = ((crc << 1) ^ 0x1021 if crc & 0x8000 else crc << 1) & 0xFFFF
    return crc


def record(address, kind, payload):
    body = bytes([len(payload), address >> 8 & 0xFF, address & 0xFF, kind]) + bytes(payload)
    return ':%s%02X' % (body.hex().upper(), -sum(body) & 0xFF)


def read_hex(path):
    """{adresse: octet}, adresses sur 20 bits (enregistrements de type 02 et 04 suivis)."""
    memory, base = {}, 0
    for number, line in enumerate(open(path), 1):
        line = line.strip()
        if not line:
            continue
        raw = bytes.fromhex(line[1:])
        if line[0] != ':' or sum(raw) & 0xFF:
            sys.exit('%s ligne %d : enregistrement invalide' % (path, number))
        count, address, kind, payload = raw[0], raw[1] << 8 | raw[2], raw[3], raw[4:-1]
        if kind == 0:
            for offset in range(count):
                memory[base + address + offset] = payload[offset]
        elif kind == 4:
            base = (payload[0] << 8 | payload[1]) << 16
        elif kind == 2:
            base = (payload[0] << 8 | payload[1]) << 4
        elif kind == 1:
            break
    return memory


def write_hex(path, memory):
    """Image entière, par lignes de 16 octets alignées, avec un enregistrement de type 04 à chaque tranche de 64 Ko."""
    lines, upper = [], 0
    addresses = sorted(memory)
    index = 0
    while index < len(addresses):
        start = addresses[index]
        if start >> 16 != upper:
            upper = start >> 16
            lines.append(record(0, 4, [upper >> 8, upper & 0xFF]))
        row = [memory[start]]
        while (index + 1 < len(addresses) and addresses[index + 1] == start + len(row) and len(row) < 16
               and (start + len(row)) % 16 and (start + len(row)) >> 16 == upper):
            index += 1
            row.append(memory[addresses[index]])
        lines.append(record(start & 0xFFFF, 0, row))
        index += 1
    lines.append(':00000001FF')
    with open(path, 'w') as f:
        f.write('\n'.join(lines) + '\n')


def f149(path, start):
    lines = [line.strip() for line in open(path) if line.strip()]
    memory, kept = {}, []
    for line in lines:
        raw = bytes.fromhex(line[1:])
        assert line[0] == ':' and sum(raw) & 0xFF == 0, 'ligne invalide : ' + line
        count, address, kind = raw[0], raw[1] << 8 | raw[2], raw[3]
        if kind == 0:
            if address == CRC_AT_F149 and count == 2:
                continue  # somme d'un passage précédent : elle est recalculée
            for offset in range(count):
                memory[address + offset] = raw[4 + offset]
        elif kind in (2, 4):
            sys.exit('%s : adresses sur plus de 16 bits, image inattendue' % path)
        kept.append(line)
    if CRC_AT_F149 in memory or CRC_AT_F149 + 1 in memory:
        sys.exit('%s : le programme occupe 0x%04X, plus de place pour sa somme de contrôle' % (path, CRC_AT_F149))
    if min(memory) < start:
        sys.exit('%s : l\'image commence en 0x%04X, avant le début annoncé 0x%04X' % (path, min(memory), start))
    crc = crc16(bytes(memory.get(address, 0xFF) for address in range(start, CRC_AT_F149)))
    end = kept.index(':00000001FF')
    kept.insert(end, record(CRC_AT_F149, 0, [crc & 0xFF, crc >> 8]))
    with open(path, 'w') as f:
        f.write('\n'.join(kept) + '\n')
    print('somme de contrôle du programme (0x%04X-0x%04X) : 0x%04X, rangée en 0x%04X' % (start, CRC_AT_F149 - 1, crc, CRC_AT_F149))


def describe(memory, m):
    """Descripteur de l'application (8 octets) pour l'image `memory`, et son étendue : (octets, fin basse, taille haute)."""
    info, vectors = m['MAP_APP_INFO'], m['MAP_APP_VECTORS']
    low = [a for a in memory if m['MAP_APP_LOW_START'] <= a < info]
    high = [a for a in memory if m['MAP_APP_HIGH_START'] <= a < m['MAP_STORE_START']]
    low_end = (max(low) + 2) & ~1 if low else m['MAP_APP_LOW_START']
    high_size = (max(high) + 2 - m['MAP_APP_HIGH_START']) & ~1 if high else 0
    head = bytes([m['MAP_APP_MAGIC'] & 0xFF, m['MAP_APP_MAGIC'] >> 8, low_end & 0xFF, low_end >> 8,
                  high_size & 0xFF, high_size >> 8])
    covered = (list(range(m['MAP_APP_LOW_START'], low_end))
               + list(range(m['MAP_APP_HIGH_START'], m['MAP_APP_HIGH_START'] + high_size))
               + list(range(vectors, vectors + 64)))
    crc = crc16(head, crc16(bytes(memory.get(address, 0xFF) for address in covered)))
    return head + bytes([crc & 0xFF, crc >> 8]), low_end, high_size


def f2618(path, map_path, need_vectors=True):
    from flashmap import load
    m = load(map_path)
    memory = read_hex(path)
    info, vectors = m['MAP_APP_INFO'], m['MAP_APP_VECTORS']
    for address in range(info, info + 8):  # descripteur d'un passage précédent : il est refait
        memory.pop(address, None)
    outside = [a for a in memory if not (m['MAP_APP_LOW_START'] <= a < m['MAP_BOOT_START']
                                         or m['MAP_APP_HIGH_START'] <= a < m['MAP_STORE_START'])]
    if outside:
        sys.exit('%s : %d octets hors des zones de l\'application (ex. 0x%05X)' % (path, len(outside), min(outside)))
    empty = [number for number in range(32)
             if memory.get(vectors + 2 * number, 0xFF) == 0xFF and memory.get(vectors + 2 * number + 1, 0xFF) == 0xFF]
    if empty and need_vectors:
        sys.exit('%s : vecteurs de l\'application absents (rangs %s) : chaque interruption doit avoir sa routine'
                 % (path, ', '.join(str(number) for number in empty)))
    entry = memory[vectors + 62] | memory[vectors + 63] << 8
    if not m['MAP_APP_LOW_START'] <= entry < info:
        sys.exit('%s : point d\'entrée 0x%04X hors de la partie basse de l\'application' % (path, entry))
    descriptor, low_end, high_size = describe(memory, m)
    for offset, byte in enumerate(descriptor):
        memory[info + offset] = byte
    write_hex(path, memory)
    low_room = info - m['MAP_APP_LOW_START']
    high_room = m['MAP_STORE_START'] - m['MAP_APP_HIGH_START']
    print('application : partie basse 0x%05X-0x%05X (%d octets sur %d), partie haute %d octets sur %d, entrée 0x%04X'
          % (m['MAP_APP_LOW_START'], low_end - 1, low_end - m['MAP_APP_LOW_START'], low_room, high_size, high_room, entry))
    print('somme de contrôle : 0x%04X, descripteur rangé en 0x%05X' % (descriptor[6] | descriptor[7] << 8, info))


def main():
    if len(sys.argv) >= 3 and sys.argv[2] == '--f2618':
        rest = [argument for argument in sys.argv[3:] if argument != '--sans-vecteurs']
        f2618(sys.argv[1], rest[0] if rest else None, need_vectors='--sans-vecteurs' not in sys.argv)
    elif len(sys.argv) == 3:
        f149(sys.argv[1], int(sys.argv[2], 16))
    else:
        sys.exit(__doc__)


if __name__ == '__main__':
    main()
