#include <math.h>
#include <string.h>
#include "raymath.h"
#include "sv_game.h"
#include "sv_audio.h"
#include "sv_map.h"
#include "sv_nav.h"
#include "sv_medicao.h"

/*
 * Chefes e perigos. Todo golpe de chefe passa por sv_boss_hit_damage(), que o limita a 30% da vida base,
 * e cada um tem um aviso antes de causar dano (a área aparece e vai enchendo). O número do golpe é percentual da
 * vida MÁXIMA de quem apanha (sv_boss_hit_on_max_hp), aplicado antes da armadura.
 *
 * Impressora, Modelo e Diego têm resistência (só 50% ou 25% do dano fora da janela), uma janela de vulnerabilidade
 * aberta pela mecânica de cada um (150% do dano), fúria depois de 3 min de luta e, na Hora Extra, golpes combinados.
 * Renê e IARA seguem como antes: o rework deles está pendente.
 */

typedef struct
{
    float hold_distance;   // Distância que o chefe tenta manter do jogador
    float speed;
    float radius;
} BossStats;

static const BossStats boss_stats[BOSS_COUNT] = {
    {170.0f, 34.0f, 26.0f},
    {210.0f, 38.0f, 28.0f},
    {110.0f, 58.0f, 22.0f},
    {0.0f, 0.0f, 30.0f},   // Renê não sai da cadeira; raio do tamanho do sprite de 80 px
    {230.0f, 42.0f, 38.0f},
};

// Recarga de cada golpe, em ordem de prioridade.
static const float pattern_cooldown[BOSS_COUNT][4] = {
    {14.0f, 9.0f, 9.0f, 0.0f},    // justa causa, papelada, leque (o leque atola o papel e abre a janela: é raro)
    {15.0f, 11.0f, 8.0f, 0.0f},   // sobreajuste, olhar, rastro
    {18.0f, 13.0f, 10.0f, 10.0f}, // crachás, porta, acesso, garras (as garras expõem o Diego e abrem a janela)
    {8.0f, 10.0f, 7.0f, 5.0f},    // martelo, sombra, corrente, contrato
    {16.0f, 12.0f, 9.0f, 7.0f},   // resposta confiante, canto, onda, mãos
};

// Recarga do golpe agora: na fúria alguns golpes saem bem mais rápido (a fúria muda o jeito de lutar)
static float cooldown_of(const SvBoss *b, int k)
{
    float base = pattern_cooldown[b->id][k];

    if (!b->rage) return base;
    if (b->id == BOSS_IMPRESSORA)
    {
        if (k == 1) return 6.0f;   // Papelada cobre metade da arena
        if (k == 2) return 2.2f;   // Leque sem pausa
    }
    else if (b->id == BOSS_MODELO)
    {
        if (k == 0) return 11.0f;  // Dois Sobreajustes seguidos (o segundo sai logo atrás do primeiro)
        if (k == 2) return 6.0f;
    }
    else if (b->id == BOSS_DIEGO)
    {
        if (k == 1) return 11.0f;  // Duas portas por vez
        if (k == 3) return 4.5f;   // Pelas Costas a cada poucos segundos
    }
    return base;
}

// Os golpes combinados da Hora Extra saem destes dois, por chefe (nenhum deles usa a ação marcada nem abre janela)
static const int combo_list[BOSS_COUNT][2] = {{0, 1}, {1, 2}, {2, 0}, {-1, -1}, {-1, -1}};

static SvHazard *new_hazard(void)
{
    for (int i = 0; i < SV_MAX_HAZARDS; i++)
    {
        if (!sv_run.hazards[i].alive)
        {
            memset(&sv_run.hazards[i], 0, sizeof(SvHazard));
            sv_run.hazards[i].alive = true;
            return &sv_run.hazards[i];
        }
    }
    return NULL;
}

// Os primeiros chefes batem mais leve, para o jogador sem upgrades chegar ao fim do ato
static const float boss_damage_scale[BOSS_COUNT] = {0.72f, 0.77f, 0.61f, 1.05f, 1.2f};

static float boss_hit(float percent)
{
    int id = sv_run.boss.id;

    if (id < 0 || id >= BOSS_COUNT) id = BOSS_COUNT - 1;
    float damage = sv_boss_hit_damage(percent) * boss_damage_scale[id];

    // Ajustar a dificuldade nunca fura o teto de 30% da vida base
    if (damage > SV_BASE_HP * SV_BOSS_HIT_CAP) damage = SV_BASE_HP * SV_BOSS_HIT_CAP;
    return damage;
}

static SvHazard *add_circle(Vector2 pos, float radius, float warn, float life, float percent, int effect, float effect_time, int sprite)
{
    SvHazard *h = new_hazard();

    if (!h) return NULL;
    h->kind = HZ_CIRCLE;
    h->sprite = sprite;
    h->pos = pos;
    h->radius = radius;
    h->warn = h->warn_total = warn;
    h->life = h->max_life = life;
    h->damage = boss_hit(percent);
    h->effect = effect;
    h->effect_time = effect_time;
    return h;
}

