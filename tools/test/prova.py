#!/usr/bin/env python3
"""Runs one scenario of tools/test/scenari in Dolphin and checks the log.

    tools/test/prova.py <scenario> [--dol FILE] [--out DIR] [--dolphin FILE]

The test build (make TEST=1 -> executables/wiimc-test.dol) reads the
scenario from the SD card (apps/wiimcplus/test/scenario.txt) and plays its
presses itself (source/main/testmode.cpp). This script:
  1. makes Dolphin's SD card: the app as in the release, plus the scenario
     and the files its "file-sd" lines ask for;
  2. starts the test servers its "server" lines name (server.sh);
  3. starts Dolphin on a virtual screen (Xvfb), with a USB Gecko in slot B:
     every message of WiiMC+ comes here through it, live;
  4. acts on the "[TEST] ..." lines: "foto" takes a picture of the screen,
     "host" runs server.sh (switch a test server off or on), "fine" stops;
  5. checks the log against "atteso" / "vietato" and says PASSATA or FALLITA.

Everything goes to <out>/<scenario>/ (default /home/claude/prove): log.txt
(WiiMC+'s messages, with the seconds since the start), foto/*.png,
striscia.png (the pictures side by side), sd/ (the SD card after the run,
with the logs WiiMC+ wrote there), dolphin.txt, esito.txt.

Exit status: 0 passed, 1 failed, 2 could not run.
"""
import argparse
import re
import os
import shutil
import signal
import socket
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.realpath(__file__))
REPO = os.path.realpath(os.path.join(HERE, '..', '..'))
APP = 'apps/wiimcplus'
DISPLAY = ':77'
GECKO_PORTS = range(55020, 55030)   # Dolphin's USB Gecko: the first free port from 55020

# lines the console plays (testmode.cpp) and lines for this script
WII_COMMANDS = {'aspetta', 'aspetta-log', 'premi', 'punta', 'puntatore-via', 'trema', 'scendi-al-clic', 'misura-tremolio', 'rete-persa', 'rete-persa-dispositivo', 'rete-bloccata', 'taglia-salvataggio', 'leggi-salvato', 'punta-riga', 'punta-area', 'punta-sezione', 'punta-pulsante', 'rete-giu', 'internet-giu', 'internet-prova', 'attesa-rete', 'video-bloccato', 'video-bloccato-sempre', 'telecomando-spento',
                'foto', 'host', 'segna', 'fine', 'registra'}
HOST_COMMANDS = {'schermo', 'durata', 'file-sd', 'impostazione', 'server', 'atteso', 'vietato', 'massimo', 'descrizione'}
BUTTONS = {'A', 'B', '1', '2', 'PIU', 'MENO', 'HOME', 'SU', 'GIU', 'SINISTRA', 'DESTRA'}


class Scenario:
    def __init__(self, path):
        self.path = path
        self.name = os.path.splitext(os.path.basename(path))[0]
        self.duration = 180
        self.wide = False       # 'schermo 16:9': the Wii set to 16:9 (photos 854x480)
        self.sd_files = []      # (from, to)
        self.settings = []      # (name, value) in settings.default.xml
        self.servers = []
        self.expected = []
        self.forbidden = []
        self.at_most = []       # (n, text)
        self.errors = []
        with open(path, encoding='utf-8') as f:
            for n, line in enumerate(f, 1):
                self._line(n, line.strip())

    def _line(self, n, line):
        if not line or line.startswith('#'):
            return
        word, _, rest = line.partition(' ')
        rest = rest.strip()
        if word not in WII_COMMANDS | HOST_COMMANDS:
            self.errors.append(f'riga {n}: comando sconosciuto "{word}"')
        elif word == 'schermo':
            if rest not in ('4:3', '16:9'):
                self.errors.append(f'riga {n}: schermo 4:3 o 16:9')
            self.wide = rest == '16:9'
        elif word == 'durata':
            self.duration = int(rest)
        elif word == 'file-sd':
            src, _, dst = rest.partition(' ')
            self.sd_files.append((src, dst.strip() or os.path.basename(src)))
        elif word == 'impostazione':
            name, _, value = rest.partition(' ')
            self.settings.append((name, value.strip()))
        elif word == 'server':
            self.servers += rest.split()
        elif word == 'atteso':
            self.expected.append(rest)
        elif word == 'massimo':
            n, _, text = rest.partition(' ')
            self.at_most.append((int(n), text.strip()))
        elif word == 'vietato':
            self.forbidden.append(rest)
        elif word == 'premi':
            keys = rest.split()[0] if rest else ''
            if not keys or any(k.upper() not in BUTTONS for k in keys.split('+')):
                self.errors.append(f'riga {n}: tasto sconosciuto "{keys}"')
        elif word in ('aspetta', 'aspetta-log'):
            if not rest.split() or not rest.split()[0].isdigit():
                self.errors.append(f'riga {n}: manca il tempo in millisecondi')


