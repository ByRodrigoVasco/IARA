"""
Sprites do poder Elástico (passo 24) no Modo Sobrevivência, no mesmo estilo dos outros ícones.

    python tools/sprites/gerar_elastico.py
        ic_elastico (24x24, 4 quadros): ícone do Elástico, um elástico de escritório esticando entre dois pinos.
        fx_elastico (20x12, 1 quadro): o elástico que voa (o jogo o gira na direção do voo).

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


if __name__ == "__main__":
    fx_elastico()
    ic_elastico()
    print("ic_elastico e fx_elastico gerados")
