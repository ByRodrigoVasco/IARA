#ifndef SV_RULES_H
#define SV_RULES_H

/*
 * Regras puras do Modo Sobrevivência: números e fórmulas, sem Raylib e sem janela.
 * Ficam separadas para os testes automáticos rodarem sem abrir o jogo.
 */

#include <stdbool.h>

#define SV_CURVA_SECONDS 600.0f // Referência da curva de dificuldade de um ciclo (atos I a V); não é mais o fim da partida
#define SV_ACT_SECONDS 150.0f   // O ato I tem 2:30 de ondas (começo mais calmo); os outros têm SV_ACT_SECONDS_LATER. Depois surge o chefe do ato
#define SV_ACT_SECONDS_LATER 120.0f   // Passo 37: do ato II em diante (e em cada ciclo da Hora Extra) o ato tem 2:00 de ondas
/*
 * Velocidade do jogo (passo 38). O botão TEMPO mostra x1, x2 e x3. O "x1" corre a SV_TIME_SCALE_X1 vezes o tempo real (1,25); o x2 e o x3 são
 * exatos (2 e 3). Todo o tempo de jogo (física, recargas, avisos de chefe, relógio da partida e animações do jogo) anda pelo dt escalado; menus,
 * pausa e áudio seguem o tempo real. O relógio da tela mostra tempo de jogo: no x1 ele avança 1,25 s a cada segundo real.
 */
#define SV_TIME_SCALE_X1 1.25f
float sv_time_scale_factor(int scale);                 // Quantos segundos de jogo passam por segundo real: 1,25 / 2 / 3 (fora da faixa vale como x1)
int sv_time_scale_steps(int scale);                    // Quantos passos de simulação por quadro: 1 no x1 (um passo maior) e 2 / 3 nos outros
float sv_time_scale_step_dt(int scale, float dt);      // O dt de cada passo: dt do quadro x fator / passos

#define SV_ACT_COUNT 5          // Atos de um ciclo (I a V); na Hora Extra a contagem continua (VI, VII...)
#define SV_CYCLE_STEP 0.50f     // A cada ciclo da Hora Extra, as ondas somam +50% sobre a base (a vida dos chefes tem a própria regra, sv_boss_hp_mult)
#define SV_BASE_HP 100.0f       // "Vida base": o teto de dano dos chefes é percentual dela
#define SV_BOSS_HIT_CAP 0.30f   // Nenhum golpe de chefe passa de 30% da vida base
#define SV_PLAYER_DAMAGE_MULT 1.12f  // Passo 28: +12% de dano para todos os personagens, por cima do bônus de cada um
#define SV_BASE_DAMAGE 0.92f    // Dano dos poderes sem upgrade nenhum
#define SV_CHIP_XP_MULT 1.5f    // XP de cada chip de inimigo (comum e Chamado): +25% no passo 37 (atos de 2:00) e +50% no passo 39 (menos inimigos ao mesmo tempo)
#define SV_BASE_XP 0.95f        // XP ganho sem upgrade nenhum
#define SV_STRONG_ENEMY 3       // Do nível 3 para cima o inimigo sempre solta o chip de XP e pode soltar marmita
#define SV_WEAK_CHIP_PERCENT 75 // Chance (%) de um inimigo de nível 1 ou 2 soltar o chip de XP

// Os 5 chefes, na ordem em que aparecem.
typedef enum { BOSS_IMPRESSORA, BOSS_MODELO, BOSS_DIEGO, BOSS_RENE, BOSS_IARA, BOSS_COUNT } SvBossId;

// Vida total de cada chefe na base (ciclo 1).
float sv_boss_hp(SvBossId boss);

/*
 * Atos. O ato (contado de 0: ato I = 0, VI = 5...) dura 2:30 de ondas no ato I e 2:00 nos outros (passo 37), e então surge o chefe dele. O ato seguinte só
 * começa quando o chefe morre. O fim do jogo é derrotar a IARA (chefe do ato V); depois vem a Hora Extra, que repete
 * os 5 chefes em ciclos cada vez mais fortes.
 */

// O chefe do ato (0 a 4, repete a cada ciclo: o ato VI é a Impressora de novo).
SvBossId sv_act_boss(int act);

// A posição do ato dentro do ciclo, de 0 a 4 (a tabela de nascimentos, a música e a luz usam esta).
int sv_act_slot(int act);

// O ciclo do ato, de 1 em diante: 1 = atos I a V, 2 = atos VI a X...
// É o ponto único para o passo 5 dar golpes extras e janelas mais curtas aos chefes repetidos.
int sv_act_cycle(int act);

// Multiplicador do ciclo: 1,0 no primeiro, 1,5 no segundo, 2,0 no terceiro...
float sv_cycle_mult(int cycle);

// Multiplicador da vida do chefe no ciclo (passo 16): 1,0 no primeiro ciclo; 2,0 no primeiro ciclo da Hora Extra (ciclo 2);
// depois sobe 50% da base por ciclo (2,5 no ciclo 3, 3,0 no 4...). Só a vida do chefe: os inimigos comuns seguem sv_cycle_mult.
#define SV_BOSS_HP_EXTRA_FIRST 2.0f
float sv_boss_hp_mult(int cycle);

// Na Hora Extra (ciclo 2 em diante) os chefes já nascem em fúria.
bool sv_boss_born_in_rage(int cycle);

// Vida do chefe no ato informado (a base do chefe vezes o multiplicador de vida do ciclo do ato, sv_boss_hp_mult).
float sv_boss_hp_for_act(int act);

// Segundo da partida em que o ato começa se os chefes anteriores caíssem sem luta (só para a bancada do debug).
float sv_act_nominal_start(int act);

// Segundos de ondas do ato antes de o chefe surgir: SV_ACT_SECONDS no ato I (act 0) e SV_ACT_SECONDS_LATER nos demais (passo 37).
float sv_act_seconds(int act);

// Texto do ato: "ATO I", "ATO VI"... (act contado de 0). O texto cabe em 24 bytes.
void sv_act_label(int act, char *out, int size);

// Tempo da curva de dificuldade (0 a SV_CURVA_SECONDS) no ato e no segundo dentro dele. Sobe de forma contínua durante
// os 2:30 do ato e fica parado na luta com o chefe: quem demora não recebe ondas piores. Reproduz a curva de antes
// para quem derrota cada chefe no tempo normal. Do ato VI em diante fica em SV_CURVA_SECONDS (o fim do ato V), sem voltar ao início; só o multiplicador do ciclo (abaixo) sobe.
float sv_curve_seconds(int act, float seconds_in_act);

// Quantos inimigos por segundo nascem no ato, no segundo dentro dele. Inclui o multiplicador do ciclo.
// No ato I (passo 18) é o inverso do intervalo de nascimento do começo (sv_start_spawn_interval).
float sv_spawn_rate(int act, float seconds_in_act);

// Calmaria antes da IARA (passo 22): nos últimos SV_IARA_CALM_SECONDS do ato da IARA (o V e, na Hora Extra, o de cada ciclo) não nasce
// inimigo novo; ficam só os eventos do ato, para o jogador limpar o que sobrou. Depois que a IARA surge o fluxo é 25%, como antes.
#define SV_IARA_CALM_SECONDS 24.0f   // Passo 37: era 30 s dos 150 s do ato (20%); com 120 s o mesmo quinto são 24 s
bool sv_calm_before_iara(int act, float seconds_in_act);

/*
 * Começo menos lotado (passo 18), na linha do Mad Forest do Vampire Survivors: no ato I do ciclo 1 não há fluxo fixo
 * de nascimentos, e sim "mínimo em tela + intervalo". O jogo garante o mínimo de inimigos vivos (repondo aos poucos) e,
 * acima dele, faz nascer um Chamado por intervalo, sem grupos. Os atos II em diante e a Hora Extra seguem a curva de antes.
 */
