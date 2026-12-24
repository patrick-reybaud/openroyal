#!/usr/bin/env python3
"""Essai de tools/msp430_bmp.py sans sonde ni radio : une fausse sonde Black Magic, sur un pseudo-terminal, répond au
protocole série de GDB pour un MSP430F2618 simulé (mémoire, segments de flash, mémoire d'information protégée).

    test_msp430_bmp.py chargeur.hex application.hex memoires.hex

Vérifie l'enchaînement d'une première programmation : identification, refus d'une application sans chargeur,
écriture des trois zones en une fois, relecture, mise à jour de l'application seule (les autres zones ne bougent
pas), effacement des réglages, sauvegarde et restauration.

Ce que cet essai ne dit pas : le dialogue JTAG lui-même (firmware de la sonde, décalages de 20 bits), qui ne se
vérifie que sonde branchée sur la radio : `msp430_bmp.py info`, puis `selftest`.
"""
import os
import subprocess
import sys
import tempfile
import threading

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import msp430_bmp as bmp  # noqa: E402
from add_crc import write_hex  # noqa: E402  (firmware/openroyal/tools, ajouté au chemin par msp430_bmp)

FLASH_START, FLASH_END = 0x3100, 0x20000
failures = 0


def check(condition, text):
    global failures
    if not condition:
        failures += 1
    print('%s  %s' % ('ok   ' if condition else 'ECHEC', text))


class FakeProbe(threading.Thread):
    """Sonde Black Magic et MSP430F2618 simulés."""

    def __init__(self):
        super().__init__(daemon=True)
        self.master, slave = os.openpty()
        self.port = os.ttyname(slave)
        self.memory = bytearray(b'\xff' * 0x20000)
        self.memory[0x10C0:0x1100] = bytes(range(64))       # étalonnage d'usine : ne doit jamais changer
        self.erased = self.written = 0
        self.violations = []

    def run(self):
        buffer = b''
        while True:
            try:
                data = os.read(self.master, 65536)
            except OSError:
                return
            if not data:
                return
            buffer += data
            while b'$' in buffer and b'#' in buffer[buffer.index(b'$'):]:
                start = buffer.index(b'$')
                end = buffer.index(b'#', start)
                if len(buffer) < end + 3:
                    break
                packet, buffer = buffer[start + 1:end], buffer[end + 3:]
                os.write(self.master, b'+')
                self.handle(packet)

    def send(self, payload):
        if isinstance(payload, str):
            payload = payload.encode()
        os.write(self.master, b'$' + payload + b'#' + b'%02x' % (sum(payload) & 0xFF))

    def handle(self, packet):
        if packet.startswith(b'qRcmd,'):
            command = bytes.fromhex(packet[6:].decode()).decode()
            if command.startswith('msp430_scan'):
                text = 'Target voltage: 3.3V\nAvailable Targets:\nNo. Att Driver\n 1      MSP430F26x (F26F) MSP430\n'
                self.send(b'O' + text.encode().hex().encode())
            elif command.startswith('version'):
                self.send(b'O' + b'Black Magic Probe (fausse sonde)\n'.hex().encode())
            self.send('OK')
        elif packet.startswith(b'vAttach'):
            self.send('T05')
        elif packet[:1] == b'm':
            address, length = (int(x, 16) for x in packet[1:].split(b','))
            self.send(self.memory[address:address + length].hex())
        elif packet.startswith(b'vFlashErase:'):
            address, length = (int(x, 16) for x in packet[12:].split(b','))
            if address < FLASH_START or address + length > FLASH_END:
                self.violations.append('effacement hors de la flash principale : 0x%05X' % address)
            self.memory[address:address + length] = b'\xff' * length
            self.erased += 1
            self.send('OK')
        elif packet.startswith(b'vFlashWrite:'):
            head, data = packet[12:].split(b':', 1)
            address = int(head, 16)
            out, escaped = bytearray(), False
            for byte in data:
                if escaped:
                    out.append(byte ^ 0x20)
                    escaped = False
                elif byte == 0x7D:
                    escaped = True
                else:
                    out.append(byte)
            if address < FLASH_START or address + len(out) > FLASH_END:
                self.violations.append('écriture hors de la flash principale : 0x%05X' % address)
            for offset, byte in enumerate(out):
                self.memory[address + offset] &= byte       # une flash ne sait que passer des bits à 0
            self.written += len(out)
            self.send('OK')
        elif packet.startswith(b'vFlashDone'):
            self.send('OK')
        elif packet[:1] == b'D':
            self.send('OK')
        else:
            self.send('')


