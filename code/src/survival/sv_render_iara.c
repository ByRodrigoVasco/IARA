#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "raymath.h"
#include "sv_render.h"
#include "sv_assets.h"

/*
 * Desenho da luta "Desligar a IARA" (passo 8b): os terminais, a água da maré, as cópias da fúria, o reflexo da IARA verdadeira e o
 * texto da barra do chefe. Tudo lido pelas consultas de sv_game.h (sv_boss_terminal_info, sv_boss_tide_rects, sv_boss_copy_info...).
 */

#define TERMINAL_DRAW_RADIUS 36.0f   // O mesmo raio de sv_boss.c: o aro mostra onde ficar parado

static const Color CIANO = {70, 210, 220, 255};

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

// O terminal ligado mais perto do jogador (-1 se nenhum está ligado)
static int nearest_connected_terminal(void)
{
    Vector2 player = sv_player_pos();
    float best = 1.0e9f;
    int found = -1;

    if (sv_boss_window_rearm_left() > 0.0f) return -1;   // Passo 31: na recarga os terminais estão travados, nenhum chama
    for (int i = 0; i < sv_boss_terminal_count(); i++)
    {
        Vector2 pos;
        float progress, back_in, d;
        bool connected;

        if (!sv_boss_terminal_info(i, &pos, &progress, &connected, &back_in) || !connected) continue;
        d = Vector2Distance(player, pos);
        if (d < best)
        {
            best = d;
            found = i;
        }
    }
    return found;
}

