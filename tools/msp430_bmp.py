#!/usr/bin/env python3
"""Dump / vérification / flashage d'un MSP430 via une sonde Black Magic dotée du pilote MSP430.

La sonde est pilotée par le protocole série distant de GDB (aucun GDB MSP430 nécessaire, bibliothèque
standard Python uniquement). La puce est reconnue à son identifiant : MSP430F149 (carte d'origine) ou MSP430F2618.

    msp430_bmp.py tclk [secondes]              SANS cible : horloge flash sur TDI pendant 1 à 20 s (à mesurer)
    msp430_bmp.py info                         identifie la sonde et le MSP430
    msp430_bmp.py selftest                     essai d'écriture sur un segment vierge, remis à blanc ensuite
    msp430_bmp.py dump  sauvegarde.hex         lit toute la flash deux fois, compare, écrit .hex et .bin
    msp430_bmp.py verify fichier.hex           compare la flash au fichier
    msp430_bmp.py flash image.hex [...]        écrit une ou plusieurs images (voir plus bas)
    msp430_bmp.py restore sauvegarde.hex       réécrit toute la flash principale à l'identique

MSP430F2618 (flash 0x3100-0x1FFFF, partagée selon firmware/openroyal/src/flashmap.h) :
  `flash` reçoit une ou plusieurs images parmi le chargeur (0xF000-0xFFFF), l'application (0x3100-0xEFFF et
  0x10000-0x19FFF) et les réglages et modèles (0x1A000-0x1FFFF). Chaque zone touchée par une image est remplacée
  en entier ; les autres ne bougent pas. Une application n'est pas écrite dans une puce sans chargeur : elle ne
  démarrerait pas. `--erase-user` efface les réglages et modèles.

MSP430F149 (flash 0x1100-0xFFFF) :
  `flash image.hex [--backup sauvegarde.hex] [--range 3E00-FFFD] [--erase-user]`, comme avant : la plage est
  remplacée, le chargeur Multiplex d'origine et le vecteur de reset restent intacts.

Garde-fous :
  - `restore` exige une sauvegarde dont la mémoire d'information est identique à celle de la puce ;
  - `flash --backup` exige un fichier de sauvegarde identique au contenu actuel de la puce. Sans `--backup`, la puce
    est lue une fois et chaque segment dont une partie est conservée est relu une seconde fois avant d'être effacé ;
  - la mémoire d'information (0x1000-0x10FF) n'est jamais écrite ni effacée (le pilote de la sonde l'interdit) :
    sur le MSP430F2618, elle porte l'étalonnage d'usine de l'oscillateur ;
  - `flash` ne modifie que ce qui est demandé : chaque segment est relu, fusionné, effacé, réécrit puis vérifié.
"""
import argparse
import glob
import hashlib
import os
import sys
import termios
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', 'firmware', 'openroyal', 'tools'))

DUMP_START = 0x1000                     # toute sauvegarde commence à la mémoire d'information
SEGMENT = 0x200
CHUNK = 0x100


class Chip:
    """Ce que l'outil doit savoir de la puce branchée."""

    def __init__(self, name, end, first_segment, ram, test_segment):
        self.name = name
        self.dump_end = end                 # fin de la flash, exclue
        self.main_start = first_segment     # début de la flash principale ; son premier segment fait 256 octets
        self.ram = ram                      # (début, fin exclue) de la RAM si elle est au milieu de la sauvegarde
        self.test_segment = test_segment    # segment d'essai de `selftest`, doit être vierge

    def segments(self):
        """Segments d'effacement de la flash principale : (adresse, taille)."""
        first_full = (self.main_start + SEGMENT) & ~(SEGMENT - 1)
        return [(self.main_start, first_full - self.main_start)] + [(a, SEGMENT) for a in range(first_full, self.dump_end, SEGMENT)]

    def readable(self):
        """Plages lues pour une sauvegarde : tout sauf la RAM."""
        if self.ram is None:
            return [(DUMP_START, self.dump_end)]
        return [(DUMP_START, self.ram[0]), (self.ram[1], self.dump_end)]


F149 = Chip('MSP430F149', 0x10000, 0x1100, None, 0x1200)
F2618 = Chip('MSP430F2618', 0x20000, 0x3100, (0x1100, 0x3100), 0x1FE00)
CHIP = F149                             # fixé par connect() d'après l'identifiant lu

