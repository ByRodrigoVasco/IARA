#include <math.h>
#include <string.h>
#include "raymath.h"
#include "sv_game.h"
#include "sv_audio.h"
#include "sv_map.h"
#include "sv_nav.h"
#include "sv_medicao.h"
#include "sv_duo.h"

/*
 * Chefes e perigos. Todo golpe de chefe passa por sv_boss_hit_damage(), que o limita a 30% da vida base,
 * e cada um tem um aviso antes de causar dano (a área aparece e vai enchendo). O número do golpe é percentual da
 * vida MÁXIMA de quem apanha (sv_boss_hit_on_max_hp), aplicado antes da armadura.
 *
 * Todos os chefes têm resistência (só 50% ou 25% do dano fora da janela), uma janela de vulnerabilidade
 * aberta pela mecânica de cada um (dano normal, sem resistência), fúria depois de 2 min de luta e, na Hora Extra, golpes combinados.
 * O Renê abre a janela pela prova (placas de premissa acesas na ordem) e, enquanto tem escudo, a vida dele não desce do piso de escudos x 25%.
 * A IARA abre a janela pelos terminais que o jogador desconecta (passo 8b).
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
    {14.0f, 12.0f, 7.0f, 5.0f},   // decisão final (só sem escudo ou na fúria), tabela-verdade, corrente, contrato
    {16.0f, 12.0f, 9.0f, 7.0f},   // resposta confiante, canto, onda, mãos
};

// Recarga do golpe agora: na fúria alguns golpes saem bem mais rápido (a fúria muda o jeito de lutar).
// Impressora e Modelo ainda têm a recarga 30% menor por cima (passo 12)
static float cooldown_base_of(const SvBoss *b, int k)
{
    float base = pattern_cooldown[b->id][k];

    if (b->id == BOSS_IARA) return base * sv_iara_cooldown_scale(b->iara_phase, k) * (b->rage ? 0.85f : 1.0f);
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
    else if (b->id == BOSS_RENE)
    {
        if (k == 0) return 9.0f;   // Prova Final: a decisão final volta a ser um golpe comum
        if (k == 1) return 11.0f;
        if (k == 2) return 5.0f;
        if (k == 3) return 4.0f;
    }
    else if (b->id == BOSS_DIEGO)
    {
        if (k == 1) return 11.0f;  // Duas portas por vez
        if (k == 3) return 4.5f;   // Pelas Costas a cada poucos segundos
    }
    return base;
}

static float cooldown_of(const SvBoss *b, int k)
{
    return sv_boss_rage_cooldown((SvBossId)b->id, b->rage, cooldown_base_of(b, k));
}

// Os golpes combinados da Hora Extra saem destes dois, por chefe (nenhum deles usa a ação marcada nem abre janela)
static const int combo_list[BOSS_COUNT][2] = {{0, 1}, {1, 2}, {2, 0}, {2, 3}, {-1, -1}};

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

// A mecânica do chefe foi bem jogada: abre a janela de vulnerabilidade por seconds (renova se já estava aberta)
static void open_window_for(SvBoss *b, float seconds, const char *text)
{
    if (!sv_boss_has_window((SvBossId)b->id)) return;
    if (b->rage && sv_boss_rage_no_window((SvBossId)b->id)) return;   // Fúria da Impressora e da Modelo: só ataca, nunca abre a janela (passo 12)
    if (seconds > b->window) b->window = seconds;
    b->window_total = b->window;
    b->combo_left = 0;   // Um golpe combinado pendente cai: o chefe está parado
    if (text) sv_banner(text, 1.2f);
}

static void open_window(SvBoss *b, const char *text)
{
    open_window_for(b, sv_boss_window_seconds_for((SvBossId)b->id, b->cycle), text);
}

// -----------------------------------------------------------------------------
// Renê, "A Prova": placas de premissa e Tabela-Verdade
// -----------------------------------------------------------------------------

#define PLATE_RADIUS 22.0f           // Raio de colisão da placa
#define PLATE_HIT_COOLDOWN 0.25f     // O mesmo golpe não acerta a mesma placa duas vezes
#define PLATE_PAUSE_QED 2.2f         // Depois do Q.E.D. as placas ficam acesas e apagam; só então nascem de novo
#define PLATE_PAUSE_FALLACY 1.0f     // Depois da falácia as placas se apagam, e então nascem em outros lugares
#define PLATE_WRONG_SECONDS 0.9f     // Quanto tempo a placa errada fica vermelha
#define TRUTH_LIFE 9.0f              // Duração da Tabela-Verdade (fora o aviso)
#define TRUTH_WARN 1.2f              // Aviso: a grade aparece mas ainda não vale
#define TRUTH_TICK 0.7f              // A casa F machuca a cada 0,7 s em quem está nela
#define TRUTH_PERCENT 8.0f           // Dano da casa F, em % da vida máxima
#define PROVA_SLIDE_SPEED 24.0f      // Prova Final: a cadeira desliza devagar atrás do jogador
#define PROVA_SLIDE_HOLD 150.0f

static void cast_pattern(SvBoss *b, int pattern, bool combo);

// As placas podem ser acertadas agora? (o chefe é o Renê, há placas em cena e a cadeia não está em pausa)
static bool plates_live(const SvBoss *b)
{
    return b->active && b->id == BOSS_RENE && b->plate_count > 0 && b->prova_pause <= 0.0f;
}

// Um ponto onde uma placa pode ficar: dentro da arena, fora de objetos e de células bloqueadas do mapa de caminho
static bool plate_spot_clear(Vector2 p)
{
    if (p.x < 80.0f || p.y < 80.0f || p.x > SV_WORLD_W - 80.0f || p.y > SV_WORLD_H - 80.0f) return false;
    if (sv_map_point_blocked(p, 40.0f)) return false;
    return !sv_nav_cell_blocked((int)(p.x / SV_NAV_CELL), (int)(p.y / SV_NAV_CELL));
}

static bool plate_spot_far(const SvBoss *b, Vector2 p, int placed, float from_players, float from_plates)
{
    for (int k = 0; k < sv_target_count(); k++)
    {
        if (sv_target_alive(k) && Vector2Distance(p, sv_target_pos(k)) < from_players) return false;
    }
    for (int j = 0; j < placed; j++)
    {
        if (Vector2Distance(p, b->plates[j].pos) < from_plates) return false;
    }
    return Vector2Distance(p, b->pos) >= b->radius + 70.0f;
}

// Onde nasce a próxima placa: perto do Renê (os tiros vão nele, então o jogador precisa se alinhar com a placa), mas longe o bastante
// do jogador para ele ter que se deslocar. Sempre livre; se o sorteio falha, a exigência afrouxa e por fim varre um anel em volta do chefe.
static Vector2 pick_plate_spot(const SvBoss *b, int placed)
{
    for (int attempt = 0; attempt < 120; attempt++)
    {
        float relax = attempt < 60 ? 1.0f : attempt < 100 ? 0.6f : 0.3f;
        float angle = sv_rand() * 2.0f * PI;
        float distance = sv_rand_range(130.0f, 330.0f);
        Vector2 p = Vector2Add(b->pos, (Vector2){cosf(angle) * distance, sinf(angle) * distance});

        if (plate_spot_clear(p) && plate_spot_far(b, p, placed, 150.0f * relax, 130.0f * relax)) return p;
    }
    for (float ring = 120.0f; ring <= 760.0f; ring += 40.0f)
    {
        for (int a = 0; a < 360; a += 15)
        {
            Vector2 p = Vector2Add(b->pos, (Vector2){cosf((float)a * DEG2RAD) * ring, sinf((float)a * DEG2RAD) * ring});

            if (plate_spot_clear(p) && plate_spot_far(b, p, placed, 60.0f, 70.0f)) return p;
        }
    }
    return clamp_world(Vector2Add(b->pos, (Vector2){0.0f, 150.0f}));
}

// A ordem em que o quadro mostra a cadeia: a natural, ou embaralhada na Prova Final (nunca igual à natural)
static void scramble_board(SvBoss *b)
{
    for (int i = 0; i < SV_PROVA_MAX_CHAIN; i++) b->board_order[i] = i;
    if (!b->rage || b->chain_len < 2) return;
    for (int attempt = 0; attempt < 12; attempt++)
    {
        bool changed = false;

        for (int i = b->chain_len - 1; i > 0; i--)
        {
            int j = (int)(sv_rand() * (float)(i + 1));
            int t;

            if (j > i) j = i;
            t = b->board_order[i];
            b->board_order[i] = b->board_order[j];
            b->board_order[j] = t;
        }
        for (int i = 0; i < b->chain_len; i++) changed = changed || b->board_order[i] != i;
        if (changed) return;
    }
    b->board_order[0] = 1;   // O sorteio insistiu na ordem natural: troca as duas primeiras
    b->board_order[1] = 0;
}

// Põe as placas da cadeia em cena, apagadas, em lugares novos. Na dupla a primeira premissa vira conjunção: ganha uma placa gêmea.
static void place_plates(SvBoss *b, bool respawn)
{
    int total = b->chain_len + (sv_run.duo ? 1 : 0);

    memset(b->plates, 0, sizeof(b->plates));
    b->plate_count = 0;
    for (int i = 0; i < total; i++)
    {
        SvPlate *p = &b->plates[i];
        // Na dupla a gêmea da conjunção fica logo depois da placa 0: uma área que cubra as três resolve a conjunção antes da placa 1
        bool twin = sv_run.duo && i == 1;

        p->alive = true;
        p->twin = twin;
        p->order = twin ? 0 : (sv_run.duo && i > 1 ? i - 1 : i);
        p->state = PLATE_OFF;
        p->cooldown = respawn ? 0.5f : 0.0f;   // Placa recém-nascida: um tiro em voo ou uma área ainda ativa não a acende (nem dá falácia)
        p->pos = pick_plate_spot(b, i);
        b->plate_count = i + 1;
    }
    b->chain_next = 0;
    b->prova_pause = 0.0f;
    b->swap_timer = SV_PROVA_SWAP_SECONDS;
    scramble_board(b);
}

static int twin_of(const SvBoss *b, int index)
{
    for (int j = 0; j < b->plate_count; j++)
    {
        if (j != index && b->plates[j].order == 0 && b->plates[index].order == 0) return j;
    }
    return -1;
}

// Q.E.D.: a cadeia fechou. Um escudo cai (só a prova derruba escudo) e a janela abre; sem escudo, cada Q.E.D. reabre a janela
static void prova_complete(SvBoss *b)
{
    for (int i = 0; i < b->plate_count; i++) b->plates[i].state = PLATE_LIT;
    if (b->shields > 0)
    {
        b->shields--;
        sv_sfx(SND_reneEscudoCai);
    }
    b->qed_flash = 1.6f;
    b->chain_next = 0;
    b->prova_pause = PLATE_PAUSE_QED;
    open_window(b, "Q.E.D.");
}

// Falácia: um acerto fora de ordem. As placas se apagam, vão trocar de lugar e o Renê responde com a Decisão Final
static void prova_fallacy(SvBoss *b, int wrong)
{
    for (int i = 0; i < b->plate_count; i++)
    {
        b->plates[i].state = PLATE_OFF;
        b->plates[i].half = 0.0f;
    }
    b->plates[wrong].state = PLATE_WRONG;
    b->plates[wrong].flash = PLATE_WRONG_SECONDS;
    b->chain_next = 0;
    b->prova_pause = PLATE_PAUSE_FALLACY;
    sv_banner("FALÁCIA", 1.2f);
    cast_pattern(b, 0, false);
}

// Um golpe do jogador tocou a placa i
static bool plate_hit(int i)
{
    SvBoss *b = &sv_run.boss;
    SvPlate *p = &b->plates[i];

    if (!plates_live(b) || !p->alive || p->cooldown > 0.0f || p->state != PLATE_OFF) return false;
    if (p->order != b->chain_next)
    {
        p->cooldown = PLATE_HIT_COOLDOWN;
        prova_fallacy(b, i);
        return true;
    }

    // Conjunção (dupla): as duas placas da primeira premissa precisam cair com menos de 1 s de diferença
    if (b->chain_next == 0 && twin_of(b, i) >= 0)
    {
        SvPlate *other = &b->plates[twin_of(b, i)];

        if (p->half > 0.0f) return false;   // A mesma placa não vale duas vezes
        p->cooldown = PLATE_HIT_COOLDOWN;
        if (other->half > 0.0f && sv_prova_conjunction_ok(SV_PROVA_CONJ_SECONDS - other->half))
        {
            p->state = PLATE_LIT;
            other->state = PLATE_LIT;
            other->half = 0.0f;
            b->chain_next = 1;
        }
        else
        {
            p->half = SV_PROVA_CONJ_SECONDS;
        }
        sv_sfx(SND_reneCarimbo);   // Sem som próprio de premissa acertada, o carimbo serve
        return true;
    }

    p->cooldown = PLATE_HIT_COOLDOWN;
    p->state = PLATE_LIT;
    b->chain_next++;
    sv_sfx(SND_reneCarimbo);
    if (b->chain_next >= b->chain_len) prova_complete(b);
    return true;
}

bool sv_boss_plates_active(void)
{
    return plates_live(&sv_run.boss);
}

bool sv_boss_aim_plate(Vector2 from, Vector2 *pos)
{
    SvBoss *b = &sv_run.boss;
    float best = 1.0e9f;
    bool found = false;

    if (!plates_live(b)) return false;
    for (int i = 0; i < b->plate_count; i++)
    {
        const SvPlate *p = &b->plates[i];
        float d;

        if (!p->alive || p->state != PLATE_OFF || p->order != b->chain_next || p->half > 0.0f) continue;
        d = Vector2Distance(from, p->pos);
        if (d < best)
        {
            best = d;
            found = true;
            if (pos) *pos = p->pos;
        }
    }
    return found;
}

bool sv_boss_hit_plates_circle(Vector2 center, float radius)
{
    SvBoss *b = &sv_run.boss;
    bool hit = false;

    if (!plates_live(b)) return false;
    for (int i = 0; i < b->plate_count; i++)
    {
        if (Vector2Distance(b->plates[i].pos, center) < radius + PLATE_RADIUS && plate_hit(i)) hit = true;
    }
    return hit;
}

bool sv_boss_hit_plates_ring(Vector2 center, float radius, float half_thickness)
{
    SvBoss *b = &sv_run.boss;
    bool hit = false;

    if (!plates_live(b)) return false;
    for (int i = 0; i < b->plate_count; i++)
    {
        if (fabsf(Vector2Distance(b->plates[i].pos, center) - radius) < half_thickness + PLATE_RADIUS && plate_hit(i)) hit = true;
    }
    return hit;
}

bool sv_boss_hit_plates_box(Vector2 center, float half_width, float half_height)
{
    SvBoss *b = &sv_run.boss;
    bool hit = false;

    if (!plates_live(b)) return false;
    for (int i = 0; i < b->plate_count; i++)
    {
        if (fabsf(b->plates[i].pos.x - center.x) < half_width + PLATE_RADIUS && fabsf(b->plates[i].pos.y - center.y) < half_height + PLATE_RADIUS && plate_hit(i)) hit = true;
    }
    return hit;
}

bool sv_boss_hit_plates_strip(Vector2 origin, float angle_degrees, float length, float half_width)
{
    SvBoss *b = &sv_run.boss;
    float angle = angle_degrees * DEG2RAD;
    Vector2 direction = {cosf(angle), sinf(angle)};
    bool hit = false;

    if (!plates_live(b)) return false;
    for (int i = 0; i < b->plate_count; i++)
    {
        Vector2 rel = Vector2Subtract(b->plates[i].pos, origin);
        float along = Vector2DotProduct(rel, direction);
        float across = Vector2DotProduct(rel, (Vector2){-direction.y, direction.x});

        if (along >= -PLATE_RADIUS && along <= length + PLATE_RADIUS && fabsf(across) <= half_width + PLATE_RADIUS && plate_hit(i)) hit = true;
    }
    return hit;
}

// O Contrato encostou numa placa: se ela está fora de ordem, o contrato a apaga por um instante e se desfaz, sem punir ninguém.
// Na placa da vez ele passa direto (o jogador é quem a acende).
static bool contract_hits_plate(const SvHazard *h)
{
    SvBoss *b = &sv_run.boss;

    if (!plates_live(b)) return false;
    for (int i = 0; i < b->plate_count; i++)
    {
        SvPlate *p = &b->plates[i];

        if (p->state != PLATE_OFF || p->order == b->chain_next || Vector2Distance(h->pos, p->pos) >= h->radius + PLATE_RADIUS) continue;
        p->state = PLATE_WRONG;
        p->flash = 0.6f;
        p->half = 0.0f;
        sv_spawn_fx(FX_FLASH, p->pos, 0.25f, 1.0f);
        return true;
    }
    return false;
}

static void plates_update(SvBoss *b, float dt)
{
    if (b->id != BOSS_RENE) return;
    if (b->qed_flash > 0.0f) b->qed_flash -= dt;

    for (int i = 0; i < b->plate_count; i++)
    {
        SvPlate *p = &b->plates[i];

        if (p->cooldown > 0.0f) p->cooldown -= dt;
        if (p->half > 0.0f) p->half -= dt;
        if (p->state == PLATE_WRONG && b->prova_pause <= 0.0f)
        {
            p->flash -= dt;
            if (p->flash <= 0.0f) p->state = PLATE_OFF;
        }
    }

    if (b->prova_pause > 0.0f)
    {
        b->prova_pause -= dt;
        if (b->prova_pause <= 0.0f) place_plates(b, true);
        return;
    }

    // Prova Final: as placas giram de lugar (todas mudam), com um aviso antes. As acesas mudam junto e o progresso fica
    if (b->rage && b->plate_count > 1)
    {
        b->swap_timer -= dt;
        b->swap_warn = b->swap_timer < 0.8f ? b->swap_timer : 0.0f;
        if (b->swap_timer <= 0.0f)
        {
            Vector2 old[SV_PROVA_MAX_PLATES];
            int shift = 1 + (int)(sv_rand() * (float)(b->plate_count - 1));

            if (shift >= b->plate_count) shift = b->plate_count - 1;
            for (int i = 0; i < b->plate_count; i++) old[i] = b->plates[i].pos;
            for (int i = 0; i < b->plate_count; i++)
            {
                b->plates[i].pos = old[(i + shift) % b->plate_count];
                b->plates[i].cooldown = 0.4f;
            }
            b->swap_timer = SV_PROVA_SWAP_SECONDS;
            b->swap_warn = 0.0f;
            sv_sfx(SND_reneCorrente);
        }
    }
}

// Tabela-Verdade: o chão vira uma grade de casas V e F em xadrez, que se invertem a cada 2 s. As F machucam (depois de uma folga)
static void cast_truth_table(SvBoss *b)
{
    Vector2 player = sv_player_pos();
    float width = SV_TRUTH_COLS * SV_TRUTH_CELL, height = SV_TRUTH_ROWS * SV_TRUTH_CELL;

    if (b->truth_on) return;
    b->truth_on = true;
    b->truth_origin.x = Clamp(player.x - width / 2.0f, 30.0f, SV_WORLD_W - 30.0f - width);
    b->truth_origin.y = Clamp(player.y - height / 2.0f, 30.0f, SV_WORLD_H - 30.0f - height);
    b->truth_life = TRUTH_LIFE + TRUTH_WARN;
    b->truth_warn = TRUTH_WARN;
    b->truth_flip = SV_TRUTH_FLIP_SECONDS;
    b->truth_grace = SV_TRUTH_GRACE;
    b->truth_phase = sv_rand() < 0.5f ? 0 : 1;
    b->truth_tick[0] = b->truth_tick[1] = 0.0f;
    sv_sfx(SND_reneSombra);
}

// A casa onde o ponto está: false se fora da grade
static bool truth_cell_at(const SvBoss *b, Vector2 p, int *col, int *row)
{
    int c = (int)floorf((p.x - b->truth_origin.x) / SV_TRUTH_CELL);
    int r = (int)floorf((p.y - b->truth_origin.y) / SV_TRUTH_CELL);

    if (c < 0 || r < 0 || c >= SV_TRUTH_COLS || r >= SV_TRUTH_ROWS) return false;
    *col = c;
    *row = r;
    return true;
}

static void truth_update(SvBoss *b, float dt)
{
    if (!b->truth_on) return;
    b->truth_life -= dt;
    if (b->truth_life <= 0.0f)
    {
        b->truth_on = false;
        return;
    }
    if (b->truth_warn > 0.0f)
    {
        b->truth_warn -= dt;
        return;
    }

    b->truth_flip -= dt;
    if (b->truth_grace > 0.0f) b->truth_grace -= dt;
    if (b->truth_flip <= 0.0f)
    {
        b->truth_flip += SV_TRUTH_FLIP_SECONDS;
        b->truth_phase = 1 - b->truth_phase;
        b->truth_grace = SV_TRUTH_GRACE;
    }

    for (int k = 0; k < sv_target_count() && k < 2; k++)
    {
        int col, row;

        if (b->truth_tick[k] > 0.0f) b->truth_tick[k] -= dt;
        if (b->truth_grace > 0.0f || !sv_target_alive(k) || b->truth_tick[k] > 0.0f) continue;
        if (!truth_cell_at(b, sv_target_pos(k), &col, &row) || sv_truth_cell_true(col, row, b->truth_phase)) continue;
        b->truth_tick[k] = TRUTH_TICK;
        sv_medicao_causa(SV_CAUSA_CHEFE_GOLPE, b->id);
        hurt_target_boss(k, boss_hit(TRUTH_PERCENT), EFF_NONE, 0.0f);
    }
}

// A Corrente liga duas placas e fecha o caminho entre elas: um feixe que fere por alguns segundos
static void cast_chain_between_plates(SvBoss *b)
{
    int from = -1, to = -1;
    float best = 1.0e9f;

    if (!plates_live(b) || b->plate_count < 2) return;
    for (int i = 0; i < b->plate_count && from < 0; i++)
    {
        if (b->plates[i].order == b->chain_next) from = i;   // Sai da placa da vez: o caminho até ela fica fechado
    }
    if (from < 0) from = 0;
    for (int j = 0; j < b->plate_count; j++)
    {
        float d;

        if (j == from) continue;
        d = Vector2Distance(b->plates[from].pos, b->plates[j].pos);
        if (d < best)
        {
            best = d;
            to = j;
        }
    }
    if (to < 0) return;
    {
        Vector2 a = b->plates[from].pos, c = b->plates[to].pos;
        float angle = atan2f(c.y - a.y, c.x - a.x) * RAD2DEG;

        add_beam(a, angle, Vector2Distance(a, c), 9.0f, 0.8f, 4.0f, 6.0f, 0.6f, SPR_bp_corrente);
    }
}

// -----------------------------------------------------------------------------
// IARA, "Desligar a IARA": terminais, fases, maré, cópias da fúria e golpes
// -----------------------------------------------------------------------------

#define TERMINAL_RADIUS 36.0f        // Quem está a menos disto do terminal (e parado) o desconecta
#define TERMINAL_HIT_REACH 70.0f     // Um golpe em quem está a menos disto do terminal o interrompe
#define TERMINAL_DECAY 2.0f          // Sem ninguém parado em cima, o progresso cai nesta velocidade (em vezes o tempo)
#define TERMINAL_INSET_X 300.0f      // Os terminais nascem longe das bordas da arena: assim a maré nunca os alcança
#define TERMINAL_INSET_Y 260.0f
#define TERMINAL_DRY_MARGIN 100.0f   // Folga do mínimo seco em volta dos terminais
#define ANSWER_WARN 2.0f             // Resposta Confiante: aviso das duas zonas
#define ANSWER_RADIUS 70.0f
#define ANSWER_FALSE_PERCENT 6.0f    // A zona falsa machuca a cada segundo
#define COPY_COOLDOWN 7.0f           // Fase 2: de quanto em quanto tempo a IARA imita o poder do jogador
#define COPY_FIRST 3.0f              // Fase 2: a primeira imitação vem depois deste tempo
#define WAVE_PAIR_DELAY 0.5f         // Fase 3: a segunda onda do par vem logo depois da primeira
#define CLONE_ORBIT 170.0f           // Alucinação Total: distância das cópias à IARA

// Alcance dos terminais: uma busca em largura a partir do jogador, para só pôr terminal onde dá para chegar a pé
#define REACH_MAX_CELLS 16384
static unsigned char reach_blocked[REACH_MAX_CELLS];
static short reach_dist[REACH_MAX_CELLS];
static int reach_queue[REACH_MAX_CELLS];
static int reach_cols, reach_rows;
static bool reach_ready;

static void reach_build(Vector2 from)
{
    int cols = sv_nav_cols(), rows = sv_nav_rows();
    int gc = (int)(from.x / SV_NAV_CELL), gr = (int)((from.y + 10.0f) / SV_NAV_CELL);

    reach_ready = false;
    if (cols <= 0 || rows <= 0 || cols * rows > REACH_MAX_CELLS) return;
    reach_cols = cols;
    reach_rows = rows;
    for (int r = 0; r < rows; r++)
    {
        for (int c = 0; c < cols; c++) reach_blocked[r * cols + c] = sv_nav_cell_blocked(c, r) ? 1 : 0;
    }
    // Quem está colado num objeto começa na célula livre mais próxima
    for (int ring = 0; ring <= 4 && !reach_ready; ring++)
    {
        for (int dr = -ring; dr <= ring && !reach_ready; dr++)
        {
            for (int dc = -ring; dc <= ring && !reach_ready; dc++)
            {
                if ((dr != -ring && dr != ring && dc != -ring && dc != ring) || gc + dc < 0 || gr + dr < 0 || gc + dc >= cols || gr + dr >= rows) continue;
                if (!reach_blocked[(gr + dr) * cols + gc + dc] && sv_nav_bfs(reach_blocked, cols, rows, gc + dc, gr + dr, reach_dist, reach_queue) > 0) reach_ready = true;
            }
        }
    }
}

static bool reach_ok(Vector2 p)
{
    int c = (int)(p.x / SV_NAV_CELL), r = (int)(p.y / SV_NAV_CELL);

    if (!reach_ready) return true;
    if (c < 0 || r < 0 || c >= reach_cols || r >= reach_rows) return false;
    return reach_dist[r * reach_cols + c] >= 0;
}

// Um ponto onde um terminal pode ficar: fora de objetos, em célula livre do mapa de caminho e alcançável a pé
static bool terminal_clear(Vector2 p)
{
    if (sv_map_point_blocked(p, 44.0f)) return false;
    if (sv_nav_cell_blocked((int)(p.x / SV_NAV_CELL), (int)(p.y / SV_NAV_CELL))) return false;
    return reach_ok(p);
}

static bool terminal_far(const SvBoss *b, Vector2 p, int placed, float from_boss, float from_players, float from_terminals)
{
    for (int k = 0; k < sv_target_count(); k++)
    {
        if (sv_target_alive(k) && Vector2Distance(p, sv_target_pos(k)) < from_players) return false;
    }
    for (int j = 0; j < placed; j++)
    {
        if (Vector2Distance(p, b->terminals[j].pos) < from_terminals) return false;
    }
    return Vector2Distance(p, b->pos) >= from_boss;
}

// Arena em volta de onde a luta começa e os três terminais, longe da IARA e dos jogadores, e depois o mínimo seco em volta deles
static void iara_setup(SvBoss *b)
{
    Vector2 center = {0.0f, 0.0f};
    float x0, x1, y0, y1, lo_x = 1.0e9f, lo_y = 1.0e9f, hi_x = -1.0e9f, hi_y = -1.0e9f;
    int alive = 0;
    SvAreaRect r;

    for (int k = 0; k < sv_target_count(); k++)
    {
        if (!sv_target_alive(k)) continue;
        center = Vector2Add(center, sv_target_pos(k));
        alive++;
    }
    center = alive > 0 ? Vector2Scale(center, 1.0f / (float)alive) : b->pos;

    b->arena.w = SV_IARA_ARENA_W;
    b->arena.h = SV_IARA_ARENA_H;
    b->arena.x = Clamp(center.x - b->arena.w / 2.0f, 40.0f, SV_WORLD_W - 40.0f - b->arena.w);
    b->arena.y = Clamp(center.y - b->arena.h / 2.0f, 40.0f, SV_WORLD_H - 40.0f - b->arena.h);
    b->copy_weapon = -1;

    x0 = b->arena.x + TERMINAL_INSET_X;
    x1 = b->arena.x + b->arena.w - TERMINAL_INSET_X;
    y0 = b->arena.y + TERMINAL_INSET_Y;
    y1 = b->arena.y + b->arena.h - TERMINAL_INSET_Y;
    reach_build(sv_player_pos());

    for (int i = 0; i < SV_IARA_MAX_TERMINALS; i++)
    {
        Vector2 pick = {(x0 + x1) / 2.0f, (y0 + y1) / 2.0f};
        bool found = false;

        for (int attempt = 0; attempt < 200 && !found; attempt++)
        {
            float relax = attempt < 100 ? 1.0f : attempt < 160 ? 0.6f : 0.3f;
            Vector2 p = {sv_rand_range(x0, x1), sv_rand_range(y0, y1)};

            if (terminal_clear(p) && terminal_far(b, p, i, 300.0f * relax, 150.0f * relax, 380.0f * relax))
            {
                pick = p;
                found = true;
            }
        }
        // Se o sorteio falhou, varre a região em passos de 40 px com a exigência mais frouxa
        for (float y = y0; y <= y1 && !found; y += 40.0f)
        {
            for (float x = x0; x <= x1 && !found; x += 40.0f)
            {
                Vector2 p = {x, y};

                if (terminal_clear(p) && terminal_far(b, p, i, 60.0f, 40.0f, 120.0f))
                {
                    pick = p;
                    found = true;
                }
            }
        }
        // Ainda sem lugar: anéis crescentes em volta do centro da região, só exigindo chão livre e algum afastamento
        for (float radius = 0.0f; radius <= 700.0f && !found; radius += 40.0f)
        {
            for (int step = 0; step < 16 && !found; step++)
            {
                float a = (float)step / 16.0f * 2.0f * PI;
                Vector2 p = clamp_world((Vector2){(x0 + x1) / 2.0f + cosf(a) * radius, (y0 + y1) / 2.0f + sinf(a) * radius});

                if (terminal_clear(p) && terminal_far(b, p, i, 40.0f, 20.0f, 60.0f))
                {
                    pick = p;
                    found = true;
                }
            }
        }
        b->terminals[i] = (SvTerminal){.pos = pick, .on = true, .alive = true};
        b->terminal_count = i + 1;
        lo_x = fminf(lo_x, pick.x);
        hi_x = fmaxf(hi_x, pick.x);
        lo_y = fminf(lo_y, pick.y);
        hi_y = fmaxf(hi_y, pick.y);
    }

    // O mínimo seco contém os terminais com folga e tem pelo menos o tamanho de SV_IARA_DRY_MIN_*, sempre dentro da arena
    r = (SvAreaRect){lo_x - TERMINAL_DRY_MARGIN, lo_y - TERMINAL_DRY_MARGIN, (hi_x - lo_x) + 2.0f * TERMINAL_DRY_MARGIN, (hi_y - lo_y) + 2.0f * TERMINAL_DRY_MARGIN};
    if (r.w < SV_IARA_DRY_MIN_W)
    {
        r.x = r.x + r.w / 2.0f - SV_IARA_DRY_MIN_W / 2.0f;
        r.w = SV_IARA_DRY_MIN_W;
    }
    if (r.h < SV_IARA_DRY_MIN_H)
    {
        r.y = r.y + r.h / 2.0f - SV_IARA_DRY_MIN_H / 2.0f;
        r.h = SV_IARA_DRY_MIN_H;
    }
    if (r.x < b->arena.x) r.x = b->arena.x;
    if (r.y < b->arena.y) r.y = b->arena.y;
    if (r.x + r.w > b->arena.x + b->arena.w) r.x = b->arena.x + b->arena.w - r.w;
    if (r.y + r.h > b->arena.y + b->arena.h) r.y = b->arena.y + b->arena.h - r.h;
    b->min_dry = r;
}

// Terminais exigidos ao mesmo tempo: pela regra do ciclo, mas no máximo 2 na fúria (os terminais voltam em 10 s e 3 de uma vez seria quase impossível em solo)
static int iara_needed(const SvBoss *b)
{
    int needed = sv_iara_terminals_needed(b->cycle);

    return b->rage && needed > 2 ? 2 : needed;
}

// O terminal foi desconectado: trava a IARA (a janela) se já há terminais desligados o bastante; o par (até 1 s de diferença) dá a janela maior
static void terminal_disconnect(SvBoss *b, int index)
{
    SvTerminal *t = &b->terminals[index];
    bool paired = false;
    int down = 0, needed = iara_needed(b);

    t->on = false;
    t->progress = 0.0f;
    t->back = sv_iara_terminal_back(b->rage);
    t->down_at = b->fight;
    for (int j = 0; j < b->terminal_count; j++)
    {
        if (b->terminals[j].on) continue;
        down++;
        if (j != index && sv_iara_pair_ok(b->fight - b->terminals[j].down_at)) paired = true;
    }
    b->tide = sv_iara_tide_after_disconnect(b->tide);   // Desconectar um terminal baixa a maré
    sv_spawn_fx(FX_FLASH, t->pos, 0.4f, 1.6f);
    sv_sfx(SND_reneEscudoCai);   // Sem som próprio de terminal desconectado, o do escudo que cai serve

    if (down >= needed) open_window_for(b, sv_iara_window_seconds(b->cycle, paired), paired ? "PAR DESCONECTADO" : "IARA TRAVADA");
    else sv_banner("TERMINAL DESCONECTADO", 1.2f);
}

// Cada terminal: quem está parado em cima o enche em 2 s; sem ninguém ele esvazia; desconectado, volta depois de 20 s (10 s na fúria)
static void terminals_update(SvBoss *b, float dt)
{
    for (int i = 0; i < b->terminal_count; i++)
    {
        SvTerminal *t = &b->terminals[i];
        bool still = false, near_moving = false;

        if (t->interrupted > 0.0f) t->interrupted -= dt;
        if (!t->on)
        {
            t->back -= dt;
            if (t->back <= 0.0f)
            {
                t->on = true;
                t->progress = 0.0f;
                sv_spawn_fx(FX_FLASH, t->pos, 0.3f, 1.0f);
            }
            continue;
        }
        for (int k = 0; k < sv_target_count(); k++)
        {
            if (!sv_target_alive(k) || Vector2Distance(sv_target_pos(k), t->pos) >= TERMINAL_RADIUS) continue;
            if (sv_target_still(k)) still = true;
            else near_moving = true;
        }
        if (still && !near_moving)
        {
            t->progress += dt;
            if (t->progress >= SV_IARA_TERMINAL_HOLD) terminal_disconnect(b, i);
        }
        else
        {
            t->progress -= dt * TERMINAL_DECAY;   // Saiu de cima ou se mexeu: perde o progresso depressa
            if (t->progress < 0.0f) t->progress = 0.0f;
        }
    }
}

// Um golpe acertou o jogador de verdade: o terminal em que ele estava volta a zero
void sv_boss_player_hit(int index)
{
    SvBoss *b = &sv_run.boss;

    if (!b->active || b->id != BOSS_IARA || index < 0 || index >= sv_target_count()) return;
    for (int i = 0; i < b->terminal_count; i++)
    {
        SvTerminal *t = &b->terminals[i];

        if (!t->on || t->progress <= 0.0f || Vector2Distance(sv_target_pos(index), t->pos) >= TERMINAL_HIT_REACH) continue;
        t->progress = 0.0f;
        t->interrupted = 0.6f;
    }
}

// Fase 3: a maré sobe; na água o jogador anda a metade da velocidade e machuca de leve a cada 2 s
static void tide_update(SvBoss *b, float dt)
{
    SvAreaRect dry;

    if (b->iara_phase < 3) return;
    b->tide = sv_iara_tide_rise(b->tide, dt);
    dry = sv_iara_dry_rect(b->arena, b->min_dry, b->tide);
    for (int k = 0; k < sv_target_count() && k < 2; k++)
    {
        Vector2 pos = sv_target_pos(k);
        bool in_water = sv_target_alive(k) && sv_iara_in_water(b->arena, dry, pos.x, pos.y);

        b->water_in[k] = in_water;
        if (!in_water)
        {
            b->water_tick[k] = SV_IARA_WATER_TICK;   // A primeira dor só vem 2 s depois de entrar
            continue;
        }
        sv_apply_status_to(k, EFF_SLOW, 0.25f);
        b->water_tick[k] -= dt;
        if (b->water_tick[k] <= 0.0f)
        {
            b->water_tick[k] = SV_IARA_WATER_TICK;
            sv_medicao_causa(SV_CAUSA_CHEFE_GOLPE, b->id);
            hurt_target_boss(k, boss_hit(SV_IARA_WATER_PERCENT), EFF_NONE, 0.0f);
        }
    }
}

// O padrão de disparo que cada poder vira na fase 2 (a regra de % da vida máxima e o teto de 30% valem para todos). Sem dados: a rajada simples.
int sv_iara_copy_for_weapon(int weapon)
{
    switch (weapon)
    {
    case W_AVISO:
    case W_MODUS:
    case W_PROMPT: return ICOPY_HOMING;           // Poderes que perseguem o alvo
    case W_NOTA:
    case W_FIBRA:
    case W_RECURSAO: return ICOPY_FAN;            // Leque de tiros
    case W_NAOPERTURBE:
    case W_NOVACONVERSA:
    case W_VERA:
    case W_NEGACAO: return ICOPY_RING;            // Ondas em volta
    case W_CANECA:
    case W_DEPLOY:
    case W_TABELA:
    case W_CALOR: return ICOPY_ZONES;             // Áreas no chão
    case W_POSTITS:
    case W_COLEGA: return ICOPY_SPIRAL;           // Orbitais e ajudantes
    default: return ICOPY_VOLLEY;                 // Grampeador e o caso sem dados
    }
}

int sv_iara_best_weapon(void)
{
    float best = 0.001f;
    int weapon = -1;

    for (int w = 0; w < W_COUNT; w++)
    {
        float total = 0.0f;

        for (int k = 0; k < sv_target_count(); k++) total += sv_duo_player(k)->stats.weapon_damage[w];
        if (total > best)
        {
            best = total;
            weapon = w;
        }
    }
    return weapon;
}

// O golpe imitado, com o visual dela (gotas, olho de sonar e mãos d'água), saindo de origin. scale vale 1 para a IARA e 0,5 para as cópias.
static void iara_copy_cast(int pattern, Vector2 origin, float scale)
{
    Vector2 aim = unit_toward(origin, sv_player_pos());
    float aim_degrees = atan2f(aim.y, aim.x) * RAD2DEG;

    switch (pattern)
    {
    case ICOPY_FAN:
        for (int i = -3; i <= 3; i++)
        {
            float a = (aim_degrees + 11.0f * (float)i) * DEG2RAD;

            add_projectile(origin, (Vector2){cosf(a) * 165.0f, sinf(a) * 165.0f}, 8.0f, 4.0f, 5.0f * scale, -2);
        }
        break;
    case ICOPY_RING:
        for (int i = 0; i < 14; i++)
        {
            float a = (float)i / 14.0f * 2.0f * PI;

            add_projectile(origin, (Vector2){cosf(a) * 125.0f, sinf(a) * 125.0f}, 9.0f, 4.5f, 5.0f * scale, -3);
        }
        break;
    case ICOPY_ZONES:
        for (int i = 0; i < 4; i++) add_circle(clamp_world(around_player(30.0f, 220.0f)), 46.0f, 1.0f, 0.4f, 10.0f * scale, EFF_NONE, 0.0f, SPR_bp_maos);
        break;
    case ICOPY_HOMING:
        for (int i = -1; i <= 1; i += 2)
        {
            float a = (aim_degrees + 25.0f * (float)i) * DEG2RAD;
            SvHazard *h = add_projectile(origin, (Vector2){cosf(a) * 85.0f, sinf(a) * 85.0f}, 10.0f, 6.0f, 8.0f * scale, -2);

            if (h) h->homing = true;
        }
        break;
    case ICOPY_SPIRAL:
        for (int i = 0; i < 12; i++)
        {
            float a = (aim_degrees + 30.0f * (float)i) * DEG2RAD;
            float speed = 80.0f + 9.0f * (float)i;   // Cada tiro com uma velocidade: o conjunto abre em espiral

            add_projectile(origin, (Vector2){cosf(a) * speed, sinf(a) * speed}, 8.0f, 4.0f, 4.5f * scale, -2);
        }
        break;
    default:   // ICOPY_VOLLEY
        for (int i = -1; i <= 1; i++)
        {
            float a = (aim_degrees + 9.0f * (float)i) * DEG2RAD;

            add_projectile(origin, (Vector2){cosf(a) * 215.0f, sinf(a) * 215.0f}, 9.0f, 3.5f, 7.0f * scale, -2);
        }
        break;
    }
}

// Fase 2, "Treinamento": a IARA imita o padrão do poder que mais causou dano na partida (as cópias da fúria repetem)
static void iara_cast_copy(SvBoss *b)
{
    int weapon = sv_iara_best_weapon();
    int pattern = sv_iara_copy_for_weapon(weapon);

    b->copy_weapon = weapon;
    iara_copy_cast(pattern, b->pos, 1.0f);
    for (int i = 0; i < SV_IARA_COPIES; i++)
    {
        if (b->clones[i].alive) iara_copy_cast(pattern, b->clones[i].pos, SV_IARA_COPY_DAMAGE);
    }
    b->copy_cast_flash = 0.6f;
    sv_sfx(SND_iaraRiso);
}

// Canto: aviso visual de 1 s em volta de quem canta; o anel só sai depois, com um vão
static void iara_canto_warn(SvBoss *b, Vector2 origin, bool clone)
{
    add_circle(origin, 96.0f, SV_IARA_CANTO_WARN, 0.05f, 0.0f, EFF_NONE, 0.0f, SPR_bp_canto);
    if (clone) return;
    b->scheduled = SV_IARA_CANTO_WARN;
    b->scheduled_id = 2;
    sv_sfx(SND_iaraCanto);
}

// O anel de som: 18 olhos de sonar com um vão de três; quem leva fica com os controles invertidos por no máximo 1,5 s
static void iara_canto_ring(Vector2 origin, float scale)
{
    int gap = (int)(sv_rand() * 18.0f);

    for (int i = 0; i < 18; i++)
    {
        float a;
        SvHazard *h;

        if (i == gap || i == (gap + 1) % 18 || i == (gap + 2) % 18) continue;
        a = (float)i / 18.0f * 2.0f * PI;
        h = add_projectile(origin, (Vector2){cosf(a) * 115.0f, sinf(a) * 115.0f}, 9.0f, 4.5f, 8.0f * scale, -3);
        if (h)
        {
            h->effect = EFF_INVERT;
            h->effect_time = sv_iara_invert_seconds(1.5f);
        }
    }
}

// Onda com rostos: uma fileira de projetis com um vão (sempre há por onde passar)
static void iara_wave_spawn(Vector2 origin, Vector2 direction, float gap_reach)
{
    bool horizontal = fabsf(direction.x) > 0.5f;
    float span = horizontal ? 280.0f : 400.0f;
    float gap_center = sv_rand_range(-span * gap_reach, span * gap_reach);

    for (float offset = -span; offset <= span; offset += 26.0f)
    {
        Vector2 pos = horizontal ? (Vector2){origin.x, origin.y + offset} : (Vector2){origin.x + offset, origin.y};

        if (fabsf(offset - gap_center) < 60.0f) continue;
        add_projectile(pos, Vector2Scale(direction, 165.0f), 14.0f, 7.0f, 18.0f, SPR_bp_onda);
    }
}

static void iara_wave_cast(SvBoss *b)
{
    Vector2 player = sv_player_pos();
    bool horizontal = sv_rand() < 0.5f;
    float side = sv_rand() < 0.5f ? -1.0f : 1.0f;
    Vector2 origin = horizontal ? (Vector2){player.x + side * 460.0f, player.y} : (Vector2){player.x, player.y + side * 330.0f};

    b->sched_pos = origin;
    b->sched_dir = horizontal ? (Vector2){-side, 0.0f} : (Vector2){0.0f, -side};
    b->scheduled = 1.5f;
    b->scheduled_id = 3;
    add_beam(origin, atan2f(b->sched_dir.y, b->sched_dir.x) * RAD2DEG, 900.0f, 4.0f, 1.5f, 0.05f, 0.0f, 0.0f, -4);   // Linha de aviso no caminho da onda

    if (b->iara_phase >= 3)
    {
        // Maré: a onda vem em par cruzado. A segunda sai de um lado perpendicular, logo depois, e também tem o seu vão
        float side2 = sv_rand() < 0.5f ? -1.0f : 1.0f;

        b->wave2_pos = horizontal ? (Vector2){player.x, player.y + side2 * 330.0f} : (Vector2){player.x + side2 * 460.0f, player.y};
        b->wave2_dir = horizontal ? (Vector2){0.0f, -side2} : (Vector2){-side2, 0.0f};
        b->wave2_timer = b->scheduled + WAVE_PAIR_DELAY;
        add_beam(b->wave2_pos, atan2f(b->wave2_dir.y, b->wave2_dir.x) * RAD2DEG, 900.0f, 4.0f, b->wave2_timer, 0.05f, 0.0f, 0.0f, -4);
    }
    sv_sfx(SND_iaraOnda);
}

// O gap_reach das ondas: no par cruzado o vão fica mais perto do centro, para dar tempo de passar pelos dois
static float wave_gap_reach(const SvBoss *b)
{
    return b->iara_phase >= 3 ? 0.45f : 0.6f;
}

// Resposta Confiante: duas zonas parecem iguais, só uma é segura. A falsa tem uma falha sutil na borda (a interface lê o tag HZT_FALSE);
// quando o aviso acaba a segura não faz nada e a falsa machuca a cada segundo. Fora das duas não há dano.
static void iara_answer_cast(SvBoss *b)
{
    Vector2 player = sv_player_pos();
    float angle = sv_rand() * 2.0f * PI;
    float other = angle + PI * sv_rand_range(0.75f, 1.25f);
    Vector2 safe = clamp_world(Vector2Add(player, (Vector2){cosf(angle) * sv_rand_range(130.0f, 200.0f), sinf(angle) * sv_rand_range(130.0f, 200.0f)}));
    Vector2 fake = clamp_world(Vector2Add(player, (Vector2){cosf(other) * sv_rand_range(130.0f, 200.0f), sinf(other) * sv_rand_range(130.0f, 200.0f)}));
    SvHazard *h;

    (void)b;
    // As zonas nunca se tocam: afasta a falsa ao longo da reta que as liga
    if (Vector2Distance(safe, fake) < ANSWER_RADIUS * 2.0f + 40.0f)
    {
        Vector2 away = unit_toward(safe, fake);

        fake = clamp_world(Vector2Add(safe, Vector2Scale(away, ANSWER_RADIUS * 2.0f + 40.0f)));
        if (Vector2Distance(safe, fake) < ANSWER_RADIUS * 2.0f + 40.0f) fake = clamp_world(Vector2Subtract(safe, Vector2Scale(away, ANSWER_RADIUS * 2.0f + 40.0f)));
    }
    h = add_circle(safe, ANSWER_RADIUS, ANSWER_WARN, 4.0f, 0.0f, EFF_NONE, 0.0f, SPR_bp_falsa);
    if (h) h->tag = HZT_SAFE;
    h = add_circle(fake, ANSWER_RADIUS, ANSWER_WARN, 4.0f, ANSWER_FALSE_PERCENT, EFF_NONE, 0.0f, SPR_bp_falsa);
    if (h)
    {
        h->tag = HZT_FALSE;
        h->tick = 1.0f;
    }
    sv_sfx(SND_iaraMentira);
}

// Mãos d'Água: aviso de 0,8 s e o jogador preso por 1 s. Na dupla o parceiro solta quem foi preso encostando nele (iara_update)
static void iara_hands_cast(Vector2 target, float scale)
{
    add_circle(target, 36.0f, SV_IARA_MAOS_WARN, 0.4f, 6.0f * scale, EFF_ROOT, 1.0f, SPR_bp_maos);
}

// Um golpe da IARA: padrão 0 Resposta Confiante, 1 Canto, 2 Onda, 3 Mãos d'Água. As cópias da fúria repetem o Canto e as Mãos com a metade do dano
static void iara_cast(SvBoss *b, int pattern)
{
    Vector2 player = sv_player_pos();

    if (pattern == 0)
    {
        iara_answer_cast(b);
    }
    else if (pattern == 1)
    {
        iara_canto_warn(b, b->pos, false);
        for (int i = 0; i < SV_IARA_COPIES; i++)
        {
            if (b->clones[i].alive) iara_canto_warn(b, b->clones[i].pos, true);
        }
    }
    else if (pattern == 2)
    {
        iara_wave_cast(b);
    }
    else
    {
        iara_hands_cast(player, 1.0f);
        sv_sfx(SND_iaraMaos);
        for (int i = 0; i < SV_IARA_COPIES; i++)
        {
            if (b->clones[i].alive) iara_hands_cast(clamp_world(Vector2Add(player, (Vector2){sv_rand_range(-80.0f, 80.0f), sv_rand_range(-80.0f, 80.0f)})), SV_IARA_COPY_DAMAGE);
        }
    }
}

// Fase 2 e 3 sem a IARA ter ido embora: as fases mudam pelos limiares de vida (o Assistente é pulado na Hora Extra)
static void iara_enter_phase(SvBoss *b, int phase)
{
    bool first = b->iara_phase == 0;

    b->iara_phase = phase;
    if (phase == 2) b->copy_cd = COPY_FIRST;
    if (phase == 3)
    {
        b->tide = 0.0f;
        b->water_tick[0] = b->water_tick[1] = SV_IARA_WATER_TICK;
    }
    if (!first) sv_banner(sv_iara_phase_name(phase), 2.0f);
}

// Alucinação Total (fúria): duas cópias da IARA giram em volta dela e repetem o Canto, as Mãos e o golpe imitado, com a metade do dano
static void iara_spawn_clones(SvBoss *b)
{
    for (int i = 0; i < SV_IARA_COPIES; i++)
    {
        b->clones[i].alive = true;
        b->clones[i].phase = (float)i * PI + sv_rand() * 0.6f;
        b->clones[i].pos = clamp_world(Vector2Add(b->pos, (Vector2){cosf(b->clones[i].phase) * CLONE_ORBIT, sinf(b->clones[i].phase) * CLONE_ORBIT}));
        sv_spawn_fx(FX_FLASH, b->clones[i].pos, 0.4f, 1.6f);
    }
}

static void iara_update(SvBoss *b, float dt)
{
    int phase = sv_iara_phase(b->max_hp > 0.0f ? b->hp / b->max_hp : 0.0f, b->cycle);

    if (phase != b->iara_phase) iara_enter_phase(b, phase);
    if (b->copy_cd > 0.0f) b->copy_cd -= dt;
    if (b->copy_cast_flash > 0.0f) b->copy_cast_flash -= dt;

    terminals_update(b, dt);
    tide_update(b, dt);

    if (b->wave2_timer > 0.0f)
    {
        b->wave2_timer -= dt;
        if (b->wave2_timer <= 0.0f)
        {
            b->wave2_timer = 0.0f;
            iara_wave_spawn(b->wave2_pos, b->wave2_dir, wave_gap_reach(b));
        }
    }

    for (int i = 0; i < SV_IARA_COPIES; i++)
    {
        SvIaraClone *c = &b->clones[i];

        if (!c->alive) continue;
        c->phase += dt * 0.6f;
        c->pos = clamp_world(Vector2Add(b->pos, (Vector2){cosf(c->phase) * CLONE_ORBIT, sinf(c->phase) * CLONE_ORBIT}));
    }

    // Dupla: o parceiro solta quem foi preso nas Mãos d'Água encostando nele
    if (sv_target_count() == 2)
    {
        for (int k = 0; k < 2; k++)
        {
            if (!sv_target_alive(k) || !sv_target_alive(1 - k) || sv_target_root(k) <= 0.0f) continue;
            if (Vector2Distance(sv_target_pos(k), sv_target_pos(1 - k)) < 42.0f)
            {
                sv_target_release(k);
                sv_spawn_fx(FX_FLASH, sv_target_pos(k), 0.3f, 1.2f);
            }
        }
    }
}

static void enter_rage(SvBoss *b)
{
    static const char *names[BOSS_COUNT] = {"FILA DE IMPRESSÃO", "OVERFITTING TOTAL", "PLANTÃO DAS 03:12", "PROVA FINAL", "ALUCINAÇÃO TOTAL"};

    b->rage = true;
    if (sv_boss_rage_no_window((SvBossId)b->id)) b->window = 0.0f;   // Uma janela aberta na hora de entrar na fúria fecha
    if (b->id == BOSS_RENE)
    {
        // Prova Final: o quadro embaralha a cadeia e as placas começam a girar de lugar
        b->swap_timer = SV_PROVA_SWAP_SECONDS;
        scramble_board(b);
    }
    if (b->id == BOSS_IARA)
    {
        iara_spawn_clones(b);
        for (int i = 0; i < b->terminal_count; i++)
        {
            if (!b->terminals[i].on && b->terminals[i].back > sv_iara_terminal_back(true)) b->terminals[i].back = sv_iara_terminal_back(true);
        }
    }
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
    // A vida base do chefe vezes o multiplicador de vida do ciclo (passo 16: 2x no primeiro ciclo da Hora Extra, ato VI; 2,5x no ato XI...)
    b->max_hp = sv_boss_hp(id) * sv_boss_hp_mult(sv_act_cycle(sv_run.act_number));
    b->hp = b->max_hp;
    b->radius = boss_stats[id].radius;
    b->cycle = sv_act_cycle(sv_run.act_number);
    b->shields = id == BOSS_RENE ? 3 : 0;
    b->pos = clamp_world(Vector2Add(sv_player_pos(), (Vector2){cosf(angle) * 320.0f, sinf(angle) * 320.0f}));
    for (int k = 0; k < 4; k++) b->cooldown[k] = 2.0f + 1.5f * (float)k;
    if (id == BOSS_RENE)
    {
        b->chain_len = sv_prova_chain_length(b->cycle);
        place_plates(b, false);
    }
    if (id == BOSS_IARA) iara_setup(b);

    sv_medicao_chefe_surgiu(id);
    sv_banner(sv_boss_name(id), 3.5f);
    sv_sfx(SND_chefeSurge);

    // Hora Extra: o chefe já nasce em fúria, pelo mesmo caminho do jogo (enter_rage), com a faixa do nome da fúria
    if (sv_boss_born_in_rage(b->cycle))
    {
        static const char *born_names[BOSS_COUNT] = {"IMPRESSORA: FILA DE IMPRESSÃO", "MODELO: OVERFITTING TOTAL", "DIEGO: PLANTÃO DAS 03:12", "RENÊ: PROVA FINAL", "IARA: ALUCINAÇÃO TOTAL"};

        enter_rage(b);
        sv_banner(born_names[id], 3.5f);
    }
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

    // Resistência fora da janela, dano normal (100%) dentro dela; o damage_dealt conta só o que sobrou depois dela
    amount *= sv_boss_damage_mult((SvBossId)b->id, b->window > 0.0f);
    if (sv_run.cheats[CHEAT_ONE_HIT]) amount *= 1000.0f;
    // A prova é obrigatória: enquanto o Renê tem escudo, a vida não desce do piso; o dano que passaria dele se perde
    if (b->id == BOSS_RENE && b->shields > 0) amount = fminf(amount, fmaxf(b->hp - sv_boss_hp_floor(), 0.0f));
    sv_credit_damage(fminf(amount, fmaxf(b->hp, 0.0f)));   // Dupla: quem está em cena é o dono do golpe
    sv_spawn_damage_text(b->pos, fminf(amount, fmaxf(b->hp, 0.0f)), -1, false);
    b->hp -= amount;
    b->hurt_flash = 0.08f;
    sv_sfx(SND_acertaInimigo);

    // Os escudos do Renê não caem por dano: só a prova (Q.E.D.) derruba um escudo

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

float sv_boss_hp_floor(void)
{
    const SvBoss *b = &sv_run.boss;

    if (!b->active || b->id != BOSS_RENE || b->shields <= 0) return 0.0f;
    return b->max_hp * 0.25f * (float)b->shields;
}

float sv_boss_hp_floor_fraction(void)
{
    return sv_run.boss.active && sv_run.boss.max_hp > 0.0f ? sv_boss_hp_floor() / sv_run.boss.max_hp : 0.0f;
}

bool sv_boss_immune(void)
{
    const SvBoss *b = &sv_run.boss;

    return b->active && b->id == BOSS_RENE && b->shields > 0 && b->hp - sv_boss_hp_floor() < 0.5f;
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

float sv_boss_swap_warn(void)
{
    const SvBoss *b = &sv_run.boss;

    return b->active && b->id == BOSS_RENE && b->rage && b->prova_pause <= 0.0f && b->swap_warn > 0.0f ? b->swap_warn : 0.0f;
}

int sv_boss_shields(void)
{
    return sv_run.boss.active && sv_run.boss.id == BOSS_RENE ? sv_run.boss.shields : 0;
}

int sv_boss_plate_count(void)
{
    return sv_run.boss.active && sv_run.boss.id == BOSS_RENE ? sv_run.boss.plate_count : 0;
}

bool sv_boss_plate_info(int index, Vector2 *pos, char *label, int label_size, int *state, bool *conjunction)
{
    const SvBoss *b = &sv_run.boss;
    const SvPlate *p;

    if (index < 0 || index >= sv_boss_plate_count() || !b->plates[index].alive) return false;
    p = &b->plates[index];
    if (pos) *pos = p->pos;
    if (label && label_size > 0) sv_prova_label(p->order, b->chain_len, label, label_size);
    if (state) *state = p->state == PLATE_OFF && p->half > 0.0f ? PLATE_LIT : p->state;   // A metade acesa da conjunção aparece acesa
    if (conjunction) *conjunction = sv_run.duo && p->order == 0;
    return true;
}

int sv_boss_chain_length(void)
{
    return sv_run.boss.active && sv_run.boss.id == BOSS_RENE ? sv_run.boss.chain_len : 0;
}

int sv_boss_chain_progress(void)
{
    const SvBoss *b = &sv_run.boss;

    if (!b->active || b->id != BOSS_RENE) return 0;
    return b->qed_flash > 0.0f ? b->chain_len : b->chain_next;   // No Q.E.D. a cadeia aparece inteira acesa
}

bool sv_boss_chain_scrambled(void)
{
    return sv_run.boss.active && sv_run.boss.id == BOSS_RENE && sv_run.boss.rage;
}

void sv_boss_chain_slot(int slot, char *label, int label_size, bool *done)
{
    const SvBoss *b = &sv_run.boss;
    int index;

    if (label && label_size > 0) label[0] = '\0';
    if (done) *done = false;
    if (!b->active || b->id != BOSS_RENE || slot < 0 || slot >= b->chain_len) return;
    index = b->board_order[slot];
    if (label && label_size > 0) sv_prova_label(index, b->chain_len, label, label_size);
    if (done) *done = index < sv_boss_chain_progress();
}

float sv_boss_qed_flash(void)
{
    return sv_run.boss.active && sv_run.boss.id == BOSS_RENE && sv_run.boss.qed_flash > 0.0f ? sv_run.boss.qed_flash : 0.0f;
}

bool sv_boss_truth_info(Vector2 *origin, int *phase, float *warn, float *flip_in, float *grace)
{
    const SvBoss *b = &sv_run.boss;

    if (!b->active || b->id != BOSS_RENE || !b->truth_on) return false;
    if (origin) *origin = b->truth_origin;
    if (phase) *phase = b->truth_phase;
    if (warn) *warn = b->truth_warn > 0.0f ? b->truth_warn : 0.0f;
    if (flip_in) *flip_in = b->truth_flip;
    if (grace) *grace = b->truth_grace > 0.0f ? b->truth_grace : 0.0f;
    return true;
}

int sv_boss_phase(void)
{
    return sv_run.boss.active && sv_run.boss.id == BOSS_IARA ? sv_run.boss.iara_phase : 0;
}

const char *sv_boss_phase_name(void)
{
    return sv_iara_phase_name(sv_boss_phase());
}

int sv_boss_terminal_count(void)
{
    return sv_run.boss.active && sv_run.boss.id == BOSS_IARA ? sv_run.boss.terminal_count : 0;
}

bool sv_boss_terminal_info(int index, Vector2 *pos, float *progress, bool *connected, float *back_in)
{
    const SvTerminal *t;

    if (index < 0 || index >= sv_boss_terminal_count()) return false;
    t = &sv_run.boss.terminals[index];
    if (pos) *pos = t->pos;
    if (progress) *progress = t->progress / SV_IARA_TERMINAL_HOLD;
    if (connected) *connected = t->on;
    if (back_in) *back_in = t->on ? 0.0f : t->back;
    return true;
}

int sv_boss_terminals_needed(void)
{
    return sv_run.boss.active && sv_run.boss.id == BOSS_IARA ? iara_needed(&sv_run.boss) : 0;
}

int sv_boss_terminals_down(void)
{
    int n = 0;

    for (int i = 0; i < sv_boss_terminal_count(); i++) n += sv_run.boss.terminals[i].on ? 0 : 1;
    return n;
}

float sv_boss_terminal_flash(int index)
{
    return index >= 0 && index < sv_boss_terminal_count() && sv_run.boss.terminals[index].interrupted > 0.0f ? sv_run.boss.terminals[index].interrupted : 0.0f;
}

float sv_boss_tide_level(void)
{
    return sv_run.boss.active && sv_run.boss.id == BOSS_IARA && sv_run.boss.iara_phase >= 3 ? sv_run.boss.tide : 0.0f;
}

bool sv_boss_tide_rects(SvAreaRect *arena, SvAreaRect *dry)
{
    const SvBoss *b = &sv_run.boss;

    if (!b->active || b->id != BOSS_IARA || b->iara_phase < 3) return false;
    if (arena) *arena = b->arena;
    if (dry) *dry = sv_iara_dry_rect(b->arena, b->min_dry, b->tide);
    return true;
}

bool sv_boss_in_water(Vector2 pos)
{
    SvAreaRect arena, dry;

    return sv_boss_tide_rects(&arena, &dry) && sv_iara_in_water(arena, dry, pos.x, pos.y);
}

int sv_boss_copy_count(void)
{
    int n = 0;

    if (!sv_run.boss.active || sv_run.boss.id != BOSS_IARA) return 0;
    for (int i = 0; i < SV_IARA_COPIES; i++) n += sv_run.boss.clones[i].alive ? 1 : 0;
    return n;
}

bool sv_boss_copy_info(int index, Vector2 *pos)
{
    if (index < 0 || index >= SV_IARA_COPIES || !sv_run.boss.active || sv_run.boss.id != BOSS_IARA || !sv_run.boss.clones[index].alive) return false;
    if (pos) *pos = sv_run.boss.clones[index].pos;
    return true;
}

int sv_boss_copy_weapon(void)
{
    return sv_run.boss.active && sv_run.boss.id == BOSS_IARA ? sv_run.boss.copy_weapon : -1;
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
    float area = sv_boss_rage_area((SvBossId)b->id, b->rage);   // Fúria: tiros e marca 30% maiores, leque 30% mais aberto

    if (shift_length > 240.0f) shift = Vector2Scale(shift, 240.0f / shift_length);
    target = clamp_world(Vector2Add(player, shift));
    aim = unit_toward(b->pos, target);
    aim_degrees = atan2f(aim.y, aim.x) * RAD2DEG;
    speed = Vector2Distance(b->pos, target) / lead;

    for (int i = -1; i <= 1; i++)
    {
        float a = (aim_degrees + 9.0f * area * (float)i) * DEG2RAD;

        add_projectile(b->pos, (Vector2){cosf(a) * speed, sinf(a) * speed}, 9.0f * area, lead + 0.8f, 6.0f, SPR_bp_sobreajuste);
    }
    add_circle(target, 30.0f * area, lead, 0.05f, 0.0f, EFF_NONE, 0.0f, SPR_bp_sobreajuste);   // Marca onde ela previu que o jogador estaria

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
    float area = sv_boss_rage_area((SvBossId)b->id, b->rage);   // 1,3 na fúria da Impressora e da Modelo (o aviso cresce junto)

    switch (b->id)
    {
    case BOSS_IMPRESSORA:
        if (pattern == 0) // Justa Causa
        {
            add_circle(player, 55.0f * area, 1.5f, 0.3f, 20.0f, EFF_NONE, 0.0f, SPR_bp_justa);
            sv_sfx(SND_impressoraJustaCausa);
        }
        else if (pattern == 1) // Papelada
        {
            if (b->rage)
            {
                // Fila de impressão: a papelada cobre metade da arena
                for (int i = 0; i < 10; i++) add_circle(around_player(40.0f, 280.0f), 55.0f * area, 0.7f, 8.0f, 0.0f, EFF_SLOW, 0.5f, SPR_bp_papelada);
            }
            else
            {
                for (int i = 0; i < 4; i++) add_circle(around_player(60.0f, 150.0f), 40.0f * area, 0.7f, 5.0f, 0.0f, EFF_SLOW, 0.5f, SPR_bp_papelada);
            }
            sv_sfx(SND_impressoraPapelada);
        }
        else // Leque de Rescisões
        {
            for (int i = -2; i <= 2; i++)
            {
                float a = (aim_degrees + 12.0f * area * (float)i) * DEG2RAD;   // Na fúria o leque abre 30% mais e os papéis são maiores

                add_projectile(b->pos, (Vector2){cosf(a) * 150.0f, sinf(a) * 150.0f}, 8.0f * area, 4.0f, 8.0f, -1);
            }
            sv_sfx(SND_impressoraLeque);

            // Depois do Leque o papel atola e a Impressora fica parada: é a janela. Na fúria ela não abre mais (open_window ignora): o Leque só sai, sem pausa
            if (!combo) open_window(b, "PAPEL ATOLADO");
        }
        break;

    case BOSS_MODELO:
        if (pattern == 0) // Sobreajuste: mira prevendo o movimento do jogador
        {
            cast_overfit(b);
        }
        else if (pattern == 1) // Olhar Treinado
        {
            add_beam(b->pos, aim_degrees, 460.0f, 14.0f * area, 1.0f, 1.5f, 2.5f, 0.25f, SPR_bp_olhar);
            sv_sfx(SND_modeloOlhar);
        }
        else // Viés: marca o caminho percorrido
        {
            // Overfitting total (fúria): o rastro do Viés não some mais
            for (int i = 1; i < SV_TRAIL; i += 3) add_circle(sv_run.trail[i], 26.0f * area, 1.5f, b->rage ? 8.0f : 0.3f, 12.0f, EFF_NONE, 0.0f, SPR_bp_rastro);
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
        if (pattern == 0) // Decisão Final: aviso de 2 s, o golpe mais forte (a punição da falácia)
        {
            add_circle(player, 62.0f, 2.0f, 0.3f, SV_PROVA_DECISION_PERCENT, EFF_NONE, 0.0f, SPR_bp_martelo);
            sv_sfx(SND_reneDecisao);
        }
        else if (pattern == 1) // Tabela-Verdade: no lugar da sombra
        {
            cast_truth_table(b);
        }
        else if (pattern == 2) // Premissa D -> C: a corrente liga duas placas
        {
            if (plates_live(b) && b->plate_count >= 2)
            {
                cast_chain_between_plates(b);
            }
            else
            {
                add_beam(b->pos, aim_degrees, 400.0f, 8.0f, 0.8f, 0.6f, 12.0f, 0.0f, SPR_bp_corrente);   // Sem placas em cena, a corrente de antes
            }
            sv_sfx(SND_reneCorrente);
        }
        else // Premissa D: o contrato
        {
            SvHazard *h = add_projectile(b->pos, Vector2Scale(aim, 85.0f), 10.0f, 6.0f, 10.0f, SPR_bp_contrato);

            if (h) h->homing = true;
            sv_sfx(SND_reneCarimbo);
        }
        break;

    default: // IARA (os golpes estão em iara_cast)
        iara_cast(b, pattern);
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
        // Canto: anel de som com um vão, da IARA e das cópias da fúria (estas com a metade do dano)
        iara_canto_ring(b->pos, 1.0f);
        for (int i = 0; i < SV_IARA_COPIES; i++)
        {
            if (b->clones[i].alive) iara_canto_ring(b->clones[i].pos, SV_IARA_COPY_DAMAGE);
        }
    }
    else if (b->id == BOSS_IARA && b->scheduled_id == 3)
    {
        iara_wave_spawn(b->sched_pos, b->sched_dir, wave_gap_reach(b));
    }
}

void sv_boss_update(float dt)
{
    SvBoss *b = &sv_run.boss;
    const BossStats *stats;
    Vector2 player = sv_player_pos();
    Vector2 toward;
    float distance, speed, hold;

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
    plates_update(b, dt);
    truth_update(b, dt);
    if (b->id == BOSS_IARA) iara_update(b, dt);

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
    {
        // Prova Final: a cadeira do Renê desliza devagar atrás do jogador
        bool slide = b->id == BOSS_RENE && b->rage;

        speed = slide ? PROVA_SLIDE_SPEED : sv_boss_rage_speed((SvBossId)b->id, b->rage, stats->speed);   // Impressora e Modelo na fúria: +25%, até a velocidade do jogador
        hold = slide ? PROVA_SLIDE_HOLD : stats->hold_distance;
    }
    if (speed > 0.0f && b->attack_anim <= 0.0f && b->window <= 0.0f)   // Na janela ele fica parado (atolado, recalibrando, exposto)
    {
        if (distance > hold + 12.0f)
        {
            Vector2 approach = toward;

            // Sem linha livre até o jogador, o chefe segue o mapa de caminho em vez de empurrar de frente num objeto
            if (sv_nav_enabled())
            {
                Vector2 foot = {b->pos.x, b->pos.y + 18.0f}, goal = {player.x, player.y + 10.0f}, d;

                if (!sv_nav_los(foot, goal) && sv_nav_direction(sv_run.duo ? sv_run.active : 0, foot, &d)) approach = d;
            }
            b->pos = Vector2Add(b->pos, Vector2Scale(approach, speed * dt));
        }
        else if (distance < hold - 30.0f && b->id != BOSS_DIEGO) b->pos = Vector2Subtract(b->pos, Vector2Scale(toward, speed * 0.6f * dt));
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

    // Fase 2 da IARA: o golpe imitado do poder que mais causou dano
    if (b->id == BOSS_IARA && b->iara_phase == 2 && b->copy_cd <= 0.0f && b->attack_anim <= 0.0f && b->scheduled <= 0.0f && b->window <= 0.0f)
    {
        iara_cast_copy(b);
        b->copy_cd = COPY_COOLDOWN;
        b->attack_anim = 0.8f;
    }

    if (b->attack_anim <= 0.0f && b->scheduled <= 0.0f && b->window <= 0.0f && b->combo_left <= 0)
    {
        for (int k = 0; k < 4; k++)
        {
            bool available = pattern_cooldown[b->id][k] > 0.0f && b->cooldown[k] <= 0.0f;

            // Renê: a Decisão Final só sai sozinha quando não há mais escudo (ou na Prova Final); com escudo ela vem da falácia
            if (b->id == BOSS_RENE && k == 0) available = available && (b->shields == 0 || b->rage);

            if (!available) continue;

            cast_pattern(b, k, false);
            b->cooldown[k] = cooldown_of(b, k);
            b->attack_anim = 0.8f;
            if (sv_boss_has_window((SvBossId)b->id) && b->id != BOSS_IARA && b->window <= 0.0f)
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

            // Contrato do Renê: se bate numa placa fora de ordem, apaga a placa e se desfaz, sem punir
            if (h->homing && h->sprite == SPR_bp_contrato && contract_hits_plate(h))
            {
                h->alive = false;
                continue;
            }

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
