<#
    Compila e executa a suite de testes do IARA.

    Uso, a partir de qualquer pasta do repositorio:
        powershell -ExecutionPolicy Bypass -File tools/tests/run_tests.ps1

    Sem -Modo roda tudo. Para testar so o modo que mudou:
        ... run_tests.ps1 -Modo historia
        ... run_tests.ps1 -Modo sobrevivencia
    PR para a main, ou mudanca em codigo comum aos dois modos, pede tudo.

    Para gravar o screencast, o modo pausado espera uma tecla entre um conjunto
    e o outro, para dar tempo de narrar:
        powershell -ExecutionPolicy Bypass -File tools/tests/run_tests.ps1 -Pausado

    Pre-requisitos: MSYS2 UCRT64 com gcc e raylib instalados (mesmo ambiente
    usado pela tarefa "build raylib" do VS Code).
#>

param(
    # Quais testes rodar.
    [ValidateSet("tudo", "historia", "sobrevivencia")]
    [string]$Modo = "tudo",

    # Espera uma tecla entre os conjuntos, para narrar com calma na gravacao.
    [switch]$Pausado
)

$ErrorActionPreference = "Stop"

# Espera uma tecla. Em terminal sem teclado (CI, saida redirecionada) a espera
# precisa ser por tempo: ReadKey nao falha nesse caso, ele trava para sempre.
function Wait-Narracao {
    if (-not $Pausado) { return }

    Write-Host ""

    $temTeclado = $true

    try {
        if ([Console]::IsInputRedirected) { $temTeclado = $false }
        if (-not [Environment]::UserInteractive) { $temTeclado = $false }
    }
    catch {
        $temTeclado = $false
    }

    if (-not $temTeclado) {
        Write-Host "  ---- pausa de 5s (sem teclado neste terminal) ----" -ForegroundColor DarkGray
        Start-Sleep -Seconds 5
        Write-Host ""
        return
    }

    Write-Host "  ---- pressione qualquer tecla para continuar ----" -ForegroundColor DarkGray

    try {
        $null = $Host.UI.RawUI.ReadKey("NoEcho,IncludeKeyDown")
    }
    catch {
        Start-Sleep -Seconds 5
    }

    Write-Host ""
}

$raiz = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
Set-Location $raiz

$saida = Join-Path $raiz "build/tests"
New-Item -ItemType Directory -Force -Path $saida | Out-Null
New-Item -ItemType Directory -Force -Path (Join-Path $raiz "docs/fds/testes/evidencias") | Out-Null

$incluir = @(
    "-Icode/src", "-Icode/src/core", "-Icode/src/screens",
    "-Icode/src/ui", "-Icode/src/game", "-Icode/src/survival", "-Icode/tests"
)

$raylib = @(
    "-IC:/msys64/ucrt64/include", "-LC:/msys64/ucrt64/lib",
    "-lraylib", "-lopengl32", "-lgdi32", "-lwinmm"
)

