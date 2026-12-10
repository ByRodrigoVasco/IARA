#include <math.h>
#include <stdio.h>
#include "raymath.h"
#include "sv_render.h"
#include "sv_assets.h"

/*
 * Desenho da prova do Renê (passo 8a): as casas da Tabela-Verdade e as placas de premissa no chão, e o quadro com a cadeia
 * acima da cadeira dele. Tudo lido pelas consultas de sv_game.h (sv_boss_plate_info, sv_boss_chain_slot, sv_boss_truth_info...).
 */

#define PLATE_WARN_RING 30.0f

static const Color GIZ_COR = {226, 232, 220, 255};
static const Color OURO_COR = {255, 220, 110, 255};

// A grade da Tabela-Verdade: V verde, F vermelha. No aviso aparece pálida, e depois de cada inversão a F ainda não machuca (fica pálida também)
static void draw_truth_table(void)
{
    Vector2 origin;
    int phase;
    float warn, flip_in, grace;

    if (!sv_boss_truth_info(&origin, &phase, &warn, &flip_in, &grace)) return;

    for (int r = 0; r < SV_TRUTH_ROWS; r++)
    {
        for (int c = 0; c < SV_TRUTH_COLS; c++)
        {
            bool is_true = sv_truth_cell_true(c, r, phase);
            Vector2 center = {origin.x + ((float)c + 0.5f) * SV_TRUTH_CELL, origin.y + ((float)r + 0.5f) * SV_TRUTH_CELL};
            unsigned char alpha = 215;
            Color letter = is_true ? (Color){190, 255, 205, 255} : (Color){255, 190, 180, 255};

            if (warn > 0.0f) alpha = 70;
            else if (!is_true && grace > 0.0f) alpha = 110;
            else if (flip_in < 0.5f && ((int)(GetTime() * 12.0) % 2)) alpha = 150;   // A grade está para virar
            sv_draw(SPR_bp_casa, is_true ? 0 : 1, center, 1.0f, 0.0f, false, (Color){255, 255, 255, alpha});
            sv_text_centered(is_true ? "V" : "F", center.x, center.y - 10.0f, 20.0f, (Color){letter.r, letter.g, letter.b, alpha});
        }
    }
}

static void draw_plates(void)
{
    int count = sv_boss_plate_count();
    float t = (float)GetTime();

    // A conjunção da dupla: um fio de giz liga as duas placas da primeira premissa
    for (int i = 0; i < count; i++)
    {
        Vector2 a, b2;
        bool conj_a, conj_b;

        if (!sv_boss_plate_info(i, &a, NULL, 0, NULL, &conj_a) || !conj_a) continue;
        for (int j = i + 1; j < count; j++)
        {
            if (sv_boss_plate_info(j, &b2, NULL, 0, NULL, &conj_b) && conj_b)
            {
                DrawLineEx(a, b2, 2.0f, (Color){OURO_COR.r, OURO_COR.g, OURO_COR.b, 110});
                sv_text_centered("^", (a.x + b2.x) / 2.0f, (a.y + b2.y) / 2.0f - 10.0f, 20.0f, OURO_COR);
            }
        }
    }

    for (int i = 0; i < count; i++)
    {
        Vector2 pos;
        char label[12];
        int state;
        bool conj;
        Color tint = WHITE;
        Color letter = GIZ_COR;

        if (!sv_boss_plate_info(i, &pos, label, (int)sizeof(label), &state, &conj)) continue;
        if (state == PLATE_LIT) letter = (Color){255, 240, 170, 255};
        if (state == PLATE_WRONG) letter = (Color){255, 150, 140, 255};
        if (state == PLATE_OFF && sinf(t * 3.0f) > 0.0f) tint = (Color){235, 235, 245, 255};
        if (sv_boss_swap_warn() > 0.0f)
        {
            // Prova Final: nos 0,8 s antes da troca as placas piscam e um aro avisa
            bool on = (int)(t * 14.0f) % 2 == 0;

            tint = (Color){255, 255, 255, on ? 255 : 90};
            DrawCircleLinesV(pos, PLATE_WARN_RING, (Color){255, 150, 90, on ? 220 : 90});
        }
        DrawEllipse((int)pos.x, (int)pos.y + 20, 24, 8, (Color){0, 0, 0, 90});
        sv_draw(SPR_bp_placa, state, pos, 1.0f, 0.0f, false, tint);
        sv_text_centered(label, pos.x, pos.y - 9.0f, label[2] ? 13.0f : 18.0f, letter);
    }
}

void sv_draw_prova_floor(void)
{
    if (sv_boss_chain_length() <= 0) return;
    draw_truth_table();
    draw_plates();
}

