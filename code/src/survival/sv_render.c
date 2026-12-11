#include <math.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "raymath.h"
#include "characters.h"
#include "fonts.h"
#include "helper.h"
#include "macros.h"
#include "sv_render.h"
#include "sv_light.h"
#include "sv_meta.h"
#include "sv_map.h"
#include "sv_debug.h"
#include "sv_duo.h"
#include "accessibility.h"

static const SvSpriteId boss_sprites[BOSS_COUNT] = {SPR_bo_impressora, SPR_bo_modelo, SPR_bo_diego, SPR_bo_rene, SPR_bo_iara};

#define COLOR_HP (Color){200, 40, 48, 255}
#define COLOR_XP (Color){70, 200, 220, 255}
#define COLOR_BAR_BACK (Color){10, 6, 14, 200}

float sv_ui(void)
{
    return get_ui_scale();
}

// -----------------------------------------------------------------------------
// Texto
// -----------------------------------------------------------------------------

float sv_text_width(const char *text, float size)
{
    return MeasureTextEx(default_game_font, text, size, size / 12.0f).x;
}

void sv_text(const char *text, float x, float y, float size, Color color)
{
    // Sombra escura para o texto ler bem sobre qualquer sala
    DrawTextEx(default_game_font, text, (Vector2){x + size / 14.0f, y + size / 14.0f}, size, size / 12.0f, (Color){0, 0, 0, (unsigned char)(color.a * 0.8f)});
    DrawTextEx(default_game_font, text, (Vector2){x, y}, size, size / 12.0f, color);
}

void sv_text_centered(const char *text, float center_x, float y, float size, Color color)
{
    sv_text(text, center_x - sv_text_width(text, size) / 2.0f, y, size, color);
}

// -----------------------------------------------------------------------------
// Mundo
// -----------------------------------------------------------------------------

static int anim_frame(float t, float rate)
{
    return (int)(t * rate);
}

static void draw_shadow(Vector2 pos, float radius)
{
    DrawEllipse((int)pos.x, (int)(pos.y + 12.0f), radius, radius * 0.4f, (Color){0, 0, 0, 70});
}

static void draw_background(Camera2D camera)
{
    float half_w = GetScreenWidth() / 2.0f / camera.zoom;
    float half_h = GetScreenHeight() / 2.0f / camera.zoom;
    int first_col = (int)((camera.target.x - half_w) / SV_CELL_W);
    int last_col = (int)((camera.target.x + half_w) / SV_CELL_W);
    int first_row = (int)((camera.target.y - half_h) / SV_CELL_H);
    int last_row = (int)((camera.target.y + half_h) / SV_CELL_H);

    if (first_col < 0) first_col = 0;
    if (first_row < 0) first_row = 0;
    if (last_col >= SV_COLS) last_col = SV_COLS - 1;
    if (last_row >= SV_ROWS) last_row = SV_ROWS - 1;

    for (int row = first_row; row <= last_row; row++)
    {
        for (int col = first_col; col <= last_col; col++)
        {
            Vector2 center = {col * SV_CELL_W + SV_CELL_W / 2.0f, row * SV_CELL_H + SV_CELL_H / 2.0f};

            sv_draw((SvSpriteId)sv_area_room(row, col), 0, center, 1.0f, 0.0f, false, WHITE);
        }
    }

    // Borda do mapa
    DrawRectangleLinesEx((Rectangle){0, 0, SV_WORLD_W, SV_WORLD_H}, 6.0f, (Color){120, 10, 18, 255});
}

static void draw_gems(void)
{
    for (int i = 0; i < SV_MAX_GEMS; i++)
    {
        SvGem *g = &sv_run.gems[i];
        SvSpriteId sprite;

        if (!g->alive) continue;
        sprite = g->kind == 0 ? SPR_it_xp : g->kind == 1 ? SPR_it_moeda : g->kind == 2 ? SPR_it_marmita : SPR_it_bau;
        if (g->kind == 0) sv_draw(sprite, 0, g->pos, 0.6f, 0.0f, false, WHITE);
        else sv_draw(sprite, 0, (Vector2){g->pos.x, g->pos.y + sinf(sv_run.time * 4.0f + g->pos.x) * 1.5f}, 0.9f, 0.0f, false, WHITE);
    }
}

static float spark_hash(unsigned n);

// Prompt da IARA: a janela de terminal digita um comando sobre o alvo e, ao dar Enter, solta uma chuva de letras
static const char *prompt_commands[8] = {"> demitir todos", "> sudo matar", "> rm -rf inimigo", "> exit(0);", "> encerrar tudo", "> apagar chamado", "> negar acesso", "> ignorar erro"};

static void draw_prompt_windows(void)
{
    static const char glyphs[] = "01{}<>/?!#;=";

    for (int i = 0; i < SV_MAX_ZONES; i++)
    {
        SvZone *z = &sv_run.zones[i];
        const char *full;
        float wx, wy;
        const float ww = 120.0f, wh = 36.0f;

        if (!z->alive || z->kind != ZK_PROMPT) continue;
        full = prompt_commands[((z->text % 8) + 8) % 8];
        wx = z->pos.x - ww / 2.0f;
        wy = z->pos.y - 84.0f;

        if (z->delay > 0.0f)
        {
            // Digitando: aparece uma letra por vez, com o cursor piscando
            float t = 1.0f - z->delay / SV_PROMPT_TYPING;
            int length = (int)strlen(full);
            int shown = (int)(t * (float)(length + 5));
            char text[24];
            bool blink = ((int)(sv_run.time * 6.0f) % 2) == 0;

            if (shown > length) shown = length;
            memcpy(text, full, (size_t)shown);
            text[shown] = 0;

            for (int k = 0; k < 3; k++) DrawRectangle((int)z->pos.x - 1, (int)(wy + wh + 3.0f + (float)k * 8.0f), 2, 4, (Color){56, 240, 228, 150});
            // Moldura da janela (fx_terminal, gerada por tools/sprites/gerar_prompt.py) com sombra embaixo
            DrawRectangle((int)wx + 2, (int)wy + 2, (int)ww, (int)wh, (Color){0, 0, 0, 90});
            sv_draw(SPR_fx_terminal, 0, (Vector2){wx + ww / 2.0f, wy + wh / 2.0f}, 1.0f, 0.0f, false, WHITE);
            sv_text(text, wx + 6.0f, wy + 15.0f, 11.0f, (Color){120, 255, 240, 255});
            if (blink) DrawRectangle((int)(wx + 7.0f + sv_text_width(text, 11.0f)), (int)wy + 16, 5, 9, (Color){224, 255, 248, 255});
        }
        else
        {
            // Enter: a janela pisca e a resposta sai em letras que se espalham pela área
            float q = 1.0f - z->life / 0.4f;
            unsigned char fade = (unsigned char)(255.0f * (1.0f - q));

            if (q < 0.6f)
            {
                // A janela fica um instante com o comando completo, pisca em branco e some
                unsigned char alpha = (unsigned char)(255.0f * (1.0f - q / 0.6f));

                // No Enter a moldura acende (quadro 1) e depois some junto com o comando
                sv_draw(SPR_fx_terminal, q < 0.15f ? 1 : 0, (Vector2){wx + ww / 2.0f, wy + wh / 2.0f}, 1.0f, 0.0f, false, (Color){255, 255, 255, alpha});
                sv_text(full, wx + 6.0f, wy + 15.0f, 11.0f, (Color){120, 255, 240, alpha});
                if (q < 0.15f) DrawRectangle((int)wx, (int)wy, (int)ww, (int)wh, (Color){255, 255, 255, (unsigned char)(170.0f * (1.0f - q / 0.15f))});
            }
            DrawCircleV(z->pos, z->radius * (0.3f + 0.7f * q), (Color){56, 240, 228, (unsigned char)(fade / 5)});
            DrawCircleLinesV(z->pos, z->radius * (0.3f + 0.7f * q), (Color){160, 255, 245, fade});
            for (int k = 0; k < 18; k++)
            {
                float angle = ((float)k + spark_hash((unsigned)(z->text * 31 + k))) * (PI * 2.0f / 18.0f);
                float distance = z->radius * (0.15f + 0.9f * q) * (0.6f + 0.4f * spark_hash((unsigned)(k * 7 + 3)));
                char glyph[2] = {glyphs[k % (int)(sizeof(glyphs) - 1)], 0};

                sv_text(glyph, z->pos.x + cosf(angle) * distance - 3.0f, z->pos.y + sinf(angle) * distance * 0.8f - 6.0f, 12.0f, k % 3 ? (Color){120, 255, 240, fade} : (Color){255, 255, 255, fade});
            }
        }
    }
}

// Raio do Deploy em Produção. O desenho muda de forma nos primeiros instantes para parecer elétrico e depois some devagar
#define DEPLOY_WARN 0.4f

static float spark_hash(unsigned n)
{
    n ^= n << 13;
    n ^= n >> 17;
    n ^= n << 5;
    n *= 2654435761u;
    return (float)((n >> 8) & 0xFFFF) / 65535.0f;
}

static void draw_bolt_path(Vector2 from, Vector2 to, unsigned seed, float spread, int parts, float width, Color glow, Color core)
{
    Vector2 previous = from;
    Vector2 direction = Vector2Normalize(Vector2Subtract(to, from));
    Vector2 side = {-direction.y, direction.x};

    for (int i = 1; i <= parts; i++)
    {
        float t = (float)i / (float)parts;
        Vector2 point = Vector2Lerp(from, to, t);

        // Os extremos ficam fixos, o meio zigue-zague
        if (i < parts) point = Vector2Add(point, Vector2Scale(side, (spark_hash(seed + (unsigned)i * 977u) - 0.5f) * 2.0f * spread));
        DrawLineEx(previous, point, width * 6.0f, (Color){120, 170, 255, (unsigned char)(glow.a * 0.85f)});
        DrawLineEx(previous, point, width * 3.0f, glow);
        DrawLineEx(previous, point, width, core);
        previous = point;
    }
}

// A palavra do carimbo do Aviso Prévio vai por cima dos inimigos e dos estouros, senão não se lê
static void draw_stamp_words(void)
{
    for (int i = 0; i < SV_MAX_ZONES; i++)
    {
        const SvZone *z = &sv_run.zones[i];
        float t, y;
        unsigned char fade;

        if (!z->alive || z->kind != ZK_AVISO) continue;
        t = 1.0f - z->life / z->max_life;
        fade = (unsigned char)(255.0f * (1.0f - t * t));
        y = z->pos.y - 22.0f - 10.0f * t;
        DrawRectangle((int)z->pos.x - 32, (int)y - 9, 64, 18, (Color){20, 6, 10, (unsigned char)(fade * 4 / 5)});
        DrawRectangleLines((int)z->pos.x - 32, (int)y - 9, 64, 18, (Color){230, 50, 60, fade});
        sv_text_centered("DEMITIDO", z->pos.x, y - 7.0f, 15.0f, (Color){255, 92, 96, fade});
    }
}

static void draw_lightning(void)
{
    for (int i = 0; i < SV_MAX_ZONES; i++)
    {
        SvZone *z = &sv_run.zones[i];
        unsigned base_seed;
        float t, flicker, alpha;
        Vector2 top;

        if (!z->alive || z->kind != ZK_DEPLOY) continue;
        base_seed = (unsigned)(z->pos.x * 31.0f) * 7919u + (unsigned)(z->pos.y * 17.0f);
        top = (Vector2){z->pos.x + (spark_hash(base_seed) - 0.5f) * 90.0f, z->pos.y - 440.0f};

        if (z->delay > 0.0f)
        {
            // Pouco antes de cair, um fio fino pisca no céu e avisa onde vai bater
            if (z->delay < 0.14f && ((int)(sv_run.time * 40.0f) % 2) == 0) draw_bolt_path(top, z->pos, base_seed, 7.0f, 7, 1.0f, (Color){255, 230, 120, 40}, (Color){255, 255, 255, 120});
            continue;
        }

        t = 1.0f - z->life / z->max_life;                     // 0 a 1 durante os 0,45 s do raio
        flicker = fminf(3.0f, floorf(t * 22.0f));             // a forma troca 3 vezes e depois se firma
        alpha = t < 0.25f ? 1.0f : fmaxf(0.0f, 1.0f - (t - 0.25f) / 0.6f);

        if (alpha > 0.0f)
        {
            unsigned seed = base_seed + (unsigned)flicker * 4099u;
            Color glow = {255, 225, 90, (unsigned char)(130.0f * alpha)};
            Color core = {255, 255, 235, (unsigned char)(255.0f * alpha)};
            Vector2 fork_from = Vector2Lerp(top, z->pos, 0.45f + 0.2f * spark_hash(seed + 5u));
            Vector2 fork_to = Vector2Add(fork_from, (Vector2){(spark_hash(seed + 6u) - 0.5f) * 150.0f, 90.0f + 40.0f * spark_hash(seed + 7u)});

            draw_bolt_path(top, z->pos, seed, 26.0f, 11, 4.4f, glow, core);
            draw_bolt_path(fork_from, fork_to, seed + 31u, 12.0f, 4, 2.0f, (Color){255, 225, 90, (unsigned char)(90.0f * alpha)}, (Color){255, 250, 210, (unsigned char)(220.0f * alpha)});
        }

        // Clarão e faíscas no ponto de impacto
        if (t < 0.45f)
        {
            float k = t / 0.45f;
            float reach = z->radius + 16.0f;

            DrawCircleV(z->pos, reach * (0.5f + 0.9f * k), (Color){255, 245, 200, (unsigned char)(230.0f * (1.0f - k))});
            DrawCircleLinesV(z->pos, reach * (0.7f + 0.9f * k), (Color){255, 220, 90, (unsigned char)(240.0f * (1.0f - k))});
            DrawCircleLinesV(z->pos, reach * (0.5f + 1.3f * k), (Color){140, 185, 255, (unsigned char)(200.0f * (1.0f - k))});
            for (int s = 0; s < 8; s++)
            {
                float angle = ((float)s + spark_hash(base_seed + (unsigned)s)) * (PI * 2.0f / 8.0f);
                Vector2 a = Vector2Add(z->pos, (Vector2){cosf(angle) * (6.0f + 16.0f * k), sinf(angle) * (3.0f + 8.0f * k)});
                Vector2 b = Vector2Add(z->pos, (Vector2){cosf(angle) * (12.0f + 30.0f * k), sinf(angle) * (6.0f + 15.0f * k)});

                DrawLineEx(a, b, 1.6f, (Color){255, 240, 160, (unsigned char)(255.0f * (1.0f - k))});
            }
        }
    }
}


// Mapa de Calor (Prof. Baudel): quadradinhos coloridos como num teste de usabilidade,
// azul na borda e vermelho no centro, tremendo de leve; aparece e some suavemente
static Color heat_color(float heat)
{
    static const Color ramp[5] = {{40, 70, 220, 255}, {40, 200, 230, 255}, {70, 210, 90, 255}, {245, 220, 60, 255}, {235, 45, 40, 255}};
    float x = heat * 4.0f;
    int k = (int)x;

    if (k >= 4) return ramp[4];
    if (k < 0) return ramp[0];
    float t = x - (float)k;
    return (Color){(unsigned char)(ramp[k].r + (ramp[k + 1].r - ramp[k].r) * t), (unsigned char)(ramp[k].g + (ramp[k + 1].g - ramp[k].g) * t),
                   (unsigned char)(ramp[k].b + (ramp[k + 1].b - ramp[k].b) * t), 255};
}