# MSP430F149 : pages de modèles et de réglages du firmware d'origine ; le firmware OpenRoyal complet y range les
# siens. Si son programme commençait plus bas (PROGRAM_START de app/platform.h), la limite serait le début de la plage
DATA_START, DATA_END = 0x1200, 0x3E00


def f2618_zones():
    """Zones de la flash du MSP430F2618, d'après src/flashmap.h : {nom: [(début, fin exclue), ...]}."""
    from flashmap import app_ranges, boot_range, load, store_range
    m = load()
    return {'chargeur': [boot_range(m)], 'application': app_ranges(m), 'réglages et modèles': [store_range(m)]}


class ProbeError(RuntimeError):
    pass


class Rsp:
    """Client minimal du protocole série distant de GDB."""

    def __init__(self, port, timeout=5.0):
        self.fd = os.open(port, os.O_RDWR | os.O_NOCTTY)
        attrs = termios.tcgetattr(self.fd)
        attrs[0] = 0                                   # iflag
        attrs[1] = 0                                   # oflag
        attrs[2] = termios.CS8 | termios.CREAD | termios.CLOCAL
        attrs[3] = 0                                   # lflag : mode brut
        attrs[6][termios.VMIN] = 0
        attrs[6][termios.VTIME] = 1                    # lecture bloquante 100 ms
        termios.tcsetattr(self.fd, termios.TCSANOW, attrs)
        termios.tcflush(self.fd, termios.TCIOFLUSH)
        self.timeout = timeout
        self.buf = b''

    def close(self):
        os.close(self.fd)

    def _getc(self, deadline):
        while not self.buf:
            if time.monotonic() > deadline:
                raise ProbeError('la sonde ne répond pas')
            self.buf = os.read(self.fd, 4096)
        c, self.buf = self.buf[:1], self.buf[1:]
        return c

    def send(self, payload):
        if isinstance(payload, str):
            payload = payload.encode()
        frame = b'$' + payload + b'#' + b'%02x' % (sum(payload) & 0xFF)
        for _ in range(3):
            os.write(self.fd, frame)
            deadline = time.monotonic() + self.timeout
            while True:
                c = self._getc(deadline)
                if c == b'+':
                    return
                if c == b'-':
                    break
        raise ProbeError('trame refusée par la sonde')

    def recv(self, timeout=None):
        deadline = time.monotonic() + (timeout or self.timeout)
        while self._getc(deadline) != b'$':
            pass
        data = b''
        while True:
            c = self._getc(deadline)
            if c == b'#':
                break
            if c == b'}':
                c = bytes([self._getc(deadline)[0] ^ 0x20])
            data += c
        self._getc(deadline)
        self._getc(deadline)
        os.write(self.fd, b'+')
        return data

    def cmd(self, payload, timeout=None):
        self.send(payload)
        return self.recv(timeout)

    def monitor(self, text, timeout=15.0):
        """Exécute une commande `monitor`, renvoie (succès, texte affiché par la sonde)."""
        self.send(b'qRcmd,' + text.encode().hex().encode())
        out = ''
        while True:
            r = self.recv(timeout)
            if r == b'OK':
                return True, out
            if r == b'':
                raise ProbeError('commande monitor inconnue de la sonde : ' + text)
            if r[:1] == b'O':
                out += bytes.fromhex(r[1:].decode()).decode(errors='replace')
                continue
            # Tout autre paquet termine la commande sur un échec : « Exx », ou un texte d'erreur codé en hexadécimal
            return False, out

    def read_mem(self, addr, length):
        r = self.cmd('m%x,%x' % (addr, length), 20.0)
        if r[:1] == b'E' and len(r) == 3:
            raise ProbeError('lecture refusée à 0x%05X' % addr)
        data = bytes.fromhex(r.decode())
        if len(data) != length:
            raise ProbeError('lecture incomplète à 0x%05X' % addr)
        return data

    def expect_ok(self, payload, what, timeout=30.0):
        r = self.cmd(payload, timeout)
        if r != b'OK':
            raise ProbeError('%s : réponse %r' % (what, r))


def escape(data):
    out = bytearray()
    for b in data:
        if b in (0x23, 0x24, 0x7D, 0x2A):
            out += bytes([0x7D, b ^ 0x20])
        else:
            out.append(b)
    return bytes(out)


