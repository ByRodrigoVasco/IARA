#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "raymath.h"
#include "sv_render.h"
#include "sv_assets.h"
#include "sv_duo.h"

/*
 * Desenho da luta "Desligar a IARA" (passo 8b): os terminais, a água da maré, as cópias da fúria, o reflexo da IARA verdadeira e o
 * texto da barra do chefe. Tudo lido pelas consultas de sv_game.h (sv_boss_terminal_info, sv_boss_tide_rects, sv_boss_copy_info...).
 */

#define TERMINAL_DRAW_RADIUS 36.0f   // O mesmo raio de sv_boss.c: o aro mostra onde ficar parado

static const Color CIANO = {70, 210, 220, 255};
static const Color VERDE_NEON = {56, 255, 40, 255};      // Terminal de verdade, ligado
static const Color AMARELO_NEON = {255, 226, 40, 255};   // O cabo a seguir e a tomada dele
static const Color ROSA_NEON = {255, 60, 200, 255};      // Terminal falso

static int frame_of(float rate)
{
    return (int)(GetTime() * rate) % 4;
}

// Uma faixa de água: o preenchimento e, na beira da área seca, a crista animada. rotation vira a crista para o lado da água.
static void draw_band(Rectangle r, unsigned char alpha)
{
    if (r.width <= 0.0f || r.height <= 0.0f) return;
    DrawRectangleRec(r, (Color){24, 96, 132, alpha});
    DrawRectangleRec(r, (Color){120, 214, 226, (unsigned char)(18 + 14 * sinf((float)GetTime() * 2.0f))});
}

static void draw_shore(SvAreaRect dry)
{
    int frame = frame_of(4.0f);

    for (float x = dry.x + 32.0f; x < dry.x + dry.w; x += 64.0f)
    {
        sv_draw(SPR_bp_agua, frame, (Vector2){x, dry.y - 14.0f}, 1.0f, 180.0f, false, WHITE);         // Água em cima
        sv_draw(SPR_bp_agua, frame, (Vector2){x, dry.y + dry.h + 14.0f}, 1.0f, 0.0f, false, WHITE);   // Água embaixo
    }
    for (float y = dry.y + 32.0f; y < dry.y + dry.h; y += 64.0f)
    {
        sv_draw(SPR_bp_agua, frame, (Vector2){dry.x - 14.0f, y}, 1.0f, 90.0f, false, WHITE);          // Água à esquerda
        sv_draw(SPR_bp_agua, frame, (Vector2){dry.x + dry.w + 14.0f, y}, 1.0f, -90.0f, false, WHITE); // Água à direita
    }
}

static void draw_tide(void)
{
    SvAreaRect arena, dry;

    if (!sv_boss_tide_rects(&arena, &dry)) return;
    draw_band((Rectangle){arena.x, arena.y, arena.w, dry.y - arena.y}, 120);
    draw_band((Rectangle){arena.x, dry.y + dry.h, arena.w, arena.y + arena.h - (dry.y + dry.h)}, 120);
    draw_band((Rectangle){arena.x, dry.y, dry.x - arena.x, dry.h}, 120);
    draw_band((Rectangle){dry.x + dry.w, dry.y, arena.x + arena.w - (dry.x + dry.w), dry.h}, 120);
    draw_shore(dry);
}

// O traçado do cabo s do terminal i; lit diz se é o que deve ser seguido
static bool cable_points(int i, int s, Vector2 points[4], bool *lit)
{
    Vector2 a, b, mid, normal;
    float wobble;

    if (!sv_boss_cable_info(i, s, &a, &b, lit, &wobble)) return false;
    normal = Vector2Normalize((Vector2){-(b.y - a.y), b.x - a.x});
    mid = Vector2Subtract(b, a);
    points[0] = a;
    points[1] = Vector2Add(Vector2Add(a, Vector2Scale(mid, 0.25f)), Vector2Scale(normal, wobble * 70.0f));
    points[2] = Vector2Add(Vector2Add(a, Vector2Scale(mid, 0.75f)), Vector2Scale(normal, -wobble * 55.0f));
    points[3] = b;
    return true;
}

