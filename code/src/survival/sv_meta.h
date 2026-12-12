#ifndef SV_META_H
#define SV_META_H

#include <stdbool.h>
#include "sv_rules.h"

/*
 * Progresso permanente do Modo Sobrevivência: Banco de Horas e upgrades.
 * Fica em um arquivo de texto próprio ("chave=valor"), separado do save da campanha.
 */

#define SV_SAVE_PATH "iara.survival"

/*
 * Versão do formato. O save sem a chave "versao" é o antigo (versão 1): os upgrades dele foram comprados por outros preços
 * e valiam outros efeitos, então, na primeira carga com o jogo novo, todo o Banco de Horas gasto volta (reembolso total,
 * passo 6) e os upgrades zeram. O arquivo é regravado com "versao=2" ao fim da carga, e a migração nunca roda duas vezes
 * (o arquivo da nuvem é só esse mesmo texto: um save antigo que volte de lá é migrado uma única vez, ao ser carregado).
 */
/*
 * Versão 3 (passo 36): os personagens passaram a abrir por marcos de ato. Um save de versão menor que 3 grava, uma vez só, em
 * "liberados_legado" quem as regras antigas já liberavam (sv_legacy_unlocked_mask); depois disso vale a regra nova OU o bit do legado.
 * Um save novo começa com o legado vazio. Um executável antigo que regrave o arquivo sem a chave faz o cálculo se repetir com o mesmo
 * resultado (os números só crescem).
 */
#define SV_META_VERSION 3
#define SV_META_REFUND_VERSION 2   // Versão em que o reembolso do passo 6 deixou de acontecer

typedef struct
{
    int coins;                  // Banco de Horas
    int upgrades[UPG_COUNT];    // Nível de cada upgrade
    int runs;                   // Partidas jogadas
    int wins;                   // Vezes que a IARA foi derrotada
    int best_seconds;           // Maior tempo de sobrevivência
    int kills;                  // Inimigos eliminados no total
    int best_level;             // Maior nível alcançado em uma partida
    int run_kills;              // Mais inimigos eliminados em uma partida
    int run_bosses;             // Mais chefes derrotados em uma partida
    int character;              // Personagem escolhido (SvCharacterId)
    int character2;             // Dupla: personagem do jogador 2 (o save da dupla é um só para os dois)
    int best_act;               // Maior ato alcançado em uma partida (1 = ato I ... 6 = ato VI, a Hora Extra)
    int version;                // Versão do formato do arquivo (SV_META_VERSION); não é o número de partidas
    int refunded;               // Moedas devolvidas pela migração na última carga (aviso único; não vai para o arquivo)
    unsigned legacy_unlocked;   // Personagens liberados pelas regras antigas (bit = SvCharacterId), chave "liberados_legado"
    bool migrated;              // A última carga migrou o formato (versão < 3): quem chama regrava o arquivo; não vai para o arquivo
} SvMeta;

extern SvMeta sv_meta;

void sv_meta_reset(void);
/** @brief Arquivo de progresso em uso: o do save escolhido, ou SV_SAVE_PATH quando não há save (testes). */
const char *sv_meta_path(void);

/** @brief Escolhe o arquivo de progresso. NULL volta ao padrão. */
void sv_meta_set_path(const char *path);

/** @brief Lê o save. Um arquivo antigo (versão 1) é migrado em memória: o Banco de Horas gasto volta e sv_meta.refunded diz quanto.
 *  Quem chama deve regravar logo que refunded > 0 (sv_meta_save) e avisar o jogador uma vez. */
bool sv_meta_load(const char *path);
bool sv_meta_save(const char *path);
bool sv_meta_last_save_ok(void);   // A última gravação deu certo? (para avisar o jogador se não deu)

// Compra o próximo nível. Retorna false se faltou saldo ou já está no máximo.
bool sv_meta_buy(SvUpgradeId id);

#endif // SV_META_H
