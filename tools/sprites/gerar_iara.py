"""Desenha as artes da luta final "Desligar a IARA" (ato V): o terminal, a água da maré e o reflexo da IARA.

Uso, na raiz do repositório (precisa do Pillow):
    python tools/sprites/gerar_iara.py

Saída em code/assets/sprites/sobrevivencia:
  bp_terminal.png  4 quadros 48x56: ligado (tela ciano acesa), desconectado (tela apagada, cabo solto) e os dois do terminal FALSO (passo 21):
                   a tela com o rosto da IARA, olhos abertos e olhos fechados (pisca), moldura e cabos azuis da água em vez dos cinza
  bp_agua.png      4 quadros 64x32: a crista da onda na beira da maré (o jogo repete ao longo da borda)
  bp_reflexo.png   4 quadros 96x32: a mancha d'água sob a IARA verdadeira (o jogo desenha o sprite dela espelhado em cima)
  bp_ondafaixa.png 4 quadros 64x48: a faixa da Onda (passo 20). Emenda dos dois lados (o jogo estica uma faixa só por cima de todas as gotas);
                   o topo é a crista, a frente da onda
  bp_ondaponta.png 4 quadros 24x48: a ponta da faixa, na beira do vão (espuma); o jogo espelha para a outra ponta
  bp_ondarosto.png 4 quadros 40x40: um rosto que aparece dentro da água, em poucos pontos da faixa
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


def terminal_falso(piscando):
    """O terminal falso: o mesmo monitor, mas com moldura e cabos azuis da água e o rosto da IARA na tela, que pisca."""
    img = Image.new("RGBA", (48, 56))
    d = ImageDraw.Draw(img)
    d.rectangle([12, 44, 36, 50], fill=AGUA_ESCURA)
    d.rectangle([12, 44, 36, 45], fill=AGUA_CLARA)
    d.rectangle([21, 36, 27, 44], fill=AGUA_ESCURA)
    d.rectangle([5, 6, 43, 37], fill=AGUA)
    d.rectangle([5, 6, 43, 8], fill=AGUA_CLARA)
    d.rectangle([8, 10, 40, 33], fill=(10, 40, 70, 255))
    d.rectangle([8, 10, 40, 33], outline=AGUA_CLARA)
    # O rosto: uma mancha clara, cabelo de onda, olhos e um sorriso
    d.ellipse([15, 13, 33, 31], fill=(150, 220, 235, 255))
    d.arc([12, 10, 36, 28], 190, 350, fill=AGUA_CLARA, width=2)
    if piscando:
        d.line([(19, 21), (22, 21)], fill=AGUA_ESCURA)
        d.line([(26, 21), (29, 21)], fill=AGUA_ESCURA)
    else:
        d.rectangle([19, 19, 21, 22], fill=AGUA_ESCURA)
        d.rectangle([27, 19, 29, 22], fill=AGUA_ESCURA)
    d.arc([19, 22, 29, 29], 20, 160, fill=AGUA_ESCURA)
    d.rectangle([34, 38, 38, 40], fill=AGUA_CLARA)     # led
    d.line([(24, 50), (24, 54), (34, 54)], fill=AGUA_CLARA)   # cabo azul
    d.line([(24, 50), (14, 54), (8, 52)], fill=AGUA_CLARA)    # um segundo cabo azul solto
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


def faixa_onda(quadro):
    """A faixa da Onda: 64x48, emenda nas laterais. Crista no topo (duas ondas por quadro), corpo que escurece e some para baixo."""
    img = Image.new("RGBA", (64, 48))
    px = img.load()
    for x in range(64):
        fase = (x + quadro * 16) / 64.0 * 2 * math.pi
        topo = 7 + int(round(2.2 * math.sin(fase) + 1.2 * math.sin(fase * 2 + 1.0)))
        for y in range(topo, 48):
            fundo = (y - topo) / float(48 - topo)
            alfa = int(235 - 150 * fundo)
            if y <= topo + 1:
                cor = ESPUMA
                alfa = 255
            elif y <= topo + 4:
                cor = AGUA_CLARA
            elif fundo < 0.55:
                cor = AGUA
            else:
                cor = AGUA_ESCURA
            px[x, y] = (cor[0], cor[1], cor[2], alfa)
    d = ImageDraw.Draw(img)
    for x0 in range(2 + quadro * 4, 64, 22):
        d.line([(x0, 20), (x0 + 7, 20)], fill=(AGUA_CLARA[0], AGUA_CLARA[1], AGUA_CLARA[2], 170))
        d.line([(x0 + 10, 30), (x0 + 15, 30)], fill=(AGUA_ESCURA[0], AGUA_ESCURA[1], AGUA_ESCURA[2], 200))
    return img


def ponta_onda(quadro):
    """A ponta da faixa na beira do vão: o corpo d'água à esquerda termina arredondado, com espuma e respingos que sobem."""
    img = Image.new("RGBA", (24, 48))
    d = ImageDraw.Draw(img)
    d.rectangle([0, 9, 15, 47], fill=(AGUA[0], AGUA[1], AGUA[2], 220))
    d.ellipse([4, 5, 22, 25], fill=(AGUA[0], AGUA[1], AGUA[2], 235))
    d.ellipse([4, 5, 22, 25], outline=ESPUMA)
    d.rectangle([0, 9, 8, 11], fill=ESPUMA)
    # Respingos: três gotas que sobem e voltam, uma defasada da outra
    for i, (gx, gy) in enumerate(((8, 4), (15, 1), (20, 8))):
        subida = int(round(3 * math.sin((quadro + i) / 4.0 * 2 * math.pi)))
        d.ellipse([gx - 1, gy - subida - 1, gx + 1, gy - subida + 1], fill=ESPUMA)
    for y in range(26, 48, 6):
        d.line([(10, y), (15, y)], fill=(AGUA_ESCURA[0], AGUA_ESCURA[1], AGUA_ESCURA[2], 190))
    return img


