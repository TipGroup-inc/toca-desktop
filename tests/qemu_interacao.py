#!/usr/bin/env python3
"""Teste de interação do Toca Desktop no TipOS real (QEMU).

Boota a ISO, espera o Toca anunciar "desktop no ar" no serial e usa o
monitor do QEMU para mexer o mouse e teclar, como uma pessoa faria.
Cada passo salva uma captura de tela em <saida>/NN-nome.png e o teste
falha se o serial mostrar exceção (EXC vec) ou panic do kernel.

Uso: qemu_interacao.py <TipOS.iso> <dir-saida> [--rapido]
"""
import os
import re
import socket
import subprocess
import sys
import time

from PIL import Image

ISO = sys.argv[1]
SAIDA = sys.argv[2]
RAPIDO = '--rapido' in sys.argv
os.makedirs(SAIDA, exist_ok=True)
SOCK = f'/tmp/toca-teste-{os.getpid()}.sock'
SERIAL = os.path.join(SAIDA, 'serial.log')

qemu = subprocess.Popen([
    'qemu-system-x86_64', '-boot', 'order=d', '-cdrom', ISO, '-m', '1024M', '-vga', 'std',
    '-no-reboot', '-serial', f'file:{SERIAL}', '-display', 'none',
    '-monitor', f'unix:{SOCK},server,nowait'])

falhas = []
passos = 0


def serial():
    try:
        return open(SERIAL, 'rb').read().decode('utf-8', 'replace')
    except FileNotFoundError:
        return ''


def espera(padrao, limite=120):
    t0 = time.time()
    while time.time() - t0 < limite:
        if re.search(padrao, serial()):
            return True
        if qemu.poll() is not None:
            return False
        time.sleep(0.5)
    return False


for _ in range(50):
    if os.path.exists(SOCK):
        break
    time.sleep(0.1)
mon = socket.socket(socket.AF_UNIX)
mon.connect(SOCK)
mon.settimeout(2)


def cmd(c, pausa=0.15):
    mon.send((c + '\n').encode())
    time.sleep(pausa)
    try:
        mon.recv(65536)
    except socket.timeout:
        pass


pos = [512, 384]


def mouse(x, y):
    """Move o ponteiro para (x, y) absoluto: encosta no canto e anda."""
    for _ in range(6):
        cmd('mouse_move -200 -200', 0.12)
    dx, dy = x, y
    while dx or dy:
        sx = max(-40, min(40, dx)); sy = max(-40, min(40, dy))
        cmd(f'mouse_move {sx} {sy}', 0.12)
        dx -= sx; dy -= sy
    pos[0], pos[1] = x, y
    time.sleep(0.3)


def clique(x, y, botao=1, duplo=False):
    mouse(x, y)
    mask = {1: 1, 2: 4, 3: 2}[botao]
    for _ in range(2 if duplo else 1):
        cmd(f'mouse_button {mask}', 0.08)
        cmd('mouse_button 0', 0.12)
    time.sleep(1.0)
    m = re.findall(r'clique \d em \((-?\d+),(-?\d+)\)', serial())
    if m:
        rx, ry = int(m[-1][0]), int(m[-1][1])
        print(f'    clique pedido em ({x},{y}), o Toca viu em ({rx},{ry})')


def tecla(k, pausa=0.25):
    cmd(f'sendkey {k}', pausa)


TECLAS = {' ': 'spc', '-': 'minus', '.': 'dot', '/': 'slash', '"': 'shift-apostrophe',
          "'": 'apostrophe', ',': 'comma', ':': 'shift-semicolon', '_': 'shift-minus'}


def digita(txt):
    for ch in txt:
        if ch.isalpha() and ch.isupper():
            tecla('shift-' + ch.lower(), 0.12)
        elif ch.isalnum():
            tecla(ch, 0.12)
        else:
            tecla(TECLAS[ch], 0.12)


def foto(nome, espera_s=1.5):
    global passos
    time.sleep(espera_s)
    passos += 1
    ppm = os.path.join(SAIDA, f'{passos:02d}-{nome}.ppm')
    cmd(f'screendump {ppm}', 1.5)
    png = ppm[:-4] + '.png'
    Image.open(ppm).save(png)
    os.remove(ppm)
    print(f'  captura {os.path.basename(png)}')
    return png


def confere(desc, ok):
    print(('  ok   ' if ok else '  FALHA ') + desc)
    if not ok:
        falhas.append(desc)


