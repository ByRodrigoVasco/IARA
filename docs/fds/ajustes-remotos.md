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

Além dos 14 números gerais, o site ajusta cada inimigo, cada chefe, as ondas, cada poder, cada passiva, cada personagem, o jogador, as recompensas, a dupla e as regras da partida. São cerca de 600 campos, todos com o padrão igual às regras do jogo: sem mudança no site, a partida é a mesma de antes, inclusive nos sorteios. Geral e individual se multiplicam.

| Grupo | Chaves | O que muda |
|---|---|---|
| Inimigo | `en_<nome>_vida`, `_dano`, `_velocidade`, `_xp`, `_quantidade`, `_maximo`, `_ato` | Só aquele tipo. Quantidade 0 tira do jogo; `_maximo` é quantos podem estar vivos (660 = sem limite próprio); `_ato` é o ato em que ele começa a aparecer |
| Chefe | `ch_<nome>_vida`, `_dano`, `_velocidade`, `_recarga`, `_furia`, `_janela_dano`, `_janela_duracao`, `_janela_recarga`, `_fora` | Só aquele chefe. `_furia` em segundos de luta; `_fora` multiplica os 25% de dano que entram fora da janela, até 100% |
| Próprios de um chefe | `rene_troca`, `iara_terminal`, `iara_mare` | Segundos entre as trocas de lugar das casas do Renê, volta do terminal e velocidade da maré da IARA |
| Ondas | `max_total`, `max_ato1..5`, `duracao_ato1..5`, `onda_ritmo`, `onda_chefe`, `evento_*`, `extra_forca` | Máximo de vivos (geral e por ato), tempo até o chefe, ritmo, nascimentos durante o chefe, eventos ligados ou não e a força somada a cada volta da Hora Extra |
| Jogador e recompensas | `jogador_regen`, `jogador_coleta`, `marmita_cura`, `moedas_chefe` | Vida por segundo, alcance de coleta, cura da Marmita e moedas por chefe |
| Poder | `hab_<nome>_dano`, `_recarga`, `_quantidade`, `_area`, `_extra`, `_chance` | Só aquele poder, em todos os níveis. Quantidade soma (no máximo 8 de uma vez); `_extra` é o efeito próprio (alcance, duração, imunidade...) e soma na perfuração do Grampeador e na profundidade da Recursão; `_chance` pesa a carta nova e 0 tira o poder das cartas. Só existem os campos que o poder usa (`sv_ajuste_existe`) |
| Mira no chefe | `hab_<nome>_chefe` | Distância, em px, em que o poder mira primeiro no chefe, mesmo com inimigos mais perto; 0 desliga. Veja a seguir |
| Passiva | `pas_<nome>_efeito`, `_chance` | Quanto cada nível vale e a chance da carta. A luz da Lanterna não se ajusta |
| Personagem | `pe_<nome>_<atributo>` (21 atributos) | O próprio valor do atributo; o padrão é o da ficha de `sv_rules.c`. `_poder` é o poder inicial e vale na próxima partida |
| Regras | `jogo_ritmo`, `nivel_*`, `vagas_*`, `max_poder`, `max_passiva`, `ctrlz_*`, `verdade_*`, `eventos_ato`, `evento_fluxo`, `calmaria` | Ritmo, cartas, vagas, Ctrl+Z, casas V e F, eventos por ato e a calmaria antes da IARA |
| Todos os personagens | `jogador_recarga`, `_area`, `_duracao`, `_critico`, `_armadura`, `critico_dano`, `armadura_teto`, `cura_teto`, `invulneravel`, `hab_quantidade` | Entra por cima da ficha de cada um |
| Dupla | `dupla_*` | Inimigos, vida dos chefes, XP e o tempo e a vida de quem cai |
| Próprios de um inimigo ou chefe | `chefe_teto`, `chefe_combo`, `furia_*`, `rene_*`, `iara_*`, `chamado_forte`, `afogado_*`, `eco_*`, `auditor_bonus` | As regras de cada luta |

