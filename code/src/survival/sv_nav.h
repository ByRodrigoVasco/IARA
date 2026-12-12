#ifndef SV_NAV_H
#define SV_NAV_H

#include <stdbool.h>
#include "raylib.h"

/*
 * Navegação dos inimigos (passo 3 do plano de rebalanceamento): um mapa de caminho sobre os objetos do mapa.
 *
 * O mundo vira uma grade de células de SV_NAV_CELL px. Uma célula é bloqueada se o centro dela está a menos
 * de SV_NAV_INFLATE px de algum objeto, então quem segue o caminho passa com folga. Para cada jogador de pé
 * há um campo: a distância, em células, de cada célula livre até o jogador (busca em largura a partir dele).
 * Cada inimigo olha os vizinhos da própria célula e desce para o de menor distância.
 *
 * Todas as posições aqui são "do pé": o centro do círculo de colisão, que fica abaixo da posição do desenho
 * (10 px nos inimigos e nos jogadores, 18 px nos chefes). Quem chama soma o deslocamento.
 *
 * O campo é recalculado poucas vezes por segundo, e só se alguém pediu direção a ele (sem inimigo de nível 4
 * ou 5 e sem chefe em campo, a busca nunca roda). Toda direção devolvida é finita e de tamanho 1; se não há
 * direção (fora do mapa, sem caminho, campo ainda não calculado) o resultado é falso e quem chamou usa o
 * desvio básico.
 */

#define SV_NAV_CELL 32.0f         // Lado de uma célula, em pixels
#define SV_NAV_INFLATE 11.0f      // Folga em volta dos objetos: um pouco mais que o raio do maior inimigo comum
#define SV_NAV_PLAYER_SLOTS 2     // Um campo por jogador (dupla)
#define SV_NAV_SLOTS 4            // Mais dois campos sob demanda, para o Auditor chegar aos chips de XP (slots 2 e 3)
#define SV_NAV_REFRESH 0.25f      // Intervalo mínimo entre dois recálculos do mesmo campo
#define SV_NAV_MAX_AGE 1.0f       // Mesmo com o jogador parado, o campo é refeito neste intervalo

// ---- Funções puras (sem o mapa do jogo), para os testes montarem grades próprias ----

/**
 * @brief Busca em largura (8 vizinhos, sem cortar quina) a partir de (goal_c, goal_r).
 * @param blocked grade rows x cols com 1 nas células bloqueadas
 * @param dist    saída: passos até a meta, -1 onde não chega (célula bloqueada ou isolada)
 * @param queue   área de trabalho com rows * cols inteiros
 * @return quantas células foram alcançadas (0 se a meta está fora ou bloqueada)
 */
int sv_nav_bfs(const unsigned char *blocked, int cols, int rows, int goal_c, int goal_r, short *dist, int *queue);

/**
 * @brief Próximo passo da célula (c, r) para a meta: o vizinho livre de menor distância.
 * Numa célula bloqueada ou isolada (dist -1) vale o vizinho livre mais próximo da meta; empates vão para o mais perto da meta em linha reta.
 * @return falso se não há passo (já está na meta, fora da grade ou sem caminho)
 */
bool sv_nav_step(const unsigned char *blocked, const short *dist, int cols, int rows, int c, int r, int goal_c, int goal_r, int *step_c, int *step_r);

/**
 * @brief O inverso: o vizinho livre de maior distância, para fugir.
 * @return falso se não há vizinho melhor que a própria célula
 */
bool sv_nav_flee_step(const unsigned char *blocked, const short *dist, int cols, int rows, int c, int r, int *step_c, int *step_r);

/**
 * @brief O inverso de sv_nav_step, para fugir: o vizinho livre que mais se afasta da meta (maior distância; entre iguais, mais longe em linha reta).
 * Assim a fuga também anda ao longo da face de um objeto em vez de parar num platô. A pontuação sempre cresce, então nunca dá voltas.
 * @return falso se nenhum vizinho afasta mais que a própria célula (beco sem saída)
 */
bool sv_nav_flee_step_from(const unsigned char *blocked, const short *dist, int cols, int rows, int c, int r, int goal_c, int goal_r, int *step_c, int *step_r);

/** @brief O segmento de a até b passa só por células livres? A célula de partida não conta (quem está colado num objeto pode sair). */
bool sv_nav_line_free(const unsigned char *blocked, int cols, int rows, Vector2 a, Vector2 b);

// ---- Mapa do jogo ----

/** @brief Monta a grade a partir dos objetos do mapa. Chamada sozinha na primeira vez. */
void sv_nav_init(void);

int sv_nav_cols(void);
int sv_nav_rows(void);
bool sv_nav_cell_blocked(int c, int r);   // Fora da grade conta como bloqueada

// A navegação nova está ligada? O modo debug pode desligá-la para comparar com o desvio antigo; fora do debug ela é sempre ligada.
bool sv_nav_enabled(void);
void sv_nav_set_enabled(bool enabled);

/** @brief Zera os campos (começo de partida). */
void sv_nav_reset(void);

/** @brief Começa um quadro: guarda a meta de cada campo (goals[i] válida se standing[i]) e envelhece os campos. */
void sv_nav_tick(float dt, const Vector2 *goals, const bool *standing, int count);

/**
 * @brief Direção (unitária) do passo para o jogador do campo slot, vista do pé do inimigo.
 * Refaz o campo se estiver velho. Falso se não há direção.
 */
bool sv_nav_direction(int slot, Vector2 foot, Vector2 *dir);

/** @brief Aponta um campo extra (slot 2 ou 3) para um ponto do mundo neste quadro; sem chamar de novo no quadro seguinte o campo deixa de responder. */
void sv_nav_aim(int slot, Vector2 goal);

/** @brief Direção (unitária) para longe do jogador do campo slot, subindo a distância do campo. Falso se não há. */
bool sv_nav_flee_direction(int slot, Vector2 foot, Vector2 *dir);

/** @brief Há caminho livre em linha reta entre os dois pontos (na grade com folga)? */
bool sv_nav_los(Vector2 a, Vector2 b);

// Quantas vezes algum campo foi recalculado desde o começo da partida (para a medição e os testes).
unsigned long sv_nav_rebuild_count(void);

#endif // SV_NAV_H
