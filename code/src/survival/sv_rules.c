#include <math.h>
#include <stddef.h>
#include "sv_rules.h"

static const float boss_time[BOSS_COUNT] = {180.0f, 285.0f, 390.0f, 495.0f, 600.0f};
static const float boss_hp_table[BOSS_COUNT] = {770.0f, 1980.0f, 3520.0f, 7700.0f, 15400.0f};

float sv_boss_spawn_time(SvBossId boss)
{
    if (boss < 0 || boss >= BOSS_COUNT) return SV_RUN_SECONDS;
    return boss_time[boss];
}

float sv_boss_hp(SvBossId boss)
{
    if (boss < 0 || boss >= BOSS_COUNT) return 1.0f;
    return boss_hp_table[boss];
}

int sv_act_at(float seconds)
{
    // Os atos terminam nos chefes: 3:00, 4:45, 6:30 e 8:15, com 1:45 entre um e outro
    if (seconds < 180.0f) return 0;
    if (seconds < 285.0f) return 1;
    if (seconds < 390.0f) return 2;
    if (seconds < 495.0f) return 3;
    return 4;
}

float sv_act_start(int act)
{
    // O ato seguinte começa quando o chefe do anterior surge (veja sv_act_at)
    if (act <= 0) return 0.0f;
    if (act >= SV_ACT_COUNT) act = SV_ACT_COUNT - 1;
    return boss_time[act - 1];
}

float sv_spawn_rate(float seconds)
{
    float minutes = seconds / 60.0f;

    // Sobe sem parar: 2 por segundo no início (era 1,2 e os jogadores acharam o começo parado) e perto de 10 no fim
    return 2.0f + 0.40f * minutes + 0.04f * minutes * minutes;
}

float sv_enemy_hp_scale(float seconds)
{
    return 1.0f + seconds / 90.0f;
}

int sv_xp_to_next(int level)
{
    if (level < 1) level = 1;
    return 4 + level * 5 + (level * level) / 4;
}

static const int upgrade_max_table[UPG_COUNT] = {8, 10, 6, 8, 6, 5, 8, 5, 1};
static const int upgrade_base_cost[UPG_COUNT] = {40, 60, 50, 70, 50, 30, 60, 80, 400};

int sv_upgrade_max(SvUpgradeId id)
{
    if (id < 0 || id >= UPG_COUNT) return 0;
    return upgrade_max_table[id];
}

int sv_upgrade_cost(SvUpgradeId id, int current_level)
{
    if (id < 0 || id >= UPG_COUNT || current_level >= upgrade_max_table[id]) return -1;
    return (int)(upgrade_base_cost[id] * powf(1.0f + 0.55f * (float)current_level, 1.25f));
}

float sv_boss_hit_damage(float percent_of_base_hp)
{
    float fraction = percent_of_base_hp / 100.0f;

    if (fraction > SV_BOSS_HIT_CAP) fraction = SV_BOSS_HIT_CAP;
    if (fraction < 0.0f) fraction = 0.0f;
    return fraction * SV_BASE_HP;
}

