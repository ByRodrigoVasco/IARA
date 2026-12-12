"""
Gera o ícone do IARA a partir da gota com olhos, a mesma do ícone do site (IARA-Ranking-ao-vivo).

    python tools/release/gerar_icone.py

Entrada:
    tools/release/gota.png      (512x512) a gota, com fundo transparente

Saídas:
    code/assets/icons/iara.png  (256x256)  ícone da janela e da barra de tarefas (SetWindowIcon no main.c)
    tools/release/iara.ico      (16 a 256) ícone do iara.exe no Explorer, embutido pelo build_release.ps1

Precisa de Python 3 com Pillow.
"""

from pathlib import Path

from PIL import Image

RAIZ = Path(__file__).resolve().parents[2]
GOTA = RAIZ / "tools/release/gota.png"
PNG = RAIZ / "code/assets/icons/iara.png"
ICO = RAIZ / "tools/release/iara.ico"


def icone(lado=256):
    # A gota centralizada num quadrado transparente, reduzida da arte de 512 px
    gota = Image.open(GOTA).convert("RGBA")
    gota = gota.crop(gota.getbbox())
    margem = max(1, lado // 32)
    gota.thumbnail((lado - 2 * margem, lado - 2 * margem), Image.LANCZOS)
    im = Image.new("RGBA", (lado, lado), (0, 0, 0, 0))
    im.alpha_composite(gota, ((lado - gota.width) // 2, (lado - gota.height) // 2))
    return im


if __name__ == "__main__":
    grande = icone(256)
    grande.save(PNG)
    # Cada tamanho é reduzido direto da arte de 512 px, para não perder detalhe em cima de outra redução
    tamanhos = [16, 24, 32, 48, 64, 128, 256]
    grande.save(ICO, sizes=[(t, t) for t in tamanhos], append_images=[icone(t) for t in tamanhos[:-1]])
    print(f"{PNG.relative_to(RAIZ)} e {ICO.relative_to(RAIZ)} gerados")