### Mira no chefe

Com multidão em volta, os poderes miravam só nos inimigos mais próximos e o chefe ficava protegido. Agora, se a borda do chefe está dentro da distância do poder, o primeiro disparo da rajada vai nele e os outros seguem a regra de antes; quem estiver no caminho ainda é atingido.

| Poder | Distância padrão |
|---|---|
| Fibra Óptica | 320 px |
| Deploy em Produção, Nota Fiscal, Aviso Prévio, Mapa de Calor | 300 px |
| Grampeador, Caneca Arremessada, Negação | 260 px |
| Recursão | 240 px |
| Modus Ponens, Elástico | 0 (são de multidão; dá para ligar no site) |

O Prompt da IARA já escolhia o mais forte. Os poderes em volta do jogador não miram. Medido com o chefe a 150 px atrás de uma parede de inimigos: Grampeador, Caneca, Deploy, Nota, Fibra, Negação e Recursão davam 0 de dano nele em 6 s e agora acertam (SV-2235).

Os pontos do ranking ficam de fora de propósito, para as partidas continuarem comparáveis.

Mudança no meio da partida: os atributos do personagem e das passivas caminham em 20 s, com a vida atual na mesma proporção (`follow_stats_adjust`). Vagas, cartas e níveis são números inteiros e valem na próxima escolha.

Limites que continuam valendo com qualquer ajuste: nenhum golpe de chefe passa do teto (`chefe_teto`, 30% da vida inicial no padrão), a tela comporta 660 inimigos e a velocidade de cada inimigo respeita o teto das regras. O Renê só anda na fúria, então a velocidade dele só aparece nela. A Auto-Resposta menor nasce da Auto-Resposta: o ato dela serve para atrasar ou desligar, não para adiantar. Na Hora Extra, o primeiro ato da volta usa o máximo e a duração do ato II.

Um jogo antigo ignora as chaves que não conhece. As configurações prontas do site trocam todos os números da tela; no banco só `facil`, `normal` e `dificil` têm nome próprio, e as outras ficam como `personalizado`. O site guarda configurações com nome em `iara_ajustes_perfis` (`iara_admin_perfis`, com a senha do admin, até 30).

## Ajuste local (acessibilidade)

Menu de cheats (Shift+F1 com a senha, depois F2), página **AJUSTES**: os 14 números gerais, presets Fácil/Normal/Difícil e o checkbox **Usar os valores desta página**. Ligado, o jogo ignora o site e usa só os números locais; desligado, vale o site e os números locais não se aplicam. Fica no `iara.ini` (`ajuste_local=`, `ajuste_<campo>=`).

Isso **não marca a partida como cheat** (não passa por nenhuma função `sv_cheat_*`): a partida entra no ranking, nas conquistas e no progresso. Qualquer outro cheat continua marcando como antes.

## Ranking

A partida manda `p_dificuldade`: o preset do site que valeu a partida inteira (`facil`, `normal`, `dificil`, `personalizado`), `misto` se a versão dos ajustes mudou no meio, ou `local` se o checkbox esteve ligado. O ranking público não devolve a coluna; só `iara_admin_ranking` (com a senha). Um banco sem o parâmetro novo devolve 404 e o jogo reenvia a partida sem ele.

## Banco

`tools/nuvem/supabase.sql` (idempotente) e `tools/nuvem/LEIA-ME.md` (como definir a `senha_admin`). Depois de 5 senhas erradas em 10 minutos, as tentativas ficam bloqueadas por 10 minutos.

## Testes

`code/tests/test_survival.c`, SV-1900 a SV-1936 (`test_ajustes_remotos`) e SV-2200 a SV-2219 (`test_ajustes_individuais`) e SV-2220 a SV-2234 (`test_ajustes_poderes_e_personagens`). A mira no chefe: SV-2235 a SV-2237 (`test_mira_no_chefe`).