# ---------------------------------------------------------------- Intel HEX

def write_ihex(path, start, data):
    with open(path, 'w') as f:
        upper = 0
        for off in range(0, len(data), 16):
            row = data[off:off + 16]
            addr = start + off
            if addr >> 16 != upper:             # au-delà de 64 Ko : enregistrement d'adresse étendue
                upper = addr >> 16
                rec = bytes([2, 0, 0, 4, upper >> 8, upper & 0xFF])
                f.write(':%s%02X\n' % (rec.hex().upper(), (-sum(rec)) & 0xFF))
            rec = bytes([len(row), addr >> 8 & 0xFF, addr & 0xFF, 0]) + row
            f.write(':%s%02X\n' % (rec.hex().upper(), (-sum(rec)) & 0xFF))
        f.write(':00000001FF\n')


def read_ihex(path):
    """Renvoie {adresse: octet}."""
    mem, base = {}, 0
    for n, line in enumerate(open(path), 1):
        line = line.strip()
        if not line:
            continue
        if line[0] != ':':
            raise ProbeError('%s ligne %d : pas un fichier Intel HEX' % (path, n))
        rec = bytes.fromhex(line[1:])
        if sum(rec) & 0xFF:
            raise ProbeError('%s ligne %d : somme de contrôle fausse' % (path, n))
        count, addr, kind, payload = rec[0], (rec[1] << 8) | rec[2], rec[3], rec[4:-1]
        if kind == 0:
            for i in range(count):
                mem[base + addr + i] = payload[i]
        elif kind == 4:
            base = ((payload[0] << 8) | payload[1]) << 16
        elif kind == 2:
            base = ((payload[0] << 8) | payload[1]) << 4
        elif kind == 1:
            break
    return mem


# ---------------------------------------------------------------- opérations

def find_port():
    ports = sorted(glob.glob('/dev/cu.usbmodem*1'))
    if not ports:
        raise ProbeError('aucune sonde trouvée (/dev/cu.usbmodem*1) : préciser --port')
    return ports[0]


TARGET_POWER = True   # la sonde fournit sa référence 3,3 V, sauf --no-tpwr
MIN_VOLTAGE_READ = 3.0    # sous cette tension de référence, les niveaux logiques de la sonde ne sont plus sûrs
MIN_VOLTAGE_WRITE = 3.0   # la flash du MSP430F149 ne se programme pas sous 2,7 V
VOLTAGE_ATTEMPTS = 8      # mesures de la tension de référence avant de renoncer


def reported_voltage(text):
    """Tension de référence annoncée par la sonde dans le texte du scan, ou None."""
    for line in text.splitlines():
        if line.startswith('Target voltage:'):
            try:
                return float(line.split(':')[1].strip().rstrip('V'))
            except ValueError:
                return None
    return None