def host_address():
    return subprocess.run(['hostname', '-I'], capture_output=True, text=True).stdout.split()[0]


def make_sd(sc, dol, sd):
    shutil.rmtree(sd, ignore_errors=True)
    app = os.path.join(sd, APP)
    os.makedirs(os.path.join(app, 'test'))
    shutil.copy(dol, os.path.join(app, 'boot.dol'))
    hbc = os.path.join(REPO, 'hbc')
    for name in os.listdir(hbc):
        src = os.path.join(hbc, name)
        if os.path.isdir(src):
            shutil.copytree(src, os.path.join(app, name))
        else:
            shutil.copy(src, app)
    # @HOST@ in the scenario too ("internet-prova @HOST@")
    with open(sc.path, encoding='utf-8') as f:
        text = f.read().replace('@HOST@', host_address())
    with open(os.path.join(app, 'test', 'scenario.txt'), 'w', encoding='utf-8') as f:
        f.write(text)
    for src, dst in sc.sd_files:
        full = src if os.path.isabs(src) else os.path.join(HERE, src)
        if not os.path.exists(full):
            full = os.path.join(REPO, src)
        target = os.path.join(app, dst)
        os.makedirs(os.path.dirname(target), exist_ok=True)
        if os.path.isdir(full):
            shutil.copytree(full, target, dirs_exist_ok=True)
        elif full.endswith(('.xml', '.txt', '.m3u', '.pls')):
            # @HOST@: this machine's address, where the test servers listen
            with open(full, encoding='utf-8') as f:
                text = f.read().replace('@HOST@', host_address())
            with open(target, 'w', encoding='utf-8') as f:
                f.write(text)
        else:
            shutil.copy(full, target)


def apply_settings(sc, sd):
    # "impostazione <name> <value>": a value of settings.default.xml on the SD
    if not sc.settings:
        return
    path = os.path.join(sd, APP, 'settings.default.xml')
    with open(path, encoding='utf-8') as f:
        text = f.read()
    for name, value in sc.settings:
        value = value.replace('@HOST@', host_address()) # an address of the test servers
        new, n = re.subn(r'(<setting name="%s" value=")[^"]*' % re.escape(name), r'\g<1>' + value, text)
        if n == 0:
            # not in the file (a setting newer than it): added to the first section,
            # the program reads it wherever it is
            line = '<setting name="%s" value="%s" />\n' % (name, value.replace('&', '&amp;').replace('"', '&quot;'))
            new, n = re.subn(r'(<section [^>]*>\n)', lambda m: m.group(1) + line, text, count=1)
        if n != 1:
            sys.exit(f'prova: impostazione {name} non trovata in settings.default.xml')
        text = new
    with open(path, 'w', encoding='utf-8') as f:
        f.write(text)


def dolphin_config(user, sd):
    shutil.rmtree(user, ignore_errors=True)
    cfg = os.path.join(user, 'Config')
    os.makedirs(cfg)
    # PROVA_AUDIO=1: Dolphin writes the sound to dolphin/Dump/Audio/dspdump.wav
    dump_audio = 'DumpAudio = True\n' if os.environ.get('PROVA_AUDIO') else ''
    with open(os.path.join(cfg, 'Dolphin.ini'), 'w') as f:
        f.write(f"""[Core]
WiiSDCard = True
WiiSDCardEnableFolderSync = True
SlotB = 7
SIDevice0 = 0
WiimoteContinuousScanning = False
CPUThread = True
[Interface]
ConfirmStop = False
UsePanicHandlers = False
[Display]
RenderToMain = False
RenderWindowXPos = 0
RenderWindowYPos = 0
RenderWindowWidth = 640
RenderWindowHeight = 480
[DSP]
Backend = No Audio Output
{dump_audio}[Analytics]
Enabled = False
PermissionAsked = True
[General]
UseDiscordPresence = False
WiiSDCardSyncFolder = {sd}/
""")
    with open(os.path.join(cfg, 'GFX.ini'), 'w') as f:
        f.write('[Settings]\nAspectRatio = 3\n')   # stretched to the 640x480 window
    with open(os.path.join(cfg, 'Logger.ini'), 'w') as f:
        f.write('[Logs]\nOSREPORT = True\n[Options]\nWriteToFile = True\nVerbosity = 3\n')


