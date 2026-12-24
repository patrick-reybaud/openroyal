#!/usr/bin/env python3
"""Essai du chargeur sur PC : son binaire tourne dans le simulateur du MSP430F2618 (tools/msp430emu.c), sa liaison
série reliée à un pseudo-terminal, et l'outil de flashage tools/openroyal_flash.py lui parle comme à la radio.

    test_boot.py simulateur chargeur.hex application.hex

Vérifie : la prise de contact, le refus de démarrer une application absente, les zones que le chargeur protège, une
mise à jour complète suivie de sa relecture, une mise à jour qui ne change rien, l'écriture et la relecture des
réglages et modèles, le démarrage de l'application cordon branché, et la passerelle vers le module HF (le module
simulé renvoie ce qu'il reçoit). Le simulateur suit l'heure réelle : l'essai dure une minute environ.

Ce que cet essai ne dit pas : le comportement électrique de la prise (niveaux, débit que supporte l'étage à
transistors de la radio), qui ne se vérifie que sur la radio.
"""
import os
import random
import select
import signal
import subprocess
import sys
import tempfile
import termios
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', '..', '..', 'tools'))
import openroyal_flash as tool  # noqa: E402
from openroyal_flash import P, Failure, Radio, crc16, read_hex  # noqa: E402

failures = 0


def check(condition, text):
    global failures
    if not condition:
        failures += 1
    print('%s  %s' % ('ok   ' if condition else 'ECHEC', text))


class Emulator:
    def __init__(self, binary, images, cord=True):
        self.log = tempfile.NamedTemporaryFile('w+', suffix='.log')
        self.process = subprocess.Popen([binary, '--mcu', 'f2618', '--pty'] + (['--cord'] if cord else []) + images,
                                        stdout=self.log, stderr=subprocess.STDOUT)
        deadline = time.monotonic() + 10
        self.port = None
        while self.port is None and time.monotonic() < deadline:
            self.log.seek(0)
            for line in self.log.read().splitlines():
                if line.startswith('liaison série de la prise multifonction : '):
                    self.port = line.split(' : ')[1]
            time.sleep(0.05)
        if self.port is None:
            sys.exit('le simulateur n\'a pas démarré')

    def stop(self):
        """Arrête le simulateur et rend son compte rendu."""
        self.process.send_signal(signal.SIGTERM)
        self.process.wait(timeout=10)
        self.log.seek(0)
        return self.log.read()


def value_after(report, label):
    """Premier nombre qui suit `label` dans le compte rendu du simulateur."""
    rest = report.split(label, 1)[1]
    return int(rest.split()[0].rstrip(';,'))


def expect_failure(action, text):
    try:
        action()
        check(False, text + ' (accepté)')
    except Failure:
        check(True, text)