// O quadro acima da cadeira: "P. Se P então Q. Logo, Q." Na Prova Final a cadeia vem embaralhada e o Q.E.D. acende por cima
void sv_draw_prova_board(Vector2 boss_pos)
{
    int length = sv_boss_chain_length();
    Vector2 center = {boss_pos.x, boss_pos.y - 78.0f};
    float slot_w;
    float qed = sv_boss_qed_flash();

    if (length <= 0) return;
    sv_draw(SPR_bp_quadro, 0, center, 1.0f, 0.0f, false, WHITE);
    slot_w = 236.0f / (float)length;
    for (int s = 0; s < length; s++)
    {
        char label[12];
        bool done;
        float x = center.x - 118.0f + ((float)s + 0.5f) * slot_w;

        sv_boss_chain_slot(s, label, (int)sizeof(label), &done);
        sv_text_centered(label, x, center.y - 12.0f, 15.0f, done ? OURO_COR : GIZ_COR);
        if (s + 1 < length) DrawCircleV((Vector2){center.x - 118.0f + ((float)s + 1.0f) * slot_w, center.y + 1.0f}, 1.5f, (Color){GIZ_COR.r, GIZ_COR.g, GIZ_COR.b, 140});
    }
    sv_text_centered(sv_boss_chain_scrambled() ? "A PROVA EMBARALHOU" : "A PROVA", center.x, center.y - 36.0f, 13.0f, sv_boss_chain_scrambled() ? (Color){255, 150, 90, 255} : (Color){190, 200, 255, 255});
    if (qed > 0.0f) sv_text_centered("Q.E.D.", center.x, center.y - 62.0f - (1.6f - qed) * 6.0f, 30.0f, (Color){OURO_COR.r, OURO_COR.g, OURO_COR.b, (unsigned char)(255.0f * fminf(1.0f, qed * 2.0f))});
}

// Escudo de heráldica: o corpo e a ponta. Quebrado, as duas metades se afastam e uma rachadura corta o meio
static void draw_shield(Vector2 c, float size, bool broken, unsigned char alpha)
{
    float half = size / 2.0f, gap = broken ? size * 0.14f : 0.0f;
    Color edge = {10, 8, 16, alpha}, body = broken ? (Color){120, 130, 150, alpha} : (Color){110, 160, 235, alpha}, shine = {200, 225, 255, alpha};

    for (int side = -1; side <= 1; side += 2)
    {
        float dx = (float)side * gap;
        float l = side < 0 ? c.x - half : c.x, r = side < 0 ? c.x : c.x + half;
        float top = c.y - half, mid = c.y + half * 0.1f, tip = c.y + half;

        if (!broken && side > 0) break;   // Inteiro: desenha de uma vez, do canto ao canto
        if (!broken) { l = c.x - half; r = c.x + half; }
        DrawRectangle((int)(l + dx) - 2, (int)top - 2, (int)(r - l) + 4, (int)(mid - top) + 2, edge);
        DrawRectangle((int)(l + dx), (int)top, (int)(r - l), (int)(mid - top), body);
        DrawTriangle((Vector2){l + dx - 2.0f, mid}, (Vector2){broken ? (side < 0 ? c.x - gap : c.x + gap) : c.x, tip + 3.0f}, (Vector2){r + dx + 2.0f, mid}, edge);
        DrawTriangle((Vector2){l + dx, mid}, (Vector2){broken ? (side < 0 ? c.x - gap : c.x + gap) : c.x, tip}, (Vector2){r + dx, mid}, body);
        DrawRectangle((int)(l + dx) + 3, (int)top + 3, (int)((r - l) * 0.25f), (int)(mid - top) - 6, shine);
    }
    if (broken) DrawLineEx((Vector2){c.x - gap, c.y - half}, (Vector2){c.x + gap, c.y + half}, 2.0f, (Color){255, 200, 120, alpha});
}

// Na barra de vida: o traço do piso dos escudos, e no meio um escudo inteiro enquanto o Renê está imune (bater não adianta) ou quebrado com "ATAQUE" na janela
void sv_draw_prova_bar_shield(float bar_x, float bar_y, float bar_w, float bar_h, float ui)
{
    float floor_fraction = sv_boss_hp_floor_fraction();
    float t = (float)GetTime();
    Vector2 center = {bar_x + bar_w / 2.0f, bar_y + bar_h / 2.0f};

    if (sv_boss_chain_length() <= 0) return;
    if (floor_fraction > 0.0f)
    {
        float x = bar_x + bar_w * floor_fraction;

        DrawRectangle((int)x - 1, (int)bar_y - (int)(4.0f * ui), 3, (int)bar_h + (int)(8.0f * ui), (Color){190, 210, 255, 255});
    }
    if (sv_boss_immune())
    {
        draw_shield(center, 30.0f * ui, false, 255);
        sv_text_centered("IMUNE: ACERTE A PROVA", center.x, bar_y + bar_h + 46.0f * ui, 18.0f * ui, (Color){190, 210, 255, 255});
    }
    else if (sv_boss_window_open())
    {
        draw_shield(center, 30.0f * ui, true, 255);
        if ((int)(t * 6.0f) % 2 == 0) sv_text_centered("ATAQUE AGORA!", center.x, bar_y + bar_h + 46.0f * ui, 18.0f * ui, (Color){120, 240, 150, 255});
    }
}

// Um escudo pequeno sobre o Renê enquanto ele está imune
void sv_draw_prova_boss_shield(Vector2 boss_pos)
{
    if (!sv_boss_immune()) return;
    draw_shield((Vector2){boss_pos.x + 30.0f, boss_pos.y - 44.0f}, 22.0f, false, 235);
}
