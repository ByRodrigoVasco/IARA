#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include "sv_rules.h"

static const float boss_hp_table[BOSS_COUNT] = {770.0f, 1980.0f, 3520.0f, 7700.0f, 15400.0f};

// Tempo da curva de dificuldade em que cada ato do ciclo começa; o ato N termina onde o N+1 começa.
// São os horários dos chefes do jogo de antes (3:00, 4:45, 6:30, 8:15 e 10:00), para a força de cada ato continuar a mesma.
static const float curve_start[SV_ACT_COUNT + 1] = {0.0f, 180.0f, 285.0f, 390.0f, 495.0f, 600.0f};

float sv_boss_hp(SvBossId boss)
{
    if (boss < 0 || boss >= BOSS_COUNT) return 1.0f;
    return boss_hp_table[boss];
}

int sv_act_slot(int act)
{
    return act > 0 ? act % SV_ACT_COUNT : 0;
}

SvBossId sv_act_boss(int act)
{
    return (SvBossId)sv_act_slot(act);
}

int sv_act_cycle(int act)
{
    return act > 0 ? act / SV_ACT_COUNT + 1 : 1;
}

float sv_cycle_mult(int cycle)
{
    if (cycle < 1) cycle = 1;
    return 1.0f + SV_CYCLE_STEP * (float)(cycle - 1);
}

float sv_boss_hp_mult(int cycle)
{
    if (cycle <= 1) return 1.0f;
    return SV_BOSS_HP_EXTRA_FIRST + SV_CYCLE_STEP * (float)(cycle - 2);
}

bool sv_boss_born_in_rage(int cycle)
{
    return cycle >= 2;
}

float sv_boss_hp_for_act(int act)
{
    return sv_boss_hp(sv_act_boss(act)) * sv_boss_hp_mult(sv_act_cycle(act));
}

float sv_act_nominal_start(int act)
{
    return act > 0 ? SV_ACT_SECONDS + (float)(act - 1) * SV_ACT_SECONDS_LATER : 0.0f;
}

float sv_time_scale_factor(int scale)
{
    if (scale == 2) return 2.0f;
    if (scale == 3) return 3.0f;
    return SV_TIME_SCALE_X1;
}

int sv_time_scale_steps(int scale)
{
    return scale == 2 || scale == 3 ? scale : 1;
}

float sv_time_scale_step_dt(int scale, float dt)
{
    return dt * sv_time_scale_factor(scale) / (float)sv_time_scale_steps(scale);
}

float sv_act_seconds(int act)
{
    return act > 0 ? SV_ACT_SECONDS_LATER : SV_ACT_SECONDS;
}

void sv_act_label(int act, char *out, int size)
{
    static const struct { int value; const char *text; } numerals[] = {
        {1000, "M"}, {900, "CM"}, {500, "D"}, {400, "CD"}, {100, "C"}, {90, "XC"}, {50, "L"}, {40, "XL"}, {10, "X"}, {9, "IX"}, {5, "V"}, {4, "IV"}, {1, "I"},
    };
    int number = (act > 0 ? act : 0) + 1;
    int used;

    if (size <= 0) return;
    used = snprintf(out, (size_t)size, "ATO ");
    if (used < 0) used = 0;
    for (int i = 0; i < (int)(sizeof(numerals) / sizeof(numerals[0])); i++)
    {
        while (number >= numerals[i].value && used < size - 1)
        {
            used += snprintf(out + used, (size_t)(size - used), "%s", numerals[i].text);
            number -= numerals[i].value;
        }
    }
}

float sv_curve_seconds(int act, float seconds_in_act)
{
    int slot = sv_act_slot(act);
    float fraction = seconds_in_act / sv_act_seconds(act);

    // Hora Extra (ato VI em diante): as ondas ficam no nível do fim do ato V, sem voltar ao início, e só o ciclo as multiplica
    if (act >= SV_ACT_COUNT) return SV_CURVA_SECONDS;

    if (fraction < 0.0f) fraction = 0.0f;
    if (fraction > 1.0f) fraction = 1.0f;
    return curve_start[slot] + fraction * (curve_start[slot + 1] - curve_start[slot]);
}

// A curva de antes, em função do tempo da curva: 2 por segundo no início (era 1,2 e os jogadores acharam o começo parado) e perto de 10 no fim
static float base_spawn_rate(float curve_seconds)
{
    float minutes = curve_seconds / 60.0f;

    return 2.0f + 0.40f * minutes + 0.04f * minutes * minutes;
}

bool sv_start_flow(int act)
{
    return act == 0;
}

int sv_start_min_alive(int act, float seconds_in_act)
{
    if (!sv_start_flow(act)) return 0;
    if (seconds_in_act < 10.0f) return 6;
    if (seconds_in_act < 60.0f) return 10;
    if (seconds_in_act < 120.0f) return 20;
    return 35;
}

float sv_start_spawn_interval(int act, float seconds_in_act)
{
    if (!sv_start_flow(act)) return 0.0f;
    return seconds_in_act < 135.0f ? 1.0f : 0.5f;   // 0,5 s só a partir de 2:15 (passo 28)
}

float sv_spawn_rate(int act, float seconds_in_act)
{
    if (sv_start_flow(act)) return 1.0f / sv_start_spawn_interval(act, seconds_in_act);
    return base_spawn_rate(sv_curve_seconds(act, seconds_in_act)) * sv_cycle_mult(sv_act_cycle(act)) * sv_act_spawn_mult(act);
}

float sv_act_spawn_mult(int act)
{
    static const float mult[SV_ACT_COUNT] = {1.0f, 0.75f, 0.7f, 0.7f, 0.7f};   // Passo 39: II 1,0 -> 0,75; III a V 0,85 -> 0,7

    return act >= 0 && act < SV_ACT_COUNT ? mult[act] : 0.8f;   // Hora Extra (ato VI em diante): 1,0 -> 0,8
}

int sv_enemy_cap(int act)
{
    static const int cap[SV_ACT_COUNT] = {SV_START_ENEMY_CAP, 130, 140, 150, 160};   // Por posição no ciclo (a do ato I só vale no ato I)
    int slot = sv_act_slot(act);
    float base = act > 0 && slot == 0 ? 130.0f : (float)cap[slot];

    if (act <= 0) return SV_START_ENEMY_CAP;
    return (int)(base * sv_cycle_mult(sv_act_cycle(act)));
}