static SvHazard *add_projectile(Vector2 pos, Vector2 velocity, float radius, float life, float percent, int sprite)
{
    SvHazard *h = new_hazard();

    if (!h) return NULL;
    h->kind = HZ_PROJ;
    h->sprite = sprite;
    h->pos = pos;
    h->vel = velocity;
    h->radius = radius;
    h->life = h->max_life = life;
    h->damage = boss_hit(percent);
    h->angle = atan2f(velocity.y, velocity.x) * RAD2DEG;
    return h;
}

static SvHazard *add_beam(Vector2 pos, float angle, float length, float half_width, float warn, float life, float percent, float tick, int sprite)
{
    SvHazard *h = new_hazard();

    if (!h) return NULL;
    h->kind = HZ_BEAM;
    h->sprite = sprite;
    h->pos = pos;
    h->angle = angle;
    h->length = length;
    h->radius = half_width;
    h->warn = h->warn_total = warn;
    h->life = h->max_life = life;
    h->damage = boss_hit(percent);
    h->tick = tick;
    return h;
}

void sv_boss_clear_hazards(void)
{
    for (int i = 0; i < SV_MAX_HAZARDS; i++) sv_run.hazards[i].alive = false;
}

static Vector2 unit_toward(Vector2 from, Vector2 to)
{
    Vector2 d = Vector2Subtract(to, from);
    float length = Vector2Length(d);

    if (length < 0.001f) return (Vector2){1.0f, 0.0f};
    return Vector2Scale(d, 1.0f / length);
}

static Vector2 around_player(float min_distance, float max_distance)
{
    float angle = sv_rand() * 2.0f * PI;
    float distance = sv_rand_range(min_distance, max_distance);

    return Vector2Add(sv_player_pos(), (Vector2){cosf(angle) * distance, sinf(angle) * distance});
}

static Vector2 clamp_world(Vector2 p)
{
    p.x = Clamp(p.x, 30.0f, SV_WORLD_W - 30.0f);
    p.y = Clamp(p.y, 30.0f, SV_WORLD_H - 30.0f);
    return p;
}

// Golpe do chefe em quem apanha: o número do golpe é percentual da vida máxima do alvo (antes da armadura)
static void hurt_target_boss(int index, float hit, int effect, float effect_time)
{
    sv_hurt_target(index, sv_boss_hit_on_max_hp(hit, sv_target_max_hp(index)), effect, effect_time);
}

// A mecânica do chefe foi bem jogada: abre a janela de vulnerabilidade (renova se já estava aberta). Nada acontece com Renê e IARA
static void open_window(SvBoss *b, const char *text)
{
    float seconds;

    if (!sv_boss_has_window((SvBossId)b->id)) return;
    seconds = sv_boss_window_seconds(b->cycle);
    if (seconds > b->window) b->window = seconds;
    b->window_total = b->window;
    b->combo_left = 0;   // Um golpe combinado pendente cai: o chefe está parado
    if (text) sv_banner(text, 1.2f);
}

static void enter_rage(SvBoss *b)
{
    static const char *names[3] = {"FILA DE IMPRESSÃO", "OVERFITTING TOTAL", "PLANTÃO DAS 03:12"};

    b->rage = true;
    sv_banner(names[b->id], 3.0f);
    sv_sfx(SND_chefeSurge);
}

// -----------------------------------------------------------------------------
// Chefe
// -----------------------------------------------------------------------------

void sv_boss_spawn(int id)
{
    SvBoss *b = &sv_run.boss;
    float angle = sv_rand() * 2.0f * PI;

    memset(b, 0, sizeof(*b));
    b->active = true;
    b->id = id;
    // A vida base do chefe vezes o multiplicador do ciclo do ato (1,5x no ato VI em diante, 2x no ato XI...)
    b->max_hp = sv_boss_hp(id) * sv_cycle_mult(sv_act_cycle(sv_run.act_number));
    b->hp = b->max_hp;
    b->radius = boss_stats[id].radius;
    b->cycle = sv_act_cycle(sv_run.act_number);
    b->shields = id == BOSS_RENE ? 3 : 0;
    b->pos = clamp_world(Vector2Add(sv_player_pos(), (Vector2){cosf(angle) * 320.0f, sinf(angle) * 320.0f}));
    for (int k = 0; k < 4; k++) b->cooldown[k] = 2.0f + 1.5f * (float)k;

    sv_medicao_chefe_surgiu(id);
    sv_banner(sv_boss_name(id), 3.5f);
    sv_sfx(SND_chefeSurge);
}

