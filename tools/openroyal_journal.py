#!/usr/bin/env python3
"""Relit par la sonde le journal de diagnostic des redémarrages d'OpenRoyal (firmware compilé avec TRACE=1).

    openroyal_journal.py [--elf application.elf] [--wait secondes] [--port P]

Le journal est tenu par le firmware dans une zone de RAM que les resets n'effacent pas (firmware/openroyal/src/trace.h,
src/hal.c). Il donne, pour les derniers démarrages, la cause du reset inscrite par la puce (IFG1) et où en était le
firmware quand il s'est arrêté ; puis le nombre de vies terminées à chaque repère.

Déroulement : le scan de la sonde remet la puce à zéro, le firmware tourne `--wait` secondes (4 par défaut), puis la
sonde s'attache et lit la RAM. Les deux derniers démarrages du journal sont donc ceux de cette lecture.
L'adresse du journal vient du fichier .elf : il doit être celui de l'image qui est dans la radio.
Image de diagnostic flashée le 24/12/2026 : firmware/archive/openroyal-app_0.10_journal_20261224.elf (défaut).
Pour en refaire une : make -C firmware/openroyal/app EXTRA="-DTRACE=1", puis ./scripts/flash.sh <image.hex>.
"""
import argparse
import os
import struct
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import msp430_bmp as bmp  # noqa: E402

ROOT = os.path.join(HERE, '..')
NM = os.path.join(ROOT, 'toolchain', 'msp430-gcc-9.3.1.11_macos', 'bin', 'msp430-elf-nm')
DEFAULT_ELF = os.path.join(ROOT, 'firmware', 'archive', 'openroyal-app_0.10_journal_20261224.elf')
RAM_START, RAM_END = 0x1100, 0x3100
MAGIC = 0x4A54
BOOTS = 8
LIFE = '<BBHHHHBBH'   # stage, isr, ticks, extra, tx, rx, last_rx, ifg1, fctl3 : trace_life_s
SIZE = 4 + 14 + BOOTS * 14 + 32 + 8

STAGES = {0xFF: 'journal vierge', 1: 'main (avant la fin de board_init)', 2: 'veille au démarrage', 3: 'boucle principale',
          4: 'init : ports et horloges faits', 5: 'init : écran démarré', 6: 'init : interface', 7: 'init : entrées',
          8: 'init : mélodie lancée', 9: 'init : mémoires parcourues', 13: 'init : app_init fait',
          10: 'HF : avant ouverture série', 11: 'HF : module sous tension', 12: 'HF : en service',
          20: 'arrêt décidé : interrupteur', 21: 'arrêt décidé : accu'}


def stage_name(stage):
    if stage == 0xFF:
        return STAGES[stage]
    if stage & 0x80:
        return 'INTERRUPTION SANS ROUTINE, vecteur %d' % (stage & 0x7F)
    return STAGES.get(stage & 0x3F, 'repère %d' % (stage & 0x3F)) + (' + reset de fin de veille' if stage & 0x40 else '')


def cause(ifg1):
    names = [name for bit, name in ((0, 'chien de garde ou fin de veille (WDTIFG)'), (2, 'mise sous tension (PORIFG)'),
                                    (3, 'broche de reset (RSTIFG)'), (4, 'NMI')) if ifg1 >> bit & 1]
    return ', '.join(names) or 'aucune inscrite : reset par la sonde, ou autre'


def journal_address(elf):
    out = subprocess.run([NM, '-n', elf], capture_output=True, text=True, check=True).stdout
    for line in out.splitlines():
        parts = line.split()
        if len(parts) == 3 and parts[2] == 'trace_journal':
            return int(parts[0], 16)
    raise SystemExit('%s : pas de journal dans cette image (elle n\'est pas compilée avec TRACE=1)' % elf)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--elf', default=DEFAULT_ELF)
    parser.add_argument('--wait', type=float, default=4.0)
    parser.add_argument('--port')
    args = parser.parse_args()
    address = journal_address(args.elf)

    rsp = bmp.connect(args.port, attach=False)
    time.sleep(args.wait)
    answer = rsp.cmd('vAttach;1', 20.0)
    if answer[:1] not in (b'T', b'S'):
        rsp.close()
        raise SystemExit('attachement refusé : %r' % answer)
    try:
        data = rsp.read_mem(address & ~1, SIZE + 2)[address & 1:][:SIZE]
    finally:
        bmp.disconnect(rsp)

    magic, count = struct.unpack('<HH', data[:4])
    if magic != MAGIC:
        raise SystemExit('pas de journal à l\'adresse 0x%04X (lu 0x%04X) : le fichier .elf n\'est pas celui de l\'image '
                         'qui est dans la radio, ou cette image n\'a pas de journal' % (address, magic))
    stage, isr, ticks, extra, tx, rx, last_rx, _, _ = struct.unpack(LIFE, data[4:18])
    print('%d démarrages notés. Vie en cours : %s, vue à %d ms, accu %.2f V, %d octets émis vers le module, %d reçus'
          % (count, stage_name(stage), ticks, extra / 100, tx, rx))
    shown = min(count, BOOTS)
    for index in range(count - shown, count):
        slot = 18 + 14 * (index % BOOTS)
        stage, isr, ticks, extra, tx, rx, last_rx, ifg1, fctl3 = struct.unpack(LIFE, data[slot:slot + 14])
        print('  démarrage %3d, cause : %s%s' % (index + 1, cause(ifg1), ' ; écriture en flash sans mot de passe' if fctl3 & 4 else ''))
        print('      vie d\'avant : %s, vue à %d ms, %d octets émis, %d reçus%s'
              % (stage_name(stage), ticks, tx, rx, {0: '', 1: ', morte dans l\'interruption d\'émission',
                                                    2: ', morte dans l\'interruption de réception'}.get(isr, '')))
    deaths = data[130:162]
    by_pin, wake_at, sleep_at, off_at = struct.unpack('<HHHH', data[162:170])
    print('resets par la broche de reset : %d' % by_pin)
    print('dernier arrêt décidé au démarrage n° %d, dernière mise en veille au n° %d, dernière remise en marche au n° %d '
          '(0 : jamais)' % (off_at, sleep_at, wake_at))
    print('vies terminées par repère : ' + ', '.join('%s : %d%s' % (stage_name(i), n, ' ou plus' if n == 255 else '')
                                                     for i, n in enumerate(deaths) if n))


if __name__ == '__main__':
    try:
        main()
    except bmp.ProbeError as error:
        raise SystemExit('ERREUR : %s' % error)
