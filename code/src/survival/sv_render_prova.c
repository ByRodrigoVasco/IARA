#include <math.h>
#include <stdio.h>
#include "raymath.h"
#include "sv_render.h"
#include "sv_assets.h"

/*
 * Desenho da prova do Renê (passo 19): as casas coloridas no chão, o quadro com a sequência de cores acima da cadeira e a grade da
 * Tabela-Verdade (agora um evento do mapa inteiro). Tudo lido pelas consultas de sv_game.h (sv_boss_plate_info, sv_boss_chain_color,
 * sv_event_truth_info...). Cada cor tem também um símbolo (círculo, triângulo, quadrado, losango), para quem não distingue as cores.
 */

#define PLATE_WARN_RING 40.0f

static const Color OURO_COR = {255, 220, 110, 255};

// Cor de cada casa (a mesma de bp_casacor, gerada em tools/sprites/gerar_prova.py): vermelho círculo, azul triângulo, amarelo quadrado, verde losango, em neon
static const Color COR_DA_CASA[SV_PROVA_COLORS] = {{255, 32, 84, 255}, {0, 196, 255, 255}, {255, 236, 0, 255}, {56, 255, 40, 255}};

// O símbolo da cor, centrado em c, com raio r e contorno escuro
static void draw_symbol(int color, Vector2 c, float r, Color fill)
{
    Color edge = {10, 8, 16, fill.a};

    switch (color)
    {
    case 0:
        DrawCircleV(c, r + 2.0f, edge);
        DrawCircleV(c, r, fill);
        break;
    case 1:
        DrawTriangle((Vector2){c.x, c.y - r - 3.0f}, (Vector2){c.x - r - 3.0f, c.y + r * 0.8f + 2.0f}, (Vector2){c.x + r + 3.0f, c.y + r * 0.8f + 2.0f}, edge);
        DrawTriangle((Vector2){c.x, c.y - r}, (Vector2){c.x - r, c.y + r * 0.8f}, (Vector2){c.x + r, c.y + r * 0.8f}, fill);
        break;
    case 2:
        DrawRectangleV((Vector2){c.x - r - 2.0f, c.y - r - 2.0f}, (Vector2){2.0f * r + 4.0f, 2.0f * r + 4.0f}, edge);
        DrawRectangleV((Vector2){c.x - r, c.y - r}, (Vector2){2.0f * r, 2.0f * r}, fill);
        break;
    default:
        DrawTriangle((Vector2){c.x, c.y - r - 3.0f}, (Vector2){c.x - r - 3.0f, c.y}, (Vector2){c.x + r + 3.0f, c.y}, edge);
        DrawTriangle((Vector2){c.x - r - 3.0f, c.y}, (Vector2){c.x, c.y + r + 3.0f}, (Vector2){c.x + r + 3.0f, c.y}, edge);
        DrawTriangle((Vector2){c.x, c.y - r}, (Vector2){c.x - r, c.y}, (Vector2){c.x + r, c.y}, fill);
        DrawTriangle((Vector2){c.x - r, c.y}, (Vector2){c.x, c.y + r}, (Vector2){c.x + r, c.y}, fill);
        break;
    }
}

// O miolo claro do símbolo, sem contorno: dá o aspecto de tubo de neon aceso
static void draw_symbol_core(int color, Vector2 c, float r, Color fill)
{
    if (color == 0) DrawCircleV(c, r, fill);
    else if (color == 1) DrawTriangle((Vector2){c.x, c.y - r}, (Vector2){c.x - r, c.y + r * 0.8f}, (Vector2){c.x + r, c.y + r * 0.8f}, fill);
    else if (color == 2) DrawRectangleV((Vector2){c.x - r, c.y - r}, (Vector2){2.0f * r, 2.0f * r}, fill);
    else DrawPoly(c, 4, r, 0.0f, fill);
}