try:
    print('esperando o desktop…')
    if espera(r'iniciando o Toca Desktop', 120):
        foto('tela-de-boot', 5)
    confere('Toca anuncia "desktop no ar"', espera(r'\[toca\] desktop no ar', 150))
    confere('terminal gerenciado pelo Toca', espera(r'gerenciando .*"Terminal"', 60))
    foto('desktop-inicial', 3)

    clique(24, 748)
    foto('menu-pytin')
    tecla('esc')

    tecla('alt-f2')
    time.sleep(1.5)
    foto('executar')
    digita('mon')
    foto('executar-sugestoes')
    tecla('ret')
    confere('Monitor aberto pelo Executar', espera(r'gerenciando .*"Monitor do sistema"', 20))
    foto('monitor', 3)

    clique(60, 330, duplo=True)  # ícone Configurações na mesa
    confere('Central de Configurações aberta', espera(r'gerenciando .*"Central de Configura', 20))
    foto('central-aparencia', 2)
    m = re.findall(r'gerenciando 0x[0-9a-f]+ "Central de Configurações" (\d+)x(\d+) em \((-?\d+),(-?\d+)\)', serial())
    if m:
        cw, ch, fx, fy = map(int, m[-1])
        ox, oy = fx + 4, fy + 26           # canto do conteúdo (BORDA, ALT_TITULO)
        clique(ox + 90, oy + 121)          # seção Notificações
        foto('central-notificacoes')
        clique(ox + 319, oy + 133)         # Enviar notificação de teste
        confere('notificação de teste', espera(r'notificação: Olá do Pytin!', 15))
        foto('notificacao-teste', 1)
        clique(ox + 90, oy + 33)           # seção Aparência
        clique(ox + 306, oy + 99)          # destaque Cenoura
        foto('destaque-cenoura', 2)
        clique(ox + 232, oy + 99)          # volta ao Azul Toca
        cmd('mouse_button 0')
        clique(fx + 300, fy + 12, duplo=True)  # duplo clique no título: maximiza
        foto('central-maximizada', 2)
        clique(300, 12, duplo=True)            # restaura
        foto('central-restaurada', 2)
        # arrasta a janela pela barra de título
        mouse(fx + 300, fy + 12)
        cmd('mouse_button 1', 0.3)
        for _ in range(6):
            cmd('mouse_move 20 15', 0.25)
        cmd('mouse_button 0', 0.6)
        foto('central-arrastada', 1.5)
        nx, ny = fx + 120, fy + 90
        clique(nx + cw + 8 - 18, ny + 13)      # botão fechar
        time.sleep(1.5)
        confere('Central fechada pelo botão', 'solta' in serial() and 'Central de Configurações' in serial().split('solta')[-1][:80])
    else:
        falhas.append('geometria da Central não apareceu no log')

    # notificação vinda de um programa: digitada no terminal
    m = re.findall(r'gerenciando 0x[0-9a-f]+ "Terminal" (\d+)x(\d+) em \((-?\d+),(-?\d+)\)', serial())
    if m:
        tw, th, tx, ty = map(int, m[-1])
        clique(200, 748)                   # botão "Terminal" na barra de tarefas
        foto('terminal-em-foco', 1)
        digita('toca-notifica "Ola" "do terminal"')
        tecla('ret')
        confere('toca notifica pelo terminal', espera(r'notificação: Ola .* do terminal', 20))
        foto('notifica-terminal', 1)

    tecla('ctrl-f2')
    foto('area-2')
    tecla('ctrl-f1')
    foto('area-1-de-volta')

    clique(600, 600, botao=3)  # clique direito no fundo
    foto('menu-contexto')
    tecla('esc')

    clique(60, 420, duplo=True)  # Sobre o TipOS
    confere('Sobre aberto', espera(r'gerenciando .*"Sobre o TipOS"', 20))
    foto('sobre', 2)

    tecla('alt-tab')
    foto('alt-tab')

    tecla('ctrl-alt-delete')
    time.sleep(2)
    foto('dialogo-sair', 1)
    m = re.findall(r'clique', serial())
    clique(512 - 260 + 150 + 55, (768 - 40 - 250) // 2 + 104 + 48)   # botão Desligar
    t0 = time.time()
    while qemu.poll() is None and time.time() - t0 < 25:
        time.sleep(0.5)
    confere('Desligar pelo diálogo desliga a máquina', qemu.poll() is not None and 'desligando' in serial())

    texto = serial()
    confere('sem exceção de CPU no serial', 'EXC vec' not in texto)
    confere('sem estouro de pilha detectado', 'stack smashing' not in texto)
    confere('sem panic do kernel', 'panic' not in texto.lower() or 'panic!(' in texto)
    erros_x = re.findall(r'erro X Bad\w+', texto)
    print(f'  erros do protocolo X: {len(erros_x)} {sorted(set(erros_x))}')
finally:
    try:
        if qemu.poll() is None:
            cmd('quit', 0.5)
    except OSError:
        pass
    qemu.wait(timeout=10)
    try:
        os.remove(SOCK)
    except OSError:
        pass

print('RESULTADO:', 'OK' if not falhas else f'{len(falhas)} falha(s): {falhas}')
sys.exit(1 if falhas else 0)