def rosto_onda(quadro):
    """Um rosto dentro da água: uma mancha clara com olhos e boca vazados, que ondula de quadro a quadro."""
    img = Image.new("RGBA", (40, 40))
    d = ImageDraw.Draw(img)
    ondula = quadro % 2
    d.ellipse([6, 3, 33, 36 + ondula], fill=(AGUA_CLARA[0], AGUA_CLARA[1], AGUA_CLARA[2], 150))
    d.ellipse([6, 3, 33, 36 + ondula], outline=(ESPUMA[0], ESPUMA[1], ESPUMA[2], 220))
    d.ellipse([11, 12, 17, 20], fill=AGUA_ESCURA)
    d.ellipse([22, 12, 28, 20], fill=AGUA_ESCURA)
    d.ellipse([16, 24, 23, 31 + ondula], fill=AGUA_ESCURA)
    d.point((14, 14), fill=ESPUMA)
    d.point((25, 14), fill=ESPUMA)
    return img


def tira(quadros, nome):
    largura, altura = quadros[0].size
    saida = Image.new("RGBA", (largura * len(quadros), altura))
    for i, q in enumerate(quadros):
        saida.paste(q, (i * largura, 0))
    saida.save(SAIDA + nome, optimize=True)


if __name__ == "__main__":
    tira([terminal(True), terminal(False), terminal_falso(False), terminal_falso(True)], "bp_terminal.png")
    tira([crista(q) for q in range(4)], "bp_agua.png")
    tira([reflexo(q) for q in range(4)], "bp_reflexo.png")
    tira([faixa_onda(q) for q in range(4)], "bp_ondafaixa.png")
    tira([ponta_onda(q) for q in range(4)], "bp_ondaponta.png")
    tira([rosto_onda(q) for q in range(4)], "bp_ondarosto.png")
    print("bp_terminal.png, bp_agua.png, bp_reflexo.png, bp_ondafaixa.png, bp_ondaponta.png e bp_ondarosto.png gerados")
