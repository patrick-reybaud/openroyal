#!/usr/bin/env python3
"""Mise à jour d'OpenRoyal par la prise multifonction de la radio (MSP430F2618 et chargeur de firmware/openroyal/boot).

Cordon : hardware/cordon_pc_din/README.md. Radio éteinte, brancher le cordon, puis mettre en marche : la LED reste
allumée, l'écran éteint, le chargeur attend. L'interrupteur remis sur arrêt fait sortir du chargeur.

    openroyal_flash.py info                       interroge le chargeur
    openroyal_flash.py flash application.hex      met à jour l'application, puis la démarre (--no-run pour rester)
    openroyal_flash.py verify application.hex     compare l'application de la radio à une image
    openroyal_flash.py store-read memoires.hex    sauvegarde les réglages et modèles
    openroyal_flash.py store-write memoires.hex   écrit les réglages et modèles (remplace toute la zone)
    openroyal_flash.py run                        démarre l'application
    openroyal_flash.py module [--off]             met le module HF sous tension sans rien lui envoyer (ou le coupe)
    openroyal_flash.py elrs firmware.bin          programme le module ExpressLRS par la passerelle (esptool requis)
    openroyal_flash.py bridge --module-baud N     relie la prise au module HF ; on en sort par l'interrupteur

Options communes : --port /dev/cu.usbserial-XXXX (défaut : le seul adaptateur USB-série branché),
--baud N (débit de travail, 115200 par défaut ; 19200 est toujours essayé d'abord, et gardé si l'autre ne passe pas).

Sûreté d'une mise à jour : le dernier segment de la partie basse de l'application (son descripteur et ses vecteurs)
est effacé en premier et écrit en dernier, après vérification de tout le reste. Interrompue, la mise à jour laisse
une radio sans application valable, qui reste dans le chargeur à la mise en marche : il suffit de recommencer.
Les réglages et modèles ne sont jamais touchés par `flash`. Seuls les segments qui changent sont réécrits.

Bibliothèque standard de Python seulement. Protocole : firmware/openroyal/boot/protocol.h.
"""
import argparse
import glob
import os
import re
import select
import shutil
import subprocess
import sys
import termios
import time

HERE = os.path.dirname(os.path.abspath(__file__))
OPENROYAL = os.path.join(HERE, '..', 'firmware', 'openroyal')
sys.path.insert(0, os.path.join(OPENROYAL, 'tools'))
from add_crc import crc16, describe, read_hex, write_hex  # noqa: E402
from flashmap import app_ranges, load as load_map, store_range  # noqa: E402

CPU_HZ = 8000000
FIRST_BAUD = 19200
SPEEDS = {19200: termios.B19200, 38400: termios.B38400, 57600: termios.B57600, 115200: termios.B115200,
          230400: termios.B230400}


class Failure(RuntimeError):
    pass


def protocol():
    """Constantes de boot/protocol.h : la seule définition du protocole."""
    text = open(os.path.join(OPENROYAL, 'boot', 'protocol.h'), encoding='utf-8').read()
    values = {name: int(value, 0) for name, value in re.findall(r'#define\s+(\w+)\s+(0x[0-9A-Fa-f]+|\d+)\b', text)}
    values.update({name: int(value, 0) for name, value in re.findall(r'\b(BOOT_\w+)\s*=\s*(0x[0-9A-Fa-f]+|\d+)', text)})
    return values


P = protocol()
STATUS = {P['BOOT_BAD_FRAME']: 'demande mal reçue', P['BOOT_BAD_COMMAND']: 'demande inconnue du chargeur',
          P['BOOT_BAD_RANGE']: 'adresse refusée par le chargeur', P['BOOT_BAD_FLASH']: 'la flash ne s\'est pas écrite comme demandé',
          P['BOOT_NO_APP']: 'pas d\'application dans la radio'}


def divider(baud):
    """Diviseur et registre de modulation de l'USCI pour une horloge de 8 MHz."""
    whole = CPU_HZ // baud
    eighths = round((CPU_HZ / baud - whole) * 8)
    if eighths == 8:
        whole, eighths = whole + 1, 0
    return whole, eighths << 1


