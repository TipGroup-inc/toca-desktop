#!/usr/bin/env python3
"""Gera build/manual.c com os tópicos do Toca Manual.

Cada tópico vem de docs/manual/*.md (em ordem) e, por último, de
docs/PINCEL.md. O texto vai como string C; quem formata é o app.
Uso: gerar_manual.py <raiz-do-repo> <saida.c>
"""
import glob
import os
import sys

raiz, saida = sys.argv[1], sys.argv[2]
arquivos = sorted(glob.glob(os.path.join(raiz, 'docs', 'manual', '*.md'))) + [os.path.join(raiz, 'docs', 'PINCEL.md')]


def c(s):
    return '"' + s.replace('\\', '\\\\').replace('"', '\\"').replace('\n', '\\n"\n    "') + '"'


with open(saida, 'w') as f:
    f.write('/* Gerado por tools/gerar_manual.py a partir de docs/manual e docs/PINCEL.md. */\n')
    f.write('const char *const manual_topicos[][2] = {\n')
    for a in arquivos:
        txt = open(a, encoding='utf-8').read().strip()
        titulo = txt.splitlines()[0].lstrip('# ').strip()
        f.write(f'    {{ {c(titulo)},\n    {c(txt)} }},\n')
    f.write('};\n')
    f.write(f'const int manual_n = {len(arquivos)};\n')
print('manual ok:', len(arquivos), 'tópicos')