def find_dolphin(given):
    for path in (given, os.environ.get('DOLPHIN'), '/home/claude/dolphin/squashfs-root/usr/bin/dolphin-emu'):
        if path and os.access(path, os.X_OK):
            return path
    sys.exit('prova: Dolphin non trovato (--dolphin, o estrai l\'AppImage con tools-extra/dolphin-prova.sh)')


def server_cmd(args, log):
    script = os.path.join(HERE, 'server.sh')
    r = subprocess.run(['sh', script] + args, capture_output=True, text=True)
    log(f'[HOST] server.sh {" ".join(args)} -> {r.returncode} {r.stdout.strip()} {r.stderr.strip()}')


# 'schermo 16:9': the Wii still makes a 640x480 picture, squeezed, and a 16:9
# TV stretches it; the photos are stretched the same way (854x480)
SHOT_WIDE = False


def screenshot(path):
    wide = ['-vf', 'scale=854:480'] if SHOT_WIDE else []
    subprocess.run(['ffmpeg', '-loglevel', 'error', '-y', '-f', 'x11grab', '-video_size', '640x480',
                    '-i', DISPLAY + '+0,0', '-frames:v', '1'] + wide + [path])


def record(path, seconds):
    """every frame of the screen for a while, in the background (one-frame glitches)"""
    return subprocess.Popen(['ffmpeg', '-loglevel', 'error', '-y', '-f', 'x11grab', '-framerate', '60',
                             '-video_size', '640x480', '-i', DISPLAY + '+0,0', '-t', str(seconds),
                             '-c:v', 'libx264', '-preset', 'ultrafast', '-qp', '0', path])


def connect_gecko(dolphin, deadline):
    while time.time() < deadline and dolphin.poll() is None:
        for port in GECKO_PORTS:
            try:
                s = socket.create_connection(('127.0.0.1', port), timeout=1)
                s.settimeout(0.5)
                return s
            except OSError:
                pass
        time.sleep(0.5)
    return None