def connect(port, attach=True, writing=False):
    rsp = Rsp(port or find_port())
    os.write(rsp.fd, b'+')
    rsp.cmd('qSupported')
    rsp.cmd('!')
    if TARGET_POWER:
        # Black Magic d'origine, broche 1 (VTref) non reliée : la sonde alimente elle-même ses adaptateurs de niveau
        # « tpwr enable » est annulé par la sonde dès qu'elle voit plus de 0,5 V sur sa broche 1, ce qui arrive
        # radio branchée (retour par les adaptateurs de niveau) : on force donc l'alimentation de référence.
        ok, text = rsp.monitor('msp430_vref enable')
        if not ok:
            rsp.close()
            raise ProbeError('la sonde refuse d\'alimenter sa référence : ' + text.strip())
        time.sleep(0.3)
    ok, text = rsp.monitor('msp430_scan')
    voltage = reported_voltage(text)
    limit = MIN_VOLTAGE_WRITE if writing else MIN_VOLTAGE_READ
    # Quand la sonde fournit sa référence, son firmware surveille sa propre alimentation avec le même convertisseur
    # que la mesure de tension : une mesure sur dix environ rend la valeur de cette surveillance (référence interne
    # de 1,2 V, affichée « 1.8V ») au lieu de la tension réelle. Une valeur basse est donc mesurée de nouveau, à des
    # intervalles inégaux pour ne pas retomber au même instant du cycle ; à mi-parcours la référence est redemandée,
    # au cas où la sonde l'aurait vraiment coupée.
    attempt = 1
    while TARGET_POWER and voltage is not None and voltage < limit and attempt < VOLTAGE_ATTEMPTS:
        print('tension de référence lue : %.1f V, nouvelle mesure (%d/%d)' % (voltage, attempt, VOLTAGE_ATTEMPTS - 1))
        time.sleep(0.05 + 0.037 * attempt)
        if attempt == VOLTAGE_ATTEMPTS // 2:
            rsp.monitor('msp430_vref enable')
            time.sleep(0.3)
        ok, text = rsp.monitor('msp430_scan')
        voltage = reported_voltage(text)
        attempt += 1
    print(text.strip())
    if voltage is not None and voltage < limit and (TARGET_POWER or writing or voltage > 0.3):
        rsp.close()
        raise ProbeError('tension de référence %.1f V, il faut au moins %.1f V : %s' % (voltage, limit,
                         ('mesurée %d fois de suite. La sonde devrait fournir 3,3 V sur sa broche 1 : vérifier qu\'elle '
                          'n\'est reliée à rien, débrancher et rebrancher la sonde (USB), puis relancer' % VOLTAGE_ATTEMPTS)
                         if TARGET_POWER else
                         'avec --no-tpwr, la broche 1 de la sonde doit être reliée au 3,2 V de la radio'))
    if not ok or 'MSP430' not in text or 'failed' in text:
        rsp.close()
        raise ProbeError('MSP430 non détecté')
    global CHIP
    if 'MSP430F26x (F26F)' in text:
        CHIP = F2618                    # F241x et F261x ont le même identifiant : la carte porte un F2618
    elif '(F26F)' in text or '(FFFF)' in text:
        # Un firmware de sonde d'avant le 23/12/2026 adresse la puce sur 16 bits : il lirait et écrirait aux mauvaises
        # adresses. Devant un MSP430F2618 il reconnaît le JTAG mais lit un identifiant faux, « MSP430 (FFFF) » (relevé
        # sur la radio le 24/12/2026) ; un identifiant F26F sans le nom de la puce viendrait aussi d'un tel firmware.
        rsp.close()
        raise ProbeError('la sonde voit un MSP430 qu\'elle ne sait pas adresser (identifiant lu de travers) : si la '
                         'radio porte le MSP430F2618, mettre le firmware de la sonde à jour par '
                         './scripts/probe_update.sh, puis recommencer. Rien n\'a été lu ni écrit.')
    elif '(F149)' in text:
        CHIP = F149
    else:
        rsp.close()
        raise ProbeError('puce inconnue de cet outil (MSP430F149 et MSP430F2618 seulement)')
    if attach:
        r = rsp.cmd('vAttach;1', 20.0)
        if r[:1] not in (b'T', b'S'):
            rsp.close()
            raise ProbeError('attachement refusé : %r' % r)
    return rsp


def disconnect(rsp):
    try:
        rsp.cmd('D', 10.0)      # relâche le MSP430, qui redémarre
    finally:
        rsp.close()


def read_range(rsp, start, end, label):
    data = bytearray()
    for addr in range(start, end, CHUNK):
        data += rsp.read_mem(addr, min(CHUNK, end - addr))
        sys.stdout.write('\r%s 0x%05X' % (label, addr))
        sys.stdout.flush()
    sys.stdout.write('\r%s terminé      \n' % label)
    return bytes(data)


def read_all(rsp, label):
    """Image de DUMP_START à la fin de la flash. La RAM, si elle est au milieu, n'est pas lue : elle vaut 0xFF."""
    image = bytearray(b'\xff' * (CHIP.dump_end - DUMP_START))
    for start, end in CHIP.readable():
        image[start - DUMP_START:end - DUMP_START] = read_range(rsp, start, end, label)
    return bytes(image)


def stable_read(rsp):
    a = read_all(rsp, 'lecture 1')
    b = read_all(rsp, 'lecture 2')
    if a != b:
        diff = sum(x != y for x, y in zip(a, b))
        raise ProbeError('les deux lectures diffèrent (%d octets) : liaison JTAG non fiable' % diff)
    return a


def cmd_info(args):
    rsp = connect(args.port, attach=False)
    ok, text = rsp.monitor('version')
    print(text.strip())
    rsp.close()