// Ordem dos poderes iniciais (11 Prompt, do Prof. Lucas; 14 Mapa de Calor, do Prof. Baudel): 0 Grampeador, 1 Aviso Prévio, 2 Caneca, 3 Post-its, 4 Não Perturbe, 5 Deploy, 6 Nota Fiscal, 7 Modus, 12 Vera Fischer
#define W_VERA_ID 12
#define W_CALOR_ID 14
#define W_NEGACAO_ID 15
#define W_RECURSAO_ID 16
static const SvCharacter characters[CH_COUNT] = {
    [CH_ESTAGIARIO] = {"Estagiarios", "Estagiário", "Aprendiz do departamento", "Aprendiz",
                       "Aprende rápido: ganha 10% a mais de XP.",
                       "Já liberado.",
                       0, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.10f, 1.0f, 0.0f, 1.0f, 0, false},
    [CH_LAURA] = {"Laura", "Laura", "Analista de qualidade", "Olho de Bug",
                  "15% de chance de acertar um golpe crítico, que causa o dobro de dano. Vida máxima -10.",
                  "Derrote o primeiro chefe.",
                  3, -10.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.15f, 1.0f, 0, false},
    [CH_ANDERSON] = {"Anderson", "Anderson", "Infraestrutura", "Servidor Estável",
                     "Vida máxima +60 e -2 de dano em cada golpe. Velocidade -5%.",
                     "Elimine 1000 inimigos no total.",
                     W_VERA_ID, 60.0f, 2.0f, 0.95f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0, false},
    [CH_JULIO] = {"Julio", "Julio", "Desenvolvedor back-end", "Deploy Contínuo",
                  "Velocidade +18% e, enquanto anda, os poderes recarregam 12% mais rápido. Vida máxima -10.",
                  "Jogue 5 partidas.",
                  5, -10.0f, 0.0f, 1.18f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0, false, 0.12f},
    [CH_NICOLLAS] = {"Nicollas", "Nicollas", "Suporte técnico", "Plantão Estendido",
                     "Poderes recarregam 12% mais rápido e, a cada 20 inimigos derrotados, ela recupera 4 de vida. Vida máxima -10.",
                     "Sobreviva 7:30 em uma partida.",
                     9, -10.0f, 0.0f, 1.0f, 0.88f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0, false, 0.0f, 4.0f, 20},
    [CH_VASCO] = {"Vasco", "Vasco", "Líder de projeto", "Rede de Contatos",
                  "Alcance de coleta 80% maior e 15% a mais de XP. Se pegar o Colega de Plantão, ele vem com 1 colega a mais.",
                  "Elimine 6000 inimigos no total.",
                  4, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.80f, 1.15f, 1.0f, 0.0f, 1.0f, 0, false, 0.0f, 0.0f, 0, 1},
    [CH_ZITO] = {"Zito", "Zito", "Financeiro", "Bônus de Produtividade",
                 "Ganha 25% a mais de Banco de Horas ao fim da partida e os inimigos soltam mais moedas.",
                 "Jogue 15 partidas.",
                 6, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.25f, 4, false},
    [CH_JV] = {"JV", "JV", "Gerente de produto", "Segunda Chance",
               "Começa a partida com o Ctrl+Z já ativo e causa 5% a mais de dano.",
               "Derrote a IARA uma vez.",
               7, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.05f, 0.0f, 1.0f, 0, true},
    [CH_LUCAS] = {"Lucas", "Prof. Lucas", "Engenharia de Software", "Metodologia Ágil",
                  "Poderes recarregam 10% mais rápido e ganha 10% a mais de XP. Vida máxima -10.",
                  "Sobreviva 9:30 em uma partida.",
                  11, -10.0f, 0.0f, 1.0f, 0.90f, 1.0f, 1.0f, 1.10f, 1.0f, 0.0f, 1.0f, 0, false},
    [CH_BAUDEL] = {"Baudel", "Prof. Baudel", "Interface Humano-Computador", "Feedback Imediato",
                   "Enquanto anda, os poderes recarregam 12% mais rápido.",
                   "Sobreviva 11:00 em uma partida.",
                   W_CALOR_ID, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0, false, 0.12f},
    [CH_GUILHERME] = {"Guilherme", "Prof. Guilherme", "Lógica para Computação", "Tautologia",
                      "Sempre verdadeiro: vida máxima +20 e armadura +1.",
                      "Jogue 10 partidas.",
                      W_NEGACAO_ID, 20.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0, false},
    [CH_DANILO] = {"Danilo", "Prof. Danilo", "Programação Imperativa e Funcional", "Função Pura",
                   "Sem efeitos colaterais: a cada 20 s, o próximo golpe que você levar é anulado.",
                   "Elimine 3000 inimigos no total.",
                   W_RECURSAO_ID, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0, false,
                   0.0f, 0.0f, 0, 0, 20.0f},
};

const SvCharacter *sv_character(int id)
{
    if (id < 0 || id >= CH_COUNT) return &characters[CH_ESTAGIARIO];
    return &characters[id];
}

int sv_weapon_owner(int weapon)
{
    for (int i = 0; i < CH_COUNT; i++)
    {
        if (characters[i].start_weapon == weapon) return i;
    }
    return -1;
}

// Poderes de conquista, do mais fácil para o mais difícil: Nova Conversa, Fibra Óptica e Aviso Prévio
#define W_AVISO_ID 1
#define W_NOVACONVERSA_ID 10
#define W_FIBRA_ID 13
static const int locked_powers[SV_LOCKED_POWERS] = {W_NOVACONVERSA_ID, W_FIBRA_ID, W_AVISO_ID};

int sv_locked_power(int index)
{
    return index >= 0 && index < SV_LOCKED_POWERS ? locked_powers[index] : -1;
}