// A grade da Tabela-Verdade: só as casas que a câmera vê. V verde, F vermelha; no aviso aparece pálida, e depois de cada inversão a F ainda não machuca (fica pálida também)
static void draw_truth_table(Camera2D camera)
{
    int phase;
    float warn, flip_in;
    bool grace;
    float half_w, half_h;
    int first_col, last_col, first_row, last_row;

    if (!sv_event_truth_info(&phase, &warn, &flip_in, &grace)) return;
    half_w = (float)GetScreenWidth() / 2.0f / camera.zoom;
    half_h = (float)GetScreenHeight() / 2.0f / camera.zoom;
    first_col = sv_truth_cell_of(camera.target.x - half_w);
    last_col = sv_truth_cell_of(camera.target.x + half_w);
    first_row = sv_truth_cell_of(camera.target.y - half_h);
    last_row = sv_truth_cell_of(camera.target.y + half_h);
    if (first_col < 0) first_col = 0;
    if (first_row < 0) first_row = 0;
    if (last_col > sv_truth_cell_of(SV_WORLD_W)) last_col = sv_truth_cell_of(SV_WORLD_W);
    if (last_row > sv_truth_cell_of(SV_WORLD_H)) last_row = sv_truth_cell_of(SV_WORLD_H);

    for (int r = first_row; r <= last_row; r++)
    {
        for (int c = first_col; c <= last_col; c++)
        {
            bool is_true = sv_truth_cell_true(c, r, phase);
            float x = (float)c * SV_TRUTH_CELL, y = (float)r * SV_TRUTH_CELL;
            unsigned char alpha = is_true ? 70 : 120;
            Color base = is_true ? (Color){70, 190, 110, 255} : (Color){220, 60, 60, 255};
            Color letter = is_true ? (Color){190, 255, 205, 255} : (Color){255, 190, 180, 255};

            if (warn > 0.0f) alpha = 38;
            else if (!is_true && grace) alpha = 60;
            else if (flip_in < 0.5f && ((int)(GetTime() * 12.0) % 2)) alpha = (unsigned char)(alpha + 50);   // A grade está para virar
            DrawRectangleV((Vector2){x + 2.0f, y + 2.0f}, (Vector2){SV_TRUTH_CELL - 4.0f, SV_TRUTH_CELL - 4.0f}, (Color){base.r, base.g, base.b, alpha});
            DrawRectangleLinesEx((Rectangle){x + 2.0f, y + 2.0f, SV_TRUTH_CELL - 4.0f, SV_TRUTH_CELL - 4.0f}, 2.0f, (Color){base.r, base.g, base.b, (unsigned char)(alpha + 60)});
            sv_text_centered(is_true ? "V" : "F", x + SV_TRUTH_CELL / 2.0f, y + SV_TRUTH_CELL / 2.0f - 14.0f, 28.0f, (Color){letter.r, letter.g, letter.b, (unsigned char)(alpha + 90 > 255 ? 255 : alpha + 90)});
        }
    }
}