#define SV_START_ENEMY_CAP 60           // Teto de inimigos vivos no ato I (nos outros atos é sv_enemy_cap)
#define SV_START_REFILL_RATE 4.0f       // Quantos inimigos por segundo o jogo repõe até o mínimo em tela
#define SV_START_CHAMADO_HP 3.5f        // Vida do Chamado no ato I: morre em um golpe do poder inicial mais fraco (Não Perturbe, 3,68 por golpe)
#define SV_START_MAGNET_MULT 1.3f       // Raio de coleta dos itens no ato I (+30%), para pegar o XP no meio da multidão
#define SV_GEM_MERGE_COUNT 30           // Com tantos chips de XP no chão, o chip novo se junta a um vizinho
#define SV_GEM_MERGE_RADIUS 70.0f       // Distância máxima (px) para o chip novo se juntar a um que já está no chão

// O ato tem o começo suave? Só o ato I do ciclo 1 (act 0); o ato VI da Hora Extra usa a mesma tabela de inimigos, mas a curva de sempre.
bool sv_start_flow(int act);

// Mínimo de inimigos em tela no ato I, no segundo dentro dele: 10 no começo, 15 no primeiro minuto, 30 no segundo,
// 50 de 2:00 até o chefe. Fora do ato I devolve 0 (sem mínimo).
int sv_start_min_alive(int act, float seconds_in_act);

// Segundos entre um nascimento e o seguinte no ato I: 1 s, e 0,5 s de 2:00 até o chefe. Fora do ato I devolve 0.
float sv_start_spawn_interval(int act, float seconds_in_act);

// Multiplicador da vida dos inimigos. Inclui o multiplicador do ciclo.
float sv_enemy_hp_scale(int act, float seconds_in_act);

// Passo 26: começo mais leve. Velocidade do Chamado (px/s, o jogador anda a 78), vida base do Esvaziado e Chamados da Caixa de entrada no ato I.
#define SV_CHAMADO_SPEED 46.0f
#define SV_ESVAZIADO_BASE_HP 20.0f
#define SV_CAIXA_BASE_COUNT 12

// Multiplicador de vida só do Esvaziado, por cima da curva do tempo: x1,0 no ato I, 1,3, 1,6, 1,8 e 2,0 no V.
// Vale a posição do ato no ciclo (a Hora Extra repete a tabela: o ato VI é x1,0 de novo, e o ciclo entra por sv_enemy_hp_scale).
float sv_esvaziado_hp_mult(int act);

// Chamados que a Caixa de entrada solta, antes do multiplicador do ciclo (passo 34): 12 no ato I e menos a cada ato (9, 8, 7, 6),
// porque cada Chamado de ato avançado é mais forte. Pela posição do ato no ciclo.
int sv_caixa_base_count(int act);

/*
 * Passo 34: o Chamado fica mais forte a cada ato e aparece em menor quantidade, para limpar a tela e abrir espaço para os inimigos novos.
 * O nível (tier) do Chamado vem do ato em que ele nasce: 0 no ato I (normal), 1 no II (laranja), 2 no III (roxo) e 3 do IV em diante
 * e na Hora Extra (dourado). A vida, o dano, o XP e um pouco da velocidade sobem com o nível, por cima das curvas de sempre.
 */
#define SV_CHAMADO_TIERS 4
#define SV_CHAMADO_GROUP_MAX 2          // Chamado em grupo, do ato II em diante: de 1 a 2 (antes 1 a 4)

/*
 * Passo 34b: só 1 Chamado em cada 4 nasce forte (do ato II em diante). Os outros nascem como o Chamado do ato I: nível 0, sem os
 * multiplicadores e sem destaque. O forte tem o nível do ato (sv_chamado_tier) e uma tinta leve no cabeçalho.
 */
#define SV_CHAMADO_FORTE_CHANCE 0.25f

// O Chamado que nasce agora é forte? roll é um sorteio em [0, 1). Nunca no ato I (onde o nível do ato é 0).
bool sv_chamado_forte(int act, float roll);

// O nível do Chamado que nasce agora: o do ato se for forte, senão 0.
int sv_chamado_spawn_tier(int act, float roll);

int sv_chamado_tier(int act);
float sv_chamado_hp_mult(int tier);
float sv_chamado_damage_mult(int tier);
float sv_chamado_xp_mult(int tier);
float sv_chamado_speed_mult(int tier);

// Notificação (passo 34): mais lenta e com menos dano que antes (era 68 px/s e 5 de dano).
#define SV_NOTIFICACAO_SPEED 56.0f
#define SV_NOTIFICACAO_DAMAGE 4.0f

// Multiplicador do dano dos inimigos. Inclui o multiplicador do ciclo.
float sv_enemy_damage_scale(int act, float seconds_in_act);

// XP necessário para sair do nível indicado (o primeiro nível é 1).
// Curva do passo 6: 8 + 10 x nível + nível²/4. Mira em chegar perto do nível 10, 20, 30, 40 e 50 ao fim dos atos I a V
// (conta no plano, Parte 7); a Colinha e o upgrade de XP aceleram, o Auditor não dá mais nível.
int sv_xp_to_next(int level);

// XP acumulado para chegar ao nível indicado (a soma de sv_xp_to_next dos níveis anteriores; o nível 1 vale 0).
int sv_xp_total_for_level(int level);

// Upgrades permanentes comprados com o Banco de Horas.
typedef enum
{
    UPG_VIDA, UPG_DANO, UPG_VELOCIDADE, UPG_RECARGA, UPG_AREA,
    UPG_IMA, UPG_XP, UPG_ARMADURA, UPG_RECOMECO, UPG_COUNT
} SvUpgradeId;

int sv_upgrade_max(SvUpgradeId id);

// Preço do próximo nível, ou -1 se já está no máximo. Os primeiros níveis são baratos e fortes; os últimos, caros e pequenos.
int sv_upgrade_cost(SvUpgradeId id, int current_level);

// Efeito acumulado do upgrade no nível informado (0 a sv_upgrade_max; fora da faixa vale o limite). Os ganhos diminuem a cada nível.
//   VIDA: pontos de vida somados | DANO: soma ao dano base (SV_BASE_DAMAGE) | VELOCIDADE, AREA, IMA, XP: fração somada (0,16 = +16%)
//   RECARGA: fração da recarga que some (0,20 = -20%) | ARMADURA: fração do golpe que some (0,12 = -12%) | RECOMECO: 1 quando comprado
float sv_upgrade_effect(SvUpgradeId id, int level);

// Tudo o que custa comprar todos os níveis de um upgrade, e de todos os upgrades.
int sv_upgrade_total_cost(SvUpgradeId id);
int sv_upgrade_all_cost(void);

// Reembolso do Banco de Horas (passo 6): os saves antigos (sem "versao" no arquivo) tinham outros preços e outros efeitos.
// Devolve quanto custou chegar ao nível informado pelos preços ANTIGOS (nível acima do máximo antigo vale o máximo antigo).
int sv_upgrade_legacy_spent(SvUpgradeId id, int level);

/*
 * Moedas do Banco de Horas por ato concluído (passo 6). O ato conta quando o chefe dele cai; o tempo de partida não rende mais
 * moeda (as partidas ficaram longas). Os valores sobem com o ato (I a V) e, na Hora Extra, vezes o multiplicador do ciclo.
 * Quem recebe é a partida (sv_run.coins), que também guarda as moedas do chão; na dupla o total continua num só lugar.
 */
#define SV_WIN_COINS 300   // Vitória (derrotar a IARA)

// Moedas do ato de índice act (de 0: ato I = 0), pagas quando o chefe cai.
int sv_act_coin_reward(int act);

// Soma das moedas dos primeiros "acts_done" atos concluídos.
int sv_act_coins_total(int acts_done);

// Dano de cada golpe de chefe em pontos de vida: percentual da vida base, nunca acima do teto.
float sv_boss_hit_damage(float percent_of_base_hp);

