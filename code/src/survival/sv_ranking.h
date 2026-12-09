#ifndef SV_RANKING_H
#define SV_RANKING_H

#include <stdbool.h>
#include "sv_rules.h"

/*
 * Ranking do Modo Sobrevivência. Cada jogador é um save (saves/sobrevivencia/<nome>/), com o seu
 * Banco de Horas e os seus upgrades, e aparece uma vez só no ranking, com o melhor resultado dele.
 * Pensado para eventos (como a Tech Night), em que várias pessoas jogam no mesmo computador:
 * o ranking é um arquivo só (iara.ranking, na pasta do jogo) e não depende de internet.
 *
 * Ordem: pela PONTUAÇÃO da partida (sv_ranking_score, a fórmula de sv_rules.h: segundos vivos, abates pelo nível do
 * inimigo, atos concluídos e pontos das cartas do nível máximo; na Hora Extra o abate vale o dobro e o segundo vale 5).
 * Desempate: mais atos concluídos; depois, menos tempo; persistindo o empate, quem chegou primeiro.
 *
 * Versão das regras (SV_RANK_RULES): cada registro guarda a versão da fórmula. Os registros de versão antiga (arquivos
 * anteriores ao passo 7, sem o campo) não entram na tabela nem nas consultas: ficam guardados no arquivo, intactos, como
 * "evento arquivado" (veja sv_ranking_archived_count), e são regravados junto com os novos. Assim não se misturam.
 *
 * Os campos para refazer a pontuação (abates por nível, segundos da Hora Extra, atos, pontos de carta) vão no arquivo;
 * a pontuação em si não é gravada, é calculada a partir deles.
 *
 * Regras puras, sem Raylib, para os testes automáticos.
 */

#define SV_RANKING_PATH "iara.ranking"
#define SV_RANKING_DUO_PATH "iara_duplas.ranking"   // Ranking da Sobrevivência em dupla: separado do solo
#define SV_RANKING_ARCHIVE_MAX 400  // Linhas antigas guardadas no arquivo
#define SV_RANKING_MAX 200          // Quantas partidas o arquivo guarda
#define SV_NAME_MAX_CHARS 20        // Letras do nome: o mesmo limite do nome do save (SAVE_NAME_MAX)
#define SV_NAME_BYTES 64            // Espaço do nome em UTF-8

typedef struct
{
    char name[SV_NAME_BYTES];
    int seconds;        // Tempo sobrevivido
    int kills;          // Inimigos derrotados
    int level;          // Nível alcançado
    int bosses;         // Chefes derrotados
    int character;      // SvCharacterId usado
    bool won;           // Desligou a IARA
    long order;         // Ordem de chegada (desempate)
    int extra_kills;    // Abates feitos na Hora Extra (ato VI em diante); > 0 marca que a partida chegou lá
    int rules;          // Versão das regras do registro (SV_RANK_RULES); lido da nuvem ou do arquivo
    int kills_level[SV_SCORE_LEVELS];        // Abates fora da Hora Extra por nível de força (índice 0 = nível 1)
    int extra_kills_level[SV_SCORE_LEVELS];  // Abates na Hora Extra por nível
    int extra_seconds;  // Dos segundos, os vividos na Hora Extra
    int bonus;          // Pontos das cartas do nível máximo
    bool points_known;  // A pontuação veio pronta (linha da nuvem, que não traz a conta por nível): usa points
    int points;
} SvRankEntry;

void sv_ranking_clear(void);

/** @brief Arquivo em uso. NULL volta ao padrão (SV_RANKING_PATH). */
void sv_ranking_set_path(const char *path);
const char *sv_ranking_path(void);

bool sv_ranking_load(void);
bool sv_ranking_save(void);

/**
 * @brief Registra uma partida do jogador e grava o arquivo.
 *
 * Cada nome aparece uma vez só (sem diferenciar maiúsculas): se o jogador já está no ranking, a
 * partida só entra se for melhor que o recorde dele.
 * @param in Os acumuladores da partida (sv_run_score_input): abates por nível, segundos, atos e cartas.
 * @param new_record Se não for NULL, recebe true quando a partida virou o novo recorde do jogador.
 * @return A posição do jogador depois da partida (1 = primeiro lugar), ou 0 se ficou de fora.
 */
int sv_ranking_add_score(const char *name, const SvScoreInput *in, int level, int character, bool won, bool *new_record);

/** @brief Atalho para os testes: os abates entram todos como nível 1 e os chefes como atos concluídos. */
int sv_ranking_add(const char *name, int seconds, int kills, int level, int bosses, int character, bool won, bool *new_record);

/** @brief Posição do jogador (0 = primeiro lugar), ou -1 se ele não está no ranking. */
int sv_ranking_find(const char *name);

/** @brief Tira o jogador do ranking e grava o arquivo (quando o save dele é apagado). */
bool sv_ranking_remove(const char *name);

int sv_ranking_count(void);
const SvRankEntry *sv_ranking_get(int index);   // 0 = primeiro lugar

/** @brief Registros guardados de versões antigas das regras (não aparecem na tabela). */
int sv_ranking_archived_count(void);

/** @brief Os dados da entrada no formato da fórmula (sv_score_total). */
SvScoreInput sv_ranking_score_input(const SvRankEntry *e);

/**
 * @brief Pontos de uma partida pela fórmula de sv_rules.h (sv_score_total). Entrada vinda da nuvem usa os pontos que o
 * servidor calculou.
 */
int sv_ranking_score(const SvRankEntry *e);

/** @brief true se a entrada a fica na frente da b. */
bool sv_ranking_better(const SvRankEntry *a, const SvRankEntry *b);

/**
 * @brief Limpa um nome digitado: tira espaços das pontas, junta espaços repetidos, troca caracteres
 * que quebrariam o arquivo e corta em SV_NAME_MAX_CHARS letras. Nome vazio vira "Anônimo".
 */
void sv_ranking_clean_name(const char *in, char *out, int out_size);

#endif // SV_RANKING_H