// As casas coloridas em volta da cadeira: o anel enche enquanto alguém fica parado em cima
static void draw_plates(void)
{
    int count = sv_boss_plate_count();
    float t = (float)GetTime();
    bool locked = sv_boss_window_rearm_left() > 0.0f;

    // Dupla: um fio de ouro liga as duas casas da primeira cor (os dois jogadores precisam estar nelas ao mesmo tempo)
    for (int i = 0; i < count; i++)
    {
        Vector2 a, b2;
        bool pair_a, pair_b;

        if (!sv_boss_plate_info(i, &a, NULL, NULL, NULL, &pair_a) || !pair_a) continue;
        for (int j = i + 1; j < count; j++)
        {
            if (sv_boss_plate_info(j, &b2, NULL, NULL, NULL, &pair_b) && pair_b)
            {
                DrawLineEx(a, b2, 3.0f, (Color){OURO_COR.r, OURO_COR.g, OURO_COR.b, 130});
                sv_text_centered("JUNTOS", (a.x + b2.x) / 2.0f, (a.y + b2.y) / 2.0f - 8.0f, 14.0f, OURO_COR);
            }
        }
    }

    for (int i = 0; i < count; i++)
    {
        Vector2 pos;
        int color, state;
        float hold;
        Color tint = WHITE;

        if (!sv_boss_plate_info(i, &pos, &color, &hold, &state, NULL)) continue;
        if (locked)
        {
            // Passo 31: na recarga da vulnerabilidade as casas ficam apagadas (escuras, sem pulsar, sem anel) e não contam quem pisa
            DrawEllipse((int)pos.x, (int)pos.y + 26, 30, 9, (Color){0, 0, 0, 80});
            sv_draw(SPR_bp_casacor, color, pos, 1.0f, 0.0f, false, (Color){70, 70, 85, 170});
            continue;
        }
        if (state == PLATE_OFF && sinf(t * 3.0f) > 0.0f) tint = (Color){235, 235, 245, 255};
        if (state == PLATE_LIT) tint = (Color){255, 255, 235, 255};
        if (sv_boss_swap_warn() > 0.0f)
        {
            // Prova Final: nos SV_PROVA_SWAP_WARN segundos antes da troca as casas piscam e um aro avisa
            bool on = (int)(t * 14.0f) % 2 == 0;

            tint = (Color){255, 255, 255, on ? 255 : 90};
            DrawCircleLinesV(pos, PLATE_WARN_RING, (Color){255, 150, 90, on ? 220 : 90});
        }
        DrawEllipse((int)pos.x, (int)pos.y + 26, 30, 9, (Color){0, 0, 0, 80});
        sv_draw(SPR_bp_casacor, color, pos, 1.0f, 0.0f, false, tint);
        if (state == PLATE_LIT) DrawRing(pos, 36.0f, 40.0f, 0.0f, 360.0f, 36, OURO_COR);
        if (state == PLATE_WRONG)
        {
            DrawLineEx((Vector2){pos.x - 22.0f, pos.y - 22.0f}, (Vector2){pos.x + 22.0f, pos.y + 22.0f}, 5.0f, (Color){255, 70, 70, 240});
            DrawLineEx((Vector2){pos.x + 22.0f, pos.y - 22.0f}, (Vector2){pos.x - 22.0f, pos.y + 22.0f}, 5.0f, (Color){255, 70, 70, 240});
        }
        if (hold > 0.0f && state == PLATE_OFF) DrawRing(pos, 36.0f, 42.0f, -90.0f, -90.0f + 360.0f * hold, 36, (Color){255, 255, 255, 235});
    }
}

void sv_draw_prova_floor(Camera2D camera)
{
    draw_truth_table(camera);
    if (sv_boss_chain_length() <= 0) return;
    draw_plates();
}

