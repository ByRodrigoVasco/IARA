# Plano: nova interface do Modo Sobrevivência

Branch: `feature/interface-sobrevivencia`, criada a partir da `develop`.
Mockups: https://claude.ai/artifact/WTJyDU84YLMHJT2i8pqjv8

## Objetivo

Deixar a partida com uma interface limpa, inspirada no Vampire Survivors, mas com a cara do IARA:

1. A barra de XP atravessa o topo da tela de uma borda à outra.
2. Os poderes e o tempo ficam logo abaixo dessa barra.
3. A vida aparece numa barrinha embaixo do personagem.
4. A tela de novo nível mostra os atributos do jogador ("Ficha do funcionário").
5. Toda tentativa termina com um relatório ("Relatório do expediente").

## Referências

| Jogo | O que aproveitamos |
|---|---|
| Vampire Survivors | Barra de XP no topo, vida embaixo do personagem, painel de status no novo nível e relatório final por arma |
| Brotato | Ficha de atributos aberta ao lado da escolha, com o valor que muda em destaque |
| Halls of Torment | Resumo final com dano e DPS por habilidade |
| 20 Minutes Till Dawn | HUD mínimo, sem caixas, com a informação perto de onde o olho já está |

O "nosso jeito" fica em três pontos: a carta em foco acende na ficha a linha que vai mudar, o relatório diz quem demitiu o jogador e todos os textos seguem o tema de escritório (Banco de Horas, expediente, demissão).

## Onde está hoje

| Tela | Função | Arquivo |
|---|---|---|
| HUD solo | `draw_hud()` | `code/src/survival/sv_render.c:1108` |
| HUD da dupla | `draw_duo_panel()` | `code/src/survival/sv_render.c:1051` |
| Novo nível | `sv_render_levelup()` | `code/src/survival/sv_render.c:1449` |
| Vitória / hora extra | `render_victory()` | `code/src/survival/survival.c:1038` |
| Fim da partida | `render_over()` | `code/src/survival/survival.c:1161` |

Toda a interface escala a partir de 1080p com `sv_ui()`. As cores e a fonte (VT323) continuam as mesmas.

## Etapas

Cada etapa compila e roda sozinha, para poder testar e commitar uma de cada vez.

### Etapa 1: HUD solo

Arquivo: `sv_render.c`, função `draw_hud()`.

- **Barra de XP no topo:** largura total da tela, 30 px na referência 1080p, cor `COLOR_XP`, fundo escuro e "NÍVEL n" na ponta direita. Ela substitui a barra de XP de 300 px no canto.
- **Linha abaixo da barra:**
  - à esquerda, as armas (espaços de 48 px) e, embaixo delas, os passivos (espaços de 36 px), com o nível de cada um no canto do ícone. A quantidade de espaços vem de `SV_MAX_WEAPONS` e `SV_MAX_PASSIVES`, e o nível é alinhado à direita. Assim a linha já aceita as 5 + 5 vagas e os níveis até 10 do rebalanceamento sem mudar o desenho;
  - no centro, o tempo e o ato. O texto do relógio é do rebalanceamento (passo 1: só o tempo total e `sv_act_name(sv_run.act_number)`); a interface só decide onde ele fica;
  - à direita, o Banco de Horas e os abates.
  - Os poderes saem do canto de baixo, onde estão hoje.
- **Vida embaixo do personagem:** uma barra de 60 x 8 px abaixo dos pés, desenhada em coordenadas do mundo convertidas para tela (`GetWorldToScreen2D`), cor `COLOR_HP`. Ela segue o personagem e pisca quando ele leva dano (`hurt_flash`). A barra de vida do canto sai.
- **Barra do chefe:** fica no centro, logo abaixo do ato, sem encostar nos poderes. Deixa uma linha livre embaixo dela para o estado da luta do rebalanceamento (passo 5: janela de vulnerabilidade aberta e fúria depois de 3 min). Hoje essa linha mostra os escudos do Renê.
- **Botão de velocidade** (`sv_speed_button_rect`): continua embaixo à direita, sozinho.
- **Avisos (`banner`), aviso da Vera Fischer e da Função Pura:** conferir se nada fica atrás da barra nova. Os avisos de evento do rebalanceamento (passo 2: faixa de 2 s e marcas na borda da tela) também começam abaixo da barra de XP: a borda de cima útil é `HUD_XP_BAR_H`, e não o 0 da tela.

