# Plano de rebalanceamento do Modo Sobrevivência

Status: **em discussão**. Vamos fechar parte por parte antes de implementar.

| Parte | Assunto | Status |
|---|---|---|
| 1 | Chefes: mecânica acima do dano | Fechada (Renê e IARA pendentes) |
| 2 | Inimigos: papel, spawn por ato, Eco, Auditor e inteligência | Fechada |
| 3 | Atos por chefe e Hora Extra | Fechada |
| 4 | Ranking | Fechada |
| 5 | Ordem de implementação | Em discussão |
| 6 | Site do ranking e `/iara-admin` | Depois do jogo |
| 7 | Curva de dificuldade e o roguelike | Fechada |
| 8 | Rework do Renê e da IARA | Aprovado em 10/12/2026; em desenvolvimento |

> **IMPORTANTE, antes de começar a desenvolver:** o Renê e a IARA vão passar por um rework. A mecânica, a janela e a fúria dos dois estão **pendentes** e precisam ser decididas antes de implementar a Parte 1 desses chefes (decidido em 09/12/2026).

## Diagnóstico

Teste de referência: save **Vasco**, jogado do zero e evoluindo normalmente. O começo está bom e até o 3º chefe a dificuldade está certa. Depois do 3º chefe, tudo fica fácil.

- **Chefes são esponjas de vida.** Os golpes têm aviso e dá para desviar, mas o chefe morre só por dano (`boss_hp_table` em `sv_rules.c`: 770, 1.980, 3.520, 7.700 e 15.400). Depois do 3º chefe a build já resolve, e nada no chefe pede jogar melhor. Só o Renê tem algo parecido com mecânica: os escudos liberam os golpes dele.
- **Eco** (`sv_game.c`, comportamento `EN_ECO`): puxa o jogador sem parar a 32 px/s quando ele está a menos de 300 px. O puxão de vários Ecos se soma, então três deles já anulam boa parte da velocidade. Não há aviso nem como reagir.
- **Auditor** (`sv_game.c`, `kill_enemy`): sempre solta um chip `kind 3`, que é um nível inteiro, mais uma moeda. Ele tem peso 4 no ato IV e 7 no ato V, justamente quando a build devia estar fechando, e isso acelera a bola de neve.
- **Atos e chefes vão pelo relógio** (`sv_rules.c`: 3:00, 4:45, 6:30, 8:15 e 10:00). Depois dos 600 s vem a hora extra, cujos abates contam em dobro no ranking. No save Vasco, 86% dos pontos vieram dela.

## Parte 1. Chefes: mecânica acima do dano

### Regra comum: resistência e janela

- Fora da janela, o chefe toma só uma fração do dano (proposta: **25%**).
- O jogador abre uma **janela de vulnerabilidade** jogando a mecânica do chefe. Dentro dela o chefe toma **100%** (o dano normal; era 150%, mudado no passo 11) por alguns segundos.
- Uma build forte ainda encurta a luta, mas quem joga a mecânica vence bem mais rápido.
- Ponto único no código: onde o chefe recebe dano, em `sv_boss.c`.

### Mecânica de cada chefe

| Chefe | Mecânica | O que abre a janela |
|---|---|---|
| Impressora (ato I) | Tutorial: depois do Leque de Rescisões, o papel atola | Fica 3 s atolada |
| Modelo (ato II) | **Sobreajuste**: mira prevendo a direção do jogador. Mudar de direção no último instante faz ela errar | Errar deixa ela "recalibrando" |
| Diego (ato III) | **Porta das 03:12**: atrair o Diego para atravessar a porta aberta. O Pelas Costas deixa ele exposto atrás do jogador | Fica exposto depois do teleporte |
| Renê (ato IV) | **PENDENTE: vão passar por rework, decidir antes de começar o desenvolvimento** | A definir |
| IARA (ato V) | **PENDENTE: vão passar por rework, decidir antes de começar o desenvolvimento** | A definir |

**Dupla:** as mecânicas dos chefes devem dar motivo real para os dois jogarem juntos, por exemplo dividindo tarefas na arena. Vale levar isso para o rework do Renê e da IARA.

### Modo fúria de cada chefe

Depois de 2 min de luta (3 min até o passo 15), o chefe entra em fúria (decidido em 09/12/2026). A fúria muda o jeito de lutar, não só os números. Proposta inicial:

| Chefe | Fúria |
|---|---|
| Impressora | **Fila de impressão:** o Leque de Rescisões sai sem pausa e a Papelada cobre metade da arena |
| Modelo | **Overfitting total:** dois Sobreajustes seguidos e o rastro do Viés não some mais |
| Diego | **Plantão das 03:12:** duas portas abertas ao mesmo tempo e Pelas Costas a cada poucos segundos |
| Renê | **PENDENTE: vão passar por rework, decidir antes de começar o desenvolvimento** |
| IARA | **PENDENTE: vão passar por rework, decidir antes de começar o desenvolvimento** |

### Fechada para Impressora, Modelo e Diego (09/12/2026)

- **Resistência e janela:** fora da janela o chefe toma **25%** do dano; dentro, **100%** (passo 11; era 150%). Cada janela dura cerca de **3 s**.
- **Impressora e Modelo:** resistência mais leve, de **50%** fora da janela, porque o começo do jogo está bom. A resistência cheia começa no Diego.
- **Mecânicas e fúrias** da Impressora, da Modelo e do Diego ficam como nas tabelas acima.
- Os números podem ser ajustados depois, com a medição do passo 0.

### Pendente

- **IMPORTANTE:** rework do Renê e da IARA (mecânica, janela e fúria), antes de começar o desenvolvimento desses dois.

## Parte 2. Inimigos: papel de cada um, spawn por ato, Eco e Auditor

Problema (09/12/2026): mesmo sem puxar, o Eco lotaria o mapa, porque hoje cada ato é só uma lista de pesos sorteados sem limite por tipo. Falta um motivo para cada inimigo existir e um momento certo para ele aparecer. Também não há sistema de efeito temporário (buff ou penalidade com duração), então o rework não pode depender de um.

### Papel de cada inimigo

| Inimigo | Nível | Papel | O que pede do jogador |
|---|---|---|---|
| Chamado | 1 | Enxame básico | Dano em área |
| Mini | 1 | Sobra da Auto-resposta | Não deixar acumular |
| Notificação | 2 | Rápido em zigue-zague | Mira e movimento |
| Alucinação | 2 | Truque: 4 rostos, só 1 real | Ler a tela |
| Esvaziado | 3 | Tanque lento | Dano concentrado |
| Dado | 3 | Formação: parede de 7 que cruza o mapa | Achar a brecha |
| Auto-resposta | 3 | Divisor: vira 2 Minis | Matar antes que encoste |
| Crachá | 3 | Atravessa paredes | Não confiar no corredor |
| Afogado | 4 | Atirador | Desviar dos projéteis |
| Eco | 5 | Controle: puxa | Reagir ao aviso |
| Auditor | 5 | Elite: alvo a perseguir | Correr atrás dele |

### Spawn em três camadas

1. **Fluxo base:** o enxame contínuo, só com os comuns do ato. A taxa sobe dentro dos 2:30 do ato (começa calmo, pico antes do chefe) e cai para 25% durante a luta, como hoje.
2. **Eventos:** formações em momentos marcados do ato, com aviso (detalhados abaixo). Dão ritmo sem lotar o mapa.
3. **Especiais com teto:** cada especial tem um **máximo ao mesmo tempo** e um **intervalo entre um e outro**. Isso resolve a superlotação:
   - Afogado: até 6 vivos.
   - Eco: até 2 vivos, um novo a cada 20 s no máximo.
   - Auditor: só 1 vivo, um a cada 60 a 90 s.

### Eventos do ato (decidido em 09/12/2026)

Um evento é um momento curto e marcado em que o padrão do ato muda: uma formação de inimigos que pede uma resposta específica. Serve para dar ritmo e variedade sem lotar o mapa.

**Como funcionam:**
- **2 eventos por ato**, perto de **1:00** e de **2:00** dos 2:30 de ondas. Nenhum durante a luta com o chefe.
- **Sorteados** da lista do ato, então cada partida tem uma combinação diferente.
- **Aviso de 2 s antes:** faixa com o nome do evento, um som próprio e marcas no chão mostrando onde cada grupo vai nascer (passo 13: as formações nascem dentro da tela).
- Duram **10 a 15 s**. Durante o evento, o fluxo base cai para a metade, para o total de inimigos não explodir.
- Respeitam o limite de inimigos e os tetos dos especiais.

**Lista:**

| Evento | A partir do ato | O que acontece | O que o jogador faz |
|---|---|---|---|
| **Caixa de entrada cheia** | I | Um anel de Chamados surge em volta do jogador e fecha o cerco, com uma brecha | Sai pela brecha ou abre caminho com dano em área |
| **Parede de Dados** | II | Duas ou três paredes de 7 Dados cruzam o mapa uma depois da outra, cada uma de um lado e com uma brecha. Hoje já existe uma parede solta; o evento vira uma sequência (passo 13: Dado a 110 px/s e 3,5 s entre as paredes) | Lê a direção e passa pela brecha |
| **Bando de Alucinações** | II | Três ou quatro grupos de 4 rostos, só 1 real em cada | Descobre qual é o real; os falsos somem ao encostar |
| **Invasão de Crachás** | III | Crachás atravessam o mapa em linha reta, vindos de vários lados, passando pelas paredes | Desvia das linhas, sem confiar em corredores |
| **Resposta automática em massa** | III | Um grupo de Auto-respostas surge junto, e cada uma vira 2 Minis ao morrer | Mata de longe, antes que o grupo se divida em cima dele |
| **Maré** | V | Afogados surgem em semicírculo e atiram juntos, dentro do teto de 6 | Fecha o semicírculo por um lado em vez de ficar no meio |

Na Hora Extra os eventos de todos os atos entram no sorteio, e pode haver dois ao mesmo tempo a partir do 2º ciclo.

### Estreia por ato

Cada ato apresenta inimigos novos, e os antigos vão perdendo espaço no fluxo base.

| Ato | Estreia | Fluxo base | Eventos | Especiais |
|---|---|---|---|---|
| I (Impressora) | Chamado, Esvaziado (no fim) | Chamado, Esvaziado (a partir de 100 s) | Horda de Chamados | — |
| II (Modelo) | Notificação, Dado, Alucinação | Chamado, Notificação, Esvaziado | Parede de Dados, bando de Alucinações | — |
| III (Diego) | Auto-resposta, Crachá | Notificação, Esvaziado, Auto-resposta, Crachá | Parede de Dados, invasão de Crachás | — |
| IV (Renê) | Afogado, Auditor | Esvaziado, Auto-resposta, Crachá | Parede de Dados, bando de Alucinações | Afogado, Auditor |
| V (IARA) | Eco | Auto-resposta, Crachá, Esvaziado | Todos os anteriores | Afogado, Eco, Auditor |
| Hora Extra | — | Mistura de todos os atos | Todos | Todos, com o teto subindo 1 a cada ciclo |

O Afogado e o Eco combinam com o ato da IARA (água e voz). A força de cada inimigo continua vindo do ato (Parte 3).

### Eco (decidido em 09/12/2026)

- Um círculo avisa por **1 s** e depois vem **um** puxão de cerca de **120 px**.
- Só um Eco puxa por vez, com **6 s** de espera comum a todos os Ecos.
- Acertar o Eco durante o aviso cancela o puxão.
- O teto de especiais impede que ele lote o mapa.

### Auditor: recolhe o XP do chão (sem efeito temporário)

- Ele **não dá mais nível** e **não aplica penalidade com duração**.
- Ele anda até os chips de XP caídos no mapa e **os recolhe**, ficando maior a cada chip. Foge do jogador.
- **Se morrer, devolve tudo o que recolheu com bônus de 50%**, mais moedas do Banco de Horas.
- Se não for caçado, o XP que ele pegou fica com ele. A perda é só o que ficou no chão, nunca uma punição que se acumula.
- Só 1 vivo por vez, então não vira penalidade infinita.

### Inteligência dos inimigos e obstáculos (pedido de 09/12/2026)

**Problema:** os inimigos travam em obstáculos e ficam andando parados contra eles, acumulando nesses pontos.

**Como é hoje** (`sv_game.c`, movimento dos inimigos): o inimigo anda reto até o jogador. Ao bater num objeto, `sv_map_collide` o empurra para fora e ele contorna por 0,6 s para um lado escolhido pelo número dele (par ou ímpar), sem olhar qual lado está livre. Se o lado escolhido também está bloqueado, ou se 0,6 s não basta para passar do objeto, ele volta a empurrar de frente e trava. Como todos vão na mesma direção, se juntam no mesmo ponto.

**Decidido:** os inimigos continuam colidindo com os obstáculos, mas **ao colidir desviam**. **Quanto maior o nível do inimigo, mais inteligente ele é.** O Dado e o Crachá continuam atravessando objetos de propósito.

**Proposta por nível:**

| Nível | Inimigos | Como se movem |
|---|---|---|
| Todos | — | **Escolhe o lado livre:** ao bater, testa os dois lados e vai pelo que está aberto, em vez de sortear pelo número. **Contorna até passar:** segue desviando até ter caminho livre de novo, não por um tempo fixo. **Percebe que travou:** se quase não saiu do lugar em 1 s, troca de lado ou recua um pouco. |
| 1 e 2 | Chamado, Mini, Notificação, Alucinação | Só o básico acima: batem e desviam. Podem errar o caminho de vez em quando, o que combina com inimigos fracos. |
| 3 | Esvaziado, Auto-resposta | **Olha à frente:** percebe o obstáculo um pouco antes de bater e já começa a desviar. **Mantém distância dos vizinhos**, para não formar bolos. |
| 4 e 5 | Afogado, Eco, Auditor | **Seguem um mapa de caminho:** um campo de direção calculado para o mapa todo, que aponta o caminho mais curto até o jogador contornando os objetos. É calculado uma vez para todos e atualizado poucas vezes por segundo, então pesa pouco. O Afogado busca um ponto com linha de tiro livre, e o Auditor usa o mesmo campo para fugir e chegar aos chips de XP. |
| Chefes | — | Usam o mapa de caminho, como os de nível 4 e 5. |

**Como medir:** na bancada do passo 0, um teste que solta inimigos de cada nível atrás de um obstáculo e confere se chegam ao jogador sem ficar presos, além de um teste automático na suíte do sobrevivência.

**Aprovado em 09/12/2026, com cuidado para não causar bugs.** Cuidados na implementação:

- **PR só para isso**, separado do spawn e dos eventos, para que um problema seja fácil de achar e de desfazer.
- **Chave no modo debug** para ligar e desligar a navegação nova e comparar com a antiga na mesma partida.
- **Sempre um caminho de volta:** se o mapa de caminho não tiver direção para um ponto (fora do mapa, dentro de um objeto, ainda não calculado), o inimigo usa o desvio básico, nunca fica parado sem direção.
- **Nada de direção zerada:** normalizar um vetor de tamanho zero dá valor inválido e o inimigo some ou trava; toda direção é conferida antes de usar.
- **Inimigo preso de vez:** se ficar 3 s sem sair do lugar fora da tela, volta para a borda da tela, como já acontece com quem fica longe demais.
- **Inimigo que nasce dentro de objeto:** o ponto de nascimento é conferido e trocado se estiver bloqueado.
- **Dupla:** o caminho aponta para o jogador mais próximo que está de pé (`sv_duo_focus` e afins), e muda de alvo sem travar quando um dos dois cai.
- **Desempenho:** medir com o `iara-desempenho.log` no pior caso (Hora Extra, limite de inimigos em dobro, eventos) e manter o mesmo tempo de quadro de hoje.
- **Testes automáticos:** inimigos atrás de obstáculos chegam ao jogador; nenhum fica parado mais de alguns segundos; nenhuma posição vira valor inválido; a dupla troca de alvo sem travar.

### Fechada (09/12/2026)

A tabela de estreias, os tetos dos especiais e o Auditor recolhendo XP do chão ficam como estão acima. Os números podem ser ajustados depois, com a medição do passo 0 e os testes.

## Parte 3. Atos por chefe e Hora Extra

### Decidido (09/12/2026)

- **Cada ato tem 2:30 de ondas, e então o chefe aparece.** O tempo continua contando durante a luta.
- **O ato seguinte só começa quando o chefe morre.** A partir daí contam mais 2:30 até o próximo chefe, e assim por diante. Durante a luta as ondas continuam, mais fracas, como já acontece hoje (`* 0.25f`).
- **O fim do jogo deixa de ser os 10 minutos e passa a ser derrotar a IARA.** `SV_RUN_SECONDS` e os horários fixos de `boss_time` saem.
- **A força dos inimigos passa a vir do ato, não do relógio.** Hoje `sv_spawn_rate` e `sv_enemy_hp_scale` sobem com o tempo total. Sem teto, quem demora num chefe receberia ondas impossíveis no ato seguinte. As duas passam a usar o ato e o tempo dentro do ato.
- **Depois da IARA vem a Hora Extra** (o nome fica):
  - O Ato VI repete a Impressora e a contagem continua (VII, VIII…). Cada volta pelos 5 chefes é um ciclo.
  - **A cada ciclo, a vida dos chefes e as ondas sobem 50% sobre a base, somando:** 1,5× no 2º ciclo, 2× no 3º, 2,5× no 4º (**passo 16: a vida dos chefes passou a 2× no 2º ciclo, 2,5× no 3º, 3× no 4º, e eles nascem em fúria**). Nas ondas, o aumento vale para a quantidade de inimigos, a vida e o dano deles. O chefe repetido também ganha **mais um golpe ou golpes combinados** e janelas mais curtas (Parte 1).
  - A Hora Extra atual, com "tudo em dobro" e os abates contando em dobro no ranking, sai.
- **HUD: só o tempo total**, contando para cima desde o início da partida, junto do nome do ato.

## Parte 4. Ranking

A posição no ranking passa a ser a **soma de pontos**, e cada fonte de pontos fica listada. Valores decididos em 09/12/2026.

### Fontes de pontos (decidido em 09/12/2026)

| Fonte | Pontos | Observação |
|---|---|---|
| Cada segundo vivo | 2 | Ver o risco de enrolar logo abaixo |
| Inimigo abatido | Pelo nível do inimigo (1 a 5, já existe em `enemy_levels`) | Tabela abaixo |
| Chefe abatido / ato concluído | Número do ato × 1.000 | Ato I: 1.000, ato II: 2.000 … ato V (IARA): 5.000, ato VI: 6.000 … |

Pontos por inimigo, pelo nível:

| Nível | Inimigos | Pontos |
|---|---|---|
| 1 | Chamado, Mini | 5 |
| 2 | Notificação, Alucinação | 10 |
| 3 | Esvaziado, Dado, Auto-resposta, Crachá | 15 |
| 4 | Afogado | 20 |
| 5 | Eco, Auditor | 25 |

- **Desligar a IARA não tem bônus à parte:** ela já vale 5.000 como ato V, o maior salto até ali.
- **Na Hora Extra (a partir do ato VI), decidido em 09/12/2026:** cada inimigo abatido vale **o dobro** da tabela (10, 20, 30, 40, 50), e cada segundo vivo vale **5 pontos**. O ato continua crescendo (VI = 6.000, VII = 7.000…).
- **Desempate:** menos tempo para chegar ao mesmo ato.

Conta de exemplo (alguém que desliga a IARA em 20 min com 3.000 abates de nível médio 2): 1.200 s × 2 = 2.400; 3.000 × 10 = 30.000; atos I a V = 15.000. Total: 47.400.

### Contra enrolar no chefe: modo fúria (decidido em 09/12/2026)

Com o ato só passando quando o chefe morre, fugir do chefe sem matá-lo renderia pontos de tempo e de abate sem fim. Por isso, **depois de 2 min de luta (3 min até o passo 15), o chefe entra em fúria**, e **cada chefe tem a sua própria fúria**, descrita na Parte 1.

## Parte 5. Ordem de implementação (proposta)

Uma branch e um PR para a `develop` por passo, rodando só os testes do sobrevivência (`run_tests.ps1 -Modo sobrevivencia`). Cada passo é medido com o passo 0 antes e depois.