static void spawn_defeat_rewards(SvBoss *b)
{
    int coins = 6 + 3 * b->id;

    sv_spawn_fx(FX_EXPLOSION, b->pos, 0.6f, 2.0f);
    sv_spawn_fx(FX_EXPLOSION, Vector2Add(b->pos, (Vector2){-22, 10}), 0.6f, 1.4f);
    sv_spawn_fx(FX_EXPLOSION, Vector2Add(b->pos, (Vector2){22, -10}), 0.6f, 1.4f);

    sv_add_gem(b->pos, 3, 1.0f);
    sv_add_gem(Vector2Add(b->pos, (Vector2){18, 12}), 0, 40.0f * (float)(b->id + 1));
    for (int i = 0; i < coins; i++)
    {
        sv_add_gem(Vector2Add(b->pos, (Vector2){sv_rand_range(-40, 40), sv_rand_range(-40, 40)}), 1, 1.0f);
    }
}

bool sv_damage_boss(float amount)
{
    SvBoss *b = &sv_run.boss;

    if (!b->active || b->invulnerable > 0.0f) return false;

    // Resistência fora da janela, 150% dentro dela; o damage_dealt conta só o que sobrou depois dela
    amount *= sv_boss_damage_mult((SvBossId)b->id, b->window > 0.0f);
    if (sv_run.cheats[CHEAT_ONE_HIT]) amount *= 1000.0f;
    sv_credit_damage(fminf(amount, fmaxf(b->hp, 0.0f)));
    sv_spawn_damage_text(b->pos, fminf(amount, fmaxf(b->hp, 0.0f)), -1, false);
    b->hp -= amount;
    b->hurt_flash = 0.08f;
    sv_sfx(SND_acertaInimigo);

    if (b->id == BOSS_RENE)
    {
        float fraction = b->hp / b->max_hp;
        int shields = fraction > 0.75f ? 3 : fraction > 0.5f ? 2 : fraction > 0.25f ? 1 : 0;

        if (shields < b->shields)
        {
            b->shields = shields;
            b->invulnerable = 1.0f;
            sv_sfx(SND_reneEscudoCai);
            sv_banner("ESCUDO PERDIDO", 1.5f);
        }
    }

    if (b->hp <= 0.0f)
    {
        b->active = false;
        sv_medicao_chefe_caiu(b->id);
        sv_run.bosses_defeated++;
        sv_run.coins += sv_act_coin_reward(sv_run.act_number);   // Ato concluído: o Banco de Horas do ato (na dupla o total fica num só lugar, a partida)
        sv_sfx(SND_chefeMorre);
        spawn_defeat_rewards(b);
        sv_boss_clear_hazards();

        if (b->id == BOSS_IARA && !sv_run.endless)
        {
            // A primeira IARA decide a partida; nos ciclos da Hora Extra ela é só mais um chefe e o jogo segue
            sv_run.phase = SV_WON;
            sv_run.banner = 0.0f;   // O nome dela não fica por cima da tela de vitória
            sv_music_play(MUS_VITORIA);
        }
        else
        {
            sv_banner("CHEFE DERROTADO", 2.5f);
            sv_act_advance();   // O ato seguinte começa agora e traz o aviso dele
        }
        return true;
    }

    return false;
}

bool sv_boss_window_open(void)
{
    return sv_run.boss.active && sv_run.boss.window > 0.0f;
}

float sv_boss_window_left(void)
{
    return sv_run.boss.active && sv_run.boss.window > 0.0f ? sv_run.boss.window : 0.0f;
}

float sv_boss_window_total(void)
{
    return sv_run.boss.active ? sv_run.boss.window_total : 0.0f;
}

bool sv_boss_in_rage(void)
{
    return sv_run.boss.active && sv_run.boss.rage;
}

float sv_boss_rage_left(void)
{
    const SvBoss *b = &sv_run.boss;

    if (!b->active || b->rage || !sv_boss_has_window((SvBossId)b->id)) return 0.0f;
    return b->fight >= SV_BOSS_RAGE_SECONDS ? 0.0f : SV_BOSS_RAGE_SECONDS - b->fight;
}

float sv_boss_damage_mult_now(void)
{
    const SvBoss *b = &sv_run.boss;

    if (!b->active) return 1.0f;
    return sv_boss_damage_mult((SvBossId)b->id, b->window > 0.0f);
}

// Sobreajuste: a Modelo mira onde o jogador vai estar quando o tiro chegar. Se ele mudar de rumo no último instante, ela erra
static void cast_overfit(SvBoss *b)
{
    int k = sv_run.duo ? sv_run.active : 0;
    Vector2 player = sv_player_pos();
    float distance = Vector2Distance(b->pos, player);
    float lead = Clamp(distance / 200.0f, 0.6f, 2.0f);   // Tempo de voo do tiro
    Vector2 shift = Vector2Scale(b->pvel[k], lead);
    float shift_length = Vector2Length(shift);
    Vector2 target;
    Vector2 aim;
    float aim_degrees, speed;

    if (shift_length > 240.0f) shift = Vector2Scale(shift, 240.0f / shift_length);
    target = clamp_world(Vector2Add(player, shift));
    aim = unit_toward(b->pos, target);
    aim_degrees = atan2f(aim.y, aim.x) * RAD2DEG;
    speed = Vector2Distance(b->pos, target) / lead;

    for (int i = -1; i <= 1; i++)
    {
        float a = (aim_degrees + 9.0f * (float)i) * DEG2RAD;

        add_projectile(b->pos, (Vector2){cosf(a) * speed, sinf(a) * speed}, 9.0f, lead + 0.8f, 6.0f, SPR_bp_sobreajuste);
    }
    add_circle(target, 30.0f, lead, 0.05f, 0.0f, EFF_NONE, 0.0f, SPR_bp_sobreajuste);   // Marca onde ela previu que o jogador estaria

    b->pred_pos = target;
    b->pred_target = k;
    b->scheduled = lead;
    b->scheduled_id = 4;
    sv_sfx(SND_modeloClones);
}