Pronto quando: a partida solo mostra o layout do mockup "HUD solo" em 1280x720, 1920x1080 e na janela de teste do monitor ARZOPA.

### Etapa 2: HUD da dupla

Arquivo: `sv_render.c`, funções `draw_hud()` e `draw_duo_panel()`.

- **Barra de XP dividida:** a metade esquerda é do J1 (vermelho, 255,90,100) e enche da esquerda para o centro; a metade direita é do J2 (azul, 90,170,255) e enche da direita para o centro. Cada metade mostra o nível do seu jogador ("J1 · NÍVEL 6" e "NÍVEL 5 · J2").
- **Poderes espelhados:** os do J1 no canto esquerdo, os do J2 no canto direito, os dois logo abaixo da barra.
- **Contador de cada jogador:** cada um tem o seu Banco de Horas e os seus abates, na mesma linha dos poderes dele (ajuste feito no mockup).
  - O do J1 fica à direita dos poderes do J1.
  - O do J2 fica à esquerda dos poderes do J2.
  - Os abates já existem por jogador (`stats.kills`). O Banco de Horas por jogador é novo: `stats.coins`, somado para quem pegou a moeda. O total da partida (`sv_run.coins`) continua igual e é ele que vai para o save.
- **Tempo e ato:** sozinhos no centro.
- **Vida:** cada personagem tem a sua barra embaixo, com a etiqueta J1 ou J2. Quem caiu (`down`) mostra a barra de levantar (`revive`) no lugar da vida.
- A borda vermelha de vida baixa continua.

Os dados de cada jogador vêm de `sv_duo_player(index)`, que já devolve o jogador certo esteja ele ativo ou guardado em `seats`.

Pronto quando: as duas metades sobem de forma independente e os poderes de cada um aparecem no lado certo.

### Etapa 3: Ficha do funcionário no novo nível

Arquivo: `sv_render.c`, função `sv_render_levelup()`.

- **Barra de XP cheia:** continua visível no topo, por cima do escurecimento.
- **Painel à esquerda (300 x 660 px):** retrato do personagem, nome e três grupos de atributos.

  | Grupo | Atributos (campo do `SvPlayer`) |
  |---|---|
  | Sobrevivência | Vida (`hp`/`max_hp`), Regeneração (`regen`), Armadura (`armor`), Velocidade (`speed_mult`) |
  | Ataque | Dano (`dmg_mult`), Recarga (`cooldown_mult`), Área (`area_mult`), Duração (`duration_mult`), Crítico (`crit_chance`) |
  | Coleta | Alcance de coleta (`magnet_range`), XP ganho (`xp_mult`), Sorte (`coin_luck`), Visão (`vision_mult`) |

  Os campos acima dizem de onde vem cada número, mas a ficha não faz conta sobre eles. Ela mostra o valor efetivo, lido das mesmas funções que o jogo usa: armadura em % e com o teto de 50% de redução, cura por segundo com o teto de 2% da vida e assim por diante. Se a função ainda não existir, ela é criada em `sv_game.c` e o jogo passa a usá-la também. Assim, quando o rebalanceamento (passo 4) trocar a regra, a ficha acompanha sozinha.

  Embaixo dos grupos ficam os poderes que o jogador já tem, com o nível de cada um.
