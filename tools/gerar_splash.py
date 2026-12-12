#!/usr/bin/env python3
"""Gera splash.h: a tela de boot do TipOS desenhada pelo tipsh.

O tipsh escreve direto no /dev/fb0 enquanto o X sobe. Este script
compõe o Pytin e os textos sobre a cor de fundo (sem alfa: o tipsh só
copia os pixels) e exporta arrays em C.

Uso: gerar_splash.py <dir-fontes-noto> <saida.h>
"""
import os
import sys

from PIL import Image, ImageDraw, ImageFont

RAIZ = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FONTES = sys.argv[1] if len(sys.argv) > 1 else '/usr/share/fonts/noto'
SAIDA = sys.argv[2] if len(sys.argv) > 2 else os.path.join(RAIZ, 'build', 'splash.h')
FUNDO = (16, 26, 51)          # 0x101a33, o mesmo que o Toca põe na raiz


def compoe(im):
    base = Image.new('RGBA', im.size, FUNDO + (255,))
    base.alpha_composite(im)
    return base.convert('RGB')


def texto(txt, fonte, tam, cor):
    ft = ImageFont.truetype(os.path.join(FONTES, fonte), tam)
    x0, y0, x1, y1 = ft.getbbox(txt)
    im = Image.new('RGBA', (x1 - x0 + 4, y1 - y0 + 4), (0, 0, 0, 0))
    ImageDraw.Draw(im).text((2 - x0, 2 - y0), txt, font=ft, fill=cor)
    return compoe(im)


def pytin(tam):
    im = Image.open(os.path.join(RAIZ, 'assets', 'pytin.png')).convert('RGBA')
    im = im.crop(im.getbbox())
    w, h = im.size
    lado = max(w, h)
    q = Image.new('RGBA', (lado, lado), (0, 0, 0, 0))
    q.paste(im, ((lado - w) // 2, (lado - h) // 2))
    return compoe(q.resize((tam, tam), Image.LANCZOS))


def emite(f, nome, im):
    w, h = im.size
    f.write(f'#define {nome.upper()}_W {w}\n#define {nome.upper()}_H {h}\n')
    f.write(f'static const unsigned int {nome}_px[{w * h}] = {{\n')
    px = [0xff000000 | (r << 16) | (g << 8) | b for r, g, b in im.getdata()]
    for k in range(0, len(px), 10):
        f.write('  ' + ','.join(f'0x{v:08x}' for v in px[k:k + 10]) + ',\n')
    f.write('};\n\n')


def main():
    os.makedirs(os.path.dirname(SAIDA), exist_ok=True)
    with open(SAIDA, 'w') as f:
        f.write('/* Gerado por toca-desktop/tools/gerar_splash.py — não edite.\n'
                ' * Tela de boot do TipOS (Pytin + marca), já composta sobre o fundo. */\n')
        f.write('#ifndef TIPOS_SPLASH_H\n#define TIPOS_SPLASH_H\n')
        f.write('#define SPLASH_FUNDO 0xff%02x%02x%02xu\n\n' % FUNDO)
        emite(f, 'splash_pytin', pytin(176))
        emite(f, 'splash_marca', texto('TipOS', 'NotoSans-Bold.ttf', 44, (255, 255, 255, 255)))
        emite(f, 'splash_sub', texto('iniciando o Toca Desktop…', 'NotoSans-Regular.ttf', 16,
                                     (180, 196, 224, 255)))
        f.write('#endif\n')
    print('splash ok:', SAIDA)


if __name__ == '__main__':
    main()