static void cast_pattern(SvBoss *b, int pattern, bool combo)
{
    Vector2 player = sv_player_pos();
    Vector2 aim = unit_toward(b->pos, player);
    float aim_degrees = atan2f(aim.y, aim.x) * RAD2DEG;

    switch (b->id)
    {
    case BOSS_IMPRESSORA:
        if (pattern == 0) // Justa Causa
        {
            add_circle(player, 55.0f, 1.5f, 0.3f, 20.0f, EFF_NONE, 0.0f, SPR_bp_justa);
            sv_sfx(SND_impressoraJustaCausa);
        }
        else if (pattern == 1) // Papelada
        {
            if (b->rage)
            {
                // Fila de impressão: a papelada cobre metade da arena
                for (int i = 0; i < 10; i++) add_circle(around_player(40.0f, 280.0f), 55.0f, 0.7f, 8.0f, 0.0f, EFF_SLOW, 0.5f, SPR_bp_papelada);
            }
            else
            {
                for (int i = 0; i < 4; i++) add_circle(around_player(60.0f, 150.0f), 40.0f, 0.7f, 5.0f, 0.0f, EFF_SLOW, 0.5f, SPR_bp_papelada);
            }
            sv_sfx(SND_impressoraPapelada);
        }
        else // Leque de Rescisões
        {
            for (int i = -2; i <= 2; i++)
            {
                float a = (aim_degrees + 12.0f * (float)i) * DEG2RAD;

                add_projectile(b->pos, (Vector2){cosf(a) * 150.0f, sinf(a) * 150.0f}, 8.0f, 4.0f, 8.0f, -1);
            }
            sv_sfx(SND_impressoraLeque);

            // Depois do Leque o papel atola e a Impressora fica parada: é a janela. Na fúria o Leque sai sem pausa e só atola a cada três
            if (!combo && (!b->rage || ++b->rage_count % 3 == 0)) open_window(b, "PAPEL ATOLADO");
        }
        break;

    case BOSS_MODELO:
        if (pattern == 0) // Sobreajuste: mira prevendo o movimento do jogador
        {
            cast_overfit(b);
        }
        else if (pattern == 1) // Olhar Treinado
        {
            add_beam(b->pos, aim_degrees, 460.0f, 14.0f, 1.0f, 1.5f, 2.5f, 0.25f, SPR_bp_olhar);
            sv_sfx(SND_modeloOlhar);
        }
        else // Viés: marca o caminho percorrido
        {
            // Overfitting total (fúria): o rastro do Viés não some mais
            for (int i = 1; i < SV_TRAIL; i += 3) add_circle(sv_run.trail[i], 26.0f, 1.5f, b->rage ? 8.0f : 0.3f, 12.0f, EFF_NONE, 0.0f, SPR_bp_rastro);
            sv_sfx(SND_modeloMarca);
        }
        break;

    case BOSS_DIEGO:
        if (pattern == 0) // Crachás Fantasmas
        {
            for (int i = 0; i < 3; i++) sv_spawn_enemy_at(EN_CRACHA, Vector2Add(b->pos, (Vector2){cosf(PI * 0.667f * (float)i) * 40.0f, sinf(PI * 0.667f * (float)i) * 40.0f}), false);
            sv_sfx(SND_diegoFantasmas);
        }
        else if (pattern == 1) // Porta das 03:12
        {
            SvHazard *h = add_circle(clamp_world(around_player(90.0f, 130.0f)), 64.0f, 1.6f, 0.4f, 22.0f, EFF_NONE, 0.0f, SPR_bp_porta);

            if (h) h->teleport_boss = true;
            // Plantão das 03:12 (fúria): uma segunda porta aberta ao mesmo tempo; só uma delas leva o Diego
            if (b->rage) add_circle(clamp_world(around_player(90.0f, 190.0f)), 64.0f, 1.6f, 0.4f, 22.0f, EFF_NONE, 0.0f, SPR_bp_porta);
            sv_sfx(SND_diegoPorta);
        }
        else if (pattern == 2) // Acesso Negado
        {
            add_circle(player, 80.0f, 1.0f, 0.4f, 6.0f, EFF_ROOT, 3.0f, SPR_bp_acesso);
            sv_sfx(SND_diegoNegado);
        }
        else // Pelas Costas: reaparece atrás e ataca
        {
            b->scheduled = 0.4f;
            b->scheduled_id = 1;
            sv_sfx(SND_diegoGarras);
        }
        break;

    case BOSS_RENE:
        if (pattern == 0) // Decisão Final
        {
            add_circle(player, 62.0f, 2.0f, 0.3f, 30.0f, EFF_NONE, 0.0f, SPR_bp_martelo);
            sv_sfx(SND_reneDecisao);
        }
        else if (pattern == 1) // Premissa H: a sombra
        {
            add_circle(around_player(60.0f, 100.0f), 30.0f, 0.8f, 0.3f, 14.0f, EFF_NONE, 0.0f, SPR_bp_sombra);
            sv_sfx(SND_reneSombra);
        }
        else if (pattern == 2) // Premissa D → C: a corrente
        {
            add_beam(b->pos, aim_degrees, 400.0f, 8.0f, 0.8f, 0.6f, 12.0f, 0.0f, SPR_bp_corrente);
            sv_sfx(SND_reneCorrente);
        }
        else // Premissa D: o contrato
        {
            SvHazard *h = add_projectile(b->pos, Vector2Scale(aim, 85.0f), 10.0f, 6.0f, 10.0f, SPR_bp_contrato);

            if (h) h->homing = true;
            sv_sfx(SND_reneCarimbo);
        }
        break;

    default: // IARA
        if (pattern == 0) // Resposta Confiante
        {
            // Parece uma zona segura, mas machuca a cada segundo
            SvHazard *h = add_circle(clamp_world(around_player(40.0f, 120.0f)), 70.0f, 2.0f, 4.0f, 15.0f, EFF_NONE, 0.0f, SPR_bp_falsa);

            if (h) h->tick = 1.0f;
            sv_sfx(SND_iaraMentira);
        }
        else if (pattern == 1) // Canto
        {
            b->scheduled = 1.0f;
            b->scheduled_id = 2;
            sv_sfx(SND_iaraCanto);
        }
        else if (pattern == 2) // Onda
        {
            bool horizontal = sv_rand() < 0.5f;
            float side = sv_rand() < 0.5f ? -1.0f : 1.0f;
            Vector2 origin = horizontal ? (Vector2){player.x + side * 460.0f, player.y} : (Vector2){player.x, player.y + side * 330.0f};

            b->sched_pos = origin;
            b->sched_dir = horizontal ? (Vector2){-side, 0.0f} : (Vector2){0.0f, -side};
            b->scheduled = 1.5f;
            b->scheduled_id = 3;

            // Linha de aviso no caminho da onda
            add_beam(origin, atan2f(b->sched_dir.y, b->sched_dir.x) * RAD2DEG, 900.0f, 4.0f, 1.5f, 0.05f, 0.0f, 0.0f, -4);
            sv_sfx(SND_iaraOnda);
        }
        else // Mãos d'Água
        {
            add_circle(player, 36.0f, 0.8f, 0.4f, 6.0f, EFF_ROOT, 1.0f, SPR_bp_maos);
            sv_sfx(SND_iaraMaos);
        }
        break;
    }
}