- **As três cartas:** passam para a direita do painel, com o mesmo conteúdo de hoje.
- **Destaque da carta em foco** (parâmetro `selected`):
  - Se a carta é um passivo, a linha do atributo que ele muda fica verde e mostra "de → para", com os mesmos números que a carta já calcula.
  - Se a carta é uma arma que o jogador já tem, o ícone dela no painel acende.
  - Se a carta é uma arma nova, aparece um espaço novo com o ícone em verde.
  - As cartas do nível máximo do rebalanceamento (Banco de Horas e pontos) não acendem nada. A Marmita acende a linha da Vida.
- **Dupla:** o painel mostra a ficha de quem está escolhendo (`sv_run.chooser`), com a cor dele no título.
- **Função nova:** `passive_stat_row(int passive_id)` em `sv_game.c` liga cada passivo à linha que ele muda. A tabela `passive_defs` já tem os rótulos.

Pronto quando: andar entre as cartas com o teclado ou o controle troca a linha acesa, e os números batem com a carta.

### Etapa 4: dados novos para o relatório

Arquivos: `sv_game.h` e `sv_game.c`.

A `develop` já tem o `SvPlayerStats` dentro do `SvPlayer`, com `kills`, `falls`, `revived`, `revives_given` e `damage_dealt`. Ele foi criado para a tabela da dupla no fim da partida. Os campos novos entram nele, então `sv_duo_use()` já os troca junto com o resto e cada jogador fica com os seus números.

```c
int   coins;                    // Banco de Horas que este jogador pegou (contador da dupla)
float weapon_damage[W_COUNT];   // Dano de cada arma (o total continua em damage_dealt)
float weapon_since[W_COUNT];    // sv_run.time em que a arma entrou (para o DPS)
int   killed_by_kind;           // 0 inimigo, 1 chefe, 2 perigo do mapa
int   killed_by_id;             // Tipo do inimigo, id do chefe ou do perigo
int   killed_by_streak;         // Golpes seguidos do mesmo autor antes da queda
```

- **Dano por arma:** `damage_enemy()` e `sv_damage_boss()` já somam o dano em `damage_dealt`, limitado à vida que o alvo ainda tinha. Mas eles não sabem qual arma bateu.
  - Passar a ter um parâmetro `int weapon`.
  - Cada chamada informa o `W_*` dela.
  - Somar em `weapon_damage[weapon]` no mesmo ponto e com o mesmo limite do `damage_dealt`. No chefe, isso vale depois da resistência e da janela do rebalanceamento (passo 5), que ficam dentro de `sv_damage_boss()`.
  - Quem mudar a assinatura por último (esta branch ou a do rebalanceamento) ajusta as chamadas novas da outra.
  - O que não vem de arma (espinhos, colegas) entra numa linha "Outros".
- **Banco de Horas por jogador:** somar em `stats.coins` de quem pegou a moeda, no mesmo ponto em que soma `sv_run.coins` (coleta de itens, `sv_game.c:2332`). A moeda por ato concluído do rebalanceamento (passo 6) não é pega no chão: na dupla, metade vai para cada jogador.
- **Momento em que a arma entrou:** gravar `weapon_since` na hora em que a arma é adicionada (`sv_game.c:2724` e `sv_game.c:3207`) e na arma inicial de cada personagem.
- **Quem demitiu o jogador:** reaproveita a medição do passo 0 do rebalanceamento, que já declara a origem de cada golpe (`sv_medicao_causa(SvCausa, id)` antes do golpe e `sv_medicao_golpe_inicio()` no começo de `sv_hurt_player()`).
  - Não existe uma segunda variável de origem: os campos `killed_by_*` do jogador copiam a causa da medição quando a vida chega a zero.
  - A contagem de golpes seguidos do mesmo autor fica junto da causa, na própria medição.
  - Por isso esta etapa só começa depois que o passo 0 entrar na `develop`.
- **DPS:** `weapon_damage / (fim - weapon_since)`, calculado só na hora de desenhar.

Pronto quando: os testes novos da etapa 7 passam.

**Andamento (09/12):** feita sem esperar o passo 0, que segue no PR #153.