// O puzzle dos cabos do terminal i: as tomadas em volta e os cabos até elas, apagados. O cabo a seguir é aceso em draw_lit_cable
static void draw_puzzle(int i, Vector2 term)
{
    int shown = sv_boss_cable_count(i);
    float spark = sv_boss_terminal_spark(i), pulled = sv_boss_terminal_pulled(i);

    if (!sv_boss_terminal_engaged(i)) return;
    // Tomadas: um aro no chão que enche enquanto alguém está nela
    for (int j = 0; j < shown; j++)
    {
        Vector2 pos;
        float hold;

        if (!sv_boss_socket_info(i, j, &pos, &hold)) continue;
        DrawCircleV(pos, 26.0f, (Color){20, 60, 80, 120});
        DrawCircleLinesV(pos, 26.0f, (Color){190, 235, 245, 200});
        DrawCircleV(pos, 7.0f, (Color){10, 20, 30, 255});
        DrawRectangle((int)pos.x - 5, (int)pos.y - 2, 3, 4, (Color){200, 210, 215, 255});
        DrawRectangle((int)pos.x + 2, (int)pos.y - 2, 3, 4, (Color){200, 210, 215, 255});
        if (hold > 0.0f) DrawRing(pos, 22.0f, 26.0f, -90.0f, -90.0f + 360.0f * hold, 24, (Color){255, 255, 255, 235});
    }
    for (int s = 0; s < shown; s++)
    {
        Vector2 points[4];
        bool lit;

        if (!cable_points(i, s, points, &lit)) continue;
        DrawSplineBezierCubic(points, 4, 6.0f, (Color){10, 20, 30, 220});
        DrawSplineBezierCubic(points, 4, 3.0f, (Color){70, 130, 150, 255});
    }
    if (pulled > 0.0f) DrawCircleLinesV(term, 40.0f + 40.0f * (1.0f - pulled / 0.5f), (Color){255, 255, 255, (unsigned char)(255.0f * pulled / 0.5f)});
    if (spark > 0.0f)
    {
        for (int j = 0; j < shown; j++)
        {
            Vector2 pos;

            if (!sv_boss_socket_info(i, j, &pos, NULL)) continue;
            DrawLineEx((Vector2){pos.x - 10.0f, pos.y - 10.0f}, (Vector2){pos.x + 10.0f, pos.y + 10.0f}, 3.0f, (Color){255, 220, 90, (unsigned char)(255.0f * spark / 0.6f)});
            DrawLineEx((Vector2){pos.x + 10.0f, pos.y - 10.0f}, (Vector2){pos.x - 10.0f, pos.y + 10.0f}, 3.0f, (Color){255, 220, 90, (unsigned char)(255.0f * spark / 0.6f)});
        }
    }
}

static void draw_terminals(void)
{
    int count = sv_boss_terminal_count();
    float t = (float)GetTime();
    bool locked = sv_boss_window_rearm_left() > 0.0f;   // Passo 31: na recarga da vulnerabilidade todos ficam apagados e sem puzzle

    for (int i = 0; i < count; i++)
    {
        Vector2 pos;
        float progress, back_in, flash = sv_boss_terminal_flash(i);
        bool connected, fake = sv_boss_terminal_fake(i);

        if (!sv_boss_terminal_info(i, &pos, &progress, &connected, &back_in)) continue;
        if (!connected && fake) continue;   // O falso desligado some e renasce em outro lugar
        DrawEllipse((int)pos.x, (int)pos.y + 22, 22, 7, (Color){0, 0, 0, 90});
        if (locked && connected)
        {
            sv_draw(SPR_bp_terminal, 1, pos, 1.0f, 0.0f, false, (Color){200, 200, 215, 255});   // Apagado (o falso também, sem entregar qual é)
            continue;
        }
        if (fake) sv_draw(SPR_bp_terminal, 2 + (int)(t * 1.6f) % 2, pos, 0.9f, 0.0f, false, WHITE);   // Rosto da IARA, cabos azuis
        else sv_draw(SPR_bp_terminal, connected ? 0 : 1, pos, 1.0f, 0.0f, false, WHITE);
        draw_puzzle(i, pos);
        if (flash > 0.0f) DrawCircleLinesV(pos, TERMINAL_DRAW_RADIUS + 6.0f, (Color){255, 90, 80, (unsigned char)(255.0f * flash / 0.6f)});   // Um golpe interrompeu
        if (connected && progress > 0.0f)
        {
            // Barra de progresso em cima do terminal
            DrawRectangle((int)pos.x - 24, (int)pos.y - 46, 48, 7, (Color){0, 0, 0, 200});
            DrawRectangle((int)pos.x - 22, (int)pos.y - 44, (int)(44.0f * fminf(progress, 1.0f)), 3, CIANO);
        }
    }
}

