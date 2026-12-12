"""Desenha as artes da prova do Renê (ato IV): as casas coloridas da sequência e o quadro da prova.

Uso, na raiz do repositório (precisa do Pillow):
    python tools/sprites/gerar_prova.py

Saída em code/assets/sprites/sobrevivencia:
  bp_casacor.png 4 quadros 72x72: as casas coloridas do chão, cada cor com o seu símbolo (círculo vermelho, triângulo azul,
                 quadrado amarelo, losango verde), para quem não distingue as cores. O anel que enche é desenhado pelo jogo.
  bp_quadro.png  1 quadro 256x40: o quadro negro da sequência (o jogo desenha os símbolos por cima)

A Tabela-Verdade (agora um evento do mapa inteiro) não usa mais arte: o jogo desenha as casas V e F.
"""

from PIL import Image, ImageDraw

SAIDA = "code/assets/sprites/sobrevivencia/"
CONTORNO = (7, 4, 10, 255)

PEDRA_ESCURA = (38, 40, 58, 255)
PEDRA = (62, 66, 92, 255)
PEDRA_CLARA = (94, 100, 132, 255)

OURO = (240, 200, 90, 255)
OURO_CLARO = (255, 240, 170, 255)
OURO_ESCURO = (170, 118, 40, 255)
VERMELHO = (214, 40, 48, 255)
VERMELHO_CLARO = (255, 120, 110, 255)
VERMELHO_ESCURO = (110, 16, 28, 255)
VERDE = (64, 176, 104, 255)
VERDE_CLARO = (150, 235, 170, 255)
VERDE_ESCURO = (24, 84, 56, 255)

MADEIRA = (122, 78, 44, 255)
MADEIRA_CLARA = (166, 110, 62, 255)
QUADRO = (22, 52, 46, 255)
QUADRO_CLARO = (36, 78, 66, 255)
GIZ = (226, 232, 220, 255)


def contornar(img):
    """Um pixel de contorno em volta de tudo o que foi desenhado."""
    origem = img.load()
    saida = img.copy()
    destino = saida.load()
    for y in range(img.height):
        for x in range(img.width):
            if origem[x, y][3]:
                continue
            for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                a, b = x + dx, y + dy
                if 0 <= a < img.width and 0 <= b < img.height and origem[a, b][3]:
                    destino[x, y] = CONTORNO
                    break
    return saida


# Cor de cada casa, em tons de neon: (base escura, cor principal, cor clara). A ordem é a de SV_PROVA_COLORS no jogo.
CASAS = [
    ((96, 0, 30, 255), (255, 32, 84, 255), (255, 170, 196, 255)),      # círculo, vermelho neon
    ((0, 44, 110, 255), (0, 196, 255, 255), (176, 244, 255, 255)),     # triângulo, azul neon
    ((104, 88, 0, 255), (255, 236, 0, 255), (255, 252, 176, 255)),     # quadrado, amarelo neon
    ((4, 84, 12, 255), (56, 255, 40, 255), (196, 255, 188, 255)),      # losango, verde neon
]


def simbolo(d, cor, cx, cy, r, preenchimento, borda):
    """O símbolo da cor no centro da casa: 0 círculo, 1 triângulo, 2 quadrado, 3 losango."""
    if cor == 0:
        d.ellipse([cx - r, cy - r, cx + r, cy + r], fill=preenchimento, outline=borda)
    elif cor == 1:
        d.polygon([(cx, cy - r), (cx - r, cy + r * 0.8), (cx + r, cy + r * 0.8)], fill=preenchimento, outline=borda)
    elif cor == 2:
        d.rectangle([cx - r, cy - r, cx + r, cy + r], fill=preenchimento, outline=borda)
    else:
        d.polygon([(cx, cy - r), (cx - r, cy), (cx, cy + r), (cx + r, cy)], fill=preenchimento, outline=borda)


def casa_cor(cor):
    """Casa do chão: laje quadrada com a borda e o símbolo na cor, e quatro cantos de pedra."""
    base, principal, clara = CASAS[cor]
    img = Image.new("RGBA", (72, 72))
    d = ImageDraw.Draw(img)
    d.rectangle([2, 2, 69, 69], fill=PEDRA_ESCURA)
    d.rectangle([4, 4, 67, 67], fill=base)
    d.rectangle([4, 4, 67, 67], outline=principal, width=3)
    d.rectangle([7, 7, 64, 64], outline=clara)
    # Cantos de pedra, como nas lajes do ato
    for x, y in ((8, 8), (56, 8), (8, 56), (56, 56)):
        d.rectangle([x, y, x + 7, y + 7], fill=PEDRA)
        d.rectangle([x + 1, y + 1, x + 3, y + 3], fill=clara)
    # Símbolo grande no meio, em branco com a cor da casa por dentro
    simbolo(d, cor, 36, 36, 17, principal, (7, 4, 10, 255))
    simbolo(d, cor, 36, 36, 9, clara, principal)
    return contornar(img)


def quadro():
    """Quadro negro com moldura de madeira, para a cadeia da prova."""
    img = Image.new("RGBA", (256, 40))
    d = ImageDraw.Draw(img)
    d.rectangle([1, 1, 254, 38], fill=MADEIRA)
    d.rectangle([1, 1, 254, 3], fill=MADEIRA_CLARA)
    d.rectangle([5, 6, 250, 33], fill=QUADRO)
    d.rectangle([5, 6, 250, 8], fill=QUADRO_CLARO)
    # Giz sujo e a calha do giz embaixo
    for x in range(10, 246, 17):
        d.point((x, 29), fill=QUADRO_CLARO)
    d.rectangle([10, 34, 60, 36], fill=MADEIRA_CLARA)
    d.rectangle([14, 33, 22, 34], fill=GIZ)
    return contornar(img)


def tira(quadros, nome):
    largura, altura = quadros[0].size
    saida = Image.new("RGBA", (largura * len(quadros), altura))
    for i, q in enumerate(quadros):
        saida.paste(q, (i * largura, 0))
    saida.save(SAIDA + nome, optimize=True)


if __name__ == "__main__":
    tira([casa_cor(c) for c in range(4)], "bp_casacor.png")
    tira([quadro()], "bp_quadro.png")
    print("bp_casacor.png e bp_quadro.png gerados")
