#!/usr/bin/env python3
"""Gera build/assets.c: atlas de fontes, ícones e o mascote Pytin.

Tudo é desenhado aqui (ícones originais do Toca) ou derivado de arquivos
com licença livre:
  - Noto Sans (SIL Open Font License 1.1) -> fontes rasterizadas
  - assets/pytin.png (mascote do TipOS, colorido por tools/colorir_pytin.py)

Uso: gerar_assets.py <dir-fontes-noto> <saida.c>
Os pixels saem em ARGB pré-multiplicado (o formato do pincel e do RENDER).
"""
import math
import os
import sys

from PIL import Image, ImageDraw, ImageFilter, ImageFont

RAIZ = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FONTES = sys.argv[1] if len(sys.argv) > 1 else '/usr/share/fonts/noto'
SAIDA = sys.argv[2] if len(sys.argv) > 2 else os.path.join(RAIZ, 'build', 'assets.c')

S = 256  # tela de desenho dos ícones (reduzida depois, com antialias)


# ---------------------------------------------------------------- utilidades
def grad(tam, c1, c2, vertical=True):
    """Imagem RGBA com degradê linear de c1 para c2."""
    w, h = tam
    g = Image.new('RGBA', (w, h))
    px = g.load()
    n = h if vertical else w
    for i in range(n):
        t = i / max(1, n - 1)
        c = tuple(int(c1[k] + (c2[k] - c1[k]) * t) for k in range(4))
        if vertical:
            for x in range(w):
                px[x, i] = c
        else:
            for y in range(h):
                px[i, y] = c
    return g


def forma(img, caixa, raio, c1, c2, contorno=None, larg=6):
    """Retângulo arredondado preenchido com degradê vertical."""
    x0, y0, x1, y1 = caixa
    m = Image.new('L', img.size, 0)
    ImageDraw.Draw(m).rounded_rectangle(caixa, raio, fill=255)
    g = grad((img.size[0], y1 - y0 + 1), c1, c2)
    camada = Image.new('RGBA', img.size, (0, 0, 0, 0))
    camada.paste(g, (0, y0))
    img.paste(camada, (0, 0), m)
    if contorno:
        ImageDraw.Draw(img).rounded_rectangle(caixa, raio, outline=contorno, width=larg)


def elipse_grad(img, caixa, c1, c2, contorno=None, larg=6):
    m = Image.new('L', img.size, 0)
    ImageDraw.Draw(m).ellipse(caixa, fill=255)
    g = grad((img.size[0], caixa[3] - caixa[1] + 1), c1, c2)
    camada = Image.new('RGBA', img.size, (0, 0, 0, 0))
    camada.paste(g, (0, caixa[1]))
    img.paste(camada, (0, 0), m)
    if contorno:
        ImageDraw.Draw(img).ellipse(caixa, outline=contorno, width=larg)