// O mesmo golpe aplicado a um jogador com a vida máxima informada: o golpe é percentual da vida MÁXIMA dele
// (hit é o dano numa vida de referência de SV_BASE_HP, ou seja, hit = % da vida máxima), nunca acima do teto de SV_BOSS_HIT_CAP.
// Aplicado antes da armadura, que já é em % com teto de 50%.
float sv_boss_hit_on_max_hp(float hit, float max_hp);

/*
 * Resistência e janela de vulnerabilidade dos chefes (passo 5 do rebalanceamento, Parte 1 do plano).
 * Fora da janela o chefe toma só uma fração do dano; dentro dela, 100% (o dano normal). A janela é aberta jogando a mecânica do chefe.
 * Valem para todos os chefes: a Impressora e a Modelo com resistência leve, Diego, Renê (a prova dele abre a janela) e IARA (os terminais abrem a janela) com resistência cheia.
 */
#define SV_BOSS_WINDOW_MULT 1.0f        // Dano dentro da janela (100%; o passo 11 baixou para 1,0, o passo 31 subiu para 1,5 e o passo 32 voltou a 1,0)
#define SV_BOSS_RESIST_FULL 0.25f       // Dano fora da janela (resistência cheia: Diego)
#define SV_BOSS_RESIST_LIGHT 0.50f      // Dano fora da janela da Impressora e da Modelo (o começo do jogo já está bom)
#define SV_BOSS_WINDOW_SECONDS 5.0f     // Duração da janela no primeiro ciclo (passo 31: 10 s; passo 32: 5 s)
#define SV_BOSS_WINDOW_CUT 0.15f        // A cada ciclo da Hora Extra a janela encurta 15% da duração base
#define SV_BOSS_WINDOW_MIN 3.0f         // Piso da duração da janela (passo 31: 6 s; passo 32: 3 s)
#define SV_BOSS_WINDOW_REARM 20.0f      // Passo 31 (10 s) e passo 32 (20 s): depois que a janela fecha, o chefe só pode ficar vulnerável de novo 20 s depois
#define SV_BOSS_RAGE_SECONDS 120.0f     // Depois de 2 min de luta o chefe entra em fúria (uma vez só; eram 3 min até o passo 15)
#define SV_BOSS_COMBO_MAX 2             // Máximo de golpes combinados extras por golpe na Hora Extra

// O chefe usa resistência, janela, fúria e golpes extras? (Todos, desde o passo 8b.)
bool sv_boss_has_window(SvBossId boss);

// Fração do dano que o chefe toma fora da janela: 0,5 (Impressora, Modelo), 0,25 (Diego, Renê e IARA).
float sv_boss_resist(SvBossId boss);

// Multiplicador de dano do chefe agora: 1,0 (dano normal) com a janela aberta, a resistência dele fora dela (1,0 se não usa janela).
float sv_boss_damage_mult(SvBossId boss, bool window_open);

// Duração de cada janela no ciclo: 5 s no ciclo 1, -15% da base por ciclo (4,25; 3,5; depois o piso de 3 s).
float sv_boss_window_seconds(int cycle);

// A janela do Renê também parte de 5 s (passo 31 subiu para 10 s, passo 32 voltou a 5 s). Cada ciclo encurta 15% da base, com piso de 3 s.
#define SV_BOSS_WINDOW_SECONDS_RENE 5.0f
float sv_boss_window_seconds_for(SvBossId boss, int cycle);

// Ajustes remotos (sv_ajustes.h): o mesmo cálculo com a duração do primeiro ciclo informada. A duração parte de base_seconds, encurta
// SV_BOSS_WINDOW_CUT por ciclo e nunca passa de 60% da base (o piso da Hora Extra). Com base_seconds = SV_BOSS_WINDOW_SECONDS dá o mesmo
// resultado de sv_boss_window_seconds_for.
float sv_boss_window_seconds_custom(float base_seconds, int cycle);

// O mesmo de sv_boss_damage_mult com o dano dentro da janela informado (o padrão é SV_BOSS_WINDOW_MULT).
float sv_boss_damage_mult_adj(SvBossId boss, bool window_open, float window_mult);

// Recarga da vulnerabilidade (passos 31 e 32): com "rearm" segundos ainda por passar desde que a janela fechou, o chefe pode abrir outra janela?
bool sv_boss_window_can_open(float rearm);

// Passa dt segundos da recarga (nunca abaixo de 0).
float sv_boss_window_rearm_tick(float rearm, float dt);

// A luta passou dos 120 s? (gatilho da fúria)
bool sv_boss_rage_due(float fight_seconds);

/*
 * Fúria da Impressora e da Modelo (passo 12): nos atos I e II a fúria não abre mais janela, só ataca.
 * Eles tomam a resistência de 50% o tempo todo, atacam mais rápido, com a área maior, e andam mais rápido
 * (sem passar da velocidade base do jogador, para ainda dar para fugir).
 */
#define SV_FURY_COOLDOWN_MULT 0.7f   // Recarga dos golpes 30% menor
#define SV_FURY_AREA_MULT 1.3f       // Área dos golpes (e do aviso) 30% maior
#define SV_FURY_SPEED_MULT 1.25f     // Velocidade de movimento 25% maior
#define SV_PLAYER_BASE_SPEED 86.0f   // Velocidade base do jogador em px/s (sem bônus; era 78 antes do passo 28); teto da velocidade do chefe na fúria

// A fúria deste chefe só ataca, sem janela de vulnerabilidade? (Impressora e Modelo)
bool sv_boss_rage_no_window(SvBossId boss);

// Recarga de um golpe na fúria: a do chefe vezes 0,7 na Impressora e na Modelo; igual nos outros ou fora da fúria.
float sv_boss_rage_cooldown(SvBossId boss, bool rage, float cooldown);

// Multiplicador da área dos golpes: 1,3 na fúria da Impressora e da Modelo, 1,0 no resto.
float sv_boss_rage_area(SvBossId boss, bool rage);

// Velocidade de movimento do chefe: na fúria da Impressora e da Modelo vale 1,25x, nunca acima da velocidade base do jogador (nem abaixo da que ele já tinha).
float sv_boss_rage_speed(SvBossId boss, bool rage, float speed);

// Sobreajuste da Modelo: ela mira onde o jogador estará. Se ele chega ao alvo previsto a mais de SV_SOBREAJUSTE_TOLERANCE px
// de distância (mudou de direção no último instante), ela errou e fica recalibrando (abre a janela).
#define SV_SOBREAJUSTE_TOLERANCE 48.0f
bool sv_boss_prediction_missed(float distance_to_prediction);

// Golpes combinados extras do chefe repetido: 0 no ciclo 1, 1 no ciclo 2, 2 do ciclo 3 em diante.
int sv_boss_combo_count(int cycle);

/*
 * Renê, "A Prova" (passo 19). O quadro acima da cadeira mostra uma sequência de cores (cada cor com o seu símbolo: círculo, triângulo,
 * quadrado, losango) e em volta da cadeira ficam casas coloridas no chão, uma por cor. O jogador fica parado em cima da casa da vez
 * (SV_PROVA_HOLD_SECONDS) para acendê-la; acertando a sequência toda sai o "Q.E.D.": um escudo cai e a janela abre. Ficar o tempo numa casa
 * que não é a da vez zera a sequência e o quadro sorteia outra ordem (sem outro castigo).
 */
#define SV_PROVA_COLORS 4              // Cores (e símbolos) das casas: uma casa por cor
#define SV_PROVA_MAX_PLATES 5          // As quatro casas, mais a gêmea da primeira cor na dupla
#define SV_PROVA_MAX_CHAIN 5           // Teto da sequência na Hora Extra
#define SV_PROVA_HOLD_SECONDS 1.0f     // Quanto ficar parado em cima da casa da vez
#define SV_PROVA_TILE_RADIUS 34.0f     // Quem está a menos disto do centro da casa está em cima dela
#define SV_PROVA_SWAP_SECONDS 5.0f     // Fúria: de quanto em quanto tempo as casas trocam de lugar
#define SV_PROVA_DECISION_PERCENT 20.0f // Decisão Final: cerca de 20% da vida máxima (passo 35: era 25)

