# Ajustes remotos de dificuldade (modo admin)

Controle da dificuldade do Sobrevivência pelo site (`/admin`), ao vivo e sem ninguém sentir. Código: `code/src/survival/sv_ajustes.c/.h` (valores, interpolação, parser, rótulo), `sv_ajustes_cloud.c` (leitura a cada ~60 s), `cloud.c` (`cloud_read_adjustments`, rótulo de dificuldade na partida) e `tools/nuvem/supabase.sql` (tabelas `iara_ajustes` e `iara_ajustes_perfis`, funções do admin).

## Como funciona

- O jogo lê `iara_ler_ajustes` a cada ~60 s por uma thread própria do `cloud.c` (nunca trava quadro). Falha de rede, banco sem a função ou build sem nuvem: ficam os últimos valores, ou o padrão (idêntico ao jogo sem ajustes).
- Cada valor em vigor caminha até o alvo em 20 s, em linha reta (`SV_AJUSTE_SMOOTH_SECONDS`), nunca em degrau.
- Vida de inimigo e de chefe já vivos não muda; só os que nascem depois. A duração e a recarga da janela nova valem da próxima janela; a aberta não é cortada. Vida máxima do jogador muda gradualmente mantendo a proporção da vida atual.
- Nada na interface indica o ajuste (sem aviso, som, texto ou ícone). A ficha do personagem continua mostrando os números do personagem, sem o ajuste.
- Campos e faixas: veja `sv_ajustes.c` (tabela `info`), idêntica à de `iara_ajustes_faixas` no banco e à de `ajustes-campos.js` no site. Padrão: tudo 1,0; janela 5 s e recarga 20 s (`SV_BOSS_WINDOW_*` continuam sendo o padrão).
- Piso da duração da janela na Hora Extra: 60% da duração ajustada (3 s no padrão).

## Ajustes individuais

Além dos 14 números gerais, o site ajusta cada inimigo, cada chefe, as ondas, o jogador e as recompensas. São 164 campos, todos com o padrão igual às regras do jogo: sem mudança no site, a partida é a mesma de antes, inclusive nos sorteios. Geral e individual se multiplicam.

| Grupo | Chaves | O que muda |
|---|---|---|
| Inimigo | `en_<nome>_vida`, `_dano`, `_velocidade`, `_xp`, `_quantidade`, `_maximo`, `_ato` | Só aquele tipo. Quantidade 0 tira do jogo; `_maximo` é quantos podem estar vivos (660 = sem limite próprio); `_ato` é o ato em que ele começa a aparecer |
| Chefe | `ch_<nome>_vida`, `_dano`, `_velocidade`, `_recarga`, `_furia`, `_janela_dano`, `_janela_duracao`, `_janela_recarga`, `_fora` | Só aquele chefe. `_furia` em segundos de luta; `_fora` multiplica os 25% de dano que entram fora da janela, até 100% |
| Próprios de um chefe | `rene_troca`, `iara_terminal`, `iara_mare` | Segundos entre as trocas de lugar das casas do Renê, volta do terminal e velocidade da maré da IARA |
| Ondas | `max_total`, `max_ato1..5`, `duracao_ato1..5`, `onda_ritmo`, `onda_chefe`, `evento_*`, `extra_forca` | Máximo de vivos (geral e por ato), tempo até o chefe, ritmo, nascimentos durante o chefe, eventos ligados ou não e a força somada a cada volta da Hora Extra |
| Jogador e recompensas | `jogador_regen`, `jogador_coleta`, `marmita_cura`, `moedas_chefe` | Vida por segundo, alcance de coleta, cura da Marmita e moedas por chefe |

Limites que continuam valendo com qualquer ajuste: nenhum golpe de chefe passa de 30% da vida inicial, a tela comporta 660 inimigos e a velocidade de cada inimigo respeita o teto das regras. O Renê só anda na fúria, então a velocidade dele só aparece nela. A Auto-Resposta menor nasce da Auto-Resposta: o ato dela serve para atrasar ou desligar, não para adiantar. Na Hora Extra, o primeiro ato da volta usa o máximo e a duração do ato II.

Um jogo antigo ignora as chaves que não conhece. As dificuldades prontas mexem só nos 14 números gerais. O site guarda configurações com nome em `iara_ajustes_perfis` (`iara_admin_perfis`, com a senha do admin, até 30).

## Ajuste local (acessibilidade)

Menu de cheats (Shift+F1 com a senha, depois F2), página **AJUSTES**: os 14 números gerais, presets Fácil/Normal/Difícil e o checkbox **Usar os valores desta página**. Ligado, o jogo ignora o site e usa só os números locais; desligado, vale o site e os números locais não se aplicam. Fica no `iara.ini` (`ajuste_local=`, `ajuste_<campo>=`).

Isso **não marca a partida como cheat** (não passa por nenhuma função `sv_cheat_*`): a partida entra no ranking, nas conquistas e no progresso. Qualquer outro cheat continua marcando como antes.

## Ranking

A partida manda `p_dificuldade`: o preset do site que valeu a partida inteira (`facil`, `normal`, `dificil`, `personalizado`), `misto` se a versão dos ajustes mudou no meio, ou `local` se o checkbox esteve ligado. O ranking público não devolve a coluna; só `iara_admin_ranking` (com a senha). Um banco sem o parâmetro novo devolve 404 e o jogo reenvia a partida sem ele.

## Banco

`tools/nuvem/supabase.sql` (idempotente) e `tools/nuvem/LEIA-ME.md` (como definir a `senha_admin`). Depois de 5 senhas erradas em 10 minutos, as tentativas ficam bloqueadas por 10 minutos.

## Testes

`code/tests/test_survival.c`, SV-1900 a SV-1936 (`test_ajustes_remotos`) e SV-2200 a SV-2219 (`test_ajustes_individuais`).