float sv_afogado_warn_progress(float timer)
{
    float start = SV_AFOGADO_SHOT_INTERVAL - SV_AFOGADO_SHOT_WARN;

    if (timer <= start) return 0.0f;
    return timer >= SV_AFOGADO_SHOT_INTERVAL ? 1.0f : (timer - start) / SV_AFOGADO_SHOT_WARN;
}

bool sv_calm_before_iara(int act, float seconds_in_act)
{
    return sv_act_boss(act) == BOSS_IARA && seconds_in_act >= sv_act_seconds(act) - SV_IARA_CALM_SECONDS && seconds_in_act < sv_act_seconds(act);
}

float sv_enemy_hp_scale(int act, float seconds_in_act)
{
    return (1.0f + sv_curve_seconds(act, seconds_in_act) / 90.0f) * sv_cycle_mult(sv_act_cycle(act));
}

float sv_esvaziado_hp_mult(int act)
{
    static const float mult[SV_ACT_COUNT] = {1.0f, 1.3f, 1.6f, 1.8f, 2.0f};

    return mult[sv_act_slot(act)];
}

int sv_caixa_base_count(int act)
{
    static const int count[SV_ACT_COUNT] = {SV_CAIXA_BASE_COUNT, 9, 8, 7, 6};

    return count[sv_act_slot(act)];
}

int sv_chamado_tier(int act)
{
    int slot = sv_act_slot(act);

    if (sv_act_cycle(act) > 1) return SV_CHAMADO_TIERS - 1;   // Hora Extra: todos dourados
    return slot < SV_CHAMADO_TIERS - 1 ? slot : SV_CHAMADO_TIERS - 1;
}

bool sv_chamado_forte(int act, float roll)
{
    return sv_chamado_tier(act) > 0 && roll < SV_CHAMADO_FORTE_CHANCE;
}

int sv_chamado_spawn_tier(int act, float roll)
{
    return sv_chamado_forte(act, roll) ? sv_chamado_tier(act) : 0;
}

static int clamp_tier(int tier)
{
    return tier < 0 ? 0 : (tier >= SV_CHAMADO_TIERS ? SV_CHAMADO_TIERS - 1 : tier);
}

float sv_chamado_hp_mult(int tier)
{
    static const float mult[SV_CHAMADO_TIERS] = {1.0f, 2.0f, 3.0f, 4.2f};   // Passo 34b: 1,7 / 2,6 / 3,8 antes (só 1 em 4 é forte)

    return mult[clamp_tier(tier)];
}

float sv_chamado_damage_mult(int tier)
{
    static const float mult[SV_CHAMADO_TIERS] = {1.0f, 1.3f, 1.6f, 2.0f};

    return mult[clamp_tier(tier)];
}

float sv_chamado_xp_mult(int tier)
{
    static const float mult[SV_CHAMADO_TIERS] = {1.0f, 3.0f, 5.0f, 7.0f};   // Passo 34b: 2 / 3 / 4 antes (o XP total do bando não cai tanto)

    return mult[clamp_tier(tier)];
}

float sv_chamado_speed_mult(int tier)
{
    static const float mult[SV_CHAMADO_TIERS] = {1.0f, 1.04f, 1.08f, 1.12f};

    return mult[clamp_tier(tier)];
}

float sv_enemy_damage_scale(int act, float seconds_in_act)
{
    float easing = act >= 2 && act < SV_ACT_COUNT ? SV_ACT_DAMAGE_EASING : 1.0f;   // Passo 35: atos III a V

    return (1.0f + sv_curve_seconds(act, seconds_in_act) / SV_CURVA_SECONDS * 0.8f) * sv_cycle_mult(sv_act_cycle(act)) * easing;
}

int sv_xp_to_next(int level)
{
    if (level < 1) level = 1;
    return 8 + level * 10 + (level * level) / 4;
}

int sv_xp_total_for_level(int level)
{
    int total = 0;

    for (int l = 1; l < level; l++) total += sv_xp_to_next(l);
    return total;
}

// Banco de Horas. Os níveis iniciais são baratos e fortes e os últimos caros e pequenos (o efeito é uma tabela, não uma conta linear).
static const int upgrade_max_table[UPG_COUNT] = {6, 7, 5, 6, 5, 4, 5, 4, 1};
static const int upgrade_base_cost[UPG_COUNT] = {20, 25, 20, 25, 20, 15, 25, 30, 300};

// Efeito acumulado em cada nível (veja sv_upgrade_effect). O último valor de cada linha é o teto de poder do upgrade.
static const float upgrade_effect_table[UPG_COUNT][8] = {
    {14.0f, 26.0f, 36.0f, 43.0f, 48.0f, 50.0f},                    // Vida: até +50
    {0.06f, 0.11f, 0.155f, 0.195f, 0.23f, 0.26f, 0.28f},           // Dano: até +0,28 (de 0,92 para 1,20, +30%)
    {0.05f, 0.09f, 0.12f, 0.14f, 0.16f},                           // Velocidade: até +16%
    {0.05f, 0.09f, 0.12f, 0.15f, 0.18f, 0.20f},                    // Recarga: até -20%
    {0.06f, 0.11f, 0.15f, 0.18f, 0.20f},                           // Área: até +20%
    {0.20f, 0.35f, 0.45f, 0.50f},                                  // Ímã: até +50% de alcance
    {0.06f, 0.11f, 0.15f, 0.18f, 0.20f},                           // XP: até +20%
    {0.04f, 0.07f, 0.10f, 0.12f},                                  // Armadura: até 12% do golpe (soma com o Crachá e o personagem, teto de 50%)
    {1.0f},                                                        // Recomeço: uma volta por partida
};

int sv_upgrade_max(SvUpgradeId id)
{
    if (id < 0 || id >= UPG_COUNT) return 0;
    return upgrade_max_table[id];
}

int sv_upgrade_cost(SvUpgradeId id, int current_level)
{
    if (id < 0 || id >= UPG_COUNT || current_level >= upgrade_max_table[id]) return -1;
    if (current_level < 0) current_level = 0;
    return (int)(upgrade_base_cost[id] * powf(1.0f + 0.9f * (float)current_level, 1.5f));
}

