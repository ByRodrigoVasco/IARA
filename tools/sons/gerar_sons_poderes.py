"""
Sons dos poderes Elástico e Corretivo (passo 24), gerados por script (WAV mono, 22050 Hz, 16 bits, como os outros efeitos).

    python tools/sons/gerar_sons_poderes.py
        elastico.wav: o "tuim" de um elástico solto (senoide que desce de tom, com harmônicos e queda rápida).
        corretivo.wav: o "plof" de uma gota de corretivo (pulso grave com um chiado curto de líquido).

Só precisa de Python 3 (biblioteca padrão).
"""

import math
import random
import struct
import wave
from pathlib import Path

RAIZ = Path(__file__).resolve().parents[2]
AUDIO = RAIZ / "code/assets/audio"
TAXA = 22050


def gravar(nome, amostras):
    pico = max(1e-9, max(abs(a) for a in amostras))
    escala = 0.55 * 32767 / pico
    with wave.open(str(AUDIO / nome), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(TAXA)
        w.writeframes(b"".join(struct.pack("<h", int(a * escala)) for a in amostras))


def elastico():
    total = int(TAXA * 0.22)
    fase = 0.0
    saida = []
    for i in range(total):
        t = i / TAXA
        freq = 190 + 520 * math.exp(-t * 16)            # Desce de ~700 Hz para ~190 Hz
        fase += 2 * math.pi * freq / TAXA
        onda = math.sin(fase) + 0.45 * math.sin(2 * fase) + 0.2 * math.sin(3 * fase)
        ataque = min(1.0, i / (TAXA * 0.003))
        saida.append(onda * ataque * math.exp(-t * 15))
    gravar("elastico.wav", saida)


def corretivo():
    random.seed(24)
    total = int(TAXA * 0.2)
    fase = 0.0
    filtro = 0.0
    saida = []
    for i in range(total):
        t = i / TAXA
        freq = 110 + 260 * math.exp(-t * 28)            # Pulso grave que sobe e some, como uma gota
        fase += 2 * math.pi * freq / TAXA
        ruido = random.uniform(-1, 1)
        filtro += 0.35 * (ruido - filtro)               # Passa-baixa: o chiado do líquido
        corpo = math.sin(fase) * math.exp(-t * 20)
        chiado = filtro * 0.55 * math.exp(-t * 30)
        ataque = min(1.0, i / (TAXA * 0.002))
        saida.append((corpo + chiado) * ataque)
    gravar("corretivo.wav", saida)


if __name__ == "__main__":
    elastico()
    corretivo()
    print("elastico.wav e corretivo.wav gerados")