static void run_scheduled(SvBoss *b)
{
    Vector2 player = sv_player_pos();

    if (b->id == BOSS_DIEGO && b->scheduled_id == 1)
    {
        // Pelas Costas
        Vector2 behind = clamp_world(Vector2Subtract(player, Vector2Scale(sv_run.player.facing_vector, 70.0f)));
        Vector2 aim;

        b->pos = behind;
        aim = unit_toward(b->pos, player);
        for (int i = -1; i <= 1; i++)
        {
            float a = atan2f(aim.y, aim.x) + 0.3f * (float)i;

            add_projectile(b->pos, (Vector2){cosf(a) * 280.0f, sinf(a) * 280.0f}, 10.0f, 1.2f, 10.0f, SPR_bp_garras);
        }
        sv_spawn_fx(FX_FLASH, b->pos, 0.25f, 1.0f);
        open_window(b, "DIEGO EXPOSTO");   // Atrás do jogador, depois do teleporte, ele fica exposto
    }
    else if (b->id == BOSS_MODELO && b->scheduled_id == 4)
    {
        // O tiro do Sobreajuste chegou: se o jogador não está onde ela previu, ela errou e fica recalibrando
        int k = b->pred_target < sv_target_count() ? b->pred_target : 0;

        if (sv_boss_prediction_missed(Vector2Distance(sv_target_pos(k), b->pred_pos))) open_window(b, "RECALIBRANDO");
        if (b->rage && !b->prediction_chain && b->window <= 0.0f)
        {
            // Overfitting total: o segundo Sobreajuste sai logo atrás do primeiro
            b->prediction_chain = true;
            cast_pattern(b, 0, false);
        }
        else
        {
            b->prediction_chain = false;
        }
    }
    else if (b->id == BOSS_IARA && b->scheduled_id == 2)
    {
        // Canto: anel de som com um vão
        int gap = (int)(sv_rand() * 18.0f);

        for (int i = 0; i < 18; i++)
        {
            float a;
            SvHazard *h;

            if (i == gap || i == (gap + 1) % 18 || i == (gap + 2) % 18) continue;
            a = (float)i / 18.0f * 2.0f * PI;
            h = add_projectile(b->pos, (Vector2){cosf(a) * 115.0f, sinf(a) * 115.0f}, 9.0f, 4.5f, 8.0f, -3);
            if (h)
            {
                h->effect = EFF_INVERT;
                h->effect_time = 1.5f;
            }
        }
    }
    else if (b->id == BOSS_IARA && b->scheduled_id == 3)
    {
        // Onda com rostos: uma fileira de projetis com um vão
        bool horizontal = fabsf(b->sched_dir.x) > 0.5f;
        float span = horizontal ? 280.0f : 400.0f;
        float gap_center = sv_rand_range(-span * 0.6f, span * 0.6f);

        for (float offset = -span; offset <= span; offset += 26.0f)
        {
            Vector2 pos = horizontal ? (Vector2){b->sched_pos.x, b->sched_pos.y + offset} : (Vector2){b->sched_pos.x + offset, b->sched_pos.y};

            if (fabsf(offset - gap_center) < 60.0f) continue;
            add_projectile(pos, Vector2Scale(b->sched_dir, 165.0f), 14.0f, 7.0f, 18.0f, SPR_bp_onda);
        }
    }
}