float sv_upgrade_effect(SvUpgradeId id, int level)
{
    if (id < 0 || id >= UPG_COUNT || level <= 0) return 0.0f;
    if (level > upgrade_max_table[id]) level = upgrade_max_table[id];
    return upgrade_effect_table[id][level - 1];
}

int sv_upgrade_total_cost(SvUpgradeId id)
{
    int total = 0;

    for (int level = 0; level < sv_upgrade_max(id); level++) total += sv_upgrade_cost(id, level);
    return total;
}

int sv_upgrade_all_cost(void)
{
    int total = 0;

    for (int id = 0; id < UPG_COUNT; id++) total += sv_upgrade_total_cost((SvUpgradeId)id);
    return total;
}

// Tabelas de antes do passo 6, só para o reembolso dos saves antigos (veja sv_meta_load)
static const int legacy_max_table[UPG_COUNT] = {8, 10, 6, 8, 6, 5, 8, 5, 1};
static const int legacy_base_cost[UPG_COUNT] = {40, 60, 50, 70, 50, 30, 60, 80, 400};

int sv_upgrade_legacy_spent(SvUpgradeId id, int level)
{
    int total = 0;

    if (id < 0 || id >= UPG_COUNT) return 0;
    if (level > legacy_max_table[id]) level = legacy_max_table[id];
    for (int l = 0; l < level; l++) total += (int)(legacy_base_cost[id] * powf(1.0f + 0.55f * (float)l, 1.25f));
    return total;
}

// Moedas pagas quando o chefe do ato cai: ato I a V; na Hora Extra repete a tabela vezes o multiplicador do ciclo
static const int act_coin_table[SV_ACT_COUNT] = {20, 30, 45, 60, 80};

int sv_act_coin_reward(int act)
{
    if (act < 0) act = 0;
    return (int)((float)act_coin_table[sv_act_slot(act)] * sv_cycle_mult(sv_act_cycle(act)) + 0.5f);
}

int sv_act_coins_total(int acts_done)
{
    int total = 0;

    for (int act = 0; act < acts_done; act++) total += sv_act_coin_reward(act);
    return total;
}

float sv_boss_hit_damage(float percent_of_base_hp)
{
    float fraction = percent_of_base_hp / 100.0f;

    if (fraction > SV_BOSS_HIT_CAP) fraction = SV_BOSS_HIT_CAP;
    if (fraction < 0.0f) fraction = 0.0f;
    return fraction * SV_BASE_HP;
}

float sv_boss_hit_on_max_hp(float hit, float max_hp)
{
    float result;

    if (max_hp <= 0.0f) max_hp = SV_BASE_HP;
    if (hit < 0.0f) hit = 0.0f;
    result = hit / SV_BASE_HP * max_hp;
    if (result > SV_BOSS_HIT_CAP * max_hp) result = SV_BOSS_HIT_CAP * max_hp;
    return result;
}

bool sv_boss_has_window(SvBossId boss)
{
    return (int)boss >= 0 && (int)boss < BOSS_COUNT;
}

float sv_boss_resist(SvBossId boss)
{
    if (boss == BOSS_IMPRESSORA || boss == BOSS_MODELO) return SV_BOSS_RESIST_LIGHT;
    return SV_BOSS_RESIST_FULL;   // Diego, Renê e IARA
}

float sv_boss_damage_mult(SvBossId boss, bool window_open)
{
    if (!sv_boss_has_window(boss)) return 1.0f;
    return window_open ? SV_BOSS_WINDOW_MULT : sv_boss_resist(boss);
}

int sv_prova_chain_length(int cycle)
{
    int length = 2 + (cycle < 1 ? 1 : cycle);

    return length > SV_PROVA_MAX_CHAIN ? SV_PROVA_MAX_CHAIN : length;
}

int sv_prova_next_color(int previous, float roll)
{
    int pool = previous >= 0 && previous < SV_PROVA_COLORS ? SV_PROVA_COLORS - 1 : SV_PROVA_COLORS;
    int color = (int)(roll * (float)pool);

    if (color < 0) color = 0;
    if (color >= pool) color = pool - 1;
    if (previous >= 0 && previous < SV_PROVA_COLORS && color >= previous) color++;   // Pula a cor anterior
    return color;
}

bool sv_prova_sequence_ok(const int *colors, int count)
{
    if (!colors || count < 1) return false;
    for (int i = 0; i < count; i++)
    {
        if (colors[i] < 0 || colors[i] >= SV_PROVA_COLORS) return false;
        if (i > 0 && colors[i] == colors[i - 1]) return false;
    }
    return true;
}

bool sv_prova_need_both(bool duo, int vivos, int chain_next)
{
    return duo && vivos >= 2 && chain_next == 0;
}

bool sv_event_cuts_flux(int id)
{
    return id != EV_TABELA;
}

bool sv_truth_cell_true(int col, int row, int phase)
{
    return (((col + row + phase) % 2) + 2) % 2 == 0;
}

int sv_truth_cell_of(float coordinate)
{
    return (int)floorf(coordinate / SV_TRUTH_CELL);
}

int sv_truth_phase(int start, float elapsed)
{
    int flips = elapsed > 0.0f ? (int)(elapsed / SV_TRUTH_FLIP_SECONDS) : 0;

    return ((start + flips) % 2 + 2) % 2;
}

bool sv_truth_in_grace(float elapsed)
{
    return elapsed >= 0.0f && fmodf(elapsed, SV_TRUTH_FLIP_SECONDS) < SV_TRUTH_GRACE;
}

float sv_truth_flip_in(float elapsed)
{
    return SV_TRUTH_FLIP_SECONDS - fmodf(elapsed > 0.0f ? elapsed : 0.0f, SV_TRUTH_FLIP_SECONDS);
}

int sv_iara_phase(float hp_fraction, int cycle)
{
    int phase = hp_fraction > SV_IARA_PHASE2_HP ? 1 : hp_fraction > SV_IARA_PHASE3_HP ? 2 : 3;

    if (cycle >= 2 && phase < 2) phase = 2;   // A IARA repetida da Hora Extra pula o Assistente
    return phase;
}

const char *sv_iara_phase_name(int phase)
{
    static const char *names[3] = {"ASSISTENTE", "TREINAMENTO", "MARÉ"};

    return phase >= 1 && phase <= 3 ? names[phase - 1] : "";
}

