# Build de release do IARA

Gera um `iara.exe` só, que roda em qualquer Windows sem MSYS2, sem DLLs e sem a pasta `code/assets` ao lado: as imagens, os sons e as fotos dos créditos vão dentro do executável.

## Antes da primeira vez

1. MSYS2 instalado em `C:\msys64`, com gcc e raylib da variante UCRT64 (passo 3 do [CONTRIBUTING](../../CONTRIBUTING.md#0-configurar-o-ambiente)):

   ```bash
   pacman -S --needed git mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-raylib
   ```

2. Código atualizado da branch que vai virar o build (em geral, a `develop`):

   ```bash
   git checkout develop
   git pull origin develop
   ```

3. **Só para a versão com nuvem** (saves e rankings compartilhados entre os notebooks do evento): o arquivo `tools/nuvem/nuvem.local`, que não vai para o git, com a URL e a chave pública do Supabase. O formato está no [LEIA-ME da nuvem](../nuvem/LEIA-ME.md). Sem ele, o build sai normal e funciona só local.

## Gerar o executável

No PowerShell, na raiz do projeto:

```powershell
powershell -ExecutionPolicy Bypass -File tools/release/build_release.ps1
```

Saída: `build/release/iara.exe`. Copie só esse arquivo para onde quiser jogar.

O script avisa no fim se a nuvem entrou ("nuvem ligada") ou não ("o executavel funciona so local").

Para testar o build vendo os logs do raylib (por exemplo, se um controle não for reconhecido), gere com a janela de console:

```powershell
powershell -ExecutionPolicy Bypass -File tools/release/build_release.ps1 -Console
```

## Gerar o pacote para distribuir

Para mandar o jogo para outras máquinas, use o empacotador. Ele chama o `build_release.ps1` e junta o executável com o [LEIA-ME do jogador](../pacote/LEIA-ME.txt):

```powershell
powershell -ExecutionPolicy Bypass -File tools/pacote/empacotar.ps1
powershell -ExecutionPolicy Bypass -File tools/pacote/testar_pacote.ps1
```

Saída: `build/IARA-windows.zip`. O segundo comando abre o jogo do zip fora do repositório e sem o MSYS2 no PATH, como numa máquina de laboratório. O teste numa máquina de verdade, sem nada instalado, segue o [roteiro de máquina limpa](../../docs/fds/testes/maquina-limpa.md).

## Antes de gerar um build para o evento

- Rode a suíte completa: `powershell -ExecutionPolicy Bypass -File tools/tests/run_tests.ps1`, e depois `git checkout -- docs/fds/testes/evidencias`.
- Abra o `iara.exe` gerado e confira os dois controles: o aviso de conexão de cada um, o menu do Sobrevivência em dupla mostrando os dois conectados e a pausa ao desligar um deles.

## O que tem nesta pasta

| Arquivo | Para que serve |
|---|---|
| `build_release.ps1` | Monta o pacote de assets, compila e liga tudo de forma estática |
| `iara_pack.S` | Põe o pacote de assets dentro do executável |
| `iara.rc` e `iara.ico` | Ícone do executável (compilado com o `windres` do MSYS2) |
| `gota.png` | A gota com olhos, a mesma do ícone do site: a arte de onde sai o ícone do jogo |
| `gerar_icone.py` | Gera o `iara.ico` e o ícone da janela (`code/assets/icons/iara.png`) a partir da `gota.png`; só é preciso ao trocar o ícone |
