#include <math.h>
#include <stdio.h>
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

static void draw_terminals(void)
{
    int count = sv_boss_terminal_count();
    float t = (float)GetTime();

    for (int i = 0; i < count; i++)
    {
        Vector2 pos;
        float progress, back_in, flash = sv_boss_terminal_flash(i);
        bool connected;
        char text[16];

        if (!sv_boss_terminal_info(i, &pos, &progress, &connected, &back_in)) continue;
        // O aro marca onde ficar parado; só os terminais ligados chamam
        if (connected) DrawCircleLinesV(pos, TERMINAL_DRAW_RADIUS, (Color){CIANO.r, CIANO.g, CIANO.b, (unsigned char)(90 + 50 * sinf(t * 4.0f))});
        DrawEllipse((int)pos.x, (int)pos.y + 22, 22, 7, (Color){0, 0, 0, 90});
        sv_draw(SPR_bp_terminal, connected ? 0 : 1, pos, 1.0f, 0.0f, false, WHITE);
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

// Texto da barra do chefe: fase, terminais, janela, fúria, o poder imitado e o aviso da água
void sv_draw_iara_bar(float w, float ui, float y)
{
    char text[160];
    int n = 0;
    const char *phase = sv_boss_phase_name();

    if (sv_boss_phase() <= 0) return;
    n += snprintf(text + n, sizeof(text) - (size_t)n, "FASE %d: %s   TERMINAIS %d/%d", sv_boss_phase(), phase, sv_boss_terminals_down(), sv_boss_terminals_needed());
    if (sv_boss_window_open()) n += snprintf(text + n, sizeof(text) - (size_t)n, "   TRAVADA %.1fs", sv_boss_window_left());
    if (sv_boss_in_rage()) n += snprintf(text + n, sizeof(text) - (size_t)n, "   FÚRIA");
    sv_text_centered(text, w / 2.0f, y, 20.0f * ui, sv_boss_window_open() ? (Color){120, 240, 150, 255} : (Color){150, 220, 235, 255});

    if (sv_boss_phase() == 2 && sv_boss_copy_weapon() >= 0)
    {
        snprintf(text, sizeof(text), "IMITANDO: %s", sv_weapon_name(sv_boss_copy_weapon()));
        sv_text_centered(text, w / 2.0f, y + 24.0f * ui, 18.0f * ui, (Color){230, 190, 255, 255});
    }
    else if (sv_boss_phase() >= 3 && sv_boss_tide_level() > 0.0f)
    {
        snprintf(text, sizeof(text), "MARÉ %d%%", (int)(sv_boss_tide_level() * 100.0f));
        sv_text_centered(text, w / 2.0f, y + 24.0f * ui, 18.0f * ui, (Color){120, 200, 255, 255});
    }
}