# Cada entrada: nome do executavel, titulo no relatorio e arquivos a compilar.
$suite = @(
    @{
        Nome  = "test_collisions"
        Modos = @("historia")
        Nota  = "Unidade: colisoes e movimento por eixo"
        Fonte = @("code/tests/test_collisions.c", "code/src/core/assets_fs.c", "code/src/game/collisions.c")
    },
    @{
        Nome  = "test_characters"
        Modos = @("historia", "sobrevivencia")
        Nota  = "Unidade: frames do andar"
        Fonte = @("code/tests/test_characters.c", "code/src/core/assets_fs.c", "code/src/game/characters.c")
    },
    @{
        Nome  = "test_npcs"
        Modos = @("historia")
        Nota  = "Unidade: dialogos e dicas dos NPCs"
        Fonte = @("code/tests/test_npcs.c", "code/src/core/assets_fs.c", "code/src/game/npcs.c",
                  "code/src/game/characters.c", "code/src/game/collisions.c",
                  "code/src/game/calendar.c", "code/src/ui/fonts.c")
    },
    @{
        Nome  = "test_ux"
        Modos = @("historia")
        Nota  = "Usabilidade: avisos, confirmacao, ajuda e pausa"
        Fonte = @(
            "code/tests/test_ux.c", "code/src/core/assets_fs.c", "code/src/core/controle.c",
            "code/src/ui/notice.c", "code/src/ui/ui_widgets.c", "code/src/ui/confirm_dialog.c",
            "code/src/screens/help.c", "code/src/ui/pause_menu.c",
            "code/src/ui/fonts.c", "code/src/core/helper.c", "code/src/core/game_state.c",
            "code/src/ui/accessibility.c", "code/src/game/calendar.c"
        )
    },
    @{
        Nome  = "test_symptoms"
        Modos = @("historia")
        Nota  = "Unidade: limiares dos sintomas visuais (US10)"
        Fonte = @("code/tests/test_symptoms.c", "code/src/core/assets_fs.c", "code/src/game/symptoms.c", "code/src/core/game_state.c", "code/src/game/calendar.c")
    },
    @{
        Nome  = "test_save"
        Modos = @("historia")
        Nota  = "Unidade: save e carregamento da partida"
        Fonte = @("code/tests/test_save.c", "code/src/core/assets_fs.c", "code/src/core/save.c", "code/src/core/game_state.c", "code/src/game/calendar.c")
    },
    @{
        Nome  = "test_save_slots"
        Modos = @("historia", "sobrevivencia")
        Nota  = "Unidade: saves em pastas, nomes unicos e apagar"
        Fonte = @("code/tests/test_save_slots.c", "code/src/core/assets_fs.c", "code/src/core/save_slots.c")
    },
    @{
        Nome  = "test_cloud"
        Modos = @("historia", "sobrevivencia")
        Nota  = "Unidade: nuvem sem rede, fila offline e respostas"
        Fonte = @("code/tests/test_cloud.c", "code/src/core/cloud.c", "code/src/core/cloud_json.c")
    },
    @{
        Nome  = "test_hints"
        Modos = @("historia")
        Nota  = "Unidade: dica no mural e pontuacao"
        Fonte = @(
            "code/tests/test_hints.c", "code/src/core/assets_fs.c", "code/src/game/hints.c", "code/src/game/collisions.c",
            "code/src/core/game_state.c", "code/src/core/helper.c", "code/src/ui/fonts.c", "code/src/game/calendar.c"
        )
    },
    @{
        Nome  = "test_sistema"
        Modos = @("historia")
        Nota  = "Sistema bloco 1: partida, movimento e colisoes"
        Fonte = @(
            "code/tests/test_sistema.c", "code/src/core/assets_fs.c", "code/src/core/controle.c",
            "code/src/game/collisions.c", "code/src/game/characters.c", "code/src/game/npcs.c",
            "code/src/ui/fonts.c", "code/src/ui/animations.c", "code/src/ui/button.c",
            "code/src/core/helper.c", "code/src/core/game_state.c",
            "code/src/ui/accessibility.c", "code/src/game/hints.c",
            "code/src/screens/computer_loop.c", "code/src/ui/cheat_sheet.c", "code/src/ui/computer_art.c", "code/src/ui/logic_text.c", "code/src/game/logic.c", "code/src/game/calendar.c",
            "code/src/core/audio.c",
            "code/src/ui/notice.c", "code/src/ui/ui_widgets.c", "code/src/ui/confirm_dialog.c",
            "code/src/screens/help.c", "code/src/ui/pause_menu.c",
            "code/src/game/symptoms.c", "code/src/ui/office_symptoms.c"
        )
    },
    @{
        Nome  = "test_conteudo"
        Modos = @("historia")
        Nota  = "Sistema bloco 2: quiz do computador e menu"
        Fonte = @(
            "code/tests/test_conteudo.c", "code/src/core/assets_fs.c", "code/src/core/controle.c",
            "code/src/ui/fonts.c", "code/src/ui/animations.c", "code/src/ui/button.c",
            "code/src/core/helper.c", "code/src/core/game_state.c", "code/src/ui/accessibility.c",
            "code/src/screens/settings.c", "code/src/core/preferences.c", "code/src/survival/sv_ajustes.c", "code/src/core/cloud_json.c", "code/src/ui/cheat_sheet.c", "code/src/ui/computer_art.c", "code/src/ui/logic_text.c", "code/src/game/logic.c", "code/src/game/calendar.c",
            "code/src/core/audio.c",
            "code/src/ui/notice.c", "code/src/ui/ui_widgets.c", "code/src/ui/confirm_dialog.c"
        )
    },
    @{
        Nome  = "test_fluxo"
        Modos = @("historia", "sobrevivencia")
        Nota  = "Sistema bloco 3: o jogo do inicio ao fim"
        # menu.c, game_loop.c, computer_loop.c e credits.c nao entram aqui: o teste os
        # inclui direto, para alcancar o estado interno de cada tela e conduzir
        # o jogo sem depender de teclado e mouse.
        Fonte = @(
            "code/tests/test_fluxo.c", "code/src/core/assets_fs.c",
            "code/src/core/state_machine.c", "code/src/core/game_state.c", "code/src/core/save.c", "code/src/core/save_slots.c",
            "code/src/core/cloud.c", "code/src/core/cloud_json.c", "code/src/core/cloud_http.c", "code/src/core/cloud_sync.c",
            "code/src/screens/mode_select.c", "code/src/screens/save_select.c", "code/src/screens/loading.c", "code/src/ui/screen_style.c",
            "code/src/core/helper.c", "code/src/screens/pre_menu.c",
            "code/src/game/collisions.c", "code/src/game/characters.c", "code/src/game/npcs.c",
            "code/src/ui/fonts.c", "code/src/ui/animations.c", "code/src/ui/button.c",
            "code/src/ui/accessibility.c", "code/src/game/hints.c", "code/src/screens/settings.c",
            "code/src/core/preferences.c", "code/src/ui/cheat_sheet.c", "code/src/ui/computer_art.c", "code/src/ui/logic_text.c", "code/src/game/logic.c", "code/src/game/calendar.c",
            "code/src/survival/sv_game.c", "code/src/survival/sv_boss.c", "code/src/survival/sv_render.c", "code/src/survival/sv_render_prova.c", "code/src/survival/sv_render_iara.c", "code/src/survival/sv_light.c", "code/src/survival/sv_ranking.c", "code/src/survival/sv_ranking_cloud.c", "code/src/survival/sv_duo.c", "code/src/survival/sv_medicao.c", "code/src/survival/sv_debug.c",
            "code/src/survival/sv_audio.c", "code/src/survival/sv_achievements.c", "code/src/survival/sv_map.c", "code/src/survival/sv_nav.c", "code/src/survival/sv_assets.c", "code/src/survival/sv_meta.c", "code/src/survival/sv_rules.c", "code/src/survival/sv_ajustes.c", "code/src/survival/sv_ajustes_cloud.c",
            "code/src/core/audio.c",
            "code/src/ui/notice.c", "code/src/ui/ui_widgets.c", "code/src/ui/confirm_dialog.c",
            "code/src/screens/help.c", "code/src/ui/pause_menu.c",
            "code/src/game/symptoms.c", "code/src/ui/office_symptoms.c"
        )
    },
    @{
        Nome  = "test_sprint03"
        Modos = @("historia")
        Nota  = "Sistema bloco 4: historias restantes da Sprint 03"
        # Inclui o test_fluxo.c e o audio.c direto, para trocar o teclado e registrar os
        # sons tocados; por isso o audio.c nao entra na lista.
        Fonte = @(
            "code/tests/test_sprint03.c", "code/src/core/assets_fs.c",
            "code/src/core/state_machine.c", "code/src/core/game_state.c", "code/src/core/save.c", "code/src/core/save_slots.c",
            "code/src/core/cloud.c", "code/src/core/cloud_json.c", "code/src/core/cloud_http.c", "code/src/core/cloud_sync.c",
            "code/src/screens/mode_select.c", "code/src/screens/save_select.c", "code/src/screens/loading.c", "code/src/ui/screen_style.c",
            "code/src/core/helper.c", "code/src/screens/pre_menu.c",
            "code/src/game/collisions.c", "code/src/game/characters.c", "code/src/game/npcs.c",
            "code/src/ui/fonts.c", "code/src/ui/animations.c", "code/src/ui/button.c",
            "code/src/ui/accessibility.c", "code/src/game/hints.c", "code/src/screens/settings.c",
            "code/src/core/preferences.c", "code/src/ui/cheat_sheet.c", "code/src/ui/computer_art.c", "code/src/ui/logic_text.c", "code/src/game/logic.c", "code/src/game/calendar.c",
            "code/src/survival/sv_game.c", "code/src/survival/sv_boss.c", "code/src/survival/sv_render.c", "code/src/survival/sv_render_prova.c", "code/src/survival/sv_render_iara.c", "code/src/survival/sv_light.c", "code/src/survival/sv_ranking.c", "code/src/survival/sv_ranking_cloud.c", "code/src/survival/sv_duo.c", "code/src/survival/sv_medicao.c", "code/src/survival/sv_debug.c",
            "code/src/survival/sv_audio.c", "code/src/survival/sv_achievements.c", "code/src/survival/sv_map.c", "code/src/survival/sv_nav.c", "code/src/survival/sv_assets.c", "code/src/survival/sv_meta.c", "code/src/survival/sv_rules.c", "code/src/survival/sv_ajustes.c", "code/src/survival/sv_ajustes_cloud.c",
            "code/src/ui/notice.c", "code/src/ui/ui_widgets.c", "code/src/ui/confirm_dialog.c",
            "code/src/screens/help.c", "code/src/ui/pause_menu.c",
            "code/src/game/symptoms.c", "code/src/ui/office_symptoms.c"
        )
    },
    @{
        Nome  = "test_survival"
        Modos = @("sobrevivencia")
        Nota  = "Modo Sobrevivencia: regras, progresso e uma partida simulada"
        Fonte = @(
            "code/tests/test_survival.c", "code/src/core/assets_fs.c",
            "code/src/survival/sv_rules.c", "code/src/survival/sv_ajustes.c", "code/src/core/cloud_json.c", "code/src/survival/sv_meta.c", "code/src/survival/sv_game.c",
            "code/src/survival/sv_boss.c", "code/src/survival/sv_audio.c", "code/src/survival/sv_map.c", "code/src/survival/sv_nav.c", "code/src/survival/sv_ranking.c", "code/src/survival/sv_duo.c", "code/src/survival/sv_medicao.c"
        )
    },
    @{
        Nome  = "test_controle"
        Modos = @("historia", "sobrevivencia")
        Nota  = "Controle (PS4, PS5 e Steam Input): direcionais, analogico e menus"
        Fonte = @(
            "code/tests/test_controle.c", "code/src/core/assets_fs.c",
            "code/src/core/game_state.c", "code/src/core/helper.c", "code/src/core/save_slots.c",
            "code/src/core/cloud.c", "code/src/core/cloud_json.c", "code/src/core/cloud_http.c", "code/src/core/cloud_sync.c",
            "code/src/ui/fonts.c", "code/src/ui/accessibility.c", "code/src/ui/notice.c", "code/src/ui/ui_widgets.c", "code/src/ui/screen_style.c",
            "code/src/game/characters.c", "code/src/game/calendar.c",
            "code/src/survival/sv_game.c", "code/src/survival/sv_boss.c", "code/src/survival/sv_render.c", "code/src/survival/sv_light.c",
            "code/src/survival/sv_ranking.c", "code/src/survival/sv_ranking_cloud.c", "code/src/survival/sv_duo.c", "code/src/survival/sv_debug.c",
            "code/src/survival/sv_audio.c", "code/src/survival/sv_achievements.c", "code/src/survival/sv_map.c", "code/src/survival/sv_assets.c",
            "code/src/survival/sv_meta.c", "code/src/survival/sv_rules.c",
            "code/src/survival/sv_render_prova.c", "code/src/survival/sv_render_iara.c", "code/src/survival/sv_medicao.c", "code/src/survival/sv_nav.c",
            "code/src/survival/sv_ajustes.c", "code/src/survival/sv_ajustes_cloud.c",
            "code/src/core/preferences.c", "code/src/core/audio.c"
        )
    }
)

