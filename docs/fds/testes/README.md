# Testes de sistema

Relatório da execução dos testes de sistema do IARA: o jogo testado como um todo,
simulando o uso real de um jogador.

| | |
|---|---|
| **Data da execução** | 22/10/2026 |
| **Versão testada** | branch `develop`, commit `b366e7c` |
| **Ambiente** | Windows 11, MSYS2 UCRT64, gcc 16.2.0, raylib |
| **Resultado** | **32 de 35 casos aprovados** — 3 falhas, todas registradas como bug |
| **Veredito** | **Aprovado com ressalvas**: nenhuma falha impede jogar |
| **Atualização de 02/11/2026** | CT-06, CT-24 e CT-35 ampliados e CT-36 a CT-75 incluídos: **75 de 75 aprovados**. Os BUG-01 a BUG-08 estão corrigidos na branch. [Log da execução](evidencias/execucao-2026-11-02.txt) e [matriz de rastreabilidade](rastreabilidade.md) |
| **Atualização de 03/11/2026** | Branch `test/campanha-100-dias`, com o CT-76 incluído: **76 de 76 aprovados**. BUG-09 a BUG-11 corrigidos e BUG-12 em aberto. [Log da execução](evidencias/execucao-2026-11-03.txt) |
| **Screencast da Sprint 02** | Execução de 03/11/2026 sobre a `develop` (`63c2d01`), gravada: **76 de 76 aprovados**. [Vídeo](../sprint-02/screencast-testes.mp4) e [log](../sprint-02/execucao-screencast-2026-11-03.txt) |
| **Atualização de 07/11/2026** | Branch `test/us03-modo-automatico`, com o CT-77 e o CT-78 incluídos (US03: PI2-226 a PI2-228). BUG-13 e BUG-14 corrigidos |
| **Atualização de 09/11/2026** | Branch `test/us14-ignorar-npcs`, com o CT-79 incluído (US14: PI2-251). Bloco 3 com 28 de 28 aprovados |
| **Atualização de 17/11/2026 (trilha)** | Branch `feat/trilha-por-momento`, com o CT-92 e o CT-93 incluídos (US15: PI2-231, PI2-259 e PI2-260). Bloco 2 com 37 de 37 aprovados |
| **Atualização de 17/11/2026** | Branch `fix/textos-sobrepostos-e-modos-de-janela`, com UX-23 a UX-26 no bloco 3 (textos das cartas e do HUD do Sobrevivência, modos da janela). BUG-30 a BUG-32. Bloco 3 com 56 de 56 aprovados |
| **Atualização de 19/11/2026 (dupla)** | Branch `feature/sv-modo-dupla`, com SV-116 a SV-136 incluídos no `test_survival` (Sobrevivência em dupla: controles separados, XP dividida, cair e levantar, perigos dos chefes nos dois, save e ranking próprios). `test_survival` com 136 de 136 aprovados; os blocos 2 e 3 seguem com os mesmos resultados de antes. Execução em Linux (Xvfb), a confirmar no Windows antes do merge |
| **Atualização de 16/11/2026** | Branch `feature/volume-trilha-efeitos`, com o CT-80 e o CT-81 incluídos (US20: PI2-279 e PI2-281). CT-43 passa a conferir os dois volumes. Bloco 2 com 35 de 35 e bloco 3 com 37 de 37 aprovados |
| **Sprint 03 (20/11/2026)** | `develop` (`2386a1c`), com o bloco 4 (`test_sprint03`, CT-94 a CT-105) para as histórias da Sprint 03 que ainda não tinham caso de teste: **7 de 12 aprovados**, 5 falhas registradas como BUG-39 a BUG-43 (#101 a #105). Blocos 1 a 3, unidade e Sobrevivência: todos aprovados. [Report da Sprint 03](../sprint-03/README.md), com pré-condição, passos, esperado, obtido e o screencast de cada caso |
| **Atualização de 24/11/2026 (dupla, XP)** | Branch `feature/coop-xp-menor`: na dupla cada chip de XP vale 50% do valor do solo (`SV_DUO_XP_MULT` em `sv_duo.h`): com 1,6 vez mais inimigos, cada jogador sobe de nível a cerca de 0,8 vez o ritmo do solo, em vez de 1,6 vez mais rápido. SV-146 incluído no `test_survival` (a executar com 50%; com 60%, 146 de 146 aprovados e a dupla de bots passou de nível 36 em 481 s para nível 19 em 358 s) |
| **Atualização de 24/11/2026 (dupla, câmera)** | Branch `feature/coop-xp-menor`: com um jogador caído, a câmera segue quem está de pé, como no solo, sem a distância máxima da dupla, e uma seta na borda da tela aponta para quem caiu. SV-147 e SV-148 incluídos no `test_survival`: 148 de 148 aprovados |
| **Atualização de 26/11/2026 (dupla, estatísticas)** | Branch `feature/coop-estatisticas`: no fim da partida em dupla, uma tabela mostra os números de cada jogador (abates, quedas, vezes que foi levantado, vezes que levantou o parceiro e dano causado), ao lado do ranking. Quem é levantado fica invencível por 3 s (`SV_DUO_REVIVE_INVULNERABLE`), com o sprite piscando. SV-189 a SV-192 incluídos no `test_survival`: 175 de 175 aprovados. Na suíte, 13 de 14 conjuntos aprovados; a falha é o CT-100 (BUG-42), que já existia |
| **Atualização de 25/11/2026 (nuvem)** | Branch `feat/nuvem-saves-ranking`, com o conjunto `test_cloud` (NV-01 a NV-43: leitura das respostas, fila offline, trava, conflito e estado da conexão, sem rede). 13 de 14 conjuntos aprovados; a falha é o CT-100 (BUG-42). [Detalhes e o que falta verificar](bugs.md#nuvem-saves-ranking) |
| **Atualização de 01/12/2026 (dupla, tempo caído)** | Branch `feature/coop-tempo-caido`: quem cai na dupla espera no máximo 30 s (`SV_DUO_DOWN_TIME` em `sv_duo.h`), com uma barra diminuindo sobre ele, outra maior no meio da parte de baixo da tela (com texto e segundos, sem depender só da cor) e o tempo no HUD. Com o parceiro ao lado o relógio para; se o tempo acaba, quem caiu fica fora e a partida segue com o outro. SV-193 a SV-196 incluídos no `test_survival`: 179 de 179 aprovados no Linux, a confirmar no Windows |
| **Atualização de 10/12/2026 (dupla, vida ao levantar)** | Branch `feature/sv-numeros-dano`: quem é levantado na dupla (pelo parceiro ao lado ou pela carta Socorro) volta com 20% da vida máxima, 20 de vida no começo da partida (`SV_DUO_REVIVE_HP` em `sv_duo.h`, antes 50%). O Ctrl+Z do solo não muda. SV-206 incluído no `test_survival`; SV-125 e SV-199 passam a dizer 20% |
| **Atualização de 09/12/2026 (dupla, carta Socorro)** | Branch `feature/coop-tempo-caido`: nova carta de nível "Socorro ao J1/J2", que só aparece na dupla quando o parceiro de quem escolhe está caído (esperando ou já fora). Ela vem em primeiro, ao lado de outras duas sorteadas, toda na cor do parceiro (fundo, faixa "PARCEIRO CAÍDO" no alto e borda; contraste de pelo menos 4,5:1 nos textos), e levanta o parceiro na hora, ao lado de quem escolheu, com metade da vida e 3 s invencível. SV-197 a SV-200 incluídos no `test_survival`: 183 de 183 aprovados no Linux, a confirmar no Windows |
| **Atualização de 09/12/2026 (números de dano)** | Branch `feature/sv-numeros-dano`: na Sobrevivência, cada golpe mostra o dano que saiu da vida do inimigo ou do chefe, num número que sobe e some em 0,7 s. Golpes seguidos no mesmo alvo somam num número só; crítico vem maior, dourado e com "!"; na dupla, o número tem a cor de quem acertou. Nova caixa "Números de dano" em CONFIGURAÇÕES (ligada por padrão, salva no `iara.ini`). SV-201 a SV-205 incluídos no `test_survival` (188 de 188 no Linux) e CT-108 no `test_conteudo`, a confirmar no Windows |
| **Atualização de 10/12/2026 (nova interface)** | Branch `feature/interface-sobrevivencia` ([plano](../plano-interface-sobrevivencia.md)):
| **Atualização de 10/12/2026 (dupla, XP de quem caiu)** | Branch `fix/coop-xp-caido`: na dupla, quem está caído (esperando ou já fora) não ganha mais XP dos chips nem o nível do baú que o parceiro pega; antes, ao levantar, subia vários níveis de uma vez com o que o parceiro juntou sozinho. SV-207 incluído no `test_survival` (205 de 205 no Linux; sem a correção, o SV-207 falha), a confirmar no Windows |
| **Atualização de 11/12/2026 (dupla, MVP)** | Branch `feature/coop-mvp`: no relatório do fim da partida em dupla, o MVP ("Funcionário do mês") ganha moldura dourada e a faixa MVP no retrato, com o motivo ("62% do dano e 60% dos abates"); pontos muito próximos viram empate técnico. Dano, abates e Banco de Horas dos dois ficam lado a lado, com uma barra fina dividida na parte de cada um (J1 à esquerda, J2 à direita), e quedas e levantadas com um quadradinho por vez (J1 crescendo da esquerda, J2 da direita), sem precisar trocar de aba. SV-2247 a SV-2250 incluídos no `test_survival` (eram SV-208 a SV-211 na branch, números que a `develop` já usa; renumerados ao juntar em 12/12/2026), a confirmar no Windows |

- **HUD:** barra de XP no topo (na dupla, dividida entre J1 e J2), com o tempo e o ato logo abaixo, os poderes e os contadores de Banco de Horas e abates de cada jogador, e a vida embaixo do personagem.
- **Ficha do funcionário:** mostra os atributos na escolha de nível, com o antes e o depois da carta marcada.
- **Relatório do expediente:** é o novo fim de partida, com tabela por poder (dano, tempo e DPS) e "Demitido por". Na dupla, a tabela de estatísticas ao lado do ranking vira as abas J1 e J2 do relatório.
- **Dano no relatório:** o dano por poder usa o mesmo valor dos números de dano.
- **Testes:** SVI-01 a SVI-15 incluídos no `test_survival`: 204 de 204 aprovados no Windows. |

## Como executar

```powershell
powershell -ExecutionPolicy Bypass -File tools/tests/run_tests.ps1
```

O script compila e roda os conjuntos de teste (unidade, os blocos 1 a 4 de sistema e o Sobrevivência) e devolve um resumo. O código
de saída é `0` quando tudo passa e `1` quando há falha, o que permite ligar a
suíte a um CI mais adiante.

O parâmetro `-Pausado` espera uma tecla entre um conjunto e o outro, para dar tempo
de narrar durante a gravação do screencast.

O bloco 4 também roda um caso só, para gravar o screencast dele: `build/tests/test_sprint03 CT-95`.

## O que foi testado

A suíte monta o jogo de verdade — os mesmos módulos, os mesmos arquivos de mídia,
a mesma máquina de estados — e o conduz como um jogador faria. Não há simulação de
fachada: `test_sistema` (CT-01 a CT-16) inclui `game_loop.c` para alcançar o estado
interno real da partida, `test_conteudo` (CT-17 a CT-24, CT-37, CT-41, CT-43, CT-47 a CT-52, CT-57, CT-58, CT-61 a CT-70, CT-74, CT-77, CT-78, CT-81, CT-92 e CT-93) percorre os chamados e o menu, e
`test_fluxo` (CT-25 a CT-36, CT-42 e CT-44 a CT-46, CT-53 a CT-56, CT-59, CT-60, CT-71 a CT-73, CT-75, CT-76, CT-79, CT-80, CT-106 e CT-107) monta o jogo inteiro menos a `main.c` e o percorre do
começo ao fim com a janela à vista: abertura, menu, CRÉDITOS e a volta ao menu,
INICIAR, cartão do dia, caminhada pelo escritório, tutorial, os cinco chamados (um deles conferindo a sugestão da IARA), o relatório do dia, a volta ao mapa e a saída pela porta, que encerra o dia. Depois repete o dia pelos outros caminhos: colinha do mural, tudo enviado sem conferir, failsafe e saída do computador no meio do dia. Junto rodam os testes de unidade
`test_collisions`, `test_characters`, `test_save` e `test_hints`.

## Casos de teste

| ID | Caso | Resultado |
|---|---|---|
| CT-01 | Janela do jogo inicializa | OK |
| CT-02 | Fonte do jogo cobre os acentos do português (16 de 16) | OK |
| CT-03 | Todos os arquivos de mídia usados pelo jogo existem (25 de 25) | OK |
| CT-04 | Mapa do escritório carregado na placa de vídeo | OK |
| CT-05 | Sprites das 8 direções do jogador carregados | OK |
| CT-06 | Frames do andar das 8 direções carregados | OK |
| CT-07 | Animação do andar percorre os 4 frames em ciclo | OK |
| CT-08 | Jogador consegue ir do spawn até o computador (72 passos) | OK |
| CT-09 | Jogador nasce livre, fora de qualquer obstáculo | OK |
| CT-10 | Jogador nunca entra em um obstáculo ao andar (20.000 passos) | OK |
| CT-11 | Jogador nunca sai dos limites do mapa | OK |
| CT-12 | Empurrar contra as 4 bordas não atravessa a parede | OK |
| CT-13 | Zona do computador só acende com o jogador em cima | OK |
| CT-14 | Redimensionar a janela mantém o jogador no mesmo ponto do mapa | OK |
| CT-15 | Fade in chega à opacidade total (alpha 255) | OK |
| CT-16 | Fade out chega à transparência total (alpha 0) | OK |
| CT-17 | Roteiro do computador íntegro (textos, opções e gabarito) | OK |
| CT-18 | Roteiro abre com uma tela de texto e fecha com o relatório do dia | OK |
| CT-19 | Jogador percorre o roteiro do início ao fim (5 chamados) | OK |
| CT-20 | Fim do roteiro encerra a tela do computador | OK |
| CT-21 | Menu abre em INICIAR, destravado | OK |
| CT-22 | Seleção do menu circula nos dois sentidos | OK |
| CT-23 | Confirmar guarda a opção escolhida e fecha o menu | OK |
| CT-24 | Abrir e fechar o menu várias vezes não acumula memória | OK |
| CT-25 | Partida começa no dia 1, em um dia jogável | OK |
| CT-26 | Estatísticas ocultas começam no valor base | OK |
| CT-27 | Tela de abertura termina sozinha e entrega o menu (283 quadros) | OK |
| CT-28 | Escolher CRÉDITOS abre a tela de créditos e ela permanece aberta | OK |
| CT-29 | Voltar dos créditos e tela desconhecida devolvem o jogador ao menu | OK |
| CT-30 | Escolher INICIAR no menu começa a partida | OK |
| CT-31 | Cartão do dia termina e o escritório aparece (10,1 s) | OK |
| CT-32 | Personagem atravessa o escritório até o computador (53 passos) | OK |
| CT-33 | Interagir com o computador abre a tela do quiz | OK |
| CT-34 | Jogador resolve todos os chamados e conclui o dia pelo relatório | OK |
| CT-35 | Texto do computador cabe na caixa, nos botões e na janela em 7 tamanhos | OK |
| CT-36 | Escolher SAIR pede o fechamento e mantém a janela viva para o save | OK |
| CT-37 | Alto contraste liga e desliga na tela de configurações | OK |
| CT-38 | Jogador consegue ir do spawn até o item da dica (246 passos) | OK |
| CT-39 | Examinar a dica abre o bilhete e não altera a pontuação | OK |
| CT-40 | Contornos seguem distinguíveis com protanopia e deuteranopia simuladas | OK |
| CT-41 | Brilho respeita os limites e altera a imagem | OK |
| CT-42 | Escolher CONFIGURAÇÕES abre a tela e ela permanece aberta | OK |
| CT-43 | Preferências voltam do arquivo (brilho, contraste e os volumes da trilha e dos efeitos) e arquivo inválido não quebra o jogo | OK |
| CT-44 | Concluir o quiz devolve o jogador ao mapa, andando e com a tarefa resolvida | OK |
| CT-45 | Jogador alcança a porta, encerra o dia e segue para o Flash do Dia 2, com o Dia 1 salvo | OK |
| CT-46 | Flash do Dia 2 só avança ao toque e abre o Dia 3, com a tarefa nova e o jogador na porta | OK |
| CT-47 | Resolver sozinho não exige abrir a IARA e cada chamado vale 10 pontos | OK |
| CT-48 | Conferir a IARA vale o mesmo que resolver sozinho, e pegar erro dela soma 5 e Percepção | OK |
| CT-49 | Enviar sem conferir não trava, vale 0, soma Automação e o erro aparece no relatório | OK |
| CT-50 | Erro mostra dica, abre nova tentativa e o acerto zera a contagem | OK |
| CT-51 | Terceiro erro seguido aciona o failsafe: a IARA conclui o que falta e o jogador não trava | OK |
| CT-52 | Colinha traz os 5 símbolos, começa fora do monitor e não altera a pontuação | OK |
| CT-53 | Contador mostra Dia 1 de 100 e ler o mural dá a colinha e registra a investigação, sem somar pontos ainda | OK |
| CT-54 | Colinha fica colada na moldura de baixo, no canto esquerdo do monitor, sem cobrir a janela da IARA | OK |
| CT-55 | Enviar sem conferir devolve o jogador ao mapa e o fim do dia conta que a IARA resolveu | OK |
| CT-56 | Failsafe passa pelo relatório e encerra o dia direto no cartão, e recomeçar não acumula pontos | OK |
| CT-57 | Chamado com CPF pede a tarja, que vai ao relatório sem mudar os pontos, e a chefia só pressiona | OK |
| CT-58 | Investigar soma 5 para quem resolveu, não conta duas vezes e soma Percepção em todo caso | OK |
| CT-59 | Sair do computador volta ao mapa sem concluir, e voltar retoma o mesmo ponto com os pontos certos | OK |
| CT-60 | Partida nova recomeça os chamados do início | OK |
| CT-61 | Avaliador acerta a tabela-verdade dos 5 conectivos e aplica modus ponens | OK |
| CT-62 | Mesa de triagem aceita uma única combinação, diz só quantos erros há e a IARA erra a isca | OK |
| CT-63 | Memória da IARA cai com o uso, a confiança sobe, e nova conversa recupera sem apagar o que vazou | OK |
| CT-64 | Calendário tem os 9 dias jogáveis do GDD, o Dia 2 é um flash e o Dia 4 abre um bloco de salto | OK |
| CT-65 | Avaliador reconhece equivalência, tautologia, contradição e silogismo válido | OK |
| CT-66 | Cada puzzle dos dias 3 a 100 tem gabarito calculado e único, sem múltipla escolha | OK |
| CT-67 | IARA acerta os dias 3 e 27, erra os outros com memória cheia e erra todos sem memória | OK |
| CT-68 | Treinos diferentes mudam o resultado da mini-IA, e o viés deixa a Periferia sem aprovação (CA3) | OK |
| CT-69 | Decisão do Dia 12 muda Automação ou Percepção (CA2), e dias delegados reduzem a memória inicial da IARA | OK |
| CT-70 | Os 4 finais saem das condições do GDD, sem sorte, em todas as combinações (CA6) | OK |
| CT-71 | Campanha passa pelos 100 dias em ordem: 9 jogáveis, 14 flashes e o resto em salto | OK |
| CT-72 | Investigar, conversar e fechar a prova leva ao Final D, com as 3 evidências e a Mariana | OK |
| CT-73 | Depois do final, SAIR PARA O MENU volta ao menu e INICIAR recomeça do Dia 1 sem herdar nada | OK |
| CT-74 | Três erros em qualquer puzzle acionam o failsafe, vão ao relatório e não contam como prova | OK |
| CT-75 | Save retoma no salto, no dia jogável com o roteiro certo e depois de um dia já encerrado (CA4) | OK |
| CT-76 | Botões das mesas de todos os dias cabem, com o texto legível, em 7 tamanhos de janela | OK |
| CT-77 | Todo chamado dos 9 dias jogáveis oferece resolver sozinho ou pedir à IARA, e o manual vale pontos (US03, PI2-226) | OK |
| CT-78 | Modo automático resolve na hora, nunca trava nem aciona o failsafe e vale 0 em todos os dias, com e sem memória e com e sem tarja (US03, PI2-227 e PI2-228) | OK |
| CT-79 | Sem falar com nenhum NPC, o jogador conclui os 9 dias jogáveis e chega ao final: anda desviando dos NPCs, e no computador e na porta nenhum NPC toma o ESPAÇO (US14, PI2-251) | OK |
| CT-80 | Configurações escolhidas (contraste, brilho, música, efeitos e tela cheia) seguem valendo no menu, no cartão do dia, no escritório, no computador e ao reabrir a tela (US20, PI2-281) | OK |
| CT-81 | Volume da trilha e dos efeitos são independentes, ficam entre 0 e 1, e um `iara.ini` antigo, com um volume só, continua valendo para os dois (US20, PI2-279) | OK |
| CT-92 | A trilha tem uma mistura por momento: menu sozinho, escritório calmo ou tenso (a soma das duas faixas não muda com a tensão), faixa própria no quiz e trilha abafada no flash e no salto puro (US15, PI2-231 e PI2-259) | OK |
| CT-93 | A troca de faixa é gradual nos dois sentidos, dura o tempo do fade (0,8 s) sem pulo nem passar do alvo, e o contexto da trilha é guardado (US15, PI2-260) | OK |
| CT-94 | Passos tocam enquanto o jogador anda e param quando ele para (US16, PI2-262) | OK |
| CT-95 | Sair pela porta de vidro toca o som de porta (US16, PI2-263) | FALHA ([BUG-39](bugs.md#bug-39)); corrigido na `develop` em 24/11/2026 (merge `aeefb3d`), a reexecutar |
| CT-96 | O ambiente do escritório toca sem parar, inclusive por baixo da tela do quiz (US16, PI2-264) | OK |
| CT-97 | Interagir com o computador na tela do quiz toca o som de teclado (US16, PI2-264) | FALHA ([BUG-40](bugs.md#bug-40)); corrigido na `develop` em 24/11/2026 (merge `aeefb3d`), a reexecutar |
| CT-98 | Quando um NPC começa a falar toca um som curto de fala (US16, PI2-265) | FALHA ([BUG-41](bugs.md#bug-41)); corrigido na `develop` em 24/11/2026 (merge `aeefb3d`), a reexecutar |
| CT-99 | Os sprites dos 7 NPCs seguem a pasta e os nomes de `load_walk_frames` e carregam no jogo (US17, PI2-269) | OK |
| CT-100 | Flash do dia, salto puro e os 4 finais têm arte própria (US17, PI2-267 e PI2-268) | FALHA ([BUG-42](bugs.md#bug-42)) |
| CT-101 | Nenhuma estatística oculta aparece como número na tela do escritório (US10, PI2-236) | OK |
| CT-102 | O escritório reage às escolhas do jogador, não só ao dia (US10, PI2-237) | FALHA ([BUG-43](bugs.md#bug-43)) |
| CT-103 | A tensão da trilha e o cenário sobem dia a dia, começando calmos, sem som de susto (US13) | OK |
| CT-104 | Em todo dia jogável um NPC (nunca a IARA) dá a dica, e conversar não muda nenhum ponto (US04, PI2-202) | OK |
| CT-105 | Manual com dica vale mais que manual sem dica, que vale mais que a IARA; os pontos acumulam e um dia isolado não muda o final (US11, PI2-168) | OK |
| CT-106 | Depois do final da campanha, JOGAR NOVAMENTE recomeça do Dia 1 no mesmo save, sem herdar nada, e SAIR pede confirmação (PI2-318) | OK |
| CT-107 | No fim de uma partida da Sobrevivência, MENU DA SOBREVIVÊNCIA volta ao início do modo, com JOGAR marcado, e SAIR PARA O MENU leva ao menu (PI2-318) | A executar |

## Evidência da US14: ignorar os NPCs

O CT-79 joga a campanha inteira sem nunca conversar com um NPC. Em cada um dos 9 dias
jogáveis, o jogador anda da entrada até o computador e do computador até a porta
desviando dos NPCs que barram a passagem, e para em um ponto onde nenhum NPC está
perto: ali o ESPAÇO abre o computador ou a porta, e não um diálogo. Nenhuma conversa
abre no caminho e todo dia termina salvo. As imagens são do Dia 1, geradas pela
própria execução: no computador e na porta, com o Anderson oferecendo a dica do dia,
ignorada.

![Jogador no computador do Dia 1, com os NPCs no escritório](evidencias/us14-computador-sem-npc.png)

![Jogador na porta do Dia 1, ignorando a dica do Anderson](evidencias/us14-porta-sem-npc.png)

## Evidência do percurso

O CT-08 procura um caminho do spawn até o computador dando um passo de jogador por
vez, com as funções de colisão reais. A imagem abaixo é gerada pela própria execução
do teste: verde é o spawn, azul é o caminho encontrado, laranja são os 25 obstáculos
do escritório e amarelo é a zona de interação do computador.

![Percurso do jogador do spawn até o computador, com as hitboxes de colisão](evidencias/percurso-e-colisoes.png)

O bloco 3 vai além e roda a partida na tela: abertura, menu, cartão do dia,
caminhada pelo escritório e entrada no computador. A imagem abaixo é um quadro
capturado pelo próprio teste, com o personagem parado em frente ao computador e a
seta de interação acesa.

![Personagem em frente ao computador no escritório, durante a execução do teste](evidencias/escritorio-em-jogo.png)

O bloco segue até o computador e resolve os cinco chamados, na cena com o
escritório ao fundo, a mesa, o monitor e o desktop. Foi nesta captura que apareceu
o [BUG-08](bugs.md#bug-08), já corrigido: o enunciado vazava para fora da caixa.

![Primeiro chamado respondido, com o ícone de acerto](evidencias/quiz-respondido.png)

Concluídos os chamados, a seta passa para a porta de vidro, e sair por ela mostra o cartão de fim do dia.

![Personagem em frente à porta de vidro, com a seta indicando a saída](evidencias/saida-pela-porta.png)

![Cartão de fim do Dia 1](evidencias/fim-do-dia.png)

Os outros caminhos do dia também geram evidência: a sugestão da IARA, a conferência no manual, a tarja de CPF, o relatório do dia, a dica depois de um erro, a colinha pega no mural e o failsafe do terceiro erro.

![Sugestão da IARA, com os botões Conferir e Enviar sem conferir](evidencias/sugestao-da-iara.png)

![Conferência das afirmações da IARA com o trecho do manual](evidencias/conferindo-a-iara.png)

![Chamado com CPF: tarjar antes de enviar à IARA](evidencias/tarja-de-cpf.png)

![Relatório do dia depois de enviar tudo sem conferir](evidencias/relatorio-do-dia.png)

![Resposta errada com a dica e o botão Tentar de novo](evidencias/erro-com-dica.png)

![Colinha colada no canto inferior esquerdo do monitor](evidencias/colinha-no-monitor.png)

![Terceiro erro seguido: a IARA assume o que falta](evidencias/failsafe-terceiro-erro.png)

![Cartão de fim do dia depois do failsafe](evidencias/fim-do-dia-failsafe.png)

![Flash do Dia 2](evidencias/flash-do-dia-2.png)

![Dia 3: tabela-verdade na mesa de triagem](evidencias/dia-3-mesa.png)

![Dia 12: equivalências lógicas na conciliação](evidencias/dia-12-mesa.png)

![Dia 41: treino da mini-IA com quantificadores](evidencias/dia-41-enviada.png)

![Dia 100: prova por contradição](evidencias/dia-100-mesa.png)

![Escritório alagado no Dia 89](evidencias/escritorio-no-dia-89.png)

![Mesa de triagem do chamado com símbolos lógicos](evidencias/mesa-de-triagem.png)

![Envio da mesa com um destino errado: o jogo diz quantos, não quais](evidencias/triagem-com-erro.png)

![IARA com pouca memória, confiante e errada](evidencias/iara-sem-memoria.png)

![Conferência sem a página citada: o jogador procura no manual](evidencias/procurando-no-manual.png)

![Botão de sair na barra de tarefas, ao lado da cobrança da chefia](evidencias/sair-do-computador.png)

## Bugs encontrados

Oito problemas, três pegos pelos testes automatizados e cinco por inspeção do código
durante a escrita da suíte. O detalhamento e o texto pronto para abrir cada issue
estão em **[bugs.md](bugs.md)**.

| ID | Problema | Gravidade | Como foi achado |
|---|---|---|---|
| [BUG-01](bugs.md#bug-01) | Fade in para em alpha 250 e nunca fica 100% opaco | Baixa | CT-15 |
| [BUG-02](bugs.md#bug-02) | Voltar ao menu vaza memória sem limite (~7 MB por volta) | **Alta** | CT-24 |
| [BUG-03](bugs.md#bug-03) | `unload_office()` libera a textura do jogador duas vezes | Média | Inspeção |
| [BUG-04](bugs.md#bug-04) | `unload_game_loop()` e `unload_computer_loop()` nunca são chamadas | Baixa | Inspeção |
| [BUG-05](bugs.md#bug-05) | `close_pre_menu()` desenha fora do par `BeginDrawing`/`EndDrawing` | Baixa | Inspeção |
| [BUG-06](bugs.md#bug-06) | `PERSONAGENS_PATH` em minúsculo quebra o jogo fora do Windows | Média | Inspeção |
| [BUG-07](bugs.md#bug-07) | Pré-menu nunca descarrega as imagens da memória RAM | Média | Inspeção |
| [BUG-08](bugs.md#bug-08) | Texto do quiz vaza para fora da caixa e dos botões (corrigido) | Média | CT-35 |
| [BUG-09](bugs.md#bug-09) | Rótulos das mesas vazam dos botões (corrigido) | Média | Medição, CT-76 |
| [BUG-10](bugs.md#bug-10) | Falha ao trocar o save pode perder o progresso (corrigido) | Média | Inspeção, `test_save` |
| [BUG-11](bugs.md#bug-11) | Fundo do cartão do dia é carregado e nunca desenhado (corrigido) | Baixa | Inspeção |
| [BUG-12](bugs.md#bug-12) | Menu não tem como começar uma partida nova (aberto) | Média | Inspeção |
| [BUG-13](bugs.md#bug-13) | Suíte de testes deixou de compilar depois do áudio (corrigido) | Alta | Execução da suíte |
| [BUG-14](bugs.md#bug-14) | "Enviar sem conferir" esperava a IARA terminar de escrever (corrigido) | Média | Inspeção, US03 |

Do BUG-01 ao BUG-11 estão corrigidos na `develop`, e o status de cada um fica em [bugs.md](bugs.md). Nenhum deles impedia jogar: o jogo abre, o menu funciona, o
personagem anda, colide e chega ao computador, e o quiz vai até o fim.

## O que a suíte ainda não cobre

**Entrada de teclado e mouse de verdade**: a raylib não permite injetar teclas, então
os testes chamam as mesmas funções de movimento que `handle_player_input()` chama,
substituindo só a leitura do teclado — o mapeamento tecla → direção continua sendo
verificado à mão. Pelo mesmo motivo, o mouse preso à tela do monitor, a tecla F11, a caixa
de tela cheia e o arraste da barra de brilho também são verificados à mão: os testes desligam a captura para não prender o mouse
de quem os executa. Os cliques no quiz e na escolha do modo chamam as mesmas funções dos botões, sem passar pelo mouse. **Aparência**: os testes provam que as texturas carregam e que as
posições batem, não que a tela está legível. **Telas não implementadas**: dia de
flash e dia de salto não têm o que testar. O CT-29 verifica, para os créditos, a
volta ao menu com uma tecla simulada (só nesse ponto a leitura de teclado é
substituída, e o resto da tela é o código real) e que uma tela desconhecida também
devolve o jogador ao menu. **Haskell**: as regras puras de PIF ficam de fora.

O roteiro para gravar o screencast desta execução está em
[roteiro-screencast.md](roteiro-screencast.md).


## PI2-224 — vidro e fachada inferior (02/11/2026)

Os dois painéis inferiores e a porta de entrada permitem caminhar atrás do vidro.
A personagem também entra parcialmente atrás dos trechos opacos da fachada,
respeitando a mesma profundidade máxima dos vidros. O limite físico inferior
coincide com a linha de baixo da porta (y=808 no asset, referência y=369,5), em toda
a largura do mapa. Não é permitido afundar no rodapé ou na placa CISSA. As plantas
e jardineiras têm bloqueio em toda a área visível, incluindo vasos e folhagem;
as jardineiras inferiores ocupam também a parte inferior dos vasos, antes ausente.
As salas da direita e os móveis mantêm seus bloqueios. A porta oferece passagem visual, sem transição para outro mapa.

`collision_tile` distingue `TILE_SOLID` e `TILE_GLASS`; o vidro fornece somente
sua base como retângulo bloqueante. `collides_with_tiles` oferece a consulta
tipada e `collides_with_any`/`move_axis` preservam as assinaturas existentes.
A superfície visível é definida em `glass_surface_reference`, separadamente
da profundidade física em `glass_reference`. F1 mostra os bloqueios efetivos.

A cena e a personagem são desenhadas em uma RenderTexture. Um shader GLSL 330
aplica 12% de azul somente nas superfícies de vidro, sem deslocar pixels e sem
usar tempo ou ondas. Os reflexos fixos reutilizam o asset; molduras, divisória
da porta, rodapés, pilares e parede central são redesenhados à frente. Dicas de
controle e seta ficam fora do efeito. A textura intermediária é recriada ao
redimensionar e, junto do shader, é liberada ao sair do escritório ou encerrar o
jogo. Se o shader não estiver disponível, reflexos e oclusão continuam.

Validação: build completo sem diagnósticos do compilador; testes de unidade de
colisão aprovados; testes gráficos VID-01 a VID-08 em 800×450, 1280×720,
1366×768, 1920×1080 e 1024×768:

| Caso | Verificação |
|---|---|
| VID-01 | Entrar atrás dos painéis, porta e pilares sem colidir com a fachada |
| VID-02 | Movimento bloqueado ao tentar ultrapassar a base inferior |
| VID-03 | Pixels alterados no vidro e preservados fora das superfícies |
| VID-04 | Molduras redesenhadas sobre a parte sobreposta da personagem |
| VID-05 | Quadros idênticos com a personagem parada, mesmo após decorrer tempo |
| VID-06 | Varredura da fachada com passos verticais e diagonais sem ultrapassar a linha inferior da porta |
| VID-07 | Plantas e jardineiras bloqueiam os quatro lados e a parte inferior dos vasos |
| VID-08 | Personagem permanece visível no piso entre pilares e jardineiras, nos dois lados |

A suíte completa manteve as falhas preexistentes CT-15 (fade in), CT-24
(memória do menu) e CT-35 (layout do quiz). Na execução completa anterior, com sete casos do vidro, os testes
de sistema somaram 39/42 aprovados. Após a correção visual, o bloco 1 foi
executado novamente: 23/24 aprovados, com somente CT-15 reprovado; os oito
casos VID passaram nas cinco resoluções. O VID-08 falhou antes da correção e
passou depois, confirmando a regressão visual. Os três conjuntos de unidade passaram.

Os recortes opacos da parede central começam na sua borda real, em y=808 no
asset. A faixa de piso acima dela não é redesenhada sobre a personagem. Essa
correção altera somente a oclusão visual; as colisões aprovadas permanecem iguais.

![Personagem inteira no piso entre a jardineira e o pilar](evidencias/personagem-no-piso.png)

![Personagem atrás do painel inferior direito](evidencias/vidro-inferior.png)

![Personagem atrás do vidro da porta](evidencias/vidro-porta.png)

![Limite de colisão alinhado à base da porta, destacado em vermelho](evidencias/parede-inferior.png)

Para conferir manualmente, caminhe para baixo diante dos painéis, da porta e
dos dois pilares inferiores. A personagem deve aparecer através do vidro e
ficar parcialmente oculta pelas áreas opacas sem ultrapassar a base da porta;
a fachada deve permanecer estática. Nenhuma planta ou jardineira pode ser atravessada. As superfícies,
as bases físicas e a camada de primeiro plano devem ser revistas se `office.png`
mudar. As salas de vidro da direita permanecem fora do escopo desta tarefa.