static void draw_heatmap(const SvZone *z, float strength)
{
    const float cell = 6.0f, fade = 0.35f;
    float age = z->max_life - z->life;
    float alpha = fminf(1.0f, fminf(age / fade, z->life / fade));
    float t = sv_run.time;
    float x0 = floorf((z->pos.x - z->radius) / cell) * cell, y0 = floorf((z->pos.y - z->radius) / cell) * cell;

    if (alpha <= 0.0f) return;
    for (float y = y0; y <= z->pos.y + z->radius; y += cell)
    {
        for (float x = x0; x <= z->pos.x + z->radius; x += cell)
        {
            float d = Vector2Distance((Vector2){x + cell / 2.0f, y + cell / 2.0f}, z->pos) / z->radius;
            float wobble, heat;
            Color c;

            if (d > 1.0f) continue;
            wobble = 0.14f * sinf(x * 0.11f + t * 2.3f) * cosf(y * 0.09f - t * 1.7f);
            heat = 1.0f - d * 0.95f + wobble + 0.06f * sinf(t * 5.0f);
            if (heat < 0.0f) heat = 0.0f;
            if (heat > 1.0f) heat = 1.0f;
            c = heat_color(heat);
            c.a = (unsigned char)(130.0f * strength * alpha * fminf(1.0f, (1.0f - d) * 5.0f));
            DrawRectangle((int)x, (int)y, (int)cell, (int)cell, c);
        }
    }
}

// Passo 33b: o rastro do Marca-texto (antes Corretivo) é uma faixa contínua de tom sutil, com 80% de opacidade. Para a faixa não escurecer onde
// dois trechos se cruzam, todos os trechos são desenhados opacos numa camada própria (do tamanho da tela, na mesma câmera) e só a camada
// inteira leva a transparência. A borda é um tom mais escuro do mesmo amarelo; não há fio de brilho.
#define MARCA_ALPHA 204   // 80% de opacidade, aplicado na camada inteira
static const Color MARCA_BORDA = {150, 146, 62, 255};
static const Color MARCA_CORPO = {205, 200, 100, 255};
static RenderTexture2D marca_layer = {0};
static int marca_w = 0, marca_h = 0;
static bool marca_ativa = false;   // Há trecho vivo neste quadro (a camada foi pintada)

static void prepare_marca_layer(Camera2D camera)
{
    int w = GetScreenWidth(), h = GetScreenHeight();
    bool any = false;

    for (int i = 0; i < SV_MAX_ZONES && !any; i++) any = sv_run.zones[i].alive && sv_run.zones[i].kind == ZK_CORRETIVO;
    marca_ativa = any;
    if (!any || w <= 0 || h <= 0) { marca_ativa = false; return; }
    if (!marca_layer.id || w != marca_w || h != marca_h)
    {
        if (marca_layer.id) UnloadRenderTexture(marca_layer);
        marca_layer = LoadRenderTexture(w, h);
        SetTextureFilter(marca_layer.texture, TEXTURE_FILTER_POINT);
        marca_w = w;
        marca_h = h;
    }
    BeginTextureMode(marca_layer);
    ClearBackground(BLANK);
    BeginMode2D(camera);
    for (int pass = 0; pass < 2; pass++)   // Primeiro a borda (um pouco maior), depois o corpo por cima, os dois opacos
    {
        for (int i = 0; i < SV_MAX_ZONES; i++)
        {
            const SvZone *z = &sv_run.zones[i];
            float born, fade, r;

            if (!z->alive || z->kind != ZK_CORRETIVO) continue;
            born = fminf(1.0f, (z->max_life - z->life) / 0.15f);   // O trecho novo nasce engordando
            fade = fminf(1.0f, z->life / 0.8f);                    // E as pontas mais velhas afinam até sumir (sem mexer na opacidade)
            r = z->radius * (0.55f + 0.45f * born) * (0.35f + 0.65f * fade);
            if (pass == 0) r += 2.0f;
            DrawLineEx(z->from, z->pos, r * 2.0f, pass == 0 ? MARCA_BORDA : MARCA_CORPO);
            DrawCircleV(z->from, r, pass == 0 ? MARCA_BORDA : MARCA_CORPO);
            DrawCircleV(z->pos, r, pass == 0 ? MARCA_BORDA : MARCA_CORPO);
        }
    }
    EndMode2D();
    EndTextureMode();
}

void sv_render_unload(void)
{
    if (marca_layer.id) UnloadRenderTexture(marca_layer);
    marca_layer = (RenderTexture2D){0};
    marca_w = marca_h = 0;
    marca_ativa = false;
}

// Dentro da câmera do mundo: a camada pintada em prepare_marca_layer, no retângulo que a tela cobre
static void draw_corretivo_trail(Camera2D camera)
{
    Vector2 topo;

    if (!marca_ativa || !marca_layer.id) return;
    topo = GetScreenToWorld2D((Vector2){0.0f, 0.0f}, camera);
    DrawTexturePro(marca_layer.texture, (Rectangle){0, 0, (float)marca_w, -(float)marca_h}, (Rectangle){topo.x, topo.y, marca_w / camera.zoom, marca_h / camera.zoom},
                   (Vector2){0, 0}, 0.0f, (Color){255, 255, 255, MARCA_ALPHA});
}

static void draw_zones(Camera2D camera)
{
    draw_corretivo_trail(camera);
    for (int i = 0; i < SV_MAX_ZONES; i++)
    {
        SvZone *z = &sv_run.zones[i];
        float progress;

        if (!z->alive) continue;

        if (z->shape == ZONE_RECT)
        {
            float length = z->length;
            float angle = z->angle * DEG2RAD;
            Vector2 center = Vector2Add(z->pos, (Vector2){cosf(angle) * length / 2.0f, sinf(angle) * length / 2.0f});

            progress = 1.0f - z->life / z->max_life;
            if (z->kind == ZK_FIBRA) sv_draw_stretched(SPR_fx_fibra, (int)(progress * 4.0f), center, length, z->radius * 2.0f + 10.0f, z->angle, WHITE);
            continue;
        }

        if (z->kind == ZK_CALOR)
        {
            draw_heatmap(z, 1.0f);
            continue;
        }

        if (z->kind == ZK_CORRETIVO) continue;   // Passo 33: o rastro é desenhado todo de uma vez, em draw_corretivo_trail

        if (z->kind == ZK_AVISO)
        {
            // O carimbo: o anel vermelho se abre, os pedaços de papel voam e a palavra fica um instante
            float t = 1.0f - z->life / z->max_life;
            float open = 1.0f - (1.0f - t) * (1.0f - t);
            unsigned char fade = (unsigned char)(255.0f * (1.0f - t * t));

            DrawCircleV(z->pos, z->radius * open, (Color){200, 28, 40, (unsigned char)(fade / 5)});
            DrawRing(z->pos, fmaxf(0.0f, z->radius * open - 3.0f), z->radius * open, 0.0f, 360.0f, 40, (Color){230, 50, 60, fade});
            for (int k = 0; k < 10; k++)
            {
                float a = (float)k * 0.628f + z->pos.x * 0.07f;
                float d = z->radius * (0.35f + 0.75f * open) * (k % 2 ? 1.0f : 0.72f);
                Vector2 bit = {z->pos.x + cosf(a) * d, z->pos.y + sinf(a) * d};

                DrawRectanglePro((Rectangle){bit.x, bit.y, 5.0f, 4.0f}, (Vector2){2.5f, 2.0f}, t * 540.0f + (float)k * 36.0f, (Color){240, 242, 236, fade});
            }
            continue;
        }

        if (z->kind == ZK_NEGACAO)
        {
            // Negação: o ¬ cai (com o círculo de aviso no chão) e, no impacto, carimba o chão e solta um anel
            if (z->delay > 0.0f)
            {
                float t = z->delay / 0.5f;

                DrawCircleV(z->pos, z->radius, (Color){170, 120, 255, 22});
                DrawCircleLinesV(z->pos, z->radius, (Color){190, 150, 255, 150});
                sv_draw(SPR_fx_negacao, 0, (Vector2){z->pos.x, z->pos.y - t * 110.0f}, 1.5f, 0.0f, false, WHITE);
            }
            else
            {
                float t = 1.0f - z->life / 0.45f;
                unsigned char fade = (unsigned char)(255.0f * (1.0f - t));

                DrawCircleV(z->pos, z->radius * (0.4f + 0.6f * t), (Color){170, 120, 255, (unsigned char)(fade / 4)});
                DrawCircleLinesV(z->pos, z->radius * (0.4f + 0.6f * t), (Color){220, 200, 255, fade});
                sv_draw(SPR_fx_negacao, 1, z->pos, 1.5f + 0.4f * t, 0.0f, false, (Color){255, 255, 255, fade});
            }
            continue;
        }

        if (z->kind == ZK_CANECA)
        {
            if (z->delay > 0.0f)
            {
                float t = z->delay / 0.5f;

                DrawCircleLinesV(z->pos, z->radius, (Color){255, 200, 120, 120});
                sv_draw(SPR_fx_caneca, t > 0.5f ? 0 : 1, (Vector2){z->pos.x, z->pos.y - t * 90.0f}, 1.0f, 0.0f, false, WHITE);
            }
            else
            {
                // Respingo de café: a poça cresce no impacto e depois espirra para os lados. O desenho tem 38 px de largura
                float t = 1.0f - z->life / 0.35f;
                float scale = z->radius * 2.0f / 38.0f;
                Color tint = WHITE;

                if (t > 0.6f) tint.a = (unsigned char)(255.0f * (1.0f - (t - 0.6f) / 0.4f));
                sv_draw(SPR_fx_caneca, t < 0.35f ? 2 : 3, z->pos, scale, 0.0f, false, tint);
            }
        }
        else if (z->kind == ZK_PROMPT)
        {
            // No chão: o anel mostra até onde a onda do comando vai. A janela e as letras são desenhadas por cima, em draw_prompt_windows
            if (z->delay > 0.0f)
            {
                float pulse = 0.5f + 0.5f * sinf(sv_run.time * 18.0f);

                DrawCircleV(z->pos, z->radius, (Color){56, 240, 228, 18});
                DrawCircleLinesV(z->pos, z->radius, (Color){56, 240, 228, (unsigned char)(70 + 80 * pulse)});
            }
        }
        else if (z->kind == ZK_VERA)
        {
            // Onda de "falso": o anel abre a partir de quem foi atingido e some
            if (z->delay <= 0.0f)
            {
                float t = 1.0f - z->life / 0.3f;
                float radius = z->radius * (0.35f + 0.65f * t);
                unsigned char fade = (unsigned char)(255.0f * (1.0f - t));

                DrawCircleV(z->pos, radius, (Color){90, 210, 255, (unsigned char)(fade / 6)});
                DrawCircleLinesV(z->pos, radius, (Color){170, 240, 255, fade});
                DrawCircleLinesV(z->pos, radius * 0.82f, (Color){90, 210, 255, (unsigned char)(fade / 2)});
            }
        }
        else if (z->kind == ZK_DEPLOY)
        {
            // No chão: a marca que carrega antes do raio e a queimadura que fica depois. O raio em si é desenhado por cima, em draw_lightning
            if (z->delay > 0.0f)
            {
                float charge = 1.0f - z->delay / DEPLOY_WARN;
                float pulse = 0.5f + 0.5f * sinf(sv_run.time * 24.0f);

                DrawCircleV(z->pos, z->radius, (Color){255, 220, 70, (unsigned char)(18 + 40 * charge)});
                DrawCircleLinesV(z->pos, z->radius, (Color){255, 230, 90, (unsigned char)(110 + 100 * pulse)});
                DrawCircleLinesV(z->pos, z->radius * (1.0f - 0.85f * charge), (Color){255, 255, 230, (unsigned char)(80 + 120 * charge)});
            }
            else
            {
                float t = 1.0f - z->life / z->max_life;
                unsigned char fade = (unsigned char)(200.0f * (1.0f - t));

                DrawEllipse((int)z->pos.x, (int)z->pos.y + 2, z->radius * 0.9f, z->radius * 0.45f, (Color){18, 10, 2, fade});
                DrawEllipse((int)z->pos.x, (int)z->pos.y + 2, z->radius * 0.5f, z->radius * 0.25f, (Color){255, 190, 50, (unsigned char)(fade / 2)});
                sv_draw(SPR_fx_deploy, 3, z->pos, 1.0f, 0.0f, false, (Color){255, 255, 255, fade});
            }
        }
    }
}

static void draw_enemy(SvEnemy *e)
{
    {
        Color tint = WHITE;
        int frame;
        float scale = e->type == EN_AUDITOR ? 1.0f + 0.02f * (float)(e->chips < 30 ? e->chips : 30) : 1.0f;   // O Auditor cresce a cada chip

        if (e->hurt_flash > 0.0f) tint = (Color){255, 140, 140, 255};
        else if (e->confused > 0.0f) tint = (Color){190, 150, 255, 255};

        frame = e->facing * 4 + anim_frame(e->anim, 6.0f) % 4;
        draw_shadow(e->pos, 9.0f * scale);
        if (e->type == EN_CRACHA) tint.a = 190; // atravessa objetos
        if (e->type == EN_CHAMADO && e->tier > 0) sv_draw_chamado_tier(e->tier, frame, e->pos, scale, e->facing == 1 && e->flip, tint);   // Passo 34b: cabeçalho tingido de leve (só o Chamado forte)
        else sv_draw(sv_enemy_sprite(e->type), frame, e->pos, scale, 0.0f, e->facing == 1 && e->flip, tint);

        // Eco: o círculo fecha em volta dele durante o aviso, e a linha mostra para onde o puxão vai
        if (e->type == EN_ECO && e->warn > 0.0f)
        {
            float t = 1.0f - e->warn / SV_ECO_WARNING;
            Vector2 aim = sv_duo_player(sv_duo_nearest(e->pos) >= 0 ? sv_duo_nearest(e->pos) : 0)->pos;
            Vector2 to = Vector2Subtract(aim, e->pos);
            float length = Vector2Length(to);

            DrawCircleLines((int)e->pos.x, (int)e->pos.y, 70.0f - 52.0f * t, (Color){230, 100, 255, (unsigned char)(120 + 120 * t)});
            DrawCircleLines((int)e->pos.x, (int)e->pos.y, 14.0f + 8.0f * t, (Color){230, 100, 255, 230});
            if (length > 1.0f) DrawLineEx(e->pos, Vector2Add(e->pos, Vector2Scale(to, fminf(1.0f, SV_ECO_PULL / length))), 2.0f, (Color){230, 100, 255, (unsigned char)(80 + 120 * t)});
        }

        // Afogado (passo 35): nos últimos 0,8 s antes do cuspe o anel fecha em volta dele e a linha mostra para onde vai o tiro
        if (e->type == EN_AFOGADO)
        {
            int near = sv_duo_nearest(e->pos) >= 0 ? sv_duo_nearest(e->pos) : 0;
            Vector2 aim = sv_duo_player(near)->pos;
            float t = Vector2Distance(aim, e->pos) < SV_AFOGADO_SHOT_RANGE ? sv_afogado_warn_progress(e->timer) : 0.0f;

            if (t > 0.0f)
            {
                Vector2 to = Vector2Subtract(aim, e->pos);
                float length = Vector2Length(to);

                DrawCircleLines((int)e->pos.x, (int)e->pos.y, 34.0f - 22.0f * t, (Color){90, 220, 255, (unsigned char)(120 + 120 * t)});
                DrawCircleLines((int)e->pos.x, (int)e->pos.y, 13.0f, (Color){90, 220, 255, 230});
                if (length > 1.0f) DrawLineEx(e->pos, Vector2Add(e->pos, Vector2Scale(to, fminf(1.0f, 60.0f / length))), 2.0f, (Color){90, 220, 255, (unsigned char)(90 + 140 * t)});
            }
        }

        // Negado (confuso): um ¬ pequeno em cima da cabeça
        if (e->confused > 0.0f)
        {
            int x = (int)e->pos.x - 4, y = (int)e->pos.y - 24 + (int)(sinf(e->timer * 6.0f) * 1.5f);

            DrawRectangle(x - 1, y - 1, 10, 4, (Color){20, 10, 30, 220});
            DrawRectangle(x + 6, y - 1, 3, 6, (Color){20, 10, 30, 220});
            DrawRectangle(x, y, 8, 2, (Color){210, 180, 255, 255});
            DrawRectangle(x + 6, y, 2, 4, (Color){210, 180, 255, 255});
        }
    }
}