def cmd_tclk(args):
    """Sans cible branchée : émet l'horloge de programmation flash sur TDI pendant 1 s, à mesurer."""
    rsp = Rsp(args.port or find_port())
    os.write(rsp.fd, b'+')
    rsp.cmd('qSupported')
    seconds = max(1, min(20, args.seconds))
    ok, text = rsp.monitor('msp430_tclk %d' % seconds, timeout=seconds + 10)
    print(text.strip())
    rsp.close()


def cmd_dump(args):
    # Le dossier de destination est créé avant la lecture : une sauvegarde lue ne doit pas se perdre à l'écriture
    os.makedirs(os.path.dirname(os.path.abspath(args.file)), exist_ok=True)
    binpath = os.path.splitext(args.file)[0] + '.bin'
    for path in (args.file, binpath):
        if os.path.exists(path):
            raise ProbeError('%s existe déjà : une sauvegarde ne s\'écrase pas, choisissez un autre nom' % path)
    rsp = connect(args.port)
    try:
        data = stable_read(rsp)
    finally:
        disconnect(rsp)
    write_ihex(args.file, DUMP_START, data)
    binpath = os.path.splitext(args.file)[0] + '.bin'
    with open(binpath, 'wb') as f:
        f.write(data)
    blank = data.count(0xFF) * 100 // len(data)
    print('%s : écrit %s et %s (0x%04X-0x%05X, %d octets, %d %% à 0xFF)'
          % (CHIP.name, args.file, binpath, DUMP_START, CHIP.dump_end - 1, len(data), blank))
    print('SHA-256 :', hashlib.sha256(data).hexdigest())
    print('vecteur de reset : 0x%02X%02X' % (data[0xFFFF - DUMP_START], data[0xFFFE - DUMP_START]))
    if blank > 98:
        print('ATTENTION : mémoire presque vide — dump suspect, ne rien écrire avant vérification.')


def compare(live, start, mem):
    return [a for a in sorted(mem) if start <= a < start + len(live) and live[a - start] != mem[a]]


def cmd_verify(args):
    mem = read_ihex(args.file)
    rsp = connect(args.port)
    try:
        # Seuls les blocs de 256 octets que l'image touche sont lus
        bad = []
        blocks = sorted({a & ~(CHUNK - 1) for a in mem})
        for index, block in enumerate(blocks, 1):
            live = rsp.read_mem(block, CHUNK)
            bad += compare(live, block, mem)
            sys.stdout.write('\rlecture %d/%d' % (index, len(blocks)))
            sys.stdout.flush()
        sys.stdout.write('\n')
    finally:
        disconnect(rsp)
    if bad:
        print('DIFFÉRENT : %d octets, premier écart à 0x%05X' % (len(bad), bad[0]))
        sys.exit(1)
    print('identique (%d octets comparés)' % len(mem))


def check_backup(rsp, path):
    """La sauvegarde doit correspondre au contenu actuel de la puce, octet pour octet."""
    backup = read_ihex(path)
    if min(backup) > DUMP_START or max(backup) < CHIP.dump_end - 1:
        raise ProbeError('la sauvegarde ne couvre pas 0x1000-0x%05X' % (CHIP.dump_end - 1))
    live = read_all(rsp, 'contrôle de la sauvegarde')
    bad = compare(live, DUMP_START, backup)
    data_zone = (DATA_START, DATA_END) if CHIP is F149 else f2618_zones()['réglages et modèles'][0]
    outside = [a for a in bad if not data_zone[0] <= a < data_zone[1]]
    if outside:
        raise ProbeError('la sauvegarde ne correspond pas à la puce (%d octets hors de la zone de données, dès 0x%04X) : '
                         'refaire un dump' % (len(outside), outside[0]))
    if bad:
        # Le firmware d'origine déplace ses pages de modèles à chaque utilisation : seul cet écart est toléré,
        # et l'état lu à l'instant est enregistré avant toute écriture.
        base = '%s_etat_%s' % (os.path.splitext(path)[0], time.strftime('%Y%m%d-%H%M%S'))
        write_ihex(base + '.hex', DUMP_START, live)
        with open(base + '.bin', 'wb') as f:
            f.write(live)
        print('la radio a réécrit ses pages de modèles depuis cette sauvegarde (%d octets, zone 0x%04X-0x%05X) ;'
              % (len(bad), data_zone[0], data_zone[1] - 1))
        print('état actuel enregistré dans %s.hex avant écriture' % base)
    return bytearray(live)


