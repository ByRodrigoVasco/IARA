#ifndef SV_MEDICAO_H
#define SV_MEDICAO_H

#include <stdbool.h>
#include <stddef.h>

/*
 * Medição do Modo Sobrevivência (passo 0 do plano de rebalanceamento).
 *
 * Ao fim de cada partida, solo ou dupla, uma linha vai para sv-medicao.csv, na pasta dos dados do jogo
 * (a mesma do iara.ranking e dos saves: caminho relativo, Documentos\IARA no executável de release).
 * Serve para comparar o jogo antes e depois de cada passo. Se o arquivo não abrir, a partida só não é
 * registrada; o jogo nunca trava nem avisa por causa disso.
 *
 * Colunas, separadas por vírgula, com ponto nos decimais e sem aspas (nenhum valor tem vírgula):
 *   regras            versão das regras medidas (SV_MEDICAO_REGRAS); muda a cada passo do rebalanceamento que altera o jogo
 *   data_hora         AAAA-MM-DD HH:MM:SS (hora local)
 *   personagens       pasta do personagem; na dupla, "J1+J2"
 *   modo              solo | dupla
 *   venceu            sim | nao (a IARA caiu, mesmo que a partida tenha seguido na Hora Extra)
 *   tempo_s           segundos de partida (inclui a Hora Extra)
 *   abates, nivel     inimigos derrotados e nível final (na dupla, o maior dos dois)
 *   hora_extra        sim | nao (o jogador continuou depois da IARA, ou seja, chegou ao ato VI ou além)
 *   c1..c5_surgiu_s   segundo da partida (tempo total) em que o chefe surgiu (vazio se não chegou). Só o primeiro ciclo (atos I a V) é medido
 *   c1..c5_nivel      nível do jogador ao surgir (na dupla, o maior dos dois)
 *   c1..c5_luta_s     segundos de luta até o chefe morrer (vazio se ele não morreu)
 *   c1..c5_vida       vida que o jogador (na dupla, os dois somados) perdeu desde que o chefe surgiu
 *   causa_morte       o último golpe que tirou vida: inimigo:<tipo> | chefe-contato:<chefe> | chefe-golpe:<chefe>
 *                     | abandono (saiu com vida) | vazio se a partida acabou em vitória sem morrer
 *   bancada           sim | nao (partida montada na bancada do debug)
 *   bancada_ato       1 a 5 (vazio fora da bancada)
 *   bancada_build     fraca | media | forte (vazio fora da bancada)
 *   trapaca           sim | nao (algum cheat foi usado; a bancada sempre é trapaça)
 *
 * Os chefes são c1 Impressora, c2 Modelo, c3 Diego, c4 Rene e c5 IARA.
 */

#define SV_MEDICAO_PATH "sv-medicao.csv"   // Caminho padrão, relativo: a pasta dos dados do jogo
#define SV_MEDICAO_REGRAS "atos-por-chefe"   // Passo 1: 2:30 de ondas por ato, o ato passa ao matar o chefe, fim na IARA e Hora Extra em ciclos (antes: "atos-por-tempo")

// O que deu o golpe, para a coluna causa_morte.
typedef enum { SV_CAUSA_NENHUMA, SV_CAUSA_INIMIGO, SV_CAUSA_CHEFE_CONTATO, SV_CAUSA_CHEFE_GOLPE } SvCausa;

/** @brief Troca o arquivo da medição (os testes usam um só deles). NULL ou vazio volta ao padrão (SV_MEDICAO_PATH). */
void sv_medicao_definir_caminho(const char *path);
const char *sv_medicao_caminho(void);

/** @brief Zera a medição. Chamar quando uma partida começa. */
void sv_medicao_reset(void);

/** @brief Diz o que vai dar o próximo golpe: id é o tipo do inimigo (SvEnemyType) ou o chefe (SvBossId). Vale só para o golpe seguinte, passando ou não pelas defesas. */
void sv_medicao_causa(SvCausa causa, int id);

/** @brief Primeira linha de sv_hurt_player: tira a causa declarada de espera e a entrega a esse golpe. Assim, um golpe bloqueado
 *  (invencibilidade, cheat, Vera Fischer, Função Pura, jogador caído) leva a causa embora e ela não vaza para o golpe seguinte. */
void sv_medicao_golpe_inicio(void);

/** @brief Registra a vida que o jogador acabou de perder (dano já com a armadura). */
void sv_medicao_dano(float damage);

/** @brief Um chefe surgiu: guarda o segundo e o nível do jogador. */
void sv_medicao_chefe_surgiu(int boss);

/** @brief Um chefe morreu: guarda o tempo de luta. */
void sv_medicao_chefe_caiu(int boss);

/** @brief Monta a linha do CSV (sem a quebra de linha) com o estado de sv_run. Devolve o tamanho, ou 0 se não coube. */
size_t sv_medicao_linha(char *out, size_t size);

/** @brief O cabeçalho do CSV. */
const char *sv_medicao_cabecalho(void);

/** @brief Grava a partida no arquivo, uma vez por partida. Devolve true se gravou (false: já gravada ou arquivo inacessível). */
bool sv_medicao_gravar(void);

#endif // SV_MEDICAO_H