int sv_iara_terminals_needed(int cycle)
{
    int needed = cycle < 1 ? 1 : cycle;

    return needed > SV_IARA_MAX_TERMINALS ? SV_IARA_MAX_TERMINALS : needed;
}

float sv_iara_window_cap_percent(bool paired)
{
    return paired ? SV_IARA_PAIR_PERCENT : SV_IARA_WINDOW_PERCENT;
}

int sv_iara_false_terminals(int cycle)
{
    return cycle >= 2 ? 2 : 1;
}

float sv_iara_false_heal(float hp, float max_hp)
{
    float healed = hp + max_hp * SV_IARA_FALSE_HEAL_PERCENT / 100.0f;

    return healed > max_hp ? max_hp : healed;
}

int sv_iara_cables_to_pull(int cycle)
{
    return cycle >= 2 ? 3 : 2;
}

int sv_iara_cables_shown(int cycle)
{
    return cycle >= 2 ? 4 : 3;
}

void sv_iara_socket_pos(float tx, float ty, float base, int index, int count, float *x, float *y)
{
    float angle = base + (count > 0 ? (float)index / (float)count : 0.0f) * 2.0f * 3.14159265f;

    *x = tx + cosf(angle) * SV_IARA_SOCKET_DISTANCE;
    *y = ty + sinf(angle) * SV_IARA_SOCKET_DISTANCE;
}

void sv_iara_cable_shuffle(int *perm, int count, const float *rolls)
{
    bool identity = true;

    for (int i = 0; i < count; i++) perm[i] = i;
    for (int i = count - 1; i > 0; i--)
    {
        int j = (int)(rolls[i] * (float)(i + 1));
        int tmp;

        if (j > i) j = i;
        if (j < 0) j = 0;
        tmp = perm[i];
        perm[i] = perm[j];
        perm[j] = tmp;
    }
    for (int i = 0; i < count; i++)
    {
        if (perm[i] != i) identity = false;
    }
    if (identity && count > 1)
    {
        int tmp = perm[0];

        perm[0] = perm[1];
        perm[1] = tmp;
    }
}

bool sv_iara_pair_ok(float gap)
{
    return gap >= 0.0f && gap <= SV_IARA_PAIR_SECONDS;
}

float sv_iara_terminal_back(bool rage)
{
    return rage ? SV_IARA_TERMINAL_BACK_RAGE : SV_IARA_TERMINAL_BACK;
}

void sv_iara_answer_centers(float px, float py, float angle, float *safe_x, float *safe_y, float *fake_x, float *fake_y)
{
    *safe_x = px + cosf(angle) * SV_IARA_ANSWER_DISTANCE;
    *safe_y = py + sinf(angle) * SV_IARA_ANSWER_DISTANCE;
    *fake_x = px - cosf(angle) * SV_IARA_ANSWER_DISTANCE;
    *fake_y = py - sinf(angle) * SV_IARA_ANSWER_DISTANCE;
}

bool sv_iara_answer_outside(float dist_safe, float dist_fake)
{
    return dist_safe > SV_IARA_ANSWER_RADIUS && dist_fake > SV_IARA_ANSWER_RADIUS;
}

float sv_iara_answer_reach(void)
{
    return SV_PLAYER_BASE_SPEED * SV_IARA_ANSWER_WARN + SV_IARA_ANSWER_RADIUS + SV_IARA_ANSWER_REACH_SLACK;
}

float sv_iara_invert_seconds(float requested)
{
    if (requested < 0.0f) return 0.0f;
    return requested > SV_IARA_INVERT_MAX ? SV_IARA_INVERT_MAX : requested;
}

float sv_iara_tide_rise(float level, float dt)
{
    level += dt / SV_IARA_TIDE_SECONDS;
    return level > 1.0f ? 1.0f : level < 0.0f ? 0.0f : level;
}

float sv_iara_tide_after_disconnect(float level)
{
    level -= SV_IARA_TIDE_DROP;
    return level < 0.0f ? 0.0f : level > 1.0f ? 1.0f : level;
}

SvAreaRect sv_iara_dry_rect(SvAreaRect arena, SvAreaRect min_dry, float level)
{
    float left, top, right, bottom;
    SvAreaRect out;

    if (level < 0.0f) level = 0.0f;
    if (level > 1.0f) level = 1.0f;
    left = arena.x + (min_dry.x - arena.x) * level;
    top = arena.y + (min_dry.y - arena.y) * level;
    right = arena.x + arena.w + ((min_dry.x + min_dry.w) - (arena.x + arena.w)) * level;
    bottom = arena.y + arena.h + ((min_dry.y + min_dry.h) - (arena.y + arena.h)) * level;
    out.x = left;
    out.y = top;
    out.w = right - left;
    out.h = bottom - top;
    return out;
}

bool sv_iara_in_water(SvAreaRect arena, SvAreaRect dry, float x, float y)
{
    bool in_arena = x >= arena.x && x <= arena.x + arena.w && y >= arena.y && y <= arena.y + arena.h;
    bool in_dry = x >= dry.x && x <= dry.x + dry.w && y >= dry.y && y <= dry.y + dry.h;

    return in_arena && !in_dry;
}

float sv_iara_cooldown_scale(int phase, int pattern)
{
    if (phase <= 1) return 1.25f;   // Assistente: os golpes de hoje, um pouco mais lentos
    if (phase >= 3 && (pattern == 1 || pattern == 3)) return 0.6f;   // Maré: o Canto e as Mãos d'Água mais frequentes
    return 1.0f;
}

float sv_boss_window_seconds(int cycle)
{
    float seconds;

    if (cycle < 1) cycle = 1;
    seconds = SV_BOSS_WINDOW_SECONDS * (1.0f - SV_BOSS_WINDOW_CUT * (float)(cycle - 1));
    return seconds < SV_BOSS_WINDOW_MIN ? SV_BOSS_WINDOW_MIN : seconds;
}

float sv_boss_window_seconds_for(SvBossId boss, int cycle)
{
    float base = boss == BOSS_RENE ? SV_BOSS_WINDOW_SECONDS_RENE : SV_BOSS_WINDOW_SECONDS;
    float seconds;

    if (cycle < 1) cycle = 1;
    seconds = base * (1.0f - SV_BOSS_WINDOW_CUT * (float)(cycle - 1));
    return seconds < SV_BOSS_WINDOW_MIN ? SV_BOSS_WINDOW_MIN : seconds;
}