// Dupla: cor de cada jogador (marcador sobre a cabeça e no HUD)
static const Color duo_colors[SV_DUO_PLAYERS] = {{255, 90, 100, 255}, {90, 170, 255, 255}};

Color sv_duo_color(int index)
{
    return duo_colors[(index == 1) ? 1 : 0];
}

// Dupla: quem caiu fica deitado e cinza, com o anel de quanto falta para levantar
static void draw_fallen_player(SvPlayer *p, int index)
{
    float progress = sv_duo_revive_progress(index);
    float left = sv_duo_down_left(index);
    bool out = sv_duo_out(index);
    char label[8];

    // Quem está fora fica mais apagado e sem anel: não dá mais para levantar
    draw_shadow(p->pos, 12.0f);
    sv_draw_player(p->direction, 0, p->pos, 1.0f, out ? (Color){70, 66, 80, 150} : (Color){110, 105, 120, 220});
    if (!out)
    {
        // Tempo que ainda resta: barra que encolhe acima da cabeça, do verde ao vermelho, piscando no fim
        Color time_color = left > 0.5f ? (Color){120, 230, 160, 255} : left > 0.2f ? (Color){240, 200, 80, 255} : (Color){235, 80, 80, 255};

        DrawCircleLinesV(p->pos, 20.0f, (Color){duo_colors[index].r, duo_colors[index].g, duo_colors[index].b, 120});
        if (progress > 0.0f) DrawRing(p->pos, 18.0f, 22.0f, -90.0f, -90.0f + 360.0f * progress, 32, (Color){120, 230, 160, 255});
        DrawRectangleRec((Rectangle){p->pos.x - 17.0f, p->pos.y - 29.0f, 34.0f, 5.0f}, (Color){20, 18, 26, 200});
        // No fim pisca 2 vezes por segundo: abaixo do limite de 3 piscadas por segundo (WCAG 2.3.1)
        if (left > 0.2f || ((int)(sv_run.time * 4.0f) % 2)) DrawRectangleRec((Rectangle){p->pos.x - 16.0f, p->pos.y - 28.0f, 32.0f * left, 3.0f}, time_color);
    }
    snprintf(label, sizeof(label), "J%d", index + 1);
    sv_text_centered(label, p->pos.x, p->pos.y - 40.0f, 12.0f, duo_colors[index]);
    sv_text_centered(out ? "FORA" : progress > 0.0f ? "LEVANTANDO" : "FIQUE AO LADO", p->pos.x, p->pos.y + 18.0f, 9.0f, (Color){230, 230, 235, 230});
}

// Dupla: marcador J1 / J2 sobre a cabeça, para cada um achar o seu personagem
static void draw_duo_marker(SvPlayer *p, int index)
{
    Vector2 tip = {p->pos.x, p->pos.y - 24.0f};
    char label[8];

    DrawTriangle((Vector2){tip.x - 4.0f, tip.y - 6.0f}, tip, (Vector2){tip.x + 4.0f, tip.y - 6.0f}, duo_colors[index]);
    snprintf(label, sizeof(label), "J%d", index + 1);
    sv_text_centered(label, tip.x, tip.y - 20.0f, 11.0f, duo_colors[index]);
}

static void draw_player(void)
{
    SvPlayer *p = &sv_run.player;
    Color tint = WHITE;
    int frame = p->walk_time > 0.0f ? get_walk_frame(p->walk_time) : 0;

    if (sv_run.duo)
    {
        sv_use_player_slot(sv_run.active);
        if (p->down)
        {
            draw_fallen_player(p, sv_run.active);
            sv_use_player_slot(0);
            return;
        }
    }

    if (p->hurt_flash > 0.0f) tint = (Color){255, 120, 120, 255};
    else if (p->invulnerable > 0.0f && ((int)(sv_run.time * 20.0f) % 2)) tint = (Color){255, 255, 255, 120};
    if (p->root > 0.0f) tint = (Color){150, 150, 255, 255};

    // Auras e satélites ficam atrás da Estagiária
    for (int i = 0; i < p->weapon_count; i++)
    {
        SvWeapon *w = &p->weapons[i];

        if (w->id == W_NAOPERTURBE)
        {
            float radius = sv_weapon_stat(W_NAOPERTURBE, WSTAT_AREA, w->level) * p->area_mult;

            sv_draw(SPR_fx_naoperturbe, anim_frame(sv_run.time, 8.0f) % 4, p->pos, radius * 2.0f / 64.0f, 0.0f, false, (Color){255, 255, 255, 110});
        }
    }

    draw_shadow(p->pos, 10.0f);
    sv_draw_player(p->direction, frame, p->pos, 1.0f, tint);

    // Vera Fischer: o anel mostra que ela está armada e o próximo golpe será anulado; o aviso aparece quando acontece
    for (int i = 0; i < p->weapon_count; i++)
    {
        if (p->weapons[i].id == W_VERA && p->weapons[i].cooldown <= 0.0f) DrawCircleLinesV(p->pos, 16.0f + sinf(sv_run.time * 5.0f), (Color){120, 230, 255, 170});
    }
    // Feedback Imediato (Baudel): anel fino quando está pronto, e um anel que abre com o texto quando dispara
    if (p->feedback_every > 0.0f && p->feedback_timer <= 0.0f) DrawCircleLinesV(p->pos, 18.0f + sinf(sv_run.time * 4.0f), (Color){255, 200, 90, 150});
    if (p->feedback_flash > 0.0f)
    {
        float t = 1.0f - p->feedback_flash / 0.9f;

        DrawCircleLinesV(p->pos, 20.0f + 70.0f * fminf(1.0f, t * 3.0f), (Color){255, 210, 100, (unsigned char)(220.0f * fmaxf(0.0f, 1.0f - t * 2.5f))});
        sv_text_centered("feedback!", p->pos.x, p->pos.y - 46.0f - t * 14.0f, 13.0f, (Color){255, 220, 120, (unsigned char)(255.0f * fminf(1.0f, p->feedback_flash * 2.5f))});
    }
    if (p->pure_flash > 0.0f) sv_text_centered("sem efeito colateral", p->pos.x, p->pos.y - 46.0f - (0.9f - p->pure_flash) * 14.0f, 13.0f, (Color){150, 245, 180, (unsigned char)(255.0f * fminf(1.0f, p->pure_flash * 2.5f))});
    if (p->negate_flash > 0.0f) sv_text_centered("V -> F = F", p->pos.x, p->pos.y - 46.0f - (0.9f - p->negate_flash) * 14.0f, 13.0f, (Color){160, 240, 255, (unsigned char)(255.0f * fminf(1.0f, p->negate_flash * 2.5f))});

    for (int i = 0; i < p->weapon_count; i++)
    {
        SvWeapon *w = &p->weapons[i];

        if (w->id == W_POSTITS)
        {
            float radius = sv_weapon_stat(W_POSTITS, WSTAT_AREA, w->level) * p->area_mult;

            sv_draw(SPR_fx_postits, anim_frame(sv_run.time, 6.0f) % 4, p->pos, radius / 22.0f, w->angle * RAD2DEG, false, WHITE);
        }
    }

    if (sv_run.duo)
    {
        draw_duo_marker(p, sv_run.active);
        sv_use_player_slot(0);
    }
}

static void draw_boss(void);
// Cada colega tem a sua roupa e a sua cor: Segurança (azul), Suporte de TI (verde), Enfermeira do RH (branco e vermelho) e Entregador (laranja)
static const SvSpriteId colega_sprites[SV_MAX_COLEGAS] = {SPR_en_colega_seguranca, SPR_en_colega_suporte, SPR_en_colega_enfermeira, SPR_en_colega_entregador};
static const Color colega_colors[SV_MAX_COLEGAS] = {{110, 160, 255, 255}, {110, 235, 160, 255}, {255, 130, 150, 255}, {255, 200, 80, 255}};

static void draw_colega(int c)
{
    Vector2 pos = sv_run.colega_pos[c];
    Vector2 dir = sv_run.colega_dir[c];
    bool moving = sv_run.colega_moving[c];
    float attack = sv_run.colega_attack[c];
    int frame;
    bool flip = dir.x < 0.0f;
    Color color = colega_colors[c];

    // Quadros: 0 a 3 de frente, 4 a 7 de lado, 8 a 11 de costas e 12 a 15 de lado dando o golpe
    if (attack > 0.0f)
    {
        frame = 12 + (int)fminf(3.0f, (1.0f - attack / 0.25f) * 4.0f);
    }
    else
    {
        int base = fabsf(dir.x) >= fabsf(dir.y) ? 4 : dir.y > 0.0f ? 0 : 8;

        if (base != 4) flip = false;
        frame = base + (moving ? (int)sv_run.colega_walk[c] % 4 : 0);
    }

    draw_shadow(pos, 9.0f);
    if (attack > 0.0f && c != 1)
    {
        float t = 1.0f - attack / 0.25f;

        DrawCircleLinesV(pos, 12.0f + 18.0f * t, (Color){color.r, color.g, color.b, (unsigned char)(200.0f * (1.0f - t))});
    }
    sv_draw(colega_sprites[c], frame, pos, 1.0f, 0.0f, flip, WHITE);
    DrawRectanglePro((Rectangle){pos.x, pos.y - 25.0f, 4.0f, 4.0f}, (Vector2){2.0f, 2.0f}, 45.0f, color);

    if (c == 2 && sv_run.colega_heal_flash > 0.0f)
    {
        // A cura da enfermeira: uma cruz verde sobe do jogador
        float t = 1.0f - sv_run.colega_heal_flash / 0.7f;

        DrawCircleLinesV(sv_run.player.pos, 12.0f + 14.0f * t, (Color){110, 235, 160, (unsigned char)(220.0f * (1.0f - t))});
        sv_text("+", sv_run.player.pos.x - 4.0f, sv_run.player.pos.y - 30.0f - 18.0f * t, 16.0f, (Color){110, 235, 160, (unsigned char)(255.0f * (1.0f - t))});
    }
}

static void draw_prop(const SvMapProp *p)
{
    SvSprite *sprite = &sv_sprites[p->sprite];

    sv_draw((SvSpriteId)p->sprite, 0, (Vector2){p->x, p->y - sprite->frame_height / 2.0f}, 1.0f, 0.0f, false, WHITE);
}

// Tudo o que tem altura (objetos, inimigos, chefe, jogador e colegas) é desenhado de cima para baixo pela base
typedef struct { float y; int kind; int index; } Drawable;
enum { DR_PROP, DR_ENEMY, DR_BOSS, DR_PLAYER, DR_COLEGA, DR_CLONE };

static int compare_drawables(const void *a, const void *b)
{
    float d = ((const Drawable *)a)->y - ((const Drawable *)b)->y;

    return d < 0 ? -1 : (d > 0 ? 1 : 0);
}

static void draw_world_objects(Camera2D camera)
{
    static Drawable list[1600];
    int count = 0;
    float half_w = GetScreenWidth() / 2.0f / camera.zoom + 120.0f;
    float half_h = GetScreenHeight() / 2.0f / camera.zoom + 120.0f;
    SvPlayer *player = &sv_run.player;
    int was = sv_run.active;

    for (int i = 0; i < sv_map_prop_count() && count < 1100; i++)
    {
        const SvMapProp *p = sv_map_prop(i);

        if (fabsf(p->x - camera.target.x) < half_w + 100.0f && p->y > camera.target.y - half_h && p->y < camera.target.y + half_h + 120.0f) list[count++] = (Drawable){p->y, DR_PROP, i};
    }

    for (int i = 0; i < SV_MAX_ENEMIES && count < 1590; i++)
    {
        SvEnemy *e = &sv_run.enemies[i];

        if (e->alive) list[count++] = (Drawable){e->pos.y + 10.0f, DR_ENEMY, i};
    }

    if (sv_run.boss.active) list[count++] = (Drawable){sv_run.boss.pos.y + 18.0f, DR_BOSS, 0};
    for (int i = 0; i < sv_boss_copy_count() && i < SV_IARA_COPIES; i++)
    {
        Vector2 cp;

        if (sv_boss_copy_info(i, &cp)) list[count++] = (Drawable){cp.y + 18.0f, DR_CLONE, i};
    }

    // Na dupla, cada jogador entra na lista com os seus colegas (index = jogador * SV_MAX_COLEGAS + colega)
    for (int k = 0; k < sv_duo_count(); k++)
    {
        sv_duo_use(k);
        list[count++] = (Drawable){player->pos.y + 10.0f, DR_PLAYER, k};

        if (player->down) continue;
        for (int i = 0; i < player->weapon_count; i++)
        {
            if (player->weapons[i].id == W_COLEGA)
            {
                int n = sv_colega_count();

                for (int c = 0; c < n; c++) list[count++] = (Drawable){sv_run.colega_pos[c].y + 8.0f, DR_COLEGA, k * SV_MAX_COLEGAS + c};
            }
        }
    }
    sv_duo_use(was);

    qsort(list, (size_t)count, sizeof(Drawable), compare_drawables);

    for (int i = 0; i < count; i++)
    {
        switch (list[i].kind)
        {
        case DR_PROP: draw_prop(sv_map_prop(list[i].index)); break;
        case DR_ENEMY: draw_enemy(&sv_run.enemies[list[i].index]); break;
        case DR_BOSS: draw_boss(); break;
        case DR_CLONE: sv_draw_iara_clone(list[i].index); break;
        case DR_PLAYER: sv_duo_use(list[i].index); draw_player(); break;
        default: sv_duo_use(list[i].index / SV_MAX_COLEGAS); draw_colega(list[i].index % SV_MAX_COLEGAS); break;
        }
    }
    sv_duo_use(was);
}