// Um aro de neon no chão: o halo somado à imagem como luz, o tubo e o miolo claro
static void neon_ring(Vector2 c, float r, Color color, float bright)
{
    BeginBlendMode(BLEND_ADDITIVE);
    for (int k = 1; k <= 3; k++) DrawRing(c, r - 2.0f * (float)k, r + 4.0f * (float)k, 0.0f, 360.0f, 40, Fade(color, bright * 0.22f / (float)k));
    EndBlendMode();
    DrawRing(c, r - 1.5f, r + 1.5f, 0.0f, 360.0f, 40, Fade(color, bright));
    DrawRing(c, r - 0.5f, r + 0.5f, 0.0f, 360.0f, 40, Fade(WHITE, bright * 0.7f));
}

// O cabo a seguir, inteiro em amarelo, com uma luz que corre do terminal até a tomada, e a tomada dele acesa
static void draw_lit_cable(int i, float t)
{
    for (int s = 0; s < sv_boss_cable_count(i); s++)
    {
        Vector2 points[4];
        bool lit;

        if (!cable_points(i, s, points, &lit) || !lit) continue;
        BeginBlendMode(BLEND_ADDITIVE);
        DrawSplineBezierCubic(points, 4, 12.0f, Fade(AMARELO_NEON, 0.25f));
        EndBlendMode();
        DrawSplineBezierCubic(points, 4, 4.5f, AMARELO_NEON);
        for (int k = 0; k < 2; k++)
        {
            float along = fmodf(t * 0.8f + (float)k * 0.5f, 1.0f);

            DrawCircleV(GetSplinePointBezierCubic(points[0], points[1], points[2], points[3], along), 4.5f, WHITE);
        }
        neon_ring(points[3], 26.0f, AMARELO_NEON, 1.0f);
        for (int j = 0; j < sv_boss_cable_count(i); j++)
        {
            Vector2 pos;
            float hold;

            if (sv_boss_socket_info(i, j, &pos, &hold) && hold > 0.0f) DrawRing(pos, 20.0f, 28.0f, -90.0f, -90.0f + 360.0f * hold, 32, WHITE);
        }
    }
}

// Resposta Confiante: os dois círculos por cima de tudo, na mesma cor; o certo é inteiro e o falso tem falhas na borda
static void draw_answer_rings(void)
{
    for (int i = 0; i < SV_MAX_HAZARDS; i++)
    {
        const SvHazard *h = &sv_run.hazards[i];

        if (!h->alive || h->warn <= 0.0f) continue;
        if (h->tag == HZT_SAFE) neon_ring(h->pos, h->radius, AMARELO_NEON, 1.0f);
        for (int k = 0; k < 6 && h->tag == HZT_FALSE; k++)
        {
            float a = (float)k * 60.0f;

            DrawRing(h->pos, h->radius - 2.5f, h->radius + 2.5f, a, a + 34.0f, 10, AMARELO_NEON);
        }
    }
}