def run(sc, dol, out, dolphin_bin):
    os.makedirs(out, exist_ok=True)
    for name in ('foto', 'sd', 'dolphin'):
        shutil.rmtree(os.path.join(out, name), ignore_errors=True)
    os.makedirs(os.path.join(out, 'foto'))
    sd = os.path.join(out, 'sd')
    user = os.path.join(out, 'dolphin')
    make_sd(sc, dol, sd)
    apply_settings(sc, sd)
    dolphin_config(user, sd)
    global SHOT_WIDE
    SHOT_WIDE = sc.wide

    logf = open(os.path.join(out, 'log.txt'), 'w', encoding='utf-8', errors='replace')
    t0 = time.time()
    lines = []

    def log(text):
        stamp = f'{time.time() - t0:7.1f} '
        logf.write(stamp + text + '\n')
        logf.flush()
        lines.append(text)

    for s in sc.servers:
        server_cmd(['accendi', s], log)

    # a Dolphin or Xvfb left by a run that was stopped would take the USB
    # Gecko port or the screen: this run would then hear nothing
    subprocess.run(['pkill', '-f', 'dolphin-emu'], capture_output=True)
    subprocess.run(['pkill', '-f', 'Xvfb ' + DISPLAY], capture_output=True)
    time.sleep(0.5)

    xvfb = subprocess.Popen(['Xvfb', DISPLAY, '-screen', '0', '1024x768x24', '-nocursor'],
                            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    time.sleep(1.5)
    env = dict(os.environ, DISPLAY=DISPLAY, QT_QPA_PLATFORM='xcb', LIBGL_ALWAYS_SOFTWARE='1',
               XDG_RUNTIME_DIR='/tmp/rt')
    os.makedirs('/tmp/rt', exist_ok=True)
    dlog = open(os.path.join(out, 'dolphin.txt'), 'w')
    # 4:3 console like the user's (SYSCONF), or 16:9 ('schermo 16:9')
    dolphin = subprocess.Popen([dolphin_bin, '-u', user, '-b', '-C', 'SYSCONF.IPL.AR=' + ('True' if sc.wide else 'False'),
                                '-e', os.path.join(sd, APP, 'boot.dol')],
                               env=env, stdout=dlog, stderr=subprocess.STDOUT, start_new_session=True,
                               cwd=out) # it sometimes writes files where it starts: here, not in the repository (25/11)
    deadline = t0 + sc.duration
    gecko = connect_gecko(dolphin, min(deadline, time.time() + 60))
    finished = False
    shots = []
    if not gecko:
        log('[HOST] nessuna connessione alla USB Gecko di Dolphin')
    else:
        buf = b''
        while time.time() < deadline and dolphin.poll() is None and not finished:
            try:
                data = gecko.recv(65536)
                if not data:
                    break
                buf += data
            except socket.timeout:
                continue
            except OSError:
                break
            while b'\n' in buf:
                raw, buf = buf.split(b'\n', 1)
                text = raw.decode('utf-8', 'replace').rstrip('\r')
                log(text)
                if text.startswith('[TEST] foto '):
                    name = text[len('[TEST] foto '):].strip() or f'{len(shots) + 1:02d}'
                    path = os.path.join(out, 'foto', f'{len(shots) + 1:02d}-{name}.png')
                    screenshot(path)
                    shots.append(path)
                elif text.startswith('[TEST] registra '):
                    parts = text[len('[TEST] registra '):].split()
                    secs = int(parts[0]) if parts and parts[0].isdigit() else 10
                    name = parts[1] if len(parts) > 1 else 'video'
                    record(os.path.join(out, 'foto', name + '.mkv'), secs)
                elif text.startswith('[TEST] host '):
                    server_cmd(text[len('[TEST] host '):].split(), log)
                elif text.startswith('[TEST] fine') or text.startswith('[TEST] scenario over'):
                    finished = True
        if time.time() >= deadline:
            log(f'[HOST] tempo scaduto ({sc.duration} s)')
    if dolphin.poll() is not None and not finished:
        log(f'[HOST] Dolphin si e\' chiuso da solo (codice {dolphin.returncode})')

    # stop: Dolphin presses POWER (ConfirmStop off) and writes the SD folder back
    if dolphin.poll() is None:
        os.killpg(dolphin.pid, signal.SIGTERM)
        try:
            dolphin.wait(30)
        except subprocess.TimeoutExpired:
            os.killpg(dolphin.pid, signal.SIGKILL)
            log('[HOST] Dolphin non si fermava: chiuso a forza (la SD potrebbe non essere aggiornata)')
    xvfb.terminate()
    for s in sc.servers:
        server_cmd(['spegni', s], log)
    if gecko:
        gecko.close()
    if shots:
        subprocess.run(['convert'] + shots + ['+append', os.path.join(out, 'striscia.png')])

    # checks
    problems = []
    if not finished:
        problems.append('lo scenario non e\' arrivato alla fine')
    for l in lines:
        if l.startswith('[TEST] TIMEOUT') or l.startswith('[TEST] FAIL'):
            problems.append(l[len('[TEST] '):])
        if 'Exception' in l and 'occurred' in l:
            problems.append('crash: ' + l)
    # the console's own messages: the [TEST] lines repeat the texts waited for
    whole = '\n'.join(l for l in lines if not l.startswith('[TEST] '))
    for e in sc.expected:
        if e not in whole:
            problems.append(f'atteso ma non visto: "{e}"')
    for n, text in sc.at_most:
        seen = whole.count(text)
        if seen > n:
            problems.append(f'"{text}" visto {seen} volte, al massimo {n}')
    for v in sc.forbidden:
        if v in whole:
            problems.append(f'vietato ma visto: "{v}"')
    verdict = 'PASSATA' if not problems else 'FALLITA'
    report = [f'{sc.name}: {verdict} ({time.time() - t0:.0f} s, {len(shots)} foto)'] + ['  - ' + p for p in problems]
    with open(os.path.join(out, 'esito.txt'), 'w') as f:
        f.write('\n'.join(report) + '\n')
    print('\n'.join(report))
    logf.close()
    return 0 if not problems else 1


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('scenario', help='nome in tools/test/scenari o percorso di un file')
    ap.add_argument('--dol', default=os.path.join(REPO, 'executables', 'wiimc-test.dol'))
    ap.add_argument('--out', default='/home/claude/prove')
    ap.add_argument('--dolphin')
    a = ap.parse_args()
    path = a.scenario
    if not os.path.exists(path):
        path = os.path.join(HERE, 'scenari', a.scenario + '.txt')
    if not os.path.exists(path):
        sys.exit(f'prova: scenario {a.scenario} non trovato')
    if not os.path.exists(a.dol):
        print(f'prova: {a.dol} non trovato (make TEST=1)')
        return 2
    sc = Scenario(path)
    if sc.errors:
        print('\n'.join(sc.errors))
        return 2
    return run(sc, a.dol, os.path.join(a.out, sc.name), find_dolphin(a.dolphin))


if __name__ == '__main__':
    sys.exit(main())