void sv_boss_update(float dt)
{
    SvBoss *b = &sv_run.boss;
    const BossStats *stats;
    Vector2 player = sv_player_pos();
    Vector2 toward;
    float distance;

    if (!b->active) return;
    stats = &boss_stats[b->id];

    b->timer += dt;
    b->fight += dt;
    if (b->window > 0.0f)
    {
        b->window -= dt;
        if (b->window < 0.0f) b->window = 0.0f;
    }
    if (!b->rage && sv_boss_has_window((SvBossId)b->id) && sv_boss_rage_due(b->fight)) enter_rage(b);

    // Velocidade estimada de cada jogador: o Sobreajuste da Modelo mira onde ele vai estar
    for (int k = 0; k < sv_target_count() && k < 2; k++)
    {
        Vector2 now = sv_target_pos(k);

        if (b->tracking && dt > 0.0f)
        {
            Vector2 v = Vector2Scale(Vector2Subtract(now, b->last_pos[k]), 1.0f / dt);

            b->pvel[k] = Vector2Lerp(b->pvel[k], v, fminf(1.0f, 10.0f * dt));
        }
        b->last_pos[k] = now;
    }
    b->tracking = true;

    if (b->hurt_flash > 0.0f) b->hurt_flash -= dt;
    if (b->invulnerable > 0.0f) b->invulnerable -= dt;
    if (b->attack_anim > 0.0f) b->attack_anim -= dt;

    toward = unit_toward(b->pos, player);
    distance = Vector2Distance(b->pos, player);

    // Movimento: aproxima até a distância preferida, e recua se o jogador chegar perto demais
    if (stats->speed > 0.0f && b->attack_anim <= 0.0f && b->window <= 0.0f)   // Na janela ele fica parado (atolado, recalibrando, exposto)
    {
        if (distance > stats->hold_distance + 12.0f)
        {
            Vector2 approach = toward;

            // Sem linha livre até o jogador, o chefe segue o mapa de caminho em vez de empurrar de frente num objeto
            if (sv_nav_enabled())
            {
                Vector2 foot = {b->pos.x, b->pos.y + 18.0f}, goal = {player.x, player.y + 10.0f}, d;

                if (!sv_nav_los(foot, goal) && sv_nav_direction(sv_run.duo ? sv_run.active : 0, foot, &d)) approach = d;
            }
            b->pos = Vector2Add(b->pos, Vector2Scale(approach, stats->speed * dt));
        }
        else if (distance < stats->hold_distance - 30.0f && b->id != BOSS_DIEGO) b->pos = Vector2Subtract(b->pos, Vector2Scale(toward, stats->speed * 0.6f * dt));
    }
    b->pos = clamp_world(b->pos);
    sv_map_collide(&b->pos, 12.0f, 18.0f);

    if (fabsf(toward.x) > fabsf(toward.y))
    {
        b->facing = 1;
        b->flip = toward.x < 0.0f;
    }
    else
    {
        b->facing = toward.y > 0.0f ? 0 : 2;
    }

    // Toque no jogador
    // Encostar no chefe machuca (na dupla, vale para os dois)
    for (int k = 0; k < sv_target_count(); k++)
    {
        if (!sv_target_alive(k) || Vector2Distance(sv_target_pos(k), b->pos) >= b->radius + 8.0f) continue;
        sv_medicao_causa(SV_CAUSA_CHEFE_CONTATO, b->id);
        sv_hit_cause(SV_HIT_BOSS, b->id);
        hurt_target_boss(k, sv_boss_hit_damage(10.0f), EFF_NONE, 0.0f);
    }

    // Ação marcada
    if (b->scheduled > 0.0f)
    {
        b->scheduled -= dt;
        if (b->scheduled <= 0.0f)
        {
            b->scheduled = 0.0f;   // Antes de rodar: a ação pode marcar outra logo atrás (o segundo Sobreajuste da fúria)
            run_scheduled(b);
        }
    }

    // O chefe só escolhe um golpe novo quando acabou o anterior
    for (int k = 0; k < 4; k++)
    {
        if (b->cooldown[k] > 0.0f) b->cooldown[k] -= dt;
    }

    // Golpes combinados (Hora Extra): saem logo atrás do golpe principal, a menos que a janela abra e o chefe pare
    if (b->combo_left > 0 && b->window <= 0.0f && b->attack_anim <= 0.0f && b->scheduled <= 0.0f)
    {
        b->combo_timer -= dt;
        if (b->combo_timer <= 0.0f)
        {
            int n = sv_boss_combo_count(b->cycle) - b->combo_left;
            int pattern = combo_list[b->id][(n + (b->combo_from == combo_list[b->id][0] ? 1 : 0)) % 2];

            b->combo_left--;
            b->combo_timer = 1.1f;
            if (pattern >= 0)
            {
                cast_pattern(b, pattern, true);
                b->attack_anim = 0.6f;
            }
        }
    }

    if (b->attack_anim <= 0.0f && b->scheduled <= 0.0f && b->window <= 0.0f && b->combo_left <= 0)
    {
        for (int k = 0; k < 4; k++)
        {
            bool available = pattern_cooldown[b->id][k] > 0.0f && b->cooldown[k] <= 0.0f;

            // Cada escudo do Renê libera um golpe; sem escudo, só a decisão final
            if (b->id == BOSS_RENE)
            {
                if (k == 0) available = available && b->shields == 0;
                else available = available && b->shields >= k;
            }

            if (!available) continue;

            cast_pattern(b, k, false);
            b->cooldown[k] = cooldown_of(b, k);
            b->attack_anim = 0.8f;
            if (sv_boss_has_window((SvBossId)b->id) && b->window <= 0.0f)
            {
                b->combo_left = sv_boss_combo_count(b->cycle);   // Hora Extra: mais um golpe, ou dois, logo em seguida
                b->combo_timer = 1.1f;
                b->combo_from = k;
            }
            break;
        }
    }

    if (b->id == BOSS_IARA && b->timer > 8.0f)
    {
        b->timer = 0.0f;
        sv_sfx(SND_iaraRiso);
    }
}

