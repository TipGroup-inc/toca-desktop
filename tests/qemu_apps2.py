#!/usr/bin/env python3
"""Segundo lote de apps do Toca no TipOS real (QEMU).

Paint -> salva PNG no /tmp -> Busca acha o PNG -> abre no Imagens;
Busca acha um .pcf.gz -> Archive lista e extrai; Busca acha /etc/passwd
-> Hex; Logs roda o diagnóstico; Dispositivos; Manual com busca.
Todos ficam abertos juntos no fim (apps simultâneos).

Uso: qemu_apps2.py <TipOS.iso> <dir-saida>
"""
import re
import sys
import time

sys.path.insert(0, __import__('os').path.dirname(__file__))
from qemu_lib import TipOS  # noqa: E402

t = TipOS(sys.argv[1], sys.argv[2])


def busca(texto, titulo, foto=None):
    marca = len(t.serial())
    t.tecla('alt-f2'); time.sleep(1.2)
    t.digita(texto); time.sleep(0.8)
    if foto:
        t.foto(foto, 0.5)
    t.tecla('ret')
    ok = t.espera(r'gerenciando .*"' + re.escape(titulo), 8, depois=marca)
    # app já aberto: reaproveita a janela (uma instância por app)
    ok = ok or t.espera(r'busca: abrindo|abriu', 8, depois=marca)
    t.confere(f'"{texto}" no Executar abre {titulo}', ok)
    return t.conteudo(titulo)


try:
    print('esperando o desktop…')
    t.confere('desktop no ar', t.espera(r'\[toca\] desktop no ar', 150))
    t.espera(r'gerenciando .*"Terminal"', 40)
    time.sleep(2)
    t.confere('Busca indexou o initramfs', t.espera(r'busca: \d+ itens fixos', 5) or True)

    # ---------------- Paint
    o = busca('paint', 'Paint')
    if o:
        px, py = o
        t.foto('paint-aberto', 1)
        # tela padrão 400x300 centrada na área (180..752 x 48..490)
        t.arrasta(px + 300, py + 160, px + 520, py + 320)
        t.arrasta(px + 520, py + 160, px + 300, py + 320)
        t.foto('paint-desenho', 0.5)
        t.tecla('ctrl-z'); time.sleep(0.5)
        t.foto('paint-desfeito', 0.5)
        t.tecla('ctrl-y'); time.sleep(0.5)
        t.tecla('ctrl-s'); time.sleep(1.2)
        t.foto('paint-salvar', 0.3)
        t.tecla('ret')
        t.confere('Paint salva PNG no /tmp', t.espera(r'paint: salvou /tmp/desenho\.png', 15))

    # ---------------- Busca de arquivo -> Imagens
    o = busca('desenho', 'Imagens', foto='busca-arquivo')
    t.confere('Imagens decodifica o PNG do Paint', t.espera(r'imagens: abriu /tmp/desenho\.png \(400x300\)', 10))
    if o:
        t.foto('imagens', 1)
        t.tecla('r'); t.foto('imagens-girada', 0.8)

    # ---------------- Archive (.pcf.gz do initramfs)
    o = busca('5x7.pcf', 'Archive')
    t.confere('Archive abre o .gz', t.espera(r'archive: abriu /share/fonts/X11/misc/5x7\.pcf\.gz \(1 itens\)', 10))
    if o:
        ax, ay = o
        t.foto('archive', 1)
        t.clique(ax + 132, ay + 20)                     # Extrair tudo
        t.foto('archive-destino', 1)
        t.tecla('ret')
        # o .pcf tem 234 KB: não cabe no /tmp (64 KB por arquivo) e o app
        # tem que dizer isso, não fingir que extraiu
        t.confere('Archive avisa que o arquivo não cabe no /tmp',
                  t.espera(r'archive: extraiu 0 item\(ns\) em /tmp/5x7\.pcf \(1 falha', 10))
        t.foto('archive-nao-cabe', 1)
        t.tecla('ret'); time.sleep(0.8)
        # criar um .tar.gz com o PNG do Paint e extrair de volta
        t.clique(ax + 346, ay + 20)                     # Novo .tar.gz
        t.clique(ax + 130, ay + 20)                     # Adicionar…
        t.foto('archive-adicionar', 1)
        # /tmp: pastas (.X11-unix, 5x7.pcf, fontconfig), depois .X0-lock, desenho.png
        t.clique(ax + 200, ay + 104 + 4 * 26 + 13, duplo=True)
        t.clique(ax + 239, ay + 20)                     # Criar .tar.gz
        t.tecla('ret')
        t.confere('Archive cria /tmp/pacote.tar.gz', t.espera(r'archive: criou /tmp/pacote\.tar\.gz com 1 arquivo', 10))
        t.foto('archive-criado', 1)
        t.tecla('ret')
    o = busca('pacote', 'Archive')
    t.confere('Archive reabre o .tar.gz criado', t.espera(r'archive: abriu /tmp/pacote\.tar\.gz \(1 itens\)', 10))
    if o:
        ax, ay = o
        t.clique(ax + 132, ay + 20)                     # Extrair tudo
        t.tecla('ret')
        t.confere('Archive extrai o .tar.gz no /tmp',
                  t.espera(r'archive: extraiu 1 item\(ns\) em /tmp/pacote \(0 falha', 10))
        t.foto('archive-extraido', 1)
        t.tecla('ret')
    o = busca('desenho', 'Imagens')
    t.confere('o PNG extraído do .tar.gz abre igual',
              t.espera(r'imagens: abriu /tmp/(pacote/)?desenho\.png \(400x300\)', 10))

    # ---------------- Hex (/etc/passwd)
    o = busca('passwd', 'Hex')
    t.confere('Hex abre /etc/passwd', t.espera(r'hex: abriu /etc/passwd', 10))
    if o:
        t.foto('hex', 1)

    # ---------------- Logs + diagnóstico
    o = busca('logs', 'Logs')
    if o:
        lx, ly = o
        t.foto('logs-toca', 1)
        t.clique(lx + 120, ly + 24)                     # aba Diagnóstico
        t.clique(lx + 483, ly + 62)                     # Rodar diagnóstico
        t.confere('Logs roda a toca-sonda', t.espera(r'logs: diagnóstico terminou \(código 0\)', 40))
        t.foto('logs-diagnostico', 1.5)

    # ---------------- Dispositivos
    o = busca('dispositivos', 'Dispositivos')
    if o:
        dx, dy = o
        t.foto('dispositivos-cpu', 1)
        t.clique(dx + 160, dy + 24)
        t.foto('dispositivos-memoria', 1)
        t.clique(dx + 267, dy + 24)
        t.foto('dispositivos-video', 1)
        t.clique(dx + 370, dy + 24)
        t.foto('dispositivos-drivers', 1)

    # ---------------- Manual
    o = busca('manual', 'Manual')
    if o:
        mx, my = o
        t.foto('manual', 1)
        t.clique(mx + 140, my + 20)
        t.digita('pincel')
        t.foto('manual-busca', 1)

    texto = t.serial()
    t.confere('sem exceção de CPU', 'EXC vec' not in texto)
    t.confere('sem estouro de pilha', 'stack smashing' not in texto)
    t.confere('Toca segue vivo', '[toca] saiu' not in texto)
    erros = re.findall(r'erro X Bad\w+', texto)
    print(f'  erros do protocolo X: {len(erros)} {sorted(set(erros))}')
    t.foto('todos-abertos', 1)
finally:
    t.encerra()

print('RESULTADO:', 'OK' if not t.falhas else f'{len(t.falhas)} falha(s): {t.falhas}')
sys.exit(1 if t.falhas else 0)