// Depois da escuridão: os olhos e o sangue dos monstros voltam com a cor cheia, como se brilhassem
// Números de dano: sobem do alvo, desaceleram e somem. Desenhados depois da luz, para não sumirem no
// escuro, com contorno escuro para ler sobre qualquer chão. Crítico vem maior, dourado e com "!" (não só
// pela cor); na dupla, cada número tem a cor de quem acertou, como na tabela do fim da partida.
// Desligáveis em CONFIGURAÇÕES ("Números de dano").
static void draw_damage_texts(Camera2D camera)
{
    if (!is_damage_numbers_enabled()) return;

    BeginMode2D(camera);
    for (int i = 0; i < SV_MAX_DAMAGE_TEXT; i++)
    {
        const SvDamageText *d = &sv_run.damage_text[i];
        int value;
        float k, rise, pop, size;
        unsigned char alpha;
        Color color;
        char text[16];

        if (!d->alive) continue;
        value = (int)(d->value + 0.5f);
        if (value <= 0) continue;

        k = d->t / SV_DAMAGE_TEXT_LIFE;
        rise = 22.0f * (1.0f - (1.0f - k) * (1.0f - k));
        pop = d->t < 0.08f ? 1.0f + (0.08f - d->t) * 4.0f : 1.0f;
        size = (d->crit ? 14.0f : 10.0f) * (d->target < 0 ? 1.25f : 1.0f) * pop;
        if (d->tone < 0) size *= 0.8f;        // IARA protegida: número pequeno e cinza
        else if (d->tone > 0) size *= 1.5f;   // IARA travada: número grande e amarelo
        alpha = k < 0.6f ? 255 : (unsigned char)(255.0f * (1.0f - (k - 0.6f) / 0.4f));
        color = d->crit ? (Color){255, 214, 80, 255} : sv_run.duo ? duo_colors[d->owner == 1 ? 1 : 0] : (Color){255, 255, 255, 255};
        if (d->tone < 0) color = (Color){150, 154, 165, 255};
        else if (d->tone > 0) color = (Color){255, 214, 80, 255};
        color.a = alpha;
        snprintf(text, sizeof(text), d->crit ? "%d!" : "%d", value);

        // Contorno em 4 direções: basta para ler, e mantém leve com muitos números na tela
        for (int o = 0; o < 4; o++)
        {
            float dx = (o == 0) ? -1.0f : (o == 1) ? 1.0f : 0.0f;
            float dy = (o == 2) ? -1.0f : (o == 3) ? 1.0f : 0.0f;

            sv_text_centered(text, d->pos.x + dx, d->pos.y - rise + dy, size, (Color){12, 6, 14, alpha});
        }
        sv_text_centered(text, d->pos.x, d->pos.y - rise, size, color);
    }
    EndMode2D();
}

static void draw_glows(Camera2D camera)
{
    float half_w = GetScreenWidth() / 2.0f / camera.zoom + 40.0f, half_h = GetScreenHeight() / 2.0f / camera.zoom + 40.0f;

    BeginMode2D(camera);
    // O Mapa de Calor é um dado na tela do teste de usabilidade: brilha também no escuro, mais fraco
    for (int i = 0; i < SV_MAX_ZONES; i++)
    {
        if (sv_run.zones[i].alive && sv_run.zones[i].kind == ZK_CALOR) draw_heatmap(&sv_run.zones[i], 0.5f);
    }
    for (int i = 0; i < SV_MAX_ENEMIES; i++)
    {
        SvEnemy *e = &sv_run.enemies[i];

        if (!e->alive || fabsf(e->pos.x - camera.target.x) > half_w || fabsf(e->pos.y - camera.target.y) > half_h) continue;
        if (e->type == EN_AUDITOR && e->chips > 0) continue;   // O Auditor maior não casa com o brilho de tamanho fixo
        sv_draw_glow(sv_enemy_sprite(e->type), e->facing * 4 + anim_frame(e->anim, 6.0f) % 4, e->pos, e->facing == 1 && e->flip, (Color){255, 255, 255, e->type == EN_CRACHA ? 190 : 230});
    }
    if (sv_run.boss.active)
    {
        SvBoss *b = &sv_run.boss;

        sv_draw_glow(boss_sprites[b->id], (b->attack_anim > 0.0f ? 12 : 0) + b->facing * 4 + anim_frame(b->timer, 6.0f) % 4, b->pos, b->facing == 1 && b->flip, WHITE);
    }
    EndMode2D();
}

static void draw_boss(void)
{
    SvBoss *b = &sv_run.boss;
    Color tint = WHITE;
    int frame;

    if (!b->active) return;
    if (b->hurt_flash > 0.0f) tint = (Color){255, 150, 150, 255};
    if (b->invulnerable > 0.0f && ((int)(sv_run.time * 16.0f) % 2)) tint = (Color){150, 200, 255, 255};

    frame = (b->attack_anim > 0.0f ? 12 : 0) + b->facing * 4 + anim_frame(b->timer, 6.0f) % 4;
    draw_shadow(b->pos, b->radius);
    if (b->id == BOSS_IARA) sv_draw_iara_reflection(b->pos, frame, b->facing == 1 && b->flip);
    sv_draw(boss_sprites[b->id], frame, b->pos, 1.0f, 0.0f, b->facing == 1 && b->flip, tint);
    sv_draw_prova_boss_shield(b->pos);
}

static void draw_shots(void)
{
    for (int i = 0; i < SV_MAX_SHOTS; i++)
    {
        SvShot *s = &sv_run.shots[i];

        if (!s->alive) continue;
        if (s->kind == 1)
        {
            // Pacote de dados do Suporte de TI: um tijolinho verde com rastro
            float angle = atan2f(s->vel.y, s->vel.x) * RAD2DEG;
            Vector2 tail = Vector2Subtract(s->pos, Vector2Scale(Vector2Normalize(s->vel), 11.0f));

            DrawLineEx(tail, s->pos, 3.0f, (Color){90, 230, 140, 120});
            DrawRectanglePro((Rectangle){s->pos.x, s->pos.y, 8.0f, 6.0f}, (Vector2){4.0f, 3.0f}, angle, (Color){20, 70, 50, 255});
            DrawRectanglePro((Rectangle){s->pos.x, s->pos.y, 6.0f, 4.0f}, (Vector2){3.0f, 2.0f}, angle, (Color){120, 240, 170, 255});
            DrawRectanglePro((Rectangle){s->pos.x, s->pos.y, 2.0f, 2.0f}, (Vector2){1.0f, 1.0f}, angle, (Color){240, 255, 245, 255});
            continue;
        }
        if (s->kind == 2)
        {
            // Nota fiscal: uma folha branca com linhas e o carimbo verde, girando e deixando um rastro
            Vector2 tail = Vector2Subtract(s->pos, Vector2Scale(Vector2Normalize(s->vel), 16.0f));

            DrawLineEx(tail, s->pos, 5.0f, (Color){240, 242, 236, 70});
            DrawRectanglePro((Rectangle){s->pos.x, s->pos.y + 2.0f, 15.0f, 19.0f}, (Vector2){7.5f, 9.5f}, s->spin, (Color){0, 0, 0, 70});
            DrawRectanglePro((Rectangle){s->pos.x, s->pos.y, 15.0f, 19.0f}, (Vector2){7.5f, 9.5f}, s->spin, (Color){10, 10, 13, 255});
            DrawRectanglePro((Rectangle){s->pos.x, s->pos.y, 13.0f, 17.0f}, (Vector2){6.5f, 8.5f}, s->spin, (Color){240, 242, 236, 255});
            for (int line = 0; line < 3; line++)
            {
                float offset = -4.0f + (float)line * 3.5f;
                Vector2 rotated = Vector2Rotate((Vector2){0.0f, offset}, s->spin * DEG2RAD);

                DrawRectanglePro((Rectangle){s->pos.x + rotated.x, s->pos.y + rotated.y, 8.0f, 1.5f}, (Vector2){4.0f, 0.75f}, s->spin, (Color){122, 130, 138, 255});
            }
            {
                Vector2 stamp = Vector2Rotate((Vector2){3.0f, 5.0f}, s->spin * DEG2RAD);

                DrawRectanglePro((Rectangle){s->pos.x + stamp.x, s->pos.y + stamp.y, 5.0f, 4.0f}, (Vector2){2.5f, 2.0f}, s->spin, (Color){64, 176, 104, 255});
            }
            continue;
        }
        if (s->kind == 5)
        {
            // Elástico: o laço rosa gira no ar, com um rastro esticado atrás
            Vector2 tail = Vector2Subtract(s->pos, Vector2Scale(Vector2Normalize(s->vel), 16.0f));

            DrawLineEx(tail, s->pos, 2.0f, (Color){255, 150, 170, 110});
            sv_draw(SPR_fx_elastico, 0, s->pos, 1.0f, atan2f(s->vel.y, s->vel.x) * RAD2DEG + s->life * 720.0f, false, WHITE);
            continue;
        }
        if (s->kind == 4)
        {
            // Aviso prévio: o avião de papel, com um rastro tracejado
            Vector2 dir = Vector2Normalize(s->vel);

            for (int k = 1; k <= 3; k++)
            {
                Vector2 a = Vector2Subtract(s->pos, Vector2Scale(dir, 10.0f + 10.0f * (float)k));

                DrawLineEx(a, Vector2Add(a, Vector2Scale(dir, 5.0f)), 1.5f, (Color){200, 210, 235, (unsigned char)(190 - 50 * k)});
            }
            sv_draw(SPR_fx_aviso, anim_frame(s->life, 10.0f) % 4, s->pos, 1.0f, atan2f(s->vel.y, s->vel.x) * RAD2DEG, false, WHITE);
            continue;
        }
        if (s->kind == 3)
        {
            // Recursão: o f() voa reto, com um rastro verde; cada cópia sai menor que a chamada anterior
            float size = s->radius / 7.0f;   // O f() da primeira chamada sai um pouco maior que o sprite
            Vector2 tail = Vector2Subtract(s->pos, Vector2Scale(Vector2Normalize(s->vel), 14.0f * size));

            DrawLineEx(tail, s->pos, 4.0f * size, (Color){60, 190, 110, 90});
            sv_draw(SPR_fx_recursao, 0, s->pos, size, 0.0f, false, WHITE);
            continue;
        }
        sv_draw(SPR_fx_grampeador, anim_frame(s->life, 12.0f) % 4, s->pos, 1.0f, atan2f(s->vel.y, s->vel.x) * RAD2DEG, false, WHITE);
    }
}

// A falha da zona falsa da Resposta Confiante: a borda perde pedaços, treme e pisca, com rachaduras nos vãos (a segura tem o aro inteiro e parado).
// Agora errar custa o pulso inteiro, então a diferença precisa ser legível sem ser um letreiro.
static void draw_broken_ring(Vector2 pos, float radius, Color color)
{
    float t = (float)sv_run.time;
    float blink = 0.5f + 0.5f * sinf(t * 11.0f);
    unsigned char alpha = (unsigned char)(110 + 140 * blink);

    for (int i = 0; i < 12; i++)
    {
        float start, wobble = sinf(t * 7.0f + (float)i) * 2.5f;

        if (i % 4 == 3)
        {
            // O vão: uma rachadura em zigue-zague que atravessa a borda
            float a = ((float)i + 0.5f) * 30.0f * DEG2RAD;
            Vector2 inner = {pos.x + cosf(a) * (radius - 9.0f), pos.y + sinf(a) * (radius - 9.0f)};
            Vector2 mid = {pos.x + cosf(a + 0.06f) * radius, pos.y + sinf(a + 0.06f) * radius};
            Vector2 outer = {pos.x + cosf(a - 0.04f) * (radius + 9.0f), pos.y + sinf(a - 0.04f) * (radius + 9.0f)};

            DrawLineEx(inner, mid, 2.0f, (Color){color.r, color.g, color.b, (unsigned char)(80 + 170 * (1.0f - blink))});
            DrawLineEx(mid, outer, 2.0f, (Color){color.r, color.g, color.b, (unsigned char)(80 + 170 * (1.0f - blink))});
            continue;
        }
        start = (float)i * 30.0f;
        DrawRing(pos, radius - 2.5f + wobble, radius + 1.5f + wobble, start, start + 24.0f, 6, (Color){color.r, color.g, color.b, alpha});
    }
}

// Eventos (passo 13): durante o aviso de 2 s, e de novo 1 s antes de cada grupo seguinte, o chão mostra onde a formação vai nascer.
// As marcas seguem quem está em cena, porque o grupo nasce onde elas estão na hora. O grupo mais próximo é forte; os de depois, fracos.
// Tabela-Verdade (passo 25): o tabuleiro fica no chão, antes de todo inimigo e objeto, preso à grade do mundo. Fora do pulso só o contorno
// bem fraco; no pulso as casas V acendem com um "V" (são exatamente as que machucam) e vão apagando. Cores frias, para não lembrar do
// evento Tabela-Verdade (V verde e F vermelho, que machuca o jogador).
static void draw_tabela_floor(void)
{
    for (int k = 0; k < sv_duo_count(); k++)
    {
        SvPlayer *p = sv_duo_player(k);

        if (p->down) continue;
        for (int i = 0; i < p->weapon_count; i++)
        {
            const SvWeapon *w = &p->weapons[i];
            int cells, gx0, gy0;
            float cell = SV_TABELA_CELL;

            if (w->id != W_TABELA) continue;
            cells = sv_tabela_cells(sv_weapon_stat(W_TABELA, WSTAT_AREA, w->level), p->area_mult);

            // O contorno fraco acompanha o jogador pela grade
            sv_tabela_board(p->pos.x, p->pos.y, cells, &gx0, &gy0);
            {
                Rectangle board = {(float)gx0 * cell, (float)gy0 * cell, (float)cells * cell, (float)cells * cell};
                Color faint = {90, 230, 255, 46};

                DrawRectangleLinesEx(board, 1.0f, faint);
                for (int c = 1; c < cells; c++)
                {
                    DrawLineV((Vector2){board.x + (float)c * cell, board.y}, (Vector2){board.x + (float)c * cell, board.y + board.height}, (Color){90, 230, 255, 18});
                    DrawLineV((Vector2){board.x, board.y + (float)c * cell}, (Vector2){board.x + board.width, board.y + (float)c * cell}, (Color){90, 230, 255, 18});
                }
            }

            // O pulso: o tabuleiro de quando o pulso saiu (não anda com o jogador), com as casas V acesas
            if (w->flash > 0.0f && w->pulse > 0)
            {
                float t = w->flash / SV_TABELA_FLASH;
                int phase = (w->pulse - 1) & 1;
                int px0 = (int)w->mark.x, py0 = (int)w->mark.y;

                for (int cy = 0; cy < cells; cy++)
                {
                    for (int cx = 0; cx < cells; cx++)
                    {
                        Rectangle r = {(float)(px0 + cx) * cell, (float)(py0 + cy) * cell, cell, cell};

                        if (sv_tabela_cell_hot(px0 + cx, py0 + cy, phase))
                        {
                            DrawRectangleRec(r, (Color){70, 235, 200, (unsigned char)(60.0f + 130.0f * t)});
                            DrawRectangleLinesEx(r, 1.0f, (Color){170, 255, 235, (unsigned char)(90.0f + 150.0f * t)});
                            sv_text_centered("V", r.x + cell / 2.0f, r.y + cell / 2.0f - 7.0f, 14.0f, (Color){230, 255, 250, (unsigned char)(120.0f + 135.0f * t)});
                        }
                        else
                        {
                            DrawRectangleRec(r, (Color){20, 60, 90, (unsigned char)(40.0f * t)});
                        }
                    }
                }
            }
        }
    }
}

