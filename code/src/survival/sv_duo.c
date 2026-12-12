#include <math.h>
#include <stdio.h>
#include <string.h>
#include "raymath.h"
#include "sv_duo.h"
#include "sv_audio.h"
#include "sv_map.h"
#include "sv_ajustes.h"

// Modo dupla. As regras estão explicadas em sv_duo.h.

bool sv_duo_mode = false;

// -----------------------------------------------------------------------------
// Quem está em cena
// -----------------------------------------------------------------------------

static void seat_save(SvSeat *seat)
{
    seat->player = sv_run.player;
    memcpy(seat->trail, sv_run.trail, sizeof(seat->trail));
    seat->trail_timer = sv_run.trail_timer;
    memcpy(seat->colega_pos, sv_run.colega_pos, sizeof(seat->colega_pos));
    memcpy(seat->colega_dir, sv_run.colega_dir, sizeof(seat->colega_dir));
    memcpy(seat->colega_cd, sv_run.colega_cd, sizeof(seat->colega_cd));
    memcpy(seat->colega_attack, sv_run.colega_attack, sizeof(seat->colega_attack));
    memcpy(seat->colega_walk, sv_run.colega_walk, sizeof(seat->colega_walk));
    memcpy(seat->colega_moving, sv_run.colega_moving, sizeof(seat->colega_moving));
    memcpy(seat->colega_vel, sv_run.colega_vel, sizeof(seat->colega_vel));
    seat->colega_leader = sv_run.colega_leader;
    seat->colega_heal = sv_run.colega_heal;
    seat->colega_heal_flash = sv_run.colega_heal_flash;
}

static void seat_load(const SvSeat *seat)
{
    sv_run.player = seat->player;
    memcpy(sv_run.trail, seat->trail, sizeof(sv_run.trail));
    sv_run.trail_timer = seat->trail_timer;
    memcpy(sv_run.colega_pos, seat->colega_pos, sizeof(sv_run.colega_pos));
    memcpy(sv_run.colega_dir, seat->colega_dir, sizeof(sv_run.colega_dir));
    memcpy(sv_run.colega_cd, seat->colega_cd, sizeof(sv_run.colega_cd));
    memcpy(sv_run.colega_attack, seat->colega_attack, sizeof(sv_run.colega_attack));
    memcpy(sv_run.colega_walk, seat->colega_walk, sizeof(sv_run.colega_walk));
    memcpy(sv_run.colega_moving, seat->colega_moving, sizeof(sv_run.colega_moving));
    memcpy(sv_run.colega_vel, seat->colega_vel, sizeof(sv_run.colega_vel));
    sv_run.colega_leader = seat->colega_leader;
    sv_run.colega_heal = seat->colega_heal;
    sv_run.colega_heal_flash = seat->colega_heal_flash;
}

void sv_duo_use(int index)
{
    if (!sv_run.duo || index < 0 || index >= SV_DUO_PLAYERS || index == sv_run.active) return;
    seat_save(&sv_run.seats[sv_run.active]);
    seat_load(&sv_run.seats[index]);
    sv_run.active = index;
}

SvPlayer *sv_duo_player(int index)
{
    if (!sv_run.duo || index == sv_run.active) return &sv_run.player;
    return &sv_run.seats[index].player;
}

int sv_duo_count(void)
{
    return sv_run.duo ? SV_DUO_PLAYERS : 1;
}

bool sv_duo_standing(int index)
{
    if (index < 0 || index >= sv_duo_count()) return false;
    return !sv_duo_player(index)->down;
}

int sv_duo_nearest(Vector2 pos)
{
    int best = -1;
    float best_distance = 0.0f;

    for (int i = 0; i < sv_duo_count(); i++)
    {
        float d;

        if (!sv_duo_standing(i)) continue;
        d = Vector2DistanceSqr(pos, sv_duo_player(i)->pos);
        if (best < 0 || d < best_distance)
        {
            best = i;
            best_distance = d;
        }
    }
    return best;
}

int sv_duo_focus_player(void)
{
    if (!sv_run.duo) return -1;

    // Com um caído, a câmera é de quem está de pé, como no solo
    if (sv_duo_player(0)->down && !sv_duo_player(1)->down) return 1;
    if (sv_duo_player(1)->down && !sv_duo_player(0)->down) return 0;
    return -1;
}

Vector2 sv_duo_focus(void)
{
    int focused;

    if (!sv_run.duo) return sv_run.player.pos;

    focused = sv_duo_focus_player();
    if (focused >= 0) return sv_duo_player(focused)->pos;

    // Os dois de pé (ou os dois caídos, no fim da partida): o meio entre eles. Como um não se afasta
    // do outro mais que SV_DUO_LEASH_X / SV_DUO_LEASH_Y, os dois cabem na tela
    return Vector2Scale(Vector2Add(sv_duo_player(0)->pos, sv_duo_player(1)->pos), 0.5f);
}