float sv_boss_window_seconds_custom(float base_seconds, int cycle)
{
    float seconds;
    float floor_seconds = SV_BOSS_WINDOW_MIN * (base_seconds / SV_BOSS_WINDOW_SECONDS);   // 60% da base (3 s para 5 s)

    if (cycle < 1) cycle = 1;
    seconds = base_seconds * (1.0f - SV_BOSS_WINDOW_CUT * (float)(cycle - 1));
    return seconds < floor_seconds ? floor_seconds : seconds;
}

float sv_boss_damage_mult_adj(SvBossId boss, bool window_open, float window_mult)
{
    if (!sv_boss_has_window(boss)) return 1.0f;
    return window_open ? window_mult : sv_boss_resist(boss);
}

bool sv_boss_window_can_open(float rearm)
{
    return rearm <= 0.0f;
}

float sv_boss_window_rearm_tick(float rearm, float dt)
{
    rearm -= dt;
    return rearm > 0.0f ? rearm : 0.0f;
}

bool sv_boss_rage_due(float fight_seconds)
{
    return fight_seconds >= SV_BOSS_RAGE_SECONDS;
}

bool sv_boss_rage_no_window(SvBossId boss)
{
    return boss == BOSS_IMPRESSORA || boss == BOSS_MODELO;
}

float sv_boss_rage_cooldown(SvBossId boss, bool rage, float cooldown)
{
    return rage && sv_boss_rage_no_window(boss) ? cooldown * SV_FURY_COOLDOWN_MULT : cooldown;
}

float sv_boss_rage_area(SvBossId boss, bool rage)
{
    return rage && sv_boss_rage_no_window(boss) ? SV_FURY_AREA_MULT : 1.0f;
}

float sv_boss_rage_speed(SvBossId boss, bool rage, float speed)
{
    float fast;

    if (!rage || !sv_boss_rage_no_window(boss)) return speed;
    fast = speed * SV_FURY_SPEED_MULT;
    if (fast > SV_PLAYER_BASE_SPEED) fast = SV_PLAYER_BASE_SPEED;
    return fast > speed ? fast : speed;
}

bool sv_boss_prediction_missed(float distance_to_prediction)
{
    return distance_to_prediction > SV_SOBREAJUSTE_TOLERANCE;
}

int sv_boss_combo_count(int cycle)
{
    int count = cycle - 1;

    if (count < 0) count = 0;
    return count > SV_BOSS_COMBO_MAX ? SV_BOSS_COMBO_MAX : count;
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
                     "Vida máxima +60 e 8% menos dano em cada golpe. Velocidade -5%.",
                     "Jogue 3 partidas.",
                     W_VERA_ID, 60.0f, 0.08f, 0.95f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0, false},
    [CH_JULIO] = {"Julio", "Julio", "Desenvolvedor back-end", "Deploy Contínuo",
                  "Velocidade +18% e, enquanto anda, os poderes recarregam 12% mais rápido. Vida máxima -10.",
                  "Derrote a Modelo (chegue ao ato III).",
                  5, -10.0f, 0.0f, 1.18f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0, false, 0.12f},
    [CH_NICOLLAS] = {"Nicollas", "Nicollas", "Suporte técnico", "Plantão Estendido",
                     "Poderes recarregam 12% mais rápido e, a cada 20 inimigos derrotados, ela recupera 4 de vida. Vida máxima -10.",
                     "Jogue 5 partidas.",
                     9, -10.0f, 0.0f, 1.0f, 0.88f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0, false, 0.0f, 4.0f, 20},
    [CH_VASCO] = {"Vasco", "Vasco", "Líder de projeto", "Rede de Contatos",
                  "Alcance de coleta 80% maior e 15% a mais de XP. Se pegar o Colega de Plantão, ele vem com 1 colega a mais.",
                  "Elimine 3000 inimigos no total.",
                  4, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.80f, 1.15f, 1.0f, 0.0f, 1.0f, 0, false, 0.0f, 0.0f, 0, 1},
    [CH_ZITO] = {"Zito", "Zito", "Financeiro", "Bônus de Produtividade",
                 "Ganha 25% a mais de Banco de Horas ao fim da partida e os inimigos soltam mais moedas.",
                 "Elimine 500 inimigos no total.",
                 6, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.25f, 4, false},
    [CH_JV] = {"JV", "JV", "Gerente de produto", "Segunda Chance",
               "Começa a partida com o Ctrl+Z já ativo e causa 5% a mais de dano.",
               "Derrote a IARA uma vez.",
               7, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.05f, 0.0f, 1.0f, 0, true},
    [CH_LUCAS] = {"Lucas", "Prof. Lucas", "Engenharia de Software", "Metodologia Ágil",
                  "Poderes recarregam 10% mais rápido e ganha 10% a mais de XP. Vida máxima -10.",
                  "Derrote a IARA uma vez.",
                  11, -10.0f, 0.0f, 1.0f, 0.90f, 1.0f, 1.0f, 1.10f, 1.0f, 0.0f, 1.0f, 0, false},
    [CH_BAUDEL] = {"Baudel", "Prof. Baudel", "Interface Humano-Computador", "Feedback Imediato",
                   "Ao levar um golpe, todos os poderes disparam na hora (a cada 8 s). Áreas dos poderes +10%.",
                   "Passe do ato VI da Hora Extra em uma partida.",
                   W_CALOR_ID, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0, false,
                   0.0f, 0.0f, 0, 0, 0.0f, 8.0f, 1.10f},
    [CH_GUILHERME] = {"Guilherme", "Prof. Guilherme", "Lógica para Computação", "Tautologia",
                      "Sempre verdadeiro: vida máxima +20 e 4% menos dano em cada golpe.",
                      "Derrote o Diego (chegue ao ato IV).",
                      W_NEGACAO_ID, 20.0f, 0.04f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0, false},
    [CH_DANILO] = {"Danilo", "Prof. Danilo", "Programação Imperativa e Funcional", "Função Pura",
                   "Sem efeitos colaterais: a cada 20 s, o próximo golpe que você levar é anulado.",
                   "Elimine 1000 inimigos no total.",
                   W_RECURSAO_ID, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0, false,
                   0.0f, 0.0f, 0, 0, 20.0f},
};

float sv_character_area_mult(int id)
{
    float mult = sv_character(id)->area_mult;

    return mult > 0.0f ? mult : 1.0f;
}

