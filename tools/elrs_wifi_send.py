#!/usr/bin/env python3
"""Envoie une image ExpressLRS au module de la baie HF par son WiFi, en l'alimentant par la sonde.

    elrs_wifi_send.py firmware.bin.gz [--attente 600] [--adresse 10.0.0.1] [--sans-sonde] [--journal fichier]

Pourquoi par la sonde : radio en émission, le module (en firmware récepteur) n'ouvre pas son WiFi ; alimenté sans
qu'on lui parle, il l'ouvre au bout de 60 s (constaté le 24/12/2026). L'outil arrête donc le processeur de la radio,
met le module sous tension avec sa ligne série au repos, et attend.

Déroulement :
  1. le module est mis sous tension ; au bout d'une minute il ouvre le réseau « ExpressLRS RX » (mot de passe
     « expresslrs ») ;
  2. À FAIRE À LA MAIN : connecter ce Mac à ce réseau (menu WiFi). L'outil, qui interroge http://10.0.0.1 toutes les
     deux secondes, le voit aussitôt ;
  3. il note le firmware en place, envoie l'image comme le fait l'outil officiel d'ExpressLRS, confirme si le module
     signale que la cible diffère (c'est attendu : récepteur vers émetteur) ;
  4. il garde le module sous tension 60 s de plus : l'ESP8285 recopie l'image à son redémarrage, il ne faut pas le
     couper pendant ce temps ; puis il coupe le module et relâche la radio.
Le réseau du module disparaît à son redémarrage : le Mac revient de lui-même sur son réseau habituel.
Tout est écrit dans le journal (défaut : sauvegardes/elrs/envoi_wifi.log), à relire ensuite.
"""
import argparse
import json
import os
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
ROOT = os.path.abspath(os.path.join(HERE, '..'))
P1OUT, P1DIR, P2OUT, P2DIR, P3IN, P3OUT, P3DIR = 0x21, 0x22, 0x29, 0x2A, 0x18, 0x19, 0x1A

LOG = None


def say(text):
    line = '%s  %s' % (time.strftime('%H:%M:%S'), text)
    print(line, flush=True)
    if LOG:
        LOG.write(line + '\n')
        LOG.flush()


def write(rsp, address, value):
    rsp.expect_ok('M%x,1:%02x' % (address, value), 'écriture 0x%02X' % address)


def module_on(port):
    import contextlib
    import io
    import msp430_bmp as bmp
    with contextlib.redirect_stdout(io.StringIO()):
        rsp = bmp.connect(port)
    write(rsp, P1OUT, 0x44); write(rsp, P1DIR, 0xE7)   # périphériques alimentés, comme en marche
    write(rsp, P2OUT, 0x00); write(rsp, P2DIR, 0x07)   # P2.3 en entrée : elle partage la ligne d'émission
    write(rsp, P3OUT, 0x40); write(rsp, P3DIR, 0x40)   # ligne d'émission tenue au repos haut
    write(rsp, P2OUT, 0x01)                             # HF_EN : module sous tension
    return bmp, rsp


def module_alive(rsp):
    return rsp.read_mem(P1DIR, 1)[0] == 0xE7


def module_off(bmp, rsp):
    try:
        write(rsp, P2OUT, 0x00)
    finally:
        bmp.disconnect(rsp)


def http_get(address, path, seconds=2):
    try:
        out = subprocess.run(['curl', '-s', '-m', str(seconds), 'http://%s/%s' % (address, path)],
                             capture_output=True, timeout=seconds + 3)
        return out.stdout if out.returncode == 0 else None
    except subprocess.TimeoutExpired:
        return None