static void draw_event_marks(void)
{
    SvEventMark marks[40];
    float pulse = 0.5f + 0.5f * sinf((float)GetTime() * 9.0f);

    for (int e = 0; e < sv_event_active_count(); e++)
    {
        int count = sv_event_marks(e, marks, (int)(sizeof(marks) / sizeof(marks[0])));

        for (int i = 0; i < count; i++)
        {
            const SvEventMark *m = &marks[i];
            float soon = m->seconds < 1.0f ? 1.0f - m->seconds : 0.0f;   // Fica mais forte perto de nascer
            float alpha = m->strong ? 0.55f + 0.35f * pulse : 0.22f;
            Color fill = {255, 70, 50, (unsigned char)(255.0f * alpha * 0.45f)};
            Color edge = {255, 215, 120, (unsigned char)(255.0f * (alpha + 0.2f * soon > 1.0f ? 1.0f : alpha + 0.2f * soon))};

            if (m->kind == 0)
            {
                float r = m->radius * (1.0f + 0.12f * pulse * (m->strong ? 1.0f : 0.0f));

                DrawCircleV(m->pos, r, fill);
                DrawCircleLinesV(m->pos, r, edge);
                DrawCircleLinesV(m->pos, r * (0.4f + 0.6f * soon), edge);
            }
            else
            {
                Vector2 dir = {cosf(m->heading), sinf(m->heading)};
                Vector2 axis = m->kind == 1 ? (Vector2){-dir.y, dir.x} : dir;
                Vector2 a = Vector2Add(m->pos, Vector2Scale(axis, m->half_length));
                Vector2 b = Vector2Subtract(m->pos, Vector2Scale(axis, m->half_length));
                Vector2 tip = Vector2Add(m->pos, Vector2Scale(dir, 46.0f));

                DrawLineEx(a, b, m->kind == 1 ? 16.0f : 22.0f, fill);
                DrawLineEx(a, b, 3.0f, edge);
                // Seta no sentido em que a formação anda
                DrawLineEx(m->pos, tip, 4.0f, edge);
                DrawLineEx(tip, Vector2Add(tip, Vector2Rotate(Vector2Scale(dir, -18.0f), 0.6f)), 4.0f, edge);
                DrawLineEx(tip, Vector2Add(tip, Vector2Rotate(Vector2Scale(dir, -18.0f), -0.6f)), 4.0f, edge);
            }
        }
    }
}

static void draw_hazard(SvHazard *h)
{
    float pulse = 0.5f + 0.5f * sinf(sv_run.time * 14.0f);

    if (h->kind == HZ_PROJ)
    {
        if (h->tag == HZT_WAVE) return;   // A Onda é desenhada como uma faixa só (sv_draw_iara_waves)
        if (h->sprite == -1)
        {
            // Cartão de rescisão
            DrawRectanglePro((Rectangle){h->pos.x, h->pos.y, 14, 18}, (Vector2){7, 9}, h->angle + 90.0f, (Color){232, 228, 210, 255});
            DrawRectanglePro((Rectangle){h->pos.x, h->pos.y, 8, 3}, (Vector2){4, 1.5f}, h->angle + 90.0f, (Color){200, 12, 20, 255});
        }
        else if (h->sprite == -2)
        {
            DrawCircleV(h->pos, 6.0f, (Color){20, 60, 90, 255});
            DrawCircleV((Vector2){h->pos.x - 1.5f, h->pos.y - 1.5f}, 2.0f, (Color){160, 200, 210, 255});
        }
        else if (h->sprite == -3)
        {
            // Canto da IARA: o olho de sonar com anéis ciano se abrindo
            sv_draw(SPR_bp_nota, anim_frame(sv_run.time, 8.0f) % 4, h->pos, 1.0f, 0.0f, false, WHITE);
        }
        else if (h->sprite == SPR_bp_onda)
        {
            sv_draw(SPR_bp_onda, anim_frame(sv_run.time, 8.0f) % 4, h->pos, 0.5f, 0.0f, false, WHITE);
        }
        else
        {
            sv_draw((SvSpriteId)h->sprite, anim_frame(sv_run.time, 10.0f) % 4, h->pos, 1.0f, h->sprite == SPR_bp_sobreajuste || h->sprite == SPR_bp_contrato ? 0.0f : h->angle, false, WHITE);
        }
        return;
    }

    if (h->kind == HZ_CIRCLE)
    {
        if (h->warn > 0.0f)
        {
            float fill = 1.0f - h->warn / h->warn_total;
            bool answer = h->tag == HZT_SAFE || h->tag == HZT_FALSE;   // Resposta Confiante: as duas zonas avisam com a mesma cor
            Color danger = answer ? (Color){230, 190, 60, 255} : h->damage > 0.0f ? (Color){230, 30, 40, 255} : (Color){230, 190, 60, 255};

            DrawCircleV(h->pos, h->radius, (Color){danger.r, danger.g, danger.b, (unsigned char)(30 + 25 * pulse)});
            DrawCircleV(h->pos, h->radius * fill, (Color){danger.r, danger.g, danger.b, 70});
            if (h->tag == HZT_FALSE) draw_broken_ring(h->pos, h->radius, danger);
            else DrawCircleLinesV(h->pos, h->radius, danger);
        }
        else
        {
            SvSprite *sprite = &sv_sprites[h->sprite];
            float scale = h->radius * 2.0f / (float)(sprite->frame_width > sprite->frame_height ? sprite->frame_width : sprite->frame_height);

            int frame = anim_frame(sv_run.time, 10.0f) % sprite->frames;

            // Resposta Confiante: as duas zonas usam os mesmos quadros (os dois primeiros, sem a "mentira"); só a falsa ganha a borda quebrada
            if (h->tag == HZT_SAFE || h->tag == HZT_FALSE) frame = anim_frame(sv_run.time, 3.0f) % 2;
            if (h->tick > 0.0f || h->damage == 0.0f) DrawCircleV(h->pos, h->radius, (Color){60, 220, 120, 40});
            sv_draw((SvSpriteId)h->sprite, frame, h->pos, scale < 1.0f ? 1.0f : scale, 0.0f, false, WHITE);
            if (h->tag == HZT_FALSE) draw_broken_ring(h->pos, h->radius, (Color){120, 235, 150, 255});
            else if (h->tag == HZT_SAFE) DrawCircleLinesV(h->pos, h->radius, (Color){120, 235, 150, 255});
        }
        return;
    }

    // Feixe
    {
        float angle = h->angle * DEG2RAD;
        Vector2 center = Vector2Add(h->pos, (Vector2){cosf(angle) * h->length / 2.0f, sinf(angle) * h->length / 2.0f});

        if (h->warn > 0.0f)
        {
            float width = h->radius * 2.0f;

            if (h->damage <= 0.0f) width = 3.0f;
            DrawRectanglePro((Rectangle){center.x, center.y, h->length, width}, (Vector2){h->length / 2.0f, width / 2.0f}, h->angle, (Color){230, 30, 40, (unsigned char)(50 + 40 * pulse)});
        }
        else if (h->sprite >= 0)
        {
            sv_draw_stretched((SvSpriteId)h->sprite, anim_frame(sv_run.time, 12.0f) % 4, center, h->length, h->radius * 2.0f + 8.0f, h->angle, WHITE);
        }
    }
}

static void draw_fx(void)
{
    for (int i = 0; i < SV_MAX_FX; i++)
    {
        SvFx *fx = &sv_run.fx[i];
        float progress;

        if (!fx->alive) continue;
        progress = fx->t / fx->life;

        switch (fx->kind)
        {
        case FX_DEATH:
            sv_draw(SPR_cm_morte, (int)(progress * 4.0f), fx->pos, fx->scale, 0.0f, false, WHITE);
            break;
        case FX_EXPLOSION:
            sv_draw(SPR_cm_explosao, (int)(progress * 6.0f), fx->pos, fx->scale, 0.0f, false, WHITE);
            break;
        case FX_LINK:
        {
            Vector2 mid = Vector2Scale(Vector2Add(fx->pos, fx->pos2), 0.5f);
            float length = Vector2Distance(fx->pos, fx->pos2);
            float angle = atan2f(fx->pos2.y - fx->pos.y, fx->pos2.x - fx->pos.x) * RAD2DEG;

            sv_draw_stretched(SPR_fx_modus, (int)(progress * 8.0f) % 4, mid, length, 20.0f, angle, WHITE);
            break;
        }
        case FX_BAND:
        {
            // O elástico esticado até o próximo alvo: fino e tenso, que afina e some
            float width = 4.0f * (1.0f - progress) + 1.0f;

            DrawLineEx(fx->pos, fx->pos2, width + 2.0f, (Color){120, 30, 60, (unsigned char)(200 * (1.0f - progress))});
            DrawLineEx(fx->pos, fx->pos2, width, (Color){255, 140, 170, (unsigned char)(255 * (1.0f - progress))});
            break;
        }
        case FX_WAVE:
            sv_draw(SPR_fx_novaconversa, (int)(progress * 4.0f) % 4, fx->pos, fx->scale * (0.3f + 0.7f * progress), 0.0f, false, (Color){255, 255, 255, (unsigned char)(230 * (1.0f - progress))});
            break;
        case FX_FLASH:
            DrawCircleV(fx->pos, 26.0f * (1.0f - progress), (Color){255, 255, 255, (unsigned char)(200 * (1.0f - progress))});
            break;
        default:
            break;
        }
    }
}

// -----------------------------------------------------------------------------
// Interface
// -----------------------------------------------------------------------------

static void draw_bar(float x, float y, float w, float h, float fraction, Color fill)
{
    if (fraction < 0.0f) fraction = 0.0f;
    if (fraction > 1.0f) fraction = 1.0f;
    DrawRectangle((int)x - 2, (int)y - 2, (int)w + 4, (int)h + 4, (Color){0, 0, 0, 220});
    DrawRectangle((int)x, (int)y, (int)w, (int)h, COLOR_BAR_BACK);
    DrawRectangle((int)x, (int)y, (int)(w * fraction), (int)h, fill);
}

// Onde fica a seta de um ponto do mundo que está fora da tela: na borda, afastada dela e da barra de XP e da linha de poderes
// (as mesmas margens da seta do chefe, do passo 10, para as setas dos terminais da IARA não irem para baixo da interface).
// Devolve falso se o ponto está na tela.
bool sv_offscreen_arrow(Camera2D camera, Vector2 world, Vector2 *arrow, float *angle)
{
    Vector2 screen = GetWorldToScreen2D(world, camera);
    float ui = sv_ui();
    float margin_x = 70.0f * ui, margin_top = 120.0f * ui, margin_bottom = 80.0f * ui;
    float w = (float)GetScreenWidth(), h = (float)GetScreenHeight();
    Vector2 center = {w / 2.0f, h / 2.0f};
    Vector2 direction;

    if (screen.x > 0 && screen.x < w && screen.y > 0 && screen.y < h) return false;
    direction = Vector2Normalize(Vector2Subtract(screen, center));
    if (arrow) *arrow = (Vector2){Clamp(center.x + direction.x * w, margin_x, w - margin_x), Clamp(center.y + direction.y * h, margin_top, h - margin_bottom)};
    if (angle) *angle = atan2f(direction.y, direction.x);
    return true;
}

// Seta do chefe fora da tela (passo 10): grande, com contorno escuro e borda clara para não sumir
// contra nenhum fundo, pulsando em tamanho e brilho, com o nome do chefe logo atrás dela.
// Fica afastada da borda de cima, para não cair debaixo da barra de XP e da linha de poderes.
static void draw_offscreen_boss_arrow(Camera2D camera)
{
    SvBoss *b = &sv_run.boss;
    Vector2 arrow;
    float angle;
    float ui = sv_ui();
    float margin_top = 120.0f * ui;
    float w = (float)GetScreenWidth(), h = (float)GetScreenHeight();

    if (!b->active) return;
    if (!sv_offscreen_arrow(camera, b->pos, &arrow, &angle)) return;

    {
        float pulse = 0.5f + 0.5f * sinf((float)GetTime() * 6.0f);
        float size = (28.0f + 3.0f * pulse) * ui;
        Vector2 a = {arrow.x + cosf(angle) * size, arrow.y + sinf(angle) * size};
        Vector2 c = {arrow.x + cosf(angle + 2.5f) * size, arrow.y + sinf(angle + 2.5f) * size};
        Vector2 d = {arrow.x + cosf(angle - 2.5f) * size, arrow.y + sinf(angle - 2.5f) * size};
        Vector2 ea = {arrow.x + cosf(angle) * size * 1.35f, arrow.y + sinf(angle) * size * 1.35f};
        Vector2 ec = {arrow.x + cosf(angle + 2.5f) * size * 1.35f, arrow.y + sinf(angle + 2.5f) * size * 1.35f};
        Vector2 ed = {arrow.x + cosf(angle - 2.5f) * size * 1.35f, arrow.y + sinf(angle - 2.5f) * size * 1.35f};
        Color fill = {(unsigned char)(220 + 35 * pulse), (unsigned char)(30 + 40 * pulse), (unsigned char)(40 + 30 * pulse), 255};
        const char *name = sv_boss_name(b->id);
        float lx = Clamp(arrow.x - cosf(angle) * size * 2.6f, 90.0f * ui, w - 90.0f * ui);
        float ly = Clamp(arrow.y - sinf(angle) * size * 2.2f - 11.0f * ui, margin_top - 20.0f * ui, h - 50.0f * ui);

        // Contorno escuro maior, borda clara no meio, miolo vermelho pulsando por cima
        DrawTriangle(ea, ed, ec, (Color){10, 6, 14, 230});
        DrawTriangle(a, d, c, (Color){250, 235, 220, 255});
        {
            Vector2 ia = {arrow.x + cosf(angle) * size * 0.78f, arrow.y + sinf(angle) * size * 0.78f};
            Vector2 ic = {arrow.x + cosf(angle + 2.5f) * size * 0.72f, arrow.y + sinf(angle + 2.5f) * size * 0.72f};
            Vector2 id = {arrow.x + cosf(angle - 2.5f) * size * 0.72f, arrow.y + sinf(angle - 2.5f) * size * 0.72f};
            DrawTriangle(ia, id, ic, fill);
        }
        sv_text_centered(name ? name : "CHEFE", lx + 2.0f * ui, ly + 2.0f * ui, 22.0f * ui, (Color){0, 0, 0, 230});
        sv_text_centered(name ? name : "CHEFE", lx, ly, 22.0f * ui, (Color){255, 220, 210, 255});
    }
}

