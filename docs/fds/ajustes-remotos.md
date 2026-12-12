# Ajustes remotos de dificuldade (modo admin)

Controle da dificuldade do Sobrevivência pelo site (`/admin`), ao vivo e sem ninguém sentir. Código: `code/src/survival/sv_ajustes.c/.h` (valores, interpolação, parser, rótulo), `sv_ajustes_cloud.c` (leitura a cada ~60 s), `cloud.c` (`cloud_read_adjustments`, rótulo de dificuldade na partida) e `tools/nuvem/supabase.sql` (tabela `iara_ajustes`, funções do admin).

## Como funciona

- O jogo lê `iara_ler_ajustes` a cada ~60 s por uma thread própria do `cloud.c` (nunca trava quadro). Falha de rede, banco sem a função ou build sem nuvem: ficam os últimos valores, ou o padrão (idêntico ao jogo sem ajustes).
- Cada valor em vigor caminha até o alvo em 20 s, em linha reta (`SV_AJUSTE_SMOOTH_SECONDS`), nunca em degrau.
- Vida de inimigo e de chefe já vivos não muda; só os que nascem depois. A duração e a recarga da janela nova valem da próxima janela; a aberta não é cortada. Vida máxima do jogador muda gradualmente mantendo a proporção da vida atual.
- Nada na interface indica o ajuste (sem aviso, som, texto ou ícone). A ficha do personagem continua mostrando os números do personagem, sem o ajuste.
- Campos e faixas: veja `sv_ajustes.c` (tabela `info`), idêntica à validação de `iara_salvar_ajustes`. Padrão: tudo 1,0; janela 5 s e recarga 20 s (`SV_BOSS_WINDOW_*` continuam sendo o padrão).
- Piso da duração da janela na Hora Extra: 60% da duração ajustada (3 s no padrão).

## Ajuste local (acessibilidade)

Menu de cheats (Shift+F1 com a senha, depois F2), página **AJUSTES**: os mesmos campos, presets Fácil/Normal/Difícil e o checkbox **Ignorar configurações gerais**. Ligado, o jogo ignora o site e usa só os números locais; desligado, vale o site e os números locais não se aplicam. Fica no `iara.ini` (`ajuste_local=`, `ajuste_<campo>=`).

Isso **não marca a partida como cheat** (não passa por nenhuma função `sv_cheat_*`): a partida entra no ranking, nas conquistas e no progresso. Qualquer outro cheat continua marcando como antes.

## Ranking

A partida manda `p_dificuldade`: o preset do site que valeu a partida inteira (`facil`, `normal`, `dificil`, `personalizado`), `misto` se a versão dos ajustes mudou no meio, ou `local` se o checkbox esteve ligado. O ranking público não devolve a coluna; só `iara_admin_ranking` (com a senha). Um banco sem o parâmetro novo devolve 404 e o jogo reenvia a partida sem ele.

## Banco

`tools/nuvem/supabase.sql` (idempotente) e `tools/nuvem/LEIA-ME.md` (como definir a `senha_admin`). Depois de 5 senhas erradas em 10 minutos, as tentativas ficam bloqueadas por 10 minutos.

## Testes

`code/tests/test_survival.c`, SV-1900 a SV-1936 (`test_ajustes_remotos`).