// Quantas cores tem a sequência no ciclo: 3 no ciclo 1, 4 no ciclo 2, 5 do ciclo 3 em diante.
int sv_prova_chain_length(int cycle);

// A próxima cor da sequência: sorteada com roll (de 0 a 1), nunca igual à anterior (-1 = sem anterior). Sempre de 0 a SV_PROVA_COLORS - 1.
int sv_prova_next_color(int previous, float roll);

// A sequência é válida? Todas as cores no intervalo e nenhuma igual à vizinha.
bool sv_prova_sequence_ok(const int *colors, int count);

// A primeira cor da sequência exige as duas casas gêmeas cheias ao mesmo tempo, mas só na dupla e com os dois jogadores de pé (com o parceiro
// caído, quem sobrou não conseguiria pisar nas duas). vivos = quantos jogadores estão de pé; chain_next = índice da cor da vez (0 = a primeira).
bool sv_prova_need_both(bool duo, int vivos, int chain_next);

/*
 * Tabela-Verdade (passo 19): deixou de ser golpe do Renê e virou evento do mapa inteiro (do ato IV em diante e na Hora Extra). O chão
 * vira um xadrez de casas V e F (as casas têm o dobro do tamanho do jogador) que se invertem a cada 2 s; quem está numa F, passada a folga
 * depois de cada inversão, perde SV_TRUTH_PERCENT da vida máxima a cada SV_TRUTH_TICK segundos.
 */
#define SV_TRUTH_CELL 96.0f            // Lado de cada casa, em px
#define SV_TRUTH_FLIP_SECONDS 2.0f     // As casas V e F se invertem a cada 2 s
#define SV_TRUTH_GRACE 0.7f            // Depois de cada inversão a casa F ainda não machuca: tempo de sair
#define SV_TRUTH_TICK 0.7f             // A casa F machuca a cada 0,7 s em quem está nela
#define SV_TRUTH_PERCENT 3.0f          // Dano da casa F, em % da vida máxima

// A casa (col, row) da Tabela-Verdade é V na fase phase (0 ou 1)? Em xadrez: toda casa vizinha tem o valor oposto,
// então quem está numa F sempre tem uma V ao lado.
bool sv_truth_cell_true(int col, int row, int phase);

// A casa do mundo onde o ponto está (de 0, em casas de SV_TRUTH_CELL).
int sv_truth_cell_of(float coordinate);

// Fase do xadrez depois de elapsed segundos de evento, partindo de start (0 ou 1): inverte a cada SV_TRUTH_FLIP_SECONDS.
int sv_truth_phase(int start, float elapsed);

// Estamos na folga logo depois de uma inversão (a casa F ainda não machuca)?
bool sv_truth_in_grace(float elapsed);

// Falta quanto para a próxima inversão?
float sv_truth_flip_in(float elapsed);

/*
 * IARA, "Desligar a IARA" (passo 8b). Três terminais na arena: ficar 2 s parado em cima de um o desconecta e trava a IARA (a janela).
 * A luta tem três fases por vida (Assistente, Treinamento, Maré). Na Maré a água sobe a partir das bordas da arena e a área seca encolhe.
 */
#define SV_IARA_PHASE2_HP 0.66f          // Abaixo disto (fração da vida): fase 2, "Treinamento"
#define SV_IARA_PHASE3_HP 0.33f          // Abaixo disto: fase 3, "Maré"
#define SV_IARA_MAX_TERMINALS 3          // Terminais reais na arena (também o teto de terminais exigidos na Hora Extra)
#define SV_IARA_TERMINAL_SLOTS 5         // Vagas de terminal na arena: 3 reais mais até 2 falsos (passo 21)
#define SV_IARA_TERMINAL_BACK 20.0f      // Segundos até um terminal desconectado voltar
#define SV_IARA_TERMINAL_BACK_RAGE 10.0f // O mesmo na fúria
#define SV_IARA_PAIR_SECONDS 1.0f        // Dois terminais desconectados com até 1 s de diferença dão a janela maior (dupla)
// Passo 21: cada terminal real desligado trava a IARA numa janela que fecha quando ela perde 20% da vida máxima (30% no par) ou em 5 s
#define SV_IARA_WINDOW_SECONDS 5.0f      // Tempo limite da janela, para quem não acerta não ficar preso nela (passo 31: 10 s; passo 32: 5 s)
#define SV_IARA_WINDOW_PERCENT 20.0f     // Quanto da vida máxima ela perde na janela antes de fechar (o que passa disso não conta)
#define SV_IARA_PAIR_PERCENT 30.0f       // O mesmo para o par (dois terminais desligados com até 1 s de diferença)
#define SV_IARA_FALSE_HEAL_PERCENT 10.0f // Desligar um terminal falso cura a IARA em 10% da vida máxima (nunca acima dela)
#define SV_IARA_FALSE_BACK 5.0f          // O terminal falso desligado some e renasce em outro lugar depois deste tempo
// Puzzle dos cabos: ao entrar no terminal saem cabos emaranhados até tomadas em volta; um cabo pisca e o jogador segue o fio
#define SV_IARA_CABLES_MAX 4             // Cabos (e tomadas) no máximo, na Hora Extra
#define SV_IARA_SOCKET_DISTANCE 90.0f    // Distância das tomadas ao terminal
#define SV_IARA_SOCKET_RADIUS 26.0f      // Quem está a menos disto do centro da tomada está nela
#define SV_IARA_SOCKET_HOLD 0.5f         // Segundos na tomada para puxar o cabo (ou errar)
#define SV_IARA_SPARK_PERCENT 5.0f       // Faísca da tomada errada, em % da vida máxima
#define SV_IARA_INVERT_MAX 1.0f          // O Canto inverte os controles por no máximo 1 s (passo 35: era 1,5)
#define SV_IARA_CANTO_WARN 1.0f          // Aviso visual do Canto antes do anel
#define SV_IARA_WAVE_WARN 1.5f           // Aviso da Onda com rostos antes dela sair
#define SV_IARA_MAOS_WARN 0.8f           // Aviso das Mãos d'Água
#define SV_IARA_TIDE_SECONDS 100.0f      // A maré leva 100 s para ocupar tudo até o mínimo seco
#define SV_IARA_TIDE_DROP 0.25f          // Cada terminal desconectado baixa a maré em 25% (do total)
#define SV_IARA_WATER_TICK 2.0f          // Na água o jogador machuca de leve a cada 2 s
#define SV_IARA_WATER_PERCENT 2.0f       // O dano leve da água, em % da vida máxima (passo 35: era 3)
#define SV_IARA_COPIES 2                 // Alucinação Total: cópias da IARA
#define SV_IARA_COPY_DAMAGE 0.5f         // Os golpes das cópias valem a metade
#define SV_IARA_ARENA_W 1700.0f          // A arena da luta (retângulo em volta de onde a IARA surge)
#define SV_IARA_ARENA_H 1000.0f
#define SV_IARA_DRY_MIN_W 640.0f         // Área seca mínima (cabe o jogador, a dupla e os terminais)
#define SV_IARA_DRY_MIN_H 400.0f

// Retângulo simples (x, y é o canto de cima e da esquerda), para a arena e a área seca sem depender da Raylib
typedef struct { float x, y, w, h; } SvAreaRect;

// Fase da IARA (1, 2 ou 3) pela fração de vida que resta. Na Hora Extra (ciclo 2 em diante) a IARA repetida já começa na fase 2.
int sv_iara_phase(float hp_fraction, int cycle);
const char *sv_iara_phase_name(int phase);   // "ASSISTENTE", "TREINAMENTO" ou "MARÉ" ("" fora de 1 a 3)

// Terminais que precisam estar desconectados ao mesmo tempo para abrir a janela: 1 no ciclo 1, 2 no ciclo 2, 3 do ciclo 3 em diante.
int sv_iara_terminals_needed(int cycle);