bool sv_feedback_ready(float every, float timer)
{
    return every > 0.0f && timer <= 0.0f;
}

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
//   C (10): Grampeador, Caneca, Tabela-Verdade, Elástico, Corretivo
//   B  (8): Nova Conversa, Post-its, Vera Fischer, Deploy
//   A  (6): Fibra Óptica, Colega de Plantão, Negação, Recursão, Prompt da IARA
//   S  (4): Aviso Prévio, Nota Fiscal, Não Perturbe, Mapa de Calor, Modus Ponens
int sv_weapon_weight(int weapon)
{
    //                           0  1  2  3  4  5  6  7   8  9 10 11 12 13 14 15 16  17  18
    static const int weights[] = {10, 4, 10, 8, 4, 8, 4, 4, 10, 6, 8, 6, 8, 6, 4, 6, 6, 10, 10};

    return weapon >= 0 && weapon < (int)(sizeof(weights) / sizeof(weights[0])) ? weights[weapon] : 10;
}

int sv_start_card_weight(int base_weight, int power_level)
{
    return power_level >= 1 && power_level < SV_START_POWER_LEVEL ? base_weight * SV_START_POWER_WEIGHT_MULT : base_weight;
}

bool sv_start_guarantee_due(int level_ups_before)
{
    return level_ups_before >= 0 && level_ups_before < SV_START_GUARANTEE_LEVEL_UPS;
}

int sv_tabela_cells(float base_cells, float area_mult)
{
    int n = (int)floorf(base_cells * area_mult + 0.5f);

    if (n % 2 == 0) n++;   // Sempre ímpar: o jogador fica na casa do meio
    if (n < SV_TABELA_MIN_CELLS) n = SV_TABELA_MIN_CELLS;
    if (n > SV_TABELA_MAX_CELLS) n = SV_TABELA_MAX_CELLS;
    return n;
}

void sv_tabela_board(float px, float py, int cells, int *gx0, int *gy0)
{
    *gx0 = (int)floorf(px / SV_TABELA_CELL) - cells / 2;
    *gy0 = (int)floorf(py / SV_TABELA_CELL) - cells / 2;
}

bool sv_tabela_cell_hot(int gx, int gy, int phase)
{
    return (((gx + gy) % 2) + 2) % 2 == (phase & 1);
}

bool sv_tabela_point_hot(float x, float y, int gx0, int gy0, int cells, int phase)
{
    int gx = (int)floorf(x / SV_TABELA_CELL), gy = (int)floorf(y / SV_TABELA_CELL);

    if (gx < gx0 || gy < gy0 || gx >= gx0 + cells || gy >= gy0 + cells) return false;
    return sv_tabela_cell_hot(gx, gy, phase);
}

float sv_ponto_segmento_dist(float px, float py, float ax, float ay, float bx, float by)
{
    float dx = bx - ax, dy = by - ay;
    float len2 = dx * dx + dy * dy;
    float t = 0.0f;

    if (len2 > 0.0001f)
    {
        t = ((px - ax) * dx + (py - ay) * dy) / len2;
        if (t < 0.0f) t = 0.0f;
        if (t > 1.0f) t = 1.0f;
    }
    return hypotf(px - (ax + dx * t), py - (ay + dy * t));
}

bool sv_corretivo_atinge(float px, float py, float ax, float ay, float bx, float by, float raio, float folga)
{
    return sv_ponto_segmento_dist(px, py, ax, ay, bx, by) < raio + folga;
}

bool sv_corretivo_liga(float ax, float ay, bool anterior_vivo, float bx, float by)
{
    return anterior_vivo && hypotf(bx - ax, by - ay) <= SV_CORRETIVO_LIGACAO_MAX;
}

int sv_passive_slots(int passive_count, bool has_lanterna)
{
    int used = passive_count - (has_lanterna ? 1 : 0);

    return used < 0 ? 0 : used;
}

// De 1,0% no começo a 2,0% no fim do ato V da curva (e fica nisso depois), mais 0,1% por nível de Sorte (10 níveis, o mesmo máximo de antes); era 0,4% a 0,9% antes do passo 30
int sv_heal_drop_chance(float seconds, int luck)
{
    float progress = seconds / SV_CURVA_SECONDS;

    if (progress < 0.0f) progress = 0.0f;
    if (progress > 1.0f) progress = 1.0f;
    return 10 + (int)(10.0f * progress + 0.5f) + (luck > 0 ? luck : 0);
}

float sv_damage_reduction(float armor)
{
    if (!(armor > 0.0f)) return 0.0f;   // Inclui NaN
    return armor > SV_DAMAGE_REDUCTION_CAP ? SV_DAMAGE_REDUCTION_CAP : armor;
}

float sv_damage_after_armor(float amount, float armor)
{
    float damage = amount * (1.0f - sv_damage_reduction(armor));

    return damage < 1.0f ? 1.0f : damage;
}

float sv_heal_cap_per_second(float max_hp)
{
    return max_hp > 0.0f ? max_hp * SV_HEAL_CAP_PERCENT : 0.0f;
}

float sv_heal_bucket_refill(float bucket, float max_hp, float dt)
{
    float size = sv_heal_cap_per_second(max_hp) * SV_HEAL_BUCKET_SECONDS;

    if (dt < 0.0f) dt = 0.0f;
    bucket += sv_heal_cap_per_second(max_hp) * dt;
    if (bucket > size) bucket = size;
    return bucket < 0.0f ? 0.0f : bucket;
}

float sv_heal_bucket_take(float *bucket, float amount)
{
    float given = amount;

    if (!(amount > 0.0f)) return 0.0f;
    if (given > *bucket) given = *bucket > 0.0f ? *bucket : 0.0f;
    *bucket -= given;
    return given;
}

float sv_vera_cooldown(float cooldown)
{
    return cooldown < SV_VERA_MIN_COOLDOWN ? SV_VERA_MIN_COOLDOWN : cooldown;
}

float sv_vera_immunity(float immunity, float cooldown)
{
    float limit = cooldown - SV_VERA_MIN_VULNERABLE;

    if (limit < 0.0f) limit = 0.0f;
    if (immunity > limit) immunity = limit;
    return immunity > 0.0f ? immunity : 0.0f;
}

