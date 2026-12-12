#ifndef SV_RENDER_H
#define SV_RENDER_H

#include "raylib.h"
#include "sv_game.h"

/*
 * Desenho do Modo Sobrevivência: mundo (com câmera), interface da partida e escolha de nível.
 * Quem chama abre e fecha o quadro (begin_game_drawing / end_game_drawing).
 */

// Mundo e interface da partida.
void sv_render_game(void);

// A prova do Renê (sv_render_prova.c): o chão (casas coloridas do Renê e a grade do evento Tabela-Verdade, só o que a câmera vê) e o quadro
// com a sequência de cores, acima do chefe. As casas e o quadro não desenham nada se o chefe em cena não é o Renê.
void sv_draw_prova_floor(Camera2D camera);
void sv_draw_prova_board(Vector2 center);
// O neon das casas e o quadro da sequência, por cima dos inimigos, dos poderes e do escuro (chame depois da lanterna)
void sv_draw_prova_neon(Camera2D camera);

// A luta da IARA (sv_render_iara.c): chão (maré e terminais), reflexo e cópias da fúria, e o texto da barra do chefe.
// Não desenham nada se o chefe em cena não é a IARA.
void sv_draw_iara_floor(void);
void sv_draw_iara_reflection(Vector2 pos, int frame, bool flip);
void sv_draw_iara_clone(int index);
void sv_draw_iara_bar(float w, float ui, float y);
void sv_draw_iara_waves(void);                       // A Onda como uma faixa só (no mundo, junto dos projéteis)
void sv_draw_iara_shield(float x, float y, float w, float h, float ui);   // O escudo de água sobre a barra de vida
bool sv_offscreen_arrow(Camera2D camera, Vector2 world, Vector2 *arrow, float *angle);   // Onde fica a seta de um ponto fora da tela (falso se está na tela)
void sv_draw_iara_arrows(Camera2D camera);           // Setas na borda da tela para os terminais ligados fora de vista
void sv_draw_iara_hint(float w, float h, float ui);  // A dica de abertura da luta
void sv_draw_iara_tint(float w, float h);            // A tela azulada do aviso da Resposta Confiante e o clarão do pulso

// O escudo do Renê (sv_render_prova.c): na barra de vida, com o traço do piso, e pequeno sobre ele. Só desenham com o Renê em cena.
void sv_draw_prova_bar_shield(float bar_x, float bar_y, float bar_w, float bar_h, float ui);
void sv_draw_prova_boss_shield(Vector2 boss_pos);

// Escolha de poder ao subir de nível. selected é a carta destacada (0 a 2).
void sv_render_levelup(int selected);
Rectangle sv_levelup_card(int index);

// Medidas da carta de escolha, em pixels de referência (1080p): multiplicar por sv_ui() para a tela.
#define SV_CARD_W 360.0f
#define SV_CARD_H 560.0f
#define SV_CARD_ICON_Y 80.0f
#define SV_CARD_TITLE_Y 140.0f
#define SV_CARD_TITLE_SIZE 31.0f
#define SV_CARD_TITLE_MIN 20.0f
#define SV_CARD_TAG_Y 188.0f
#define SV_CARD_TAG_SIZE 25.0f
#define SV_CARD_DESC_Y 232.0f
#define SV_CARD_DESC_SIZE 21.0f
#define SV_CARD_DESC_MIN 15.0f
#define SV_CARD_DESC_MARGIN 16.0f
#define SV_CARD_TEXT_MARGIN 12.0f
#define SV_CARD_CHANGE_SIZE 23.0f
#define SV_CARD_CHANGE_MIN 14.0f
#define SV_CARD_CHANGE_STEP 28.0f
#define SV_CARD_GAP 10.0f
#define SV_FICHA_W 340.0f     // Ficha do funcionário, à esquerda das cartas
#define SV_FICHA_GAP 30.0f
#define SV_FICHA_TOP 130.0f   // Quanto a ficha sobe acima das cartas
#define SV_CARD_BOTTOM_MARGIN 16.0f
#define SV_CARD_MAX_DESC_LINES 8
#define SV_CARD_LINE_CHARS 260

// Onde cada parte do texto da carta fica (referência 1080p), calculado a partir do que a escolha diz.
typedef struct
{
    float title_size;   // Título, reduzido até caber na largura
    float desc_size;    // Descrição, reduzida até ela e as linhas de mudança caberem
    int desc_lines;
    float divider_y;    // Linha que separa a descrição do que muda
    float changes_y;
    float change_size;
    int change_count;
    float bottom;       // Onde termina a última linha de mudança
} SvCardLayout;

void sv_levelup_layout(const SvChoice *choice, SvCardLayout *layout);

// Texto no estilo do jogo. size é em pixels de tela.
void sv_text(const char *text, float x, float y, float size, Color color);
void sv_text_centered(const char *text, float center_x, float y, float size, Color color);
float sv_text_width(const char *text, float size);

// Fator de escala da interface do modo (1.0 em 1080p).
float sv_ui(void);

/** @brief Cor de cada jogador na dupla (0 vermelho, 1 azul), a mesma do HUD, das setas e dos nomes. */
Color sv_duo_color(int index);

/** @brief Retângulo do botão de velocidade do tempo no HUD (x1, x2, x3). */
Rectangle sv_speed_button_rect(void);

#endif // SV_RENDER_H