- **Dano por poder:** `SvPlayerStats` guarda `weapon_damage[W_COUNT]`, `other_damage` (Espinhos e o resto) e `weapon_since[W_COUNT]`. Tiros e áreas levam o poder que os criou (campo `weapon`), e `sv_credit_damage()` soma no jogador em cena e no poder atual.
- **Quem demitiu:** quem machuca o jogador chama `sv_hit_cause(SV_HIT_ENEMY ou SV_HIT_BOSS, id)` antes do golpe. O golpe que zera a vida grava `killed_by_kind` e `killed_by_id`.
- **Fusão com o rebalanceamento:** quando o PR #153 entrar, cada `sv_hit_cause` fica ao lado do `sv_medicao_causa` do mesmo ponto. Dá para trocar os dois por uma chamada só, sem mudar o relatório.
- **Sequência de golpes:** a contagem de golpes seguidos ("no Nº golpe seguido") ficou de fora; o relatório mostra só quem demitiu.
- **Testes:** SVI-10 a SVI-15.

### Etapa 5: Relatório do expediente

Arquivo: `survival.c`, função `render_over()`.

- **Título:** "VOCÊ FOI DEMITIDO" em vermelho na derrota e "A IARA FOI DESLIGADA" em verde na vitória.
- **Coluna da esquerda:**
  - retrato e "Nome · Solo/Dupla · Ato N";
  - Sobreviveu, Nível, Inimigos, Chefes, Dano total e Pontos;
  - "Demitido por: {nome}, no Nº golpe seguido", com o sprite do inimigo (só na derrota);
  - "+N Banco de Horas" e o saldo;
  - a posição no ranking.
- **Coluna da direita:** a tabela por poder com Poder, Nv., Dano, Tempo e DPS. Ela vem ordenada por dano, e o maior dano e o maior DPS ficam em dourado. Embaixo vêm a explicação curta do DPS e a linha dos passivos com os níveis.
- **Ato:** "Ato N" usa `sv_act_name()`, e N pode passar de V na Hora Extra (VI, VII...).
- **Pontos:** vêm de uma função única do ranking (passo 7 do rebalanceamento: pontos por segundo, por inimigo, por ato e regras da Hora Extra). O relatório não refaz a conta.
- **Dupla:** duas abas, J1 e J2, que se trocam com Q/E ou LB/RB. O resumo da partida é o mesmo nas duas. Cada aba mostra os números do jogador: abates, Banco de Horas, dano, quedas, vezes que foi levantado e vezes que levantou o parceiro. Esses números substituem a tabela da dupla que já existe hoje no fim da partida.
- **Botões:** "MENU DA SOBREVIVÊNCIA" e "SAIR PARA O MENU", como hoje.
- **Ranking:** o top 5 de hoje sai e fica só a linha da posição. Isso está nas decisões abaixo.
- **Partida trapaceada:** um aviso pequeno, "partida de teste: não conta", no lugar do Banco de Horas.

Pronto quando: as telas de derrota e vitória, no solo e na dupla, ficam iguais ao mockup "Relatório", com os números reais da partida.

**Andamento (09/12):** pronto. A tabela por poder mostra Poder, Nv., Dano, Tempo e DPS, do maior dano para o menor, com o maior dano e o maior DPS em dourado e a linha "Outros" embaixo. "Demitido por" aparece na derrota (na dupla, um nome para cada jogador). Os pontos saem de `sv_ranking_score()`, a mesma conta do ranking.

### Etapa 6: vitória e hora extra

Arquivo: `survival.c`, função `render_victory()`.

- A escolha entre "continuar na hora extra" e "encerrar" continua.
- Com o rebalanceamento (passo 1), vencer é derrotar a IARA e o "tudo em dobro" sai. O texto da vitória não fala em dobro: a Hora Extra é a próxima volta pelos chefes, mais forte a cada ciclo.
- Ela ganha o mesmo visual do relatório: título verde e o resumo da partida até a queda da IARA.
- Quem encerra vai para o relatório (etapa 5). Quem continua volta para a partida, e o relatório final aparece só quando a hora extra acabar.