// Neon das casas por cima de tudo (inimigos, poderes e escuro): a moldura acesa na cor da casa e o símbolo dela flutuando logo acima,
// para dar para ler a prova com o chão coberto. Só a borda passa na frente: o meio fica livre para ver quem está em cima.
void sv_draw_prova_neon(Camera2D camera)
{
    int count = sv_boss_plate_count();
    float t = (float)GetTime();
    float warn = sv_boss_swap_warn();

    if (sv_boss_chain_length() <= 0) return;
    BeginMode2D(camera);
    for (int i = 0; i < count && sv_boss_window_rearm_left() <= 0.0f; i++)   // Na recarga as casas ficam apagadas, sem neon
    {
        Vector2 pos, mark;
        int color, state;
        Color neon;
        float pulse, bright;

        if (!sv_boss_plate_info(i, &pos, &color, NULL, &state, NULL)) continue;
        neon = COR_DA_CASA[color];
        pulse = 0.5f + 0.5f * sinf(t * 3.0f + (float)color);
        bright = state == PLATE_LIT ? 1.0f : 0.75f + 0.25f * pulse;
        if (warn > 0.0f && (int)(t * 8.0f) % 2) bright *= 0.35f;   // Vai trocar de lugar: o neon pisca

        // Halo em volta da moldura, somado à imagem como luz
        BeginBlendMode(BLEND_ADDITIVE);
        for (int k = 1; k <= 4; k++)
        {
            float grow = 34.0f + (float)k * 3.0f;

            DrawRectangleLinesEx((Rectangle){pos.x - grow, pos.y - grow, grow * 2.0f, grow * 2.0f}, 3.0f, Fade(neon, bright * 0.34f / (float)k));
        }
        EndBlendMode();
        DrawRectangleLinesEx((Rectangle){pos.x - 35.0f, pos.y - 35.0f, 70.0f, 70.0f}, 3.0f, Fade(neon, bright));
        DrawRectangleLinesEx((Rectangle){pos.x - 33.0f, pos.y - 33.0f, 66.0f, 66.0f}, 1.0f, Fade(WHITE, bright * 0.75f));

        mark = (Vector2){pos.x, pos.y - 52.0f - 2.0f * pulse};
        draw_symbol(color, mark, 9.0f, Fade(neon, fmaxf(bright, 0.5f)));
        draw_symbol_core(color, mark, 4.0f, Fade(WHITE, bright * 0.8f));
    }
    {
        // Com o Renê no alto da tela o quadro desce, para não ficar embaixo do relógio e da barra do chefe
        Vector2 board = {sv_run.boss.pos.x, sv_run.boss.pos.y - 78.0f};
        float hud_bottom = GetScreenToWorld2D((Vector2){0.0f, 200.0f * sv_ui()}, camera).y;

        board.y = fmaxf(board.y, hud_bottom + 46.0f);
        sv_draw_prova_board(board);
    }
    EndMode2D();
}

// O quadro acima da cadeira: a sequência de cores, cada uma com o seu símbolo. A da vez fica marcada; as já pisadas, esmaecidas com um traço de ouro.
void sv_draw_prova_board(Vector2 center)
{
    int length = sv_boss_chain_length();
    float slot_w;
    float qed = sv_boss_qed_flash();
    float wrong = sv_boss_wrong_flash();
    int progress = sv_boss_chain_progress();

    if (length <= 0) return;
    sv_draw(SPR_bp_quadro, 0, center, 1.0f, 0.0f, false, wrong > 0.0f && ((int)(GetTime() * 14.0) % 2) ? (Color){255, 150, 150, 255} : WHITE);
    slot_w = 236.0f / (float)length;
    for (int s = 0; s < length; s++)
    {
        bool done;
        int color = sv_boss_chain_color(s, &done);
        float x = center.x - 118.0f + ((float)s + 0.5f) * slot_w;
        Vector2 at = {x, center.y - 1.0f};
        Color fill;

        if (color < 0) continue;
        fill = COR_DA_CASA[color];
        if (done) fill.a = 110;
        draw_symbol(color, at, 7.0f, fill);
        if (done) DrawLineEx((Vector2){x - 8.0f, center.y + 12.0f}, (Vector2){x + 8.0f, center.y + 12.0f}, 2.0f, OURO_COR);
        else if (s == progress) DrawTriangle((Vector2){x - 5.0f, center.y + 18.0f}, (Vector2){x + 5.0f, center.y + 18.0f}, (Vector2){x, center.y + 11.0f}, WHITE);   // A da vez
    }
    if (sv_boss_window_rearm_left() > 0.0f)
    {
        // Passo 31: a prova está travada até o fim da recarga
        char wait[24];

        snprintf(wait, sizeof(wait), "AGUARDE %d s", (int)ceilf(sv_boss_window_rearm_left()));
        sv_text_centered(wait, center.x, center.y - 36.0f, 14.0f, (Color){255, 190, 120, 255});
    }
    else
    {
        sv_text_centered(sv_boss_in_rage() ? "PROVA FINAL: AS CASAS TROCAM" : "PISE NAS CASAS NESTA ORDEM", center.x, center.y - 36.0f, 12.0f, sv_boss_in_rage() ? (Color){255, 150, 90, 255} : (Color){190, 200, 255, 255});
    }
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