def sombra(img, desloc=8, raio=10, alfa=90):
    """Sombra suave embaixo do desenho (dá o ar 'detalhado' do KDE)."""
    a = img.split()[3]
    s = Image.new('RGBA', img.size, (0, 0, 0, 0))
    s.putalpha(a.point(lambda v: v * alfa // 255))
    s = s.filter(ImageFilter.GaussianBlur(raio))
    base = Image.new('RGBA', img.size, (0, 0, 0, 0))
    base.alpha_composite(s, (0, desloc))
    base.alpha_composite(img)
    return base


def brilho(img, caixa, raio):
    """Reflexo branco na metade de cima (vidro)."""
    x0, y0, x1, y1 = caixa
    m = Image.new('L', img.size, 0)
    ImageDraw.Draw(m).rounded_rectangle((x0, y0, x1, y0 + (y1 - y0) // 2), raio, fill=70)
    branco = Image.new('RGBA', img.size, (255, 255, 255, 255))
    camada = Image.new('RGBA', img.size, (0, 0, 0, 0))
    camada.paste(branco, (0, 0), m)
    img.alpha_composite(camada)


def tela(): return Image.new('RGBA', (S, S), (0, 0, 0, 0))


def fonte_bold(tam):
    return ImageFont.truetype(os.path.join(FONTES, 'NotoSans-Bold.ttf'), tam)


# ---------------------------------------------------------------- ícones
def ic_terminal():
    i = tela(); d = ImageDraw.Draw(i)
    forma(i, (18, 30, 238, 226), 26, (98, 108, 126, 255), (52, 58, 72, 255), (30, 34, 44, 255), 5)
    forma(i, (36, 56, 220, 208), 12, (28, 36, 52, 255), (12, 18, 28, 255))
    d.line((62, 96, 100, 128, 62, 160), fill=(102, 230, 140, 255), width=16, joint='curve')
    d.rectangle((114, 150, 178, 164), fill=(102, 230, 140, 255))
    for k, c in enumerate([(255, 95, 86), (255, 189, 46), (39, 201, 63)]):
        d.ellipse((40 + k * 26, 38, 56 + k * 26, 50), fill=c + (255,))
    brilho(i, (36, 56, 220, 208), 12)
    return sombra(i)


def ic_config():
    i = tela(); d = ImageDraw.Draw(i)
    cx = cy = 128
    pts = []
    for k in range(48):
        a = k * 2 * math.pi / 48
        r = 104 if (k // 3) % 2 == 0 else 80
        pts.append((cx + r * math.cos(a), cy + r * math.sin(a)))
    m = Image.new('L', i.size, 0)
    ImageDraw.Draw(m).polygon(pts, fill=255)
    g = grad(i.size, (128, 182, 255, 255), (34, 92, 196, 255))
    i.paste(g, (0, 0), m)
    d.polygon(pts, outline=(20, 60, 140, 255), width=5)
    elipse_grad(i, (78, 78, 178, 178), (236, 242, 250, 255), (178, 192, 214, 255), (20, 60, 140, 255), 6)
    elipse_grad(i, (104, 104, 152, 152), (40, 80, 150, 255), (90, 140, 220, 255))
    return sombra(i)


def ic_monitor():
    i = tela(); d = ImageDraw.Draw(i)
    forma(i, (20, 34, 236, 188), 18, (210, 218, 230, 255), (150, 160, 178, 255), (70, 80, 98, 255), 5)
    forma(i, (36, 50, 220, 172), 8, (22, 40, 70, 255), (14, 24, 44, 255))
    for x in range(44, 216, 24):
        d.line((x, 56, x, 166), fill=(40, 70, 110, 255), width=2)
    pts = [(44, 150), (74, 128), (100, 138), (126, 92), (150, 112), (178, 70), (212, 90)]
    d.line(pts, fill=(255, 166, 66, 255), width=10, joint='curve')
    pts2 = [(44, 160), (84, 150), (120, 156), (160, 136), (212, 144)]
    d.line(pts2, fill=(90, 200, 255, 255), width=8, joint='curve')
    forma(i, (100, 190, 156, 214), 4, (150, 160, 178, 255), (110, 118, 134, 255))
    forma(i, (64, 212, 192, 230), 9, (190, 198, 212, 255), (120, 128, 144, 255), (70, 80, 98, 255), 4)
    brilho(i, (36, 50, 220, 172), 8)
    return sombra(i)


def ic_computador():
    i = tela(); d = ImageDraw.Draw(i)
    forma(i, (22, 26, 234, 178), 16, (236, 240, 246, 255), (176, 186, 202, 255), (70, 80, 98, 255), 5)
    forma(i, (38, 42, 218, 160), 6, (70, 150, 240, 255), (22, 76, 170, 255))
    # pytin estilizado na tela: caixinha laranja com orelhas
    d.rounded_rectangle((104, 86, 154, 130), 6, fill=(255, 152, 56, 255), outline=(34, 40, 66, 255), width=4)
    d.ellipse((106, 52, 122, 92), fill=(250, 247, 252, 255), outline=(34, 40, 66, 255), width=4)
    d.ellipse((136, 52, 152, 92), fill=(250, 247, 252, 255), outline=(34, 40, 66, 255), width=4)
    d.rounded_rectangle((104, 86, 154, 130), 6, outline=(34, 40, 66, 255), width=4)
    brilho(i, (38, 42, 218, 160), 6)
    forma(i, (96, 180, 160, 206), 3, (160, 168, 184, 255), (120, 128, 144, 255))
    forma(i, (50, 204, 206, 232), 10, (220, 226, 236, 255), (150, 158, 174, 255), (70, 80, 98, 255), 4)
    return sombra(i)


def ic_executar():
    i = tela(); d = ImageDraw.Draw(i)
    elipse_grad(i, (20, 20, 236, 236), (255, 196, 110, 255), (232, 110, 20, 255), (150, 64, 6, 255), 6)
    d.polygon([(100, 72), (100, 184), (188, 128)], fill=(255, 255, 255, 255))
    brilho(i, (40, 30, 216, 226), 90)
    return sombra(i)


def ic_sair():
    i = tela(); d = ImageDraw.Draw(i)
    elipse_grad(i, (20, 20, 236, 236), (255, 120, 110, 255), (196, 30, 40, 255), (120, 10, 20, 255), 6)
    d.arc((70, 74, 186, 190), 300, 240, fill=(255, 255, 255, 255), width=18)
    d.rounded_rectangle((119, 52, 137, 128), 9, fill=(255, 255, 255, 255))
    brilho(i, (40, 30, 216, 226), 90)
    return sombra(i)


def ic_info():
    i = tela(); d = ImageDraw.Draw(i)
    elipse_grad(i, (20, 20, 236, 236), (120, 190, 255, 255), (30, 100, 210, 255), (14, 54, 130, 255), 6)
    d.ellipse((112, 58, 144, 90), fill=(255, 255, 255, 255))
    d.rounded_rectangle((112, 104, 144, 196), 10, fill=(255, 255, 255, 255))
    brilho(i, (40, 30, 216, 226), 90)
    return sombra(i)


def ic_areas():
    i = tela()
    cores = [((120, 190, 255, 255), (40, 110, 210, 255)), ((255, 196, 110, 255), (232, 120, 30, 255)),
             ((150, 230, 170, 255), (40, 160, 90, 255)), ((210, 170, 255, 255), (130, 70, 210, 255))]
    for k, (c1, c2) in enumerate(cores):
        x = 22 + (k % 2) * 112; y = 30 + (k // 2) * 102
        forma(i, (x, y, x + 100, y + 88), 12, c1, c2, (40, 50, 70, 255), 4)
    return sombra(i)


def ic_janela():
    i = tela(); d = ImageDraw.Draw(i)
    forma(i, (18, 30, 238, 226), 18, (246, 248, 252, 255), (206, 212, 222, 255), (70, 80, 98, 255), 5)
    forma(i, (18, 30, 238, 76), 18, (90, 160, 240, 255), (40, 104, 200, 255))
    d.rectangle((18, 60, 238, 76), fill=(40, 104, 200, 255))
    d.rounded_rectangle((18, 30, 238, 226), 18, outline=(70, 80, 98, 255), width=5)
    for k in range(4):
        d.rounded_rectangle((44, 100 + k * 28, 212 - (k % 2) * 50, 112 + k * 28), 5, fill=(170, 180, 196, 255))
    return sombra(i)


def ic_sino():
    i = tela(); d = ImageDraw.Draw(i)
    m = Image.new('L', i.size, 0)
    md = ImageDraw.Draw(m)
    md.pieslice((54, 40, 202, 188), 180, 360, fill=255)
    md.polygon([(54, 114), (202, 114), (226, 194), (30, 194)], fill=255)
    g = grad(i.size, (255, 226, 120, 255), (236, 160, 20, 255))
    i.paste(g, (0, 0), m)
    d.ellipse((104, 186, 152, 226), fill=(200, 120, 10, 255))
    d.ellipse((116, 22, 140, 46), fill=(236, 160, 20, 255))
    return sombra(i)


def ic_editor():
    i = tela(); d = ImageDraw.Draw(i)
    forma(i, (40, 18, 206, 238), 12, (255, 255, 255, 255), (226, 232, 240, 255), (80, 90, 110, 255), 5)
    for k in range(7):
        d.line((66, 58 + k * 24, 180 - (k % 3) * 30, 58 + k * 24), fill=(120, 150, 200, 255), width=8)
    # lápis
    d.polygon([(206, 92), (236, 122), (132, 226), (102, 196)], fill=(255, 196, 60, 255), outline=(120, 80, 10, 255))
    d.polygon([(102, 196), (132, 226), (92, 236)], fill=(250, 220, 180, 255), outline=(120, 80, 10, 255))
    d.polygon([(206, 92), (236, 122), (246, 112), (216, 82)], fill=(240, 120, 140, 255))
    return sombra(i)


def ic_servidor_x():
    i = tela(); d = ImageDraw.Draw(i)
    forma(i, (24, 24, 232, 232), 40, (180, 120, 255, 255), (96, 40, 190, 255), (50, 16, 110, 255), 6)
    d.line((76, 70, 180, 186), fill=(255, 255, 255, 255), width=30)
    d.line((180, 70, 76, 186), fill=(255, 255, 255, 255), width=14)
    brilho(i, (24, 24, 232, 232), 40)
    return sombra(i)


def ic_pasta():
    i = tela(); d = ImageDraw.Draw(i)
    forma(i, (18, 40, 120, 90), 14, (110, 170, 240, 255), (70, 130, 220, 255))
    forma(i, (18, 64, 238, 222), 18, (130, 190, 255, 255), (40, 110, 210, 255), (20, 70, 150, 255), 5)
    brilho(i, (18, 64, 238, 222), 18)
    return sombra(i)


def ic_reiniciar():
    i = tela(); d = ImageDraw.Draw(i)
    elipse_grad(i, (20, 20, 236, 236), (130, 230, 160, 255), (30, 150, 80, 255), (10, 90, 40, 255), 6)
    d.arc((70, 70, 186, 186), 40, 330, fill=(255, 255, 255, 255), width=18)
    d.polygon([(186, 52), (196, 120), (132, 96)], fill=(255, 255, 255, 255))
    brilho(i, (40, 30, 216, 226), 90)
    return sombra(i)


def ic_arquivos():
    i = tela(); d = ImageDraw.Draw(i)
    forma(i, (18, 40, 120, 90), 14, (255, 214, 120, 255), (240, 170, 60, 255))
    forma(i, (18, 64, 238, 222), 18, (255, 220, 130, 255), (236, 160, 40, 255), (150, 90, 10, 255), 5)
    forma(i, (60, 44, 196, 120), 6, (255, 255, 255, 255), (230, 236, 244, 255), (120, 130, 150, 255), 3)
    for k in range(3):
        d.line((76, 64 + k * 16, 176, 64 + k * 16), fill=(120, 150, 200, 255), width=6)
    forma(i, (18, 96, 238, 222), 18, (255, 226, 140, 255), (236, 160, 40, 255), (150, 90, 10, 255), 5)
    brilho(i, (18, 96, 238, 222), 18)
    return sombra(i)


def ic_paint():
    i = tela(); d = ImageDraw.Draw(i)
    m = Image.new('L', i.size, 0)
    ImageDraw.Draw(m).ellipse((20, 36, 236, 220), fill=255)
    ImageDraw.Draw(m).ellipse((150, 140, 200, 190), fill=0)
    g = grad(i.size, (250, 228, 196, 255), (214, 170, 120, 255))
    i.paste(g, (0, 0), m)
    d.ellipse((20, 36, 236, 220), outline=(130, 84, 40, 255), width=6)
    for k, c in enumerate([(230, 40, 40), (255, 200, 40), (60, 180, 80), (40, 110, 220), (170, 70, 210)]):
        x = 52 + (k % 3) * 50; y = 70 + (k // 3) * 56
        d.ellipse((x, y, x + 38, y + 38), fill=c + (255,), outline=(90, 60, 30, 255), width=3)
    d.line((120, 236, 228, 40), fill=(120, 80, 40, 255), width=16)
    d.polygon([(214, 36), (240, 12), (246, 46)], fill=(60, 60, 70, 255))
    return sombra(i)


def ic_calculadora():
    i = tela(); d = ImageDraw.Draw(i)
    forma(i, (40, 18, 216, 238), 18, (110, 120, 140, 255), (60, 66, 82, 255), (30, 34, 44, 255), 5)
    forma(i, (60, 38, 196, 92), 6, (200, 236, 200, 255), (150, 200, 150, 255))
    d.text((80, 44), "3.14", fill=(30, 60, 30, 255), font=fonte_bold(40))
    for r in range(3):
        for c in range(3):
            x = 62 + c * 46; y = 110 + r * 42
            cor = ((255, 160, 60, 255), (220, 100, 20, 255)) if c == 2 else ((236, 240, 246, 255), (190, 198, 210, 255))
            forma(i, (x, y, x + 38, y + 34), 6, cor[0], cor[1])
    return sombra(i)


def ic_imagens():
    i = tela(); d = ImageDraw.Draw(i)
    forma(i, (18, 38, 238, 218), 14, (255, 255, 255, 255), (226, 232, 240, 255), (90, 100, 120, 255), 5)
    forma(i, (34, 54, 222, 202), 4, (120, 190, 255, 255), (200, 230, 255, 255))
    d.ellipse((160, 68, 200, 108), fill=(255, 220, 80, 255))
    d.polygon([(34, 202), (100, 110), (150, 170), (180, 140), (222, 202)], fill=(70, 160, 90, 255))
    return sombra(i)


def ic_hex():
    i = tela(); d = ImageDraw.Draw(i)
    forma(i, (22, 22, 234, 234), 22, (60, 70, 90, 255), (28, 34, 48, 255), (14, 18, 28, 255), 5)
    f = fonte_bold(44)
    for r, t in enumerate(["0F A3", "7C 1E", "B2 4D"]):
        d.text((48, 42 + r * 58), t, fill=[(120, 220, 160, 255), (255, 200, 90, 255), (130, 190, 255, 255)][r], font=f)
    return sombra(i)


def ic_logs():
    i = tela(); d = ImageDraw.Draw(i)
    forma(i, (36, 20, 220, 236), 10, (255, 252, 240, 255), (232, 226, 206, 255), (120, 110, 80, 255), 5)
    cores = [(80, 160, 90), (80, 160, 90), (230, 160, 40), (80, 160, 90), (210, 60, 50), (80, 160, 90)]
    for k, c in enumerate(cores):
        y = 50 + k * 30
        d.ellipse((56, y, 72, y + 16), fill=c + (255,))
        d.line((86, y + 8, 196 - (k % 3) * 24, y + 8), fill=(110, 110, 120, 255), width=7)
    return sombra(i)


def ic_manual():
    i = tela(); d = ImageDraw.Draw(i)
    forma(i, (34, 20, 222, 236), 12, (90, 150, 240, 255), (30, 80, 180, 255), (14, 40, 110, 255), 5)
    forma(i, (34, 20, 70, 236), 8, (40, 90, 190, 255), (20, 60, 150, 255))
    d.rounded_rectangle((90, 60, 200, 110), 8, fill=(255, 255, 255, 230))
    d.text((104, 62), "?", fill=(30, 80, 180, 255), font=fonte_bold(44))
    d.line((92, 150, 196, 150), fill=(200, 220, 255, 255), width=8)
    d.line((92, 178, 176, 178), fill=(200, 220, 255, 255), width=8)
    brilho(i, (34, 20, 222, 236), 12)
    return sombra(i)


def ic_relogio():
    i = tela(); d = ImageDraw.Draw(i)
    elipse_grad(i, (20, 20, 236, 236), (250, 252, 255, 255), (210, 218, 230, 255), (70, 80, 100, 255), 8)
    for k in range(12):
        a = k * math.pi / 6
        r1, r2 = (86, 100) if k % 3 else (76, 100)
        d.line((128 + r1 * math.cos(a), 128 + r1 * math.sin(a), 128 + r2 * math.cos(a), 128 + r2 * math.sin(a)),
               fill=(60, 70, 90, 255), width=6 if k % 3 == 0 else 3)
    d.line((128, 128, 128, 62), fill=(40, 50, 70, 255), width=12)
    d.line((128, 128, 180, 150), fill=(40, 50, 70, 255), width=9)
    d.line((128, 128, 90, 190), fill=(230, 90, 40, 255), width=4)
    d.ellipse((118, 118, 138, 138), fill=(230, 90, 40, 255))
    return sombra(i)


def ic_archive():
    i = tela(); d = ImageDraw.Draw(i)
    forma(i, (24, 70, 232, 232), 14, (210, 160, 100, 255), (160, 110, 60, 255), (90, 60, 20, 255), 5)
    forma(i, (14, 40, 242, 96), 10, (230, 186, 120, 255), (190, 140, 80, 255), (90, 60, 20, 255), 5)
    for k in range(6):
        y = 100 + k * 20
        d.rectangle((118, y, 138, y + 10), fill=(60, 60, 70, 255) if k % 2 == 0 else (220, 220, 230, 255))
    d.rounded_rectangle((108, 210, 148, 232), 4, fill=(60, 60, 70, 255))
    return sombra(i)


def ic_dispositivos():
    i = tela(); d = ImageDraw.Draw(i)
    for k in range(6):
        x = 60 + k * 28
        d.rectangle((x, 18, x + 12, 50), fill=(190, 190, 200, 255))
        d.rectangle((x, 206, x + 12, 238), fill=(190, 190, 200, 255))
        d.rectangle((18, x, 50, x + 12), fill=(190, 190, 200, 255))
        d.rectangle((206, x, 238, x + 12), fill=(190, 190, 200, 255))
    forma(i, (46, 46, 210, 210), 14, (70, 80, 100, 255), (30, 36, 50, 255), (14, 18, 28, 255), 5)
    forma(i, (86, 86, 170, 170), 8, (120, 200, 140, 255), (40, 140, 80, 255))
    d.text((98, 100), "OK", fill=(255, 255, 255, 255), font=fonte_bold(40))
    return sombra(i)


def ic_notas():
    i = tela(); d = ImageDraw.Draw(i)
    forma(i, (30, 30, 226, 226), 6, (255, 240, 140, 255), (250, 214, 70, 255), (170, 130, 20, 255), 4)
    d.polygon([(176, 226), (226, 176), (226, 226)], fill=(220, 180, 40, 255))
    for k in range(4):
        d.line((56, 80 + k * 30, 196 - (k % 2) * 40, 80 + k * 30), fill=(150, 110, 30, 255), width=7)
    d.rectangle((108, 14, 148, 46), fill=(230, 80, 80, 255))
    return sombra(i)


def ic_busca():
    i = tela(); d = ImageDraw.Draw(i)
    elipse_grad(i, (20, 20, 170, 170), (220, 240, 255, 255), (150, 200, 250, 255), (40, 70, 120, 255), 14)
    d.line((150, 150, 230, 230), fill=(60, 70, 90, 255), width=30)
    d.line((150, 150, 230, 230), fill=(110, 120, 140, 255), width=16)
    brilho(i, (40, 30, 150, 150), 60)
    return sombra(i)


ICONES = {
    'terminal': ic_terminal, 'config': ic_config, 'monitor': ic_monitor,
    'computador': ic_computador, 'executar': ic_executar, 'sair': ic_sair,
    'info': ic_info, 'areas': ic_areas, 'janela': ic_janela, 'sino': ic_sino,
    'editor': ic_editor, 'servidor_x': ic_servidor_x, 'pasta': ic_pasta,
    'reiniciar': ic_reiniciar, 'arquivos': ic_arquivos, 'paint': ic_paint, 'calculadora': ic_calculadora,
    'imagens': ic_imagens, 'hex': ic_hex, 'logs': ic_logs, 'manual': ic_manual, 'relogio': ic_relogio,
    'archive': ic_archive, 'dispositivos': ic_dispositivos, 'notas': ic_notas, 'busca': ic_busca,
}
TAMANHOS = (16, 22, 32, 48)


def pytin(tam):
    im = Image.open(os.path.join(RAIZ, 'assets', 'pytin.png')).convert('RGBA')
    # recorta a borda vazia para o mascote ocupar o ícone inteiro
    caixa = im.getbbox()
    im = im.crop(caixa)
    w, h = im.size
    lado = max(w, h)
    q = Image.new('RGBA', (lado, lado), (0, 0, 0, 0))
    q.paste(im, ((lado - w) // 2, (lado - h) // 2))
    return q.resize((tam, tam), Image.LANCZOS)


# ---------------------------------------------------------------- saída em C
def premul(im):
    out = []
    for r, g, b, a in im.getdata():
        r = r * a // 255; g = g * a // 255; b = b * a // 255
        out.append((a << 24) | (r << 16) | (g << 8) | b)
    return out


def emitir_pixels(f, nome, im):
    px = premul(im)
    f.write(f'static const uint32_t {nome}_px[{len(px)}] = {{\n')
    for k in range(0, len(px), 8):
        f.write('  ' + ','.join(f'0x{v:08x}' for v in px[k:k + 8]) + ',\n')
    f.write('};\n')


def emitir_fonte(f, nome, arquivo, tam):
    ft = ImageFont.truetype(os.path.join(FONTES, arquivo), tam)
    asc, desc = ft.getmetrics()
    glifos = []
    alfa = bytearray()
    for cp in range(32, 256):
        ch = chr(cp)
        if 127 <= cp < 160:
            glifos.append((0, 0, 0, 0, 0, len(alfa)))
            continue
        adv = round(ft.getlength(ch))
        bb = ft.getbbox(ch, anchor='ls')  # relativo à linha de base
        if bb[2] <= bb[0] or bb[3] <= bb[1]:
            glifos.append((0, 0, 0, 0, adv, len(alfa)))
            continue
        w, h = bb[2] - bb[0], bb[3] - bb[1]
        im = Image.new('L', (w, h), 0)
        ImageDraw.Draw(im).text((-bb[0], -bb[1]), ch, font=ft, fill=255, anchor='ls')
        glifos.append((w, h, bb[0], -bb[1], adv, len(alfa)))
        alfa += im.tobytes()
    f.write(f'static const unsigned char {nome}_alfa[{max(1, len(alfa))}] = {{\n')
    for k in range(0, len(alfa), 24):
        f.write('  ' + ','.join(str(v) for v in alfa[k:k + 24]) + ',\n')
    if not alfa:
        f.write('  0\n')
    f.write('};\n')
    f.write(f'static const Glifo {nome}_glifos[224] = {{\n')
    for g in glifos:
        f.write('  {%d,%d,%d,%d,%d,%d},\n' % g)
    f.write('};\n')
    f.write(f'const Fonte {nome} = {{{asc}, {desc}, {nome}_glifos, {nome}_alfa}};\n\n')


def main():
    os.makedirs(os.path.dirname(SAIDA), exist_ok=True)
    with open(SAIDA, 'w') as f:
        f.write('/* Gerado por tools/gerar_assets.py — não edite. */\n')
        f.write('#include "assets.h"\n\n')
        emitir_fonte(f, 'fonte_ui', 'NotoSans-Regular.ttf', 13)
        emitir_fonte(f, 'fonte_ui_negrito', 'NotoSans-Bold.ttf', 13)
        emitir_fonte(f, 'fonte_pequena', 'NotoSans-Regular.ttf', 11)
        emitir_fonte(f, 'fonte_titulo', 'NotoSans-Bold.ttf', 20)
        emitir_fonte(f, 'fonte_grande', 'NotoSans-Bold.ttf', 30)
        nomes = []
        for nome, fn in ICONES.items():
            base = fn()
            for t in TAMANHOS:
                im = base.resize((t, t), Image.LANCZOS)
                emitir_pixels(f, f'ic_{nome}_{t}', im)
                nomes.append((f'ic_{nome}_{t}', t, t))
        for t in (16, 22, 32, 48, 96, 160):
            emitir_pixels(f, f'ic_pytin_{t}', pytin(t))
            nomes.append((f'ic_pytin_{t}', t, t))
        for n, w, h in nomes:
            f.write(f'const Icone {n} = {{{w}, {h}, {n}_px}};\n')
    with open(os.path.join(os.path.dirname(SAIDA), 'assets_lista.h'), 'w') as f:
        f.write('/* Gerado por tools/gerar_assets.py */\n')
        for nome in list(ICONES) + ['pytin']:
            ts = TAMANHOS if nome != 'pytin' else (16, 22, 32, 48, 96, 160)
            for t in ts:
                f.write(f'extern const Icone ic_{nome}_{t};\n')
    # prévia para a documentação
    prev = Image.new('RGBA', (len(ICONES) * 56 + 60, 64), (236, 240, 245, 255))
    for k, (nome, fn) in enumerate(ICONES.items()):
        prev.alpha_composite(fn().resize((48, 48), Image.LANCZOS), (8 + k * 56, 8))
    prev.alpha_composite(pytin(48), (8 + len(ICONES) * 56, 8))
    prev.save(os.path.join(os.path.dirname(SAIDA), 'icones-previa.png'))
    print('assets ok:', SAIDA)


if __name__ == '__main__':
    main()