def post(address, uri, fields, size=None):
    """Même requête que l'outil officiel (upload_via_esp8266_backpack.py). Rend (statut, message)."""
    with tempfile.NamedTemporaryFile(suffix='.json', delete=False) as answer:
        path = answer.name
    command = ['curl', '-s', '--max-time', '90', '-o', path]
    if size is not None:
        command += ['--header', 'X-FileSize: %d' % size]
    for field in fields:
        command += ['-F', field]
    try:
        code = subprocess.run(command + ['http://%s/%s' % (address, uri)], timeout=120).returncode
        text = open(path).read()
    finally:
        os.unlink(path)
    if code != 0:
        return 'erreur', 'curl a rendu %d' % code
    try:
        reply = json.loads(text)
        return reply.get('status', '?'), str(reply.get('msg', ''))
    except ValueError:
        return 'erreur', 'réponse inattendue : %r' % text[:200]


def main():
    global LOG
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('image')
    parser.add_argument('--attente', type=float, default=600.0, help='secondes à attendre le réseau du module')
    parser.add_argument('--adresse', default='10.0.0.1')
    parser.add_argument('--sans-sonde', action='store_true', help='le module est alimenté autrement')
    parser.add_argument('--port', help='port série GDB de la sonde')
    parser.add_argument('--journal', default=os.path.join(ROOT, 'sauvegardes', 'elrs', 'envoi_wifi.log'))
    parser.add_argument('--pause', type=float, default=60.0, help='secondes sous tension après l\'envoi')
    args = parser.parse_args()
    if not args.image.endswith('.bin.gz') or not os.path.isfile(args.image):
        raise SystemExit('image attendue : un fichier firmware.bin.gz existant')
    size = os.path.getsize(args.image)
    os.makedirs(os.path.dirname(os.path.abspath(args.journal)), exist_ok=True)
    LOG = open(args.journal, 'a')
    say('--- envoi de %s (%d octets) vers %s' % (args.image, size, args.adresse))

    bmp = rsp = None
    result = 1
    try:
        if not args.sans_sonde:
            bmp, rsp = module_on(args.port)
            say('module sous tension par la sonde, ligne série au repos ; son WiFi s\'ouvre dans une minute')
        say('en attente de http://%s : connecter ce Mac au réseau « ExpressLRS RX », mot de passe « expresslrs »' % args.adresse)
        start = time.time()
        page = None
        while time.time() - start < args.attente:
            if rsp is not None and not module_alive(rsp):
                raise SystemExit('la puce de la radio a été réinitialisée (radio éteinte ?) : module hors tension, abandon')
            page = http_get(args.adresse, 'target')
            if page:
                break
            time.sleep(2.0)
        if not page:
            say('ABANDON : le module n\'a pas répondu en %d s. Rien n\'a été envoyé.' % args.attente)
            return 1
        say('le module répond après %d s. Firmware en place : %s' % (time.time() - start, page.decode('utf-8', 'replace')[:300]))

        status, message = post(args.adresse, 'update', ['data=@%s' % args.image], size)
        say('réponse à l\'envoi : %s — %s' % (status, message[:300]))
        if status == 'mismatch':
            # Attendu : l'image est celle d'un émetteur, le module est un récepteur, sur le même circuit
            status, message = post(args.adresse, 'forceupdate?action=confirm', [])
            say('réponse à la confirmation : %s — %s' % (status, message[:300]))
        if status != 'ok':
            say('ÉCHEC : le module a refusé l\'image. Il garde son firmware actuel.')
            return 1
        say('IMAGE ACCEPTÉE. Le module redémarre et recopie l\'image : il reste sous tension %d s, ne rien débrancher.' % args.pause)
        time.sleep(args.pause)
        again = http_get(args.adresse, 'target')
        say('après redémarrage : %s' % (again.decode('utf-8', 'replace')[:300] if again else
                                         'plus de réponse à cette adresse (normal : son réseau a changé de nom)'))
        result = 0
        return 0
    finally:
        if rsp is not None:
            module_off(bmp, rsp)
            say('module coupé, radio relâchée')
        say('--- fin (%s)' % ('réussi' if result == 0 else 'non abouti'))


if __name__ == '__main__':
    sys.exit(main())
