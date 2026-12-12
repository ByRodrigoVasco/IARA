#include "raylib.h"
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>

#include "game_state.h"
#include "animations.h"
#include "macros.h"
#include "helper.h"
#include "accessibility.h"
#include "screen_style.h"
#include "fonts.h"
#include "controle.h"

// Largura do nome IARA em 1080p, como fração da imagem original.
#define IARA_NAME_SCALE_AT_REFERENCE 0.5f

static bool fade_in_animation_finished = false;

bool can_close_pre_menu_safely = false;

static float menu_loading_percent = 100.0f;   // Enquanto o menu carrega por trás da abertura, uma barra mostra quanto falta

void pre_menu_set_loading_percent(float percent)
{
    menu_loading_percent = percent;
}

// O jogador pediu para pular a abertura (tecla ou clique): a abertura some depressa em vez de esperar o fim
static bool skip_requested = false;

void pre_menu_request_skip(void)
{
    skip_requested = true;
}

static Color bg_color;
/*
ESTAMOS USANDO APENAS 1 COR DE TEXTURA PARA TODAS AS TEXTURAS DO PRE MENU.
ISSO ESTÁ SENDO FEITO POR QUE O "fade_in_texture" MODIFICARÁ A MESMA COR PARA AS DUAS TEXTURAS, E ASSIM, A ANIMAÇÃO SERÁ FEITA PARA AMBAS TEXTURAS AO MESMO TEMPO.
*/
static Color textures_color = {255, 255, 255, 0};

static Texture2D bg_office_texture;
static Texture2D iara_name_texture;

void initialize_pre_menu_textures(void)
{
    bg_color = GetColor(BG_COLOR_HEX);
    skip_requested = false;
    fade_in_animation_finished = false;
    can_close_pre_menu_safely = false;
    textures_color.a = 0;

    // O menu usa as mesmas duas imagens: elas carregam aqui e o menu só pega as que já estão na memória
    bg_office_texture = acquire_smooth_texture("code/assets/sprites/tela-inicial/escritorio-tela-inicial.png");
    iara_name_texture = acquire_smooth_texture("code/assets/sprites/tela-inicial/iara-nome.png");
}

// Desenha o fundo cobrindo a janela e o nome IARA centralizado, conforme o tamanho atual da janela.
static void draw_pre_menu_textures(void)
{
    // A ordem IMPORTA!! Quem ficará em cima de quem depende disso. Ou seja, Background tem que ir primeiro, depois os textos.
    draw_texture_cover(bg_office_texture, (Rectangle){0, 0, (float)GetScreenWidth(), (float)GetScreenHeight()}, textures_color);

    float name_scale = IARA_NAME_SCALE_AT_REFERENCE * get_ui_scale();
    float name_width = iara_name_texture.width * name_scale;
    float name_height = iara_name_texture.height * name_scale;
    Rectangle name_source = {0, 0, (float)iara_name_texture.width, (float)iara_name_texture.height};
    Rectangle name_dest = {(GetScreenWidth() - name_width) / 2.0f, (GetScreenHeight() - name_height) / 2.0f, name_width, name_height};

    DrawTexturePro(iara_name_texture, name_source, name_dest, (Vector2){0, 0}, 0.0f, textures_color);
}

void close_pre_menu(void)
{
    // PODE FECHAR APENAS DEPOIS DA ANIMAÇÃO TERMINAR.
    fade_out_texture(skip_requested ? 40 : 10, &textures_color, &can_close_pre_menu_safely);
}

void render_pre_menu(void)
{
    // Qualquer tecla (menos o F11, que troca a tela cheia) ou clique pula a abertura
    for (int key = GetKeyPressed(); key != 0; key = GetKeyPressed())
    {
        if (key != KEY_F11) skip_requested = true;
    }
    if (controle_clique_pressionado() || IsMouseButtonPressed(MOUSE_BUTTON_RIGHT) ||
        acao_pressionada(ACAO_CONFIRMAR) || acao_pressionada(ACAO_VOLTAR) ||
        acao_pressionada(ACAO_PAUSAR) || acao_pressionada(ACAO_INTERAGIR))
    {
        skip_requested = true;
    }
    if (skip_requested) fade_in_animation_finished = true;

    if (fade_in_animation_finished)
    {
        close_pre_menu();
    }
    else
    {
        fade_in_texture(DEFAULT_FADE_SPEED, &textures_color, &fade_in_animation_finished);
    }

    begin_game_drawing();
    ClearBackground(bg_color);

    draw_pre_menu_textures();
    if (menu_loading_percent < 100.0f) style_progress_small(menu_loading_percent);

    // O jogador precisa saber que dá para pular
    {
        const char *hint = "Aperte qualquer tecla para pular";
        float hint_size = DEFAULT_TEXT_FONT_SIZE * 0.8f * get_ui_scale();
        Vector2 hint_measure = MeasureTextEx(default_game_font, hint, hint_size, hint_size * 0.06f);

        DrawTextEx(default_game_font, hint, (Vector2){(GetScreenWidth() - hint_measure.x) / 2.0f, GetScreenHeight() - hint_measure.y - 24.0f * get_ui_scale()}, hint_size, hint_size * 0.06f, (Color){200, 192, 206, (unsigned char)(textures_color.a * 0.7f)});
    }

    end_game_drawing();
}

void unload_pre_menu_textures(void)
{
    release_smooth_texture(bg_office_texture);
    release_smooth_texture(iara_name_texture);

    // Zeradas: devolver de novo (a abertura pode ser descarregada pelo menu e pelo encerramento) não conta duas vezes
    bg_office_texture = (Texture2D){0};
    iara_name_texture = (Texture2D){0};
}
