#ifndef SV_DUO_H
#define SV_DUO_H

#include <stdbool.h>
#include "raylib.h"
#include "sv_game.h"

/*
 * Modo Sobrevivência em dupla: dois jogadores no mesmo computador, na mesma tela.
 *
 * Como funciona por dentro: quase todo o código das armas, dos inimigos e dos itens fala com
 * sv_run.player (o "jogador ativo"). Na dupla, o jogador que não está ativo fica guardado em
 * sv_run.seats, e sv_duo_use() troca quem está em cena antes de cada parte da simulação que é de um
 * jogador só (as armas dele, os tiros dele, o inimigo que persegue ele). Assim o código do solo não
 * muda e, com sv_run.duo desligado, nada aqui é chamado.
 *
 * Regras da dupla:
 *  - Cada jogador tem os seus poderes, a sua vida e o seu personagem. A XP é dividida: um chip pego
 *    por qualquer um sobe a barra dos dois, e cada um escolhe a sua carta (primeiro o 1, depois o 2).
 *    Quem está caído não ganha XP nem o nível do baú enquanto não levantar.
 *  - Quem fica sem vida cai. O parceiro levanta quem caiu ficando parado ao lado por SV_DUO_REVIVE_TIME.
 *    A partida só acaba quando os dois caem.
 *  - Quem caiu espera no máximo SV_DUO_DOWN_TIME. O relógio para enquanto o parceiro está ao lado; se
 *    o tempo acaba, quem caiu fica fora da partida e o outro segue sozinho até cair também.
 *  - Os dois ficam sempre na mesma tela: um não consegue se afastar demais do outro. Com um caído, a câmera
 *    segue quem está de pé, como no solo, e uma seta na borda mostra onde ficou quem caiu.
 *  - Mais inimigos e chefes mais fortes, para a dupla não atravessar o jogo fácil demais.
 */

// O ranking das duplas é um arquivo próprio, separado do solo: SV_RANKING_DUO_PATH, em sv_ranking.h

// Dificuldade da dupla
#define SV_DUO_SPAWN_MULT 1.6f       // Inimigos nascendo
#define SV_DUO_ENEMY_HP_MULT 1.25f   // Vida dos inimigos
#define SV_DUO_BOSS_HP_MULT 1.6f     // Vida dos chefes
#define SV_DUO_XP_MULT 0.5f          // Valor de cada chip de XP: com 1,6x de inimigos, cada um sobe a 0,8x do ritmo do solo

// Levantar o parceiro
#define SV_DUO_DOWN_TIME 30.0f       // Segundos que quem caiu espera o parceiro; depois fica fora da partida
#define SV_DUO_REVIVE_TIME 3.0f      // Segundos ao lado de quem caiu
#define SV_DUO_REVIVE_RANGE 40.0f    // Distância para contar como "ao lado"
#define SV_DUO_REVIVE_HP 0.2f        // Vida com que volta (fração da máxima): 20 com a vida inicial de 100
#define SV_DUO_REVIVE_INVULNERABLE 3.0f  // Segundos invencível depois de levantar; o sprite pisca enquanto isso

// Distância máxima entre os dois (a câmera mostra 1280 x 720 de mundo numa tela 16:9)
#define SV_DUO_LEASH_X 1000.0f
#define SV_DUO_LEASH_Y 540.0f

// Distância entre os dois no começo da partida
#define SV_DUO_START_GAP 40.0f

/** @brief Põe o jogador index (0 ou 1) em cena: sv_run.player passa a ser ele. No solo não faz nada. */
void sv_duo_use(int index);

/** @brief Jogador index, esteja ele em cena ou guardado. No solo, index 0 é sv_run.player. */
SvPlayer *sv_duo_player(int index);

/** @brief Quantos jogadores a partida tem: 1 no solo, 2 na dupla. */
int sv_duo_count(void);

/** @brief Está de pé (não caiu). */
bool sv_duo_standing(int index);

/** @brief Jogador de pé mais perto do ponto, ou -1 se os dois caíram. */
int sv_duo_nearest(Vector2 pos);

/** @brief Centro da dupla: o meio entre os dois, ou quem está de pé quando o outro caiu. É para onde a câmera olha e em volta de onde os inimigos nascem. No solo, a posição do jogador. */
Vector2 sv_duo_focus(void);

/** @brief Dupla: de quem é a câmera. 0 ou 1 quando só esse jogador está de pé; -1 quando ela fica no meio dos dois (ou no solo). */
int sv_duo_focus_player(void);

/** @brief Levantar quem caiu e manter os dois perto um do outro. Chamado a cada quadro da partida. */
void sv_duo_update(float dt);

/** @brief O jogador index cai (ficou sem vida e não tinha Ctrl+Z). */
void sv_duo_fall(int index);

/** @brief Os dois caíram: fim da partida. */
bool sv_duo_all_down(void);

/** @brief Quanto já foi feito para levantar o jogador index, de 0 a 1 (0 se ninguém está ao lado). */
float sv_duo_revive_progress(int index);

/** @brief Quanto ainda resta do tempo de espera de quem caiu, de 1 (acabou de cair) a 0 (0 também para quem está de pé ou já está fora). */
float sv_duo_down_left(int index);

/** @brief O jogador index caiu e o tempo dele acabou: está fora da partida. */
bool sv_duo_out(int index);

/** @brief Levanta o jogador index na hora (mesmo fora), com a vida e a invencibilidade de quem é levantado; helper é quem ajudou. */
void sv_duo_raise(int index, int helper);

// MVP do fim da partida ("Funcionário do mês"): pontos de cada jogador com o que a partida já guarda.
// A parte do dano e a dos abates valem de 0 a 1 (as duas partes somam 1 entre os dois)
#define SV_MVP_DAMAGE_WEIGHT 50.0f   // Pontos por 100% do dano da dupla
#define SV_MVP_KILLS_WEIGHT 30.0f    // Pontos por 100% dos abates da dupla
#define SV_MVP_REVIVE_POINTS 8.0f    // Por vez que levantou o parceiro
#define SV_MVP_FALL_POINTS 6.0f      // Tirados por vez que caiu
#define SV_MVP_TIE_MARGIN 3.0f       // Diferença menor que isso é empate técnico

/** @brief Pontos de MVP do jogador index (veja os pesos acima); 0 fora da dupla. */
float sv_duo_mvp_score(int index);

/**
 * @brief Quem foi o MVP da partida em dupla, com o motivo em poucas palavras ("62% do dano e levantou o parceiro 2 vezes").
 *
 * @return 0 ou 1; -1 no solo ou em empate técnico (reason vira "pontos muito próximos" no empate).
 */
int sv_duo_mvp(char *reason, int size);

/** @brief Parte do J1 entre dois números (a do J1, b do J2), de 0 a 1; 0,5 quando os dois são zero. */
float sv_duo_share(float a, float b);

#endif // SV_DUO_H