const char *sv_weapon_unlock_text(int weapon)
{
    switch (weapon)
    {
    case W_NOVACONVERSA_ID: return "Chegue ao nível 15 em uma partida.";
    case W_FIBRA_ID: return "Elimine 900 inimigos em uma partida.";
    case W_AVISO_ID: return "Derrote 4 chefes em uma partida.";
    default: return NULL;
    }
}

bool sv_weapon_unlocked(int weapon, SvProgress progress)
{
    int owner = sv_weapon_owner(weapon);

    if (owner >= 0) return sv_character_unlocked(owner, progress);
    switch (weapon)
    {
    case W_NOVACONVERSA_ID: return progress.best_level >= 15;
    case W_FIBRA_ID: return progress.run_kills >= 900;
    case W_AVISO_ID: return progress.run_bosses >= 4;
    default: return true;
    }
}

// Tiers, pela dificuldade de liberar e pela força (peso no sorteio: quanto maior, mais aparece):
//   C (10): Grampeador, Caneca, Tabela-Verdade
//   B  (8): Nova Conversa, Post-its, Vera Fischer, Deploy
//   A  (6): Fibra Óptica, Colega de Plantão, Negação, Recursão, Prompt da IARA
//   S  (4): Aviso Prévio, Nota Fiscal, Não Perturbe, Mapa de Calor, Modus Ponens
int sv_weapon_weight(int weapon)
{
    //                           0  1  2  3  4  5  6  7   8  9 10 11 12 13 14 15 16
    static const int weights[] = {10, 4, 10, 8, 4, 8, 4, 4, 10, 6, 8, 6, 8, 6, 4, 6, 6};

    return weapon >= 0 && weapon < (int)(sizeof(weights) / sizeof(weights[0])) ? weights[weapon] : 10;
}

// De 0,4% no começo a 0,9% aos 10 minutos, mais 0,2% por nível de Sorte
int sv_heal_drop_chance(float seconds, int luck)
{
    float progress = seconds / SV_RUN_SECONDS;

    if (progress < 0.0f) progress = 0.0f;
    if (progress > 1.0f) progress = 1.0f;
    return 4 + (int)(5.0f * progress + 0.5f) + 2 * (luck > 0 ? luck : 0);
}

// O dobro, e 10% a mais sobre o minuto anterior a cada minuto completo
float sv_overtime_strength(float seconds_in_overtime)
{
    int minutes = seconds_in_overtime > 0.0f ? (int)(seconds_in_overtime / 60.0f) : 0;

    return SV_OVERTIME_MULT * powf(SV_OVERTIME_STEP, (float)minutes);
}

bool sv_character_unlocked(int id, SvProgress progress)
{
    switch (id)
    {
    case CH_ESTAGIARIO: return true;
    case CH_LAURA: return progress.run_bosses >= 1;
    case CH_ANDERSON: return progress.kills >= 1000;
    case CH_JULIO: return progress.runs >= 5;
    case CH_NICOLLAS: return progress.best_seconds >= 450;
    case CH_VASCO: return progress.kills >= 6000;
    case CH_ZITO: return progress.runs >= 15;
    case CH_JV: return progress.wins >= 1;
    case CH_LUCAS: return progress.best_seconds >= 570;
    case CH_BAUDEL: return progress.best_seconds >= 660;
    case CH_GUILHERME: return progress.runs >= 10;
    case CH_DANILO: return progress.kills >= 3000;
    default: return false;
    }
}

// -----------------------------------------------------------------------------
// Bancada do modo debug
// -----------------------------------------------------------------------------

// Fraca: só o poder inicial no nível 1 (o começo de uma partida). Média: 3 poderes e 3 passivas no nível 3,
// mais ou menos o que um jogador tem no meio da partida. Forte: 6 poderes e 6 passivas no nível 5, tudo no
// máximo que o jogo de hoje permite (a build completa, que o plano chama de imortal).
static const SvBancadaBuild bancada_builds[SV_BANCADA_BUILDS] = {
    {"fraca", 1, 0, 1},
    {"media", 3, 3, 3},
    {"forte", 6, 6, 5},
};

const SvBancadaBuild *sv_bancada_build(int build)
{
    if (build < 0 || build >= SV_BANCADA_BUILDS) return &bancada_builds[0];
    return &bancada_builds[build];
}

int sv_bancada_player_level(int build)
{
    const SvBancadaBuild *b = sv_bancada_build(build);

    return (b->weapons + b->passives) * b->level;
}