**Andamento (09/12):** a vitória ganhou o resumo do relatório: Sobreviveu, Nível, Inimigos e Chefes, lado a lado. O texto do "dobro" continua porque ainda é a regra do jogo na `develop` e sai junto com o passo 1 do rebalanceamento.

### Etapa 7: testes e documentação

- **`code/tests/test_survival.c`:**
  - o dano de uma arma soma em `weapon_damage` dela e não nas outras, e a soma das armas e dos "Outros" bate com `damage_dealt`;
  - a moeda soma em `stats.coins` de quem a pegou e também em `sv_run.coins`;
  - o dano somado não passa da vida do alvo;
  - `weapon_since` fica gravado quando a arma entra;
  - o golpe que zera a vida grava `killed_by_*` e a sequência de golpes;
  - na dupla, cada jogador guarda os seus números;
  - `passive_stat_row()` liga cada passivo a uma linha.
- **Rodar só o modo alterado:** `tools/tests/run_tests.ps1 -Modo sobrevivencia`.
- **Teste à mão no monitor ARZOPA:** alteração local em `janela_de_teste.h` e `main.c`, nunca comitada.
- **Documentos:** atualizar `docs/fds/testes/bugs.md` com o que aparecer, atualizar o manual do modo e regenerar o Artifact-manual.

**Andamento (09/12):** os testes estão em `test_survival.c` (SVI-01 a SVI-15), e nenhum bug novo apareceu para o `bugs.md`. O texto da nova interface (tela da partida, ficha e relatório) já está no gerador do manual. O Artifact **não** foi republicado porque o gerador parou nos 14 poderes da época e a `develop` tem 17, além de passivas novas. Pô-lo em dia é um trabalho à parte.

## Compatibilidade com o rebalanceamento

A branch `feature/rebalanceamento-sobrevivencia` segue `docs/fds/plano-rebalanceamento-sobrevivencia.md`. Ela mexe nos mesmos arquivos (`sv_render.c`, `sv_game.c`, `sv_boss.c`, `survival.c`), e a Parte 5 dela tem a tabela "Compatibilidade com a nova interface". Esta seção é a mesma tabela vista daqui.

| Ponto | O que o rebalanceamento muda | O que esta branch faz |
|---|---|---|
| Relógio e ato | Passo 1: só o tempo total, `sv_run.act_number` e o fim de `SV_RUN_SECONDS` | Só posiciona o tempo e o ato. O texto vem de `sv_act_*` e do tempo total, sem conta própria |
| Vagas e níveis | Passo 4: 5 poderes e 5 passivas, até o nível 10 | Espaços desenhados a partir de `SV_MAX_WEAPONS` e `SV_MAX_PASSIVES`, nível alinhado à direita (cabe "10") |
| Armadura e tetos | Passo 4: armadura em %, redução até 50%, cura até 2% da vida por segundo | A ficha mostra a armadura em % e os valores já com o teto, lidos das mesmas funções que o jogo usa |
| Cartas do nível máximo | Passo 4: Banco de Horas, pontos e Marmita (só abaixo de 50% de vida) | A ficha não acende linha para elas; a Marmita acende a Vida |
| Chefes | Passo 5: resistência, janela de vulnerabilidade e fúria depois de 3 min | Linha livre embaixo da barra do chefe para a janela e a fúria |
| Eventos, Eco e Auditor | Passo 2: avisos de 2 s, aviso de 1 s do Eco, Auditor com XP | Avisos e marcas de borda começam abaixo da barra de XP |
| Dano por arma | Passo 5: resistência dentro de `sv_damage_boss()` | `weapon_damage` soma depois da resistência, como o `damage_dealt` |
| Quem demitiu | Passo 0: `sv_medicao_causa` e `sv_medicao_golpe_inicio` | Uma só origem do golpe; os campos `killed_by_*` copiam a da medição |
| Banco de Horas por jogador | Passo 6: moedas por ato concluído | Na dupla, metade para cada um em `stats.coins`; o total segue em `sv_run.coins` |
| Pontos | Passo 7: pontuação nova | O relatório lê de uma função única do ranking |
| Vitória e Hora Extra | Passo 1: vitória = IARA derrotada, sem "tudo em dobro" | Texto da vitória sem dobro; "Ato N" pode passar de V |