bool sv_marmita_card_available(float hp, float max_hp)
{
    return max_hp > 0.0f && hp < max_hp * SV_MARMITA_CARD_BELOW;
}

float sv_marmita_card_heal(float max_hp)
{
    return max_hp > 0.0f ? max_hp * SV_MARMITA_CARD_HEAL : 0.0f;
}

int sv_bonus_card_points(int cycle)
{
    return 100 * (cycle > 1 ? cycle : 1);
}

// Regras novas (passo 36): um marco por ato e o resto por partidas e abates.
static bool character_rule_now(int id, SvProgress progress)
{
    switch (id)
    {
    case CH_ESTAGIARIO: return true;
    case CH_LAURA: return progress.run_bosses >= 1;          // Derrotar a Impressora
    case CH_JULIO: return progress.best_act >= 3;            // Derrotar a Modelo (chegar ao ato III)
    case CH_GUILHERME: return progress.best_act >= 4;        // Derrotar o Diego (chegar ao ato IV)
    case CH_ANDERSON: return progress.runs >= 3;
    case CH_NICOLLAS: return progress.runs >= 5;
    case CH_ZITO: return progress.kills >= 500;
    case CH_DANILO: return progress.kills >= 1000;
    case CH_VASCO: return progress.kills >= 3000;
    case CH_JV: return progress.wins >= 1;                   // Vencer a IARA
    case CH_LUCAS: return progress.wins >= 1;
    case CH_BAUDEL: return progress.best_act >= 7;           // Passar do ato VI (vencer o primeiro chefe da Hora Extra)
    default: return false;
    }
}

// Regras de antes do passo 36, só para o legado dos saves antigos (veja sv_legacy_unlocked_mask)
static bool character_rule_old(int id, SvProgress progress)
{
    switch (id)
    {
    case CH_ESTAGIARIO: return true;
    case CH_LAURA: return progress.run_bosses >= 1;
    case CH_ANDERSON: return progress.kills >= 1000;
    case CH_JULIO: return progress.runs >= 5;
    case CH_NICOLLAS: return progress.best_act >= 4;
    case CH_VASCO: return progress.kills >= 6000;
    case CH_ZITO: return progress.runs >= 15;
    case CH_JV: return progress.wins >= 1;
    case CH_LUCAS: return progress.best_act >= 5;
    case CH_BAUDEL: return progress.best_act >= 6;
    case CH_GUILHERME: return progress.runs >= 10;
    case CH_DANILO: return progress.kills >= 3000;
    default: return false;
    }
}

bool sv_character_unlocked_now(int id, SvProgress progress)
{
    return character_rule_now(id, progress);
}

bool sv_character_unlocked_old(int id, SvProgress progress)
{
    return character_rule_old(id, progress);
}

unsigned sv_legacy_unlocked_mask(SvProgress progress)
{
    unsigned mask = 0;

    for (int id = 0; id < CH_COUNT; id++)
    {
        if (character_rule_old(id, progress)) mask |= 1u << id;
    }
    return mask;
}

bool sv_character_unlocked(int id, SvProgress progress)
{
    if (id < 0 || id >= CH_COUNT) return false;
    return character_rule_now(id, progress) || ((progress.legacy >> id) & 1u) != 0;
}

// -----------------------------------------------------------------------------
// Bancada do modo debug
// -----------------------------------------------------------------------------