def run(probe, *arguments):
    result = subprocess.run([sys.executable, os.path.join(HERE, 'msp430_bmp.py'), '--port', probe.port] + list(arguments),
                            capture_output=True, text=True)
    return result.returncode, result.stdout + result.stderr


def matches(probe, image):
    return all(probe.memory[address] == byte for address, byte in image.items())


def main():
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    boot_hex, app_hex, store_hex = sys.argv[1:]
    boot, app, store = (bmp.read_ihex(path) for path in (boot_hex, app_hex, store_hex))
    probe = FakeProbe()
    probe.start()

    code, out = run(probe, 'info')
    check(code == 0 and 'F26F' in out, 'identification du MSP430F2618')

    code, out = run(probe, 'flash', app_hex)
    check(code != 0 and 'chargeur' in out and probe.written == 0, 'application refusée dans une puce sans chargeur')

    code, out = run(probe, 'flash', boot_hex, app_hex, store_hex)
    check(code == 0, 'chargeur, application, réglages et modèles écrits en une fois')
    check(matches(probe, boot) and matches(probe, app) and matches(probe, store), 'les trois zones se relisent')
    check(probe.memory[0xFFFE] | probe.memory[0xFFFF] << 8 == boot[0xFFFE] | boot[0xFFFF] << 8, 'vecteur de reset : celui du chargeur')
    for name, path in (('chargeur', boot_hex), ('application', app_hex), ('réglages et modèles', store_hex)):
        code, out = run(probe, 'verify', path)
        check(code == 0 and 'identique' in out, 'verify : ' + name)

    # Mise à jour de l'application seule : un octet changé, les autres zones ne bougent pas
    with tempfile.TemporaryDirectory() as directory:
        changed = dict(app)
        free = min(a for a in changed if 0x4000 <= a < 0xE000)
        changed[free] = 0x42 if app[free] != 0x42 else 0x24
        path = os.path.join(directory, 'application_modifiee.hex')
        write_hex(path, changed)  # image à trous : seuls les octets de l'application y figurent
        before = (probe.erased, bytes(probe.memory[0xF000:0x10000]), bytes(probe.memory[0x1A000:0x20000]))
        code, out = run(probe, 'flash', path)
        check(code == 0 and probe.memory[free] == changed[free], 'mise à jour de l\'application seule')
        check(probe.erased - before[0] == 1, 'un seul segment réécrit pour un octet changé')
        check(bytes(probe.memory[0xF000:0x10000]) == before[1] and bytes(probe.memory[0x1A000:0x20000]) == before[2],
              'chargeur, réglages et modèles intacts')

        code, out = run(probe, 'verify', app_hex)
        check(code != 0 and 'DIFFÉRENT' in out, 'verify signale l\'écart avec l\'ancienne image')

        # Sauvegarde, effacement des réglages, restauration
        dump = os.path.join(directory, 'sauvegarde.hex')
        code, out = run(probe, 'dump', dump)
        check(code == 0 and os.path.getsize(os.path.splitext(dump)[0] + '.bin') == 0x1F000, 'sauvegarde de 0x1000 à 0x1FFFF')
        saved = bytes(probe.memory)
        code, out = run(probe, 'flash', app_hex, '--erase-user')
        check(code == 0 and probe.memory[0x1A000:0x20000].count(0xFF) == 0x6000, 'réglages et modèles effacés par --erase-user')
        code, out = run(probe, 'restore', dump)
        check(code == 0 and bytes(probe.memory[0x3100:]) == saved[0x3100:], 'restauration à l\'identique')

    code, out = run(probe, 'selftest')
    check(code == 0 and 'essai réussi' in out, 'selftest sur le dernier segment, vierge')
    check(bytes(probe.memory[0x10C0:0x1100]) == bytes(range(64)), 'mémoire d\'information jamais touchée')
    check(not probe.violations, 'aucune écriture hors de la flash principale' + (' : ' + probe.violations[0] if probe.violations else ''))

    print('essai de l\'outil de sonde : %s' % ('tout passe' if not failures else '%d échec(s)' % failures))
    sys.exit(1 if failures else 0)


if __name__ == '__main__':
    main()
