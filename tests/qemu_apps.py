#!/usr/bin/env python3
"""Teste dos apps do Toca no TipOS real (QEMU): abre, usa e fecha cada um.

Uso: qemu_apps.py <TipOS.iso> <dir-saida>
"""
import re
import sys
import time

sys.path.insert(0, __import__('os').path.dirname(__file__))
from qemu_lib import TipOS  # noqa: E402

t = TipOS(sys.argv[1], sys.argv[2])


def abre(nome_busca, titulo):
    marca = len(t.serial())
    t.tecla('alt-f2'); time.sleep(1.2)
    t.digita(nome_busca); time.sleep(0.6)
    t.tecla('ret')
    ok = t.espera(r'gerenciando .*"' + re.escape(titulo), 25, depois=marca)
    t.confere(f'{titulo} abre pelo Executar', ok)
    return t.conteudo(titulo)


try:
    print('esperando o desktop…')
    t.confere('desktop no ar', t.espera(r'\[toca\] desktop no ar', 150))
    t.espera(r'gerenciando .*"Terminal"', 40)
    time.sleep(2)

    # ---------------- Arquivos
    o = abre('arquivos', 'Arquivos')
    if o:
        ox, oy = o
        t.foto('arquivos-pasta-pessoal')
        t.clique(ox + 88, oy + 82 + 26 + 2 * 30 + 14)            # Temporários
        t.confere('Arquivos navega para o /tmp', t.espera(r'arquivos: abriu /tmp', 10))
        t.clique(ox + 158, oy + 20)                               # Nova pasta
        t.foto('arquivos-dialogo-nova-pasta', 1)
        t.tecla('ret')
        t.confere('Arquivos cria pasta no /tmp', t.espera(r'arquivos: criou a pasta /tmp/Nova pasta', 10))
        t.clique(ox + 256, oy + 20)                               # Novo arquivo
        t.tecla('ret')
        t.confere('Arquivos cria arquivo no /tmp', t.espera(r'arquivos: criou o arquivo /tmp/novo.txt', 10))
        t.foto('arquivos-tmp-com-itens')
        # renomear o novo.txt: 5º item (pastas primeiro: .X11-unix, fontconfig,
        # Nova pasta; depois .X0-lock e novo.txt)
        t.clique(ox + 300, oy + 82 + 22 + 4 * 26 + 13)
        t.tecla('f2'); time.sleep(1)
        t.digita('lista.txt'); t.tecla('ret')   # o nome já vem selecionado
        t.confere('Arquivos renomeia (rename no /tmp)', t.espera(r'arquivos: renomeou /tmp/novo.txt -> /tmp/lista.txt', 10))
        t.foto('arquivos-renomeado')
        # duplo clique abre no Notas
        t.clique(ox + 300, oy + 82 + 22 + 4 * 26 + 13, duplo=True)
        t.confere('arquivo .txt abre no Notas', t.espera(r'gerenciando .*"Notas', 15))
        t.foto('notas-aberto')
        o2 = t.conteudo('Notas')
        if o2:
            nx, ny = o2
            t.clique(nx + 400, ny + 120)
            t.digita('Compras: cenoura para o Pytin')
            t.tecla('ctrl-s')
            t.confere('Notas salva com Ctrl+S', t.espera(r'notas: salvou /tmp/lista.txt', 10))
            t.foto('notas-salvo')

    # ---------------- Calculadora
    o = abre('calculadora', 'Calculadora')
    if o:
        cx, cy = o
        t.foto('calculadora-aberta', 1)
        t.clique(cx + 190, cy + 66)
        t.digita('2+3*4')
        t.foto('calculadora-digitado', 0.5)
        t.tecla('ret')
        t.confere('Calculadora: 2+3*4 = 14', t.espera(r'calculadora: 2\+3\*4 = 14', 10))
        t.clique(cx + 118, cy + 26)                               # aba Científica (77..159)
        t.clique(cx + 190, cy + 66)
        t.digita('sqrt(16)+2^3'); t.tecla('ret')   # trocar de aba limpa a conta
        t.confere('Calculadora científica: sqrt(16)+2^3 = 12', t.espera(r'calculadora: sqrt\(16\)\+2\^3 = 12', 10))
        t.clique(cx + 210, cy + 26)                               # aba Programador
        t.clique(cx + 190, cy + 66)
        t.digita('0xFF & 0b1010'); t.tecla('ret')
        t.confere('Calculadora programador: 0xFF & 0b1010 = 10', t.espera(r'calculadora: 0xFF & 0b1010 = 10', 10))
        t.foto('calculadora-programador')

    # ---------------- Relógio
    o = abre('relogio', 'Relógio')
    if o:
        rx, ry = o
        t.foto('relogio')
        t.clique(rx + 150, ry + 26)                               # Cronômetro
        t.clique(rx + 80, ry + 172)                               # Iniciar
        time.sleep(3)
        t.foto('cronometro', 0.5)

    texto = t.serial()
    t.confere('sem exceção de CPU', 'EXC vec' not in texto)
    t.confere('sem estouro de pilha', 'stack smashing' not in texto)
    erros = re.findall(r'erro X Bad\w+', texto)
    print(f'  erros do protocolo X: {len(erros)} {sorted(set(erros))}')
finally:
    t.encerra()

print('RESULTADO:', 'OK' if not t.falhas else f'{len(t.falhas)} falha(s): {t.falhas}')
sys.exit(1 if t.falhas else 0)