// Fraca: só o poder inicial no nível 1 (o começo de uma partida). Média: 3 poderes e 3 passivas no nível 5,
// mais ou menos o que um jogador tem no meio da partida (30 escolhas, perto do nível 30 do plano). Forte: as 5 vagas
// de poderes e de passivas no nível 10, a build completa (100 escolhas) que o plano chama de imortal.
static const SvBancadaBuild bancada_builds[SV_BANCADA_BUILDS] = {
    {"fraca", 1, 0, 1},
    {"media", 3, 3, 5},
    {"forte", 5, 5, 10},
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

// -----------------------------------------------------------------------------
// Spawn por ato: eventos, especiais com teto, Eco e Auditor
// -----------------------------------------------------------------------------

float sv_event_trigger_time(int index)
{
    return index <= 0 ? 60.0f : 120.0f;
}

float sv_event_trigger_time_for_act(int act, int index)
{
    return sv_event_trigger_time(index) * sv_act_seconds(act) / SV_ACT_SECONDS;
}

static const char *const event_titles[EV_COUNT] = {
    "CAIXA DE ENTRADA CHEIA", "PAREDE DE DADOS", "BANDO DE ALUCINAÇÕES", "INVASÃO DE CRACHÁS", "RESPOSTA AUTOMÁTICA EM MASSA", "MARÉ", "TABELA-VERDADE"};

const char *sv_event_title(SvEventId event)
{
    return event >= 0 && event < EV_COUNT ? event_titles[event] : "";
}

// Duração depois do aviso e instantes em que cada passo solta o seu grupo (a lista termina em -1)
static const float event_duration[EV_COUNT] = {12.0f, 13.0f, 10.0f, 12.0f, 12.0f, 14.0f, 9.0f};
static const float event_steps[EV_COUNT][6] = {
    {0.0f, 6.0f, -1.0f},                        // Caixa: dois cercos
    {0.0f, 3.5f, 7.0f, -1.0f},                  // Parede: três paredes, uma de cada lado, com menos intervalo (passo 13: eram 5 s)
    {0.0f, 3.0f, 6.0f, 9.0f, -1.0f},            // Bando: quatro grupos
    {0.0f, 2.5f, 5.0f, 7.5f, 10.0f, -1.0f},     // Crachás: cinco levas em linha
    {0.0f, 6.0f, -1.0f},                        // Resposta em massa: dois grupos
    {0.0f, 8.0f, -1.0f},                        // Maré: o semicírculo e a segunda leva
    {-1.0f},                                    // Tabela-Verdade: o chão machuca, não solta inimigos
};

float sv_event_duration(SvEventId event)
{
    return event >= 0 && event < EV_COUNT ? event_duration[event] : 0.0f;
}

int sv_event_steps(SvEventId event)
{
    int count = 0;

    if (event < 0 || event >= EV_COUNT) return 0;
    while (event_steps[event][count] >= 0.0f) count++;
    return count;
}

float sv_event_step_time(SvEventId event, int step)
{
    if (step < 0 || step >= sv_event_steps(event)) return -1.0f;
    return event_steps[event][step];
}

float sv_event_ring_radius(float screen_w, float screen_h)
{
    float zoom, half_w, half_h;

    if (screen_w <= 0.0f || screen_h <= 0.0f)
    {
        screen_w = 1280.0f;
        screen_h = 720.0f;
    }
    zoom = screen_h / 720.0f;
    if (zoom < 0.75f) zoom = 0.75f;
    half_w = screen_w / 2.0f / zoom;
    half_h = screen_h / 2.0f / zoom;
    return SV_EVENT_RING_FRACTION * (half_w < half_h ? half_w : half_h);
}

unsigned sv_event_mask(int act)
{
    // Estreia por ato (Parte 2): I a caixa; II a parede e o bando; III a parede, os crachás e a resposta em massa;
    // IV a parede, o bando e a Tabela-Verdade (passo 19); V todos, com a Maré
    static const unsigned by_slot[SV_ACT_COUNT] = {
        1u << EV_CAIXA,
        (1u << EV_PAREDE) | (1u << EV_ALUCINACOES),
        (1u << EV_PAREDE) | (1u << EV_CRACHAS) | (1u << EV_RESPOSTA),
        (1u << EV_PAREDE) | (1u << EV_ALUCINACOES) | (1u << EV_TABELA),
        (1u << EV_COUNT) - 1u,
    };

    if (act >= SV_ACT_COUNT) return (1u << EV_COUNT) - 1u;   // Hora Extra: qualquer evento
    return by_slot[sv_act_slot(act)];
}

int sv_event_simultaneous(int cycle)
{
    return cycle >= 2 ? 2 : 1;
}

static const int special_cap_base[SV_SPECIAL_COUNT] = {6, 2, 1};
static const float special_interval[SV_SPECIAL_COUNT][2] = {{5.0f, 8.0f}, {20.0f, 24.0f}, {60.0f, 90.0f}};

int sv_special_cap(SvSpecialId special, int cycle)
{
    if (special < 0 || special >= SV_SPECIAL_COUNT) return 0;
    return special_cap_base[special] + (cycle > 1 ? cycle - 1 : 0);
}

float sv_special_interval_min(SvSpecialId special)
{
    return special >= 0 && special < SV_SPECIAL_COUNT ? special_interval[special][0] : 0.0f;
}

float sv_special_interval_max(SvSpecialId special)
{
    return special >= 0 && special < SV_SPECIAL_COUNT ? special_interval[special][1] : 0.0f;
}

bool sv_special_in_act(SvSpecialId special, int act)
{
    int slot = sv_act_slot(act);

    if (act >= SV_ACT_COUNT) return special >= 0 && special < SV_SPECIAL_COUNT;   // Hora Extra: todos
    if (special == SV_SPECIAL_ECO) return slot >= 4;
    return (special == SV_SPECIAL_AFOGADO || special == SV_SPECIAL_AUDITOR) && slot >= 3;
}

int sv_enemy_debut(int type)
{
    static const int debut[11] = {0, 1, 0, 1, 1, 2, 2, 3, 3, 4, 2};   // A Notificação estreia no ato II (passo 17)

    return type >= 0 && type < 11 ? debut[type] : 0;
}

float sv_auditor_refund(float carried)
{
    return carried > 0.0f ? carried * (1.0f + SV_AUDITOR_BONUS) : 0.0f;
}

int sv_nav_tier(int level)
{
    if (level >= 4) return SV_NAV_TIER_CAMINHO;
    if (level == 3) return SV_NAV_TIER_OLHA;
    return SV_NAV_TIER_BASICO;
}

bool sv_nav_stuck(float moved, float speed, float window)
{
    if (!(speed > 0.0f) || !(window > 0.0f) || !(moved >= 0.0f)) return false;   // Dados inválidos (inclusive NaN) nunca contam como travado
    return moved < speed * window * SV_NAV_STUCK_FRACTION;
}

bool sv_nav_offscreen(float dx, float dy)
{
    return fabsf(dx) > SV_NAV_OFFSCREEN_X || fabsf(dy) > SV_NAV_OFFSCREEN_Y;
}

// -----------------------------------------------------------------------------
// Pontuação da partida
// -----------------------------------------------------------------------------

static int non_negative(int value)
{
    return value > 0 ? value : 0;
}

int sv_score_kill_points(int level, bool overtime)
{
    if (level < 1 || level > SV_SCORE_LEVELS) return 0;
    return level * SV_SCORE_PER_KILL_LEVEL * (overtime ? SV_SCORE_EXTRA_KILL_MULT : 1);
}

int sv_score_acts_points(int acts)
{
    acts = non_negative(acts);
    return SV_SCORE_PER_ACT * (acts * (acts + 1) / 2);
}

int sv_score_kills_total(const SvScoreInput *in)
{
    int total = 0;

    for (int i = 0; i < SV_SCORE_LEVELS; i++) total += non_negative(in->kills[i]) + non_negative(in->extra_kills[i]);
    return total;
}

int sv_score_total(const SvScoreInput *in)
{
    int seconds = non_negative(in->seconds);
    int extra_seconds = non_negative(in->extra_seconds);
    int score = 0;

    if (extra_seconds > seconds) extra_seconds = seconds;
    for (int i = 0; i < SV_SCORE_LEVELS; i++)
    {
        score += non_negative(in->kills[i]) * sv_score_kill_points(i + 1, false);
        score += non_negative(in->extra_kills[i]) * sv_score_kill_points(i + 1, true);
    }
    score += (seconds - extra_seconds) * SV_SCORE_PER_SECOND + extra_seconds * SV_SCORE_PER_SECOND_EXTRA;
    score += sv_score_acts_points(in->acts);
    score += non_negative(in->bonus);
    return score;
}

bool sv_score_better(int score_a, int acts_a, int seconds_a, long order_a, int score_b, int acts_b, int seconds_b, long order_b)
{
    if (score_a != score_b) return score_a > score_b;
    if (acts_a != acts_b) return acts_a > acts_b;
    if (seconds_a != seconds_b) return seconds_a < seconds_b;
    return order_a < order_b;
}

int sv_score_bonus_limit(int acts, int cards_possible)
{
    int cycle = non_negative(acts) / SV_ACT_COUNT + 1;

    return sv_bonus_card_points(cycle) * non_negative(cards_possible);
}