// Quanto da vida máxima a IARA pode perder na janela de um terminal (em %): 20, ou 30 no par (dois terminais com até 1 s de diferença).
float sv_iara_window_cap_percent(bool paired);
bool sv_iara_pair_ok(float gap);

// Terminais falsos na arena (1; 2 na Hora Extra) e a vida da IARA depois de um falso ser desligado (cura 10% da máxima, sem passar dela).
int sv_iara_false_terminals(int cycle);
float sv_iara_false_heal(float hp, float max_hp);

// Cabos por terminal: 2 para puxar (3 na Hora Extra), entre 3 cabos emaranhados (4 na Hora Extra), um por tomada.
int sv_iara_cables_to_pull(int cycle);
int sv_iara_cables_shown(int cycle);

// Posição da tomada index de count, em volta do terminal (tx, ty), a partir do ângulo base (radianos).
void sv_iara_socket_pos(float tx, float ty, float base, int index, int count, float *x, float *y);

// Embaralha qual tomada cada cabo alcança (perm[cabo] = tomada), com um sorteio por cabo em [0, 1). Nunca devolve a ordem de saída: sempre há cruzamento.
void sv_iara_cable_shuffle(int *perm, int count, const float *rolls);

// Segundos até o terminal desconectado voltar: 20 s, ou 10 s na fúria.
float sv_iara_terminal_back(bool rage);

// Quanto o Canto inverte os controles: o pedido, limitado a 1,5 s.
float sv_iara_invert_seconds(float requested);

// A maré (0 = seca, 1 = no mínimo seco): sobe devagar e cada terminal desconectado a baixa.
float sv_iara_tide_rise(float level, float dt);
float sv_iara_tide_after_disconnect(float level);

// A área seca no nível da maré: do retângulo da arena (nível 0) ao mínimo seco (nível 1), sempre contendo o mínimo. min_dry deve estar dentro de arena.
SvAreaRect sv_iara_dry_rect(SvAreaRect arena, SvAreaRect min_dry, float level);

// O ponto está na água? (dentro da arena e fora da área seca)
bool sv_iara_in_water(SvAreaRect arena, SvAreaRect dry, float x, float y);

// Fator da recarga de cada golpe da IARA por fase: fase 1 um pouco mais lenta, fase 3 com o Canto (golpe 1) e as Mãos (golpe 3) mais frequentes.
float sv_iara_cooldown_scale(int phase, int pattern);

// Resposta Confiante (passo 20): uma escolha de verdade. Duas zonas grandes em lados opostos do jogador, à mesma distância; quando o aviso
// acaba, tudo fora das duas machuca uma vez. A verdadeira não faz nada, a falsa machuca a cada segundo e prende por pouco tempo.
#define SV_IARA_ANSWER_WARN 2.0f              // Aviso antes do pulso
#define SV_IARA_ANSWER_RADIUS 110.0f          // Raio das duas zonas (antes 70)
#define SV_IARA_ANSWER_DISTANCE 170.0f        // Distância de cada zona ao jogador: com raio 110 só falta entrar ~60 px
#define SV_IARA_ANSWER_OUTSIDE_PERCENT 7.0f   // O pulso de quem ficou fora das duas, em % da vida máxima, uma vez (passo 35: era 10)
#define SV_IARA_ANSWER_FALSE_PERCENT 4.0f     // A zona falsa, a cada segundo (passo 35: era 6)
#define SV_IARA_ANSWER_ROOT 0.5f              // A zona falsa também prende por 0,5 s
#define SV_IARA_ANSWER_REACH_SLACK 30.0f      // Folga somada ao alcance (o jogador pode estar a uma pequena distância a mais)
#define SV_IARA_HINT_SECONDS 7.0f             // A dica de abertura da luta ("fique parado nos terminais") fica na tela este tempo

// Centros das duas zonas: a verdadeira no ângulo dado e a falsa no oposto, ambas à distância SV_IARA_ANSWER_DISTANCE do ponto (px, py).
void sv_iara_answer_centers(float px, float py, float angle, float *safe_x, float *safe_y, float *fake_x, float *fake_y);

// O pulso machuca quem está fora das duas zonas (as distâncias são até o centro de cada uma).
bool sv_iara_answer_outside(float dist_safe, float dist_fake);

// Alcance da Resposta Confiante (dupla): o que o jogador anda no aviso na velocidade base mais o raio da zona e uma folga, contado do centro da
// zona mais próxima. Quem está mais longe que isso não teria como entrar a tempo e não leva o pulso. Hoje 78 x 2 + 110 + 30 = 296 px.
float sv_iara_answer_reach(void);

// Padrões de disparo que a IARA imita na fase 2 (um por tipo de poder do jogador)
typedef enum { ICOPY_VOLLEY, ICOPY_FAN, ICOPY_RING, ICOPY_ZONES, ICOPY_HOMING, ICOPY_SPIRAL, ICOPY_COUNT } SvIaraCopy;

// Personagens jogáveis. O primeiro está sempre liberado; os outros abrem com o progresso permanente.
typedef enum
{
    CH_ESTAGIARIO, CH_LAURA, CH_ANDERSON, CH_JULIO, CH_NICOLLAS, CH_VASCO, CH_ZITO, CH_JV, CH_LUCAS, CH_BAUDEL, CH_GUILHERME, CH_DANILO, CH_COUNT
} SvCharacterId;

typedef struct
{
    const char *folder;        // Pasta dos sprites em PERSONAGENS
    const char *name;
    const char *title;         // Cargo, em tom de brincadeira
    const char *ability_name;
    const char *ability_text;
    const char *unlock_text;   // Como liberar
    int start_weapon;          // Índice do poder inicial (mesma ordem de SvWeaponId)
    float hp_bonus;            // Soma na vida máxima
    float armor_bonus;         // Soma na armadura, em fração do golpe (0,08 = 8% menos dano)
    float speed_mult;          // Multiplicadores (1,0 = sem mudança)
    float cooldown_mult;
    float duration_mult;
    float magnet_mult;
    float xp_mult;
    float damage_mult;
    float crit_chance;         // 0 a 1; o golpe crítico causa o dobro de dano
    float coin_mult;           // Multiplica o Banco de Horas ganho ao fim da partida
    int coin_luck;             // Soma, em pontos percentuais, na chance de um inimigo soltar Banco de Horas
    bool free_revive;          // Começa com o Ctrl+Z já ativo
    float move_recharge;       // Poderes recarregam mais rápido enquanto o personagem anda (0,12 = 12%)
    float kill_heal;           // Vida recuperada a cada kill_heal_every inimigos derrotados
    int kill_heal_every;       // 0 = sem recuperação por abates
    int extra_colleagues;      // Colegas de Plantão a mais quando o personagem tem esse poder
    float pure_every;          // Função Pura: anula um golpe a cada tantos segundos (0 = não tem)
    float feedback_every;      // Feedback Imediato: ao levar um golpe, todos os poderes disparam na hora, no máximo a cada tantos segundos (0 = não tem)
    float area_mult;           // Multiplica a área dos poderes (1,10 = +10%); 0 = sem alteração (use sv_character_area_mult)
} SvCharacter;

// Multiplicador de área do personagem: 1,0 quando o campo não foi preenchido
float sv_character_area_mult(int id);

// Feedback Imediato: pronto quando o personagem tem a passiva (every > 0) e a recarga acabou (timer <= 0)
bool sv_feedback_ready(float every, float timer);

// Dados do personagem. Um id inválido devolve o Estagiário.
const SvCharacter *sv_character(int id);