// Por cima dos inimigos, dos poderes e do escuro: verde no terminal que se deve desligar, rosa com um X no falso, e uma seta curta
// ao lado do jogador apontando para o verde mais perto. Com um puzzle aberto só ele fica aceso, para não disputar a atenção
void sv_draw_iara_neon(Camera2D camera)
{
    int count = sv_boss_terminal_count();
    float t = (float)GetTime();
    float pulse = 0.5f + 0.5f * sinf(t * 3.0f);
    SvBossTip tip = sv_boss_tip(NULL);

    if (count <= 0) return;
    BeginMode2D(camera);
    draw_answer_rings();
    if (sv_boss_window_rearm_left() > 0.0f) count = 0;   // Na recarga os terminais ficam apagados
    for (int i = 0; i < count; i++)
    {
        Vector2 pos;
        bool connected, fake = sv_boss_terminal_fake(i), engaged = sv_boss_terminal_engaged(i);
        float bright = 0.8f + 0.2f * pulse;

        if (!sv_boss_terminal_info(i, &pos, NULL, &connected, NULL) || !connected) continue;
        if (!engaged && (tip == TIP_CABLE || tip == TIP_ATTACK)) bright *= 0.4f;   // Agora o assunto é outro
        if (tip == TIP_ANSWER) bright *= 0.4f;
        if (!engaged) sv_draw(SPR_bp_terminal, fake ? 2 : 0, pos, fake ? 0.9f : 1.0f, 0.0f, false, Fade(WHITE, bright * 0.8f));   // A máquina aparece mesmo no escuro
        neon_ring(pos, TERMINAL_DRAW_RADIUS, fake ? ROSA_NEON : VERDE_NEON, bright);
        if (fake)
        {
            DrawLineEx((Vector2){pos.x - 8.0f, pos.y - 62.0f}, (Vector2){pos.x + 8.0f, pos.y - 46.0f}, 4.0f, Fade(ROSA_NEON, bright));
            DrawLineEx((Vector2){pos.x + 8.0f, pos.y - 62.0f}, (Vector2){pos.x - 8.0f, pos.y - 46.0f}, 4.0f, Fade(ROSA_NEON, bright));
        }
        else if (engaged) { if (tip == TIP_CABLE) draw_lit_cable(i, t); }
        else
        {
            Vector2 tipo = {pos.x, pos.y - 44.0f - 5.0f * pulse};

            DrawRectangleGradientV((int)pos.x - 12, (int)pos.y - 260, 24, 250, Fade(VERDE_NEON, 0.0f), Fade(VERDE_NEON, bright * 0.35f));   // O feixe: dá para achar de longe
            DrawTriangle((Vector2){tipo.x - 15.0f, tipo.y - 19.0f}, (Vector2){tipo.x, tipo.y + 4.0f}, (Vector2){tipo.x + 15.0f, tipo.y - 19.0f}, Fade((Color){8, 20, 8, 255}, bright));
            DrawTriangle((Vector2){tipo.x - 11.0f, tipo.y - 17.0f}, tipo, (Vector2){tipo.x + 11.0f, tipo.y - 17.0f}, Fade(VERDE_NEON, bright));
        }
    }
    for (int k = 0; k < sv_duo_count() && tip == TIP_TERMINAL; k++)
    {
        const SvPlayer *p = sv_duo_player(k);
        int target = p->down ? -1 : sv_boss_guide_terminal(p->pos);
        Vector2 pos, dir, at, side;

        if (target < 0 || !sv_boss_terminal_info(target, &pos, NULL, NULL, NULL) || Vector2Distance(p->pos, pos) < 110.0f) continue;
        dir = Vector2Normalize(Vector2Subtract(pos, p->pos));
        side = (Vector2){-dir.y, dir.x};
        at = Vector2Add(p->pos, Vector2Scale(dir, 50.0f + 4.0f * pulse));
        DrawTriangle(Vector2Add(at, Vector2Scale(dir, 18.0f)), Vector2Subtract(Vector2Subtract(at, Vector2Scale(dir, 4.0f)), Vector2Scale(side, 14.0f)), Vector2Add(Vector2Subtract(at, Vector2Scale(dir, 4.0f)), Vector2Scale(side, 14.0f)), (Color){8, 20, 8, 255});
        DrawTriangle(Vector2Add(at, Vector2Scale(dir, 14.0f)), Vector2Subtract(at, Vector2Scale(side, 10.0f)), Vector2Add(at, Vector2Scale(side, 10.0f)), VERDE_NEON);
    }
    EndMode2D();
}

void sv_draw_iara_floor(void)
{
    if (sv_boss_phase() <= 0) return;
    draw_tide();
    draw_terminals();
}