**Números de dano (PR #156, já na `develop`):** o golpe soma no relatório por `sv_credit_damage(dealt)` e mostra o número com `sv_spawn_damage_text(..., dealt, ...)`. Os dois usam o mesmo valor, já limitado à vida do alvo, então a soma dos números da partida bate com o "Dano total" e com a tabela por poder. As cores de J1 e J2 dos números são as mesmas da barra de XP e das abas do relatório. Quem é levantado na dupla volta com 20% da vida (`SV_DUO_REVIVE_HP`), e a barra embaixo do personagem mostra isso sem mudança.

**Conflito já previsto:** o bloco "Tempo e ato" de `draw_hud()` foi alterado nas duas branches. Aqui ele ganhou a posição (`top`, abaixo da barra de XP); lá, o texto novo. Na resolução ficam os dois: o texto do rebalanceamento na posição desta branch.

**Ordem:** a branch que entrar depois na `develop` faz o rebase e resolve os conflitos seguindo esta tabela. As etapas 1 a 3 não dependem do rebalanceamento. A etapa 4 espera o passo 0 na `develop`.

## Ordem dos commits

1. `feat: barra de XP no topo e vida embaixo do personagem` (etapa 1)
2. `feat: HUD da dupla com barra de XP dividida` (etapa 2)
3. `feat: ficha do funcionário na tela de novo nível` (etapa 3)
4. `feat: guarda dano por poder e quem derrubou o jogador` (etapa 4, com os testes)
5. `feat: relatório do expediente no fim da partida` (etapas 5 e 6)
6. `docs: manual e bug tracker com a nova interface` (etapa 7)

O PR vai de `feature/interface-sobrevivencia` para a `develop`.

## Fora do escopo

- A luz da lanterna não muda. A nova interface só desenha por cima.
- O balanceamento dos poderes não muda.
- O ranking da nuvem não muda. O relatório só lê a posição que ele já devolve.

## Decisões em aberto

Precisam de resposta antes da etapa correspondente.

| # | Pergunta | Proposta | Etapa |
|---|---|---|---|
| 1 | A vida embaixo do personagem fica sempre visível ou só depois de levar dano? | Sempre visível, como no Vampire Survivors | 1 |
| 2 | A barra do chefe fica embaixo da linha dos poderes ou na parte de baixo da tela? | Embaixo da linha dos poderes | 1 |
| 3 | O top 5 do ranking sai do fim da partida? | Sai. Fica a linha da posição, e o top 5 continua no menu da sobrevivência e no site | 5 |
| 4 | Na vitória, o relatório é o mesmo, com o título verde? | Sim | 5 e 6 |
| 5 | Crítico, Visão e Sorte entram na ficha mesmo quando valem zero? | Sim, em cinza, para o jogador saber que existem | 3 |
| 6 | Na dupla, o relatório usa abas ou mostra os dois lado a lado? | Abas | 5 |

## Riscos

- **Telas pequenas:** a linha de poderes, tempo e Banco de Horas pode ficar apertada abaixo de 1280 px de largura. Conferir em 1280x720 e, se preciso, reduzir os ícones para 32 px.
- **Mudar a assinatura de `damage_enemy()` e `sv_damage_boss()`:** são 18 chamadas, e uma arma esquecida fica sem dano no relatório. O teste da etapa 4 passa por todas as armas para pegar isso.
- **Dupla:** os campos novos ficam no `SvPlayerStats`, dentro do `SvPlayer`, então `sv_duo_use()` já os troca junto com o resto. Conferir que nada é somado no jogador errado durante a troca.