// Dupla: quem caiu e está fora da tela ganha uma seta na borda, na cor dele, com "J1" ou "J2",
// para o parceiro saber para onde voltar e levantá-lo
static void draw_offscreen_partner_arrow(Camera2D camera)
{
    float ui = sv_ui();
    float margin = 46.0f * ui;
    float w = (float)GetScreenWidth(), h = (float)GetScreenHeight();

    if (!sv_run.duo) return;

    for (int i = 0; i < SV_DUO_PLAYERS; i++)
    {
        SvPlayer *p = sv_duo_player(i);
        Vector2 screen;
        char label[8];

        if (!p->down || p->out) continue;   // Quem está fora não precisa mais da seta
        screen = GetWorldToScreen2D(p->pos, camera);
        if (screen.x > 0 && screen.x < w && screen.y > 0 && screen.y < h) continue;

        {
            Vector2 center = {w / 2.0f, h / 2.0f};
            Vector2 direction = Vector2Normalize(Vector2Subtract(screen, center));
            Vector2 arrow = {Clamp(center.x + direction.x * w, margin, w - margin), Clamp(center.y + direction.y * h, margin, h - margin)};
            float angle = atan2f(direction.y, direction.x);
            float size = 18.0f * ui;
            Vector2 a = {arrow.x + cosf(angle) * size, arrow.y + sinf(angle) * size};
            Vector2 c = {arrow.x + cosf(angle + 2.5f) * size, arrow.y + sinf(angle + 2.5f) * size};
            Vector2 d = {arrow.x + cosf(angle - 2.5f) * size, arrow.y + sinf(angle - 2.5f) * size};

            DrawTriangle(a, d, c, duo_colors[i]);
            snprintf(label, sizeof(label), "J%d", i + 1);
            sv_text_centered(label, arrow.x - cosf(angle) * size * 1.6f, arrow.y - sinf(angle) * size * 1.6f - 12.0f * ui, 24.0f * ui, duo_colors[i]);
        }
    }
}

// O botão fica no canto de baixo à direita, sozinho: o resto do HUD mora no alto da tela
// (barra de XP de borda a borda e, abaixo dela, poderes, tempo e Banco de Horas).
// A largura vem do maior texto que ele mostra, então o texto nunca passa da borda.
#define SPEED_BUTTON_TEXT_SIZE 24.0f

Rectangle sv_speed_button_rect(void)
{
    float ui = sv_ui();
    float pad = 18.0f * ui;
    float width = sv_text_width("TEMPO  x3  [TAB]", SPEED_BUTTON_TEXT_SIZE * ui) + 36.0f * ui;
    float height = 44.0f * ui;

    return (Rectangle){(float)GetScreenWidth() - pad - width, (float)GetScreenHeight() - pad - height, width, height};
}

// -----------------------------------------------------------------------------
// HUD do alto: a barra de XP atravessa a tela e o resto fica numa linha logo abaixo dela
// -----------------------------------------------------------------------------

#define HUD_XP_BAR_H 30.0f   // Altura da barra de XP do topo (referência 1080p)
#define HUD_ROW_Y 46.0f      // Onde começa a linha de baixo da barra: poderes, tempo e contadores
#define HUD_SLOT 48.0f       // Lado do espaço de uma arma
#define HUD_SLOT_SMALL 36.0f // Lado do espaço de um passivo
#define HUD_SLOT_GAP 8.0f

// Um trecho da barra de XP do topo. from_right: enche da direita para a esquerda.
// O texto fica dentro da barra, na ponta de onde ela começa a encher do lado oposto.
static void draw_top_xp_bar(float x, float width, float fraction, bool from_right, Color fill, const char *label, bool label_right)
{
    float ui = sv_ui();
    float height = HUD_XP_BAR_H * ui;
    float size = 24.0f * ui;
    float filled;

    if (fraction < 0.0f) fraction = 0.0f;
    if (fraction > 1.0f) fraction = 1.0f;
    filled = width * fraction;

    DrawRectangle((int)x, 0, (int)width, (int)height, (Color){14, 10, 22, 235});
    if (filled > 0.0f)
    {
        float fx = from_right ? x + width - filled : x;
        Color shine = {(unsigned char)(fill.r + (255 - fill.r) / 3), (unsigned char)(fill.g + (255 - fill.g) / 3), (unsigned char)(fill.b + (255 - fill.b) / 3), 255};

        DrawRectangle((int)fx, 0, (int)filled, (int)height, fill);
        DrawRectangle((int)fx, 0, (int)filled, (int)(3.0f * ui), shine);   // Brilho em cima, para não ficar chapada
    }
    DrawRectangle((int)x, (int)height, (int)width, (int)(3.0f * ui), (Color){0, 0, 0, 230});

    if (label)
    {
        float tx = label_right ? x + width - 12.0f * ui - sv_text_width(label, size) : x + 12.0f * ui;

        sv_text(label, tx, (height - size) / 2.0f + 1.0f * ui, size, WHITE);   // Um pouco abaixo do meio: o acento do Í precisa de espaço em cima
    }
}

// Armas numa linha e passivos na linha de baixo, a partir de (x, y). right: cresce da direita para a esquerda.
// big e small: lado do espaço de uma arma e de um passivo, em pixels de tela.
// Os espaços vazios também aparecem, apagados, para o jogador ver quantos poderes ainda cabem.
// highlight (tela de novo nível): a carta em foco acende em verde o poder que ela sobe, com o nível
// novo, ou mostra o poder novo no primeiro espaço livre. A Lanterna fica num espaço extra, à parte das 5 vagas de passiva.
#define COLOR_FICHA_GREEN (Color){120, 230, 140, 255}

static void draw_power_slots(const SvPlayer *p, float x, float y, bool right, float big, float small, const SvChoice *highlight)
{
    float ui = sv_ui();
    float gap = HUD_SLOT_GAP * ui;
    char text[8];

    for (int row = 0; row < 2; row++)
    {
        float side = row == 0 ? big : small;
        float level_size = (row == 0 ? 20.0f : 17.0f) * ui * (side / ((row == 0 ? HUD_SLOT : HUD_SLOT_SMALL) * ui));
        // Passo 23: a Lanterna não ocupa vaga de passiva. Ela fica à parte, num espaço extra depois das 5 vagas
        int ids[SV_PASSIVE_SLOTS], levels[SV_PASSIVE_SLOTS], count = 0;
        int lanterna_level = 0;
        int slots = row == 0 ? SV_MAX_WEAPONS : SV_MAX_PASSIVES + 1;
        int new_kind = row == 0 ? 0 : 2, up_kind = row == 0 ? 1 : 3;
        float sx = right ? x - side : x;

        if (row == 0)
        {
            for (int i = 0; i < p->weapon_count; i++) { ids[count] = p->weapons[i].id; levels[count++] = p->weapons[i].level; }
        }
        else
        {
            for (int i = 0; i < p->passive_count; i++)
            {
                if (p->passives[i].id == P_LANTERNA) lanterna_level = p->passives[i].level;
                else { ids[count] = p->passives[i].id; levels[count++] = p->passives[i].level; }
            }
        }

        for (int i = 0; i < slots; i++)
        {
            bool extra = row == 1 && i == SV_MAX_PASSIVES;   // O espaço da Lanterna
            bool used = extra ? lanterna_level > 0 : i < count;
            int id = -1, level = 0;
            bool lit = false;

            if (extra)
            {
                sx += right ? -gap : gap;   // Um respiro a mais separa o espaço extra das 5 vagas
                if (used)
                {
                    id = P_LANTERNA;
                    level = lanterna_level;
                    if (highlight && highlight->kind == 3 && highlight->id == P_LANTERNA) { lit = true; level++; }
                }
                else if (highlight && highlight->kind == 2 && highlight->id == P_LANTERNA)
                {
                    id = P_LANTERNA;
                    level = 1;
                    lit = true;
                }
            }
            else if (used)
            {
                id = ids[i];
                level = levels[i];
                if (highlight && highlight->kind == up_kind && highlight->id == id) { lit = true; level++; }
            }
            else if (i == count && highlight && highlight->kind == new_kind && !(row == 1 && highlight->id == P_LANTERNA))
            {
                id = highlight->id;   // O poder novo entra no primeiro espaço livre
                level = 1;
                lit = true;
            }

            DrawRectangle((int)sx, (int)y, (int)side, (int)side, lit ? (Color){20, 60, 30, 220} : (Color){0, 0, 0, used ? 185 : 90});
            DrawRectangleLinesEx((Rectangle){sx, y, side, side}, fmaxf(1.0f, 2.0f * ui), lit ? COLOR_FICHA_GREEN : extra ? (used ? (Color){235, 205, 110, 235} : (Color){120, 100, 60, 150}) : used ? (Color){120, 105, 130, 230} : (Color){70, 62, 80, 140});
            if (id >= 0)
            {
                Color level_color = lit ? COLOR_FICHA_GREEN : row == 0 ? (Color){255, 220, 120, 255} : (Color){170, 230, 255, 255};

                if (row == 0) sv_draw(sv_weapon_icon(id), anim_frame(sv_run.time, 4.0f) % 4, (Vector2){sx + side / 2.0f, y + side / 2.0f}, 1.75f * ui * side / (HUD_SLOT * ui), 0.0f, false, WHITE);
                else sv_draw(sv_passive_icon(id), 0, (Vector2){sx + side / 2.0f, y + side / 2.0f}, 1.25f * ui * side / (HUD_SLOT_SMALL * ui), 0.0f, false, WHITE);
                snprintf(text, sizeof(text), "%d", level);
                sv_text(text, sx + side - sv_text_width(text, level_size) - 3.0f * ui, y + side - level_size, level_size, level_color);
            }
            sx += right ? -(side + gap) : side + gap;
        }
        y += side + gap;
    }
}

// Banco de Horas (moeda + número) e abates numa linha só. right_edge: onde o texto termina (alinhado à direita);
// com left_edge >= 0 ele começa ali, alinhado à esquerda.
static void draw_counters(int coins, int kills, float left_edge, float right_edge, float y)
{
    float ui = sv_ui();
    float size = 30.0f * ui;
    float icon = 30.0f * ui;
    float gap = 22.0f * ui;
    char coin_text[24], kill_text[32];
    float total, x;

    snprintf(coin_text, sizeof(coin_text), "%d", coins);
    snprintf(kill_text, sizeof(kill_text), "%d abates", kills);
    total = icon + 8.0f * ui + sv_text_width(coin_text, size) + gap + sv_text_width(kill_text, size * 0.85f);
    x = left_edge >= 0.0f ? left_edge : right_edge - total;

    sv_draw(SPR_it_moeda, 0, (Vector2){x + icon / 2.0f, y + size / 2.0f + 2.0f * ui}, 1.5f * ui, 0.0f, false, WHITE);
    x += icon + 8.0f * ui;
    sv_text(coin_text, x, y, size, (Color){255, 214, 80, 255});
    x += sv_text_width(coin_text, size) + gap;
    sv_text(kill_text, x, y + size * 0.1f, size * 0.85f, (Color){220, 220, 220, 255});
}

// Vida embaixo do personagem, como no Vampire Survivors. Fica em medidas do mundo (acompanha o zoom)
// e é desenhada por cima da luz, para nunca sumir no escuro.
static void draw_player_hp(Camera2D camera, const SvPlayer *p)
{
    Vector2 top = GetWorldToScreen2D((Vector2){p->pos.x, p->pos.y + 19.0f}, camera);
    float width = 40.0f * camera.zoom;
    float height = fmaxf(4.0f, 4.0f * camera.zoom);
    float fraction = p->max_hp > 0.0f ? p->hp / p->max_hp : 0.0f;
    float border = fmaxf(1.0f, camera.zoom);
    float x = top.x - width / 2.0f;

    if (fraction < 0.0f) fraction = 0.0f;
    if (fraction > 1.0f) fraction = 1.0f;

    DrawRectangle((int)(x - border), (int)(top.y - border), (int)(width + border * 2.0f), (int)(height + border * 2.0f), (Color){0, 0, 0, 220});
    DrawRectangle((int)x, (int)top.y, (int)width, (int)height, COLOR_BAR_BACK);
    DrawRectangle((int)x, (int)top.y, (int)(width * fraction), (int)height, p->hurt_flash > 0.0f ? WHITE : COLOR_HP);
}

// Dupla: o tempo de quem caiu, grande, no meio da parte de baixo da tela.
// A barra sobre quem caiu some quando ele sai da tela ou no meio da confusão; esta não sai do lugar.
// Não depende só da cor: o texto diz quem caiu, o que fazer e quantos segundos faltam. No fim, a
// borda pulsa devagar em vez de piscar, e nada cobre o meio da tela, onde está a ação.
static void draw_down_timer(void)
{
    float ui = sv_ui();
    float w = (float)GetScreenWidth(), h = (float)GetScreenHeight();
    float bar_w = fminf(w * 0.4f, 640.0f * ui);
    float bar_h = 22.0f * ui;
    float x = w / 2.0f - bar_w / 2.0f;
    float y = h - 18.0f * ui - 30.0f * ui - 50.0f * ui;
    char text[96];

    for (int i = 0; i < SV_DUO_PLAYERS; i++)
    {
        SvPlayer *p = sv_duo_player(i);
        float left = sv_duo_down_left(i);
        float progress = sv_duo_revive_progress(i);
        Color fill = left > 0.5f ? (Color){120, 230, 160, 255} : left > 0.2f ? (Color){240, 200, 80, 255} : (Color){235, 80, 80, 255};
        Color frame = duo_colors[i];

        if (!p->down || p->out) continue;

        if (progress > 0.0f) snprintf(text, sizeof(text), "J%d ESTÁ LEVANTANDO J%d: %d%%   (TEMPO PARADO)", 2 - i, i + 1, (int)(progress * 100.0f));
        else snprintf(text, sizeof(text), "J%d CAIU: FIQUE AO LADO PARA LEVANTAR   %d s", i + 1, (int)ceilf(p->down_time));
        sv_text_centered(text, w / 2.0f, y - 36.0f * ui, 28.0f * ui, frame);

        // Nos últimos segundos, a borda pulsa (suave, 1 vez por segundo) em vez de piscar
        if (left <= 0.2f && progress <= 0.0f)
        {
            float pulse = 0.5f + 0.5f * sinf(sv_run.time * 2.0f * PI);

            frame = (Color){235, 80, 80, (unsigned char)(120 + 135 * pulse)};
        }
        DrawRectangleRec((Rectangle){x - 4.0f * ui, y - 4.0f * ui, bar_w + 8.0f * ui, bar_h + 8.0f * ui}, frame);
        draw_bar(x, y, bar_w, bar_h, left, fill);
        y -= 90.0f * ui;   // Se um dia os dois puderem estar caídos ao mesmo tempo, uma barra fica acima da outra
    }
}