// -----------------------------------------------------------------------------
// Cair e levantar
// -----------------------------------------------------------------------------

static const char *fall_banner[SV_DUO_PLAYERS] = {"JOGADOR 1 CAIU", "JOGADOR 2 CAIU"};
static const char *revive_banner[SV_DUO_PLAYERS] = {"JOGADOR 1 VOLTOU", "JOGADOR 2 VOLTOU"};
static const char *out_banner[SV_DUO_PLAYERS] = {"JOGADOR 1 ESTÁ FORA", "JOGADOR 2 ESTÁ FORA"};

void sv_duo_fall(int index)
{
    SvPlayer *p = sv_duo_player(index);

    if (p->down) return;
    p->down = true;
    p->stats.falls++;
    p->hp = 0.0f;
    p->revive = 0.0f;
    p->down_time = sv_ajuste(AJ_DUPLA_ESPERA);
    p->out = false;
    p->moving = false;
    p->walk_time = 0.0f;
    p->slow = p->root = p->invert = 0.0f;
    sv_banner(fall_banner[index], 2.5f);
    sv_sfx(SND_morte);
}

bool sv_duo_all_down(void)
{
    for (int i = 0; i < sv_duo_count(); i++)
    {
        if (sv_duo_standing(i)) return false;
    }
    return true;
}

float sv_duo_revive_progress(int index)
{
    SvPlayer *p;

    if (!sv_run.duo || index < 0 || index >= SV_DUO_PLAYERS) return 0.0f;
    p = sv_duo_player(index);
    return p->down ? Clamp(p->revive / sv_ajuste(AJ_DUPLA_LEVANTAR), 0.0f, 1.0f) : 0.0f;
}

float sv_duo_down_left(int index)
{
    SvPlayer *p;

    if (!sv_run.duo || index < 0 || index >= SV_DUO_PLAYERS) return 0.0f;
    p = sv_duo_player(index);
    return (p->down && !p->out) ? Clamp(p->down_time / sv_ajuste(AJ_DUPLA_ESPERA), 0.0f, 1.0f) : 0.0f;
}

bool sv_duo_out(int index)
{
    if (!sv_run.duo || index < 0 || index >= SV_DUO_PLAYERS) return false;
    return sv_duo_player(index)->out;
}

static void update_revive(float dt)
{
    for (int i = 0; i < SV_DUO_PLAYERS; i++)
    {
        SvPlayer *fallen = sv_duo_player(i);
        SvPlayer *partner = sv_duo_player(1 - i);

        if (!fallen->down || fallen->out) continue;

        // O parceiro precisa estar de pé e ao lado. Se sair de perto, o progresso vai voltando
        // e o relógio de quem caiu volta a correr (com o parceiro ao lado, ele fica parado)
        if (!partner->down && Vector2Distance(fallen->pos, partner->pos) < SV_DUO_REVIVE_RANGE) fallen->revive += dt;
        else
        {
            fallen->revive = fmaxf(0.0f, fallen->revive - dt * 0.5f);
            fallen->down_time -= dt;
            if (fallen->down_time <= 0.0f)
            {
                fallen->down_time = 0.0f;
                fallen->revive = 0.0f;
                fallen->out = true;
                sv_banner(out_banner[i], 2.5f);
                sv_sfx(SND_morte);
                continue;
            }
        }

        if (fallen->revive >= sv_ajuste(AJ_DUPLA_LEVANTAR)) sv_duo_raise(i, 1 - i);
    }
}

// Levantar ao lado (update_revive) e a carta Socorro (sv_game_choose) terminam do mesmo jeito
void sv_duo_raise(int index, int helper)
{
    SvPlayer *fallen, *partner;

    if (!sv_run.duo || index < 0 || index >= SV_DUO_PLAYERS || helper < 0 || helper >= SV_DUO_PLAYERS) return;
    fallen = sv_duo_player(index);
    partner = sv_duo_player(helper);
    if (!fallen->down) return;

    fallen->down = false;
    fallen->out = false;
    fallen->revive = 0.0f;
    fallen->down_time = 0.0f;
    fallen->hp = fallen->max_hp * (sv_ajuste(AJ_DUPLA_VIDA) / 100.0f);
    fallen->invulnerable = SV_DUO_REVIVE_INVULNERABLE;
    fallen->stats.revived++;
    if (partner != fallen) partner->stats.revives_given++;
    sv_spawn_fx(FX_WAVE, fallen->pos, 0.5f, 2.0f);
    sv_banner(revive_banner[index], 2.0f);
    sv_sfx(SND_evolucao);
}