// -----------------------------------------------------------------------------
// Perigos
// -----------------------------------------------------------------------------

// Distância do ponto ao segmento (origem, origem + direção * comprimento)
static float distance_to_segment(Vector2 point, Vector2 origin, float angle_degrees, float length)
{
    float angle = angle_degrees * DEG2RAD;
    Vector2 direction = {cosf(angle), sinf(angle)};
    Vector2 rel = Vector2Subtract(point, origin);
    float along = Clamp(Vector2DotProduct(rel, direction), 0.0f, length);
    Vector2 closest = Vector2Add(origin, Vector2Scale(direction, along));

    return Vector2Distance(point, closest);
}

// Quem está de pé e mais perto do ponto (no solo, sempre o jogador)
static int nearest_target_index(Vector2 pos)
{
    int best = 0;
    float best_distance = -1.0f;

    for (int k = 0; k < sv_target_count(); k++)
    {
        float d;

        if (!sv_target_alive(k)) continue;
        d = Vector2Distance(pos, sv_target_pos(k));
        if (best_distance < 0.0f || d < best_distance)
        {
            best = k;
            best_distance = d;
        }
    }
    return best;
}

// Um perigo que acerta uma vez (ou a cada tick) fere todos que estão dentro dele naquela hora
static bool any_target_in_circle(Vector2 pos, float radius)
{
    for (int k = 0; k < sv_target_count(); k++)
    {
        if (sv_target_alive(k) && Vector2Distance(sv_target_pos(k), pos) < radius) return true;
    }
    return false;
}

static void hurt_targets_in_circle(Vector2 pos, float radius, float damage, int effect, float effect_time)
{
    for (int k = 0; k < sv_target_count(); k++)
    {
        if (!sv_target_alive(k) || Vector2Distance(sv_target_pos(k), pos) >= radius) continue;
        sv_medicao_causa(SV_CAUSA_CHEFE_GOLPE, sv_run.boss.id);
        sv_hit_cause(SV_HIT_BOSS, sv_run.boss.id);
        hurt_target_boss(k, damage, effect, effect_time);
    }
}