// O reflexo da IARA verdadeira na água: uma mancha e o sprite espelhado por baixo. As cópias da fúria não têm reflexo
void sv_draw_iara_reflection(Vector2 pos, int frame, bool flip)
{
    if (sv_boss_phase() <= 0 || (!sv_boss_in_water(pos) && sv_boss_copy_count() == 0 && sv_boss_phase() < 3)) return;
    sv_draw(SPR_bp_reflexo, frame_of(5.0f), (Vector2){pos.x, pos.y + 52.0f}, 1.0f, 0.0f, false, (Color){255, 255, 255, 200});
    sv_draw(SPR_bo_iara, frame, (Vector2){pos.x, pos.y + 92.0f}, 1.0f, 180.0f, !flip, (Color){150, 210, 255, 90});
}

// A cópia da fúria: a IARA translúcida e tremida, sem sombra nem reflexo
void sv_draw_iara_clone(int index)
{
    Vector2 pos;
    float t = (float)GetTime();
    unsigned char alpha;

    if (!sv_boss_copy_info(index, &pos)) return;
    alpha = (unsigned char)(150 + 40 * sinf(t * 9.0f + (float)index * 2.0f));
    sv_draw(SPR_bo_iara, frame_of(6.0f), (Vector2){pos.x + sinf(t * 23.0f) * 1.5f, pos.y}, 1.0f, 0.0f, false, (Color){190, 150, 255, alpha});
}

// O escudo de água sobre a barra de vida: protegida, uma película azul que ondula com um escudo no meio; travada, o escudo quebrado em dois
void sv_draw_iara_shield(float x, float y, float w, float h, float ui)
{
    float t = (float)GetTime();
    float cx = x + w / 2.0f, cy = y + h / 2.0f;

    if (sv_boss_phase() <= 0) return;
    if (!sv_boss_window_open())
    {
        DrawRectangle((int)x, (int)y, (int)w, (int)h, (Color){70, 170, 230, 90});
        for (float px = x; px < x + w; px += 5.0f)
        {
            float wave = sinf(t * 3.0f + px * 0.09f) * 1.6f * ui;

            DrawRectangle((int)px, (int)(y + wave), 5, 2, (Color){190, 240, 250, 170});
        }
        DrawPoly((Vector2){cx, cy}, 6, h * 1.25f, 30.0f, (Color){40, 110, 190, 255});
        DrawPoly((Vector2){cx, cy}, 6, h * 0.95f, 30.0f, (Color){120, 200, 255, 255});
        DrawPolyLines((Vector2){cx, cy}, 6, h * 1.25f, 30.0f, (Color){230, 250, 255, 255});
    }
    else
    {
        // Quebrado: duas metades que se afastam, com uma rachadura no meio
        float gap = 5.0f * ui + 2.0f * ui * sinf(t * 14.0f);

        DrawPolyLines((Vector2){cx - gap, cy}, 6, h * 1.25f, 30.0f, (Color){255, 226, 110, 220});
        DrawPolyLines((Vector2){cx + gap, cy}, 6, h * 1.25f, 30.0f, (Color){255, 226, 110, 220});
        DrawLineEx((Vector2){cx - 3.0f * ui, cy - h * 0.9f}, (Vector2){cx + 3.0f * ui, cy - h * 0.2f}, 2.0f, (Color){255, 240, 170, 255});
        DrawLineEx((Vector2){cx + 3.0f * ui, cy - h * 0.2f}, (Vector2){cx - 3.0f * ui, cy + h * 0.9f}, 2.0f, (Color){255, 240, 170, 255});
    }
}

// A tela azulada enquanto a Resposta Confiante avisa (o pulso vem de tudo o que está fora das duas zonas) e o clarão quando ele sai
void sv_draw_iara_tint(float w, float h)
{
    float warn = sv_boss_answer_warn(), flash = sv_boss_answer_flash();

    if (warn > 0.0f)
    {
        float fill = 1.0f - warn / SV_IARA_ANSWER_WARN;

        DrawRectangle(0, 0, (int)w, (int)h, (Color){30, 90, 220, (unsigned char)(24 + 36 * fill)});
    }
    if (flash > 0.0f) DrawRectangle(0, 0, (int)w, (int)h, (Color){150, 210, 255, (unsigned char)(60 * flash)});
}