def segments_to_write(live, wanted):
    """Segments (adresse, taille) dont le contenu voulu diffère du contenu actuel. `live`/`wanted` : image entière."""
    return [(a, n) for a, n in CHIP.segments()
            if live[a - DUMP_START:a - DUMP_START + n] != wanted[a - DUMP_START:a - DUMP_START + n]]


def confirm_kept(rsp, live, todo, replaced):
    """Sans sauvegarde de référence : chaque segment à effacer qui contient des octets conservés (hors des plages
    remplacées) est relu, pour qu'une lecture fausse ne soit jamais réécrite en flash."""
    for addr, size in todo:
        if all(a in replaced for a in range(addr, addr + size)):
            continue
        again = rsp.read_mem(addr, size)
        if again != bytes(live[addr - DUMP_START:addr - DUMP_START + size]):
            raise ProbeError('deux lectures différentes du segment 0x%05X : liaison JTAG non fiable, rien n\'a été écrit'
                             % addr)


def program(rsp, live, wanted):
    """Réécrit chaque segment dont le contenu voulu diffère du contenu actuel. `live`/`wanted` : 0x1000-0xFFFF."""
    todo = segments_to_write(live, wanted)
    print('%d segment(s) à réécrire' % len(todo))
    for index, (addr, size) in enumerate(todo, 1):
        block = bytes(wanted[addr - DUMP_START:addr - DUMP_START + size])
        rsp.expect_ok('vFlashErase:%x,%x' % (addr, size), 'effacement 0x%05X' % addr)
        if block.count(0xFF) != size:           # un segment voulu vierge n'a besoin que de l'effacement
            rsp.expect_ok(b'vFlashWrite:%x:' % addr + escape(block), 'écriture 0x%05X' % addr)
        rsp.expect_ok('vFlashDone', 'fin d\'écriture 0x%05X' % addr)
        back = rsp.read_mem(addr, size)
        if back != block:
            raise ProbeError('vérification échouée sur le segment 0x%05X — la sauvegarde permet de le restaurer' % addr)
        sys.stdout.write('\rsegment %d/%d (0x%05X) vérifié' % (index, len(todo), addr))
        sys.stdout.flush()
    print()


def cmd_selftest(args):
    """Essai d'effacement et d'écriture sur un segment vierge de la zone de données, remis à blanc ensuite."""
    rsp = connect(args.port, writing=True)
    try:
        live = bytearray(read_all(rsp, 'lecture'))
        offset = CHIP.test_segment - DUMP_START
        if live[offset:offset + 0x200].count(0xFF) != 0x200:
            raise ProbeError('le segment 0x%05X n\'est pas vierge : essai refusé' % CHIP.test_segment)
        pattern = bytearray(live)
        for i in range(0x200):
            pattern[offset + i] = (0xA5, 0x5A, i & 0xFF, 0xFF, 0x00, (~i) & 0xFF, 0x3C, 0xC3)[i % 8]
        print('%s : écriture d\'un motif dans le segment 0x%05X' % (CHIP.name, CHIP.test_segment))
        program(rsp, live, pattern)
        print('remise à blanc')
        program(rsp, pattern, live)
        after = read_all(rsp, 'relecture')
        if bytes(after) != bytes(live):
            raise ProbeError('la mémoire n\'est pas revenue à son état de départ')
    finally:
        disconnect(rsp)
    print('essai réussi : effacement, écriture et vérification fonctionnent ; mémoire identique à l\'état de départ')


def crc16(data, crc=0xFFFF):
    for byte in data:
        crc ^= byte << 8
        for _ in range(8):
            crc = ((crc << 1) ^ 0x1021 if crc & 0x8000 else crc << 1) & 0xFFFF
    return crc


def stored_records(live, lo, hi):
    """Enregistrements valides d'OpenRoyal (app/store.c) dans les segments de [lo, hi[ : (adresse, type, numéro)."""
    found = []
    for address in range(lo & ~(SEGMENT - 1), hi, SEGMENT):
        segment = live[address - DUMP_START:address - DUMP_START + SEGMENT]
        length = segment[8] | segment[9] << 8
        if segment[:3] != b'EO\x01' or length > SEGMENT - 12:
            continue
        if crc16(segment[:10 + length]) == segment[10 + length] | segment[11 + length] << 8:
            found.append((address, segment[3], segment[4]))
    return found


