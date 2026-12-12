# Guia do jogo

Como o jogo funciona, com mais detalhe. Para instalar e compilar, veja o [README principal](../../README.md#como-instalar-e-rodar).

[Ranking ao vivo](https://iara-ranking-ao-vivo.vercel.app/) · [Manual do jogo](https://iara-tech-night.vercel.app/)

## Janela, pausa e configurações

O jogo abre em janela. Ele tem três modos de tela, sempre um só: **janela** de tamanho fixo (o padrão), **janela maximizada** e **tela cheia**. As caixas **Tela cheia** e **Janela maximizada**, em `CONFIGURAÇÕES` no menu, escolhem o modo, e **F11** alterna a tela cheia com a última janela. A mesma tela ajusta o brilho, o alto contraste e os **números de dano** da Sobrevivência (que podem ser desligados se poluírem a tela), e as escolhas ficam salvas em `iara.ini`. **ESC** sai do computador e volta ao escritório; no escritório (ou com **P**) pausa o jogo, com CONTINUAR, SAIR PARA O MENU e SAIR PARA A ÁREA DE TRABALHO; nos créditos, nas configurações e na ajuda volta ao menu; e no menu pergunta se você quer mesmo sair. O progresso é salvo ao voltar ao menu e ao fechar o jogo, e a opção **AJUDA** do menu explica como jogar. Nos cartões de início e de fim de cada dia, **ESPAÇO**, **ENTER**, um clique ou o botão PULAR passam à frente. A auditoria de usabilidade está em [`usabilidade-nielsen.md`](../fds/usabilidade-nielsen.md).

## Modos e saves

`INICIAR` abre a escolha do **modo**: `MODO NORMAL` (a campanha), `MODO SOBREVIVÊNCIA` ou `SOBREVIVÊNCIA EM DUPLA`. Depois do modo vem a escolha do **save**: a lista dos saves daquele modo, `NOVO SAVE` para criar um com outro nome e **Del** (ou o botão `DEL: APAGAR`) para apagar o save escolhido, sempre com uma confirmação. Um nome de save não pode repetir outro do mesmo modo (sem diferenciar maiúsculas de minúsculas), e cada modo pode ter quantos saves quiser.

Os saves ficam numa pasta própria, ao lado do executável, um por pasta:

```
saves/
  normal/<nome do save>/progresso.save
  sobrevivencia/<nome do save>/progresso.survival
  dupla/<nome da dupla>/progresso.survival
```

Quem já jogava antes disso não perde nada: o `iara.save` e o `iara.survival` antigos viram o save `Principal` de cada modo na primeira abertura. A campanha grava o progresso do save ao voltar ao menu e ao fechar o jogo, e o Modo Sobrevivência grava a cada compra e ao fim de cada partida.

## Modo Sobrevivência

O `MODO SOBREVIVÊNCIA`, na escolha do modo depois de `INICIAR`, é separado da campanha: um expediente em um mapa grande de 14 áreas do escritório, com cinco atos e cinco chefes, do Impressora de Rescisões à própria IARA. Mova o personagem com **WASD** ou as setas. Os poderes atacam sozinhos, e cada nível dá a escolha de um poder novo ou de um upgrade. **TAB** (ou o botão **TEMPO**) alterna a velocidade entre x1, x2 e x3, e **ESC** pausa.

### Atos, chefes e Hora Extra

- **O ato I tem 2:30 de ondas e os outros 2:00 (inclusive cada ciclo da Hora Extra), e então surge o chefe do ato.** O ato seguinte só começa quando o chefe cai; durante a luta as ondas continuam, mais fracas (25%). Nos últimos 24 s do ato da IARA (aviso "A IARA ESTÁ CHEGANDO") não nascem inimigos novos, só os eventos, para você limpar o que sobrou. O relógio do HUD conta o tempo total da partida, junto do nome do ato. Os eventos do ato disparam no ato I em 1:00 e 2:00 e nos atos de 2:00 em 0:48 e 1:36. Cada chip de XP vale 50% mais do que valia antes (para compensar os atos mais curtos e as hordas menores).
- **Velocidade do jogo:** o botão **TEMPO** (ou **TAB**) alterna entre x1, x2 e x3. O **x1 corre 1,25 vez o tempo real** (a partida inteira, os chefes e as recargas andam um quarto mais rápido), e o x2 e o x3 são exatamente 2 e 3 vezes. O relógio da tela mostra tempo de jogo, então no x1 ele avança 1,25 s a cada segundo real; menus, pausa e música seguem o tempo real.
- **Hordas menores e mais espalhadas (do ato II em diante):** o teto de inimigos vivos é 130 no ato II, 140 no III, 150 no IV e 160 no V (a Hora Extra sobe 50% a cada ciclo), o fluxo de nascimento cai e os inimigos mantêm uma folga de cerca de 1 raio uns dos outros, sem se empilhar. O raio base de coleta de chips, moedas e Marmitas sobe de 45 para 60 px (os upgrades e a Rede de contatos continuam somando por cima).
- **A força das ondas vem do ato, não do relógio:** demorar num chefe não traz ondas piores no ato seguinte.
- **Derrotar a IARA (ato V) vence a partida**, e o jogo pergunta se você quer **encerrar** ou **continuar na Hora Extra**. Perder durante a Hora Extra não tira a vitória.
- **A Hora Extra repete os cinco chefes em ciclos** (ato VI é a Impressora de novo, depois VII, VIII...). A cada ciclo, as ondas (quantidade, vida e dano dos inimigos) sobem 50% sobre a base: 1,5x no 2º ciclo, 2x no 3º, e assim por diante. Os chefes repetidos têm o dobro da vida no 2º ciclo (2,5x no 3º, 3x no 4º) e **já nascem em fúria**, com a faixa do nome da fúria; também ganham mais golpes em sequência e janelas de vulnerabilidade mais curtas (a Impressora e a Modelo, em fúria, não abrem janela). Não há mais "tudo em dobro".

### Inimigos, eventos e especiais

Cada ato apresenta inimigos novos, e os antigos perdem espaço no fluxo base. Os especiais têm teto de vivos ao mesmo tempo e um intervalo entre um e outro, para o mapa não lotar: o **Afogado** (atirador) até 6 vivos, o **Eco** até 2 e o **Auditor** só 1.

- **Eventos:** são 2 por ato, perto de 1:00 e de 2:00 das ondas, sorteados da lista do ato (Caixa de entrada cheia, Parede de Dados, Bando de Alucinações, Invasão de Crachás, Resposta automática em massa e Maré; do ato IV em diante entra também a Tabela-Verdade, que cobre o mapa inteiro e por isso não tem marca no chão). Um aviso de 2 s com faixa e som mostra o nome, e **marcas no chão** mostram onde cada grupo vai nascer: as formações aparecem **dentro da tela**, num anel em volta de você, e as marcas acompanham o seu movimento até o grupo nascer. A Parede de Dados é mais rápida (os Dados andam a 110 px/s) e as três paredes saem com 3,5 s entre elas. Dura de 10 a 15 s, e o fluxo base cai à metade enquanto ele acontece. Na Hora Extra todos entram no sorteio.
- **Chamado e Notificação:** o Chamado, o inimigo básico, aparece em menor número a cada ato (grupos de 1 a 2, menos peso no fluxo e uma Caixa de entrada que solta menos Chamados do ato II em diante), mas fica mais forte (vida, dano, XP e um pouco de velocidade). Só **1 Chamado em cada 4** nasce forte, do ato II em diante; os outros são o Chamado de sempre. O forte se reconhece por uma tinta leve no cabeçalho (**laranja** no ato II, **roxo** no III, **dourado** do IV em diante e na Hora Extra), sem contorno e sem brilho: no escuro ele é igual ao comum. A Notificação é mais lenta e machuca menos do que antes.
- **Atos III a V mais fáceis:** o Mini (as Auto-respostas soltam 2 ao morrer) anda a 76 px/s, mais devagar que você (86 px/s), e o Crachá a 70 px/s; os dois machucam menos. O Afogado cospe mais devagar e menos vezes (a cada 4,5 s) e, no último instante, mostra um anel que fecha e uma linha na direção do tiro: dá tempo de sair da frente. Os atos III a V nascem com menos inimigos (85% do ritmo da curva) e o dano de contato deles é 15% menor. Os chefes dos atos III a V também ficaram mais tolerantes: o Diego avisa mais cedo a porta e o Pelas Costas, e bate menos; o Renê tem a Decisão Final um pouco mais fraca; a IARA tem a Resposta, o Canto, a água, as Mãos d'Água e a Onda mais leves. A janela de vulnerabilidade (100% por 5 s, com 20 s de recarga) não mudou.
- **Eco:** um círculo avisa por 1 s e vem um puxão de cerca de 120 px. Só um Eco puxa por vez (6 s de espera comum), e acertar o Eco durante o aviso cancela o puxão.
- **Auditor:** não dá mais nível nem penalidade. Ele recolhe os chips de XP do chão, ficando maior a cada um, e foge de você. Se morrer, devolve tudo o que recolheu com 50% de bônus, mais Banco de Horas.
- **Navegação:** os inimigos desviam dos obstáculos em vez de ficarem presos. Quanto maior o nível do inimigo, mais esperto: os de nível 1 e 2 escolhem o lado livre e contornam, os de nível 3 olham à frente e mantêm distância dos vizinhos, e os de nível 4 e 5 (e os chefes) seguem um mapa de caminho até o jogador. O Dado e o Crachá continuam atravessando objetos.

### Chefes: janela de vulnerabilidade e fúria

Fora da janela de vulnerabilidade o chefe toma só uma fração do dano (50% a Impressora e a Modelo, 25% o Diego, o Renê e a IARA); dentro dela, 100% do dano, por 5 s em todos os chefes. **Quando a janela fecha (pelo tempo ou, na IARA, pelo teto de 20%), o chefe só pode ficar vulnerável de novo 20 s depois:** nesse tempo a mecânica que abre a janela fica travada e não conta progresso (a Impressora não atola e o Diego não se expõe; as casas do Renê ficam apagadas e o quadro diz "AGUARDE n s"; os terminais da IARA, o falso também, ficam desligados e sem puzzle), e a barra do chefe mostra "VULNERÁVEL DE NOVO EM n s". Cada chefe abre a janela de um jeito:

| Chefe | Como abrir a janela | Fúria (depois de 2 min de luta) |
|---|---|---|
| Impressora (ato I) | Depois do Leque de Rescisões, o papel atola e ela fica 5 s parada | Fila de impressão: o Leque sai sem pausa e a Papelada cobre metade da arena; ela não atola mais (sem janela, sempre com 50% de resistência), ataca mais rápido, com a área 30% maior, e anda 25% mais rápido |
| Modelo (ato II) | Sobreajuste: ela mira prevendo a direção; mudar de direção no último instante a faz errar e recalibrar | Dois Sobreajustes seguidos e o rastro do Viés não some mais; ela não recalibra mais (sem janela, sempre com 50% de resistência), ataca mais rápido, com a área 30% maior, e anda 25% mais rápido |
| Diego (ato III) | Atrair o Diego para atravessar a porta aberta, ou o Pelas Costas, que o deixa exposto | Duas portas abertas ao mesmo tempo e Pelas Costas a cada poucos segundos |
| Renê (ato IV) | A prova das cores: pise, parado, nas casas coloridas na ordem que o quadro mostra, até dar "Q.E.D." | Prova Final: as casas trocam de lugar a cada 5 s (o progresso fica) e a cadeira desliza devagar atrás de você |
| IARA (ato V) | Desligar os terminais reais: entre num terminal e puxe o cabo certo; a IARA trava até perder 20% da vida (ou 5 s) | Alucinação Total: duas cópias repetem o Canto, as Mãos e o golpe imitado, com metade do dano; só a verdadeira toma dano |

O golpe de qualquer chefe tira uma porcentagem da vida máxima do jogador, nunca mais de 30% da vida base.

**A prova do Renê.** Ele não sai da cadeira, mas a arena ganha casas coloridas no chão em volta dele (uma por cor: círculo vermelho, triângulo azul, quadrado amarelo, losango verde; o símbolo ajuda quem não distingue as cores). O quadro acima dele mostra uma sequência de cores (3 no primeiro ciclo, 4 no segundo e 5 do terceiro em diante). **Fique parado 1 s em cima da casa da vez**, com o anel branco enchendo: a casa acende e a próxima cor do quadro passa a ser a da vez. Sair antes de encher só zera aquela casa; encher uma casa que não é a da vez zera a sequência e o quadro sorteia outra ordem ("ORDEM ERRADA"), sem outro castigo. Fechar a sequência dá "Q.E.D.": um escudo cai, o Renê fica exposto por 5 s e as casas mudam de lugar com uma ordem nova. Os escudos só caem pela prova, nunca por dano, e **a prova é obrigatória**: enquanto houver escudo a vida do Renê não desce de um piso (3 escudos, 75% da vida; 2, 50%; 1, 25%) e o dano que passa disso se perde. Com o piso, a barra mostra um traço e um escudo no meio ("IMUNE"); depois do Q.E.D. o escudo aparece quebrado e a barra avisa "ATAQUE AGORA". Sem escudo, não há piso e cada Q.E.D. abre a janela de novo. Os golpes dele:

- **Decisão Final:** o martelo no jogador, com aviso de 2 s.
- **Corrente:** liga duas casas que não são a da vez e fecha o caminho entre elas por alguns segundos.
- **Contrato:** persegue você.
- **Dupla:** a primeira cor da sequência tem duas casas e os dois jogadores precisam estar nelas ao mesmo tempo.
- **Hora Extra:** a cada ciclo entra mais uma cor (4 no ciclo 2, 5 no ciclo 3, o máximo) e a janela encurta 15% por ciclo (5; 4,25; 3,5 s), até o mínimo de 3 s; a recarga de 20 s não encurta. O Renê da Hora Extra já nasce na Prova Final.

**Tabela-Verdade (evento).** Do ato IV em diante, e na Hora Extra, fora da luta com o chefe, o chão do mapa inteiro vira uma grade de casas V e F em xadrez (casas grandes, de 96 px), com aviso de 2 s. Dura 9 s e as casas se invertem a cada 2 s; as casas F machucam pouco (3% da vida máxima a cada 0,7 s), depois de uma folga curta após cada inversão. Sempre há uma casa V ao lado.

**Tabela-Verdade (poder).** Um tabuleiro de casas de 32 px aparece no chão em volta de você, preso à grade do mundo (3x3 casas no nível 1, até 7x7 no nível 10). As casas V ficam acesas em ciano por 2 s e só então trocam de lugar com as F, sem parar. Enquanto a casa está acesa, quem está em cima toma dano contínuo: um golpe a cada 0,6 s no nível 1 e 0,45 s no 10. O dano vai de 10 no nível 1 a 15,5 no 5 e sobe mais depressa daí em diante, até 35 no 10. O tabuleiro acompanha você. O chefe só toma dano se o centro dele estiver numa casa V. É diferente do evento de mesmo nome, que cobre o mapa e machuca o jogador nas casas F.

**Desligar a IARA.** A luta tem três fases pela vida dela e uma arena marcada com terminais (3 reais e 1 falso; 2 falsos na Hora Extra), sempre alcançáveis a pé. Embaixo da barra dela uma linha só diz o que fazer agora (entrar no terminal verde, seguir o cabo amarelo, atacar, esperar). Os terminais reais ligados têm um anel verde neon, um feixe de luz e a máquina desenhada por cima do escuro; o falso tem anel rosa e um X. Uma seta verde curta ao lado do jogador aponta o terminal real mais perto. Fora da janela os números de dano nela aparecem pequenos e cinza; dentro, grandes e amarelos.

- **Terminais:** entre num terminal e saem dele 3 cabos emaranhados (4 na Hora Extra); o certo é amarelo, com uma luz correndo até a tomada dele, e os outros ficam apagados. Siga o fio e fique 0,5 s na tomada onde ele termina para puxá-lo; são 2 cabos por terminal (3 na Hora Extra). Tomada errada dá uma faísca (5% da vida) e os cabos se reembaralham. Os golpes da IARA continuam durante o puzzle. Cada terminal real desligado trava a IARA numa janela que fecha quando ela perde **20% da vida máxima** ou em 5 s (100% do dano dentro dela, o que passa de 20% não conta); dois terminais desligados com menos de 1 s de diferença valem 30%. O terminal volta em 20 s (10 s na fúria). Na dupla, quem encosta no parceiro preso nas Mãos d'Água o solta.
- **Terminal falso:** anel rosa com um X, o rosto da IARA na tela e cabos azuis. Desligar um falso cura a IARA em 10% da vida máxima ("TERMINAL FALSO"); ele some e renasce em outro lugar. Curar não faz a luta voltar de fase.
- **Fase 1, Assistente (100% a 66%):** golpes um pouco mais lentos. A Resposta Confiante é uma escolha: o aviso de 2 s ("ENTRE NO CÍRCULO SEM FALHAS", com a tela tingida de azul) mostra dois círculos amarelos grandes, em lados opostos de você. O de borda inteira é seguro de verdade; o de borda com falhas é falso e, quando o aviso acaba, vira uma poça vermelha com um X, que machuca 4% por segundo e prende por 0,5 s. **Quando o aviso acaba, quem está fora dos dois leva um golpe de 7% da vida máxima**, uma vez só.
- **Fase 2, Treinamento (66% a 33%):** a IARA copia o padrão de disparo do poder que mais causou dano a ela (a barra mostra "IMITANDO").
- **Fase 3, Maré (abaixo de 33%):** a água avança das bordas e a área seca encolhe, mas sempre sobra espaço para você e os terminais. Na água você anda 50% mais devagar e leva um dano leve a cada 2 s. Desligar um terminal real baixa a maré. O Canto e as Mãos d'Água saem mais vezes e a Onda vem em par cruzado, sempre com um vão.
- **Golpes revistos:** o Canto avisa 1 s antes e inverte os controles por no máximo 1 s; as Mãos avisam 0,8 s antes; a Onda é uma faixa de água inteira, com espuma nas bordas do vão.
- **Hora Extra:** cada ciclo exige mais um terminal desligado ao mesmo tempo (2 no ciclo 2, 3 do ciclo 3 em diante, mas no máximo 2 durante a fúria), a IARA repetida já começa na fase 2, com o dobro da vida e em fúria (o teto de 20% da janela vale sobre a vida máxima dobrada).

### Build, tetos e cartas do nível máximo

- **5 poderes e 5 passivas**, cada um até o **nível 10**. A **Lanterna do Celular** não ocupa vaga de passiva: ela é um espaço extra (5 passivas mais a Lanterna), mostrado à parte da ficha, do HUD e do relatório. O poder no nível 10 é igual ao do antigo nível 5; os ganhos de cada nível ficam menores e mais frequentes.
- **A armadura é em porcentagem do golpe.** A redução de dano somada (Banco de Horas, Crachá e personagem) tem teto de **50%**, a cura contínua somada (regeneração, Enfermeira do Colega, cura por abate) tem teto de **2% da vida máxima por segundo**, e a imunidade da Vera Fischer nunca dura mais que a recarga dela.
- **Curva de XP:** o nível alvo é cerca de 10 na Impressora, 20 na Modelo, 30 no Diego, 40 no Renê e 50 na IARA, com cerca de um nível a cada 20 a 27 s.
- **Cartas do começo:** a carta de subir o poder inicial do personagem pesa 4 vezes mais no sorteio enquanto ele está abaixo do nível 5, e nas **5 primeiras subidas de nível** toda mão traz pelo menos uma carta de poder (se não saiu nenhuma, a última vira a de subir o poder inicial, ou a de um poder novo se o inicial já estiver no máximo). Na dupla vale para cada jogador, com o poder inicial de cada um.
- **Quando não há mais o que subir**, as cartas são: **Banco de Horas** (15 moedas), **Pontos** (100 vezes o ciclo, somados direto na pontuação) e a **Marmita**, que só aparece com a vida abaixo de 50% e cura 20% da vida máxima.

O Banco de Horas da partida, mesmo que você perca, compra upgrades permanentes no `PLANO DE CARREIRA`. Ele vem das moedas do chão e de cada **ato concluído** (ato I 20, II 30, III 45, IV 60, V 80; na Hora Extra a tabela se repete vezes o multiplicador do ciclo), mais 300 por derrotar a IARA. O tempo de partida não rende mais moeda. Os upgrades têm primeiros níveis baratos e fortes e últimos níveis caros e pequenos (por exemplo, dano até +30% e vida até +50). Quem abre um save antigo na versão nova recebe de volta, uma vez, tudo o que gastou nos upgrades, para comprar de novo pelos valores novos. O progresso fica no save escolhido (`saves/sobrevivencia/<nome do save>/progresso.survival`). Sprites e sons vêm de `code/assets/sprites/sobrevivencia` e `code/assets/audio` (músicas e ambientes em OGG, efeitos em WAV), e o áudio segue as regras de mistura em `code/src/survival/sv_audio.h`.

Os 12 personagens e os 4 Colegas de Plantão são desenhados em alta resolução (192x192 por quadro, no mesmo espaço de tela do antigo pixel art). A arte e o áudio originais ficam em [`arquivo/`](../../arquivo), fora do executável.

### Pontuação e ranking

O ranking (`iara.ranking`) ordena os jogadores pela **pontuação** da melhor partida de cada um. A mesma conta aparece no relatório do fim da partida e vai para o ranking da nuvem:

| Fonte | Pontos |
|---|---|
| Cada segundo vivo | 2 |
| Inimigo abatido | 5 vezes o nível dele: nível 1 vale 5 (Chamado, Mini), 2 vale 10 (Notificação, Alucinação), 3 vale 15 (Esvaziado, Dado, Auto-resposta, Crachá), 4 vale 20 (Afogado), 5 vale 25 (Eco, Auditor) |
| Ato concluído (chefe derrotado) | número do ato x 1.000: ato I 1.000, II 2.000 ... V 5.000, VI 6.000... |
| Cartas do nível máximo | os pontos da carta de Pontos |

Não há bônus de vitória à parte: desligar a IARA já vale 5.000 como ato V. **Na Hora Extra** (do ato VI em diante) cada inimigo abatido vale o dobro (10 a 50) e cada segundo vivo vale 5. No empate de pontos, fica na frente quem concluiu mais atos, depois quem levou menos tempo e, por fim, quem jogou primeiro.

Exemplo: quem desliga a IARA aos 20 minutos, com 3.000 abates de nível 2, faz 2.400 (tempo) + 30.000 (abates) + 15.000 (atos I a V) = 47.400 pontos.

O arquivo do ranking guarda a **versão das regras** de cada partida. As partidas da fórmula antiga (de antes do rebalanceamento) continuam guardadas no arquivo, intactas, como evento arquivado, mas **não aparecem nem se misturam** na tabela nova. Na nuvem vale o mesmo (coluna `regras`): é preciso rodar o `tools/nuvem/supabase.sql` novo antes de usar o jogo novo, como descrito em [tools/nuvem/LEIA-ME.md](../../tools/nuvem/LEIA-ME.md). Na dupla o ranking é separado e usa a mesma fórmula, com os abates e os segundos da dupla.

### Personagens, poderes e conquistas

<p align="center">
  <img src="../assets/personagens.png" alt="Os 12 personagens do Modo Sobrevivência" width="800">
</p>

Cada personagem, escolhido em `PERSONAGEM`, começa com um poder próprio. Enquanto o personagem não é liberado no save, o poder dele **não aparece nas cartas** de subir de nível. Ao cumprir o objetivo, mesmo no meio da partida, o jogo avisa a **conquista**, com o desenho do personagem, o objetivo e um som.

| Personagem | Poder | Como liberar |
|---|---|---|
| Estagiário | Grampeador | Já liberado |
| Laura | Post-its Orbitais | Derrote o primeiro chefe |
| Anderson | Vera Fischer | Jogue 3 partidas |
| Julio | Deploy em Produção | Derrote a Modelo (chegue ao ato III) |
| Nicollas | Colega de Plantão | Jogue 5 partidas |
| Prof. Guilherme | Negação | Derrote o Diego (chegue ao ato IV) |
| Prof. Danilo | Recursão | Elimine 1000 inimigos no total |
| Prof. Lucas | Prompt da IARA | Derrote a IARA uma vez |
| Zito | Nota Fiscal | Elimine 500 inimigos no total |
| Vasco | Não Perturbe | Elimine 3000 inimigos no total |
| Prof. Baudel | Mapa de Calor | Passe do ato VI da Hora Extra em uma partida |
| JV | Modus Ponens | Derrote a IARA uma vez |

Os desbloqueios seguem os atos: derrotar a Impressora abre a Laura, a Modelo o Julio e o Diego o Prof. Guilherme; vencer a IARA abre o Prof. Lucas e o JV. Derrotar o Renê (ato IV) não abre ninguém novo. **Saves antigos não perdem nada:** quem já tinha um personagem pelas regras de antes (por exemplo o Anderson com 1000 abates, sem ter vencido o Renê) continua com ele; o jogo grava isso uma vez, ao abrir o save, e o aviso de conquista não toca de novo para o que já era seu.

<p align="center">
  <img src="../assets/conquista.png" alt="Notificação de conquista ao liberar a Laura" width="420">
</p>

Os poderes **Caneca Arremessada**, **Tabela-Verdade** e **Elástico** (o elástico ricocheteia de inimigo em inimigo, de 2 a 6 vezes) não são de ninguém e valem desde a primeira partida. Outros três têm conquista própria, da mais fácil para a mais difícil:

| Poder | Como liberar |
|---|---|
| Nova Conversa | Chegue ao nível 15 em uma partida |
| Fibra Óptica | Elimine 900 inimigos em uma partida |
| Aviso Prévio | Derrote 4 chefes em uma partida |

Cada poder tem um tier, e os mais fortes aparecem menos nas cartas: **C** (Grampeador, Caneca, Tabela-Verdade, Elástico), **B** (Nova Conversa, Post-its, Vera Fischer, Deploy), **A** (Fibra Óptica, Colega de Plantão, Negação, Recursão, Prompt da IARA) e **S** (Aviso Prévio, Nota Fiscal, Não Perturbe, Mapa de Calor, Modus Ponens). Um poder de tier S tem 40% da chance de um de tier C.

A marmita só cai de inimigos de nível 3 para cima, com chance que cresce de 1,0% a 2,0% ao longo da curva da partida (a moeda do Banco de Horas cai de 7% a 11% dos inimigos, conforme o ato). As regras ficam em `code/src/survival/sv_rules.c`.

Quem pega o **Colega de Plantão** luta acompanhado, cada colega com uma função: Segurança, Suporte de TI, Enfermeira do RH e Entregador. Cada ataque pega 1 inimigo, 2 a partir do nível 3 e 3 a partir do nível 6: quem luta de perto passa o golpe para os vizinhos de quem foi atingido (e segue acertando todos ao alcance), e o Suporte de TI atira um pacote em cada alvo. Com um chefe a até 300 px, todos os pacotes do Suporte vão nele.

<p align="center">
  <img src="../assets/colegas.png" alt="Os quatro Colegas de Plantão" width="420">
</p>

### Sobrevivência em dupla

`SOBREVIVÊNCIA EM DUPLA` é o mesmo modo para duas pessoas no mesmo computador, na mesma tela. O **jogador 1** anda com **WASD** (ou o controle 1) e o **jogador 2** com as **setas** (ou o controle 2). Cada um tem a sua vida, os seus poderes e o seu personagem (em `PERSONAGENS`, **TAB** troca de jogador). A XP é dividida: um chip pego por qualquer um sobe a barra dos dois, e cada um escolhe a sua carta, primeiro o jogador 1. Quem fica sem vida **cai**; o parceiro o levanta ficando parado ao lado dele por 3 segundos, e a partida só acaba quando os dois caem. Os dois ficam sempre na mesma tela, e há mais inimigos e chefes mais fortes que no solo. Na dupla, as moedas de ato concluído e os pontos de ranking são da dupla.

Cada save da dupla é uma dupla (o nome aparece no ranking, por exemplo `Ana e Beto`), com Banco de Horas e Plano de Carreira próprios. As duplas têm um ranking separado (`iara_duplas.ranking`) e não entram no ranking solo. As regras e os números ficam em `code/src/survival/sv_duo.h`.

### Modo debug (para testar à mão)

No Modo Sobrevivência, **Shift+F1** liga o modo debug, depois de pedir a senha dos cheats, e desliga. Ligado, ele mostra por cima do jogo os obstáculos do mapa (caixa de colisão em vermelho), os círculos de colisão dos inimigos e do jogador, o alcance de coleta, os chefes, as zonas dos poderes, os perigos dos chefes, os tiros com o caminho que ainda vão percorrer, e um painel com os números da partida (FPS, tempo de cada quadro, inimigos, poderes e atributos). Também libera todos os personagens e todos os poderes.

Com o debug ligado, **F2** abre o menu de cheats e para a partida: dar ou tirar poderes e passivos no nível escolhido (**Esq/Dir** muda o nível, **Del** tira), chamar qualquer chefe ou qualquer inimigo (em 1, 5, 10, 25 ou 50 de uma vez), ficar invulnerável, curar, subir de nível, derrubar tudo com um golpe, pular o tempo, ir para antes de cada chefe, parar os nascimentos e congelar os inimigos. **Setas/WASD** escolhem, **Enter** aplica, **Esc** volta e o mouse também funciona.

Uma partida em que qualquer cheat foi usado **não conta para o progresso do save**: não dá Banco de Horas, não conta vitória nem recorde, e não libera conquista. A tela de fim avisa.

O jogo também registra em `iara-desempenho.log` (ao lado do executável, ignorado pelo git) os quadros que passaram de 60 ms, com a hora e a tela. É o primeiro lugar para olhar quando alguém disser que o jogo travou.

## Eventos: saves e rankings na nuvem

Em um evento com vários dispositivos, dá para gerar o `iara.exe` com a nuvem ligada ([Supabase](https://supabase.com/)). Sem ela, tudo fica salvo no próprio dispositivo, como descrito acima.

- **Com conexão**, os saves dos três modos e os rankings solo e de duplas são os mesmos em todos os dispositivos. As configurações (`iara.ini`) e o log continuam em cada um.
- **Sem conexão** (ou sem acesso ao servidor), o jogo funciona normalmente: saves e rankings ficam em `Documentos\IARA`, e o que foi jogado sobe quando a rede voltar.
- Se o save mudou **nos dois lados** desde a última sincronização, abrir o save pergunta qual vale, o **online** ou o **local**. O outro fica guardado em uma cópia na pasta `nuvem`. Se só um lado mudou, o jogo usa o mais novo sem perguntar.
- Um save aberto em um dispositivo fica **em uso** para os outros. A trava vence em 2 minutos sem contato, e uma gravação mais velha que a do servidor nunca sobrescreve sem a escolha do jogador.
- Apagar um save da nuvem pede a senha da organização; sem a senha, ele sai só do dispositivo.
- Os menus mostram a conexão (**online** ou **offline**), e o motivo de uma queda vai para o `iara-desempenho.log`.
- Partidas com cheats não entram no ranking.
- O [ranking ao vivo na web](https://iara-ranking-ao-vivo.vercel.app/) mostra os dois rankings para um telão ou para o celular.

Como montar o banco e hospedar as páginas está no [README principal](../../README.md#como-instalar-e-rodar); o passo a passo completo, em [tools/nuvem/LEIA-ME.md](../../tools/nuvem/LEIA-ME.md).