// A Onda como uma faixa só. As gotas (os projéteis com o tag HZT_WAVE) seguem como a colisão; aqui elas viram trechos contínuos:
// cada trecho é uma faixa esticada de ponta a ponta, com a ponta de espuma na beira do vão e um rosto de vez em quando.
typedef struct
{
    float t, d;   // Posição ao longo da frente da onda e ao longo do movimento
    int key;      // Direção do movimento (0 a 3) e a linha em que ela está: gotas da mesma onda têm o mesmo par
    int line;
    Vector2 dir;
} WaveDrop;

#define WAVE_MAX_DROPS 256

static int wave_drop_order(const void *pa, const void *pb)
{
    const WaveDrop *a = pa, *b = pb;

    if (a->key != b->key) return a->key - b->key;
    if (a->line != b->line) return a->line - b->line;
    return a->t < b->t ? -1 : a->t > b->t ? 1 : 0;
}

static void draw_wave_run(const WaveDrop *first, const WaveDrop *last)
{
    Vector2 dir = first->dir, perp = {-dir.y, dir.x};
    float rotation = atan2f(perp.y, perp.x) * RAD2DEG;
    float t0 = first->t - 13.0f, t1 = last->t + 13.0f;
    float d = first->d, length = t1 - t0;
    int frame = frame_of(7.0f);
    Vector2 middle = Vector2Add(Vector2Scale(dir, d), Vector2Scale(perp, (t0 + t1) / 2.0f));

    sv_draw_stretched(SPR_bp_ondafaixa, frame, middle, length, 44.0f, rotation, WHITE);
    // Pontas de espuma: a de cima espelhada, ficam por dentro da faixa para não esconder a largura do vão
    sv_draw(SPR_bp_ondaponta, frame, Vector2Add(Vector2Scale(dir, d), Vector2Scale(perp, t1 - 12.0f)), 1.0f, rotation, false, WHITE);
    sv_draw(SPR_bp_ondaponta, frame, Vector2Add(Vector2Scale(dir, d), Vector2Scale(perp, t0 + 12.0f)), 1.0f, rotation, true, WHITE);
    // Rostos: num ponto fixo a cada 150 px ao longo da frente (fixos em relação à faixa, não pulam de lugar)
    for (float f = ceilf((t0 + 36.0f) / 150.0f) * 150.0f; f <= t1 - 36.0f; f += 150.0f)
    {
        Vector2 at = Vector2Add(Vector2Scale(dir, d - 2.0f), Vector2Scale(perp, f));

        sv_draw(SPR_bp_ondarosto, frame_of(3.0f) + (int)(f / 150.0f), at, 1.0f, 0.0f, false, (Color){255, 255, 255, 215});
    }
}

void sv_draw_iara_waves(void)
{
    static WaveDrop drops[WAVE_MAX_DROPS];
    int n = 0, start = 0;

    for (int i = 0; i < SV_MAX_HAZARDS && n < WAVE_MAX_DROPS; i++)
    {
        const SvHazard *h = &sv_run.hazards[i];
        Vector2 dir, perp;

        if (!h->alive || h->kind != HZ_PROJ || h->tag != HZT_WAVE || Vector2Length(h->vel) < 1.0f) continue;
        dir = Vector2Normalize(h->vel);
        perp = (Vector2){-dir.y, dir.x};
        drops[n].dir = dir;
        drops[n].d = Vector2DotProduct(h->pos, dir);
        drops[n].t = Vector2DotProduct(h->pos, perp);
        drops[n].key = (dir.x > 0.5f) ? 0 : (dir.x < -0.5f) ? 1 : (dir.y > 0.5f) ? 2 : 3;
        drops[n].line = (int)floorf(drops[n].d / 10.0f);
        n++;
    }
    if (n == 0) return;
    qsort(drops, (size_t)n, sizeof(WaveDrop), wave_drop_order);
    for (int i = 1; i <= n; i++)
    {
        bool cut = i == n || drops[i].key != drops[i - 1].key || drops[i].line != drops[i - 1].line || drops[i].t - drops[i - 1].t > 30.0f;

        if (!cut) continue;
        draw_wave_run(&drops[start], &drops[i - 1]);
        start = i;
    }
}