def flash_f149(rsp, args, image):
    """MSP430F149 : la plage demandée est remplacée ; chargeur d'origine et vecteur de reset restent intacts."""
    lo, hi = (int(x, 16) for x in (args.range or '3E00-FFFD').split('-'))
    if lo < CHIP.main_start or hi >= CHIP.dump_end or lo > hi:
        raise ProbeError('plage hors de la flash principale (1100-FFFF)')
    outside = [a for a in image if not lo <= a <= hi]
    if outside:
        raise ProbeError('l\'image contient %d octets hors de la plage %04X-%04X (ex. 0x%04X). Est-ce une image '
                         'pour le MSP430F2618 ? La radio branchée porte un MSP430F149'
                         % (len(outside), lo, hi, outside[0]))
    if args.backup:
        live = check_backup(rsp, args.backup)
    else:
        live = bytearray(read_all(rsp, 'lecture'))
    wanted = bytearray(live)
    replaced = set(range(lo, hi + 1))
    for a in range(lo, hi + 1):            # la plage est entièrement remplacée
        wanted[a - DUMP_START] = image.get(a, 0xFF)
    # Zone des réglages et modèles : jusqu'au début du programme flashé s'il commence avant 0x3E00
    data_end = lo if DATA_START < lo < DATA_END else DATA_END
    if hi >= DATA_END and not args.erase_user:
        # Un programme qui commence plus bas que le précédent prend des segments de données : on ne les lui
        # donne pas s'ils portent encore un réglage ou un modèle
        kept = stored_records(live, lo, DATA_END) if lo < DATA_END else []
        if kept:
            names = {1: 'réglages', 2: 'mixages', 3: 'modèle'}
            raise ProbeError('le programme à flasher commence en 0x%04X, mais la radio y garde encore : %s. '
                             'Rien n\'a été écrit. Copier ces mémoires ailleurs depuis la radio, ou flasher avec '
                             '--erase-user (tout est effacé).'
                             % (lo, ', '.join('%s n° %d en 0x%04X' % (names.get(t, 'type %d' % t), n + (t == 3), a)
                                              for a, t, n in kept)))
    if args.erase_user:
        replaced.update(range(DATA_START, data_end))
        for a in range(DATA_START, data_end):
            wanted[a - DUMP_START] = 0xFF
    if not args.backup:
        confirm_kept(rsp, live, segments_to_write(live, wanted), replaced)
    program(rsp, live, wanted)
    print('flashage terminé, plage %04X-%04X ; le reste de la mémoire est inchangé' % (lo, hi))
    if args.erase_user:
        print('zone des réglages et modèles 0x%04X-0x%04X effacée' % (DATA_START, data_end - 1))


def flash_f2618(rsp, args, image):
    """MSP430F2618 : chaque zone (chargeur, application, réglages et modèles) touchée par l'image est remplacée."""
    zones = f2618_zones()

    def inside(address, ranges):
        return any(lo <= address < hi for lo, hi in ranges)

    outside = [a for a in image if not any(inside(a, ranges) for ranges in zones.values())]
    if outside:
        raise ProbeError('l\'image contient %d octets hors de la flash du MSP430F2618 (ex. 0x%05X). Est-ce une image '
                         'pour le MSP430F149 ? Compiler pour cette puce : ./scripts/build.sh' % (len(outside), min(outside)))
    if args.range:
        raise ProbeError('--range ne vaut que pour le MSP430F149 : ici les zones sont celles de src/flashmap.h')
    touched = [name for name, ranges in zones.items() if any(inside(a, ranges) for a in image)]
    if args.erase_user and 'réglages et modèles' not in touched:
        touched.append('réglages et modèles')
    if not touched:
        raise ProbeError('image vide')
    if args.backup:
        live = check_backup(rsp, args.backup)
    else:
        live = bytearray(read_all(rsp, 'lecture'))
    wanted = bytearray(live)
    for name in touched:
        for lo, hi in zones[name]:
            for a in range(lo, hi):
                wanted[a - DUMP_START] = image.get(a, 0xFF)
    reset = wanted[0xFFFE - DUMP_START] | wanted[0xFFFF - DUMP_START] << 8
    if reset == 0xFFFF and any(b != 0xFF for lo, hi in zones['application'] for b in wanted[lo - DUMP_START:hi - DUMP_START]):
        raise ProbeError('la puce n\'a pas de chargeur (vecteur de reset vierge) : une application n\'y démarrerait pas. '
                         'Flasher le chargeur d\'abord, ou en même temps : ./scripts/flash.sh tout')
    print('%s : %s' % (CHIP.name, ', '.join('%s (%s)' % (name, ', '.join('0x%05X-0x%05X' % (lo, hi - 1) for lo, hi in zones[name]))
                                           for name in touched)))
    program(rsp, live, wanted)
    print('flashage terminé ; le reste de la mémoire est inchangé')


