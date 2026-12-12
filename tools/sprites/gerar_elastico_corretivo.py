"""
Sprites dos poderes Elástico e Corretivo (passo 24) no Modo Sobrevivência, no mesmo estilo dos outros ícones.

    python tools/sprites/gerar_elastico_corretivo.py
        ic_elastico (24x24, 4 quadros): ícone do Elástico, um elástico de escritório esticando entre dois pinos.
        fx_elastico (20x12, 1 quadro): o elástico que voa (o jogo o gira na direção do voo).
        ic_corretivo (24x24, 4 quadros): ícone do Corretivo, uma gota de corretivo líquido caindo numa poça.
        fx_corretivo (32x20, 4 quadros): a poça de corretivo que fica no chão (o jogo ajusta o tamanho ao raio).

Precisa de Python 3 com Pillow e NumPy.
"""

import sys
from pathlib import Path

from PIL import Image, ImageDraw

sys.path.insert(0, str(Path(__file__).resolve().parent))
import gerar_guilherme  # noqa: E402  (contorno)

RAIZ = Path(__file__).resolve().parents[2]
SOBREVIVENCIA = RAIZ / "code/assets/sprites/sobrevivencia"
CONTORNO = gerar_guilherme.CONTORNO
ROSAS = [(150, 40, 70, 255), (230, 80, 110, 255), (255, 150, 170, 255), (255, 225, 230, 255)]
BRANCOS = [(120, 135, 175, 255), (205, 215, 240, 255), (240, 245, 255, 255), (255, 255, 255, 255)]


def salvar_folha(quadros, largura, altura, nome):
    folha = Image.new("RGBA", (largura * len(quadros), altura), (0, 0, 0, 0))
    for i, q in enumerate(quadros):
        folha.alpha_composite(q, (i * largura, 0))
    folha.save(SOBREVIVENCIA / nome)


def fx_elastico():
    im = Image.new("RGBA", (20, 12), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    d.ellipse([2, 2, 17, 9], outline=ROSAS[1], width=2)
    d.arc([2, 2, 17, 9], 200, 340, fill=ROSAS[3], width=1)
    d.point([(3, 5), (16, 6)], fill=ROSAS[0])
    gerar_guilherme.contornar(im).save(SOBREVIVENCIA / "fx_elastico.png")


def ic_elastico():
    quadros = []
    # O elástico estica (altura da volta cai) e solta: 4 quadros
    alturas = [10, 7, 4, 8]
    for f, alt in enumerate(alturas):
        im = Image.new("RGBA", (24, 24), (0, 0, 0, 0))
        d = ImageDraw.Draw(im)
        d.rectangle([1, 1, 22, 22], fill=CONTORNO)
        d.rectangle([2, 2, 21, 21], fill=(44, 18, 30, 255))
        d.line([(2, 2), (21, 2)], fill=ROSAS[0])
        cima = 12 - alt // 2
        baixo = 12 + alt // 2
        cor = ROSAS[2] if f == 2 else ROSAS[1]
        d.ellipse([4, cima, 19, baixo], outline=cor, width=2)
        d.arc([4, cima, 19, baixo], 200, 340, fill=ROSAS[3], width=1)
        # Os dois pinos que seguram o elástico
        for x in (4, 19):
            d.rectangle([x - 1, 11, x + 1, 13], fill=(190, 190, 205, 255))
            d.point((x, 11), fill=(255, 255, 255, 255))
        if f == 2:
            d.point([(3, 5), (20, 6), (12, 4)], fill=ROSAS[3])   # Faíscas de tensão
        quadros.append(im)
    salvar_folha(quadros, 24, 24, "ic_elastico.png")


def fx_corretivo():
    quadros = []
    # A poça respira: o contorno ondula de leve de um quadro para o outro
    for f in range(4):
        im = Image.new("RGBA", (32, 20), (0, 0, 0, 0))
        d = ImageDraw.Draw(im)
        onda = [0, 1, 0, -1][f]
        d.ellipse([2, 3 - onda, 29, 16 + onda], fill=BRANCOS[1])
        d.ellipse([6, 5, 25, 12], fill=BRANCOS[2])
        d.ellipse([9, 6, 17, 9], fill=BRANCOS[3])
        d.point([(24, 11 + onda), (7, 12)], fill=BRANCOS[0])
        quadros.append(gerar_guilherme.contornar(im))
    salvar_folha(quadros, 32, 20, "fx_corretivo.png")


def ic_corretivo():
    quadros = []
    # Uma gota cai (quadros 0 a 2) e espirra na poça (quadro 3)
    for f in range(4):
        im = Image.new("RGBA", (24, 24), (0, 0, 0, 0))
        d = ImageDraw.Draw(im)
        d.rectangle([1, 1, 22, 22], fill=CONTORNO)
        d.rectangle([2, 2, 21, 21], fill=(26, 30, 54, 255))
        d.line([(2, 2), (21, 2)], fill=BRANCOS[0])
        # A poça no chão
        raio = 8 if f < 3 else 9
        d.ellipse([12 - raio, 16, 12 + raio, 20], fill=BRANCOS[1])
        d.ellipse([12 - raio + 3, 17, 12 + raio - 3, 19], fill=BRANCOS[2])
        # A gota
        if f < 3:
            y = 4 + f * 4
            d.polygon([(12, y), (9, y + 5), (10, y + 7), (14, y + 7), (15, y + 5)], fill=BRANCOS[2])
            d.point([(11, y + 4)], fill=BRANCOS[3])
        else:
            for x, y in ((6, 13), (18, 13), (9, 10), (15, 10), (12, 8)):
                d.point((x, y), fill=BRANCOS[3])
        quadros.append(im)
    salvar_folha(quadros, 24, 24, "ic_corretivo.png")


if __name__ == "__main__":
    fx_elastico()
    ic_elastico()
    fx_corretivo()
    ic_corretivo()
    print("ic_elastico, fx_elastico, ic_corretivo e fx_corretivo gerados")
