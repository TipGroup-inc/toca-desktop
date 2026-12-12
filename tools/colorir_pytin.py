#!/usr/bin/env python3
"""Colore o traço do Pytin (assets/pytin-traco.png) e gera assets/pytin.png.

Rotula as regiões brancas fechadas do desenho e pinta cada uma com a
paleta do Toca. Saída RGBA com fundo transparente."""
import collections, sys
from PIL import Image, ImageDraw, ImageFilter

ORIG = sys.argv[1] if len(sys.argv) > 1 else 'assets/pytin-traco.png'
SAIDA = sys.argv[2] if len(sys.argv) > 2 else 'assets/pytin.png'

im = Image.open(ORIG).convert('L')
W, H = im.size
px = im.load()
lab = [[0] * W for _ in range(H)]
regs = []
for y in range(H):
    for x in range(W):
        if px[x, y] > 128 and not lab[y][x]:
            idx = len(regs) + 1
            q = collections.deque([(x, y)]); lab[y][x] = idx; pts = []
            while q:
                a, b = q.popleft(); pts.append((a, b))
                for c, d in ((a+1, b), (a-1, b), (a, b+1), (a, b-1)):
                    if 0 <= c < W and 0 <= d < H and px[c, d] > 128 and not lab[d][c]:
                        lab[d][c] = idx; q.append((c, d))
            regs.append(pts)

def cor_regiao(pts):
    n = len(pts)
    xs = [p[0] for p in pts]; ys = [p[1] for p in pts]
    if min(xs) == 0 and min(ys) == 0:
        return None                      # fundo
    cx, cy = sum(xs) / n, sum(ys) / n
    if n > 3000 and cy > 120:
        return 'frente'
    if n > 3000:
        return 'topo'                    # orelhas + tampa
    if n > 250 and cy < 90:
        return 'alca'
    if cx > 130 and cy > 128:
        return 'lateral'                 # bolsinho da lateral
    if cx > 130:
        return 'chave'                   # chave inglesa
    if cx < 95 and cy > 100:
        return 'trava'
    return 'frente'

PAL = {
    'frente':  (255, 152, 56),   # laranja cenoura
    'tampa':   (255, 182, 92),
    'orelha':  (250, 247, 252),
    'alca':    (120, 130, 150),
    'chave':   (176, 190, 207),
    'lateral': (232, 122, 36),
    'trava':   (255, 214, 79),
}
out = Image.new('RGBA', (W, H), (0, 0, 0, 0))
op = out.load()
for pts in regs:
    k = cor_regiao(pts)
    if k is None:
        continue
    for (x, y) in pts:
        kk = k
        if k == 'topo':
            kk = 'orelha' if (y < 84 and (x < 86 or x > 112)) or y < 64 else 'tampa'
        r, g, b = PAL[kk]
        if kk == 'orelha' and (abs(x - 72) < 7 or abs(x - 128) < 7) and 36 < y < 66:
            r, g, b = (255, 196, 214)    # rosinha de dentro da orelha
        op[x, y] = (r, g, b, 255)
# bochechas
d = ImageDraw.Draw(out)
for cx in (70, 120):
    d.ellipse((cx - 7, 138, cx + 7, 146), fill=(255, 120, 140, 150))
# traço por cima (preto vira contorno azul-escuro, antialias pela luminância)
lin = Image.new('RGBA', (W, H), (0, 0, 0, 0))
lp = lin.load()
for y in range(H):
    for x in range(W):
        v = px[x, y]
        if v < 200:
            lp[x, y] = (34, 40, 66, int((200 - v) * 255 / 200))
out = Image.alpha_composite(out, lin)
# corta o fundo: alfa só onde há região pintada ou traço (fundo já é 0)
out.save(SAIDA)
print('ok', SAIDA)