// O progresso que libera personagens, poderes e conquistas
typedef struct
{
    int runs;          // Partidas jogadas
    int wins;          // Vezes que a IARA foi derrotada
    int best_seconds;  // Maior tempo de sobrevivência
    int kills;         // Inimigos eliminados no total
    int best_level;    // Maior nível alcançado em uma partida
    int run_kills;     // Mais inimigos eliminados em uma partida
    int run_bosses;    // Mais chefes derrotados em uma partida
    int best_act;      // Maior ato alcançado em uma partida (1 = ato I ... 6 = ato VI, a Hora Extra); libera os personagens que antes pediam tempo
    unsigned legacy;   // Passo 36: personagens que o save já tinha pelas regras antigas (bit = SvCharacterId); ninguém perde um personagem
} SvProgress;

// Se o personagem está liberado para o progresso informado: a regra nova OU o bit do legado.
bool sv_character_unlocked(int id, SvProgress progress);

// Só a regra nova (sem o legado) e só a regra de antes do passo 36.
bool sv_character_unlocked_now(int id, SvProgress progress);
bool sv_character_unlocked_old(int id, SvProgress progress);

// Quem as regras ANTIGAS liberariam com este progresso (um bit por personagem). Calculado uma única vez, ao abrir um save de versão menor que 3.
unsigned sv_legacy_unlocked_mask(SvProgress progress);

// Poderes sem dono que só saem nas cartas depois de uma conquista, do mais fácil para o mais difícil.
#define SV_LOCKED_POWERS 3

// O poder da conquista de índice 0 a SV_LOCKED_POWERS - 1, ou -1.
int sv_locked_power(int index);

// O objetivo que libera o poder, ou NULL se ele não depende de conquista própria.
const char *sv_weapon_unlock_text(int weapon);

// Peso do poder novo no sorteio das cartas: quanto mais alto o tier, menor (veja sv_rules.c).
int sv_weapon_weight(int weapon);

// Chance, em partes por mil, de um inimigo forte soltar uma marmita. seconds é o tempo da curva de dificuldade do ato
// (sv_curve_seconds), não o tempo total da partida. luck é o nível de Sorte.
int sv_heal_drop_chance(float seconds, int luck);

// -----------------------------------------------------------------------------
// Build (passo 4 do plano de rebalanceamento): armadura em percentual e tetos de sobrevivência
// -----------------------------------------------------------------------------

#define SV_DAMAGE_REDUCTION_CAP 0.50f   // Redução de dano somada (Banco de Horas, Crachá e personagem): no máximo 50%
#define SV_CRACHA_STEP 0.02f            // Cada nível do Crachá reduz 2% do golpe (10 níveis = 20%)
#define SV_HEAL_CAP_PERCENT 0.02f       // Cura contínua somada: no máximo 2% da vida máxima por segundo
#define SV_HEAL_BUCKET_SECONDS 4.0f     // A cura que sobra pode se acumular por até este tempo (a enfermeira cura de uma vez)

// Redução de dano de fato (0 a SV_DAMAGE_REDUCTION_CAP) para a armadura somada, em fração (0,15 = 15%).
float sv_damage_reduction(float armor);

// Dano que sobra de um golpe depois da redução, nunca menos que 1.
float sv_damage_after_armor(float amount, float armor);

// Teto de cura por segundo de uma vida máxima, somando regeneração, Colega de Plantão e abates.
float sv_heal_cap_per_second(float max_hp);

// Cura contínua: o balde de cura enche pelo teto por segundo (limitado ao seu tamanho) e cada cura tira dele.
// refill devolve o balde depois de dt segundos; take tira até amount do balde e devolve o quanto de fato pode curar.
float sv_heal_bucket_refill(float bucket, float max_hp, float dt);
float sv_heal_bucket_take(float *bucket, float amount);

// Vera Fischer: recarga mínima e janela vulnerável mínima. A imunidade nunca passa da recarga menos a janela.
#define SV_VERA_MIN_COOLDOWN 1.6f
#define SV_VERA_MIN_VULNERABLE 0.8f

// Recarga da Vera já com o piso, e a imunidade que ela realmente dá para essa recarga.
float sv_vera_cooldown(float cooldown);
float sv_vera_immunity(float immunity, float cooldown);

// Cartas do nível máximo (quando não há mais nada para subir).
#define SV_MARMITA_CARD_BELOW 0.50f     // A Marmita só aparece com a vida abaixo de 50%
#define SV_MARMITA_CARD_HEAL 0.20f      // e cura 20% da vida máxima (era 40%)
#define SV_BANCO_CARD_COINS 15          // Moedas da carta de Banco de Horas

bool sv_marmita_card_available(float hp, float max_hp);
float sv_marmita_card_heal(float max_hp);

// Pontos da carta de pontos de ranking, maior a cada ciclo da Hora Extra (ciclo 1 = primeira volta).
// Soma direto na pontuação da partida (sv_score_total).
int sv_bonus_card_points(int cycle);

// O personagem que começa com o poder, ou -1 se o poder não é de ninguém.
int sv_weapon_owner(int weapon);

// O poder de um personagem exige o personagem liberado; os de conquista, o objetivo; o resto é livre.
bool sv_weapon_unlocked(int weapon, SvProgress progress);

// -----------------------------------------------------------------------------
// Spawn por ato: eventos, especiais com teto, Eco e Auditor (Parte 2 do plano de rebalanceamento)
// -----------------------------------------------------------------------------

// Eventos do ato: formações marcadas, avisadas 2 s antes. Dois por ato, perto de 1:00 e de 2:00.
typedef enum { EV_CAIXA, EV_PAREDE, EV_ALUCINACOES, EV_CRACHAS, EV_RESPOSTA, EV_MARE, EV_TABELA, EV_COUNT } SvEventId;

#define SV_EVENTS_PER_ACT 2       // Eventos de cada ato
#define SV_EVENT_WARNING 2.0f     // Segundos de aviso antes de o evento soltar inimigos
#define SV_EVENT_FLUX 0.5f        // Durante o evento o fluxo base cai para esta fração
#define SV_EVENT_JITTER 5.0f      // O evento dispara até 5 s antes ou depois do horário marcado

// O evento corta o fluxo base pela metade? Só os que soltam inimigos; a Tabela-Verdade só muda o chão e não solta ninguém, então o fluxo fica inteiro.
bool sv_event_cuts_flux(int id);

// Segundo do ato em que o evento de índice 0 ou 1 dispara no ato I (1:00 e 2:00, antes do aviso de 2 s e do jitter).
float sv_event_trigger_time(int index);
// Passo 37: nos atos de 2:00 os eventos disparam nas mesmas frações do ato (48 s e 96 s), para o segundo não cair em cima do chefe.
float sv_event_trigger_time_for_act(int act, int index);

// Nome do evento, em maiúsculas, para o aviso na tela.
const char *sv_event_title(SvEventId event);

// Quanto o evento dura depois do aviso (10 a 15 s) e quantos passos tem a formação (cada passo solta um grupo).
float sv_event_duration(SvEventId event);
int sv_event_steps(SvEventId event);

// Segundo do evento (depois do aviso) em que o passo solta o grupo.
float sv_event_step_time(SvEventId event, int step);

/*
 * Eventos à vista (passo 13): as formações nascem dentro da tela, num anel em volta de quem está em cena, e o aviso de 2 s
 * marca no chão onde cada grupo vai aparecer. A câmera mostra 720 unidades de mundo na altura (zoom = altura da tela / 720,
 * com piso de 0,75), então o raio do anel vem do tamanho da tela e fica perto da borda visível, não de um número fixo.
 */
#define SV_EVENT_RING_FRACTION 0.85f    // O anel fica a 85% do menor meio-lado visível da tela
#define SV_EVENT_MARK_LEAD 1.0f         // Os grupos de depois do primeiro são marcados de novo 1 s antes de nascer
#define SV_DADO_SPEED 110.0f            // Velocidade do Dado em px/s (era 74: a parede cruza a tela mais rápido)

// Raio do anel dos eventos em unidades de mundo para uma tela de largura x altura em pixels (tela inválida vale 1280x720).
float sv_event_ring_radius(float screen_w, float screen_h);