class Link:
    """Liaison série avec le chargeur : une demande, une réponse."""

    def __init__(self, port):
        self.port = port
        self.fd = os.open(port, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
        self.baud = None
        self.set_baud(FIRST_BAUD)

    def close(self):
        os.close(self.fd)

    def set_baud(self, baud):
        attributes = termios.tcgetattr(self.fd)
        attributes[0] = 0                                             # entrée : rien n'est transformé
        attributes[1] = 0                                             # sortie
        attributes[2] = termios.CS8 | termios.CREAD | termios.CLOCAL  # 8 bits, sans parité, 1 stop
        attributes[3] = 0                                             # mode brut
        attributes[4] = attributes[5] = SPEEDS[baud]
        attributes[6][termios.VMIN] = 0
        attributes[6][termios.VTIME] = 0
        termios.tcsetattr(self.fd, termios.TCSANOW, attributes)
        self.baud = baud

    def drain_input(self, quiet=0.15):
        """Attend un silence sur la ligne : une demande ratée est alors oubliée des deux côtés."""
        deadline = time.monotonic() + quiet
        while time.monotonic() < deadline:
            if select.select([self.fd], [], [], max(0.0, deadline - time.monotonic()))[0]:
                if os.read(self.fd, 4096):
                    deadline = time.monotonic() + quiet

    def read_exact(self, count, deadline):
        data = b''
        while len(data) < count:
            left = deadline - time.monotonic()
            if left <= 0 or not select.select([self.fd], [], [], left)[0]:
                return None
            data += os.read(self.fd, count - len(data))
        return data

    def write(self, data):
        view = memoryview(data)
        while view:
            select.select([], [self.fd], [])
            view = view[os.write(self.fd, view):]
        termios.tcdrain(self.fd)

    def request(self, command, data=b'', timeout=1.0, tries=3):
        """Envoie une demande et rend les données de la réponse. Lève Failure si le chargeur refuse ou se tait."""
        body = bytes([command, len(data) & 0xFF, len(data) >> 8]) + bytes(data)
        crc = crc16(body)
        frame = bytes([P['BOOT_SOF_REQUEST']]) + body + bytes([crc & 0xFF, crc >> 8])
        last = 'pas de réponse'
        for attempt in range(tries):
            if attempt:
                self.drain_input()
            self.write(frame)
            # La durée de la demande elle-même s'ajoute au délai : à 19 200 bauds, 270 octets prennent 140 ms
            deadline = time.monotonic() + timeout + (len(frame) + 300) * 10.0 / self.baud
            reply = self.read_reply(deadline)
            if reply is None:
                continue
            status, payload = reply
            if status == P['BOOT_OK']:
                return payload
            last = STATUS.get(status, 'état %d' % status)
            if status != P['BOOT_BAD_FRAME']:
                raise Failure(last)
        raise Failure('le chargeur ne répond pas comme attendu (%s)' % last)

    def read_reply(self, deadline):
        while True:
            start = self.read_exact(1, deadline)
            if start is None:
                return None
            if start[0] == P['BOOT_SOF_REPLY']:
                break
        head = self.read_exact(3, deadline)
        if head is None:
            return None
        length = head[1] | head[2] << 8
        if length > P['BOOT_DATA_MAX'] + 4:
            return None
        rest = self.read_exact(length + 2, deadline)
        if rest is None or crc16(head + rest[:length]) != rest[length] | rest[length + 1] << 8:
            return None
        return head[0], rest[:length]


def find_port():
    ports = sorted(set(glob.glob('/dev/cu.usbserial*') + glob.glob('/dev/cu.SLAB_USBtoUART*')
                       + glob.glob('/dev/cu.wchusbserial*') + glob.glob('/dev/ttyUSB*')))
    if len(ports) != 1:
        raise Failure('%s : préciser --port' % ('aucun adaptateur USB-série trouvé' if not ports
                                               else 'plusieurs adaptateurs (%s)' % ', '.join(ports)))
    return ports[0]


def address4(address):
    return bytes([address & 0xFF, address >> 8 & 0xFF, address >> 16 & 0xFF, 0])


class Radio:
    """Le chargeur de la radio, au bout du cordon."""

    def __init__(self, port, baud):
        self.map = load_map()
        self.link = Link(port or find_port())
        self.info = self.contact()
        if baud != FIRST_BAUD:
            self.speed_up(baud)

    def contact(self):
        """Premier échange, à 19 200 bauds. Rend les renseignements du chargeur."""
        self.link.drain_input(0.05)
        deadline = time.monotonic() + 10.0
        told = False
        while True:
            try:
                data = self.link.request(P['BOOT_INFO'], timeout=0.3, tries=1)
                break
            except Failure:
                if time.monotonic() > deadline:
                    raise Failure('le chargeur ne répond pas. Radio éteinte, brancher le cordon, puis mettre en marche : '
                                  'la LED doit rester allumée et l\'écran éteint')
                if not told:
                    print('en attente du chargeur (cordon branché, puis radio mise en marche)...')
                    told = True
        if data[:2] != b'OR' or len(data) < 19:
            raise Failure('réponse inattendue : ce n\'est pas le chargeur OpenRoyal')
        if data[2] != P['BOOT_PROTOCOL']:
            raise Failure('chargeur au protocole %d, cet outil parle le %d' % (data[2], P['BOOT_PROTOCOL']))
        word = lambda at: int.from_bytes(data[at:at + 4], 'little')
        info = {'version': data[3], 'chip': data[4] << 8 | data[5], 'boot_start': word(6), 'store_start': word(10),
                'flash_end': word(14), 'application': bool(data[18]), 'clock': data[19] if len(data) > 19 else 0}
        if (info['boot_start'], info['store_start'], info['flash_end']) != (
                self.map['MAP_BOOT_START'], self.map['MAP_STORE_START'], self.map['MAP_FLASH_END']):
            raise Failure('le partage de la flash du chargeur n\'est pas celui de src/flashmap.h : outil et chargeur ne '
                          'vont pas ensemble')
        return info

    def speed_up(self, baud):
        """Passe au débit de travail s'il passe dans les deux sens, sinon reste à 19 200 bauds."""
        if baud not in SPEEDS:
            raise Failure('débit %d non pris en charge (%s)' % (baud, ', '.join(str(b) for b in sorted(SPEEDS))))
        whole, modulation = divider(baud)
        self.link.request(P['BOOT_BAUD'], bytes([whole & 0xFF, whole >> 8, modulation]))
        time.sleep(0.02)
        self.link.set_baud(baud)
        try:
            self.link.request(P['BOOT_INFO'], timeout=0.3, tries=3)
        except Failure:
            print('%d bauds ne passent pas : retour à %d bauds' % (baud, FIRST_BAUD))
            self.link.set_baud(FIRST_BAUD)
            time.sleep(2.5)  # sans demande valable, le chargeur revient de lui-même à son débit de départ
            self.link.drain_input()
            self.link.request(P['BOOT_INFO'])

    # --- demandes élémentaires

    def crc(self, address, count):
        data = self.link.request(P['BOOT_CRC'], address4(address) + count.to_bytes(4, 'little'), timeout=4.0)
        return data[0] | data[1] << 8

    def erase(self, address):
        self.link.request(P['BOOT_ERASE'], address4(address), timeout=1.0)

    def write(self, address, data):
        self.link.request(P['BOOT_WRITE'], address4(address) + bytes(data), timeout=2.0)

    def read(self, address, count):
        return self.link.request(P['BOOT_READ'], address4(address) + bytes([count & 0xFF, count >> 8]), timeout=1.0)

    def run(self):
        self.link.request(P['BOOT_RUN'])

    # --- segments

    def segments(self, lo, hi):
        """Segments d'effacement de [lo, hi[ : (début, fin exclue). Le premier de la flash ne fait que 256 octets."""
        size = self.map['MAP_SEGMENT']
        result, start = [], lo
        while start < hi:
            end = min((start // size + 1) * size, hi)
            result.append((start, end))
            start = end
        return result

    def changed(self, memory, segments, label):
        """Segments dont le contenu de la radio diffère de `memory` (octets absents : 0xFF)."""
        todo = []
        for index, (start, end) in enumerate(segments, 1):
            wanted = bytes(memory.get(address, 0xFF) for address in range(start, end))
            if self.crc(start, end - start) != crc16(wanted):
                todo.append((start, end, wanted))
            progress('%s : %d/%d segments comparés' % (label, index, len(segments)))
        progress(None)
        return todo

    def program(self, start, end, wanted, erase=True):
        if erase:
            self.erase(start)
        step = P['BOOT_DATA_MAX']
        for offset in range(0, end - start, step):
            chunk = wanted[offset:offset + step]
            if chunk.count(0xFF) != len(chunk):
                self.write(start + offset, chunk)
        if self.crc(start, end - start) != crc16(wanted):
            raise Failure('le segment 0x%05X ne se relit pas comme il a été écrit' % start)


def progress(text):
    if text is None:
        sys.stdout.write('\n')
    else:
        sys.stdout.write('\r' + text)
    sys.stdout.flush()


def clock_text(clock):
    crystal = 'quartz de 8 MHz' if clock & P['BOOT_CLOCK_CRYSTAL'] else 'oscillateur interne (le quartz n\'a pas démarré)'
    fault = ' ; défaut d\'oscillateur levé, le processeur est tenu sur l\'oscillateur interne' if clock & P['BOOT_CLOCK_FAULT'] else ''
    return crystal + fault


def load_application(path, m):
    """Image de l'application, contrôlée : dans ses zones, avec un descripteur qui correspond à son contenu."""
    memory = read_hex(path)
    outside = [a for a in memory if not any(lo <= a < hi for lo, hi in app_ranges(m))]
    if outside:
        raise Failure('%s : %d octets hors des zones de l\'application (ex. 0x%05X). Ce n\'est pas une image de '
                      'l\'application pour le MSP430F2618' % (path, len(outside), min(outside)))
    info = m['MAP_APP_INFO']
    stored = bytes(memory.get(info + offset, 0xFF) for offset in range(8))
    body = {a: b for a, b in memory.items() if not info <= a < info + 8}
    if stored != describe(body, m)[0]:
        raise Failure('%s : descripteur absent ou faux (l\'image doit sortir de « make », qui passe tools/add_crc.py)' % path)
    return memory


def cmd_info(radio, args):
    info = radio.info
    print('chargeur OpenRoyal version %d, puce %04X, liaison à %d bauds' % (info['version'], info['chip'], radio.link.baud))
    print('horloge : ' + clock_text(info['clock']))
    print('application : ' + ('présente' if info['application'] else 'absente'))
    m = radio.map
    print('flash : application 0x%05X-0x%05X et 0x%05X-0x%05X, chargeur à partir de 0x%05X, réglages et modèles '
          '0x%05X-0x%05X' % (m['MAP_APP_LOW_START'], m['MAP_BOOT_START'] - 1, m['MAP_APP_HIGH_START'],
                             m['MAP_STORE_START'] - 1, m['MAP_BOOT_START'], m['MAP_STORE_START'], m['MAP_FLASH_END'] - 1))


def cmd_flash(radio, args):
    m = radio.map
    memory = load_application(args.file, m)
    segments = [s for lo, hi in app_ranges(m) for s in radio.segments(lo, hi)]
    last = next(s for s in segments if s[0] <= m['MAP_APP_INFO'] < s[1])
    started = time.monotonic()
    todo = radio.changed(memory, segments, 'comparaison')
    if not todo:
        print('la radio a déjà cette application : rien à écrire')
    else:
        print('%d segment(s) à réécrire sur %d' % (len(todo), len(segments)))
        final = next((item for item in todo if item[0] == last[0]), None)
        if final is None:  # le dernier segment est déjà le bon : il est quand même effacé d'abord et réécrit à la fin
            final = (last[0], last[1], bytes(memory.get(a, 0xFF) for a in range(*last)))
        radio.erase(last[0])  # plus d'application valable tant que tout n'est pas écrit et vérifié
        others = [item for item in todo if item[0] != last[0]]
        for index, (start, end, wanted) in enumerate(others, 1):
            radio.program(start, end, wanted)
            progress('écriture : segment %d/%d (0x%05X)' % (index, len(others) + 1, start))
        radio.program(final[0], final[1], final[2], erase=False)
        progress('écriture : segment %d/%d (0x%05X)' % (len(others) + 1, len(others) + 1, final[0]))
        progress(None)
    # Vérification d'ensemble, indépendante de ce qui vient d'être écrit
    for lo, hi in app_ranges(m):
        wanted = bytes(memory.get(a, 0xFF) for a in range(lo, hi))
        if radio.crc(lo, hi - lo) != crc16(wanted):
            raise Failure('la zone 0x%05X-0x%05X de la radio ne correspond pas à l\'image' % (lo, hi - 1))
    print('application vérifiée (%.0f s)' % (time.monotonic() - started))
    if not args.no_run:
        radio.run()
        print('application démarrée')


def cmd_verify(radio, args):
    m = radio.map
    memory = load_application(args.file, m)
    segments = [s for lo, hi in app_ranges(m) for s in radio.segments(lo, hi)]
    todo = radio.changed(memory, segments, 'comparaison')
    if todo:
        raise Failure('%d segment(s) différent(s), le premier en 0x%05X' % (len(todo), todo[0][0]))
    print('identique')


def cmd_store_read(radio, args):
    if os.path.exists(args.file):
        raise Failure('%s existe déjà : une sauvegarde ne s\'écrase pas' % args.file)
    lo, hi = store_range(radio.map)
    memory = {}
    step = P['BOOT_DATA_MAX']
    for address in range(lo, hi, step):
        for offset, byte in enumerate(radio.read(address, step)):
            if byte != 0xFF:
                memory[address + offset] = byte
        progress('lecture : 0x%05X' % address)
    progress(None)
    write_hex(args.file, memory)
    print('%s : zone 0x%05X-0x%05X, %d octets occupés' % (args.file, lo, hi - 1, len(memory)))
    print('contenu : python3 tools/openroyal_store.py list ' + args.file)


def cmd_store_write(radio, args):
    lo, hi = store_range(radio.map)
    memory = read_hex(args.file)
    outside = [a for a in memory if not lo <= a < hi]
    if outside:
        raise Failure('%s : %d octets hors de la zone des réglages et modèles 0x%05X-0x%05X (une sauvegarde d\'une autre '
                      'radio se convertit par tools/openroyal_store.py migrate)' % (args.file, len(outside), lo, hi - 1))
    todo = radio.changed(memory, radio.segments(lo, hi), 'comparaison')
    for index, (start, end, wanted) in enumerate(todo, 1):
        radio.program(start, end, wanted)
        progress('écriture : segment %d/%d (0x%05X)' % (index, len(todo), start))
    if todo:
        progress(None)
    print('réglages et modèles écrits et vérifiés (%d segment(s) réécrit(s))' % len(todo))


def cmd_run(radio, args):
    radio.run()
    print('application démarrée')


def module_request(radio, baud, data=b'', off=False):
    whole, modulation = divider(baud)
    return radio.link.request(P['BOOT_MODULE'], bytes([whole & 0xFF, whole >> 8, modulation, P['MODULE_OFF'] if off else 0])
                              + bytes(data), timeout=1.5)


def cmd_module(radio, args):
    module_request(radio, 115200, off=args.off)
    if args.off:
        print('module HF hors tension')
        return
    print('module HF sous tension, rien ne lui est envoyé.')
    print('Un module ExpressLRS ouvre son point d\'accès WiFi après 60 s sans liaison : réseau « ExpressLRS RX » (ou')
    print('« ExpressLRS TX » une fois en émetteur), mot de passe « expresslrs », page http://10.0.0.1/ .')
    print('Il reste sous tension tant que la radio est dans le chargeur ; l\'interrupteur sur arrêt le coupe.')


def open_bridge(radio, baud, options=0):
    whole, modulation = divider(baud)
    radio.link.request(P['BOOT_BRIDGE'], bytes([whole & 0xFF, whole >> 8, modulation, options]))
    time.sleep(0.05)
    radio.link.set_baud(baud)


def cmd_bridge(radio, args):
    if args.module_baud not in SPEEDS:
        raise Failure('débit %d non pris en charge côté PC (%s)' % (args.module_baud, ', '.join(str(b) for b in sorted(SPEEDS))))
    open_bridge(radio, args.module_baud, P['BRIDGE_POWER'])
    print('passerelle ouverte à %d bauds sur %s : la prise est reliée au module HF, sous tension.' % (args.module_baud, radio.link.port))
    print('Pour en sortir : interrupteur de la radio sur arrêt.')


# Séquences du projet ExpressLRS (src/python/BFinitPassthrough.py et bootloader.py) : octets d'accord du chargeur de
# l'ESP8285 s'il est déjà dans son chargeur, puis demande CRSF « bl » qui y fait passer un récepteur en service
ELRS_TRAINING = bytes([0x07, 0x07, 0x12, 0x20]) + bytes([0x55]) * 32
ELRS_BOOTLOADER = bytes([0xEC, 0x04, 0x32, 0x62, 0x6C, 0x0A])
ELRS_RECEIVER_BAUD = 420000


def find_esptool():
    if shutil.which('esptool'):
        return ['esptool'], True
    if shutil.which('esptool.py'):
        return ['esptool.py'], False
    try:
        out = subprocess.run([sys.executable, '-m', 'esptool', 'version'], capture_output=True, text=True, timeout=20)
        if out.returncode == 0:
            return [sys.executable, '-m', 'esptool'], True
    except (OSError, subprocess.TimeoutExpired):
        pass
    return None, True


def cmd_elrs(radio, args):
    if not os.path.isfile(args.file):
        raise Failure('%s : fichier introuvable' % args.file)
    if args.file.endswith('.gz'):
        raise Failure('par la liaison série il faut firmware.bin, non compressé (le .bin.gz est pour le WiFi)')
    tool, dashes = find_esptool()
    if tool is None and not args.dry_run:
        raise Failure('esptool introuvable : « python3 -m pip install esptool », ou relancer avec --dry-run pour ne '
                      'faire qu\'ouvrir la passerelle')
    baud = args.module_baud
    if baud not in SPEEDS:
        raise Failure('débit %d non pris en charge côté PC' % baud)
    print('mise sous tension du module, attente de son démarrage...')
    module_request(radio, ELRS_RECEIVER_BAUD)
    time.sleep(2.0)
    if not args.manual:
        module_request(radio, ELRS_RECEIVER_BAUD, ELRS_TRAINING)
        time.sleep(0.2)
        answer = module_request(radio, ELRS_RECEIVER_BAUD, ELRS_BOOTLOADER)
        text = bytes(b for b in answer if 32 <= b < 127).decode()
        print('demande de passage en chargeur envoyée ; réponse du module : %s' % (repr(text) if text else 'aucune'))
        print('(seul un module en firmware récepteur, sans liaison radio, y répond ; en firmware émetteur, tenir son')
        print(' bouton BOOT enfoncé à la mise sous tension et relancer avec --manual)')
        time.sleep(0.8)  # rien sur la ligne pendant que le module redémarre dans son chargeur
    open_bridge(radio, baud)
    print('passerelle ouverte à %d bauds' % baud)
    radio.link.close()
    if tool is None:
        tool = ['esptool']
    if dashes:
        command = tool + ['--chip', 'esp8266', '--port', radio.link.port, '--baud', str(baud), '--before', 'no-reset',
                          '--after', 'soft-reset'] + (['--no-stub'] if baud < 115200 else []) + ['write-flash', '0x0', args.file]
    else:
        command = tool + ['--chip', 'esp8266', '--port', radio.link.port, '--baud', str(baud), '--before', 'no_reset',
                          '--after', 'soft_reset'] + (['--no-stub'] if baud < 115200 else []) + ['write_flash', '0x0', args.file]
    print(' '.join(command))
    if args.dry_run:
        print('(--dry-run : commande non lancée)')
        return
    code = subprocess.call(command)
    if code:
        raise Failure('esptool a échoué (code %d). Interrupteur sur arrêt, puis recommencer ; en cas d\'échec répété, '
                      'essayer --module-baud 38400' % code)
    print('module programmé. Interrupteur de la radio sur arrêt pour sortir de la passerelle.')


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--port', help='port série du cordon')
    parser.add_argument('--baud', type=int, default=115200, help='débit de travail avec le chargeur (défaut 115200)')
    sub = parser.add_subparsers(dest='command', required=True)
    sub.add_parser('info').set_defaults(func=cmd_info)
    s = sub.add_parser('flash')
    s.add_argument('file')
    s.add_argument('--no-run', action='store_true', help='ne démarre pas l\'application après la mise à jour')
    s.set_defaults(func=cmd_flash)
    s = sub.add_parser('verify')
    s.add_argument('file')
    s.set_defaults(func=cmd_verify)
    s = sub.add_parser('store-read')
    s.add_argument('file')
    s.set_defaults(func=cmd_store_read)
    s = sub.add_parser('store-write')
    s.add_argument('file')
    s.set_defaults(func=cmd_store_write)
    sub.add_parser('run').set_defaults(func=cmd_run)
    s = sub.add_parser('module')
    s.add_argument('--off', action='store_true')
    s.set_defaults(func=cmd_module)
    s = sub.add_parser('bridge')
    s.add_argument('--module-baud', type=int, default=115200)
    s.set_defaults(func=cmd_bridge)
    s = sub.add_parser('elrs')
    s.add_argument('file')
    s.add_argument('--module-baud', type=int, default=115200, help='débit de programmation du module (défaut 115200)')
    s.add_argument('--manual', action='store_true', help='module déjà dans son chargeur (bouton BOOT tenu à la mise sous tension)')
    s.add_argument('--dry-run', action='store_true', help='ouvre la passerelle et affiche la commande esptool sans la lancer')
    s.set_defaults(func=cmd_elrs)
    args = parser.parse_args()
    try:
        radio = Radio(args.port, FIRST_BAUD if args.command in ('bridge', 'elrs', 'module') else args.baud)
        args.func(radio, args)
    except Failure as error:
        print('ERREUR :', error)
        sys.exit(1)
    except OSError as error:
        print('ERREUR : port série :', error)
        sys.exit(1)


if __name__ == '__main__':
    main()