// Barra de XP do topo: inteira no solo, dividida no meio na dupla (o J1 enche da esquerda, o J2 da
// direita, cada um com o seu nível, porque cada jogador sobe de nível separado). A tela de novo nível
// também a desenha, por cima do escurecimento, para o jogador ver a barra cheia.
static void draw_xp_strip(void)
{
    float ui = sv_ui();
    float w = (float)GetScreenWidth();
    char text[48];

    if (sv_run.duo)
    {
        float half = w / 2.0f;
        float gap = 2.0f * ui;

        for (int k = 0; k < SV_DUO_PLAYERS; k++)
        {
            SvPlayer *q = sv_duo_player(k);

            snprintf(text, sizeof(text), k == 0 ? "J1 · NÍVEL %d" : "NÍVEL %d · J2", q->level);
            draw_top_xp_bar(k == 0 ? 0.0f : half + gap, half - gap, q->xp / (float)q->xp_needed, k == 1, duo_colors[k], text, k == 1);
        }
    }
    else
    {
        snprintf(text, sizeof(text), "NÍVEL %d", sv_run.player.level);
        draw_top_xp_bar(0.0f, w, sv_run.player.xp / (float)sv_run.player.xp_needed, false, COLOR_XP, text, true);
    }
}

static void draw_hud(Camera2D camera)
{
    SvPlayer *p = &sv_run.player;
    float ui = sv_ui();
    float w = (float)GetScreenWidth(), h = (float)GetScreenHeight();
    float pad = 18.0f * ui;
    int seconds = (int)sv_run.time;
    char text[96];

    // Barra de XP no topo e a vida embaixo de cada personagem. Na dupla, quem caiu não mostra vida:
    // o anel de levantar já fica em volta dele.
    draw_xp_strip();
    for (int k = 0; k < sv_duo_count(); k++)
    {
        SvPlayer *q = sv_duo_player(k);

        if (!q->down) draw_player_hp(camera, q);
    }
    if (sv_run.duo) draw_down_timer();

    // Tempo e ato, no centro, logo abaixo da barra de XP
    {
        float top = HUD_ROW_Y * ui;

        // Só o tempo total, contando para cima desde o início da partida (vermelho na Hora Extra), e o ato (na Hora Extra a contagem continua: VI, VII...)
        snprintf(text, sizeof(text), "%d:%02d", seconds / 60, seconds % 60);
        sv_text_centered(text, w / 2.0f, top - 4.0f * ui, 44.0f * ui, sv_run.endless ? (Color){230, 60, 60, 255} : WHITE);
        sv_text_centered(sv_act_name(sv_run.act_number), w / 2.0f, top + 38.0f * ui, 22.0f * ui, (Color){200, 170, 170, 255});
    }

    // Botão de velocidade do tempo
    if (sv_run.phase == SV_PLAYING)
    {
        Rectangle button = sv_speed_button_rect();
        bool hot = sv_time_scale > 1;
        bool hover = CheckCollisionPointRec(GetMousePosition(), button);

        DrawRectangleRec(button, hot ? (Color){120, 40, 40, 230} : (Color){20, 20, 28, hover ? 230 : 170});
        DrawRectangleLinesEx(button, 2.0f * ui, hot ? (Color){255, 120, 100, 255} : (Color){160, 160, 175, 255});
        snprintf(text, sizeof(text), "TEMPO  x%d  [TAB]", sv_time_scale);
        sv_text_centered(text, button.x + button.width / 2.0f, button.y + (button.height - SPEED_BUTTON_TEXT_SIZE * ui) / 2.0f - 2.0f * ui, SPEED_BUTTON_TEXT_SIZE * ui, WHITE);
    }

    // Poderes e contadores, na linha abaixo da barra de XP.
    // Solo: poderes à esquerda e contadores à direita.
    // Dupla: os poderes do J1 à esquerda e os do J2 espelhados à direita, e cada um com o seu
    // Banco de Horas e abates logo ao lado dos próprios poderes, virado para o centro.
    if (sv_run.duo)
    {
        SvPlayer *j1 = sv_duo_player(0), *j2 = sv_duo_player(1);
        float powers = (SV_MAX_WEAPONS * (HUD_SLOT + HUD_SLOT_GAP) - HUD_SLOT_GAP) * ui;
        float space = 24.0f * ui;

        draw_power_slots(j1, pad, HUD_ROW_Y * ui, false, HUD_SLOT * ui, HUD_SLOT_SMALL * ui, NULL);
        draw_power_slots(j2, w - pad, HUD_ROW_Y * ui, true, HUD_SLOT * ui, HUD_SLOT_SMALL * ui, NULL);
        draw_counters(j1->stats.coins, j1->stats.kills, pad + powers + space, 0.0f, HUD_ROW_Y * ui);
        draw_counters(j2->stats.coins, j2->stats.kills, -1.0f, w - pad - powers - space, HUD_ROW_Y * ui);
    }
    else
    {
        draw_power_slots(p, pad, HUD_ROW_Y * ui, false, HUD_SLOT * ui, HUD_SLOT_SMALL * ui, NULL);
        draw_counters(sv_run.coins, sv_run.kills, -1.0f, w - pad, HUD_ROW_Y * ui);
    }

    // Barra do chefe: logo abaixo do ato (que termina em 106), no centro, sem encostar em nada do HUD
    if (sv_run.boss.active)
    {
        SvBoss *b = &sv_run.boss;
        float bar_w = fminf(w * 0.5f, 900.0f * ui);
        float top = 118.0f * ui;

        sv_text_centered(sv_boss_name(b->id), w / 2.0f, top, 28.0f * ui, (Color){255, 120, 110, 255});
        draw_bar(w / 2.0f - bar_w / 2.0f, top + 36.0f * ui, bar_w, 14.0f * ui, b->hp / b->max_hp, (Color){180, 20, 40, 255});
        sv_draw_prova_bar_shield(w / 2.0f - bar_w / 2.0f, top + 36.0f * ui, bar_w, 14.0f * ui, ui);   // Renê: piso e escudo na barra
        if (b->id == BOSS_IARA)
        {
            sv_draw_iara_shield(w / 2.0f - bar_w / 2.0f, top + 36.0f * ui, bar_w, 14.0f * ui, ui);
            sv_draw_iara_bar(w, ui, top + 56.0f * ui);
        }
        if (b->id == BOSS_RENE)
        {
            // Indicador mínimo; a interface nova redesenha a barra com escudos, cadeia, janela e fúria (sv_boss_shields, sv_boss_chain_*)
            if (sv_boss_window_rearm_left() > 0.0f) snprintf(text, sizeof(text), "ESCUDOS %d  VULNERÁVEL DE NOVO EM %d s%s", b->shields, (int)ceilf(sv_boss_window_rearm_left()), sv_boss_in_rage() ? "  FÚRIA" : "");
            else snprintf(text, sizeof(text), "ESCUDOS %d%s%s", b->shields, sv_boss_window_open() ? "  VULNERÁVEL" : "", sv_boss_in_rage() ? "  FÚRIA" : "");
            sv_text_centered(text, w / 2.0f, top + 56.0f * ui, 20.0f * ui, sv_boss_window_open() ? (Color){120, 240, 150, 255} : (Color){190, 200, 255, 255});
        }
        else if (b->id != BOSS_IARA && (sv_boss_window_open() || sv_boss_in_rage() || sv_boss_window_rearm_left() > 0.0f))
        {
            // Indicador mínimo; a interface nova redesenha a barra com a janela e a fúria (sv_boss_window_left, sv_boss_in_rage)
            if (sv_boss_window_open()) snprintf(text, sizeof(text), "VULNERÁVEL %.1fs%s", sv_boss_window_left(), sv_boss_in_rage() ? "  FÚRIA" : "");
            else if (sv_boss_window_rearm_left() > 0.0f) snprintf(text, sizeof(text), "VULNERÁVEL DE NOVO EM %d s%s", (int)ceilf(sv_boss_window_rearm_left()), sv_boss_in_rage() ? "  FÚRIA" : "");
            else snprintf(text, sizeof(text), "FÚRIA");
            sv_text_centered(text, w / 2.0f, top + 56.0f * ui, 20.0f * ui, sv_boss_window_open() ? (Color){120, 240, 150, 255} : (Color){255, 140, 80, 255});
        }
        draw_offscreen_boss_arrow(camera);
        if (b->id == BOSS_IARA)
        {
            sv_draw_iara_arrows(camera);
            sv_draw_iara_hint(w, h, ui);
        }
    }
    draw_offscreen_partner_arrow(camera);

    // Aviso grande
    if (sv_run.banner > 0.0f && sv_run.banner_text)
    {
        float alpha = sv_run.banner > 0.6f ? 1.0f : sv_run.banner / 0.6f;

        sv_text_centered(sv_run.banner_text, w / 2.0f, h * 0.28f, 90.0f * ui, (Color){230, 40, 50, (unsigned char)(255 * alpha)});
    }

    // Efeitos de estado
    if (sv_run.duo)
    {
        for (int k = 0; k < SV_DUO_PLAYERS; k++)
        {
            SvPlayer *q = sv_duo_player(k);

            if (q->invert > 0.0f) sv_text_centered(k == 0 ? "J1: CONTROLES INVERTIDOS" : "J2: CONTROLES INVERTIDOS", w / 2.0f, h * 0.2f + (float)k * 80.0f * ui, 34.0f * ui, (Color){255, 120, 255, 255});
            if (q->root > 0.0f) sv_text_centered(k == 0 ? "J1: PRESO" : "J2: PRESO", w / 2.0f, h * 0.2f + 40.0f * ui + (float)k * 80.0f * ui, 34.0f * ui, (Color){150, 170, 255, 255});
        }
    }
    else
    {
        if (p->invert > 0.0f) sv_text_centered("CONTROLES INVERTIDOS", w / 2.0f, h * 0.2f, 34.0f * ui, (Color){255, 120, 255, 255});
        if (p->root > 0.0f) sv_text_centered("PRESO", w / 2.0f, h * 0.2f + 40.0f * ui, 34.0f * ui, (Color){150, 170, 255, 255});
    }

    // Pouca vida: a borda da tela fica vermelha (na dupla, se alguém de pé estiver mal ou tiver caído)
    if (sv_run.duo)
    {
        bool danger = false;

        for (int k = 0; k < SV_DUO_PLAYERS; k++)
        {
            SvPlayer *q = sv_duo_player(k);

            if (q->down || q->hp < q->max_hp * 0.3f) danger = true;
        }
        if (danger)
        {
            unsigned char alpha = (unsigned char)(40 + 30 * sinf(sv_run.time * 6.0f));

            DrawRectangleLinesEx((Rectangle){0, 0, w, h}, 18.0f * ui, (Color){200, 0, 20, alpha});
        }
    }
    else if (p->hp < p->max_hp * 0.3f)
    {
        unsigned char alpha = (unsigned char)(40 + 30 * sinf(sv_run.time * 6.0f));

        DrawRectangleLinesEx((Rectangle){0, 0, w, h}, 18.0f * ui, (Color){200, 0, 20, alpha});
    }
}

// Dupla: quando a câmera troca de alvo (o meio dos dois <-> quem ficou de pé), ela desliza até o alvo
// novo em vez de pular. Guarda a distância que falta e a desconta aos poucos; fora das trocas ela
// segue o alvo exatamente, como antes.
#define CAMERA_SWITCH_SPEED 6.0f   // Quanto maior, mais rápido ela chega (fração por segundo, em escala exponencial)

static Vector2 duo_camera_focus(void)
{
    static Vector2 last_target = {0};
    static Vector2 pending = {0};
    static int last_mode = -2;
    static float last_time = -1.0f;
    Vector2 focus = sv_duo_focus();
    int mode = sv_duo_focus_player();
    float dt = GetFrameTime();

    // Solo ou partida nova: sem deslize
    if (!sv_run.duo || sv_run.time < last_time || last_mode == -2)
    {
        pending = (Vector2){0};
        last_mode = mode;
    }
    else if (mode != last_mode)
    {
        pending = Vector2Subtract(last_target, focus);   // Começa de onde a câmera estava
        last_mode = mode;
    }

    pending = Vector2Scale(pending, expf(-CAMERA_SWITCH_SPEED * dt));
    if (Vector2Length(pending) < 0.5f) pending = (Vector2){0};

    last_time = sv_run.time;
    last_target = Vector2Add(focus, pending);
    return last_target;
}

void sv_render_game(void)
{
    Camera2D camera = {0};
    float shake = sv_run.shake > 0.0f ? sv_run.shake * 18.0f : 0.0f;

    // Câmera mais aberta: aparecem 720 unidades de mundo na altura
    camera.zoom = GetScreenHeight() / 720.0f;
    if (camera.zoom < 0.75f) camera.zoom = 0.75f;
    camera.offset = (Vector2){GetScreenWidth() / 2.0f, GetScreenHeight() / 2.0f};
    {
        // No solo, a posição do jogador; na dupla, o meio entre os dois, ou quem ficou de pé se o outro caiu
        Vector2 focus = duo_camera_focus();

        camera.target = (Vector2){focus.x + sinf(sv_run.time * 90.0f) * shake, focus.y + cosf(sv_run.time * 80.0f) * shake};
    }

    // A câmera não mostra o vazio fora do mapa
    {
        float half_w = GetScreenWidth() / 2.0f / camera.zoom;
        float half_h = GetScreenHeight() / 2.0f / camera.zoom;

        if (SV_WORLD_W > half_w * 2.0f) camera.target.x = Clamp(camera.target.x, half_w, SV_WORLD_W - half_w);
        if (SV_WORLD_H > half_h * 2.0f) camera.target.y = Clamp(camera.target.y, half_h, SV_WORLD_H - half_h);
    }

    ClearBackground((Color){6, 3, 8, 255});

    prepare_marca_layer(camera);   // Antes da câmera do mundo: pinta a camada do Marca-texto fora da tela
    BeginMode2D(camera);
    draw_background(camera);
    draw_gems();
    draw_zones(camera);
    for (int i = 0; i < SV_MAX_HAZARDS; i++)
    {
        if (sv_run.hazards[i].alive && sv_run.hazards[i].kind != HZ_PROJ) draw_hazard(&sv_run.hazards[i]);
    }
    draw_event_marks();
    draw_tabela_floor();
    sv_draw_prova_floor(camera);
    sv_draw_iara_floor();
    draw_world_objects(camera);
    if (sv_run.boss.active) sv_draw_prova_board(sv_run.boss.pos);
    draw_shots();
    draw_lightning();
    draw_prompt_windows();
    for (int i = 0; i < SV_MAX_HAZARDS; i++)
    {
        if (sv_run.hazards[i].alive && sv_run.hazards[i].kind == HZ_PROJ) draw_hazard(&sv_run.hazards[i]);
    }
    sv_draw_iara_waves();
    draw_fx();
    draw_stamp_words();
    if (sv_debug_mode) sv_debug_draw_world();
    EndMode2D();

    sv_light_draw(camera);
    draw_glows(camera);
    sv_draw_iara_tint((float)GetScreenWidth(), (float)GetScreenHeight());
    draw_damage_texts(camera);
    draw_hud(camera);
    if (sv_debug_mode) sv_debug_draw_hud();
}

// -----------------------------------------------------------------------------
// Escolha de nível
// -----------------------------------------------------------------------------