// O puzzle dos cabos do terminal i: as tomadas em volta, os cabos emaranhados até elas e o cabo que pisca na ponta do terminal
static void draw_puzzle(int i, Vector2 term, float t)
{
    int shown = sv_boss_cable_count(i);
    float pulse = 0.5f + 0.5f * sinf(t * 10.0f);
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
    // Cabos: todos da mesma cor, curvas que se cruzam. O que pisca brilha na ponta do terminal (e só ali; o jogador segue o fio)
    for (int s = 0; s < shown; s++)
    {
        Vector2 a, b, mid, normal;
        float wobble;
        bool blink;
        Vector2 points[4];

        if (!sv_boss_cable_info(i, s, &a, &b, &blink, &wobble)) continue;
        normal = Vector2Normalize((Vector2){-(b.y - a.y), b.x - a.x});
        mid = Vector2Subtract(b, a);
        points[0] = a;
        points[1] = Vector2Add(Vector2Add(a, Vector2Scale(mid, 0.25f)), Vector2Scale(normal, wobble * 70.0f));
        points[2] = Vector2Add(Vector2Add(a, Vector2Scale(mid, 0.75f)), Vector2Scale(normal, -wobble * 55.0f));
        points[3] = b;
        DrawSplineBezierCubic(points, 4, 6.0f, (Color){10, 20, 30, 220});
        DrawSplineBezierCubic(points, 4, 3.5f, (Color){70, 190, 210, 255});
        if (blink)
        {
            // A ponta do cabo escolhido pisca forte: aro, brilho e um trecho claro saindo do terminal
            Vector2 near = {a.x + (points[1].x - a.x) * 0.5f, a.y + (points[1].y - a.y) * 0.5f};

            DrawCircleV(a, 6.0f + 4.0f * pulse, (Color){255, 255, 255, (unsigned char)(90 + 130 * pulse)});
            DrawLineEx(a, near, 4.0f, (Color){255, 255, 255, (unsigned char)(120 + 135 * pulse)});
        }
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
    int nearest = nearest_connected_terminal();
    float t = (float)GetTime();
    float locked = sv_boss_window_rearm_left();   // Passo 31: > 0 na recarga da vulnerabilidade, todos os terminais desligados e sem puzzle

    for (int i = 0; i < count; i++)
    {
        Vector2 pos;
        float progress, back_in, flash = sv_boss_terminal_flash(i);
        bool connected;
        char text[16];

        if (!sv_boss_terminal_info(i, &pos, &progress, &connected, &back_in)) continue;
        if (locked > 0.0f && connected)
        {
            // Travado: sprite apagado (o falso também, sem entregar qual é) e a contagem; sem aro, feixe, cabos nem barra
            DrawEllipse((int)pos.x, (int)pos.y + 22, 22, 7, (Color){0, 0, 0, 90});
            sv_draw(SPR_bp_terminal, 1, pos, 1.0f, 0.0f, false, (Color){200, 200, 215, 255});
            snprintf(text, sizeof(text), "AGUARDE %d s", (int)ceilf(locked));
            sv_text_centered(text, pos.x, pos.y - 56.0f, 15.0f, (Color){190, 200, 255, 255});
            continue;
        }
        if (connected)
        {
            // Aro forte e pulsante (marca onde ficar parado), com um brilho no chão; só os terminais ligados chamam
            float pulse = 0.5f + 0.5f * sinf(t * 5.0f);

            DrawCircleV(pos, TERMINAL_DRAW_RADIUS, (Color){CIANO.r, CIANO.g, CIANO.b, (unsigned char)(22 + 28 * pulse)});
            DrawCircleLinesV(pos, TERMINAL_DRAW_RADIUS, (Color){CIANO.r, CIANO.g, CIANO.b, (unsigned char)(150 + 100 * pulse)});
            DrawCircleLinesV(pos, TERMINAL_DRAW_RADIUS + 3.0f + 4.0f * pulse, (Color){CIANO.r, CIANO.g, CIANO.b, (unsigned char)(70 + 90 * pulse)});
            // O mais perto do jogador ganha um feixe de luz que sobe do chão: dá para achá-lo de longe
            if (i == nearest)
            {
                DrawRectangleGradientV((int)pos.x - 16, (int)pos.y - 300, 32, 300, (Color){CIANO.r, CIANO.g, CIANO.b, 0}, (Color){CIANO.r, CIANO.g, CIANO.b, (unsigned char)(90 + 50 * pulse)});
                DrawRectangleGradientV((int)pos.x - 5, (int)pos.y - 300, 10, 300, (Color){255, 255, 255, 0}, (Color){210, 252, 255, (unsigned char)(120 + 60 * pulse)});
            }
        }
        if (!connected && sv_boss_terminal_fake(i)) continue;   // O falso desligado some e renasce em outro lugar
        DrawEllipse((int)pos.x, (int)pos.y + 22, 22, 7, (Color){0, 0, 0, 90});
        if (sv_boss_terminal_fake(i)) sv_draw(SPR_bp_terminal, 2 + (int)(t * 1.6f) % 2, pos, 0.9f, 0.0f, false, WHITE);   // Rosto da IARA piscando, cabos azuis
        else sv_draw(SPR_bp_terminal, connected ? 0 : 1, pos, 1.0f, 0.0f, false, WHITE);
        draw_puzzle(i, pos, t);
        if (flash > 0.0f) DrawCircleLinesV(pos, TERMINAL_DRAW_RADIUS + 6.0f, (Color){255, 90, 80, (unsigned char)(255.0f * flash / 0.6f)});   // Um golpe interrompeu
        if (connected && progress > 0.0f)
        {
            // Barra de progresso em cima do terminal
            DrawRectangle((int)pos.x - 24, (int)pos.y - 46, 48, 7, (Color){0, 0, 0, 200});
            DrawRectangle((int)pos.x - 22, (int)pos.y - 44, (int)(44.0f * fminf(progress, 1.0f)), 3, (Color){CIANO.r, CIANO.g, CIANO.b, 255});
        }
        else if (!connected)
        {
            snprintf(text, sizeof(text), "%.0f s", back_in);
            sv_text_centered(text, pos.x, pos.y - 56.0f, 15.0f, (Color){255, 140, 130, 255});
        }
    }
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

// Texto da barra do chefe: fase, terminais, fúria, se a IARA está protegida ou travada, o poder imitado e o aviso da água
void sv_draw_iara_bar(float w, float ui, float y)
{
    char text[160];
    int n = 0;
    const char *phase = sv_boss_phase_name();
    bool open = sv_boss_window_open();

    if (sv_boss_phase() <= 0) return;
    n += snprintf(text + n, sizeof(text) - (size_t)n, "FASE %d: %s   TERMINAIS %d/%d", sv_boss_phase(), phase, sv_boss_terminals_down(), sv_boss_terminals_needed());
    if (sv_boss_in_rage()) n += snprintf(text + n, sizeof(text) - (size_t)n, "   FÚRIA");
    sv_text_centered(text, w / 2.0f, y, 20.0f * ui, open ? (Color){120, 240, 150, 255} : (Color){150, 220, 235, 255});

    // O estado do escudo de água, em palavras: protegida (o dano mal pega) ou travada (o dano vale muito)
    if (open) snprintf(text, sizeof(text), "TRAVADA: ATAQUE AGORA!  %.1fs  (RESTAM %.0f%%)", sv_boss_window_left(), sv_boss_window_damage_left());
    else if (sv_boss_window_rearm_left() > 0.0f) snprintf(text, sizeof(text), "PROTEGIDA: VULNERÁVEL DE NOVO EM %d s", (int)ceilf(sv_boss_window_rearm_left()));
    else snprintf(text, sizeof(text), "PROTEGIDA: DESLIGUE OS TERMINAIS");
    sv_text_centered(text, w / 2.0f, y + 24.0f * ui, 20.0f * ui, open ? (Color){255, 226, 110, 255} : (Color){120, 200, 255, 255});

    if (sv_boss_phase() == 2 && sv_boss_copy_weapon() >= 0)
    {
        snprintf(text, sizeof(text), "IMITANDO: %s", sv_weapon_name(sv_boss_copy_weapon()));
        sv_text_centered(text, w / 2.0f, y + 48.0f * ui, 18.0f * ui, (Color){230, 190, 255, 255});
    }
    else if (sv_boss_phase() >= 3 && sv_boss_tide_level() > 0.0f)
    {
        snprintf(text, sizeof(text), "MARÉ %d%%", (int)(sv_boss_tide_level() * 100.0f));
        sv_text_centered(text, w / 2.0f, y + 48.0f * ui, 18.0f * ui, (Color){120, 200, 255, 255});
    }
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

// Setas na borda da tela para os terminais ligados que estão fora de vista. Mesmo traçado da seta do chefe (passo 10): contorno escuro,
// borda clara e miolo ciano pulsando, no mesmo ritmo, só um pouco menores para a do chefe continuar mandando. Usam as mesmas margens
// (sv_offscreen_arrow), então não vão para baixo da barra de XP, e se caem em cima da seta da IARA fora da tela, escorregam pela borda.
void sv_draw_iara_arrows(Camera2D camera)
{
    float ui = sv_ui();
    float w = (float)GetScreenWidth(), h = (float)GetScreenHeight();
    float pulse = 0.5f + 0.5f * sinf((float)GetTime() * 6.0f);
    Vector2 boss_arrow = {0.0f, 0.0f};
    bool boss_off = sv_run.boss.active && sv_offscreen_arrow(camera, sv_run.boss.pos, &boss_arrow, NULL);

    if (sv_boss_phase() <= 0 || sv_boss_window_rearm_left() > 0.0f) return;   // Na recarga (passo 31) os terminais estão travados: sem setas
    for (int i = 0; i < sv_boss_terminal_count(); i++)
    {
        Vector2 pos, arrow;
        float progress, back_in, angle, size;
        bool connected;

        if (!sv_boss_terminal_info(i, &pos, &progress, &connected, &back_in) || !connected) continue;
        if (!sv_offscreen_arrow(camera, pos, &arrow, &angle)) continue;

        // Em cima da seta do chefe (ou do nome dela): desliza ao longo da borda, para o lado de quem tem mais espaço
        if (boss_off && Vector2Distance(arrow, boss_arrow) < 110.0f * ui)
        {
            Vector2 slide = {-sinf(angle), cosf(angle)};
            float side = (arrow.x - w / 2.0f) * slide.x + (arrow.y - h / 2.0f) * slide.y >= 0.0f ? 1.0f : -1.0f;

            arrow = Vector2Add(arrow, Vector2Scale(slide, side * 110.0f * ui));
            arrow.x = Clamp(arrow.x, 70.0f * ui, w - 70.0f * ui);
            arrow.y = Clamp(arrow.y, 120.0f * ui, h - 80.0f * ui);
        }

        size = (22.0f + 3.0f * pulse) * ui;
        {
            Vector2 a = {arrow.x + cosf(angle) * size, arrow.y + sinf(angle) * size};
            Vector2 c = {arrow.x + cosf(angle + 2.5f) * size, arrow.y + sinf(angle + 2.5f) * size};
            Vector2 d = {arrow.x + cosf(angle - 2.5f) * size, arrow.y + sinf(angle - 2.5f) * size};
            Vector2 ea = {arrow.x + cosf(angle) * size * 1.35f, arrow.y + sinf(angle) * size * 1.35f};
            Vector2 ec = {arrow.x + cosf(angle + 2.5f) * size * 1.35f, arrow.y + sinf(angle + 2.5f) * size * 1.35f};
            Vector2 ed = {arrow.x + cosf(angle - 2.5f) * size * 1.35f, arrow.y + sinf(angle - 2.5f) * size * 1.35f};
            Vector2 ia = {arrow.x + cosf(angle) * size * 0.78f, arrow.y + sinf(angle) * size * 0.78f};
            Vector2 ic = {arrow.x + cosf(angle + 2.5f) * size * 0.72f, arrow.y + sinf(angle + 2.5f) * size * 0.72f};
            Vector2 id = {arrow.x + cosf(angle - 2.5f) * size * 0.72f, arrow.y + sinf(angle - 2.5f) * size * 0.72f};

            DrawTriangle(ea, ed, ec, (Color){10, 6, 14, 230});
            DrawTriangle(a, d, c, (Color){235, 250, 252, 255});
            DrawTriangle(ia, id, ic, (Color){CIANO.r, (unsigned char)(CIANO.g + 30 * pulse), (unsigned char)(CIANO.b + 30 * pulse), 255});
        }
    }
}

// A dica do começo da luta: some depois de SV_IARA_HINT_SECONDS, ou quando o primeiro terminal cai. Há terminais falsos: o texto não diz qual
void sv_draw_iara_hint(float w, float h, float ui)
{
    const SvBoss *b = &sv_run.boss;
    float left = SV_IARA_HINT_SECONDS - b->fight;
    unsigned char alpha;
    const char *text = "Entre nos terminais e siga o cabo que pisca para desligar a IARA";

    if (sv_boss_phase() <= 0 || left <= 0.0f || b->cycle > 1 || sv_boss_terminals_down() > 0) return;
    alpha = left > 1.0f ? 255 : (unsigned char)(255.0f * left);
    for (int o = 0; o < 4; o++)
    {
        float dx = (o == 0) ? -1.0f : (o == 1) ? 1.0f : 0.0f, dy = (o == 2) ? -1.0f : (o == 3) ? 1.0f : 0.0f;

        sv_text_centered(text, w / 2.0f + dx * 2.0f, h * 0.36f + dy * 2.0f, 30.0f * ui, (Color){6, 20, 30, alpha});
    }
    sv_text_centered(text, w / 2.0f, h * 0.36f, 30.0f * ui, (Color){150, 235, 245, alpha});
}

// A tela azulada enquanto a Resposta Confiante avisa (o pulso vem de tudo o que está fora das duas zonas) e o clarão quando ele sai
void sv_draw_iara_tint(float w, float h)
{
    float warn = sv_boss_answer_warn(), flash = sv_boss_answer_flash();

    if (warn > 0.0f)
    {
        float fill = 1.0f - warn / SV_IARA_ANSWER_WARN;

        DrawRectangle(0, 0, (int)w, (int)h, (Color){30, 90, 220, (unsigned char)(28 + 44 * fill + 12 * sinf((float)GetTime() * 12.0f))});
    }
    if (flash > 0.0f) DrawRectangle(0, 0, (int)w, (int)h, (Color){150, 210, 255, (unsigned char)(110 * flash)});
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