static void status_targets_in_circle(Vector2 pos, float radius, int effect, float effect_time)
{
    for (int k = 0; k < sv_target_count(); k++)
    {
        if (sv_target_alive(k) && Vector2Distance(sv_target_pos(k), pos) < radius) sv_apply_status_to(k, effect, effect_time);
    }
}

static float distance_to_segment(Vector2 point, Vector2 origin, float angle_degrees, float length);

static bool any_target_in_beam(const SvHazard *h)
{
    for (int k = 0; k < sv_target_count(); k++)
    {
        if (sv_target_alive(k) && distance_to_segment(sv_target_pos(k), h->pos, h->angle, h->length) < h->radius + 6.0f) return true;
    }
    return false;
}

static void hurt_targets_in_beam(const SvHazard *h)
{
    for (int k = 0; k < sv_target_count(); k++)
    {
        if (!sv_target_alive(k) || distance_to_segment(sv_target_pos(k), h->pos, h->angle, h->length) >= h->radius + 6.0f) continue;
        sv_medicao_causa(SV_CAUSA_CHEFE_GOLPE, sv_run.boss.id);
        sv_hit_cause(SV_HIT_BOSS, sv_run.boss.id);
        hurt_target_boss(k, h->damage, EFF_NONE, 0.0f);
    }
}

void sv_hazards_update(float dt)
{
    for (int i = 0; i < SV_MAX_HAZARDS; i++)
    {
        SvHazard *h = &sv_run.hazards[i];

        if (!h->alive) continue;

        if (h->kind == HZ_PROJ)
        {
            int hit = -1;

            if (h->homing)
            {
                Vector2 desired = Vector2Scale(unit_toward(h->pos, sv_target_pos(nearest_target_index(h->pos))), Vector2Length(h->vel));

                h->vel = Vector2Lerp(h->vel, desired, 1.5f * dt);
            }
            h->pos = Vector2Add(h->pos, Vector2Scale(h->vel, dt));
            h->angle = atan2f(h->vel.y, h->vel.x) * RAD2DEG;
            h->life -= dt;

            for (int k = 0; k < sv_target_count() && hit < 0; k++)
            {
                if (sv_target_alive(k) && Vector2Distance(h->pos, sv_target_pos(k)) < h->radius + 8.0f) hit = k;
            }

            if (hit >= 0)
            {
                sv_medicao_causa(SV_CAUSA_CHEFE_GOLPE, sv_run.boss.id);
                sv_hit_cause(SV_HIT_BOSS, sv_run.boss.id);
                hurt_target_boss(hit, h->damage, h->effect, h->effect_time);
                h->alive = false;
            }
            else if (h->life <= 0.0f || sv_map_point_blocked(h->pos, h->radius * 0.5f) || h->pos.x < -50 || h->pos.y < -50 || h->pos.x > SV_WORLD_W + 50 || h->pos.y > SV_WORLD_H + 50)
            {
                h->alive = false;
            }
            continue;
        }

        if (h->warn > 0.0f)
        {
            h->warn -= dt;
            if (h->warn > 0.0f) continue;

            // Aviso acabou: o perigo começa
            if (h->teleport_boss && sv_run.boss.active)
            {
                sv_run.boss.pos = h->pos;
                sv_spawn_fx(FX_FLASH, h->pos, 0.25f, 1.0f);
                // Porta das 03:12: se o jogador não ficou na porta (desviou do golpe), o Diego atravessa e fica exposto
                if (!any_target_in_circle(h->pos, h->radius + 6.0f)) open_window(&sv_run.boss, "DIEGO EXPOSTO");
            }
        }

        h->life -= dt;

        if (h->kind == HZ_CIRCLE)
        {
            float reach = h->radius + 6.0f;
            bool inside = any_target_in_circle(h->pos, reach);

            if (inside)
            {
                if (h->tick > 0.0f)
                {
                    h->tick_timer -= dt;
                    if (h->tick_timer <= 0.0f)
                    {
                        h->tick_timer = h->tick;
                        hurt_targets_in_circle(h->pos, reach, h->damage, h->effect, h->effect_time);
                    }
                }
                else if (h->damage > 0.0f)
                {
                    if (!h->applied)
                    {
                        h->applied = true;
                        hurt_targets_in_circle(h->pos, reach, h->damage, h->effect, h->effect_time);
                    }
                }
                else if (h->effect != EFF_NONE)
                {
                    status_targets_in_circle(h->pos, reach, h->effect, h->effect_time);
                }
            }
        }
        else if (h->kind == HZ_BEAM && h->damage > 0.0f)
        {
            bool inside = any_target_in_beam(h);

            if (inside)
            {
                if (h->tick > 0.0f)
                {
                    h->tick_timer -= dt;
                    if (h->tick_timer <= 0.0f)
                    {
                        h->tick_timer = h->tick;
                        hurt_targets_in_beam(h);
                    }
                }
                else if (!h->applied)
                {
                    h->applied = true;
                    hurt_targets_in_beam(h);
                }
            }
        }

        if (h->life <= 0.0f) h->alive = false;
    }
}