Rectangle sv_levelup_card(int index)
{
    float ui = sv_ui();
    float card_w = SV_CARD_W * ui, card_h = SV_CARD_H * ui, gap = 30.0f * ui;
    float total = card_w * 3.0f + gap * 2.0f;
    // O grupo ficha + cartas fica centrado: as cartas andam metade da ficha para a direita
    float shift = (SV_FICHA_W + SV_FICHA_GAP) * ui / 2.0f;
    float x = (GetScreenWidth() - total) / 2.0f + shift + (float)index * (card_w + gap);
    float y = GetScreenHeight() / 2.0f - card_h / 2.0f + 60.0f * ui;

    return (Rectangle){x, y, card_w, card_h};
}

// Quebra o texto em linhas que cabem em width (mesma unidade de size). Devolve quantas linhas o texto tem,
// e preenche até max_lines delas.
static int wrap_text(const char *text, float size, float width, char lines[][SV_CARD_LINE_CHARS], int max_lines)
{
    int count = 0;
    char line[SV_CARD_LINE_CHARS] = {0};
    const char *cursor = text;

    while (*cursor)
    {
        char word[48];
        char trial[SV_CARD_LINE_CHARS];
        int wl = 0;

        while (*cursor == ' ') cursor++;
        while (*cursor && *cursor != ' ' && wl < 47) word[wl++] = *cursor++;
        word[wl] = '\0';
        if (wl == 0) break;

        snprintf(trial, sizeof(trial), line[0] ? "%s %s" : "%s%s", line, word);
        if (line[0] && sv_text_width(trial, size) > width)
        {
            if (count < max_lines) snprintf(lines[count], SV_CARD_LINE_CHARS, "%s", line);
            count++;
            snprintf(line, sizeof(line), "%s", word);
        }
        else
        {
            snprintf(line, sizeof(line), "%s", trial);
        }
    }
    if (line[0])
    {
        if (count < max_lines) snprintf(lines[count], SV_CARD_LINE_CHARS, "%s", line);
        count++;
    }
    return count;
}

// Diminui o texto até ele caber na largura, sem passar de um mínimo.
static float fit_text_size(const char *text, float size, float width, float min_size)
{
    while (size > min_size && sv_text_width(text, size) > width) size -= 1.0f;
    return size;
}

void sv_levelup_layout(const SvChoice *choice, SvCardLayout *layout)
{
    char changes[SV_CHOICE_LINES][96];
    char lines[SV_CARD_MAX_DESC_LINES][SV_CARD_LINE_CHARS];
    int change_count = sv_choice_lines(choice, changes);
    float desc_width = SV_CARD_W - 2.0f * SV_CARD_DESC_MARGIN;

    layout->title_size = fit_text_size(sv_choice_title(choice), SV_CARD_TITLE_SIZE, SV_CARD_W - 2.0f * SV_CARD_TEXT_MARGIN, SV_CARD_TITLE_MIN);
    layout->change_count = change_count;
    layout->change_size = SV_CARD_CHANGE_SIZE;
    layout->desc_size = SV_CARD_DESC_SIZE;

    // A descrição encolhe até ela e as linhas de "de -> para" caberem juntas dentro da carta
    for (;;)
    {
        layout->desc_lines = wrap_text(sv_choice_text(choice), layout->desc_size, desc_width, lines, SV_CARD_MAX_DESC_LINES);
        layout->divider_y = SV_CARD_DESC_Y + layout->desc_lines * layout->desc_size * 1.15f + SV_CARD_GAP;
        layout->changes_y = layout->divider_y + SV_CARD_GAP;
        layout->bottom = layout->changes_y + change_count * SV_CARD_CHANGE_STEP;
        if (layout->bottom <= SV_CARD_H - SV_CARD_BOTTOM_MARGIN || layout->desc_size <= SV_CARD_DESC_MIN) break;
        layout->desc_size -= 1.0f;
    }
}

// Ficha do funcionário: os atributos de quem escolhe (o jogador em cena), à esquerda das cartas.
// A carta em foco acende em verde a linha que ela muda, com "de -> para", e o poder que ela sobe.
static void draw_ficha(const SvChoice *focus)
{
    SvPlayer *p = &sv_run.player;
    float ui = sv_ui();
    Rectangle first = sv_levelup_card(0);
    Rectangle panel = {first.x - (SV_FICHA_W + SV_FICHA_GAP) * ui, first.y - SV_FICHA_TOP * ui, SV_FICHA_W * ui, first.height + SV_FICHA_TOP * ui};
    float pad = 14.0f * ui;
    float inner = panel.width - pad * 2.0f;
    float row_size = 20.0f * ui, step = 25.0f * ui;
    int lit = focus ? sv_choice_stat(focus) : -1;
    Color accent = sv_run.duo ? duo_colors[sv_run.chooser] : (Color){230, 40, 50, 255};
    float y;
    char text[64];

    DrawRectangleRec(panel, (Color){18, 10, 24, 240});
    DrawRectangleLinesEx(panel, 2.0f * ui, (Color){110, 70, 90, 255});

    // Cabeçalho: retrato, nome e "ficha do funcionário"
    {
        float box = 64.0f * ui;
        Rectangle portrait = {panel.x + pad, panel.y + pad, box, box};

        DrawRectangleRec(portrait, (Color){6, 3, 10, 255});
        DrawRectangleLinesEx(portrait, 2.0f * ui, accent);
        if (sv_run.duo) sv_use_player_slot(sv_run.chooser);
        sv_draw_player(SOUTH, 0, (Vector2){portrait.x + box / 2.0f, portrait.y + box / 2.0f}, box * 0.9f / (float)CHARACTER_BASE_SIZE, WHITE);
        if (sv_run.duo) sv_use_player_slot(0);

        sv_text(sv_character(p->character)->name, portrait.x + box + 12.0f * ui, portrait.y + 2.0f * ui, 30.0f * ui, WHITE);
        if (sv_run.duo) snprintf(text, sizeof(text), "J%d · FICHA DO FUNCIONÁRIO", sv_run.chooser + 1);
        else snprintf(text, sizeof(text), "FICHA DO FUNCIONÁRIO");
        sv_text(text, portrait.x + box + 12.0f * ui, portrait.y + 36.0f * ui, fit_text_size(text, 17.0f * ui, inner - box - 12.0f * ui, 12.0f * ui), accent);
        y = portrait.y + box + 14.0f * ui;
    }

    // Atributos, por grupo
    for (int group = 0; group < SV_STAT_GROUPS; group++)
    {
        sv_text(sv_stat_group_name(group), panel.x + pad, y, 19.0f * ui, (Color){255, 214, 80, 255});
        y += 24.0f * ui;
        for (int s = 0; s < SV_STAT_COUNT; s++)
        {
            char value[32], after[32];
            bool active, is_lit;
            Color label_color, value_color;
            float size;

            if (sv_stat_group((SvStat)s) != group) continue;
            active = sv_stat_value((SvStat)s, value, sizeof(value));
            is_lit = s == lit && sv_stat_preview(focus, (SvStat)s, after, sizeof(after));
            if (is_lit)
            {
                snprintf(text, sizeof(text), "%s -> %s", value, after);
                DrawRectangle((int)(panel.x + 6.0f * ui), (int)(y - 2.0f * ui), (int)(panel.width - 12.0f * ui), (int)step, (Color){30, 90, 45, 170});
                label_color = value_color = COLOR_FICHA_GREEN;
            }
            else
            {
                snprintf(text, sizeof(text), "%s", value);
                label_color = active ? (Color){220, 210, 225, 255} : (Color){110, 105, 120, 255};
                value_color = active ? WHITE : (Color){110, 105, 120, 255};
            }
            // O valor manda: ele cabe primeiro, e o rótulo usa o espaço que sobra à esquerda
            size = fit_text_size(text, row_size, inner * (is_lit ? 0.62f : 0.45f), 12.0f * ui);
            sv_text(text, panel.x + panel.width - pad - sv_text_width(text, size), y + (row_size - size) / 2.0f, size, value_color);
            {
                float label_size = fit_text_size(sv_stat_label((SvStat)s), row_size, inner - sv_text_width(text, size) - 12.0f * ui, 13.0f * ui);

                sv_text(sv_stat_label((SvStat)s), panel.x + pad, y + (row_size - label_size) / 2.0f, label_size, label_color);
            }
            y += step;
        }
        y += 8.0f * ui;
    }

    // Poderes que já tem (e o que a carta em foco sobe ou traz)
    sv_text("PODERES", panel.x + pad, y, 19.0f * ui, (Color){255, 214, 80, 255});
    y += 26.0f * ui;
    {
        float big = (inner - (SV_MAX_WEAPONS - 1) * HUD_SLOT_GAP * ui) / (float)SV_MAX_WEAPONS;

        if (big > 42.0f * ui) big = 42.0f * ui;
        draw_power_slots(p, panel.x + pad, y, false, big, big * 0.8f, focus);
    }
}

void sv_render_levelup(int selected)
{
    float ui = sv_ui();
    Rectangle first = sv_levelup_card(0), last = sv_levelup_card(2);
    float center = (first.x + last.x + last.width) / 2.0f;   // Títulos centrados sobre as cartas, não sobre a tela inteira

    DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(), (Color){4, 0, 8, 200});
    draw_xp_strip();   // A barra de XP continua visível, por cima do escurecimento
    if (sv_run.duo) sv_text_centered(sv_run.chooser == 0 ? "NOVO NÍVEL: JOGADOR 1 ESCOLHE" : "NOVO NÍVEL: JOGADOR 2 ESCOLHE", center, GetScreenHeight() / 2.0f - 340.0f * ui, 70.0f * ui, duo_colors[sv_run.chooser]);
    else sv_text_centered("NOVO NÍVEL", center, GetScreenHeight() / 2.0f - 340.0f * ui, 70.0f * ui, (Color){230, 40, 50, 255});
    sv_text_centered("Escolha um poder. Setas ou 1, 2, 3 e Enter.", center, GetScreenHeight() / 2.0f - 260.0f * ui, 28.0f * ui, (Color){210, 200, 210, 255});
    draw_ficha(selected >= 0 && selected < sv_run.choice_count ? &sv_run.choices[selected] : NULL);

    for (int i = 0; i < sv_run.choice_count; i++)
    {
        Rectangle card = sv_levelup_card(i);
        SvChoice *c = &sv_run.choices[i];
        SvCardLayout layout;
        bool is_selected = i == selected;
        int level = sv_choice_level(c);
        float center = card.x + card.width / 2.0f;
        char text[64];
        bool rescue = c->kind == 7;
        Color desc_color = rescue ? (Color){200, 208, 222, 255} : (Color){170, 165, 178, 255};
        Color divider_color = (Color){110, 70, 90, 255};

        sv_levelup_layout(c, &layout);

        if (rescue)
        {
            // Carta Socorro: toda na cor de quem ela levanta (fundo escuro dessa cor, faixa no alto e borda),
            // para se destacar das outras. Escolhida, a borda fica branca, que aparece sobre o vermelho e o azul
            Color partner = duo_colors[c->id];
            float shade = is_selected ? 0.34f : 0.22f;
            float band_h = 30.0f * ui;

            DrawRectangleRec(card, (Color){(unsigned char)(partner.r * shade), (unsigned char)(partner.g * shade), (unsigned char)(partner.b * shade), 245});
            DrawRectangleRec((Rectangle){card.x, card.y, card.width, band_h}, partner);
            sv_text_centered("PARCEIRO CAÍDO", card.x + card.width / 2.0f, card.y + (band_h - 20.0f * ui) / 2.0f, 20.0f * ui,
                             (Color){(unsigned char)(partner.r * 0.15f), (unsigned char)(partner.g * 0.15f), (unsigned char)(partner.b * 0.15f), 255});
            DrawRectangleLinesEx(card, (is_selected ? 6.0f : 4.0f) * ui, is_selected ? WHITE : partner);
            divider_color = (Color){(unsigned char)(partner.r * 0.55f), (unsigned char)(partner.g * 0.55f), (unsigned char)(partner.b * 0.55f), 255};
        }
        else
        {
            DrawRectangleRec(card, is_selected ? (Color){60, 14, 24, 245} : (Color){24, 12, 28, 235});
            DrawRectangleLinesEx(card, is_selected ? 5.0f * ui : 2.0f * ui, is_selected ? (Color){240, 50, 60, 255} : (Color){110, 70, 90, 255});
        }

        sv_draw(sv_choice_icon(c), anim_frame(GetTime(), 4.0f) % 4, (Vector2){center, card.y + SV_CARD_ICON_Y * ui}, 4.0f * ui, 0.0f, false, WHITE);
        sv_text_centered(sv_choice_title(c), center, card.y + SV_CARD_TITLE_Y * ui, layout.title_size * ui, WHITE);

        if (rescue) snprintf(text, sizeof(text), "RESGATE");
        else if (c->kind == 0 || c->kind == 2) snprintf(text, sizeof(text), "NOVO");
        else if (level > 0) snprintf(text, sizeof(text), "NÍVEL %d", level);
        else snprintf(text, sizeof(text), "BÔNUS");
        sv_text_centered(text, center, card.y + SV_CARD_TAG_Y * ui, SV_CARD_TAG_SIZE * ui, (Color){255, 214, 80, 255});

        // Descrição, linha por linha
        {
            char lines[SV_CARD_MAX_DESC_LINES][SV_CARD_LINE_CHARS];
            int count = wrap_text(sv_choice_text(c), layout.desc_size * ui, (SV_CARD_W - 2.0f * SV_CARD_DESC_MARGIN) * ui, lines, SV_CARD_MAX_DESC_LINES);

            if (count > SV_CARD_MAX_DESC_LINES) count = SV_CARD_MAX_DESC_LINES;
            for (int k = 0; k < count; k++)
            {
                sv_text_centered(lines[k], center, card.y + (SV_CARD_DESC_Y + (float)k * layout.desc_size * 1.15f) * ui, layout.desc_size * ui, desc_color);
            }
        }

        // O que muda: atributo, de -> para
        {
            char changes[SV_CHOICE_LINES][96];
            int n = sv_choice_lines(c, changes);

            DrawRectangle((int)(card.x + 20.0f * ui), (int)(card.y + layout.divider_y * ui), (int)(card.width - 40.0f * ui), (int)(2.0f * ui + 0.5f), divider_color);
            for (int k = 0; k < n; k++)
            {
                float size = fit_text_size(changes[k], layout.change_size * ui, card.width - 2.0f * SV_CARD_TEXT_MARGIN * ui, SV_CARD_CHANGE_MIN * ui);

                sv_text_centered(changes[k], center, card.y + (layout.changes_y + (float)k * SV_CARD_CHANGE_STEP) * ui, size, (Color){255, 226, 120, 255});
            }
        }

        snprintf(text, sizeof(text), "%d", i + 1);
        // Na carta Socorro o número fica sobre a faixa colorida: escuro, para dar contraste
        sv_text(text, card.x + 12.0f * ui, card.y + 6.0f * ui, 28.0f * ui, rescue ? (Color){20, 16, 24, 255} : (Color){150, 130, 150, 255});
    }
}
