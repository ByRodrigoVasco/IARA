"""Desenha as artes da luta final "Desligar a IARA" (ato V): o terminal, a água da maré e o reflexo da IARA.

Uso, na raiz do repositório (precisa do Pillow):
    python tools/sprites/gerar_iara.py

Saída em code/assets/sprites/sobrevivencia:
  bp_terminal.png  2 quadros 48x56: ligado (tela ciano acesa) e desconectado (tela apagada, cabo solto)
  bp_agua.png      4 quadros 64x32: a crista da onda na beira da maré (o jogo repete ao longo da borda)
  bp_reflexo.png   4 quadros 96x32: a mancha d'água sob a IARA verdadeira (o jogo desenha o sprite dela espelhado em cima)
"""

import math

from PIL import Image, ImageDraw

SAIDA = "code/assets/sprites/sobrevivencia/"
CONTORNO = (7, 4, 10, 255)

METAL_ESCURO = (30, 32, 46, 255)
METAL = (58, 62, 86, 255)
METAL_CLARO = (96, 102, 134, 255)
CIANO = (70, 210, 220, 255)
CIANO_CLARO = (190, 250, 250, 255)
CIANO_ESCURO = (18, 82, 96, 255)
TELA_OFF = (14, 20, 28, 255)
VERMELHO = (214, 40, 48, 255)
VERMELHO_ESCURO = (110, 16, 28, 255)
AGUA = (28, 110, 140, 255)
AGUA_CLARA = (120, 214, 226, 255)
AGUA_ESCURA = (14, 52, 78, 255)
ESPUMA = (226, 246, 248, 255)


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


def terminal(ligado):
    """Terminal de mesa: monitor sobre uma base, cabo no chão. Desconectado: tela preta, led vermelho e o cabo solto."""
    img = Image.new("RGBA", (48, 56))
    d = ImageDraw.Draw(img)
    # Base e pé
    d.rectangle([12, 44, 36, 50], fill=METAL)
    d.rectangle([12, 44, 36, 45], fill=METAL_CLARO)
    d.rectangle([21, 36, 27, 44], fill=METAL_ESCURO)
    # Monitor
    d.rectangle([5, 6, 43, 37], fill=METAL)
    d.rectangle([5, 6, 43, 8], fill=METAL_CLARO)
    d.rectangle([8, 10, 40, 33], fill=CIANO_ESCURO if ligado else TELA_OFF)
    if ligado:
        d.rectangle([8, 10, 40, 33], outline=CIANO)
        for y in range(13, 32, 4):
            d.line([(11, y), (11 + 8 + (y * 7) % 18, y)], fill=CIANO)
        d.rectangle([30, 26, 37, 30], fill=CIANO_CLARO)
        d.rectangle([34, 38, 38, 40], fill=CIANO)       # led aceso
        d.line([(24, 50), (24, 54), (34, 54)], fill=CIANO_ESCURO)   # cabo ligado
    else:
        d.line([(12, 14), (36, 30)], fill=VERMELHO_ESCURO)
        d.line([(36, 14), (12, 30)], fill=VERMELHO_ESCURO)
        d.rectangle([34, 38, 38, 40], fill=VERMELHO)    # led vermelho
        d.line([(24, 50), (22, 54)], fill=METAL_CLARO)  # cabo solto
        d.rectangle([29, 53, 33, 55], fill=METAL_CLARO)
    return contornar(img)


def crista(quadro):
    """Faixa de água na beira da maré: onda com espuma, um deslocamento por quadro para animar."""
    img = Image.new("RGBA", (64, 32))
    d = ImageDraw.Draw(img)
    d.rectangle([0, 16, 63, 31], fill=AGUA)
    for x in range(64):
        altura = 12 + int(3 * math.sin((x + quadro * 16) / 64.0 * 2 * math.pi * 2))
        d.line([(x, altura), (x, 16)], fill=AGUA)
        d.point((x, altura), fill=ESPUMA)
        d.point((x, altura + 1), fill=AGUA_CLARA)
    for x in range(4 + quadro * 5, 64, 20):
        d.line([(x, 22), (x + 6, 22)], fill=AGUA_CLARA)
        d.line([(x + 8, 27), (x + 13, 27)], fill=AGUA_ESCURA)
    return img


def reflexo(quadro):
    """Mancha d'água sob a IARA: elipses concêntricas que pulsam."""
    img = Image.new("RGBA", (96, 32))
    d = ImageDraw.Draw(img)
    for i in range(3):
        r = 14 + i * 12 + (quadro * 3) % 12
        alfa = 200 - i * 50
        d.ellipse([48 - r, 16 - r // 3, 48 + r, 16 + r // 3], outline=(AGUA_CLARA[0], AGUA_CLARA[1], AGUA_CLARA[2], alfa))
    d.ellipse([30, 10, 66, 22], fill=(AGUA[0], AGUA[1], AGUA[2], 150))
    return img


def tira(quadros, nome):
    largura, altura = quadros[0].size
    saida = Image.new("RGBA", (largura * len(quadros), altura))
    for i, q in enumerate(quadros):
        saida.paste(q, (i * largura, 0))
    saida.save(SAIDA + nome, optimize=True)


if __name__ == "__main__":
    tira([terminal(True), terminal(False)], "bp_terminal.png")
    tira([crista(q) for q in range(4)], "bp_agua.png")
    tira([reflexo(q) for q in range(4)], "bp_reflexo.png")
    print("bp_terminal.png, bp_agua.png e bp_reflexo.png gerados")