// -----------------------------------------------------------------------------
// Os dois na mesma tela
// -----------------------------------------------------------------------------

// Se um passou do limite, os dois são puxados para o meio só o que passou. Com um caído não há
// limite: a câmera segue quem está de pé (sv_duo_focus) e uma seta na borda da tela mostra quem caiu.
static void keep_together(void)
{
    SvPlayer *a = sv_duo_player(0);
    SvPlayer *b = sv_duo_player(1);
    float dx = b->pos.x - a->pos.x;
    float dy = b->pos.y - a->pos.y;
    float extra_x = fabsf(dx) - SV_DUO_LEASH_X;
    float extra_y = fabsf(dy) - SV_DUO_LEASH_Y;
    float share_a = 0.5f;
    float share_b = 0.5f;

    if (a->down || b->down) return;

    if (extra_x > 0.0f)
    {
        float sign = dx > 0.0f ? 1.0f : -1.0f;

        a->pos.x += sign * extra_x * share_a;
        b->pos.x -= sign * extra_x * share_b;
    }
    if (extra_y > 0.0f)
    {
        float sign = dy > 0.0f ? 1.0f : -1.0f;

        a->pos.y += sign * extra_y * share_a;
        b->pos.y -= sign * extra_y * share_b;
    }

    // O puxão não pode deixar ninguém dentro de um móvel
    if (extra_x > 0.0f || extra_y > 0.0f)
    {
        sv_map_collide(&a->pos, 7.0f, 10.0f);
        sv_map_collide(&b->pos, 7.0f, 10.0f);
    }
}

void sv_duo_update(float dt)
{
    if (!sv_run.duo) return;
    update_revive(dt);
    keep_together();
}

// -----------------------------------------------------------------------------
// MVP e comparação do fim da partida
// -----------------------------------------------------------------------------

float sv_duo_share(float a, float b)
{
    if (a + b <= 0.0f) return 0.5f;
    return a / (a + b);
}

float sv_duo_mvp_score(int index)
{
    const SvPlayerStats *me, *other;
    float damage, kills;

    if (!sv_run.duo || index < 0 || index >= SV_DUO_PLAYERS) return 0.0f;
    me = &sv_duo_player(index)->stats;
    other = &sv_duo_player(1 - index)->stats;
    damage = sv_duo_share(me->damage_dealt, other->damage_dealt);
    kills = sv_duo_share((float)me->kills, (float)other->kills);
    return damage * SV_MVP_DAMAGE_WEIGHT + kills * SV_MVP_KILLS_WEIGHT +
           (float)me->revives_given * SV_MVP_REVIVE_POINTS - (float)me->falls * SV_MVP_FALL_POINTS;
}

int sv_duo_mvp(char *reason, int size)
{
    float a, b;
    int mvp;
    const SvPlayerStats *me, *other;
    char parts[2][48];
    int count = 0;

    if (reason && size > 0) reason[0] = '\0';
    if (!sv_run.duo) return -1;

    a = sv_duo_mvp_score(0);
    b = sv_duo_mvp_score(1);
    if (fabsf(a - b) < SV_MVP_TIE_MARGIN)
    {
        if (reason && size > 0) snprintf(reason, (size_t)size, "pontos muito próximos");
        return -1;
    }
    mvp = a > b ? 0 : 1;
    me = &sv_duo_player(mvp)->stats;
    other = &sv_duo_player(1 - mvp)->stats;

    // Os dois motivos mais fortes, na ordem: dano, abates, levantadas, quedas
    if (me->damage_dealt > other->damage_dealt)
        snprintf(parts[count++], sizeof(parts[0]), "%d%% do dano", (int)(sv_duo_share(me->damage_dealt, other->damage_dealt) * 100.0f + 0.5f));
    if (me->kills > other->kills && count < 2)
        snprintf(parts[count++], sizeof(parts[0]), "%d%% dos abates", (int)(sv_duo_share((float)me->kills, (float)other->kills) * 100.0f + 0.5f));
    if (me->revives_given > 0 && count < 2)
        snprintf(parts[count++], sizeof(parts[0]), "levantou o parceiro %d %s", me->revives_given, me->revives_given == 1 ? "vez" : "vezes");
    if (me->falls < other->falls && count < 2)
        snprintf(parts[count++], sizeof(parts[0]), "%s", me->falls == 0 ? "não caiu nenhuma vez" : "caiu menos vezes");

    if (reason && size > 0)
    {
        if (count == 2) snprintf(reason, (size_t)size, "%s e %s", parts[0], parts[1]);
        else if (count == 1) snprintf(reason, (size_t)size, "%s", parts[0]);
    }
    return mvp;
}
