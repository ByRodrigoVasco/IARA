"""Desenha as artes da prova do Renê (ato IV): a placa de premissa, o quadro da prova e as casas V e F da Tabela-Verdade.

Uso, na raiz do repositório (precisa do Pillow):
    python tools/sprites/gerar_prova.py

Saída em code/assets/sprites/sobrevivencia:
  bp_placa.png   3 quadros 48x48: apagada, acesa e errada (a letra da premissa é escrita pelo jogo por cima)
  bp_quadro.png  1 quadro 256x40: o quadro negro com a cadeia (o jogo escreve as premissas)
  bp_casa.png    2 quadros 56x56: casa V (verde) e casa F (vermelha) da Tabela-Verdade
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


def placa(estado):
    """Laje de pedra no chão com uma tabuleta no meio. estado: 0 apagada, 1 acesa, 2 errada."""
    img = Image.new("RGBA", (48, 48))
    d = ImageDraw.Draw(img)

    if estado == 1:
        brilho, aro, miolo = OURO, OURO_CLARO, (60, 54, 30, 255)
    elif estado == 2:
        brilho, aro, miolo = VERMELHO, VERMELHO_CLARO, (62, 22, 32, 255)
    else:
        brilho, aro, miolo = PEDRA_CLARA, PEDRA_CLARA, PEDRA_ESCURA

    # Laje em losango, vista de cima e um pouco de lado
    laje = [(24, 5), (45, 24), (24, 43), (3, 24)]
    d.polygon(laje, fill=PEDRA)
    d.polygon([(24, 43), (45, 24), (45, 28), (24, 47), (3, 28), (3, 24)], fill=PEDRA_ESCURA)  # espessura
    d.line([(3, 24), (24, 5), (45, 24)], fill=PEDRA_CLARA)
    # Runas nos quatro cantos
    for x, y in ((24, 9), (41, 24), (24, 39), (7, 24)):
        d.rectangle([x - 1, y - 1, x + 1, y + 1], fill=brilho)
    # Tabuleta
    d.rectangle([13, 15, 35, 33], fill=aro)
    d.rectangle([15, 17, 33, 31], fill=miolo)
    if estado == 1:
        d.rectangle([13, 33, 35, 34], fill=OURO_ESCURO)
        for dx in (-3, 3):
            d.line([(24 + dx * 5, 12), (24 + dx * 6, 8)], fill=OURO_CLARO)
    elif estado == 2:
        d.line([(15, 17), (33, 31)], fill=VERMELHO_ESCURO)
        d.line([(33, 17), (15, 31)], fill=VERMELHO_ESCURO)
    img = contornar(img)
    return img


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


def casa(verdadeira):
    """Uma casa da grade: V é verde calma, F é vermelha com cantos de aviso."""
    img = Image.new("RGBA", (56, 56))
    d = ImageDraw.Draw(img)
    if verdadeira:
        base, borda, claro = VERDE_ESCURO, VERDE, VERDE_CLARO
    else:
        base, borda, claro = VERMELHO_ESCURO, VERMELHO, VERMELHO_CLARO
    d.rectangle([1, 1, 54, 54], fill=base)
    d.rectangle([1, 1, 54, 54], outline=borda)
    d.rectangle([3, 3, 52, 52], outline=base)
    for x, y in ((4, 4), (46, 4), (4, 46), (46, 46)):
        d.rectangle([x, y, x + 5, y + 5], fill=borda)
        d.rectangle([x + 1, y + 1, x + 2, y + 2], fill=claro)
    if not verdadeira:
        # Listras de perigo nas bordas
        for x in range(10, 46, 8):
            d.line([(x, 1), (x + 4, 5)], fill=claro)
            d.line([(x, 54), (x + 4, 50)], fill=claro)
    return img


def tira(quadros, nome):
    largura, altura = quadros[0].size
    saida = Image.new("RGBA", (largura * len(quadros), altura))
    for i, q in enumerate(quadros):
        saida.paste(q, (i * largura, 0))
    saida.save(SAIDA + nome, optimize=True)


if __name__ == "__main__":
    tira([placa(e) for e in (0, 1, 2)], "bp_placa.png")
    tira([quadro()], "bp_quadro.png")
    tira([casa(True), casa(False)], "bp_casa.png")
    print("bp_placa.png, bp_quadro.png e bp_casa.png gerados")