| Passo | O quê | Partes | Depende de |
|---|---|---|---|
| 0 | **Medição:** registro por partida e bancada no modo debug (começar em qualquer ato com build pronta) | 7 | — |
| 1 | **Atos por chefe e Hora Extra:** 2:30 até o chefe, ato passa ao matar, fim na IARA, ciclos +50%, força pelo ato, HUD com tempo total | 3 | 0 |
| 2 | **Spawn por ato:** três camadas, estreias, tetos dos especiais, eventos, Eco e Auditor novos | 2 | 1 |
| 3 | **Navegação dos inimigos:** desvio por nível e mapa de caminho, com os cuidados anotados na Parte 2 | 2 | 0 |
| 4 | **Build:** 5 poderes e 5 passivas até o nível 10, armadura em %, tetos de redução e de cura, regra da Vera Fischer, cartas do nível máximo | 7 | 0 |
| 5 | **Chefes:** resistência e janela, mecânicas e fúrias da Impressora, da Modelo e do Diego | 1 | 1 |
| 6 | **Curva e Banco de Horas:** curva de XP pelo nível alvo, upgrades recalibrados, moedas por ato, reembolso total nos saves locais e na nuvem | 7 | 0 a 5 |
| 7 | **Ranking novo e nuvem:** pontuação por segundo, inimigo e ato, regras da Hora Extra. Depois, regenerar o manual do modo | 4 | 1, 6 |
| 8.5 | **Trazer a develop para esta branch:** a nova interface (PR #159, `feature/interface-sobrevivencia-v2`) já está na `develop`. Fazer o merge da `develop` aqui antes dos passos 9 e 10, seguindo a tabela "Compatibilidade com a nova interface", e rodar a suíte do sobrevivência. **Feito em 11/12/2026** | — | teste do Renê e da IARA |
| 9 | **Chip de XP dos inimigos fracos:** Chamado, Mini, Notificação e Alucinação (níveis 1 e 2) soltam o chip em 50% das mortes, não mais em 80% (`SV_WEAK_CHIP_PERCENT`). Pedido em 10/12/2026. **Feito em 11/12/2026** | 2, 7 | 6 |
| 10 | **Seta do chefe fora da tela:** maior e com mais destaque (`draw_offscreen_boss_arrow` em `sv_render.c`). Pedido em 10/12/2026. **Feito em 11/12/2026** | 1 | — |
| 11 | **Dano na janela do chefe:** 100% em vez de 150% (`SV_BOSS_WINDOW_MULT` em `sv_rules.h`). Pedido em 10/12/2026. **Feito em 11/12/2026** | 1 | — |
| 12 | **Fúria sem janela na Impressora e na Modelo:** na fúria, os chefes dos atos I e II param de abrir a janela de vulnerabilidade, atacam mais rápido, com área maior, e andam mais rápido. Pedido em 10/12/2026. **Feito em 11/12/2026** | 1 | 11 |
| 13 | **Eventos à vista e Parede de Dados mais rápida:** as formações dos eventos surgem ao redor do jogador, dentro da tela, e a Parede de Dados anda mais rápido. Pedido em 10/12/2026. **Feito em 11/12/2026** | 2 | — |
| 14 | **Cheat de fúria:** no debug (F2 → CHEFES), uma linha que põe o chefe que está na tela em fúria na hora. Pedido em 10/12/2026; fazer logo depois do 8.5, antes do 12, para testar as fúrias. **Feito em 11/12/2026** | 7 | 8.5 |
| 15 | **Fúria aos 2 min:** o chefe entra em fúria depois de 2 min vivo na luta, não mais 3 (`SV_BOSS_RAGE_SECONDS` 180 → 120). Vale para todos os chefes. Pedido em 10/12/2026. **Feito em 11/12/2026** | 1 | — |
| 16 | **Chefes da Hora Extra (o "game+"):** depois da IARA, os chefes que voltam têm o dobro da vida e já entram em fúria. Pedido em 10/12/2026. **Feito em 11/12/2026** | 1, 3 | 12, 14, 15 |
| 17 | **Notificação só a partir do ato II:** sai do fluxo do ato I (difícil de matar no começo) e estreia no ato II. Pedido em 10/12/2026. **Feito em 11/12/2026** | 2 | 9 |
| 18 | **Começo menos lotado, na linha do Vampire Survivors:** menos inimigos no ato I, subindo aos poucos, para o jogador conseguir pegar o XP e ficar forte cedo. Pedido em 10/12/2026 (prints com 1:01, nível 2, 8/100 de vida e 44 abates); antes do 9 e do 17. **Feito em 11/12/2026** | 2, 7 | 8.5 |
| 19 | **Renê das cores e Tabela-Verdade como evento:** a prova lógica sai; o Renê mostra uma sequência de cores e o jogador pisa, em ordem, nas casas coloridas em volta dele. A Tabela-Verdade sai do Renê e vira um evento do mapa inteiro, com dano baixo e casas maiores. Pedido em 10/12/2026; **Feito em 11/12/2026** | 1, 2 | 8.5 |
| 20 | **IARA legível e golpes mais bonitos:** a Resposta Confiante passa a obrigar uma escolha, a Onda ganha um desenho inteiro (sem o sprite cortado), a IARA mostra claramente que precisa ser desligada pelos terminais, e os golpes da IARA e do Renê ganham visuais melhores. Pedido em 10/12/2026 (print da luta); **Feito em 11/12/2026** | 1 | 10, 19 |
| 21 | **Terminais da IARA:** cada terminal real desligado abre uma janela que só fecha quando ela perde 20% da vida (ou no tempo limite); terminais falsos curam 10% dela; desligar exige o puzzle de puxar o cabo certo. Pedido em 10/12/2026; **Feito em 11/12/2026** | 1 | 11, 20 |
| 22 | **Calmaria antes da IARA:** nos últimos 30 s do ato V não nascem inimigos novos, só os eventos; na luta ela segue com o fluxo reduzido de hoje. Pedido em 10/12/2026; **Feito em 11/12/2026** | 1 | 18 |
| 23 | **Cartas do começo com mais poder:** nos primeiros níveis o poder do personagem aparece bem mais (peso x4 até o nível 5 dele) e cada uma das 5 primeiras subidas de nível traz pelo menos uma carta de poder; a Lanterna vira espaço extra (5 passivas + Lanterna). Pedido em 11/12/2026. **Feito em 11/12/2026** | 1 | 18 |
| 24 | **Dois poderes básicos novos, liberados desde o começo:** Elástico (ricocheteia entre inimigos) e Corretivo (rastro que machuca e deixa lento). Pedido em 11/12/2026. **Feito em 11/12/2026** | 1 | 23 |
| 25 | **Poder Tabela-Verdade refeito:** as casas que machucam são as que aparecem, o tabuleiro vai para o chão (sem inimigo por cima ou por baixo) e cada pulso mostra quem foi atingido. Pedido em 11/12/2026. **Feito em 11/12/2026** | 1 | 19 |
| 26 | **Começo mais leve:** Caixa de entrada com menos Chamados (12 no ato I, +3 por ato), Chamado um pouco mais lento (52 → 46 px/s) e Esvaziado com menos vida no começo, crescendo por ato. Pedido em 11/12/2026; na fila | 1 | 18 |
| 27 | **Passiva nova do Prof. Baudel:** "Feedback Imediato" deixa de copiar o Julio (recarga andando) e passa a reagir ao golpe: ao levar dano, todos os poderes disparam na hora (no máximo a cada 8 s), e as áreas dos poderes ficam 10% maiores (Lei de Fitts). Pedido em 11/12/2026; feito | 1 | — |
| 28 | **Jogador mais forte e começo ainda mais leve:** jogador +10% de velocidade e +12% de dano, chip dos fracos 50% → 75%, menos inimigos no começo do ato I e Notificação mais branda (menos delas e mais lenta). Pedido em 11/12/2026; feito em 11/12/2026 | 1 | 18, 26 |
| 29 | **Grampeador mais rápido:** recarga ~20% menor em todos os níveis e perfuração de 1 inimigo a partir do nível 5. Pedido em 11/12/2026. **Feito em 11/12/2026** | 1 | 28 |
| 30 | **Mais cura e mais Banco de Horas:** Marmita de 0,4–0,9% para 1,0–2,0% dos inimigos fortes, e moeda de 4% + ato para 7% + ato. Pedido em 11/12/2026; feito em 11/12/2026 | 1 | 28 |
| 31 | **Janela do chefe maior e com recarga:** dano na janela volta a 150%, a janela dura 10 s em todos os chefes e, depois que ela fecha, o chefe só pode ficar vulnerável de novo 10 s depois. Pedido em 11/12/2026. **Feito em 11/12/2026** | 1 | 11, 21 |
| 32 | **Janela do chefe menor e com recarga maior:** dano na janela volta a 100%, a janela cai para 5 s e, depois que ela fecha, o chefe só pode ficar vulnerável de novo 20 s depois. Desfaz parte do passo 31. Pedido em 11/12/2026. **Feito em 11/12/2026** | 1 | 31 |
| 33 | **Corretivo como faixa contínua:** o rastro deixa de ser poças ovais soltas e vira uma faixa de tinta contínua (segmentos grossos com pontas redondas ligando os pontos do rastro), e o efeito vale ao longo do segmento. Pedido em 11/12/2026. **Feito em 11/12/2026** | 24 | 32 |
| 34 | **Menos Chamados, mais fortes por ato e com cor de nível; Notificação mais branda:** o Chamado cai de peso no fluxo (40 -> 20 no ato II, 10 -> 4 na Hora Extra), os grupos passam de 1-4 para 1-2 e a Caixa de entrada solta menos a cada ato; em troca ele ganha vida, dano, XP e um pouco de velocidade por nível (ato I normal, II laranja, III roxo, IV em diante e Hora Extra dourado, com contorno de 1 px), e a Notificação anda e bate menos. Pedido em 11/12/2026. **Feito em 11/12/2026** | 24 | 33 |
| 35 | **Atos III a V mais fáceis:** Mini mais lento que o jogador (92 -> 76 px/s), Crachá mais lento e fraco (78 -> 70 px/s, 11 -> 9 de dano), Afogado com cuspe mais raro, lento e fraco, e com aviso visível; fluxo dos atos III a V a 0,85 da curva, com menos Auto-resposta e Crachá; dano de contato 0,85 nesses atos; Diego, Renê e IARA com golpes mais tolerantes (a janela do passo 32 não mudou). Pedido em 11/12/2026. **Feito em 11/12/2026** | 24 | 34 |
| 36 | **Desbloqueio dos personagens por ato:** Laura (Impressora), Julio (Modelo, ato III), Prof. Guilherme (Diego, ato IV), Prof. Lucas e JV (vencer a IARA), Anderson (3 partidas), Nicollas (5 partidas), Zito (500 abates), Prof. Danilo (1000 abates), Vasco (3000 abates), Prof. Baudel (Hora Extra, como estava). Save versão 3 com o legado das regras antigas (`liberados_legado`), para ninguém perder um personagem. Pedido em 11/12/2026. **Feito em 11/12/2026** | 24 | 35 |
| 34b | **Destaque sutil e só 1 Chamado em 4 forte:** o contorno de 1 px e o brilho no escuro saem; o forte ganha só uma tinta leve (55%) da cor do nível no cabeçalho; nasce forte 25% dos Chamados do ato II em diante (`SV_CHAMADO_FORTE_CHANCE`, `sv_chamado_forte`), os outros nascem no nível 0, sem multiplicador. Para compensar o bando mais fraco, o forte sobe para vida x2,0 / 3,0 / 4,2 e XP x3 / 5 / 7. Pedido do usuário em 11/12/2026 depois de jogar. **Feito em 11/12/2026** | 24 | 34 |
| 33b | **Corretivo vira Marca-texto:** nome novo em todo o jogo (id interno e som mantidos, o save não guarda o nome); faixa amarela apagada (205,200,100; borda 150,146,62) a 80% de opacidade, sem brilho; pintada opaca numa camada própria e só a camada leva a transparência, então onde dois trechos se cruzam não escurece; rastro +1 s em todos os níveis (3,5 a 5 s). Ícone recolorido. Pedido do usuário em 11/12/2026. **Feito em 11/12/2026** | 24 | 33 |
| 37 | **Atos de 2:00:** o ato I mantém 2:30 de ondas; os atos II a V e cada ciclo da Hora Extra passam a 2:00 (`sv_act_seconds`); o começo dos atos vira 0, 150, 270, 390, 510; a curva de força, os eventos (0:48 e 1:36) e a calmaria da IARA (24 s) acompanham; chips +25% de XP (50% no passo 39). Pedido do usuário em 11/12/2026. **Feito em 11/12/2026** | 24 | 36 |
| 38 | **Velocidade x1 = 1,25 do tempo real:** o texto continua "x1"; x2 e x3 seguem 2 e 3. `SV_TIME_SCALE_X1`, `sv_time_scale_factor/steps/step_dt` (rules); o botão TEMPO passa o dt escalado ao jogo. Pedido do usuário em 11/12/2026. **Feito em 11/12/2026** | 24 | 37 |
| 39 | **Hordas menores, coleta maior e dispersão:** teto de vivos 130/140/150/160 (era 320), fluxo x0,75 no II e x0,7 do III ao V, raio base de coleta 45 -> 60 px, separação entre inimigos com folga de ~1 raio (`SV_SEP_HARD` 1,5, `SV_SEP_SOFT` 2,2) e XP por chip +50% para compensar. Pedido do usuário em 11/12/2026. **Feito em 11/12/2026** | 24 | 38 |
| — | **Renê e IARA:** só depois do rework deles | 1 | rework |
| — | **Site e `/iara-admin`** | 6 | depois do jogo |

Os passos 3 e 4 não dependem dos atos, então podem andar em paralelo com o 1 e o 2, desde que não mexam nos mesmos trechos de `sv_game.c` ao mesmo tempo.

### Pendências anotadas nos passos

- **Passo 1 → passo 4:** a chance de cair Marmita (`sv_heal_drop_chance`) ainda sobe pelo tempo total e chega ao teto aos 600 s, no começo do ato V. Passar a usar a curva do ato junto com a revisão da cura.
- **Passo 1 → passo 6:** o bônus de tempo no Banco de Horas (`tempo / 10`) rende mais com partidas mais longas. Rever junto com as moedas por ato. **Feito no passo 6:** o tempo não rende mais moeda.
- **Passo 4 → passo 5:** o golpe de chefe passa a tirar uma porcentagem da vida máxima (item 4 da revisão da Parte 7).
- **Passo 4 (registro):** o teto de 2% de cura por segundo vale para as curas contínuas (regeneração, enfermeira do Colega, cura por abate da Nicollas). A Marmita do chão, a carta de Marmita e o Ctrl+Z ficam fora do teto, porque são curas pontuais. A redução de dano máxima possível hoje é 43%, então o teto de 50% é só uma rede de segurança.
- **Passo 5 (registro):** para a janela não ficar aberta metade da luta, o Leque da Impressora passou de 4 para 9 s de recarga e as Garras do Diego de 6 para 10 s. O Diego abre a janela sempre que usa o Pelas Costas ou atravessa a porta sem o jogador dentro; se a medição mostrar a luta fácil demais, é o primeiro ponto a revisar. Na fúria, as duas portas do Diego são iguais, e a nova interface pode dar uma pista de qual é a verdadeira. O golpe em porcentagem da vida máxima também vale para o Renê e a IARA, porque o caminho do dano é comum.
- **Passo 6 (risco conhecido):** se o save novo for aberto no exe antigo (v1.1.0), ele regrava sem `versao` e sem `best_act`. Na volta ao exe novo, a migração reembolsa os upgrades novos pelo preço antigo (ganho máximo de cerca de 1.156 moedas por volta) e os personagens liberados só por ato podem voltar a ficar bloqueados. Exige trocar de executável de propósito; se virar problema, renomear as chaves dos upgrades no formato novo.
- **Passo 4 → passo 7:** os pontos de ranking das cartas do nível máximo somam na pontuação (`sv_run.bonus_points`). **Feito no passo 7.**
- **Passo 8.5 (feito em 11/12/2026):** a `develop` tem 34 commits que esta branch não tem, com a interface nova. O merge de teste dá conflito em `survival.c`, `sv_boss.c`, `sv_game.c`, `sv_game.h`, `sv_ranking.c`, `sv_render.c` e `test_survival.c`. Resolver mantendo as regras deste plano e o desenho novo da interface (nomes `weapon_damage`, `other_damage` e `sv_credit_damage` já combinados). Na `develop`, a seta do chefe continua igual à daqui, então o passo 10 segue valendo. **Como ficou:** valores desta branch (5 vagas, nível máximo 10, Espinhos 4 por nível, sorte da moeda 1 por nível, Marmita 20% só abaixo da metade, carta 6 = Pontos) com os campos e funções da `develop` (`sv_hit_cause`, `sv_killer_name`, números de dano, `stats.coins`, `weapon_since`, carta 7 Socorro, relatório com PONTOS pela fórmula nova). Os chips de XP da `develop` (carta 6) ficam de fora, porque a carta 6 daqui é a de pontos de ranking.
- **Passo 9 (feito):** os inimigos de nível 3 para cima continuam soltando sempre. Com 50%, o XP dos inimigos fracos cai 37,5%, e eles são quase todo o XP dos atos I e II. Por isso a curva do passo 6 (nível alvo por ato) precisa ser medida de novo na bancada. Se o jogador chegar ao chefe do ato I ou II abaixo do nível alvo, compensar no XP do chip ou na curva, não na chance. Os testes que contam chips dos inimigos fracos (80%) mudam junto.
  - **Feito em 11/12/2026, depois do 18:** `SV_WEAK_CHIP_PERCENT` 80 para 50 em `sv_rules.h`. Nenhum teste antigo contava chips a 80%, então não houve teste para mudar; novos SV-1130 a SV-1132 (a constante, 600 Chamados e 600 Notificações soltam 48,7% do XP e o Esvaziado, de nível 3, solta 100%).
  - **Medição do ato I (mesmo bot do passo 18, média de 5 sementes):** com o 18 e o 9 juntos, o XP até o chefe do ato I (2:30) caiu para 162 (Estagiário, nível 4,8), 262 (Vasco, nível 6,4), 120 (Julio, nível 4,0) e 132 (Laura, nível 4,2), contra 329, 485, 308 e 357 (níveis 7,0 a 8,6) antes do 18. No primeiro minuto todos chegam ao nível 2 ou mais (nível médio 2,0 a 2,8, com 34 a 52 de XP; o nível 2 pede 18). Já o nível alvo do passo 6 para o fim do ato I é 10, e o bot fica bem abaixo dele, mesmo antes do 18 (7 a 8,6). O bot não persegue o XP, então o número absoluto não vale; **o corte é de 50% a 60% do XP do ato I, e isso precisa ser conferido jogando e na bancada antes de decidir mexer na curva ou no valor do chip** (nenhum outro valor foi mexido).
- **Passo 10 (feito):** hoje a seta é um triângulo vermelho de 16 px (na escala da interface), sem borda, colado a 30 px da beira da tela, e some contra fundos escuros. Proposta: subir para uns 28 px, contorno escuro com borda clara, pulso suave (tamanho e brilho) e um rótulo curto com o nome do chefe ou "CHEFE"; afastar um pouco da beira para o rótulo caber. A branch da interface (`feature/interface-sobrevivencia`) não mexe nessa função, então não há conflito. A seta do parceiro na dupla fica como está.
  - **Feito em 11/12/2026:** `draw_offscreen_boss_arrow` em `sv_render.c` reescrita: triângulo de 28 a 31 px (pulsa a 6 rad/s em tamanho e brilho, na escala da interface), com contorno escuro 35% maior por baixo, borda clara e miolo vermelho; rótulo com o nome do chefe (`sv_boss_name`) em 22 px com sombra, atrás da seta. A seta fica a 70 px das bordas dos lados, 120 px da de cima (abaixo da barra de XP e da linha de poderes da interface nova, conferido na `develop`) e 80 px da de baixo; o rótulo é limitado à tela. A função não depende de nenhuma regra nova, então não há teste novo (só desenho); a seta do parceiro não mudou.
- **Passo 11 (feito):** com a janela aberta o chefe passa a tomar o dano normal; fora dela continuam 25% (Diego, Renê, IARA) ou 50% (Impressora, Modelo). O dano na janela cai um terço, então as lutas ficam mais longas e chegam mais à fúria dos 180 s. Medir o tempo de cada luta na bancada (build média) antes e depois; se passar muito do alvo, baixar a vida dos chefes, não voltar o bônus. No Renê o piso de vida por escudo não muda. Atualizar os comentários de `sv_rules.h`, o guia do jogo e os testes que esperam 1,5. A janela do par da IARA (`SV_IARA_PAIR_MULT`) é de duração, não de dano, e fica como está.
  - **Feito em 11/12/2026:** `SV_BOSS_WINDOW_MULT` 1,5 para 1,0 em `sv_rules.h`; comentários de `sv_rules.h`, `sv_boss.c` e `sv_game.h`, e o guia do jogo (`docs/entregaveis/guia-do-jogo.md`) trocaram 150% por dano normal. Testes que esperavam 1,5 (SV-600, 608, 609, 620, 642, 661, 682, 902, 910 a 912, 970, 615 e 1034) agora esperam 1,0 (e 10, 20 e 100 de dano em vez de 15, 30 e 150); novos SV-1150 a SV-1154 (100% em todos os chefes, durações e janela do par intactas, 10 de dano tira 10 na Impressora, na Modelo e no Renê).
  - **Medição (bancada do debug, `sv_cheat_bancada` com as builds fraca, média e forte; bot imortal que anda atrás do chefe e só atira, média de 3 sementes, teto de 600 s; "aberta" e "fechada" forçam a janela o tempo todo, "natural" deixa a mecânica do chefe decidir, o que o bot não joga):**

    | Chefe, build | Natural antes | Natural depois | Janela sempre aberta antes | depois | Sempre fechada |
    |---|---|---|---|---|---|
    | Impressora, média | 16,6 s | 18,6 s | 8,9 s | 13,2 s | 23,6 s |
    | Impressora, forte | 5,7 s | 6,3 s | 3,1 s | 4,1 s | 7,1 s |
    | Modelo, média | 68,9 s | 72,2 s | 22,6 s | 38,3 s | 74,0 s |
    | Modelo, forte | 13,9 s | 14,5 s | 6,4 s | 9,1 s | 14,7 s |
    | Diego, forte | 11,2 s | 19,1 s | 10,4 s | 16,0 s | 37,3 s |
    | Renê, forte | 186,3 s | 194,6 s | 23,3 s | 38,2 s | 203,4 s |
    | IARA, forte | 441,1 s | 441,1 s | 54,7 s | 89,2 s | 441,1 s |

    A build fraca não fura nem a Impressora em 10 min, e o Diego, o Renê e a IARA com build média ficam no teto de 600 s antes e depois (o bot não joga a mecânica nem desvia, então a janela nunca abre). **Leitura:** quem joga a mecânica com build média ou forte leva de 4 a 90 s depois da mudança, ainda abaixo da meta de 1 a 2 min da Parte 7 em quase todos os chefes; só a IARA com build forte e janela aberta o tempo todo chega a 89 s. Quem ignora a mecânica quase não sente a mudança (o dano fora da janela não mudou). **Por isso a vida dos chefes não foi baixada**; a janela mais fraca, junto com o passo 15 (fúria aos 2 min), é o que deve alongar as lutas curtas. O bot não é o jogo: o tempo real de luta precisa ser conferido jogando.
- **Passo 12 (feito):** hoje, na fúria, a Impressora ainda abre a janela a cada 3 Leques ("PAPEL ATOLADO") e a Modelo abre quando erra a previsão ("RECALIBRANDO"). O pedido é que, na fúria, os dois não abram mais janela e só ataquem, com recargas mais curtas e ataques de área maior (Leque mais largo e Papelada maior na Impressora; Sobreajuste e rastro do Viés mais largos na Modelo). Ponto de partida para medir: recarga 30% menor, área 30% maior e velocidade de movimento 25% maior (sem passar da velocidade base do jogador, para ainda dar para fugir), somados ao que a fúria de cada um já faz; os avisos crescem junto com a área, para o jogador ainda ver onde vai cair. **Decidido em 10/12/2026:** na fúria eles mantêm a resistência de 50% o tempo todo (sem janela). A fúria vira a parte mais dura da luta, não um atalho para acabar com ela. Medir o tempo da fúria na bancada e levar os números ao usuário antes de mexer em outra coisa. Diego, Renê e IARA não mudam.
  - **Feito em 11/12/2026:** regras puras em `sv_rules.c/.h`: `sv_boss_rage_no_window`, `sv_boss_rage_cooldown` (x0,7), `sv_boss_rage_area` (x1,3), `sv_boss_rage_speed` (x1,25, teto na velocidade base do jogador, `SV_PLAYER_BASE_SPEED` 78 px/s, que também passou a ser usada em `update_player`), com as constantes `SV_FURY_COOLDOWN_MULT`, `SV_FURY_AREA_MULT` e `SV_FURY_SPEED_MULT`. Em `sv_boss.c`: `open_window_for` ignora o pedido quando a Impressora ou a Modelo estão em fúria e `enter_rage` fecha a janela que estiver aberta; `cooldown_of` aplica o x0,7 por cima da recarga que a fúria de cada um já tinha (Leque 2,2 s vira 1,54 s, Papelada 6 s vira 4,2 s, Justa Causa 14 s vira 9,8 s; Sobreajuste 11 s vira 7,7 s, Viés 6 s vira 4,2 s, Olhar 11 s vira 7,7 s); `cast_pattern` e `cast_overfit` multiplicam a área por 1,3 (Justa Causa 55 para 71,5 px, Papelada 55 para 71,5 px, Leque 5 papéis de 8 para 10,4 px abertos em 48 para 62 graus, Sobreajuste tiros de 9 para 11,7 px abertos em 9 para 11,7 graus e marca de 30 para 39 px, Olhar 14 para 18,2 px de meia largura, rastro do Viés 26 para 33,8 px); o aviso é o mesmo círculo do dano, então cresce junto. Velocidade: Impressora 34 para 42,5 px/s e Modelo 38 para 47,5 px/s. O dano fica em 50% o tempo todo (`sv_boss_damage_mult_now()` 0,5 na fúria). O campo `rage_count` ficou sem uso. Testes SV-1160 a SV-1177 (regras, sem janela em quatro Leques, recargas, áreas, Modelo errando sem abrir janela, velocidades, janela que fecha ao entrar na fúria e Diego intacto).
  - **Efeito colateral aceito:** com a janela nunca aberta na fúria, a Modelo passa a fazer sempre o segundo Sobreajuste logo atrás do primeiro (antes só quando acertava a previsão, porque a condição era "janela fechada"), que é o que a tabela da Parte 1 diz ("dois Sobreajustes seguidos"); e, na Hora Extra, os golpes combinados também saem depois do Leque (antes ele abria a janela e cancelava o combo).
  - **Medição (bancada, bot que anda atrás do chefe e só atira, fúria desde o primeiro segundo, média de 5 sementes, antes = sem o passo 12 e com o 11):** a duração da luta quase não muda, porque o bot não joga a mecânica e a janela dele já ficava fechada (Impressora, build média: 19,0 s antes e 22,5 s depois; build forte 6,5 e 6,9 s; Modelo, média, 66,0 e 69,9 s; forte 14,1 e 14,3 s). O que muda é o que o bot leva: **dano sofrido por segundo de fúria, em % da vida máxima, Impressora com build média 1,4 para 2,0 (+40%), Modelo 2,0 para 2,7 (+35%)**; com build forte as lutas acabam antes (Impressora 0,3 e 0,3; Modelo 0,6 para 0,8). O Diego fica igual (7,9 e 0,3), como esperado. O número que decide é o do jogador de verdade: conferir jogando se a fúria dos dois fica dura, mas justa.
- **Passo 13 (feito):** hoje as formações nascem a 700 px do jogador (`EVENT_DISTANCE` em `sv_game.c`), só um pouco além da tela, e o jogador quase não vê o evento acontecer. Proposta: nascer dentro da tela, num anel em volta do jogador (perto da borda visível, calculado pelo tamanho da tela e não por um número fixo), com o aviso de 2 s marcando no chão onde cada grupo vai aparecer, para ninguém nascer em cima do jogador sem aviso. Vale para todos os eventos (Caixa de entrada, Parede de Dados, Alucinações, Crachás, Resposta automática, Maré). **Parede de Dados:** os Dados da parede andam mais rápido (hoje 74, ponto de partida 110) e as paredes da sequência saem com menos intervalo entre si; a brecha continua do mesmo tamanho para dar para passar. Medir se a Caixa de entrada não fica fácil demais com o anel mais perto.
  - **Feito em 11/12/2026:**
    - Regras puras (`sv_rules.c/.h`): `sv_event_ring_radius(largura, altura)` (a câmera mostra 720 unidades de mundo na altura, zoom = altura / 720 com piso de 0,75; o anel fica a 85% do menor meio-lado visível: **306 px de mundo** em 1280x720, 1920x1080 e ultralarga, 229,5 em tela vertical 600x800, 204 em 640x360; tela inválida vale 1280x720), `SV_EVENT_RING_FRACTION`, `SV_EVENT_MARK_LEAD` (1 s) e `SV_DADO_SPEED` (74 para 110, usado na tabela de inimigos de `sv_game.c`). Parede de Dados: passos {0; 3,5; 7} s (eram 0; 5; 10) e duração 13 s (era 15).
    - `sv_game.c`: `EVENT_DISTANCE` (700) saiu; `event_ring()` lê o tamanho da tela. Caixa de entrada: Chamados no anel (antes a 660 px); Parede: sai do anel andando para o jogador; Bando: grupo a 85% a 95% do anel; Crachás: fila centrada a 85% do anel (antes cauda atrás da cabeça a 700 px; erro de mira de 140 para 60 px, para a marca no chão acertar a direção); Resposta em massa: grupo a 90% do anel; Maré: semicírculo no anel (antes 460 px, fora da tela). Tudo cabe na tela de 1280x720 em qualquer ângulo (meio-alto visível de 360 px; o pior caso é o Bando, com 331 px, contando o espalhamento do grupo). Nova `sv_event_marks(índice, saída, máximo)` e `SvEventMark` em `sv_game.h`: as marcas seguem quem está em cena (o grupo nasce onde a marca está na hora). Durante o aviso aparecem as marcas de todos os grupos, o primeiro forte e os de depois fracos; depois do aviso, cada grupo é marcado de novo no último segundo antes de nascer.
    - `sv_render.c`: `draw_event_marks`, no chão antes dos perigos: manchas vermelhas pulsando com aro (Caixa: 14 pontos no anel, deixando a brecha livre; Bando, Resposta e Maré), faixa com seta no sentido do movimento (Parede, de lado a lado; Crachás, ao longo da fila).
    - Testes SV-1200 a SV-1209 e SV-120A (raio do anel por tela, passos da Parede, os seis eventos nascem inteiros dentro da tela e onde as marcas apontavam, Dado a 110 px/s, marcas que acompanham o jogador, marca só no último segundo, fim das marcas, entradas inválidas, dupla e Hora Extra com dois eventos). SV-346 passou de "700 px" para o anel.
    - **Medição (bancada, bot imortal, 5 sementes, 16 s de evento, antes = passo 12; build média):** a vida perdida é quase zero com a build da bancada nos dois casos, então o número que mostra a diferença é o abate: Caixa de entrada 25 a 30 abates antes e **48 depois** (o cerco, que antes chegava depois de 660 px, agora fecha no segundo inteiro); Resposta em massa 12 a 14 e 30; Crachás 6 e 10 a 14, com 9,4% de vida perdida (antes 0 a 2,4%); Parede 8 e 8, com 1,9% de vida perdida só andando; Maré (mesma, mata o bot parado nas duas versões). **A Caixa não ficou fácil: o anel mais perto fecha o cerco mais cedo e mais rápido, mas com a build média o bot não perde vida; só jogando dá para ver se ela assusta no começo do ato I, quando o jogador ainda tem poucos poderes.** O manual do modo (Artifact) e a tela de ajuda ainda não falam das marcas no chão.
- **Passo 14 (feito):** hoje a fúria só vem depois de 3 min de luta (`SV_BOSS_RAGE_SECONDS`), e o cheat "Pular 60 segundos" não adianta o relógio da luta. Proposta: na página CHEFES, abaixo de "Derrotar o chefe que está na tela", a linha "Fúria no chefe que está na tela" (mostra "ativa" se ele já está nela, "nenhum" sem chefe). Ela adianta o relógio da luta do chefe (`fight`) para os 180 s, em vez de ligar `rage` direto, para a fúria entrar pelo mesmo caminho do jogo (`enter_rage`: faixa com o nome, Prova Final do Renê, terminais da IARA limitados a 10 s). Como todo cheat, marca a partida como trapaceada. Teste: chamar cada chefe, ligar a fúria e conferir que entra uma vez só. **Feito em 11/12/2026:** `sv_cheat_boss_rage()` em `sv_game.c` (0 sem chefe, 1 pedida, 2 já em fúria) e linha nova em `sv_debug.c`. Se o chefe já está em fúria o cheat só avisa e não mexe no relógio. Testes SV-1100 a SV-1104 (os 5 chefes, Prova Final do Renê, cópias da IARA, chamada dupla).
- **Passo 15 (feito):** a fúria passa a vir aos 120 s de luta. Junto com o passo 11 (janela em 100%), que alonga as lutas, a maioria das lutas vai chegar à fúria, então a fúria passa a ser parte normal da luta e não só castigo para quem enrola. Medir na bancada (build média) quantas lutas chegam à fúria e se as fúrias do Renê e da IARA não ficam pesadas demais tão cedo. Atualizar a frase "Depois de 3 min de luta" da Parte 1, o guia do jogo e os testes que usam 180 s. O cheat do passo 14 adianta o relógio para o valor da constante, então acompanha sozinho.
  - **Feito em 11/12/2026:** `SV_BOSS_RAGE_SECONDS` 180 para 120 em `sv_rules.h` (e os comentários dele, de `sv_boss.c`, o guia do jogo e a tabela da Parte 1). O cheat do passo 14 acompanhou sozinho. Testes que usavam 180 s passaram para a constante (SV-602, 614, 630, 631, 681 com 20 s para a fúria, 685, 933 e 1014, e os `fight = 179.9f`); novos SV-1180 a SV-1184 (a constante, a entrada natural aos 120 s depois de 7.140 passos da luta, uma vez só, o cheat nos 5 chefes e o Diego).
  - **Medição (bancada, mesmo bot do passo 11, média de 3 sementes, com 11 e 12 aplicados):** quem chega aos 120 s de luta e entra em fúria: com a janela aberta o tempo todo (mecânica bem jogada) **nenhuma** luta passa dos 120 s (a mais longa é a IARA com build forte, 89 s); com o bot que ignora a mecânica, entram em fúria o Diego e o Renê com build média e a IARA com build média e forte (600 s sem morrer, 195 s e 441 s), e não entram a Impressora (19 e 6 s) nem a Modelo (72 e 15 s), nem o Diego com build forte (19 s). Ou seja: com a mecânica bem jogada a fúria não chega, e ela vira o castigo de quem enrola, não "parte normal da luta" como o plano previa; **isso depende de o jogador de verdade jogar a mecânica, e só jogando dá para dizer**. Se o usuário quiser a fúria mais presente, o ajuste é na vida dos chefes, não no relógio. A fúria do Renê e a da IARA (mais pesadas) agora chegam 60 s mais cedo para quem não acerta a mecânica; conferir jogando se não ficam duras demais tão cedo.
- **Passo 16 (feito):** o jogo não tem um modo "game+" separado; o pedido vale para a Hora Extra, que é o que vem depois de vencer a IARA. Hoje a vida do chefe na Hora Extra segue o multiplicador do ciclo (`sv_cycle_mult`, +50% por ciclo, então 1,5x no 1º ciclo da Hora Extra). Proposta: a vida do chefe passa a ser 2x a do jogo normal no 1º ciclo da Hora Extra e continua subindo 50% por ciclo a partir daí (só a vida do chefe; os inimigos comuns seguem o multiplicador de hoje). O chefe entra em fúria assim que aparece, com a faixa do nome da fúria, então o relógio dos 2 min (passo 15) não vale na Hora Extra. Já é assim em parte: a IARA da Hora Extra começa na fase 2 e a fúria dela limita a 2 terminais. **Depende do passo 12:** a Impressora e a Modelo na fúria não abrem janela; com o dobro da vida e 50% do dano o tempo todo (decidido em 10/12/2026), são as lutas mais longas do jogo. Medir na bancada (Hora Extra, build forte) e levar os números ao usuário.
  - **Feito em 11/12/2026:** `sv_boss_hp_mult(ciclo)` e `sv_boss_born_in_rage(ciclo)` em `sv_rules.c/.h` (1,0 no ciclo 1; 2,0 no ciclo 2; depois +0,5 por ciclo: 2,5, 3,0...; nasce em fúria do ciclo 2 em diante). `sv_boss_spawn` usa a vida nova e, no fim, chama `enter_rage` (faixa "IMPRESSORA: FILA DE IMPRESSÃO", "MODELO: OVERFITTING TOTAL", "DIEGO: PLANTÃO DAS 03:12", "RENÊ: PROVA FINAL", "IARA: ALUCINAÇÃO TOTAL"): o Renê já nasce com o quadro embaralhado, a IARA com as duas cópias e os terminais limitados, e a Impressora e a Modelo sem janela. `sv_boss_hp_for_act` usa a regra nova, e o multiplicador das ondas (`sv_cycle_mult`) não mudou. Testes que esperavam 1,5x a vida (SV-05, SV-18A, SV-272, SV-279, SV-281) passaram para 2x e 2,5x; `boss_pronto` desfaz a fúria do nascimento para os testes de antes olharem a luta fora da fúria (`g_nasce_em_furia` liga o novo comportamento); novos SV-1190 a SV-1199 e SV-119A (regras, 5 chefes no ciclo 1 e no 2, ciclos 3 e 4, Renê, IARA, banner, dano da Impressora e a dupla).
  - **Medição (bancada, mesmo bot do passo 11, média de 3 sementes, com 11, 12 e 15 aplicados; a bancada monta a mesma build do ato I a V, então a build da Hora Extra é a mesma, mais fraca que a de um jogador de verdade no ato VI):**

    | Chefe, build | Ciclo 1 natural | Ciclo 1 janela aberta | Hora Extra natural | Hora Extra janela aberta | Hora Extra fechada |
    |---|---|---|---|---|---|
    | Impressora, forte | 6,3 s | 4,1 s | 17,0 s | sem janela | 17,0 s |
    | Modelo, forte | 14,5 s | 9,1 s | 149,7 s | sem janela | 149,7 s |
    | Diego, forte | 19,1 s | 16,0 s | 39,1 s | 158,8 s (bot) | 69,8 s |
    | Renê, forte | 475,4 s | 38,2 s | 524,9 s | 214,4 s | 600+ s |
    | IARA, forte | 408,5 s | 90,1 s | 600+ s | 245,2 s | 600+ s |
    | qualquer chefe, build média | 18,6 s a 600+ s | | 600+ s | 600+ s | 600+ s |

    **Leitura:** a Impressora com build forte vai de 6 para 17 s e a Modelo de 14 para 150 s (a Modelo, com 2x a vida e 50% do dano o tempo todo, é a luta mais longa dos dois primeiros atos, como o plano previa). Com a build média do bot nenhuma luta da Hora Extra acaba em 10 min: a bancada não representa um jogador de ato VI, que tem a build completa. O Diego com "janela aberta" medir mais lento que o natural é ruído do bot (a janela forçada o deixa parado e o bot não o acompanha). **Para o usuário decidir depois de jogar:** se as lutas da Impressora e da Modelo na Hora Extra ficarem longas demais, o ajuste é só na vida (`SV_BOSS_HP_EXTRA_FIRST`); a IARA e o Renê com 2x a vida e já em fúria dependem de a mecânica ser jogada.
- **Passo 17 (feito):** hoje o ato I sorteia Chamado 70, Notificação 22 e Esvaziado 10 (a partir de 100 s) em `act_spawns` (`sv_game.c`). Proposta: o ato I fica com Chamado e o Esvaziado do fim; a Notificação passa a estrear no ato II, com o peso que já tem lá (30). A Hora Extra continua com ela. Atualizar a tabela "Estreia por ato" (ato I: Chamado e Esvaziado; ato II: Notificação, Dado e Alucinação) e os testes que esperam Notificação no ato I. **Cuidado com o XP:** a Notificação vale o dobro do XP do Chamado, e o passo 9 já corta o chip dos fracos para 50%; somados, o ato I rende bem menos XP. Medir os dois juntos na bancada e, se o jogador chegar à Impressora abaixo do nível alvo, compensar no fluxo de Chamados ou no valor do chip. O ato I também fica com pouca variedade; se ficar monótono, dá para antecipar o Esvaziado (hoje aos 100 s).
  - **Feito em 11/12/2026:** a Notificação saiu de `act_spawns` do ato I em `sv_game.c` (ficam Chamado 70 e Esvaziado 10 a partir de 100 s) e `sv_enemy_debut` dela passou de 0 para 1 em `sv_rules.c`. O ato II (peso 30) e a Hora Extra (peso 15) ficam como estavam. Tabela "Estreia por ato" atualizada. Testes SV-308 e SV-312 ajustados e novos SV-1140 a SV-1142 (pesos, e 149 s de partida: 0 Notificações no ato I, 5.537 vistas no ato II e 8.567 na Hora Extra, somando o que está vivo a cada segundo).
  - **Medição do ato I com 18, 9 e 17 juntos (mesmo bot, 5 sementes):** 1:00 com XP de 20 (Estagiário, nível médio 1,8), 43 (Vasco, 2,2), 27 (Julio, 2,0) e 22 (Laura, 1,8); chefe do ato I (2:30) com XP de 115 (nível 4,0), 231 (nível 6,0), 114 (nível 4,0) e 100 (nível 3,8). **Em parte das sementes o jogador ainda está no nível 1 aos 60 s (o nível 2 pede 18 de XP) e todos chegam ao chefe do ato I bem abaixo do nível alvo 10 do passo 6.** Como pedido, nenhum outro valor foi mexido. **Para decidir com o usuário depois de jogar:** (a) voltar o chip dos fracos a 80% só no ato I; (b) subir o XP do chip do Chamado; (c) subir o mínimo em tela do primeiro minuto (15), que é o que mais move o XP; (d) baixar a curva do passo 6 para o ato I. O bot não persegue chip nem foge, então o valor real tem que sair do jogo.
- **Passo 18 (feito):** no teste de 10/12/2026 os inimigos formam um bolo em cima do jogador já no primeiro minuto, e os chips de XP ficam para trás, debaixo da multidão. Com 1:01 o jogador estava no nível 2, com 8 de 100 de vida e 44 abates.
  - **Hoje:** o ato I faz nascer 2 inimigos por segundo desde o segundo 0 (`base_spawn_rate` em `sv_rules.c`), chegando a uns 3,6 por segundo no fim do ato. O Chamado vem em grupos de 1 a 4, que chegam juntos e já formam o bolo. São uns 120 inimigos no primeiro minuto, com teto de 320 vivos, e eles se acumulam porque o jogador ainda mata pouco.
  - **Vampire Survivors (Mad Forest, a primeira fase; wiki vampire.survivors.wiki e teemo.dev):** o jogo garante um **mínimo em tela** e, acima dele, faz nascer só **um de cada tipo da onda por intervalo**. Começa com 5 a 10 inimigos (as fontes divergem).

    | Minuto | Inimigos | Mínimo em tela | Intervalo |
    |---|---|---|---|
    | 0:00 | só morcegos | 15 | 1 s |
    | 1:00 | zumbi e morcego | 30 | 1 s |
    | 2:00 | dois tipos de morcego + revoada de morcegos | 50 | 0,5 s |
    | 3:00 | esqueleto | 40 | 0,25 s |
    | 4:00 | esqueleto e fantasma | 30 | 1 s |

    Ou seja: no primeiro minuto nasce cerca de 1 inimigo por segundo (metade do nosso), sem grupos, e a pressão sobe em degraus, com respiros (o 4:00 volta a 1 s). O teto de vivos é 300, como o nosso. Os números de vida dos inimigos não estão nas fontes.
  - **Proposta:** trocar, no ato I, o fluxo fixo por "mínimo em tela + intervalo", copiando a forma do Mad Forest: começar com uns 10 vivos, mínimo de 15 e 1 por segundo no primeiro minuto; mínimo de 30 no segundo minuto; só perto do chefe chegar a 50 e 0,5 s. Chamado sozinho (sem grupos) no ato I. Teto de vivos do ato I em 80. O Chamado tem que morrer com um golpe do poder inicial de cada personagem; conferir.
  - **XP debaixo da multidão:** além de ter menos inimigos, juntar os chips quando há muitos no chão (como a gema vermelha do Vampire Survivors) e, no ato I, um raio de coleta um pouco maior. Medir o nível com 1:00 e no chefe do ato I contra o nível alvo do passo 6.
  - **Feito em 11/12/2026:**
    - Regras puras em `sv_rules.c/.h`: `sv_start_flow(act)` (só o ato I do ciclo 1, `act == 0`), `sv_start_min_alive` (10 até 10 s, 15 até 1:00, 30 até 2:00, 50 daí até o chefe), `sv_start_spawn_interval` (1 s; 0,5 s de 2:00 em diante) e `sv_spawn_rate` do ato I igual ao inverso do intervalo (1/s e depois 2/s, antes eram 2/s subindo a 3,6/s). Constantes: `SV_START_ENEMY_CAP` 80, `SV_START_REFILL_RATE` 4/s, `SV_START_CHAMADO_HP` 3,5, `SV_START_MAGNET_MULT` 1,3, `SV_GEM_MERGE_COUNT` 30 e `SV_GEM_MERGE_RADIUS` 70 px.
    - `sv_game.c`: `refill_start_enemies` repõe o jogo até o mínimo (4 por segundo, nunca na luta com o chefe nem com o cheat de não nascer); o Chamado do ato I nasce sozinho (sem grupo de 1 a 4); `enemy_limit` do ato I é 80 (128 na dupla; o mínimo da dupla também sobe 1,6x); `update_gems` usa o raio de coleta x1,3 no ato I; `sv_add_gem` junta o chip de XP novo no vizinho (até 70 px) quando já há 30 chips de XP no chão, sem perder XP (vale em todos os atos; moeda, Marmita e Baú nunca se juntam).
    - **Um golpe:** o dano do nível 1 de cada poder inicial vezes o bônus do personagem vai de 3,68 (Não Perturbe do Vasco) a 55,2 (Prompt do Prof. Lucas); Laura e o Prof. Baudel dão 5,52, e o Chamado valia 7 de vida (21 no fim do ato, pela curva). Para os 12 personagens matarem o Chamado do ato I em um golpe, a vida dele no ato I passou a ser fixa em 3,5 (sem crescer com o tempo); nos atos II em diante o Chamado continua com 7 e a curva de antes.
    - **Medição (bot que anda em círculo, imortal, build inicial, 1ª carta sempre, média de 5 sementes; antes = `bdcf41b`):**

      | Personagem | 1:00 antes | 1:00 depois | Ato I inteiro (2:30) antes | depois | Pico de vivos antes | depois |
      |---|---|---|---|---|---|---|
      | Estagiário | XP 68, nível 3,2, 66 abates | XP 59, nível 3,0, 55 abates | XP 329, nível 7,0, 387 abates | XP 248, nível 6,2, 279 abates | 273 | 76 |
      | Vasco | XP 123, nível 4,2 | XP 76, nível 3,2 | XP 485, nível 8,6 | XP 413, nível 7,8 | 100 | 77 |
      | Julio | XP 68, nível 3,0 | XP 48, nível 2,6 | XP 308, nível 7,0 | XP 187, nível 5,2 | 151 | 77 |
      | Laura | XP 81, nível 3,2 | XP 58, nível 3,0 | XP 357, nível 7,4 | XP 196, nível 5,4 | 125 | 88 |

      O bot é fraco (não persegue nem pega o XP de propósito), então vale a comparação antes e depois, não o valor absoluto. O ato I rende 20% a 45% menos XP e a tela fica com 76 a 88 vivos no pico, não 100 a 273. Todos chegam ao nível 2 antes de 1:00 (o nível 2 pede 18 de XP).
    - Testes SV-1110 a SV-1126 (regras, Chamado de um golpe nos 12 personagens, reposição, teto 80, sem grupos, chefe e cheat, dupla, ato II e Hora Extra intactos, fusão dos chips, raio de coleta). SV-96 passou de "2 por segundo" para "1 por segundo e 10 em tela".
  - **Junto com os passos 9 e 17:** com menos inimigos, o ato I já rende menos XP; cortar o chip para 50% (passo 9) e tirar a Notificação (passo 17) em cima disso pode deixar o jogador mais fraco, não mais forte. Fazer o 18 primeiro, medir, e só depois decidir se o 9 continua valendo para o ato I.
- **Passo 19 (feito):** no teste de 10/12/2026 a prova lógica (P, P → Q, Q) ficou difícil para quem não sabe antes o que fazer. Ela sai, e entra uma sequência de cores, que se entende só olhando.
  - **Sequência:** o quadro acima do Renê mostra uma sequência de cores (3 no ciclo 1; 4 e 5 na Hora Extra, como a cadeia de hoje). Em volta da cadeira ficam casas coloridas no chão, uma por cor. Cada cor tem também um símbolo (círculo, triângulo, quadrado, losango), para quem não distingue bem as cores.
  - **Pisar:** o jogador fica parado em cima da casa da vez por um tempo (ponto de partida: 1 s, com um anel que vai enchendo); a casa acende e a próxima cor do quadro é a da vez. Sair antes de encher só zera aquela casa.
  - **Errou a casa:** pisar numa casa que não é a da vez (e ficar o tempo nela) zera a sequência e o quadro sorteia uma ordem nova. Não há outro castigo: a Decisão Final deixa de vir da falácia.
  - **Acertou tudo:** como hoje, "Q.E.D.", cai um escudo e abre a janela de 5 s; as casas mudam de lugar e o quadro sorteia outra ordem. Os escudos continuam obrigatórios (piso de vida = escudos × 25%) e o escudo na barra fica igual.
  - **Sai:** a mira atraída pelas placas (`sv_boss_aim_plate` e o trecho de `aim_target`) e os acertos de placa por tiro e área (`sv_boss_hit_plates_*`), porque agora se pisa, não se atira. O Contrato volta a ser só o míssil que persegue.
  - **Fica, adaptado:** a Corrente liga duas casas que não são a da vez, para atrapalhar o caminho; a fúria "Prova Final" troca as casas de lugar a cada 5 s (aviso de 0,8 s, o progresso fica) e a cadeira desliza atrás do jogador; na dupla, a primeira cor tem duas casas e os dois precisam estar nelas ao mesmo tempo.
  - **Tabela-Verdade vira evento:** sai dos golpes do Renê e entra na lista de eventos do ato, do ato IV em diante e na Hora Extra (fora da luta com o chefe, como os outros eventos). Cobre o mapa inteiro: xadrez de V e F que inverte a cada 2 s, com aviso antes, por uns 9 s. Casas com o dobro do tamanho do jogador, para não precisar ficar no pixel exato. Dano baixo (ponto de partida: 3% da vida máxima a cada 0,7 s em casa F, antes 8%). Desenhar só as casas visíveis na tela. O Renê fica com Decisão Final, Corrente e Contrato.
  - **Artes e textos:** casas coloridas no lugar de `bp_placa.png` (o gerador `gerar_prova.py` muda), quadro com as cores, guia do jogo e manual. Testes do passo 8a (SV-900 a SV-958) mudam junto.
  - **Feito em 11/12/2026:**
    - Regras puras em `sv_rules.c/.h`: `SV_PROVA_COLORS` 4 (círculo vermelho, triângulo azul, quadrado amarelo, losango verde), `SV_PROVA_HOLD_SECONDS` 1 s parado, `SV_PROVA_TILE_RADIUS` 34 px, `sv_prova_next_color` (nunca igual à anterior) e `sv_prova_sequence_ok`. Saíram `sv_prova_label` e `sv_prova_conjunction_ok`. Tabela-Verdade: casas de 96 px (`SV_TRUTH_CELL`, antes 56), `SV_TRUTH_PERCENT` 3 (antes 8), `SV_TRUTH_TICK` 0,7 s, e as funções puras `sv_truth_cell_of`, `sv_truth_phase`, `sv_truth_in_grace` e `sv_truth_flip_in`.
    - `sv_boss.c`: a sequência (`seq`) tem 3 cores no ciclo 1, 4 no 2 e 5 do 3 em diante (sem cores vizinhas iguais). As 4 casas ficam num anel de 210 px em volta da cadeira, com as cores embaralhadas a cada Q.E.D. A casa enche enquanto alguém está em cima (anel de 1 s) e esvazia em 0,5 s quando ele sai; casa cheia da cor da vez acende, de outra cor zera a sequência ("ORDEM ERRADA", casa vermelha, quadro sorteia outra ordem; sem Decisão Final nem outro castigo). Casa recém-nascida ignora quem já estava em cima por 1,2 s e a recém-acesa por 0,9 s. Q.E.D. como antes (escudo, janela de 5 s, pausa de 2,2 s e casas e ordem novas).
    - Saíram a mira por placas (`sv_boss_aim_plate`, `is_plate` do alvo, `sv_aim_point` perdeu o parâmetro `is_plate`), os acertos de placa por tiro, área, aro, caixa e faixa (`sv_boss_hit_plates_*`) e o apagar placa pelo Contrato. A Decisão Final passou a golpe comum (recarga 14 s, 9 s na fúria, mesmo com escudo); o golpe 2 do Renê (Tabela-Verdade) não existe mais, ficam Decisão Final, Corrente e Contrato.
    - Corrente: liga as duas casas mais próximas entre si que não são a da vez. Prova Final: as casas trocam de lugar a cada 5 s com aviso de 0,8 s (quem estava em cima precisa pisar de novo, o progresso fica) e a cadeira desliza atrás do jogador como antes. Dupla: 5 casas, a cor que abre a sequência tem duas casas juntas e a sequência sempre começa por ela; só acende com as duas cheias ao mesmo tempo (as outras cores pedem um jogador só).
    - Tabela-Verdade como evento (`EV_TABELA`, do ato IV em diante e na Hora Extra, fora da luta com o chefe): aviso de 2 s, 9 s de duração, xadrez V/F que cobre o mapa inteiro e inverte a cada 2 s com folga de 0,7 s; 3% da vida máxima a cada 0,7 s em casa F (causa "Renê" no "Demitido por"). O estado fica em `SvEventState` (`truth_start`, `truth_tick`).
    - Arte: `tools/sprites/gerar_prova.py` gera `bp_casacor.png` (4 quadros 72x72, cor e símbolo) no lugar de `bp_placa.png` e `bp_casa.png`, que saíram; a grade V/F é desenhada pelo jogo, só com as casas que a câmera vê. O quadro mostra os símbolos coloridos, esmaece os já pisados com um traço de ouro e marca a da vez com uma seta. O anel branco que enche na casa e o aviso da troca são desenhados pelo jogo.
    - Testes: os SV-900 a SV-957 foram trocados pelos SV-1300 a SV-1356 (regras, nascimento em 40 partidas, parar menos de 1 s, errar, Q.E.D., Corrente, Contrato, fúria, dupla, Hora Extra e o evento). Os SV-958 (piso dos escudos) ficam como estavam. SV-300, SV-302 e SV-322 ajustados para o evento novo.
    - **Para conferir jogando:** se 1 s parado em cima da casa é o tempo certo (se for fácil demais, subir `SV_PROVA_HOLD_SECONDS`); se o Renê, com a prova sem mira, abre a janela cedo demais (sem a pressão da falácia ele só perde escudo se o jogador andar até as casas, e a Corrente e o Contrato são o que atrapalha); o dano de 3% da Tabela-Verdade a cada 0,7 s; e se as casas de 96 px dão o espaço que o plano quis (dá para passar entre casas V).
    - **Ajuste do auditor (11/12/2026):** na dupla com o parceiro caído, a primeira cor exigia as duas casas gêmeas e era impossível sozinho. Agora só exige as duas com os dois jogadores de pé (`sv_prova_need_both`, `tiles_step`); com um caído, uma casa cheia basta. Teste SV-1522 e SV-1523. A Tabela-Verdade também deixou de cortar o fluxo pela metade (ver passo 22).
- **Passo 20 (feito):** no teste de 10/12/2026 a luta da IARA ficou confusa.
  - **Resposta Confiante inútil:** as duas zonas nascem em lugares diferentes, pequenas (raio 70 px) e, fora delas, nada acontece, então o jogador ignora as duas. Proposta: virar uma escolha de verdade. Aviso claro na tela ("ESCOLHA UMA RESPOSTA", com contagem de 2 s e a tela tingindo de azul); quando o aviso acaba, **tudo fora das duas zonas machuca** (uma onda que cobre a área em volta do jogador, dano moderado, ponto de partida 10% da vida máxima uma vez). As duas zonas ficam maiores (raio ~110 px), à mesma distância do jogador e em lados opostos, para as duas serem alcançáveis no tempo do aviso. A verdadeira não faz nada; a falsa machuca a cada segundo como hoje e prende por 0,5 s. A falha da borda da falsa fica mais visível (rachadura que pisca), porque agora errar custa. Este é o pulso com aviso que faltava no 8b.
  - **Onda com sprite cortado:** hoje a Onda é uma fileira de projéteis a cada 26 px, cada um desenhando `bp_onda` (96x48) por cima do vizinho; no print aparecem pedaços cortados e repetidos. Proposta: desenhar a onda como uma faixa só, contínua, de ponta a ponta, com a crista animada e o vão bem marcado (espuma nas bordas do vão), e os rostos aparecendo dentro da água em poucos pontos. A colisão continua por projéteis, só o desenho muda. Arte nova no `gerar_iara.py`.
  - **A IARA não diz que precisa ser desligada:** a barra hoje mostra só "FASE n: ... TERMINAIS 0/2", e o jogador acha que ela não toma dano (fora da janela ela toma 25%). Proposta, no mesmo espírito do escudo do Renê: (1) escudo de água no meio da barra com "PROTEGIDA: DESLIGUE OS TERMINAIS", que quebra com "TRAVADA: ATAQUE AGORA!" quando ela trava; (2) setas na borda da tela apontando para os terminais ligados, com o mesmo destaque da seta do chefe do passo 10; (3) no começo da luta, faixa "Fique parado 2 s nos terminais para desligar a IARA"; (4) os números de dano nela aparecem pequenos e cinza fora da janela e grandes e amarelos dentro, para o jogador ver a diferença; (5) aro pulsando forte e um feixe de luz no terminal ligado mais próximo.
  - **Visual dos golpes da IARA e do Renê:** rever, um por um, o desenho de todos os golpes dos dois (Canto, Mãos, água da Maré, reflexo, clones; Decisão Final, Corrente, Contrato, casas coloridas do passo 19), com aviso claro antes de cada um, cores que combinem com o resto do jogo e nada cortado ou repetido. Fazer depois do passo 19, para não desenhar duas vezes as peças do Renê que mudam.
  - **Feito em 11/12/2026:**
    - **Resposta Confiante como escolha** (`sv_rules.h`: `SV_IARA_ANSWER_*`; `sv_boss.c`: `iara_answer_cast`, `iara_answer_pulse`): aviso de 2 s com o banner "ESCOLHA UMA RESPOSTA" e a tela tingida de azul (`sv_draw_iara_tint`); duas zonas de raio 110 px (antes 70), em lados opostos do jogador e a 170 px dele (`sv_iara_answer_centers`). No fim do aviso quem está fora das duas leva o golpe de 10% da vida máxima, uma vez só (`sv_iara_answer_outside`), com um clarão na tela. A verdadeira não faz nada; a falsa machuca 6% por segundo e prende 0,5 s. A borda da falsa (`draw_broken_ring`) ficou mais grossa, pisca e tem rachaduras em zigue-zague nos vãos. Na dupla, quem estava longe demais para alcançar uma zona no aviso não leva o pulso (alcance corrigido em 11/12/2026, ver os ajustes abaixo).
    - **Onda em faixa contínua:** as gotas continuam sendo a colisão (mesmo sprite `bp_onda`, agora com o tag `HZT_WAVE`) e não são mais desenhadas uma a uma. `sv_draw_iara_waves` agrupa as gotas de cada onda em trechos e estica uma faixa só por trecho (`bp_ondafaixa`, 64x48, com emenda e crista animada), com a ponta de espuma (`bp_ondaponta`) nas bordas do vão e um rosto (`bp_ondarosto`) a cada 150 px. Arte nova em `tools/sprites/gerar_iara.py`.
    - **A IARA diz que precisa ser desligada:** escudo de água sobre a barra de vida (`sv_draw_iara_shield`): película azul ondulando com um escudo no meio, que vira duas metades rachadas em dourado quando ela trava; texto "PROTEGIDA: DESLIGUE OS TERMINAIS" / "TRAVADA: ATAQUE AGORA! n s" (a linha da fase não repete o "TRAVADA"); setas ciano pulsantes na borda da tela para os terminais ligados fora de vista (`sv_draw_iara_arrows`); dica "Fique parado 2 s nos terminais para desligar a IARA" nos primeiros 7 s da luta, só no primeiro ciclo e some se um terminal cair (`sv_draw_iara_hint`); aro dos terminais ligados mais forte, com brilho no chão, e um feixe de luz que sobe do terminal ligado mais próximo do jogador; número de dano na IARA fraco e cinza fora da janela (80% do tamanho) e grande e amarelo dentro (150%), campo `tone` do `SvDamageText`, e os dois tons não se somam.
    - **Seta própria:** a seta de terminal é um desenho simples, no mesmo traçado da seta do chefe; quando o passo 10 (outro desenvolvedor) mudar o destaque da seta do chefe, é só alinhar `sv_draw_iara_arrows`.
    - Testes: SV-993 mudou (fora das duas zonas agora leva o pulso, 10% x escala 1,2 da IARA = 12 de 100) e entram SV-1357 a SV-1367 (regras, nascimento, aviso sem dano, pulso, pulso uma vez só, zona falsa, dupla, tag da Onda, tons dos números). Suíte completa: 869 verificações, todas passam.
    - **Para conferir jogando:** se 2 s de aviso e 170 px de distância bastam para chegar a uma zona (o jogador começa no meio, 60 px fora de cada borda); se o pulso de 12% a cada Resposta Confiante pesa demais (ela é o golpe 0 da IARA); a faixa da Onda em movimento (rostos, pontas, vão) e se o vão continua legível; as setas, o feixe e o escudo da barra em resolução alta e baixa. A revisão visual dos demais golpes (Canto, Mãos d'Água) não achou nada para trocar neste passo: ambos já têm aviso e vão; o que mudou foi só a Resposta e a Onda.
    - **Ajuste do auditor (11/12/2026):** o alcance fixo de 600 px (`SV_IARA_ANSWER_REACH`, do meio das zonas) acertava quem não tinha como chegar a uma zona. Saiu; entrou `sv_iara_answer_reach()` = velocidade base 78 x aviso 2 s + raio 110 + folga 30 = 296 px, contado do centro da zona mais próxima (`iara_answer_pulse`). Testes SV-1520 e SV-1521; SV-993 passou a testar o ponto a 250 px (antes 300, agora fora do alcance).
- **Passo 21 (feito):** a janela da IARA ficou curta demais (3 s, regra comum dos chefes).
  - **20% por terminal:** cada terminal real desligado trava a IARA numa janela que só fecha quando ela perde 20% da vida máxima, ou no tempo limite (ponto de partida 8 s, para quem não acerta não ficar preso nela). Dentro da janela o dano é 100% (passo 11); o que passar de 20% não conta. Assim são pelo menos 5 terminais para vencer, e os cortes de fase (66% e 33%) caem no meio da sequência. Os terminais exigidos ao mesmo tempo por ciclo (1, 2, 3) e o bônus do par continuam; o par passa a valer 30% em vez de janela 1,5x. Alternativa, se a janela ainda frustrar: o terminal tira 20% direto, sem janela. A maré continua baixando 25% por terminal real.
  - **Terminais falsos:** a arena passa a ter 4 terminais, 3 reais e 1 falso (Hora Extra: 2 falsos). Desligar o falso cura a IARA em 10% da vida máxima (nunca acima do máximo), mostra "ACESSO NEGADO" e ele some e renasce em outro lugar. Precisa ser legível, não sorte: o falso tem a tela com o rosto da IARA piscando e os cabos azuis da água em vez dos cinza, pequeno o bastante para exigir atenção. As setas e o feixe do passo 20 apontam para todos os terminais, sem revelar qual é falso.
  - **Puzzle dos cabos (DECIDIDO em 10/12/2026: seguir o cabo):** sem pausar a luta e só com o movimento (funciona no controle e na dupla). Ao entrar no terminal saem dele 3 cabos (Hora Extra: 4), emaranhados e da mesma cor, até 3 tomadas a ~90 px. Um cabo pisca na ponta do terminal: o jogador segue o cabo com os olhos e fica 0,5 s na tomada certa para puxá-lo. São 2 cabos por terminal (Hora Extra: 3), um de cada vez, com o emaranhado sorteado de novo. Tomada errada: faísca de 5% da vida máxima e os cabos se reembaralham. Os golpes da IARA continuam durante o puzzle, que é o que o torna difícil. Diferente das casas coloridas do Renê (passo 19): aqui é seguir um fio, não decorar uma sequência. As alternativas (tomadas com símbolos em ordem; arrastar um cabo até a tomada livre) foram descartadas.
  - **Feito em 11/12/2026:**
    - **Janela de 20% por terminal real** (`sv_rules.h`: `SV_IARA_WINDOW_SECONDS` 8, `SV_IARA_WINDOW_PERCENT` 20, `SV_IARA_PAIR_PERCENT` 30; `sv_boss.c`: `terminal_disconnect`, `sv_damage_boss`): cada terminal real desligado (respeitando os terminais exigidos por ciclo, 1, 2 e 3) abre uma janela que fecha quando a IARA perde 20% da vida máxima ou em 8 s. O dano que passa do teto não conta (nem entra no dano causado) e, ao bater no teto, a janela fecha com "IARA PROTEGIDA DE NOVO". O par (dois terminais com até 1 s de diferença) vale 30% no lugar da janela 1,5x. `sv_iara_window_seconds` e `SV_IARA_PAIR_MULT` saíram. A janela deixou de encolher com o ciclo (a regra comum dos chefes não vale mais para a IARA). O cheat de matar o chefe zera o teto (`window_cap`). A barra mostra "TRAVADA: ATAQUE AGORA! n s (RESTAM n%)". Cinco terminais reais bastam para vencer só pelas janelas (5 x 20%).
    - **Terminais falsos:** a arena tem 4 terminais, 3 reais e 1 falso (Hora Extra: 5, com 2 falsos), sorteados entre as vagas (`SV_IARA_TERMINAL_SLOTS` 5; `SvTerminal.fake`). Desligar um falso cura a IARA em 10% da vida máxima (`sv_iara_false_heal`, nunca passa da máxima), mostra "ACESSO NEGADO", não conta como terminal desligado, não baixa a maré, não abre janela; ele some e renasce 5 s depois em outro ponto dentro do mínimo seco, longe dos outros terminais e dos jogadores. As fases da IARA nunca voltam atrás (curar não desfaz a fase). Arte nova: `bp_terminal.png` passou a 4 quadros, os dois últimos com a moldura e os cabos azuis e o rosto da IARA piscando (`gerar_iara.py`), desenhado a 90% do tamanho. As setas, o aro e o feixe do passo 20 apontam para todos os terminais ligados, sem distinguir o falso.
    - **Puzzle "seguir o cabo"** (`puzzle_start`, `terminals_update`, `socket_done`): em vez de ficar 2 s parado, o jogador entra no terminal (raio 36 px) e saem 3 cabos (Hora Extra: 4) da mesma cor, emaranhados em curvas que se cruzam, até 3 tomadas (Hora Extra: 4) a 90 px (testa 12 ângulos para as tomadas caírem em chão livre). Um cabo pisca forte na ponta do terminal; o jogador segue o fio até a tomada onde ele termina e fica 0,5 s nela. São 2 cabos por terminal (Hora Extra: 3), um de cada vez, com o emaranhado sorteado de novo (`sv_iara_cable_shuffle`, que nunca devolve os cabos sem cruzamento). Tomada errada: faísca de 5% da vida máxima (causa "IARA" no "Demitido por") e os cabos se embaralham. Funciona só por posição (controle e dupla) e sem pausar a luta; os golpes da IARA seguem e zeram o que a tomada tinha enchido. Sem ninguém a menos de 170 px do terminal por 1,5 s o puzzle fecha e recomeça. A barra de progresso do terminal agora é a fração de cabos puxados.
    - **Desvio do plano:** o plano diz "até 3 tomadas" com 4 cabos na Hora Extra. Fiz uma tomada por cabo (4 tomadas na Hora Extra), porque com menos tomadas que cabos dois cabos dividiriam a mesma tomada e o puzzle perderia a clareza. Se preferir no máximo 3 tomadas, é só trocar `sv_iara_cables_shown` e deixar dois cabos na mesma tomada.
    - Testes: SV-961, SV-966, SV-968 a SV-979, SV-1021, SV-1025 a SV-1029b e SV-1032b foram reescritos para a janela de 20% e o puzzle (os testes da IARA passaram a fixar os falsos nos últimos índices, `iara_falsos_no_fim`), e entram SV-1368 a SV-1384 (regras, vagas dos falsos, cura, fase que não volta, tomada errada, 0,4 s, teto de 20% e de 30%, e os 5 terminais). Suíte completa: 888 verificações, todas passam.
    - **Para conferir jogando:** se o emaranhado dos cabos é legível (as curvas cruzam o bastante sem virar um borrão) e se 0,5 s na tomada é o tempo certo; se o terminal falso é reconhecível pelo rosto piscando e pelos cabos azuis sem estragar o susto; se 8 s de janela com teto de 20% frustram ou sobram (a IARA não ataca enquanto a janela está aberta); o par e a dupla (cada um no seu terminal); e os terminais perto de paredes (as tomadas procuram um ângulo livre).
    - **Registro do auditor (11/12/2026):** a faísca da tomada errada é 5% x escala de dano da IARA 1,2 = 6% da vida máxima (como o pulso do passo 20 é 10% x 1,2 = 12%). O código não mudou.
- **Passo 22 (feito):** hoje o ato V tem 2:30 de ondas cheias até a IARA surgir, e na luta o fluxo cai a 25% (`sv_game.c`, nascimentos x 0,25 com o chefe ativo; isso fica). Proposta: nos últimos 30 s do ato V (de 2:00 a 2:30) não nasce inimigo novo, só os eventos do ato, para o jogador limpar o que ficou; um aviso "A IARA ESTÁ CHEGANDO" marca o começo da calmaria. Só no ato da IARA (cada vez que ela aparece, inclusive na Hora Extra). Confere com o passo 18, que mexe no mesmo acumulador de nascimentos.
  - **Feito em 11/12/2026:** `sv_rules.c/.h`: `sv_calm_before_iara(act, seconds_in_act)` e `SV_IARA_CALM_SECONDS` (30). Vale no ato da IARA (o V e, na Hora Extra, o de cada ciclo) de 2:00 a 2:30 do ato, antes de ela surgir. `sv_game.c`: nesse intervalo o acumulador de nascimentos é zerado e fica em zero (o nascimento guardado não sai de uma vez), `update_specials` não solta especial novo e sai o banner "A IARA ESTÁ CHEGANDO" uma vez por ato (`calm_warned`, zerado em `act_spawns_reset`). Os eventos do ato seguem como estavam (incluindo os que soltam inimigos por conta própria, como a Caixa e a Parede), e na luta com a IARA o fluxo continua em 25%. Testes SV-1385 a SV-1393b: a regra por ato e, em partida de verdade no ato V e na Hora Extra, nascimentos antes da calmaria, o aviso, zero nascimentos em 26 s de calmaria, a IARA aos 2:30 e os nascimentos de volta com ela em cena. Suíte completa: 899 verificações, todas passam.
    - **Para conferir jogando:** se 30 s sem inimigos novos dão tempo de limpar o mapa sem ficar parado e sem graça (os eventos do ato 5 continuam vindo); se o aviso aparece bem antes da IARA e não se confunde com os avisos de evento; e o ato V na Hora Extra.
    - **Ajuste do auditor (11/12/2026):** `event_flux()` cortava o fluxo pela metade durante a Tabela-Verdade, que não solta inimigos. Agora ela é ignorada nessa conta (`sv_event_cuts_flux`); os outros 6 eventos continuam cortando. Testes SV-1524 e SV-1525.
- **Passo 23 (feito):** no teste de 11/12/2026 as cartas do começo vinham quase só com passivas. Causa medida: num save novo só o Estagiário está liberado, então o sorteio tem 3 cartas de poder (subir o Grampeador, Caneca e Tabela-Verdade, peso 10 cada) contra 13 passivas (peso 10, a Lanterna 40): cada carta tem uns 16% de chance de ser poder. Proposta: (1) a carta de subir o poder inicial do personagem pesa 4x (40) enquanto ele estiver abaixo do nível 5; (2) nas 5 primeiras subidas de nível da partida, se o sorteio não trouxe nenhuma carta de poder, a última carta vira a de subir o poder inicial (ou um poder novo, se o inicial já estiver no máximo); (3) a Lanterna continua com o peso dela e vira um espaço extra (DECIDIDO em 11/12/2026): ela não ocupa vaga de passiva, então o jogador pode ter 5 passivas mais a Lanterna; a ficha e o HUD mostram a Lanterna à parte das 5 vagas. Vale para todos os personagens e para a dupla (cada um com o seu poder inicial). Medir no bot o nível do poder inicial aos 60 s e na Impressora, junto com o XP do passo 18.
  - **Feito em 11/12/2026:** `sv_rules.c/.h`: `sv_start_card_weight` (x4 do nível 1 ao 4), `sv_start_guarantee_due` (as 5 primeiras subidas de cada jogador) e `sv_passive_slots` (vagas de passiva sem a Lanterna). `sv_game.c`: `choice_weight` dá 40 à carta de subir o poder inicial do personagem abaixo do nível 5; `build_choices` termina em `guarantee_power_card`, que, se a mão não trouxe nenhuma carta de poder (nova ou de subir), troca a última carta (nunca o Socorro da dupla) pela de subir o poder inicial, ou, com ele no máximo, por um poder novo sorteado pelo peso do tier; sem poder novo possível (5 poderes no máximo) a mão fica como saiu. `SvPlayer.level_ups` conta as subidas de cada jogador (na dupla, cada um com o seu poder inicial). **Lanterna como espaço extra:** `SvPlayer.passives` tem 6 lugares (`SV_PASSIVE_SLOTS`), `sv_passive_has_room` deixa a Lanterna entrar mesmo com as 5 vagas cheias e `sv_passive_slots_used` não a conta; as cartas, a prévia da carta, os cheats do debug e a bancada usam essas funções. A ficha e o HUD (`draw_power_slots`) desenham as 5 vagas e, à parte, com borda dourada, o espaço da Lanterna; o relatório mostra a Lanterna por último e separada. Saves, nuvem e ranking não guardam passivas (conferido), então nada mudou neles; a bancada segue com builds de até 5 passivas (a Lanterna não entra nas builds).
  - **Medido no bot** (12 partidas, Estagiária, o mesmo bot que sobe sempre o poder quando a carta aparece): nível médio do Grampeador **1,05 → 1,67 aos 60 s** e **1,15 → 3,17 na Impressora** (150 s). Em save novo (20 partidas), 100% das primeiras subidas até o nível 6 trouxeram carta de poder (antes, 31%). Em 300 mãos sem garantia, 34% vinham sem carta de poder; com a garantia, 0%. A carta de subir o Grampeador sai 3,2x mais no nível 1 que no nível 5 (284 contra 90 em 600 mãos).
  - Testes: SV-1600 a SV-1608 (regras, Lanterna extra, os 12 personagens, fim da garantia, peso, poder inicial no máximo, dupla com Prompt e Vera, medida no bot). SV-28, SV-533, SV-549 e SV-551 foram ajustados: "tudo no máximo" passou a incluir a Lanterna, que agora tem espaço próprio.
  - **Para conferir jogando:** se as 5 primeiras subidas parecem boas (sempre um poder para subir sem esconder as passivas); se o espaço da Lanterna fica legível no HUD, na tela de nível e no relatório; a dupla (cada um com a carta do seu poder); e se com os 5 poderes no máximo a mão ainda sai bem.
- **Passo 24 (feito):** dois poderes básicos novos, liberados desde o primeiro jogo (sem dono e sem conquista), tier C (peso 10), pensados para o começo: ajudam contra o bolo que fica em cima do XP. Valores de partida, a ajustar na bancada:
  - **Elástico:** atira um elástico no inimigo mais próximo, que ricocheteia para o vizinho mais próximo (até 220 px). Nível 1: 7 de dano, recarga 1,2 s, 2 ricochetes; no nível 10: 15 de dano, 0,8 s, 6 ricochetes. Mata o Chamado do ato I (3,5) em um golpe e limpa fileiras. Status de ficha: Dano, Intervalo, Ricochetes.
  - **Corretivo:** o jogador deixa um rastro de corretivo líquido por onde anda (uma poça a cada 0,4 s, que dura 2,5 s, raio 16 px). Inimigo na poça toma 3 de dano a cada 0,5 s e fica 35% mais lento. No nível 10: 7 de dano, poças de raio 26 px que duram 4 s, 50% mais lento. Serve para fugir e voltar para pegar o XP: quem vem atrás atola.
  - Arte nova (ícone `ic_`, efeito `fx_`) pelos geradores e som próprio de cada um. Entram na BANCADA e nas fichas. Com eles o save novo passa a ter 5 poderes para sortear.
  - **Feito em 11/12/2026:** `sv_game.h`: `W_ELASTICO` (17) e `W_CORRETIVO` (18) no fim do enum (os 17 ids antigos não mudam), `SvShot.kind` 5, `ZK_CORRETIVO`, `FX_BAND`, `SvEnemy.slowed/slow_pct`, `SvZone.slow` e `SvWeapon` com `mark/flash/pulse` (campos no fim, então os inicializadores antigos seguem valendo). `sv_game.c`: nomes, descrições, ícones, `weapon_defs` e `weapon_infos` com os valores acima (no Corretivo a coluna de contagem guarda a lentidão em %, o raio é a área e a duração é o extra). **Elástico:** tiro tipo 5 a 440 px/s no inimigo mais próximo (até 380 px); a cada acerto `elastico_ricochet` escolhe o vizinho mais próximo até 220 px que não esteja entre os 4 últimos acertados (mesma lista `hit_ids` do resto), vira o tiro para ele e desenha o elástico esticado (`FX_BAND`); acerta um inimigo por quadro, vale para o chefe (como alvo do primeiro tiro e do salto) e, sem ninguém por perto, tenta de novo em 0,25 s. **Corretivo:** arma contínua; a cada 0,4 s deixa uma poça debaixo do jogador se ele andou 14 px desde a última (parado, só repõe quando a anterior acaba, então nunca há duas); a poça machuca a cada 0,5 s (primeiro golpe 0,15 s depois de cair) e quem está dentro leva a lentidão, renovada a cada quadro (dura 0,2 s depois de sair, a mais forte vence); o chefe toma o dano da poça mas não fica lento. As poças são de quem as deixou na dupla e respeitam a duração e a área dos bônus. `sv_rules.c`: peso 10 para os ids 17 e 18 (tier C) e as constantes `SV_CORRETIVO_TICK` e `SV_CORRETIVO_SLOW_TIME`. **IARA da fase 2 (`sv_iara_copy_for_weapon`):** o Elástico vira o golpe que persegue o alvo (`ICOPY_HOMING`, como o Prompt) e o Corretivo vira as áreas no chão (`ICOPY_ZONES`, como o Mapa de Calor e a Tabela), em vez de cair no padrão genérico. **Bancada:** os dois entram no fim da lista de poderes (`bancada_weapon_list`); como as builds de até 5 poderes usam só os 5 primeiros da lista, as builds medidas até aqui não mudam. O relatório de dano por poder e a tela de poderes percorrem `W_COUNT`, então já mostram os dois; saves, nuvem e ranking não guardam o número do poder (conferido), nada mudou neles.
  - **Arte e som:** `tools/sprites/gerar_elastico_corretivo.py` gera `ic_elastico`, `fx_elastico`, `ic_corretivo` e `fx_corretivo` (mesmo estilo e contorno dos outros ícones; entram em `sv_sprite_table.h`). `tools/sons/gerar_sons_poderes.py` sintetiza `elastico.wav` (o "tuim" do elástico solto) e `corretivo.wav` (o "plof" da gota); registrados em `sv_audio.h` (Elástico no grupo de poderes, Corretivo no de efeitos frequentes, com vozes e intervalo mínimos para não encher o áudio).
  - **Medido nos testes:** Elástico nível 1 com 9 inimigos em fila a 60 px: 3 feridos (1 acerto + 2 ricochetes); nível 10: 7 feridos (6 ricochetes), 15 de dano cada (13,8 com o multiplicador de dano da Estagiária); vizinho a 300 px: só o primeiro. Corretivo nível 1: andando 3 s deixa até 7 poças ao mesmo tempo; parado, uma só; 2 s numa poça = 4 golpes de 3; o Chamado atolado anda 65% do que um solto anda (16,9 px contra 26,0 px em 0,5 s).
  - Testes: SV-1610 a SV-1627 (tabelas, tier e liberação, cartas, ricochete e alcance, chefe, poças, dano e lentidão, nível 10, IARA, dupla, arquivos de arte e som). SV-519 foi ajustado: a medição escolhe sempre a primeira carta, que agora pode ser a de vida máxima (o sorteio mudou com os dois poderes novos), e o teto de cura de 2% segue a vida máxima do momento; antes o teste comparava com a vida máxima do começo.
  - **Para conferir jogando:** se o Elástico é legível (o elástico esticado entre os inimigos e o número de dano em cada um) e se 2 a 6 ricochetes limpam o começo sem ficar fortes demais contra o chefe; se a poça do Corretivo aparece bem no chão, não confunde com as áreas de evento e se a lentidão dá para fugir e voltar para pegar o XP; o som dos dois (sintetizado por script, podem querer trocar); a carta de cada um com as linhas de atributo; a dupla (as poças são de quem andou); e a IARA da fase 2 copiando cada um.
- **Passo 25 (feito):** o poder Tabela-Verdade parece inútil e confunde. Causas achadas no código: (1) o dano usa uma grade de 18 px do mundo que não tem nada a ver com o desenho (`fx_tabela`, 61 px esticado até o raio), então as casas que acendem não são as que machucam; (2) o efeito é desenhado junto do jogador, na passada ordenada por altura, por isso o inimigo acima do jogador fica por baixo do tabuleiro e o de baixo fica por cima; (3) 6 de dano a cada 0,6 s em metade da área, sem nenhum sinal de acerto; (4) o chefe toma dano em qualquer casa. Proposta: tabuleiro desenhado no chão, antes de todo inimigo (como as marcas de evento do passo 13), preso à grade do mundo e centrado no jogador, com casas de 32 px (3x3 casas no nível 1, até 7x7 no nível 10) que são exatamente as que machucam; a cada pulso as casas V acendem forte com um "V" e cada inimigo nelas pisca e mostra o número de dano, as F ficam apagadas; o pulso seguinte inverte, então em 2 pulsos tudo foi atingido. Fora do pulso o tabuleiro fica bem fraco, só o contorno, para não poluir a tela. Cores frias (ciano e verde, do jogador), diferentes do evento Tabela-Verdade (V verde e F vermelho, que machuca o jogador). Dano 6 → 8 no nível 1, para compensar que agora acerta só quem está na casa acesa; o chefe só toma se estiver numa casa V. Nome: o poder e o evento têm o mesmo nome; se confundir no teste, o evento pode virar "Prova de Lógica".
  - **Feito em 11/12/2026:** `sv_rules.c/.h`: `SV_TABELA_CELL` (32 px), `SV_TABELA_FLASH` (0,45 s), `sv_tabela_cells` (lado do tabuleiro, sempre ímpar de 3 a 9, a área do jogador só aumenta quando passa de meia casa), `sv_tabela_board` (casa do canto do tabuleiro centrado na casa do jogador, pela grade do mundo), `sv_tabela_cell_hot` (xadrez da grade do mundo, `phase` 0 ou 1) e `sv_tabela_point_hot` (o ponto está numa casa V do tabuleiro). `sv_game.c`: a tabela do poder guarda na coluna de área o lado em casas ({3,3,3,5,5,5,5,7,7,7}, ficha "Lado (casas)") e o dano subiu de 6 para 8 no nível 1 (curva antiga x 4/3: 8, 8,9, 9,7, 10,7, 11,6, 12,5, 13,7, 14,9, 16,1, 17,3; a recarga ficou igual); cada pulso monta o tabuleiro na casa do jogador, guarda o canto em `SvWeapon.mark`, acende `flash` por 0,45 s e soma 1 em `SvWeapon.pulse` (a fase do xadrez é o contador, então o pulso seguinte inverte); só toma dano o inimigo com o centro numa casa V do tabuleiro, e o chefe também (com o centro dele numa casa V). Saiu a grade de 18 px que não batia com o desenho. `sv_render.c`: o `fx_tabela` deixou de ser desenhado junto do jogador; `draw_tabela_floor` desenha o tabuleiro no chão, logo depois das marcas de evento e antes de inimigos, objetos e jogadores (então nada fica por baixo dele), para cada jogador da dupla. Fora do pulso aparece só o contorno e a grade bem fracos, acompanhando a casa do jogador; no pulso o tabuleiro fica parado onde saiu e as casas V acendem em ciano com borda verde-água e um "V", apagando em 0,45 s; as F ficam escuras. Cada inimigo atingido pisca e mostra o número de dano (o `damage_enemy` de sempre). Cores frias, bem diferentes do evento (V verde e F vermelho). O sprite `fx_tabela` continua no jogo mas sem uso (pode sair numa limpeza). A IARA da fase 2 segue copiando a Tabela como áreas no chão. Nome do poder e do evento: iguais por enquanto, a decidir no teste.
  - Testes: SV-1630 a SV-1639 (regras de casas, xadrez e centro; tabela de números; 49 inimigos num 7x7: no 1o pulso só os das 25 casas V são feridos e nenhum fora do tabuleiro; dano da tabela; o 2o pulso inverte e as 24 F são atingidas; tabuleiro preso à grade com o jogador no canto da casa; chefe só com o centro numa casa V; número de dano e piscada; dupla). SV-36 (carta nova mostra "Dano: 7,4") e a tabela dos valores antigos (nível 1 e 10 da Tabela) foram atualizados.
  - **Para conferir jogando:** se o tabuleiro lê bem no chão (o "V" aparece, o contorno fraco não suja a tela) e se as casas acesas batem com quem toma dano; se o tabuleiro de 3x3 casas (96 px) no nível 1 acerta o bastante, ou se vale deixar a Tabela entrar já no 5x5 mais cedo; a Tabela contra o chefe (centro numa casa V) e com o movimento (o pulso sai onde o jogador está, não onde estava); o contraste com o evento Tabela-Verdade; e a dupla (cada um com o seu tabuleiro).
- **Passo 26 (na fila):** no teste de 11/12/2026 o começo ainda pesava. Hoje: a Caixa de entrada solta 24 Chamados em anel (x o multiplicador do ciclo), o Chamado anda a 52 px/s (o jogador, 78) e o Esvaziado tem 33 de vida x a curva do tempo (no ato I, aos 100 s quando ele estreia, já são uns 70, contra 3,7 a 55 de dano do poder inicial). Proposta: (1) Caixa de entrada com 12 Chamados no ato I e +3 por ato (15, 18, 21, 24 no ato V), ainda x o ciclo na Hora Extra, mantendo a brecha de ~55 graus; (2) Chamado a 46 px/s em todos os atos (a Hora Extra continua acelerando como antes, se acelera); (3) Esvaziado com vida base 20 (era 33) e um multiplicador próprio por ato, por cima da curva do tempo: x1,0 no ato I, x1,3 no II, x1,6 no III, x1,8 no IV e x2,0 no V (no V chega a uns 40 base, acima dos 33 de hoje, para não ficar fraco no fim). Medir no bot: abates e dano sofrido na Caixa do ato I, e quantos golpes do poder inicial o Esvaziado aguenta no ato I.
  - **Feito em 11/12/2026:** `sv_rules.c/.h`: `sv_caixa_base_count(act)` (12 + 3 por posição do ato no ciclo), `sv_esvaziado_hp_mult(act)` (1,0 / 1,3 / 1,6 / 1,8 / 2,0 pela posição do ato; o ato VI da Hora Extra volta a x1,0 e o ciclo multiplica por cima, via `sv_enemy_hp_scale`) e as constantes `SV_CHAMADO_SPEED` (46), `SV_ESVAZIADO_BASE_HP` (20), `SV_CAIXA_BASE_COUNT` e `SV_CAIXA_PER_ACT`. `sv_game.c`: a tabela de inimigos usa as constantes, `spawn_enemy_ptr` aplica o multiplicador do Esvaziado e `event_caixa` usa a contagem por ato (ainda x o ciclo, mesma brecha de ~55 graus). Cada Caixa solta 2 anéis: 24, 30, 36, 42 e 48 Chamados do ato I ao V (antes, 48 em todos). SV-338 e SV-185 ajustados e novos SV-1550 a SV-1558.
  - **Medido no bot** (20 sementes, nível 1, Caixa chamada aos 60 s do ato I, 25 s de partida; Esvaziado nascido aos 100 s do ato I): Caixa, abates 29,9 antes e 24,0 depois (agora o anel inteiro cai); dano sofrido 32,0 antes e 0,0 depois. Vida do Esvaziado aos 100 s: 77,0 antes e 46,7 depois. Golpes do poder inicial para derrubá-lo: Estagiário 9 antes e 6 depois, Laura 14 e 9, Vasco 21 e 13.
- **Passo 27 (feito):** no teste de 11/12/2026 a passiva do Prof. Baudel ("Enquanto anda, os poderes recarregam 12% mais rápido") era a mesma do Julio sem a velocidade. Proposta, no tema de Interface Humano-Computador: (1) **Feedback Imediato:** ao levar um golpe, todos os poderes do Baudel disparam na hora (a recarga deles zera), com um anel curto em volta dele e o texto "feedback!"; recarga própria de 8 s, mostrada no HUD como a da Função Pura do Danilo; (2) **Lei de Fitts:** alvos maiores são mais fáceis de acertar, então a área dos poderes dele é 10% maior. Sai o `move_recharge` 0,12 dele (o Julio fica com essa marca). Campos novos no `SvCharacter` (`feedback_every`, `area_mult`) e texto novo na ficha: "Ao levar um golpe, todos os poderes disparam na hora (a cada 8 s). Áreas dos poderes +10%." Medir no bot: DPS do Baudel antes e depois no ato I e no ato V, para ele não passar dos outros.
  - **Feito em 11/12/2026:** `sv_rules.h/.c`: campos novos `feedback_every` (8 s) e `area_mult` (1,10) no `SvCharacter`, ao fim da struct (os inicializadores posicionais dos outros personagens não quebram; `area_mult` 0 vale 1,0, via `sv_character_area_mult`); `sv_feedback_ready`; o Baudel perde o `move_recharge` (o Julio fica com 0,12); texto da ficha trocado. `sv_game.c/.h`: `feedback_every/timer/flash` no `SvPlayer`; `recompute_stats` aplica a área onde o `area_mult` é montado; `feedback_trigger` roda em `sv_hurt_player` só depois do dano real (golpe anulado por invulnerabilidade, cheat, Vera ou Função Pura sai antes) e zera a recarga de todos os poderes, menos a Vera Fischer (é defesa, reiniciá-la seria escudo de graça). Na dupla vale por jogador. `sv_render.c`: anel fino quando pronto, anel que abre e texto "feedback!" ao disparar.
  - **Desvio:** a Função Pura não tem indicador de recarga no HUD (só o aviso ao anular), então o Feedback mostra o anel fino em volta do jogador quando está pronto, no lugar de uma barra.
  - **Medido no bot** (bancada, 6 sementes, 60 s, DPS médio; antes = passiva velha): ato I, Baudel 2,85 antes e 2,91 depois (+2,0%), Estagiário 3,08, Julio 2,56, Prof. Lucas 2,63, Danilo 3,17; ato V, Baudel 1517,9 antes e 1528,0 depois (+0,7%), Estagiário 1245, Julio 1215, Prof. Lucas 1477, Danilo 1232. O bot leva poucos golpes, então o ganho do Feedback quase não aparece; no ato V o Baudel já ficava acima dos outros antes da mudança (3% sobre o Lucas), por causa do Mapa de Calor, não da passiva. Vale conferir jogando, onde se leva mais golpes.
  - Testes SV-1570 a SV-1591 (regras, ficha, disparo, relógio de 8 s, golpe anulado por invulnerabilidade/Vera/Função Pura/cheat, área, Julio, dupla, medição). Suíte ainda não rodada (a pedido: só compila).
- **Passo 28 (feito em 11/12/2026):** pedido do teste de 11/12/2026. (1) **Velocidade do jogador +10%:** `SV_PLAYER_BASE_SPEED` 78 → 86 px/s (vale também para o teto da fúria e para o alcance da Resposta Confiante, que são calculados por ela). (2) **Dano do jogador +12%:** multiplicador base de dano 1,12 para todos os personagens, por cima do bônus de cada um (rever o Chamado de um golpe do passo 18, que só fica mais folgado). (3) **Chip dos fracos 75%** (`SV_WEAK_CHIP_PERCENT` 50 → 75, era 80 antes do passo 9). (4) **Começo do ato I com menos inimigos:** mínimo em tela 10/15/30/50 → 6/10/20/35, teto de vivos 80 → 60, intervalo de 1 s mantido e 0,5 s só a partir de 2:15 (era 2:00). (5) **Notificação mais branda:** hoje ela anda a 80 px/s, mais rápido que o jogador (78), e pesa 30 no ato II; passa a 68 px/s (abaixo dos 86 novos do jogador) e a peso 18 no ato II, 12 no III e 10 na Hora Extra. Medir no bot: XP e nível aos 60 s e na Impressora (meta do passo 6: nível 10) e dano sofrido no ato II.
  - **Feito em 11/12/2026:** `sv_rules.h`: `SV_PLAYER_BASE_SPEED` 86, `SV_PLAYER_DAMAGE_MULT` 1,12 (novo), `SV_WEAK_CHIP_PERCENT` 75 e `SV_START_ENEMY_CAP` 60. `sv_rules.c`: mínimo em tela do ato I 6/10/20/35 (nos mesmos degraus de 10 s, 60 s e 120 s) e intervalo de 0,5 s só a partir de 2:15 (135 s). `sv_game.c`: o dano do jogador é `(0,92 + Banco de Horas + Foco) x bônus do personagem x 1,12` em `recompute_stats` (tudo passa por `dmg_mult`: poderes, Espinhos, dano ao chefe e a ficha); Notificação a 68 px/s e pesos 18 (ato II), 12 (ato III) e 10 (Hora Extra). A velocidade do jogador sai de `SV_PLAYER_BASE_SPEED` em `update_player`, então o teto da fúria dos chefes e o alcance da Resposta Confiante (86 x 2 + 110 + 30 = 312 px) acompanham sozinhos. O guia do jogo não cita esses números. Testes SV-1580 a SV-1588 e ajuste dos antigos (SV-35, 36, 96, 177, 504, 711, 1110 a 1116, 1117, 1122, 1130, 1131, 1140, 1520).
  - **Medido no bot** (5 sementes, bot da suíte, jogador imortal para não truncar a partida, Estagiário / Vasco / Laura; antes -> depois): nível aos 60 s 2,0 / 2,4 / 2,0 -> 2,8 / 3,0 / 3,0; nível ao chegar na Impressora (150 s) 5,2 / 6,0 / 5,4 -> 6,0 / 6,2 / 5,8; pico de vivos no ato I 60,2 / 61,2 / 60,8 -> 45,2 / 45,6 / 47,0; dano sofrido no ato II 131,6 / 5,1 / 91,0 -> 37,4 / 11,2 / 41,8 (o bot foge mal e a variação entre sementes é grande, o Vasco é o que menos apanha nos dois casos). O nível 10 na Impressora da meta do passo 6 continua longe para o bot, que não coleta bem; a meta vale para quem joga.
- **Passo 29 (feito em 11/12/2026):** o Grampeador (poder do Estagiário, o primeiro do jogo) está fraco no começo. Hoje: 10 de dano, recarga 0,70 s no nível 1 até 0,45 s no 10; projéteis e perfuração andavam juntos ({1,1,1,2,2,2,2,3,3,3}), então ele já atravessava um inimigo no nível 4, junto com o segundo grampo. Pedido: (1) recarga ~20% menor: 0,56 s no nível 1 até 0,36 s no 10 (mesma curva x0,8); (2) a perfuração vira uma linha própria: atravessa 1 inimigo a partir do nível 5 (acerta 2) e 2 a partir do nível 8 ({1,1,1,1,2,2,2,3,3,3}); os projéteis continuam {1,1,1,2,2,2,2,3,3,3}. A ficha mostra "Atravessa N" quando passa a atravessar. Medir no bot o DPS do Estagiário no ato I e o nível na Impressora, junto com o passo 28.
  - **Feito em 11/12/2026:** `weapon_defs[W_GRAMPEADOR]` em `sv_game.c`: recarga {0,56; 0,536; 0,504; 0,48; 0,456; 0,424; 0,4; 0,384; 0,376; 0,36} (x0,8) e perfuração {1,1,1,1,2,2,2,3,3,3}; projéteis intactos. No código a perfuração conta quantos inimigos o grampo acerta, então "Atravessa N" é perfuração menos 1: a carta (`sv_choice_lines`) mostra "Atravessa: 1 -> 2" na subida para o nível 8, a do nível 4 para o 5 anuncia "Novo: atravessa 1 inimigo" e o Grampeador no nível 1 não mostra a linha. Espinhos Corporativos não usa a tabela do Grampeador (só a recarga interna `wcd`), então não muda. Testes: SV-35 e a tabela de valores antigos do passo 4 ajustados à recarga nova; novos SV-1590 a SV-1596 (recarga por nível, perfuração 1 no nível 4 e 2 no 5, projéteis inalterados, tiro em jogo e textos das cartas).
  - **Medição (bot que anda em círculo, imortal, sempre a primeira carta, média de 10 sementes, 150 s do ato I; antes = HEAD sem o passo 29):** abates 163,8 antes e 181,0 depois (+10%), dano causado 4,3 por s antes e 5,0 depois (+16%), nível ao fim do ato I 2,9 antes e 2,7 depois. O bot não mira nem busca o XP, então o nível oscila com o acaso das sementes; o número útil é o de dano e abates. Nível na Impressora com jogador de verdade: a conferir no teste com jogadores, junto com o passo 28.
- **Passo 30 (feito em 11/12/2026):** hoje a cura (Marmita do chão) só cai de inimigo forte (nível 3 em diante) com 0,4% no começo a 0,9% no fim da curva, mais 0,1% por nível de Sorte (`sv_heal_drop_chance`, em milésimos); e a moeda de Banco de Horas cai com 4% + posição do ato (0 a 4) + Sorte + bônus do personagem (`sv_coin_drop_chance`). Pedido: aumentar as duas. Proposta: cura de 1,0% a 2,0% ao longo da curva (10 + 10 x progresso, em milésimos; Sorte continua +0,1% por nível); moeda com 7% de base (era 4%), o resto igual. A carta de Marmita e a Marmita do Zito não mudam. Medir no bot: Marmitas e moedas por partida até a IARA, antes e depois.
  - **Feito em 11/12/2026:** `sv_rules.c`: `sv_heal_drop_chance` passa a `10 + 10 x progresso` (1,0% a 2,0%, em milésimos; a Sorte segue +1 por nível). `sv_game.c`: `sv_coin_drop_chance` com base 7 (`7 + posição do ato + Sorte + bônus do personagem`, 7% no ato I e 11% no V). A moeda é sorteada antes da Marmita (um abate solta uma ou outra), então a Marmita rende um pouco menos que o número cru. Testes SV-1595 a SV-1600 e ajuste de SV-176, SV-553 e SV-554; o guia do jogo traz as chances novas.
  - **Medido no bot** (5 sementes, jogador imortal e chefes derrubados por cheat para chegar à IARA aos 750 s, Estagiário / Vasco / Laura; antes -> depois): Marmitas por partida 6,2 / 13,4 / 9,8 -> 10,2 / 40,0 / 20,6; moedas que caem 245 / 366 / 268 -> 271 / 586 / 380 (pegas 255 / 414 / 294 -> 279 / 687 / 356). O bot de cada semente muda de rumo com o sorteio, então os números individuais variam bastante (o Vasco destoa nos dois); a direção é a esperada: Marmitas 1,6x a 3x e moedas +10% a +60%.
  - **Renumeração ao juntar (11/12/2026):** os passos 27 a 30 foram feitos em paralelo e repetiram ids de teste; ficaram SV-1597 e SV-1598 (eram 1590 e 1591 do passo 27), SV-1650 a SV-1658 (eram 1580 a 1588 do passo 28) e SV-1660 a SV-1665 (eram 1595 a 1600 do passo 30). As anotações acima citam os ids antigos.
- **Passo 31 (feito em 11/12/2026):** pedido de 11/12/2026, desfaz parte do passo 11. (1) `SV_BOSS_WINDOW_MULT` 1,0 → 1,5 (dentro da janela o chefe toma 150%; fora continua 25% ou 50% conforme o chefe). (2) A janela passa a durar 10 s em todos os chefes: `SV_BOSS_WINDOW_SECONDS` 3 → 10, `SV_BOSS_WINDOW_SECONDS_RENE` 5 → 10 e o tempo limite da IARA `SV_IARA_WINDOW_SECONDS` 8 → 10 (o teto de 20% da vida por terminal continua, e no par 30%); na Hora Extra a janela continua encurtando 15% por ciclo, agora com piso de 6 s (era 1,5 s). (3) **Recarga da vulnerabilidade:** quando a janela fecha (pelo tempo, pelo teto da IARA ou por qualquer outro motivo), o chefe não pode abrir outra por 10 s (`SV_BOSS_WINDOW_REARM` 10 s). Durante a recarga a mecânica que abre a janela fica visivelmente travada e não conta progresso: o Diego e a Impressora não abrem janela; as casas do Renê ficam apagadas com o quadro mostrando "AGUARDE n s"; os terminais da IARA ficam desligados e sem puzzle (o terminal falso também). A barra do chefe mostra a contagem ("VULNERÁVEL DE NOVO EM n s"). A fúria sem janela do passo 12 (Impressora e Modelo) continua. Rever, depois de medir, se a vida dos chefes precisa subir com 150% x 10 s, e se o Q.E.D. do Renê e os 20% da IARA ainda fazem sentido com a janela longa.
  - **Como ficou:** `sv_boss.c` ganhou `window_rearm` (começa em `close_window`, que o tempo, o teto da IARA e a fúria da Impressora/Modelo usam) e `open_window_for` recusa abrir enquanto ele for maior que 0; a regra pura está em `sv_boss_window_can_open` e `sv_boss_window_rearm_tick` (`sv_rules.c`). Renê: `tiles_step` zera o enchimento e não conta progresso (a sequência já feita fica); IARA: `terminals_update` recolhe o puzzle de todo terminal ligado, o falso também. Interface: casas escuras e "AGUARDE n s" no quadro, terminais apagados com a contagem e sem setas, barra "VULNERÁVEL DE NOVO EM n s" (`sv_boss_window_rearm_left`). Quem está em fúria sem janela (Impressora e Modelo) nunca mostra recarga. Testes: antigos ajustados (janela 10 s, 150%, piso 6 s) e novos SV-1700 a SV-1724 (`test_passo31`); suíte não rodada, só compilada.
  - **Medição (bot do scratchpad, build 1, 2 sementes, sem jogar a mecânica; antes -> depois, em segundos até o chefe cair, teto de 600):** Impressora ciclo 1: natural 18 -> 22, janela sempre aberta 13 -> 9, alternando janela/recarga (antes 3 s abertos e 5 fechados, depois 10 e 10) 14 -> 10,5. Modelo: natural 63 -> 52, aberta 33 -> 21, alternada 37 -> 26. Diego: natural 600+ -> 59 (o bot ainda cai nas janelas das portas), aberta 479 -> 346, alternada 600+ -> 325. Renê e IARA (e todos da Hora Extra, menos a Impressora com a janela sempre aberta, 306 s) não caem em 600 s com esse bot, antes e depois: o bot não joga a prova nem os terminais, então não mede essas lutas. O ganho real depende de quanto da janela o jogador consegue usar; com 10 s abertos a cada 20 s o chefe leva, no máximo, 150% x 10 s de cada 20 s (75% do dano de uma janela sempre aberta de 100%).
  - **A rever depois de jogar:** se a vida dos chefes precisa subir (a janela de 10 s a 150% é bem mais dano que a de 3 s a 100%), se o Q.E.D. do Renê (que reabre a janela durante a janela e a renova) e os 20% da IARA ainda fazem sentido, e se a sequência do Renê que fica pela metade quando a recarga começa deve zerar.
- **Passo 32 (feito em 11/12/2026):** pedido de 11/12/2026, desfaz parte do passo 31: "voltar o dano no boss vulnerável para 100% e diminuir a janela para 5 s e só ocorrendo novamente depois de 20 s". `SV_BOSS_WINDOW_MULT` 1,5 → 1,0 (dentro da janela o chefe toma 100%; fora continua 25% ou 50%); a janela cai de 10 para 5 s em todos os chefes (`SV_BOSS_WINDOW_SECONDS`, `SV_BOSS_WINDOW_SECONDS_RENE` e `SV_IARA_WINDOW_SECONDS` = 5; o teto de 20% da vida por terminal da IARA, 30% no par, continua); a recarga da vulnerabilidade sobe de 10 para 20 s (`SV_BOSS_WINDOW_REARM`). Hora Extra: o corte de 15% por ciclo continua e o piso `SV_BOSS_WINDOW_MIN` cai de 6 para 3 s (ciclos: 5; 4,25; 3,5; depois 3 s). Texto do `guia-do-jogo.md` e comentários ajustados; os testes SV-1700 a SV-1724 e os mais antigos que usavam 10 s, 150%, piso 6 ou recarga 10 foram atualizados para os valores novos, sem enfraquecer. Só compilado; a suíte roda no final. **A rever depois de jogar:** se 100% por 5 s a cada 20 s deixa os chefes longos demais (a janela rende bem menos dano que a do passo 31), e se o Q.E.D. do Renê e os 20% da IARA ainda fazem sentido com a janela curta.
- **Passo 33 (feito em 11/12/2026):** pedido de 11/12/2026: "o corretivo está estranho, quero que seja um rastro contínuo como se tivesse pintando e não em gotas". Cada poça agora guarda o ponto de onde o trecho começa (`SvZone.from`): é o ponto da poça anterior, se ela ainda vive e está a até `SV_CORRETIVO_LIGACAO_MAX` (160 px; um salto maior não vira faixa), senão o próprio ponto. O jogo desenha todos os trechos de uma vez (`draw_corretivo_trail`, em `sv_render.c`): segmentos grossos com pontas redondas em três passadas (borda cinza, branco, fio de brilho), para as emendas não aparecerem; o trecho novo nasce engordando e os mais velhos desbotam nos últimos 0,8 s. O efeito bate com o desenho: dano e lentidão valem a até (raio + raio do inimigo) do segmento, não do círculo (regras puras `sv_ponto_segmento_dist`, `sv_corretivo_atinge` e `sv_corretivo_liga` em `sv_rules`; também vale para o chefe). Como o trecho liga sempre a poça nova à anterior, andar rápido não abre buraco, qualquer que seja a velocidade. Os números (dano, intervalo, lentidão, raio, duração por nível) e o ritmo de poças (a cada intervalo, 14 px de passo, parado só repõe quando a última acaba) não mudaram; o que muda é que a área coberta cresce um pouco, porque a faixa cobre também o espaço entre as poças. Testes SV-1730 a SV-1736. Só compilado; a suíte roda no final. **A rever depois de jogar:** se a faixa parada ou em curva fechada fica muito forte (ela cobre mais área que as poças soltas) e se o visual (branco com borda cinza) lê bem sobre todos os mapas.
- **Passo 34 (feito em 11/12/2026):** pedido de 11/12/2026, com a captura do ato II em 6:08: a tela lotada de Chamados deixava o jogador encurralado. "Diminua o número que eles aparecem, diminua a frequência deles por ato e aumente seus status para serem mais fortes a cada ato, porém em menor quantidade", com "um efeito visual, contorno ou mudança de cor, para identificar chamados mais fortes", e a Notificação mais lenta e com menos dano. O que mudou: (1) **quantidade:** peso do Chamado no fluxo do ato II de 40 para 20 (o espaço vai para a Notificação, de 18 para 22), na Hora Extra de 10 para 4 (Notificação 10 -> 12, Esvaziado 25 -> 27); o grupo de Chamado passa de 1-4 para 1-2 (`SV_CHAMADO_GROUP_MAX`); a Caixa de entrada solta 12, 9, 8, 7 e 6 do ato I ao V (antes 12, 15, 18, 21, 24; `sv_caixa_base_count`), porque agora cada Chamado vale mais. O ato I fica como estava (o começo do passo 18 não mudou). Nos atos III a V o Chamado já não entrava no fluxo, só na Caixa. (2) **força:** regra pura `sv_chamado_tier(ato)`: nível 0 no ato I, 1 no II, 2 no III e 3 do IV em diante e em toda a Hora Extra. Multiplicadores por nível (`sv_chamado_hp_mult`, `_damage_mult`, `_xp_mult`, `_speed_mult`): vida x1,0 / 1,7 / 2,6 / 3,8, dano x1,0 / 1,3 / 1,6 / 2,0, XP x1,0 / 2,0 / 3,0 / 4,0 e velocidade x1,00 / 1,04 / 1,08 / 1,12 (46 px/s no ato I e no máximo 51,5 px/s no nível 3, ainda bem abaixo dos 86 do jogador). A vida sobe menos que o inverso da quantidade (no ato II: metade dos Chamados, 1,7x de vida cada, ou seja, cerca de 85% da vida total a derrubar), e o XP dobra no nível 1 para o XP total dos Chamados não cair. O ato I segue com a vida fixa de 3,5 (um golpe). O nível fica em `SvEnemy.tier`, gravado no nascimento, e só o Chamado usa. (3) **cor:** o Chamado dos níveis 1 a 3 usa uma variante do sprite montada ao carregar (`load_tier_variants` em `sv_assets.c`): o cabeçalho vermelho é recolorido conservando o relevo e a silhueta ganha um contorno de 1 px, sem anti-aliasing (filtro de ponto). Cores: **laranja** (corpo 255,140,30; contorno 255,175,70) no ato II, **roxo** (165,90,235; contorno 205,140,255) no III e **dourado** (255,205,40; contorno 255,235,120) do IV em diante e na Hora Extra. Olhos e sangue ficam vermelhos. O brilho no escuro (a mesma camada que faz os olhos brilharem) usa o contorno do nível e os olhos, então o nível também se lê no escuro e na lanterna, que não foi tocada. Não havia elite ou tint de inimigo antes, então não houve padrão a seguir. (4) **Notificação:** 68 -> 56 px/s (-18%, no meio da faixa de 15% a 20% pedida) e 5 -> 4 de dano (-20%); a de 56 ainda é mais lenta que o jogador (86) e mais rápida que o Chamado (46 a 51), mantendo o papel de "mais rápida e mais frágil". Testes SV-1760 a SV-1774, e os antigos SV-338, SV-1121, SV-1140, SV-1550, SV-1556, SV-1557, SV-1558, SV-1657 e SV-1658 passaram aos números novos. Só compilado; a suíte roda no final. **Medição (bot do scratchpad `p34_conta.c`, bancada, 4 sementes, 20 a 145 s de cada ato, o bot foge do bando e os poderes da build matam; antes -> depois):** Chamados vivos no pico, build média: ato II 130,5 -> 64,2 (-51%), média do ato 76,6 -> 38,1; build fraca: ato II 216,5 -> 105,8 (-51%); build forte: ato II 48,8 -> 29,8 (-39%); ato I igual (43 -> 43), atos III a V sem Chamados vivos (só a Caixa, que o bot elimina antes do pico: 0 -> 0, e 1,8 -> 1,5 no V); Hora Extra (build média): cerca de 130 -> cerca de 31 em cada ato (-77%). O total de inimigos vivos no ato II ficou perto do que era (build média: pico 207 -> 208, build fraca 326 -> 304), porque o espaço dos Chamados passou à Notificação e ao Esvaziado, como pedido; num cenário parado (60 s, ninguém mata) o ato II tem 83 Chamados em 228 vivos, contra cerca de 259 Chamados antes. **A rever depois de jogar:** se a tela do ato II ficou limpa o bastante (o total de inimigos não caiu muito; se ainda cansar, baixar o peso da Notificação ou o fluxo do ato II), se o Chamado de vida x3,8 no ato IV na Caixa incomoda (7 por anel), e se as cores laranja/roxo/dourado se distinguem sobre todos os mapas e no escuro.
- **Passo 35 (feito em 11/12/2026):** o estudo de 11/12 mediu o jogo no bot (bancada, ato isolado com a build de chegada, vida de verdade e a janela do chefe jogada) e as partidas simuladas com a progressão normal: o ato III (Diego) é o gargalo (55% a 67% das mortes dos solos), o Crachá deu 81 das 215 derrotas e a IARA vence em cerca de metade das lutas. A atribuição do dano no bot confirmou: nos atos III a V o Crachá é a maior fonte (cerca de 60% do dano das ondas), depois Auto-resposta, Mini e Esvaziado; o cuspe do Afogado é pequeno. O que mudou: (1) **Mini** 92 -> 76 px/s (abaixo dos 86 do jogador) e 4 -> 3 de dano. (2) **Crachá** 78 -> 70 px/s e 11 -> 9 de dano; o peso no fluxo cai (III 25 -> 22, IV 35 -> 24, V 35 -> 16) e o da Auto-resposta também (III 30 -> 26, IV 35 -> 26, V 35 -> 22), o que passa espaço ao Esvaziado, lento. A Auto-resposta continua soltando 2 Minis. (3) **Afogado:** cuspe a cada 4,5 s (era 3,2), a 105 px/s (era 130) e 6 de dano (era 8); nos últimos 0,8 s do intervalo o Afogado mostra um anel que fecha e uma linha na direção do tiro (`sv_afogado_warn_progress`, desenhado em `sv_render.c`). A Maré solta 5 Afogados (eram 6). Eco e o teto de 6 Afogados não mudaram: o bot não mostrou necessidade. (4) **Densidade:** `sv_act_spawn_mult` faz o ritmo de nascimento dos atos III a V valer 0,85 da curva (igual nos três, para a curva não cair na virada de ato; a Hora Extra fica como estava) e `SV_ACT_DAMAGE_EASING` (0,85) vale para o dano de contato e o cuspe nesses atos (o dano dos chefes e a Hora Extra não mudam). (5) **Diego:** porta das 03:12 com 2 s de aviso (era 1,6) e 16% de dano (era 22%); Acesso Negado com 1,4 s de aviso e preso por 2 s (era 1 s e 3 s); Pelas Costas com 0,7 s de aviso (era 0,4), garras a 250 px/s (280) e 8% (10%). (6) **Renê:** só a Decisão Final cai de 25% para 20%; as casas, a sequência e o tempo parado não mudaram (nas partidas simuladas quem passa do Diego já vence o Renê, então não faltava facilitar). (7) **IARA:** Resposta Confiante 7% (era 10%) e zona falsa 4%/s (6%), Canto inverte no máximo 1 s (1,5), água 2% (3%), Mãos d'Água prendem 0,8 s (1 s) e batem 5% (6%), Onda a 150 px/s (165) e 14% (18%). Os avisos da Resposta, do Canto, da Onda e das Mãos ficaram como estavam (os testes de tempo dependem deles). **A janela, a recarga e o teto de 20% da IARA não foram tocados** (passo 32). Testes SV-1780 a SV-1793 e os antigos SV-03, SV-57, SV-180, SV-282, SV-660 a SV-665, SV-962, SV-993, SV-992, SV-1004, SV-1013, SV-1112, SV-1357, SV-1360 e SV-1707 passaram aos números novos. Só compilado; a suíte roda no final. **Medição (bot de 20 sementes, scratchpad `p35_bancada.c`, teste B: o ato isolado com a build de chegada e o poder do ato; antes -> depois, passou/20):**

  | Ato | Base | Poder que resolve o ato |
  |---|---|---|
  | III (Diego) | 2 -> 14 | Negação 3 -> 17 |
  | IV (Renê) | 0 -> 1 | Vera Fischer 1 -> 17 |
  | V (IARA) | 0 -> 2 | Prompt da IARA 0 -> 2 |

  Com as melhorias permanentes no máximo, o bot passava tudo antes (III 20/20, IV 15/20 e 20/20, V 20/20) e continua passando (20/20 em todos): o jogo já era fácil para quem tem tudo no máximo, e a mudança não piora isso; as lutas do bot duram 15 s (Diego), 41 a 43 s (Renê) e 69 a 76 s (IARA), então uma partida inteira com tudo no máximo passa de 15 minutos (5 x 2:30 de ondas mais as lutas), o que bate com os 19 minutos que o usuário mediu. **Fora da meta:** o ato III ficou acima de 2 a 5 em 12 com a base (14/20) e o ato V com o Prompt da IARA ficou em 2/20 (a meta pedia 7 de 12): o bot não joga os terminais, a escolha da Resposta nem desvia da Onda, e a luta contra a IARA dele é pior que a de uma pessoa (nas partidas simuladas com a progressão normal ela vence em cerca de 50%); por isso não facilitei mais a IARA nem o ato V, para não deixar o fim fácil demais para quem joga bem. **A rever depois de jogar:** se o ato III ficou fácil demais (14/20 com a base no bot) e se o ato V ainda trava antes da IARA.
- **Passo 33b (feito em 11/12/2026):** "branco está estranho": o Corretivo passa a se chamar Marca-texto (carta, ficha, relatório e guia; o id `W_CORRETIVO`, `ZK_CORRETIVO`, o som e os arquivos de sprite mantêm o nome antigo, e o save só guarda números, então nada quebra; o ranking e o `sv_medicao` usam o id). Cor sutil: corpo (205,200,100), borda um tom mais escuro (150,146,62), sem fio de brilho, 80% de opacidade; `prepare_marca_layer` pinta todos os trechos opacos numa camada do tamanho da tela com a câmera do jogo e `draw_corretivo_trail` a desenha com alfa 204, por isso o cruzamento não soma opacidade (prévia em `p33b_previa.png`; ícones recolorizados, `p33b_ic_corretivo.png`). As pontas antigas afinam em vez de ficarem transparentes. Duração `WSTAT_EXTRA` +1 s (2,5..4,0 -> 3,5..5,0): a lentidão e as queimaduras valem enquanto o trecho existe, então ficam mais fortes: 2 queimaduras a mais por trecho (nível 1: 5 -> 7; nível 10: 8 -> 10) e andando há cerca de 9 trechos vivos ao mesmo tempo (eram 6). Dano, intervalo, raio e lentidão não mudaram. Testes: SV-1618, SV-1622, SV-1611, SV-1730 a SV-1736 ajustados onde citam nome ou duração; novos SV-1860 a SV-1865. Só compilado, sem ver a tela rodando: a camada de renderização precisa ser conferida jogando (o jogo desenha com a câmera dentro de `BeginTextureMode`, como a luz já faz).
- **Passo 34b (feito em 11/12/2026):** na captura do ato II o contorno laranja forte aparecia até no escuro. Agora o Chamado forte só tem o cabeçalho tingido (prévia em `p34b_previa.png` do scratchpad: comum, laranja, roxo, dourado), sem contorno e sem brilho próprio (`tier_glow` saiu); no escuro os dois são iguais, só os olhos. Só 25% dos Chamados do ato II em diante nascem fortes (`sv_chamado_spawn_tier`, sorteio com `sv_rand` no nascimento); os outros ficam no nível 0. Média do bando no ato II: vida x1,25 (antes x1,7) e XP x1,5 (antes x2,0); o forte ficou mais forte (vida 1,7/2,6/3,8 -> 2,0/3,0/4,2; XP 2/3/4 -> 3/5/7) para o bando não ficar fraco demais. Medição (bot sem fugir, ato II, 4 sementes, antes -> depois): pico de Chamados 64 -> 83 e média 38 -> 46 (os comuns morrem em um golpe e o fluxo os repõe); dano por causa na bancada do ato II com a Notificação em 1814 -> 2108 e o dano médio ao chefe 119% -> 124%, dentro do ruído de 20 sementes (o sorteio novo muda a sequência aleatória). A quantidade simultânea é tratada no passo 39. Testes: SV-1765 a SV-1767 reescritos, SV-1775 a SV-1778 novos. Só compilado.
- **Passo 36 (feito em 11/12/2026):** remanejamento aprovado em 11/12/2026: cada chefe dos primeiros atos abre um personagem, em vez de partidas e abates soltos. **Tabela final** (a regra nova é `character_rule_now` em `sv_rules.c`):

  | Personagem | Antes | Agora |
  |---|---|---|
  | Laura | 1 chefe | 1 chefe (Impressora) |
  | Julio | 5 partidas | derrotar a Modelo (`best_act >= 3`) |
  | Prof. Guilherme | 10 partidas | derrotar o Diego (`best_act >= 4`) |
  | Anderson | 1000 abates | 3 partidas |
  | Nicollas | ato IV | 5 partidas |
  | Zito | 15 partidas | 500 abates |
  | Prof. Danilo | 3000 abates | 1000 abates |
  | Vasco | 6000 abates | 3000 abates |
  | Prof. Lucas | ato V | vencer a IARA (`wins >= 1`) |
  | JV | vencer a IARA | vencer a IARA (como estava) |
  | Prof. Baudel | Hora Extra (`best_act >= 6`) | Passar do ato VI da Hora Extra (`best_act >= 7`, pedido do usuário) |

  **O ato IV (derrotar o Renê) fica sem personagem novo** (o Anderson, que ia para ele, passou a 3 partidas por pedido do usuário; não há poder novo para ele). **Legado:** a versão do save sobe para 3 (`SV_META_VERSION`). Ao abrir um save de versão menor, `sv_meta_load` calcula uma vez quem as regras ANTIGAS liberariam com os números do save (`sv_legacy_unlocked_mask`) e grava a máscara (um bit por personagem) na chave `liberados_legado`; `sv_character_unlocked` vale `regra nova OU bit do legado` (e os poderes dos personagens, que dependem dele, também). Um save novo nasce com o legado vazio e sem a chave no arquivo. Depois da migração o jogo regrava o arquivo na hora (`survival.c`, que também sobe para a nuvem). Se um executável antigo regravar o arquivo sem a chave (`versao=2`), a carga seguinte repete o cálculo com os mesmos números (que só crescem) e dá a mesma máscara. O arquivo que a nuvem guarda é o mesmo texto do save (`cloud_sync.c` lê e grava o arquivo inteiro sem interpretar as chaves), então a chave sobe e desce junto, sem mudar o código da nuvem. O aviso de conquista não toca de novo: `sv_ach_reset(sv_progress_saved())` já conta o legado, e quem a regra nova abre a mais (por exemplo o Julio de quem já chegou ao ato III) também entra no que o save "já tem" na carga. Atualizados: textos de `unlock_text` (ficha, tela de personagens e conquista leem dali), tabela de desbloqueios do `guia-do-jogo.md` e os testes SV-42, SV-99, SV-739 a SV-747 e os de `versao=2`; novos SV-1800 a SV-1811. **Baudel:** o usuário pediu "passar do ato VI", então a regra nova é `best_act >= 7`: vencer o primeiro chefe da Hora Extra. Quem já tinha o Baudel pela regra antiga (`>= 6`) continua com ele pelo legado. Testes SV-99, SV-739, SV-746, SV-747/747b e SV-1800. Só compilado; a suíte roda no final.
- **Passo 37 (feito em 11/12/2026):** o ato I segue com 2:30 (o começo mais calmo do passo 18); do II em diante o ato tem 2:00 de ondas (`SV_ACT_SECONDS_LATER`, `sv_act_seconds(act)`; na Hora Extra cada ciclo também). Revisado: `sv_act_nominal_start` (0, 150, 270, 390, 510, 630...), `sv_curve_seconds` (a curva de força continua indo de 0 a 600 pelos mesmos pontos 0/180/285/390/495/600, só em menos segundos por ato), o horário dos eventos (`sv_event_trigger_time_for_act`: 60/120 no ato I e 48/96 nos outros, mesma fração; o segundo termina antes do chefe), a calmaria da IARA (`SV_IARA_CALM_SECONDS` 30 -> 24, o mesmo quinto do ato), o salto até o chefe do debug, a pontuação por tempo (2 pontos por segundo: os 120 s a menos por partida valem 240 pontos de um total de milhares, sem ajuste) e o relógio enviado ao ranking (tempo de jogo, sempre >= 110 s por chefe: (150 + 4 x 120) / 5 = 126 s; o SQL de `tools/nuvem/supabase.sql` foi deixado como está, a correção do limite para 110 está na branch `feature/ajustes-remotos`; a regra de 700 s de ondas antes da Hora Extra do mesmo arquivo pede conferência: o mínimo agora é 150 + 4 x 120 = 630 s de ondas mais as lutas). XP: cada chip de inimigo (comum e Chamado, `sv_add_gem` do abate) ganha `SV_CHIP_XP_MULT`, começando em 1,25; o multiplicador remoto de XP não existe nesta branch (está em `ajustes-remotos`) e multiplica por cima. Medição do nível ao surgir cada chefe no simulador de bots (4 bots x 5 réplicas): ver o passo 39, que fecha o conjunto. Testes SV-1820 a SV-1829; ajustados os de tempo (SV-01, SV-193, SV-202, SV-204, SV-260/261, SV-267 a SV-269, SV-279, SV-289, SV-319/320, SV-1385 a SV-1393, SV-1506, SV-1131/1132). Só compilado.
- **Passo 38 (feito em 11/12/2026):** o jogo repete o passo de simulação 1, 2 ou 3 vezes conforme o TEMPO (`survival.c`, `render_run`). Agora `sv_time_scale_factor`: x1 = 1,25 (um passo de 1,25 x dt), x2 = 2 e x3 = 3 (repetições de dt inteiro, como antes). Todo o tempo de jogo passa por `sv_game_update(dt)` (física, recargas, avisos de chefe, relógio, animações do estado do jogo), então acompanha; menus, pausa, áudio e os efeitos puramente visuais de tela (números de dano, pulsos do `GetTime`) seguem o tempo real. A dupla usa o mesmo laço. `sv_medicao` e o ranking recebem tempo de jogo (`sv_run.time`), inalterado como unidade; o relógio do HUD mostra tempo de jogo, então no x1 corre 1,25 s por segundo real (anotado no guia). Efeito colateral: a Impressora, que surge aos 150 s de jogo, chega aos 120 s reais no x1. O `dt` continua limitado a 0,05 s por quadro dentro do jogo. Testes SV-1840 a SV-1845. Só compilado.
- **Passo 39 (feito em 11/12/2026):** "o número de inimigos simultâneo continua muito grande": (1) o teto de vivos vira `sv_enemy_cap(ato)` = 130/140/150/160 do II ao V (era 320 para todos; a Hora Extra usa 130 x o ciclo, 195 no primeiro) e `sv_act_spawn_mult` cai para 0,75 no II, 0,7 do III ao V e 0,8 na Hora Extra; (2) o raio base de coleta (`SV_BASE_MAGNET`) vai de 45 para 60 px (+33%): os upgrades de Ímã (+50% no máximo), a Rede de contatos (+10% por nível) e os personagens multiplicam por cima, e a ficha de atributos mostra o número já calculado, sem texto fixo; (3) a separação ganha folga: corpo a corpo mínimo de 1,5 x a soma dos raios (antes 0,7) e repulsão suave até 2,2 x a soma (antes 0,9 x soma + 6 px), agora para todo inimigo e não só do nível 3 em diante; a fila de Crachás e a parede de Dados (marcados como `wall`) e a Maré (nasce espaçada no anel) ficam como estavam, e a grade espacial de 48 px que já existia mantém o custo linear (vizinhos a até 48 px: 1,5 x 26 = 39 px cabe). Medição com o bot que foge do bando (4 sementes, pico de vivos no ato, antes -> depois): II 208 -> 123, III 234 -> 123, IV 310 -> 156, V 326 -> 165; folga mediana entre vizinhos acima de 1 raio e inimigos sobrepostos de 34 a 57% -> 0% (os atos IV e V ainda têm 40 a 47% dos inimigos a menos de 1 raio de algum vizinho, em volta do jogador). XP: como há bem menos inimigos, o chip subiu de +25% (passo 37) para +50% (`SV_CHIP_XP_MULT` 1,5), escolhido entre 1,25, 1,5 e 1,7 no simulador. **Simulador de bots, exportado do commit 0e55c6b (antes de 34b a 39) e da árvore final, 4 bots x 5 réplicas, nível ao surgir cada chefe (Impressora / Modelo / Diego / Renê / IARA), antes -> depois:** solo dano 6,1 / 17,0 / 28,1 / 39,4 / 52,9 -> 7,6 / 17,0 / 28,7 / 41,9 / 54,8; solo sobrevivência 5,5 / 14,6 / 27,1 / 36,8 / 51,3 -> 6,5 / 15,9 / 26,8 / 38,5 / 52,0; dupla complementar 5,2 / 14,2 / 26,2 / 36,8 / 51,0 -> 6,8 / 14,9 / 26,5 / 36,4 / 50,1; dupla agressiva 5,3 / 15,4 / 26,5 / 36,6 / 49,1 -> 6,8 / 15,5 / 26,2 / 37,2 / 50,1 (o nível ao chegar na Impressora fica acima de hoje, 5,8-6,2 -> 6,5-7,6, e nos outros chefes igual ou ligeiramente acima). **Partidas médias até derrotar a IARA:** solo dano 14,4 -> 8,4; solo sobrevivência 7,6 -> 6,4; dupla complementar 6,0 -> 4,0; dupla agressiva 8,2 -> 5,6 (o Diego deixou de ser o gargalo: solo dano 10,8 -> 4,2 partidas; o passo 35 e a horda menor aliviam o ato III). O que mais mata (soma das 4 bots): Crachá (45 -> 32), Esvaziado (17 -> 24), Auto-resposta (16 -> 14), golpe da IARA (0 -> 7). Atenção: as duplas ficam abaixo de 5 partidas, abaixo da meta de 5 a 6 para solos; o solo sobrevivência e o solo dano ficam acima. Testes SV-1880 a SV-1885; ajustados SV-286 e SV-711. Só compilado; a suíte roda no final.
- **Passo 1 → passo 6 ou 7:** os desbloqueios por melhor tempo (450, 570 e 660 s) ficaram mais fáceis, porque 660 s agora é o ato IV ou V. Trocar por "chegou ao ato N" ou "chefes derrotados". **Feito no passo 6:** `best_act`.

### Fluxo de cada passo

Cada passo passa por três papéis, nesta ordem:

1. **Desenvolvimento:** implementa o passo e compila sem erros nem avisos novos.
2. **Teste:** escreve os testes do passo (casos de borda, dupla, Hora Extra), roda a suíte do sobrevivência e mede.
3. **Auditoria:** confere o passo contra o plano, revisa o código e os testes, e dá o veredito **aprovado** ou **reprovado**.

Se o teste falhar ou a auditoria reprovar, o passo volta para o desenvolvimento com a lista do que corrigir, e o ciclo se repete. Só depois da aprovação o passo vai para commit e PR.

### Compatibilidade com a nova interface (09/12/2026)

Outra branch, `feature/interface-sobrevivencia`, refaz o HUD, a tela de novo nível ("Ficha do funcionário") e o fim da partida ("Relatório do expediente"). O plano dela está em `docs/fds/plano-interface-sobrevivencia.md`. As duas mexem nos mesmos arquivos, então cada passo daqui segue estes acordos:

| Ponto | O que muda aqui | Como a interface deve tratar |
|---|---|---|
| HUD (`draw_hud`, `draw_duo_panel`) | Passo 1 só troca o texto do relógio para tempo total + ato | A interface desenha o layout; lê o ato e o tempo por funções (`sv_act_*`), sem calcular por conta própria |
| Vagas da build | Passo 4: 5 poderes e 5 passivas, nível até 10 | Linha de poderes com 5 + 5 espaços e etiqueta de nível com dois dígitos ("10") |
| Armadura e tetos | Passo 4: armadura em %, redução de dano até 50%, cura até 2% da vida por segundo | A ficha mostra a armadura em % e o valor já com o teto aplicado; os números vêm das mesmas funções que o jogo usa, nunca de conta repetida na tela |
| Cartas do nível máximo | Passo 4: Banco de Horas, pontos de ranking e Marmita (só abaixo de 50% de vida) | A ficha não acende linha para essas cartas; a Marmita pode acender a Vida |
| Chefes | Passo 5: janela de vulnerabilidade, resistência fora dela e fúria após 3 min | A barra do chefe precisa de espaço para mostrar a janela aberta e a fúria |
| Eventos, Eco e Auditor | Passo 2: aviso de 2 s antes de cada evento, 1 s antes do puxão do Eco, Auditor carregando XP | Os avisos (`banner`) não podem ficar atrás da barra de XP nova |
| Dano por arma | Passo 5 aplica a resistência dentro de `sv_damage_boss()` | `weapon_damage` soma o dano depois da resistência, igual ao `damage_dealt`. Quem fizer a mudança de assinatura (`int weapon`) por último ajusta as chamadas da outra branch |
| Quem demitiu o jogador | O passo 0 já grava a causa da morte (`sv_medicao_causa`, `sv_medicao_golpe_inicio` no começo de `sv_hurt_player`) | A interface usa uma só origem do golpe; `sv_hit_source` e a medição devem ler a mesma variável, sem duas contas paralelas |
| Banco de Horas por jogador | Passo 6: moedas por ato concluído | Moeda de ato não é pega no chão: na dupla, vai metade para cada jogador em `stats.coins`, e o total continua em `sv_run.coins` |
| Pontos no relatório | Passo 7: pontos por segundo, por inimigo e por ato, regras da Hora Extra | O relatório lê os pontos de uma função única do ranking, sem refazer a conta |
| Vitória e Hora Extra | Passo 1: vitória = IARA derrotada; o "tudo em dobro" sai; a escolha continuar/encerrar fica | O texto da vitória não fala em dobro; o relatório mostra "Ato N" com N podendo passar de V |

Ordem de entrada na `develop`: a branch que entrar depois faz o rebase e resolve os conflitos seguindo esta tabela.

## Parte 6. Site do ranking e `/iara-admin` (depois do jogo)

Fica para depois de fechar o rebalanceamento. O site atual está no repositório `ByRodrigoVasco/IARA-Ranking-ao-vivo`, na Vercel, lendo do Supabase.

- **Reformular o site** do ranking.
- **`/` (raiz):** ranking geral, com **todas** as partidas de todos os eventos juntas.
- **`/iara-admin`:** área de gestão com usuário e senha.
  - Criar um ranking para cada evento.
  - Gerenciar os rankings: nome, período, abrir e encerrar, mostrar ou esconder.
  - Rankings anteriores continuam salvos; nada é apagado ao criar um novo.
- **Página própria por evento**, por exemplo `/evento/<nome>`, mostrando só o ranking daquele evento quando ele estiver visível.
- **Os rankings de hoje viram um evento arquivado** (por exemplo "Pré-rebalanceamento"), em vez de sumir.

### Em aberto (para quando chegarmos aqui)

- Como o jogo sabe em qual evento a partida entra: escolhido no `/iara-admin` como "evento ativo", ou configurado no exe do evento.
- O login do admin: conta do Supabase Auth ou usuário único. A senha nunca vai para o repositório.
- Se o ranking geral mistura partidas de antes e depois do rebalanceamento, ou só as novas.

## Parte 7. Curva de dificuldade e o roguelike

Objetivo (09/12/2026): nem fácil demais nem difícil demais, mantendo o que é essencial num roguelike.

### Pilares

1. **Morrer faz parte e ensina.** Cada morte deve ter uma causa clara que o jogador entende e pode evitar na próxima.
2. **Cada partida é diferente.** Cartas de nível, eventos do ato e especiais sorteados mudam a partida, não só os números.
3. **A habilidade pesa mais que a progressão permanente.** O Banco de Horas facilita, mas não substitui saber jogar.
4. **Escolhas com risco e recompensa.** Caçar o Auditor, entrar na janela do chefe, seguir na Hora Extra.

### Curva alvo (decidido em 09/12/2026)

| Momento | Jogador novo | Jogador experiente |
|---|---|---|
| Partidas 1 a 5 | Morre no ato I ou II | — |
| Partidas 3 a 7 | Chega ao Diego (ato III) | — |
| Partidas 7 a 10 | Primeira vitória | Vence com frequência |
| Hora Extra | Morre no 1º ciclo | Chega ao 2º ou 3º ciclo, e um dia todos caem |

O save Vasco é um save de testes: a maior parte das 29 partidas foi teste, então ele não mede quantas partidas um jogador leva até vencer. O que ele mostra é o fim de partida: depois do 3º chefe a tensão some, e com a build completa o jogador fica imortal (veja abaixo). A curva alvo será conferida com a medição do passo 0 e com testes de jogadores novos.

### O que hoje deixa o fim fácil (no código)

- **Bola de neve de níveis:** na partida de teste o save Vasco chegou ao nível 150. O Auditor dava nível pronto, e a curva de XP (`sv_xp_to_next`) cresce devagar demais para os atos finais.
- **Armadura:** é subtração fixa com piso de 40% do golpe (`sv_game.c`). Com Banco de Horas, a passiva Crachá e o bônus de personagem, os inimigos fracos passam a tirar quase nada.
- **Progressão permanente no máximo:** +80% de vida, dano de 0,92 para 1,42, +24% de velocidade, -32% de recarga. Somado à build da partida, atropela os chefes, que hoje só têm vida.
- **Força dos inimigos pelo relógio:** vida `1 + t/90` e dano até +80% em 10 min, sem relação com o quanto o jogador já cresceu.

### Build completa: o jogador fica imortal

Relato da partida de vitória do save Vasco (09/12/2026): com todos os poderes e passivas no máximo, nada mais matava o jogador. Ele quase não tomava dano (redução de dano por golpe) e se curava o tempo todo (vida por segundo e a cura do Colega de Plantão). Conferido no código:

- **Todo o pacote cabe numa partida.** São 6 poderes e 6 passivas, cada um até o nível 5. Por volta do nível 60 está tudo no máximo; o save chegou ao 150, e daí em diante as cartas viram marmita (40% da vida).
- **Redução fixa de dano.** Armadura do Banco de Horas (até 5) + passiva Crachá (até 5) + bônus de personagem, subtraídos de cada golpe, com piso de 40%. Os golpes comuns caem para o piso.
- **Teto de dano recebido.** Depois de cada golpe o jogador fica 0,45 s invulnerável. Mesmo cercado, ele toma no máximo um golpe a cada 0,45 s.
- **Cura somada.** Marmita Térmica dá até 2 de vida por segundo, o Colega de Plantão cura até 4 a cada 6 s, alguns personagens curam por abate, e ainda há marmitas no chão. Com o teto acima, a cura passa o dano.
- **Vera Fischer dá imunidade quase sem fim.** Ao levar um golpe ela dá 1,3 s de imunidade e volta a ficar pronta em 1,9 s × recarga. Com o Banco de Horas e o Café no máximo, a recarga cai para cerca de 0,9 s, menos que a imunidade: cada golpe renova a imunidade antes de ela acabar. Isso é quase um bug.
- **Os chefes não acompanham.** O golpe de chefe é percentual da vida base (100), não da vida máxima, então quem tem 180 de vida sente cada golpe pela metade.

Provavelmente há outras combinações desequilibradas. A ideia é revisar todas, não só essas.

### Revisão de todos os poderes e passivas (proposta)

1. **Classificar cada poder e passiva** num papel: dano, sobrevivência, controle ou utilidade.
2. **Dar um orçamento à sobrevivência:**
   - Redução de dano somada (armadura, Crachá, personagem) **em percentual e com teto**, por exemplo 50%.
   - **Teto de cura por segundo** somando todas as fontes, proporcional à vida máxima.
   - **Imunidade nunca maior que a própria recarga** (Vera Fischer e parecidos), com recarga mínima.
3. **Os inimigos sempre escalam e o jogador não.** O dano dos inimigos sobe por ato e por ciclo da Hora Extra, e o da build tem teto. Assim, na Hora Extra, todo mundo acaba caindo, como decidido na curva alvo.
4. **Golpe de chefe percentual da vida máxima**, mantendo o teto por golpe.
5. **Testar cada combinação suspeita na bancada do modo debug** (passo 0), com build pronta, e anotar o resultado aqui.

### Alavancas propostas

- **Força pelo ato** (Parte 3) e **chefes com resistência e janela** (Parte 1): a build forte não resolve sozinha.
- **Nível alvo por chefe:** algo como nível 10 na Impressora, 20 na Modelo, 30 no Diego, 40 no Renê e 50 na IARA, ajustando a curva de XP para chegar perto disso.
- **Armadura em percentual** em vez de subtração fixa, com teto (por exemplo, no máximo 50% de redução).
- **Recalibrar o Banco de Horas** (decidido): veja a seção própria.

### Ritmo de níveis (decidido em 09/12/2026)

- **Em média 10 níveis por ato**, para mais ou para menos conforme o jogador. Com cerca de 3,5 a 4,5 min por ato (2:30 de ondas e 1 a 2 min de luta), dá um nível a cada 20 a 27 s.
- Nível alvo de referência: 10 na Impressora, 20 na Modelo, 30 no Diego, 40 no Renê e 50 na IARA.

### Quando tudo chega ao nível máximo (decidido em 09/12/2026)

Hoje, sem carta nova, o jogo oferece só a **Marmita** (recupera 40% da vida). Isso alimenta a imortalidade: quanto mais forte o jogador, mais ele se cura.

Com 5 + 5 até o nível 10 (100 escolhas), isso só acontece fundo na Hora Extra. As cartas depois disso não dão sobrevivência:

- **Banco de Horas:** moedas para a progressão permanente.
- **Pontos:** um bônus direto no ranking, maior a cada ciclo da Hora Extra.
- **Marmita só com a vida abaixo de 50%,** e curando menos (por exemplo 20%).

Assim, o nível continua sendo uma recompensa, mas não deixa o jogador mais difícil de matar enquanto os inimigos seguem escalando.

### Banco de Horas: recalibrar (decidido em 09/12/2026)

Hoje (`sv_rules.c` e `sv_game.c`):

| Upgrade | Níveis | Efeito no máximo | Custo total |
|---|---|---|---|
| Vida | 8 | +80 de vida | 1.258 |
| Dano | 10 | dano de 0,92 para 1,42 (+54%) | 2.937 |
| Velocidade | 6 | +24% | 904 |
| Recarga | 8 | -32% | 2.203 |
| Área | 6 | +30% | 904 |
| Ímã | 5 | +75% de alcance | 385 |
| XP | 8 | +40% | 1.887 |
| Armadura | 5 | -5 por golpe | 1.032 |
| Recomeço | 1 | uma volta por partida | 400 |
| **Total** | | | **11.910** |

O custo cresce devagar (`base × (1 + 0,55 × nível)^1,25`) e o ganho é igual em todo nível, então os últimos níveis dão o mesmo poder que os primeiros.

Proposta:

- **Primeiros níveis baratos e fortes, últimos caros e pequenos.** O jogador novo sente a diferença logo (meta de vencer em 7 a 10 partidas), e quem já tem quase tudo ganha pouco poder a mais.
- **Teto de poder menor**, combinando com os tetos da build: por exemplo dano até +30%, vida até +50, recarga até -20%.
- **Armadura em percentual**, somando com a passiva Crachá dentro do teto de 50% de redução.
- **XP pelo nível alvo por chefe**, para o upgrade de XP não furar a curva.
- **Moedas por partida ligadas aos atos**: como o tempo não tem mais teto, o bônus vem por ato concluído, não por segundo.
- **Saves existentes (decidido em 09/12/2026, reembolso total):** na primeira abertura da versão nova, os upgrades comprados são desfeitos e **todo o Banco de Horas gasto volta** para o jogador comprar de novo nos valores novos. Vale também para os saves na nuvem.

### Vagas e níveis da build (decidido em 09/12/2026)

- **5 poderes e 5 passivas** (hoje são 6 de cada), e **cada um vai até o nível 10** (hoje é 5).
- **O poder no nível máximo continua o mesmo de hoje.** Os ganhos de cada nível ficam menores e mais frequentes: o caminho do nível 1 ao 10 passa pelos mesmos valores de hoje, com degraus intermediários.
- Motivo: o jogador recebe uma recompensa com mais frequência e o jogo não fica longos trechos sem novidade.
- Conta: com 5 poderes e 5 passivas até o 10, a build completa leva 100 escolhas (hoje são 60, com 6 + 6 até o 5). Com o nível alvo de 50 na IARA, o jogador chega ao fim com cerca de metade da build, e a Hora Extra é onde ela se completa.
- No código: as tabelas de cada poder (`weapon_defs` em `sv_game.c`) e das passivas passam de 5 para 10 valores, e `SV_WEAPON_MAX_LEVEL`, `SV_PASSIVE_MAX_LEVEL`, `SV_MAX_WEAPONS` e `SV_MAX_PASSIVES` mudam.

### Como saber se acertamos

Medir em vez de chutar:

- **Registro por partida:** tempo de cada ato, nível ao chegar em cada chefe, vida perdida e tempo de luta em cada chefe, e o que matou o jogador.
- **Bancada no modo debug:** começar em qualquer ato com uma build pronta (fraca, média ou forte), para testar cada chefe sem jogar a partida inteira.
- **Metas:** luta de chefe entre 1 e 2 min com build média jogando a mecânica; build forte que ignora a mecânica deve levar mais tempo que isso.
- **Testes com a equipe e o professor Lucas**, comparando o registro com a curva alvo.

### Decidido ao fechar a Parte 7 (09/12/2026)

- **Armadura em percentual:** cada nível reduz uma porcentagem do golpe, em vez de subtrair um valor fixo.
- **Tetos de sobrevivência:**
  - Redução de dano somada (armadura, Crachá e personagem): **no máximo 50%**.
  - Cura somada de todas as fontes: **no máximo 2% da vida máxima por segundo**.
  - **Vera Fischer:** a imunidade nunca dura mais que a recarga dela.
- **Os valores novos do Banco de Horas** saem da medição do passo 0.

### Passo 6: registro da curva, do Banco de Horas, das moedas e do reembolso (09/12/2026)

**Curva de XP.** `sv_xp_to_next(n) = 8 + 10 n + n²/4` (antes `4 + 5 n + n²/4`). A conta foi feita com as ondas atuais, sem janela (modelo do passo 6, a conferir com o registro do passo 0): taxa de nascimento por ato (`2 + 0,4 m + 0,04 m²`, com `m` o tempo da curva em minutos), mistura da tabela do ato, grupos de 1 a 4 Chamados, XP do chip = 2 x XP do inimigo (80% de chance nos de nível 1 e 2), 85% de abates, XP base 1,0, eventos (2 por ato, sorteados da máscara do ato), especiais (Afogado, Eco, Auditor só com o bônus de 50% sobre o que recolheu), fluxo a 25% durante 90 s de luta e o chip do chefe (40, 80, 120, 160, 200).

| Ato | XP que entra | XP acumulado | Nível (curva nova) | Nível (curva antiga) |
|---|---|---|---|---|
| I | 690 | 690 | 10 | 13 |
| II | 1.430 | 2.120 | 18 | 22 |
| III | 4.843 | 6.962 | 30 | 36 |
| IV | 7.301 | 14.263 | 41 | 47 |
| V | 9.255 | 23.518 | 50 | 57 |

O ato II fica 2 níveis abaixo do alvo porque a mistura do ato (Chamados e Notificações) rende pouco XP; a curva é lisa de propósito (o jogador sente cada nível igual). Os ritmos dos atos III a V dão de 17 a 27 s por nível. O XP acumulado por nível é `sv_xp_total_for_level` (10: 592, 20: 2.667, 30: 6.717, 40: 13.242, 50: 22.742). Quem tem a Colinha (até +50% no nível 10) ou o upgrade de XP chega antes; o Auditor não dá mais nível. Na dupla cada jogador recebe 0,8x o ritmo do solo (sem mudança). O nível 15 (Nova Conversa) chega no meio do ato II e continua sendo o desbloqueio mais fácil.

**Banco de Horas.** O efeito de cada nível vem de uma tabela (`sv_upgrade_effect`), com ganhos que diminuem; o custo é `base x (1 + 0,9 n)^1,5` (antes `base x (1 + 0,55 n)^1,25`).

| Upgrade | Antes: níveis / efeito máximo / custo total | Depois: níveis / efeitos por nível / efeito máximo / custo total |
|---|---|---|
| Vida | 8 / +80 / 1.258 | 6 / +14, +26, +36, +43, +48, +50 / +50 / 761 |
| Dano | 10 / 0,92 para 1,42 (+54%) / 2.937 | 7 / +0,06, 0,11, 0,155, 0,195, 0,23, 0,26, 0,28 / +30% / 1.356 |
| Velocidade | 6 / +24% / 904 | 5 / +5, 9, 12, 14, 16% / +16% / 504 |
| Recarga | 8 / -32% / 2.203 | 6 / -5, 9, 12, 15, 18, 20% / -20% / 952 |
| Área | 6 / +30% / 904 | 5 / +6, 11, 15, 18, 20% / +20% / 504 |
| Ímã | 5 / +75% / 385 | 4 / +20, 35, 45, 50% / +50% / 230 |
| XP | 8 / +40% / 1.887 | 5 / +6, 11, 15, 18, 20% / +20% / 630 |
| Armadura | 5 / -5 (hoje 3% por nível, 15%) / 1.032 | 4 / 4, 7, 10, 12% do golpe / 12% / 461 |
| Recomeço | 1 / 400 | 1 / 300 |
| **Total** | **11.910** | **5.698** |

O primeiro nível custa de 15 a 30 moedas (Recomeço, 300). A armadura do Banco (12%) soma com o Crachá (20%) e o personagem (até 8%) dentro do teto de 50%. Valores conservadores: a medição do passo 0 ajusta. O custo total caiu para menos da metade, mas a renda por partida também mudou (veja abaixo).

**Moedas.** O tempo de partida e os "30 por chefe" saem. Quando o chefe do ato cai, a partida recebe (`sv_act_coin_reward`): ato I 20, II 30, III 45, IV 60, V 80 (235 no ciclo); na Hora Extra a tabela se repete vezes o multiplicador do ciclo (ato VI = 30, VII = 45...). Isso vai direto para `sv_run.coins` junto com as moedas do chão, uma única vez (na dupla o total fica em `sv_run.coins`; ainda não existe campo de moeda por jogador). A vitória sobre a IARA soma `SV_WIN_COINS` (300) no fim, e o multiplicador de moeda do personagem (Zito) vale sobre tudo.

**Reembolso total.** O save ganha a chave `versao=2`. Sem a chave o arquivo é o antigo: ao carregar, `sv_meta_load` soma ao saldo o que cada upgrade custou nos preços antigos (`sv_upgrade_legacy_spent`), zera os upgrades e marca `sv_meta.refunded`; `survival.c` regrava o arquivo na hora (já com `versao=2`) e mostra o aviso uma vez ao entrar no modo. A nuvem guarda o mesmo texto do arquivo, então não muda nada nela (nem no `supabase.sql`): um save antigo que volte da nuvem é migrado uma única vez ao ser carregado, e o resultado vale exatamente o que aquele texto tinha (saldo mais o que gastou), sem somar com o local. A riqueza (moedas mais o custo dos upgrades) é conservada em qualquer ordem, então não há reembolso duplo. A cópia `.bak` também é migrada. O saldo é cortado em 2 bilhões. O melhor tempo antigo vira ato alcançado (450, 570 e 660 s viram os atos IV, V e VI) para ninguém perder personagem já liberado.

**Desbloqueios.** `SvProgress` e o save ganham `best_act` (maior ato alcançado em uma partida, de 1 a 6). Nicollas (era 450 s): ato IV, ou seja, derrotar o Diego. Prof. Lucas (era 570 s): ato V, derrotar o Renê. Prof. Baudel (era 660 s, depois da IARA): ato VI, continuar na Hora Extra. A conta do ato é `act_number + 1`: o ato novo abre quando o chefe do anterior cai. Os desbloqueios dos poderes (nível 15, 900 abates, 4 chefes) não mudam.

### Passo 7: registro da pontuação, do ranking e da nuvem (09/12/2026)

**Fórmula única** (`sv_score_total` em `sv_rules.c`, sem Raylib): 2 pontos por segundo vivo; abate = 5 x o nível do inimigo (`enemy_levels`); ato concluído = número do ato x 1.000 (a soma dos atos concluídos é `1.000 x n(n+1)/2`: atos I a V dão 15.000); mais os pontos das cartas do nível máximo (`sv_run.bonus_points`). Na Hora Extra (a partir do ato VI, `SV_OVERTIME_FIRST_ACT = 5`) o abate vale o dobro e o segundo vale 5. Sem bônus de vitória. O exemplo do plano dá 47.400.

**Acumuladores por partida** (`SvRun`): `score_kills[5]` e `score_extra_kills[5]` (abates por nível, fora e dentro da Hora Extra, contados em `kill_enemy`, sem os clones falsos da Alucinação, que contam em `kills` mas não valem pontos), `extra_time` (segundos vividos com `act_number >= 5`), `bosses_defeated` (atos concluídos) e `bonus_points`. `sv_run_score_input()` monta o `SvScoreInput` e `sv_run_score()` devolve a pontuação: o relatório, o ranking local e o envio à nuvem leem os dois, sem refazer a conta. O antigo `kills_at_overtime` saiu; `sv_overtime_kills()` agora soma `score_extra_kills`.

**Desempate** (`sv_score_better`): mais pontos; no empate, mais atos concluídos; depois, menos tempo; por fim, quem chegou primeiro. O servidor usa a mesma ordem (`pontos desc, chefes desc, segundos asc, registrado_em asc`).

**Ranking local** (`sv_ranking.c`): cada linha do arquivo ganha `regras`, os abates por nível (5 + 5), os segundos da Hora Extra e os pontos de carta, depois dos 9 campos antigos. A pontuação continua calculada na leitura, não gravada. Linhas sem o campo `regras` (arquivo antigo) ou de outra versão não entram na tabela: ficam em um arquivo de linhas arquivadas (até 400), regravadas como vieram a cada `sv_ranking_save`. `sv_ranking_find` e as consultas só enxergam a versão atual, então um jogador com o mesmo nome nas duas versões não conflita. Apagar o save tira só o registro atual. O ranking da dupla usa o mesmo formato, em outro arquivo, e a mesma fórmula com os abates da dupla (`sv_run` é compartilhado). Um exe antigo que abrir o arquivo novo lê as linhas pelos 9 primeiros campos e as trata como suas, e ao gravar apaga os campos novos: não misturar executáveis.

**Nuvem** (`tools/nuvem/supabase.sql`): `iara_ranking` ganha `regras`, `segundos_extra`, `bonus`, `abates_nivel` e `abates_extra_nivel`; a chave primária passa a ser `(tipo, nome_chave, regras)` (migração idempotente em um bloco `do`); as linhas que já existem ficam com `regras = 1`. `iara_regras_atual()` devolve 2. `iara_pontos` recebe os segundos, os segundos da Hora Extra, os dois vetores de abates, os atos e o bônus. `iara_registrar_partida` ganhou `p_regras`, `p_segundos_extra`, `p_abates_nivel`, `p_abates_extra_nivel` e `p_bonus` (o `p_abates` saiu: o total vem dos vetores). O servidor recalcula os pontos e recusa (posição 0): regras que não sejam as atuais, segundos acima de 14.400 ou fora do total, atos acima de 120 ou mais que os segundos permitem (140 s por ato), vetores sem 5 posições ou negativos, abates acima de 60 por segundo (normais e da Hora Extra à parte), Hora Extra sem os 5 atos concluídos, pontos de carta que não sejam múltiplos de 100 ou passem de `100 x ciclo x cartas possíveis` (solo: nível - 1, no máximo 1 a cada 2 s; dupla: 1 a cada 2 s, porque o nível enviado é de um jogador só). `iara_ler_ranking` devolve só `regras = 2` e ganhou as colunas `regras` e `segundos_extra`. Apagar o save na nuvem remove só o registro das regras atuais; o arquivado fica no banco.

**Rankings antigos:** ficam guardados (localmente nas linhas arquivadas, na nuvem com `regras = 1`) e nenhuma consulta do jogo os mostra. A Parte 6 os transforma em "evento arquivado" no site; o site não faz parte deste passo.

**Rodar o SQL (ação do usuário, antes de distribuir o exe novo):** abrir o SQL Editor do Supabase, colar o `tools/nuvem/supabase.sql` inteiro e executar (é idempotente). Depois conferir com a consulta de teste do `tools/nuvem/LEIA-ME.md`. Enquanto o SQL novo não rodar, as partidas do exe novo esperam na fila (HTTP 404), e um exe antigo (v1.1.0) não registra mais partidas depois do SQL novo. Partidas que estavam na fila de um exe antigo sobem com `regras = 0` e são recusadas.

**Interface:** o relatório do fim da partida mostra `sv_run_score()`. A tabela do ranking da nuvem mostra os pontos calculados pelo servidor. A nova interface (`feature/interface-sobrevivencia`) deve ler os pontos de `sv_run_score()`.

## Parte 8. Rework do Renê e da IARA (aprovado em 10/12/2026)

Proposta de 09/12/2026 para fechar o pendente da Parte 1. Segue a regra comum dos outros chefes: fora da janela o chefe toma **25%** do dano, dentro dela **150%**, janela de cerca de **3 s**, fúria depois de **3 min** de luta e golpes em porcentagem da vida máxima.

### Como estão hoje (`sv_boss.c`)

| Chefe | Golpes | O problema |
|---|---|---|
| Renê (ato IV) | Decisão Final (martelo no jogador), Premissa H (sombra), Premissa D → C (corrente em linha), Premissa D (contrato que persegue). Não sai da cadeira. 3 escudos que caem a cada 25% de vida e liberam golpes | Os escudos caem só por dano. Como ele não se mexe, basta ficar longe e atirar |
| IARA (ato V) | Resposta Confiante (zona que parece segura e machuca), Canto (anel com vão que inverte os controles), Onda (parede de rostos com vão), Mãos d'Água (prende o jogador) | Bons golpes, mas nada que o jogador faça abre a guarda. É o chefe de maior vida e vira só esponja |

### Renê: "A Prova"

O professor de lógica aplica uma prova. Ele continua na cadeira, que é a identidade dele, mas a arena passa a ter **placas de premissa** que obrigam o jogador a se mexer.

- **Placas de premissa:** 3 placas surgem em pontos da arena, cada uma com um rótulo (P, P → Q e Q). Um quadro acima do Renê mostra a ordem do raciocínio: "P. Se P então Q. Logo, Q."
- **O que abre a janela:** acertar as placas na ordem certa (modus ponens). Cada placa acertada acende. Fechar a cadeia dá **"Q.E.D."**: um escudo cai e o Renê fica exposto por 3 s.
- **Erro:** acertar fora da ordem é uma **falácia**. As placas se apagam, trocam de lugar e o Renê responde com a Decisão Final no jogador.
- **Escudos:** continuam 3, mas só caem pela prova, não pelo dano. Sem escudo, a última prova vale a vitória: cada Q.E.D. abre a janela de novo.
- **Golpes revistos:**
  - **Decisão Final:** o martelo continua, com aviso de 2 s. É a punição da falácia e o golpe mais forte (cerca de 25% da vida máxima).
  - **Tabela-Verdade:** o chão vira uma grade de casas V e F, que se invertem a cada 2 s. As F machucam. Substitui a Sombra.
  - **Corrente (D → C):** continua. Agora ela liga duas placas e fecha o caminho entre elas por alguns segundos.
  - **Contrato:** continua perseguindo. Se o jogador fizer o contrato bater numa placa errada, ela se apaga sem punir (contra-jogada).
- **Fúria, "Prova Final":** as placas trocam de lugar a cada 5 s, o quadro mostra a cadeia **embaralhada** (o jogador precisa montar a ordem) e a cadeira passa a deslizar devagar atrás do jogador.
- **Dupla:** uma das placas vira **conjunção (P ∧ Q)**: duas placas precisam ser acertadas com menos de 1 s de diferença. Na solo dá para fazer com poderes de área; na dupla, cada jogador cuida de uma.
- **Hora Extra:** a cada ciclo entra mais uma premissa (silogismo de 4 placas no ciclo 2, de 5 no ciclo 3) e a janela encurta, até o mínimo de 1,5 s.

### IARA: "Desligar a IARA"

O chefe final é a IA que assombra o jogador e a Iara das águas. A luta tem **3 fases por vida** e o jogador vence **desligando-a**, o que casa com o título da vitória ("A IARA FOI DESLIGADA").

- **O que abre a janela: terminais.** Surgem 3 terminais na arena. O jogador fica **2 s parado em cima de um terminal** para desconectá-lo; levar golpe interrompe. Cada terminal desconectado faz a IARA **travar por 3 s** (janela). Os terminais voltam depois de 20 s.
- **Fase 1, "Assistente" (100% a 66%):** golpes de hoje, um pouco mais lentos. É onde o jogador aprende os terminais.
  - **Resposta Confiante revista:** surgem **duas** zonas, uma segura de verdade e uma falsa. A falsa tem uma falha visual sutil (pisca, borda quebrada). Ler a pista é a mecânica.
- **Fase 2, "Treinamento" (66% a 33%):** a IARA **imita o poder que mais causou dano** ao longo da partida e o usa contra o jogador. Usa o dano por poder que a nova interface já vai guardar (`weapon_damage`). Força o jogador a lidar com a própria build.
- **Fase 3, "Maré" (33% a 0%):** a arena **inunda aos poucos** a partir das bordas e a área seca encolhe. Desconectar um terminal também **baixa a maré**. O Canto (controles invertidos) e as Mãos d'Água ficam mais frequentes.
- **Golpes revistos:**
  - **Canto:** o anel com vão continua, mas a inversão dos controles passa a ter um aviso visual de 1 s e dura 1,5 s no máximo.
  - **Onda:** continua. Em fase 3 vem em pares cruzados.
  - **Mãos d'Água:** continuam, com aviso de 0,8 s. Na dupla, o parceiro pode soltar quem foi preso encostando nele.
- **Fúria, "Alucinação Total":** surgem **2 cópias** da IARA que repetem os golpes dela. Só a verdadeira toma dano e tem **reflexo na água**; as cópias não. Os terminais religam em 10 s.
- **Dupla:** um jogador desconecta o terminal enquanto o outro protege. Dois terminais desconectados ao mesmo tempo dão uma janela maior (4,5 s).
- **Hora Extra:** a cada ciclo, mais um terminal precisa ser desconectado para abrir a janela (2 juntos no ciclo 2) e a janela encurta, até o mínimo de 1,5 s. A IARA repetida já começa na fase 2.

### O que muda no código e nos recursos

- **Código:** placas e terminais são objetos novos do chefe (como os `hazards`), com posição, estado e colisão com os tiros. A fase da IARA é guardada no `SvBoss`. Tudo passa pela mesma regra de resistência e janela do passo 5.
- **Interface:** expor por função a fase da IARA, as placas (rótulo e estado) e os terminais (progresso), para a nova barra do chefe mostrar.
- **Artes novas:** placa de premissa (3 estados: apagada, acesa, errada), quadro da prova, casas V/F, terminal (ligado e desconectado), água da maré, reflexo da IARA. Os sons atuais servem, com 2 novos: acerto de premissa e terminal desconectado.

### Decisões (aprovadas em 10/12/2026: valem as propostas da tabela)

| # | Pergunta | Proposta |
|---|---|---|
| 1 | O Renê continua sem sair da cadeira, só deslizando na fúria? | Sim |
| 2 | A IARA copia o poder mais usado na fase 2, ou isso fica pesado demais de fazer agora? | Copiar só o padrão de disparo, com o visual dela |
| 3 | Os terminais pedem 2 s parado. Ou basta passar por cima? | 2 s parado, interrompido por golpe |
| 4 | A maré da fase 3 tira vida ou só deixa lento? | Deixa lento (50%) e machuca de leve a cada 2 s |
| 5 | As artes novas: gerar no estilo atual ou a equipe desenha? | Gerar no estilo atual |

Ordem: passo 8a (Renê) e depois passo 8b (IARA), cada um com dev, testes e auditoria, no mesmo PR #153.

### Passo 8a: registro do Renê "A Prova" (10/12/2026)

**Regras puras** (`sv_rules.c`, sem Raylib): o Renê passa a ter janela e resistência cheia (25% fora, 150% dentro, como o Diego); `sv_prova_chain_length` (3 premissas no ciclo 1, 4 no 2, 5 do 3 em diante), `sv_prova_label` (P, P -> Q, Q -> R, ... e a conclusão), `sv_prova_conjunction_ok` (menos de 1 s de diferença) e `sv_truth_cell_true` (xadrez de V e F; toda casa F tem uma V ao lado). Constantes `SV_PROVA_*` e `SV_TRUTH_*` em `sv_rules.h`.

**Placas** (`sv_boss.c`, tipo `SvPlate` em `sv_game.h`, guardadas no `SvBoss`): cada placa tem posição, ordem na cadeia e estado (apagada, acesa, errada). O quadro acima do Renê mostra a cadeia. Quem causa dano ao chefe também acende placas: tiros (atravessam e não gastam o furo), áreas de efeito (círculo e retângulo), Post-its (o aro, no mesmo ritmo do dano), Não Perturbe, Tabela e golpe dos Colegas. Fica de fora o Modus Ponens (raio instantâneo entre alvos, só inimigos e o chefe); o Aviso Prévio acende as placas que atravessa, como os outros tiros. Acertos: `sv_boss_hit_plates_circle/ring/box/strip` (chamadas em `sv_game.c`). Cada placa ignora o mesmo golpe por 0,25 s.

- **Em ordem:** cada placa acesa na ordem da cadeia. A última dá "Q.E.D.": cai um escudo, abre a janela (3 s no ciclo 1, `sv_boss_window_seconds`) e as placas apagam e nascem de novo em outros lugares depois de 2,2 s. Sem escudo, cada Q.E.D. reabre a janela.
- **Fora de ordem (falácia):** as placas se apagam, a errada pisca vermelha, a cadeia volta ao começo e a Decisão Final (aviso de 2 s, 25% da vida máxima, antes ~30%) cai no jogador; 1 s depois as placas nascem em lugares novos.
- **Escudos** só caem pela prova (saiu a regra de cair a cada 25% de vida). Com escudo, a Decisão Final só vem da falácia; sem escudo ou na fúria ela volta a sair sozinha. Tabela-Verdade, Corrente e Contrato saem sempre (antes, cada escudo liberava um golpe).
- **Onde nascem:** dentro da arena (80 px das bordas), fora de objetos (`sv_map_point_blocked` com 40 px de folga e célula livre do mapa de caminho), entre 130 e 330 px da cadeira, a pelo menos 150 px de qualquer jogador e 130 px entre si. Se o sorteio falha, a exigência afrouxa e por fim varre um anel em volta do chefe. Ficam perto do Renê de propósito: os tiros vão nele, então o jogador precisa se alinhar com a placa (ficar atrás dela) ou usar áreas.

**Golpes.** *Tabela-Verdade* (golpe 1, no lugar da Sombra): grade de 7 x 5 casas de 56 px sob o jogador, 1,2 s de aviso e 9 s de duração; V e F em xadrez invertem a cada 2 s, e depois de cada inversão a F tem 0,7 s de folga antes de machucar (8% da vida máxima a cada 0,7 s). *Corrente* (golpe 2): feixe de 4 s entre a placa da vez e a mais próxima, 6% a cada 0,6 s; sem placas, a corrente de antes. *Contrato* (golpe 3): o míssil que persegue; se bate numa placa fora de ordem, apaga a placa por 0,6 s e se desfaz, sem punição (na placa da vez ele passa direto). 

**Fúria "Prova Final"** (120 s de luta desde o passo 15): as placas giram de lugar a cada 5 s (todas mudam, com aviso de 0,8 s; as acesas giram junto e o progresso fica), o quadro mostra a cadeia embaralhada (a ordem certa continua sendo a lógica: P, P -> Q, Q) e a cadeira desliza a 24 px/s atrás do jogador, parando a 150 px. Recargas mais curtas (Decisão 9 s, Tabela 11 s, Corrente 5 s, Contrato 4 s).

**Dupla:** a primeira premissa vira conjunção "P ^ P'": duas placas com a mesma ordem. A primeira acertada fica meio acesa por 1 s; a segunda dentro desse prazo fecha a conjunção. Fora do prazo a metade apaga e nada acontece (não é falácia).

**Hora Extra:** `sv_prova_chain_length(b->cycle)` (4 placas no ciclo 2, 5 no 3, teto 5); a janela encurta pela regra comum (2,55; 2,1; 1,65; 1,5 s). Golpes combinados do chefe repetido: Corrente e Contrato.

**Interface** (`sv_game.h`, para a barra nova): `sv_boss_shields`, `sv_boss_plate_count`, `sv_boss_plate_info` (posição, rótulo, estado, se é da conjunção), `sv_boss_chain_length`, `sv_boss_chain_progress`, `sv_boss_chain_slot` (rótulo e se está feita, na ordem do quadro), `sv_boss_chain_scrambled`, `sv_boss_qed_flash`, `sv_boss_truth_info`, mais as de janela e fúria que já existiam. O desenho do chão e do quadro fica em `sv_render_prova.c` (`sv_draw_prova_floor`, `sv_draw_prova_board`); em `sv_render.c` só entraram duas chamadas e o texto mínimo do Renê na barra ("ESCUDOS n", vulnerável, fúria).

**Artes** (`tools/sprites/gerar_prova.py`, Pillow, no estilo dos outros sprites: contorno de 1 px e paleta escura): `bp_placa.png` (3 quadros 48x48: apagada, acesa, errada), `bp_quadro.png` (256x40) e `bp_casa.png` (2 quadros 56x56: V e F), em `code/assets/sprites/sobrevivencia/` e na `sv_sprite_table.h`. As letras (rótulos, V e F) o jogo escreve por cima. **Sons:** os atuais; o acerto de premissa usa `reneCarimbo`, o Q.E.D. usa `reneEscudoCai`, a Tabela-Verdade `reneSombra` e a troca de placas `reneCorrente`. Os dois sons novos do plano ficam para quem tiver o áudio.

**Textos:** o guia do jogo (`docs/entregaveis/guia-do-jogo.md`) tem a seção da prova; no jogo, os avisos "Q.E.D.", "FALÁCIA" e "PROVA FINAL".

**Testes:** SV-900 a SV-949 em `test_survival.c` (`test_passo8a`); SV-600, SV-611 e SV-613 foram ajustados porque o Renê agora tem resistência e janela (o SV-613 foi absorvido pelo SV-614, só da IARA). Só compilados; a suíte roda no fim. A mira e os ajustes da auditoria têm SV-950 a SV-958, SV-944b e SV-944c.

**Ajuste da mira (10/12/2026, antes da auditoria).** A placa da vez atrai a mira automática dos poderes enquanto houver placas ativas: `sv_boss_aim_plate` (em `sv_boss.c`) devolve a placa que a prova pede agora mais perto do jogador (na dupla, a metade da conjunção ainda não acesa, então cada jogador mira na mais perto dele) e `aim_target` (em `sv_game.c`) a põe na disputa. Ela vence o Renê se estiver mais perto dele ou a até 1,5x a distância dele, e vence um inimigo comum só se estiver mais perto que ele (o critério de mais próximo continua para os inimigos). Vale para o alcance do poder. Usam `aim_target`: os tiros (`aim_vector`: Grampeador, Nota Fiscal e os que miram assim), Caneca, Deploy e o Modus Ponens (`damage_target` acende a placa). `nearest_target` não mudou, então Vera, Prompt, Colegas e o resto seguem como antes. Testes SV-950 a SV-952. Isto resolve a dúvida 1 abaixo.

**Correções da auditoria:** `run_tests.ps1` ganhou `sv_render_prova.c` nas listas do `test_fluxo` e do `test_sprint03` (as únicas listas manuais com `sv_render.c`); `sv_boss_swap_warn()` expõe o aviso de 0,8 s da troca de placas e as placas piscam com um aro laranja durante ele; placas recém-nascidas ignoram golpes por 0,5 s (só no renascimento, não no nascimento do chefe); na dupla a gêmea da conjunção é a placa de índice 1, logo depois da 0, então uma área sobre 0, gêmea e 1 resolve a conjunção antes; `aim_target` desconta o raio do chefe como o `nearest_target`, e `sv_aim_point` expõe a mira para os testes.

**Decidido (10/12/2026): a prova é obrigatória.** Enquanto houver escudo, a vida do Renê não desce do piso `escudos x 25%` da vida máxima (3: 75%, 2: 50%, 1: 25%, 0: sem piso); o dano além do piso se perde e o piso baixa na hora quando o Q.E.D. derruba um escudo. Está em `sv_damage_boss` (só para o Renê), com `sv_boss_hp_floor`, `sv_boss_hp_floor_fraction` e `sv_boss_immune` para a barra (traço no piso e escudo no meio da barra, quebrado e com "ATAQUE AGORA" na janela; escudo pequeno sobre o Renê). O cheat de matar chefe zera os escudos antes. SV-958 e SV-958b a SV-958h testam isso; os testes que derrubavam o Renê por dano passaram a zerar os escudos antes.

**Janela do Renê de 5 s (decidido):** `sv_boss_window_seconds_for(boss, ciclo)` dá 5 s ao Renê e 3 s aos outros; na Hora Extra encurta 15% da base por ciclo, até 1,5 s (5; 4,25; 3,5; 2,75; 2; 1,5). SV-910, SV-913, SV-946 a SV-948 foram ajustados.

**Pendências e dúvidas:** (1) A mira foi resolvida pelo ajuste acima; falta jogar para ver se a atração (até 1,5x a distância do Renê) está justa. (2) O Modus Ponens agora mira na placa da vez (ajuste da mira). (3) Os 2 sons novos do plano não foram feitos.

### Passo 8b: registro da IARA "Desligar a IARA" (10/12/2026)

**Regras puras** (`sv_rules.c/h`): a IARA passa a ter resistência de 25% fora da janela e 150% dentro (`sv_boss_has_window` vale para todos); `sv_iara_phase` (66% e 33%; na Hora Extra começa na fase 2), `sv_iara_terminals_needed` (1, 2, 3), `sv_iara_window_seconds` (4,5 s no par, piso 1,5 s), `sv_iara_pair_ok` (1 s), `sv_iara_terminal_back` (20 s; 10 s na fúria), `sv_iara_invert_seconds` (teto 1,5 s), maré (`sv_iara_tide_rise`, `sv_iara_tide_after_disconnect`, `sv_iara_dry_rect`, `sv_iara_in_water`) e `sv_iara_cooldown_scale`.

**Jogo** (`sv_boss.c`, `sv_game.c/h`): arena de 1700 x 1000 em volta dos jogadores no começo da luta; 3 terminais (`SvTerminal`) com busca em largura de alcance; o golpe no jogador interrompe via `sv_boss_player_hit` (chamado em `sv_hurt_player`); fase 2 imita o poder de maior dano (`weapon_damage[]` por poder em `SvPlayerStats`, mesmos nomes da branch da interface: `sv_credit_damage`, `weapon` em tiros e zonas); maré com lentidão e 3% a cada 2 s; Resposta Confiante com zona segura (`HZT_SAFE`) e falsa (`HZT_FALSE`); Canto com aviso de 1 s; Onda em par cruzado na fase 3; Mãos com aviso de 0,8 s; fúria "Alucinação Total" com 2 cópias (`SvIaraClone`, meio dano, não são inimigos nem têm vida); `enter_rage` tinha o vetor de nomes com 4 posições e foi estendido a `BOSS_COUNT`.

**Interface:** `sv_boss_phase`, `sv_boss_phase_name`, `sv_boss_terminal_count/info/flash`, `sv_boss_terminals_needed/down`, `sv_boss_tide_level/rects`, `sv_boss_in_water`, `sv_boss_copy_count/info/weapon`, `sv_boss_answer_warn`. Desenho em `sv_render_iara.c` (novo, nas listas do `run_tests.ps1`): chão com maré e terminais, cópias, reflexo e texto da barra.

**Artes** (`tools/sprites/gerar_iara.py`): `bp_terminal.png` (2 quadros 48x56, ligado e desligado), `bp_agua.png` (4 quadros 64x32) e `bp_reflexo.png` (4 quadros 96x32); o reflexo da IARA é o sprite dela espelhado. **Sons:** reaproveitados (desconectar usa o do escudo do Renê, a cópia usa o riso da IARA); os 2 sons novos do plano continuam pendentes.

**Decisões minhas a confirmar:** terminal exige o jogador **parado**; na Hora Extra a exigência conta terminais desligados ao mesmo tempo (eles voltam só em 20 s), e o 1 s só vale para o bônus do par; as cópias só repetem Canto, Mãos e o golpe imitado; combos da Hora Extra não existem para a IARA; recarga da fase 1 x1,25 e da fúria x0,85.

**Correções da auditoria do 8b:** o pulso de 12% da Resposta Confiante foi removido (a segura só é segura, a falsa machuca 6% por segundo depois do aviso de 2 s; fora das duas não há dano) e `sv_boss_answer_warn` saiu. A pista visual está em `sv_render.c` (`draw_broken_ring`, pelo `h->tag`): a falsa tem a borda quebrada (3 vãos), tremida e piscando, e a segura o aro inteiro; as duas usam a mesma cor de aviso e os mesmos quadros (a segura não mostra mais os quadros da "mentira"). `iara_setup` ganhou varredura em anel se o sorteio e a grade falham. Quando a fúria começa, terminal desligado com mais de 10 s para voltar passa a voltar em 10 s. **Risco da Hora Extra, ciclo 3+, na fúria:** 3 terminais desligados ao mesmo tempo com retorno em 10 s é quase impossível em solo, então a exigência cai a 2 enquanto a IARA está em fúria (`iara_needed`, em `sv_boss.c`; a regra pura `sv_iara_terminals_needed` segue 1, 2, 3).

**Testes:** SV-960 a SV-1038 (mais SV-1029b e SV-1032c a f) (`test_passo8b`). SV-600, SV-612 e SV-614 foram ajustados porque a IARA agora tem resistência, janela e fúria. Só compilados; a suíte roda no fim.

## Suíte depois dos passos 23 a 39 (11/12/2026)

`run_tests.ps1 -Modo sobrevivencia`: 5 de 5 conjuntos, `test_survival` com 1216 de 1216. Na primeira rodada 36 verificações falharam.

**Erros do jogo, corrigidos:**
- A recarga de 20 s da janela do chefe não começava quando a janela acabava pelo tempo (BUG-49). Com a correção o chefe passa a ficar vulnerável menos vezes. As medições dos bots dos passos 35 e 39 foram feitas com o erro.
- Passo 39: a dispersão tirava velocidade da Notificação, que andava a cerca de 45 px/s em vez dos 56 planejados.
- Passo 39: com o mapa lotado no ciclo 4 da Hora Extra não sobrava vaga para o 4º Auditor; a reserva dos especiais foi de 16 para 20.
- `run_tests.ps1`: faltava `sv_ajustes_cloud.c` no `test_fluxo` e no `test_sprint03`.

**Testes desatualizados, ajustados:** horários dos eventos e da calmaria (passo 37), fluxo por ato (passo 39), inversão do Canto de 1 s e aviso do Diego (passo 35), Baudel e Zito (passo 36). Os testes de multidão medem agora com 160 inimigos (o teto do ato V) e contam como chegada 120 px, porque a dispersão aumenta o espaço que o bando ocupa.

## Passo 40: Marca-texto removido (11/12/2026)

Pedido do usuário: "remova o poder do marcador". O Marca-texto (antes Corretivo, passos 24, 33 e 33b) saiu do jogo por inteiro: poder, regras, desenho, lentidão nos inimigos (só ele usava), arte, som e geradores. Era o último id (18), então os números dos outros poderes não mudam. Ficam 18 poderes, 4 deles liberados no save novo: Grampeador, Caneca, Tabela-Verdade e Elástico. Testes SV-1618 a SV-1623, SV-1625, SV-1626, SV-1730 a SV-1736 e SV-1860 a SV-1865 removidos.

## Fechamento: testador, auditor e bots (11/12/2026)

- **Testador:** 64 verificações novas (SV-1950 a SV-2030). Um defeito: abaixo de 25 quadros por segundo o x1 perdia o 1,25, porque o passo era cortado em 0,05 s. Corrigido com `SV_STEP_MAX` (0,0625 s).
- **Auditor:** um bloqueio, textos do menu de cheats e do guia que citavam a configuração central. Corrigido. Uma falha só na leitura dos ajustes também não muda mais o estado da conexão mostrado.
- **Suíte:** 5 de 5 conjuntos, `test_survival` com 1260 de 1260.
- **Bots, partidas até a primeira vitória sobre a IARA (média de 30 réplicas):**

| Bot | Antes do BUG-49 | Recarga corrigida | Sem o Marca-texto |
|---|---|---|---|
| Solo, dano | 9,1 | 10,6 | 11,7 |
| Solo, sobrevivência | 6,4 | 7,8 | 7,3 |
| Dupla complementar | 4,1 | 4,9 | 4,7 |
| Dupla agressiva | 6,3 | 6,2 | 5,9 |

Nenhum número foi mexido. O ato III (Diego) segue como o trecho mais difícil para o solo de dano; se pesar com jogadores de verdade, o ajuste é pelo `/admin`.