// Os eventos que o ato pode sortear: máscara de bits (1 << SvEventId). Na Hora Extra (ciclo 2 em diante) entram todos.
unsigned sv_event_mask(int act);

// Quantos eventos disparam juntos: 1 no ciclo 1, 2 na Hora Extra (ciclo 2 em diante).
int sv_event_simultaneous(int cycle);

// Especiais: inimigos com teto de vivos e intervalo entre um e outro.
typedef enum { SV_SPECIAL_AFOGADO, SV_SPECIAL_ECO, SV_SPECIAL_AUDITOR, SV_SPECIAL_COUNT } SvSpecialId;

// Teto de vivos ao mesmo tempo: 6 Afogados, 2 Ecos e 1 Auditor, e +1 a cada ciclo da Hora Extra.
int sv_special_cap(SvSpecialId special, int cycle);

// Intervalo entre um especial e o seguinte, em segundos (sorteado entre o mínimo e o máximo).
float sv_special_interval_min(SvSpecialId special);
float sv_special_interval_max(SvSpecialId special);

// Se o especial já estreou no ato informado (de 0; na Hora Extra todos entram).
bool sv_special_in_act(SvSpecialId special, int act);

// Estreia do inimigo: a posição do ato (0 a 4) em que ele passa a poder aparecer.
// Os números seguem a ordem de SvEnemyType (chamado, notificação, esvaziado, dado, alucinação, auto-resposta, crachá, afogado, auditor, eco, mini).
int sv_enemy_debut(int type);

// Passo 35: atos III a V mais fáceis (o bot não passava do Diego e quase nunca do Renê).
#define SV_MINI_SPEED 76.0f            // Era 92: o Mini agora é mais lento que o jogador (SV_PLAYER_BASE_SPEED, 86)
#define SV_MINI_DAMAGE 3.0f            // Era 4
#define SV_CRACHA_SPEED 70.0f          // Era 78
#define SV_CRACHA_DAMAGE 9.0f          // Era 11
#define SV_AFOGADO_SHOT_INTERVAL 4.5f  // Segundos entre um cuspe e o seguinte (era 3,2)
#define SV_AFOGADO_SHOT_WARN 0.8f      // Aviso antes do cuspe: o Afogado brilha e a linha mostra a direção
#define SV_AFOGADO_SHOT_SPEED 105.0f   // Velocidade do cuspe, em px/s (era 130)
#define SV_AFOGADO_SHOT_DAMAGE 6.0f    // Dano base do cuspe (era 8)
#define SV_AFOGADO_SHOT_RANGE 280.0f   // Distância em que o Afogado cospe
#define SV_MARE_GROUP 5                // Afogados da Maré (eram 6)

// Quanto do aviso do cuspe já passou (0 = ainda sem aviso, 1 = vai cuspir): o aviso ocupa os últimos SV_AFOGADO_SHOT_WARN segundos do intervalo.
float sv_afogado_warn_progress(float timer);

#define SV_ACT_DAMAGE_EASING 0.85f     // Dano de contato dos inimigos nos atos III a V (o dano dos chefes e a Hora Extra não mudam)

// Multiplicador do ritmo de nascimento nos atos III a V do primeiro ciclo: 0,85 nos três (1,0 nos outros; igual nos três para a curva nunca cair na virada de ato).
float sv_act_spawn_mult(int act);

/*
 * Passo 39: hordas mais devagar e mais espalhadas. O teto de inimigos vivos (sv_enemy_cap) cai de 320 para 130 a 160 conforme o ato, o fluxo de
 * nascimento do ato II em diante cai (sv_act_spawn_mult) e os inimigos se afastam mais uns dos outros: o corpo a corpo nunca passa de
 * SV_SEP_HARD x (soma dos raios) e a repulsão suave começa a SV_SEP_SOFT x a soma dos raios (cerca de 1 raio de folga entre os corpos).
 */
int sv_enemy_cap(int act);          // Teto de vivos do ato (act contado de 0). No ato I vale SV_START_ENEMY_CAP; na Hora Extra, o do ato da posição x o multiplicador do ciclo
#define SV_SEP_HARD 1.5f            // Distância mínima entre dois inimigos, em somas dos raios (antes 0,7: eles se sobrepunham)
#define SV_SEP_SOFT 2.2f            // Até aqui (em somas dos raios) o vizinho empurra (antes 0,9 x soma + 6 px, e só do nível 3 em diante)
#define SV_BASE_MAGNET 60.0f        // Raio base de atração de chips, moedas e Marmitas, em px (antes 45); os upgrades e a Rede de contatos multiplicam

// Eco: aviso, puxão e espera entre puxões (comum a todos os Ecos).
#define SV_ECO_WARNING 1.0f       // Segundos de círculo de aviso antes do puxão
#define SV_ECO_PULL 120.0f        // Distância do puxão, em pixels
#define SV_ECO_PULL_TIME 0.25f    // O puxão dura este tempo (não é instantâneo)
#define SV_ECO_COOLDOWN 6.0f      // Espera comum a todos os Ecos depois do aviso
#define SV_ECO_RANGE 300.0f       // Distância em que o Eco começa a avisar

// Auditor: devolve o XP recolhido com este bônus (0,5 = +50%).
#define SV_AUDITOR_BONUS 0.5f

// O que o Auditor devolve ao morrer: o XP que carregava mais o bônus.
float sv_auditor_refund(float carried);

// -----------------------------------------------------------------------------
// Bancada do modo debug: as três builds prontas para começar a partida em qualquer ato.
// É o único lugar onde elas são definidas. A build usa os primeiros poderes e passivas de uma lista fixa
// (veja sv_game.c) e o personagem sempre fica com o poder inicial dele, que conta como um dos poderes.
// -----------------------------------------------------------------------------

#define SV_BANCADA_BUILDS 3   // Fraca, média e forte

typedef struct
{
    const char *name;
    int weapons;    // Quantos poderes (contando o inicial do personagem)
    int passives;   // Quantas passivas
    int level;      // Nível de cada poder e de cada passiva
} SvBancadaBuild;

// A build 0 a 2 (fraca, média, forte). Um índice inválido devolve a fraca.
const SvBancadaBuild *sv_bancada_build(int build);

// Nível do jogador com a build pronta: um nível por escolha de carta que a build representa
// (poderes x nível + passivas x nível; o poder inicial já vem de graça com o nível 1, que é o nível inicial).
int sv_bancada_player_level(int build);

// -----------------------------------------------------------------------------
// Navegação dos inimigos (passo 3 do plano): quanto maior o nível, mais esperto o desvio dos objetos.
// -----------------------------------------------------------------------------

#define SV_NAV_TIER_BASICO 0    // Níveis 1 e 2: batem, escolhem o lado livre e contornam
#define SV_NAV_TIER_OLHA 1      // Nível 3: percebem o objeto antes de bater e mantêm distância dos vizinhos
#define SV_NAV_TIER_CAMINHO 2   // Níveis 4 e 5 (e os chefes): seguem o mapa de caminho até o jogador

#define SV_NAV_STUCK_WINDOW 1.0f      // Janela, em segundos, para medir se o inimigo saiu do lugar
#define SV_NAV_STUCK_FRACTION 0.25f   // Andou menos que esta fração do que a velocidade permitiria = travado
#define SV_NAV_LOST_SECONDS 3.0f      // Preso de vez e fora da tela por este tempo: renasce na borda
#define SV_NAV_OFFSCREEN_X 680.0f     // Distância do jogador, na horizontal, a partir da qual o inimigo está fora da tela
#define SV_NAV_OFFSCREEN_Y 400.0f     // O mesmo na vertical

// Camada de navegação do nível de força (1 a 5); fora da faixa vale como o básico.
int sv_nav_tier(int level);

// O inimigo ficou travado? moved é o quanto saiu do lugar na janela, speed a velocidade dele em px/s e window a janela em segundos.
bool sv_nav_stuck(float moved, float speed, float window);