def cmd_flash(args):
    image = {}
    for path in args.files:
        part = read_ihex(path)
        both = set(part) & set(image)
        if both:
            raise ProbeError('%s : %d octets déjà donnés par une image précédente (ex. 0x%05X)' % (path, len(both), min(both)))
        image.update(part)
    rsp = connect(args.port, writing=True)
    try:
        if CHIP is F149:
            flash_f149(rsp, args, image)
        else:
            flash_f2618(rsp, args, image)
    finally:
        disconnect(rsp)


def cmd_restore(args):
    backup = read_ihex(args.file)
    rsp = connect(args.port, writing=True)
    try:
        if min(backup) > DUMP_START or max(backup) < CHIP.dump_end - 1:
            raise ProbeError('la sauvegarde ne couvre pas 0x1000-0x%05X : elle ne vient pas d\'un %s'
                             % (CHIP.dump_end - 1, CHIP.name))
        if max(backup) >= CHIP.dump_end:
            raise ProbeError('la sauvegarde dépasse la flash d\'un %s' % CHIP.name)
        wanted = bytearray(backup[a] for a in range(DUMP_START, CHIP.dump_end))
        live = bytearray(read_all(rsp, 'lecture'))
        if CHIP.ram:                        # la RAM n'est ni lue ni écrite
            wanted[CHIP.ram[0] - DUMP_START:CHIP.ram[1] - DUMP_START] = live[CHIP.ram[0] - DUMP_START:CHIP.ram[1] - DUMP_START]
        if live[:0x100] != wanted[:0x100]:
            raise ProbeError('la mémoire d\'information de la puce diffère de la sauvegarde : mauvaise radio ?')
        program(rsp, live, wanted)
    finally:
        disconnect(rsp)
    print('restauration terminée')


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('--port', help='port série GDB de la sonde (défaut : premier /dev/cu.usbmodem*1)')
    p.add_argument('--tpwr', dest='tpwr', action='store_true', default=True,
                   help="la sonde fournit sa référence 3,3 V, broche 1 (VTref) NON reliée à la radio : c'est le défaut, "
                        "l'option n'est gardée que pour les anciennes commandes")
    p.add_argument('--no-tpwr', dest='tpwr', action='store_false',
                   help='broche 1 de la sonde reliée au 3,2 V de la radio : la sonde ne fournit pas sa référence')
    sub = p.add_subparsers(dest='command', required=True)
    sub.add_parser('info').set_defaults(func=cmd_info)
    s = sub.add_parser('tclk'); s.add_argument('seconds', nargs='?', type=int, default=1); s.set_defaults(func=cmd_tclk)
    sub.add_parser('selftest').set_defaults(func=cmd_selftest)
    s = sub.add_parser('dump'); s.add_argument('file'); s.set_defaults(func=cmd_dump)
    s = sub.add_parser('verify'); s.add_argument('file'); s.set_defaults(func=cmd_verify)
    s = sub.add_parser('flash'); s.add_argument('files', nargs='+', metavar='image.hex')
    s.add_argument('--backup', help='sauvegarde qui doit correspondre au contenu actuel de la puce (facultatif)')
    s.add_argument('--range', help='MSP430F149 : plage remplacée (défaut 3E00-FFFD)')
    s.add_argument('--erase-user', action='store_true', help='efface aussi les réglages et modèles')
    s.set_defaults(func=cmd_flash)
    s = sub.add_parser('restore'); s.add_argument('file'); s.set_defaults(func=cmd_restore)
    args = p.parse_args()
    global TARGET_POWER
    TARGET_POWER = args.tpwr
    try:
        args.func(args)
    except ProbeError as e:
        print('ERREUR :', e)
        sys.exit(1)


if __name__ == '__main__':
    main()