def main():
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    binary, boot_hex, app_hex = sys.argv[1:]
    tool.progress = lambda text: None  # pas de compteur à l'écran pendant l'essai
    m = tool.load_map()

    # --- chargeur seul dans la puce : pas d'application
    emulator = Emulator(binary, [boot_hex])
    radio = Radio(emulator.port, 115200)
    check(radio.info['chip'] == 0xF26F and not radio.info['application'], 'prise de contact, application absente')
    check(radio.info['clock'] == P['BOOT_CLOCK_CRYSTAL'], 'horloge sur le quartz, sans défaut d\'oscillateur')
    expect_failure(radio.run, 'refus de démarrer une application absente')
    expect_failure(lambda: radio.erase(m['MAP_BOOT_START']), 'refus d\'effacer le chargeur')
    expect_failure(lambda: radio.write(0xFFFE, b'\x00\x00'), 'refus d\'écrire le vecteur de reset')
    expect_failure(lambda: radio.erase(0x1000), 'refus d\'effacer la mémoire d\'information')
    expect_failure(lambda: radio.write(0x10C0, b'\x00'), 'refus d\'écrire le segment A (étalonnage d\'usine)')
    expect_failure(lambda: radio.erase(m['MAP_FLASH_END']), 'refus d\'effacer au-delà de la flash')
    boot = read_hex(boot_hex)
    lo, hi = tool.boot_range(m) if hasattr(tool, 'boot_range') else (m['MAP_BOOT_START'], 0x10000)
    check(radio.crc(lo, hi - lo) == crc16(bytes(boot.get(a, 0xFF) for a in range(lo, hi))), 'le chargeur se relit intact')

    # --- mise à jour complète
    class Arguments:
        file = app_hex
        no_run = True
    tool.cmd_flash(radio, Arguments)
    app = read_hex(app_hex)
    for start, end in tool.app_ranges(m):
        check(radio.crc(start, end - start) == crc16(bytes(app.get(a, 0xFF) for a in range(start, end))),
              'application relue en 0x%05X-0x%05X' % (start, end - 1))
    check(radio.contact()['application'], 'application reconnue par le chargeur')
    segments = [s for start, end in tool.app_ranges(m) for s in radio.segments(start, end)]
    check(not radio.changed(app, segments, ''), 'une seconde mise à jour n\'a rien à écrire')

    # --- application rendue invalide : son dernier segment effacé, comme au début d'une mise à jour interrompue
    radio.erase(m['MAP_APP_INFO'])
    check(not radio.contact()['application'], 'mise à jour interrompue : plus d\'application valable')
    expect_failure(radio.run, 'le chargeur ne la démarre pas')
    tool.cmd_flash(radio, Arguments)
    check(radio.contact()['application'], 'reprise de la mise à jour : application de nouveau valable')

    # --- réglages et modèles
    lo, hi = tool.store_range(m)
    random.seed(2618)
    store = {lo + offset: random.randrange(256) for offset in range(0, 3 * m['MAP_SEGMENT'])}
    store.update({hi - 16 + offset: offset for offset in range(16)})
    with tempfile.TemporaryDirectory() as directory:
        path = os.path.join(directory, 'memoires.hex')
        tool.write_hex(path, store)

        class Store:
            file = path
        tool.cmd_store_write(radio, Store)
        back = os.path.join(directory, 'relues.hex')
        Store.file = back
        tool.cmd_store_read(radio, Store)
        check({a: b for a, b in read_hex(back).items()} == {a: b for a, b in store.items() if b != 0xFF},
              'réglages et modèles écrits puis relus à l\'identique')
    for start, end in tool.app_ranges(m):
        check(radio.crc(start, end - start) == crc16(bytes(app.get(a, 0xFF) for a in range(start, end))),
              'l\'application n\'a pas bougé (0x%05X)' % start)

    # --- démarrage de l'application, cordon toujours branché
    radio.run()
    radio.link.close()
    time.sleep(2.5)
    report = emulator.stop()
    check(value_after(report, 'passages du chargeur à l\'application : ') == 1, 'application démarrée par le chargeur')
    check(value_after(report, '\n  écran : ') > 0, 'l\'application a dessiné son écran')
    line = report.split('\n  prise multifonction')[1].splitlines()[0]
    check(' reçus, 0 perdus' in line, 'aucun octet perdu par le chargeur (prise multifonction' + line + ')')

    # --- cordon branché, application présente : le chargeur garde la main ; passerelle vers le module HF
    emulator = Emulator(binary, [boot_hex, app_hex])
    radio = Radio(emulator.port, 19200)
    check(radio.info['application'], 'cordon branché à la mise en marche : le chargeur répond, application présente')
    answer = tool.module_request(radio, 420000, tool.ELRS_BOOTLOADER)
    check(tool.ELRS_BOOTLOADER[-3:] in answer, 'octets envoyés au module, sa réponse est rendue')
    tool.open_bridge(radio, 115200)
    fd = radio.link.fd
    random.seed(1)
    data = bytes(random.randrange(256) for _ in range(12000))
    got, sent, deadline = b'', 0, time.monotonic() + 15
    while (sent < len(data) or len(got) < len(data)) and time.monotonic() < deadline:
        readable, writable, _ = select.select([fd], [fd] if sent < len(data) else [], [], 0.2)
        if writable:
            sent += os.write(fd, data[sent:sent + 512])
        if readable:
            got += os.read(fd, 4096)
    check(got == data, 'passerelle : %d octets d\'une traite, revenus identiques du module simulé' % len(data))
    radio.link.close()
    emulator.stop()

    # --- sans cordon : l'application démarre seule
    emulator = Emulator(binary, [boot_hex, app_hex], cord=False)
    time.sleep(1.5)
    report = emulator.stop()
    check(value_after(report, 'passages du chargeur à l\'application : ') == 1, 'sans cordon : application démarrée')

    # --- cordon vu, mais personne ne parle : l'application démarre après 30 s (temps simulé, sans attendre)
    for seconds, starts, text in ((25, 0, 'cordon vu, PC muet : le chargeur attend encore à 25 s'),
                                  (35, 1, 'cordon vu, PC muet : application démarrée à 35 s')):
        out = subprocess.run([binary, '--mcu', 'f2618', '--cord', '--full', str(seconds), boot_hex, app_hex],
                             capture_output=True, text=True).stdout
        check(value_after(out, 'passages du chargeur à l\'application : ') == starts, text)

    print('essai du chargeur : %s' % ('tout passe' if not failures else '%d échec(s)' % failures))
    sys.exit(1 if failures else 0)


if __name__ == '__main__':
    main()