// A diferença de posição (dx, dy) até o jogador mais próximo já está fora da tela?
bool sv_nav_offscreen(float dx, float dy);

/*
 * Pontuação da partida (passo 7 do plano de rebalanceamento). Uma fórmula só, usada pelo jogo, pelo relatório, pelo ranking
 * local e igual à do servidor (tools/nuvem/supabase.sql, função iara_pontos):
 *  - 2 pontos por segundo vivo;
 *  - cada inimigo abatido vale 5 x o nível dele (nível 1 = 5 ... nível 5 = 25);
 *  - cada ato concluído vale o número do ato x 1.000 (ato I = 1.000 ... ato V = 5.000, ato VI = 6.000...);
 *  - mais os pontos das cartas do nível máximo.
 * Na Hora Extra (do ato VI em diante) o inimigo vale o dobro e cada segundo vivo vale 5. Não há bônus de vitória à parte.
 */
#define SV_SCORE_LEVELS 5               // Níveis de força dos inimigos (1 a 5)
#define SV_SCORE_PER_SECOND 2           // Cada segundo vivo
#define SV_SCORE_PER_SECOND_EXTRA 5     // Cada segundo vivo na Hora Extra
#define SV_SCORE_PER_KILL_LEVEL 5       // Inimigo abatido: isto x o nível
#define SV_SCORE_EXTRA_KILL_MULT 2      // Na Hora Extra o abate vale o dobro
#define SV_SCORE_PER_ACT 1000           // Ato concluído: isto x o número do ato
#define SV_OVERTIME_FIRST_ACT 5         // Primeiro ato da Hora Extra (ato VI, contado de 0)
#define SV_RANK_RULES 2                 // Versão das regras do ranking: 1 = fórmula antiga (arquivada), 2 = esta

typedef struct
{
    int kills[SV_SCORE_LEVELS];         // Abates fora da Hora Extra, por nível de força (índice 0 = nível 1)
    int extra_kills[SV_SCORE_LEVELS];   // Abates na Hora Extra, por nível
    int seconds;                        // Segundos vivos no total (os da Hora Extra também entram aqui)
    int extra_seconds;                  // Dos segundos acima, os da Hora Extra
    int acts;                           // Atos concluídos (chefes derrotados)
    int bonus;                          // Pontos das cartas do nível máximo
} SvScoreInput;

// Pontos de um abate do nível informado (1 a 5), na Hora Extra ou fora dela. Nível fora da faixa vale 0.
int sv_score_kill_points(int level, bool overtime);

// Pontos dos atos concluídos: 1.000 + 2.000 + ... + (acts x 1.000).
int sv_score_acts_points(int acts);

// A pontuação total. Valores negativos contam como 0 e os segundos da Hora Extra nunca passam do total.
int sv_score_total(const SvScoreInput *in);

// Total de abates (fora e dentro da Hora Extra).
int sv_score_kills_total(const SvScoreInput *in);

// O mesmo critério do ranking: a entrada com mais pontos fica na frente; no empate, mais atos concluídos; depois, menos
// tempo; persistindo o empate, a que chegou primeiro (order menor). Devolve true se a fica na frente de b.
bool sv_score_better(int score_a, int acts_a, int seconds_a, long order_a, int score_b, int acts_b, int seconds_b, long order_b);

// Teto plausível dos pontos de cartas do nível máximo: 100 x o ciclo do ato alcançado x o número de cartas possíveis.
int sv_score_bonus_limit(int acts, int cards_possible);

/*
 * Cartas do começo (passo 23). A carta de subir o poder inicial do personagem pesa 4x no sorteio enquanto ele está abaixo do
 * nível 5, e nas 5 primeiras subidas de nível de cada jogador, se o sorteio não trouxe nenhuma carta de poder, a última carta
 * vira a do poder inicial (ou a de um poder novo, se o inicial já está no máximo).
 */
#define SV_START_POWER_LEVEL 5          // O poder inicial pesa mais enquanto estiver abaixo deste nível
#define SV_START_POWER_WEIGHT_MULT 4    // Quantas vezes mais ele pesa
#define SV_START_GUARANTEE_LEVEL_UPS 5  // Quantas subidas de nível, desde o começo da partida, garantem uma carta de poder

// Peso no sorteio da carta de subir o poder inicial (nível 1 a 4: x4; do 5 em diante, o peso comum)
int sv_start_card_weight(int base_weight, int power_level);

// A subida de nível de número level_ups_before + 1 (contando do 1) ainda está nas que garantem carta de poder?
bool sv_start_guarantee_due(int level_ups_before);

// Vagas de passiva em uso: as passivas que o jogador tem menos a Lanterna, que é um espaço extra (5 passivas + a Lanterna)
int sv_passive_slots(int passive_count, bool has_lanterna);

/*
 * Poderes novos do passo 24: Elástico (ricocheteia entre inimigos) e Corretivo (rastro que machuca e atola). Os dois são do tier C,
 * sem dono e sem conquista: valem desde a primeira partida. Os números por nível ficam na tabela de poderes de sv_game.c.
 */
#define SV_CORRETIVO_TICK 0.5f          // Segundos entre uma queimadura e a próxima de quem está na poça
#define SV_CORRETIVO_SLOW_TIME 0.2f     // Segundos de lentidão que cada quadro dentro da poça renova
#define SV_CORRETIVO_LIGACAO_MAX 160.0f // Passo 33: o trecho ligado a um ponto anterior do rastro não passa disso (um salto de longe não vira faixa)

/*
 * Passo 33: o rastro do Corretivo é uma faixa contínua. Cada trecho vai do ponto anterior (ax, ay) ao atual (bx, by) com a largura do
 * raio, e o efeito vale em qualquer ponto a até (raio + folga) do segmento, que é o que se desenha (faixa com pontas redondas). Sem lacuna
 * entre pontos, ande o jogador devagar ou rápido.
 */
float sv_ponto_segmento_dist(float px, float py, float ax, float ay, float bx, float by);   // Distância do ponto ao segmento AB (A == B vira a distância ao ponto)
bool sv_corretivo_atinge(float px, float py, float ax, float ay, float bx, float by, float raio, float folga);   // O ponto (com folga = raio do inimigo) toca a faixa?
bool sv_corretivo_liga(float ax, float ay, bool anterior_vivo, float bx, float by);   // O trecho novo se liga ao ponto anterior? Só se ele ainda vive e está a no máximo SV_CORRETIVO_LIGACAO_MAX

/*
 * Tabela-Verdade (poder, passo 25): um tabuleiro de casas de 32 px preso à grade do mundo e centrado na casa em que o jogador está. As
 * casas que acendem em cada pulso (as V) são exatamente as que machucam, e o pulso seguinte inverte o xadrez. O número de casas do
 * lado vem da tabela do poder (3 no nível 1, 7 no nível 10) e a área do jogador só aumenta se passar de meia casa (sempre ímpar, para o
 * jogador ficar no meio).
 */
#define SV_TABELA_CELL 32.0f        // Lado de cada casa em px (um jogador tem uns 16 px)
#define SV_TABELA_FLASH 0.45f       // Segundos que as casas V do pulso ficam acesas (apagando aos poucos)
#define SV_TABELA_MIN_CELLS 3
#define SV_TABELA_MAX_CELLS 9

int sv_tabela_cells(float base_cells, float area_mult);                                    // Casas do lado, ímpar, de 3 a 9
void sv_tabela_board(float px, float py, int cells, int *gx0, int *gy0);                    // Casa (grade do mundo) do canto de cima e da esquerda do tabuleiro centrado em (px, py)
bool sv_tabela_cell_hot(int gx, int gy, int phase);                                         // A casa é V neste pulso (phase 0 ou 1)? O xadrez é o da grade do mundo
bool sv_tabela_point_hot(float x, float y, int gx0, int gy0, int cells, int phase);        // O ponto está numa casa V de um tabuleiro que começa em (gx0, gy0)?

#endif // SV_RULES_H
