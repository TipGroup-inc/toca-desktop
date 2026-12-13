"""qemu_lib.py — auxiliares dos testes do Toca no TipOS real (QEMU).

Boota a ISO com o monitor do QEMU num socket e oferece mouse, teclado,
capturas e espera por linhas do serial. Usado por qemu_interacao.py e
qemu_apps.py.
"""
import os
import re
import socket
import subprocess
import time

from PIL import Image

TECLAS = {' ': 'spc', '-': 'minus', '.': 'dot', '/': 'slash', '"': 'shift-apostrophe', "'": 'apostrophe',
          ',': 'comma', ':': 'shift-semicolon', '_': 'shift-minus', '+': 'shift-equal', '*': 'shift-8',
          '(': 'shift-9', ')': 'shift-0', '=': 'equal', '<': 'shift-comma', '>': 'shift-dot',
          '^': 'shift-6', '&': 'shift-7', '|': 'shift-backslash', '~': 'shift-grave_accent', '%': 'shift-5'}


class TipOS:
    def __init__(self, iso, saida, ram='1024M'):
        self.saida = saida
        os.makedirs(saida, exist_ok=True)
        self.sock = f'/tmp/toca-teste-{os.getpid()}.sock'
        self.serial_arq = os.path.join(saida, 'serial.log')
        self.qemu = subprocess.Popen([
            'qemu-system-x86_64', '-boot', 'order=d', '-cdrom', iso, '-m', ram, '-vga', 'std', '-no-reboot',
            '-serial', f'file:{self.serial_arq}', '-display', 'none', '-monitor', f'unix:{self.sock},server,nowait'])
        for _ in range(50):
            if os.path.exists(self.sock):
                break
            time.sleep(0.1)
        self.mon = socket.socket(socket.AF_UNIX)
        self.mon.connect(self.sock)
        self.mon.settimeout(2)
        self.passos = 0
        self.falhas = []

    def serial(self):
        try:
            return open(self.serial_arq, 'rb').read().decode('utf-8', 'replace')
        except FileNotFoundError:
            return ''

    def espera(self, padrao, limite=60, depois=None):
        t0 = time.time()
        while time.time() - t0 < limite:
            txt = self.serial()
            if depois is not None:
                txt = txt[depois:]
            if re.search(padrao, txt):
                return True
            if self.qemu.poll() is not None:
                return False
            time.sleep(0.4)
        return False

    def cmd(self, c, pausa=0.15):
        self.mon.send((c + '\n').encode())
        time.sleep(pausa)
        try:
            self.mon.recv(65536)
        except socket.timeout:
            pass

    def mouse(self, x, y):
        for _ in range(6):
            self.cmd('mouse_move -200 -200', 0.12)
        dx, dy = x, y
        while dx or dy:
            sx = max(-40, min(40, dx)); sy = max(-40, min(40, dy))
            self.cmd(f'mouse_move {sx} {sy}', 0.12)
            dx -= sx; dy -= sy
        time.sleep(0.3)

    def clique(self, x, y, botao=1, duplo=False, pausa=1.0):
        self.mouse(x, y)
        mask = {1: 1, 2: 4, 3: 2}[botao]
        for _ in range(2 if duplo else 1):
            self.cmd(f'mouse_button {mask}', 0.08)
            self.cmd('mouse_button 0', 0.12)
        time.sleep(pausa)

    def arrasta(self, x0, y0, x1, y1):
        self.mouse(x0, y0)
        self.cmd('mouse_button 1', 0.3)
        dx, dy = x1 - x0, y1 - y0
        passos = max(abs(dx), abs(dy)) // 20 + 1
        for k in range(passos):
            self.cmd(f'mouse_move {dx // passos} {dy // passos}', 0.15)
        self.cmd('mouse_button 0', 0.8)

    def tecla(self, k, pausa=0.25):
        self.cmd(f'sendkey {k}', pausa)

    def digita(self, txt):
        for ch in txt:
            if ch.isalpha() and ch.isupper():
                self.tecla('shift-' + ch.lower(), 0.12)
            elif ch.isalnum():
                self.tecla(ch, 0.12)
            else:
                self.tecla(TECLAS[ch], 0.12)

    def foto(self, nome, espera_s=1.5):
        time.sleep(espera_s)
        self.passos += 1
        ppm = os.path.join(self.saida, f'{self.passos:02d}-{nome}.ppm')
        self.cmd(f'screendump {ppm}', 1.5)
        png = ppm[:-4] + '.png'
        Image.open(ppm).save(png)
        os.remove(ppm)
        print(f'  captura {os.path.basename(png)}')
        return png

    def confere(self, desc, ok):
        print(('  ok   ' if ok else '  FALHA ') + desc)
        if not ok:
            self.falhas.append(desc)

    def janela(self, titulo):
        """(largura, altura, x, y) da última janela gerenciada com esse título."""
        m = re.findall(r'gerenciando 0x[0-9a-f]+ "' + re.escape(titulo) + r'" (\d+)x(\d+) em \((-?\d+),(-?\d+)\)', self.serial())
        return tuple(map(int, m[-1])) if m else None

    def conteudo(self, titulo):
        """canto do conteúdo (x, y) da janela: frame + (BORDA, ALT_TITULO)."""
        j = self.janela(titulo)
        return (j[2] + 4, j[3] + 26) if j else None

    def encerra(self):
        try:
            if self.qemu.poll() is None:
                self.cmd('quit', 0.5)
        except OSError:
            pass
        try:
            self.qemu.wait(timeout=10)
        except Exception:
            self.qemu.kill()
        try:
            os.remove(self.sock)
        except OSError:
            pass