if ($Modo -ne "tudo") {
    $suite = @($suite | Where-Object { $_.Modos -contains $Modo })
}

Write-Host ""
Write-Host "========================================================================"
Write-Host " IARA - SUITE DE TESTES (modo: $Modo)"
Write-Host " $(Get-Date -Format 'dd/MM/yyyy HH:mm')"
Write-Host "========================================================================"

# ---------------------------------------------------------------- compilacao
Write-Host ""
Write-Host "Compilando..."

foreach ($teste in $suite) {
    $exe = Join-Path $saida ($teste.Nome + ".exe")
    $argumentos = $teste.Fonte + $incluir + @("-o", $exe) + $raylib

    & gcc $argumentos

    if ($LASTEXITCODE -ne 0) {
        Write-Host "  ERRO ao compilar $($teste.Nome)" -ForegroundColor Red
        exit 1
    }

    Write-Host "  ok  $($teste.Nome)"
}

Wait-Narracao

# ----------------------------------------------------------------- execucao
$reprovados = @()

foreach ($teste in $suite) {
    $exe = Join-Path $saida ($teste.Nome + ".exe")

    # No modo sobrevivencia, o test_fluxo roda so os casos do Sobrevivencia
    if ($Modo -eq "sobrevivencia" -and $teste.Nome -eq "test_fluxo") { & $exe sobrevivencia }
    else { & $exe }

    if ($LASTEXITCODE -ne 0) {
        $reprovados += $teste
    }

    Wait-Narracao
}

# ------------------------------------------------------------------ resumo
Write-Host "========================================================================"
Write-Host " RESUMO DA SUITE"
Write-Host "========================================================================"

foreach ($teste in $suite) {
    $falhou = $false

    foreach ($r in $reprovados) {
        if ($r.Nome -eq $teste.Nome) { $falhou = $true }
    }

    if ($falhou) {
        Write-Host ("  FALHA  {0,-16} {1}" -f $teste.Nome, $teste.Nota) -ForegroundColor Red
    }
    else {
        Write-Host ("  OK     {0,-16} {1}" -f $teste.Nome, $teste.Nota) -ForegroundColor Green
    }
}

Write-Host ""

if ($reprovados.Count -eq 0) {
    Write-Host " Todos os $($suite.Count) conjuntos passaram." -ForegroundColor Green
    Write-Host "========================================================================"
    Write-Host ""
    exit 0
}

Write-Host " $($reprovados.Count) de $($suite.Count) conjuntos com falha. Veja os casos marcados [FALHA] acima." -ForegroundColor Red
Write-Host " Bugs conhecidos e seu status: docs/fds/testes/README.md" -ForegroundColor Yellow
Write-Host "========================================================================"
Write-Host ""
exit 1
