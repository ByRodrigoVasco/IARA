/*
 * Testes do suporte a controle (PS4 DualShock 4, PS5 DualSense e Steam Input):
 * direcionais, analógico esquerdo, repetição, múltiplos slots, proteção contra cursor
 * parado, busca de saves e navegação em todos os menus da Sobrevivência e da Campanha.
 *
 * Compilar e rodar: tools/tests/run_tests.ps1
 */

#include <stdio.h>
#include <string.h>
#include <stdbool.h>
#include <math.h>

#include "raylib.h"
#include "janela_de_teste.h"
#include "controle.h"

#include "accessibility.h"
#include "confirm_dialog.h"
#include "fonts.h"
#include "help.h"
#include "notice.h"
#include "pause_menu.h"
#include "button.h"
#include "save_slots.h"
#include "save_select.h"

/* Globais definidas por main.c */
unsigned int screen_width = 0;
unsigned int screen_height = 0;
unsigned int middle_screen_x = 0;
unsigned int middle_screen_y = 0;

/* ------------------------------------------------------------------------ */
/* Simulador de controle, teclado, mouse e relógio de quadro                */
/* ------------------------------------------------------------------------ */

#define SIM_SLOTS 4
#define SIM_BOTOES 32
#define SIM_EIXOS 6

static bool sim_conectado[SIM_SLOTS];
static bool sim_botao[SIM_SLOTS][SIM_BOTOES];
static float sim_eixo[SIM_SLOTS][SIM_EIXOS];
static float sim_dt = 0.016f;
static int sim_tecla_pressionada = -1;
static int sim_tecla_segurada = -1;
static Vector2 sim_mouse_pos = {640.0f, 360.0f};
static Vector2 sim_mouse_delta = {0.0f, 0.0f};

static void limpar_simulacao(void)
{
    memset(sim_conectado, 0, sizeof(sim_conectado));
    memset(sim_botao, 0, sizeof(sim_botao));
    memset(sim_eixo, 0, sizeof(sim_eixo));
    sim_dt = 0.016f;
    sim_tecla_pressionada = -1;
    sim_tecla_segurada = -1;
    sim_mouse_pos = (Vector2){640.0f, 360.0f};
    sim_mouse_delta = (Vector2){0.0f, 0.0f};
    controle_reiniciar_jogadores();   // Cada caso começa sem controle de jogador nenhum
}

static bool sim_is_gamepad_available(int i)
{
    return i >= 0 && i < SIM_SLOTS && sim_conectado[i];
}

static const char *sim_get_gamepad_name(int i)
{
    if (!sim_is_gamepad_available(i)) return NULL;
    return i == 0 ? "PS4 DualShock 4 (HID)" : "DualSense Wireless Controller";
}

static bool sim_is_gamepad_button_down(int i, int b)
{
    return i >= 0 && i < SIM_SLOTS && b >= 0 && b < SIM_BOTOES && sim_conectado[i] && sim_botao[i][b];
}

static float sim_get_gamepad_axis(int i, int a)
{
    if (i < 0 || i >= SIM_SLOTS || a < 0 || a >= SIM_EIXOS || !sim_conectado[i]) return 0.0f;
    return sim_eixo[i][a];
}

static float sim_get_frame_time(void)
{
    return sim_dt;
}

static bool sim_is_key_pressed(int k)
{
    return k == sim_tecla_pressionada;
}

static bool sim_is_key_down(int k)
{
    return k == sim_tecla_segurada || k == sim_tecla_pressionada;
}

static Vector2 sim_get_mouse_pos(void)
{
    return sim_mouse_pos;
}

static Vector2 sim_get_mouse_delta(void)
{
    return sim_mouse_delta;
}

static void sim_set_mouse_pos(int x, int y)
{
    sim_mouse_pos = (Vector2){(float)x, (float)y};
}

#define IsGamepadAvailable(i) sim_is_gamepad_available(i)
#define GetGamepadName(i) sim_get_gamepad_name(i)
#define IsGamepadButtonDown(i, b) sim_is_gamepad_button_down(i, b)
#define GetGamepadAxisMovement(i, a) sim_get_gamepad_axis(i, a)
#define GetFrameTime() sim_get_frame_time()
#define IsKeyPressed(k) sim_is_key_pressed(k)
#define IsKeyDown(k) sim_is_key_down(k)
#define GetMousePosition() sim_get_mouse_pos()
#define GetMouseDelta() sim_get_mouse_delta()
#define SetMousePosition(x, y) sim_set_mouse_pos(x, y)
#define IsWindowFocused() true

#include "controle.c"
#include "pause_menu.c"
#include "confirm_dialog.c"
#include "help.c"
#include "button.c"
#include "save_select.c"
#define pause_selected sv_pause_selected
#include "survival.c"
#undef pause_selected

#undef IsGamepadAvailable
#undef GetGamepadName
#undef IsGamepadButtonDown
#undef GetGamepadAxisMovement
#undef GetFrameTime
#undef IsKeyPressed
#undef IsKeyDown
#undef GetMousePosition
#undef GetMouseDelta
#undef SetMousePosition
#undef IsWindowFocused

/* ------------------------------------------------------------------------ */
/* Casos de teste                                                           */
/* ------------------------------------------------------------------------ */

static int total_casos = 0;
static int casos_ok = 0;

static void checar(const char *id, const char *descricao, bool condicao)
{
    total_casos++;
    if (condicao) casos_ok++;
    printf("  [%s]  %-8s %s\n", condicao ? " OK " : "FALHA", id, descricao);
}

static void titulo(const char *texto)
{
    printf("\n  --- %s ---\n", texto);
}

static void quadro_limpo(void)
{
    memset(sim_botao, 0, sizeof(sim_botao));
    memset(sim_eixo, 0, sizeof(sim_eixo));
    sim_tecla_pressionada = -1;
    sim_tecla_segurada = -1;
    sim_mouse_delta = (Vector2){0.0f, 0.0f};
    controle_atualizar();
}

static void testar_nucleo_do_controle(void)
{
    titulo("Nucleo do controle: direcionais, analogico e Steam Input (CTRL-01 a CTRL-04)");

    limpar_simulacao();
    sim_conectado[0] = true;
    quadro_limpo();

    /* Toque na seta para baixo e repeticao ao segurar */
    sim_botao[0][GAMEPAD_BUTTON_LEFT_FACE_DOWN] = true;
    controle_atualizar();
    bool primeiro_toque = acao_pressionada(ACAO_BAIXO);

    controle_atualizar();
    bool nao_repetiu_cedo = !acao_pressionada(ACAO_BAIXO);

    bool repetiu_depois = false;
    for (int i = 0; i < 40; i++)
    {
        controle_atualizar();
        if (acao_pressionada(ACAO_BAIXO)) repetiu_depois = true;
    }

    quadro_limpo();
    sim_eixo[0][GAMEPAD_AXIS_LEFT_X] = 0.85f;
    controle_atualizar();
    bool analogico_direita = acao_pressionada(ACAO_DIREITA);

    checar("CTRL-01", "Setas e analogico esquerdo acionam as direcoes e repetem ao segurar",
           primeiro_toque && nao_repetiu_cedo && repetiu_depois && analogico_direita);

    /* Steam Input / multiplos slots: slot 0 parado e slot 1 ativo, depois ambos espelhados */
    limpar_simulacao();
    sim_conectado[0] = true;
    sim_conectado[1] = true;
    quadro_limpo();

    sim_botao[1][GAMEPAD_BUTTON_LEFT_FACE_RIGHT] = true;
    controle_atualizar();
    bool slot1_funcionou = acao_pressionada(ACAO_DIREITA) && controle_indice() == 1;

    quadro_limpo();
    sim_botao[0][GAMEPAD_BUTTON_RIGHT_FACE_DOWN] = true;
    sim_botao[1][GAMEPAD_BUTTON_RIGHT_FACE_DOWN] = true;
    controle_atualizar();
    bool confirmou_uma_vez = acao_pressionada(ACAO_CONFIRMAR);
    controle_atualizar();
    bool nao_duplicou = !acao_pressionada(ACAO_CONFIRMAR);

    checar("CTRL-02", "Multiplos slots (Steam Input) respondem no slot ativo sem duplicar toques",
           slot1_funcionou && confirmou_uma_vez && nao_duplicou);

    /* Campos de texto: letras e espaco do teclado nao disparam controle_acao_pressionada */
    quadro_limpo();
    sim_tecla_pressionada = KEY_S;
    controle_atualizar();
    bool ignorou_letra_s = !controle_acao_pressionada(ACAO_BAIXO);

    sim_tecla_pressionada = KEY_SPACE;
    controle_atualizar();
    bool ignorou_espaco = !controle_acao_pressionada(ACAO_CONFIRMAR);

    sim_tecla_pressionada = -1;
    sim_eixo[1][GAMEPAD_AXIS_LEFT_Y] = 0.9f;
    controle_atualizar();
    bool aceitou_controle = controle_acao_pressionada(ACAO_BAIXO);

    checar("CTRL-03", "Campos de texto ignoram letras/espaco do teclado mas aceitam o controle",
           ignorou_letra_s && ignorou_espaco && aceitou_controle);

    /* Pausar repeticao ao abrir menu com o analogico ja segurado */
    for (int i = 0; i < 40; i++) controle_atualizar();
    controle_pausar_repeticao();
    controle_atualizar();
    bool segurou_salto_imediato = !acao_pressionada(ACAO_BAIXO);
    quadro_limpo();

    checar("CTRL-04", "Pausar repeticao evita salto involuntario ao abrir menu durante movimento",
           segurou_salto_imediato);
}

static void testar_menus_e_cursor_parado(void)
{
    titulo("Menus gerais, cursor parado, ajuda inline e clique com X (CTRL-05 a CTRL-08)");

    limpar_simulacao();
    sim_conectado[0] = true;
    quadro_limpo();

    /* Pausa da campanha: mouse estacionado em CONTINUAR (opcao 0), jogador desce para SAIR PARA O MENU (1) e aperta X */
    begin_game_drawing();
    ClearBackground(BLACK);
    pause_menu_open();
    end_game_drawing();

    /* Posiciona o mouse exatamente sobre o botao 0 (CONTINUAR), sem mexer nele */
    sim_mouse_pos = (Vector2){640.0f, 720.0f * 0.36f + 20.0f};

    /* Quadro 1 da pausa consome pause_skip_frames */
    begin_game_drawing();
    pause_menu_update_and_draw();
    end_game_drawing();

    /* Desce para opcao 1 (SAIR PARA O MENU) com a seta do controle */
    sim_botao[0][GAMEPAD_BUTTON_LEFT_FACE_DOWN] = true;
    controle_atualizar();
    begin_game_drawing();
    pause_menu_update_and_draw();
    end_game_drawing();

    quadro_limpo();

    /* Aperta X: deve confirmar SAIR PARA O MENU (1), e nao clicar em CONTINUAR sob o mouse parado */
    sim_botao[0][GAMEPAD_BUTTON_RIGHT_FACE_DOWN] = true;
    controle_atualizar();
    begin_game_drawing();
    pause_action acao_pausa = pause_menu_update_and_draw();
    end_game_drawing();
    pause_menu_close();

    checar("CTRL-05", "Na pausa, apertar X confirma a opcao escolhida nas setas sem ser desviado pelo mouse parado",
           acao_pausa == PAUSE_TO_MENU);

    /* Ajuda inline aberta no mesmo quadro em que X foi pressionado (caso de COMO JOGAR na Sobrevivencia) */
    quadro_limpo();
    sim_botao[0][GAMEPAD_BUTTON_RIGHT_FACE_DOWN] = true;
    controle_atualizar();
    help_select_page(1);
    begin_game_drawing();
    bool fechou_no_mesmo_quadro = help_update_and_draw_panel();
    end_game_drawing();

    quadro_limpo();
    sim_botao[0][GAMEPAD_BUTTON_RIGHT_FACE_RIGHT] = true; /* Bola */
    controle_atualizar();
    begin_game_drawing();
    bool fechou_com_bola = help_update_and_draw_panel();
    end_game_drawing();

    checar("CTRL-06", "Ajuda inline nao fecha no quadro em que abriu com X e fecha com Bola",
           !fechou_no_mesmo_quadro && fechou_com_bola);

    /* Botao clicavel (mesa de triagem / computador): segurar e soltar X aciona is_clicked */
    quadro_limpo();
    Rectangle area_botao = {500.0f, 300.0f, 200.0f, 60.0f};
    sim_mouse_pos = (Vector2){600.0f, 330.0f};
    bool clicou = false;

    sim_botao[0][GAMEPAD_BUTTON_RIGHT_FACE_DOWN] = true;
    controle_atualizar();
    begin_game_drawing();
    draw_button(area_botao, "Enviar", 20.0f, LIGHTGRAY, true, &clicou);
    end_game_drawing();
    bool antes_de_soltar = !clicou;

    sim_botao[0][GAMEPAD_BUTTON_RIGHT_FACE_DOWN] = false;
    controle_atualizar();
    begin_game_drawing();
    draw_button(area_botao, "Enviar", 20.0f, LIGHTGRAY, true, &clicou);
    end_game_drawing();

    checar("CTRL-07", "Botoes do computador confirmam o clique ao soltar o X do controle",
           antes_de_soltar && clicou);

    /* Selecao de save da Sobrevivencia (com busca ativa): setas e analogico navegam a lista */
    quadro_limpo();
    initialize_save_select(SAVE_MODE_SURVIVAL);
    int linha_inicial = save_selected_row;

    sim_botao[0][GAMEPAD_BUTTON_LEFT_FACE_DOWN] = true;
    controle_atualizar();
    render_save_select();
    int linha_apos_seta = save_selected_row;

    quadro_limpo();
    sim_eixo[0][GAMEPAD_AXIS_LEFT_Y] = -0.9f;
    controle_atualizar();
    render_save_select();
    int linha_apos_analogico = save_selected_row;

    checar("CTRL-08", "Selecao de jogador da Sobrevivencia navega com setas e analogico do controle",
           linha_apos_seta != linha_inicial && linha_apos_analogico == linha_inicial);
}

static void testar_menus_da_sobrevivencia(void)
{
    titulo("Modo Sobrevivencia: hub, escolha de poder, pausa e segunda jogada (CTRL-09 a CTRL-12)");

    limpar_simulacao();
    sim_conectado[0] = true;
    quadro_limpo();

    /* Prepara o estado do modo sem precisar carregar texturas nem sons pesados */
    for (int i = 0; i < SPR_COUNT; i++) sv_sprites[i].frames = 1;
    sv_meta_set_path("build/tests/ctrl_survival.meta");
    remove("build/tests/ctrl_survival.meta");
    sv_meta_reset();
    loaded = true;
    duo = false;
    leave_to_menu = false;
    leave_to_saves = false;
    hub_help_open = false;
    screen = SCREEN_HUB;
    hub_selected = 0;

    /* 1. Menu do modo sobrevivencia (SCREEN_HUB) */
    sim_botao[0][GAMEPAD_BUTTON_LEFT_FACE_DOWN] = true;
    controle_atualizar();
    render_hub();
    bool hub_desceu_seta = (hub_selected == 1);

    quadro_limpo();
    sim_eixo[0][GAMEPAD_AXIS_LEFT_Y] = 0.9f;
    controle_atualizar();
    render_hub();
    bool hub_desceu_analogico = (hub_selected == 2);

    checar("CTRL-09", "Menu do Modo Sobrevivencia muda de opcao pelas setas e pelo analogico",
           hub_desceu_seta && hub_desceu_analogico);

    /* 2. Escolha de poder ao atingir novo nivel (SV_LEVELUP) */
    quadro_limpo();
    start_run();
    sv_run.phase = SV_LEVELUP;
    sv_run.choice_count = 3;
    sv_run.choices[0] = (SvChoice){0, 0};
    sv_run.choices[1] = (SvChoice){0, 1};
    sv_run.choices[2] = (SvChoice){0, 2};
    levelup_selected = 0;

    sim_botao[0][GAMEPAD_BUTTON_LEFT_FACE_RIGHT] = true;
    controle_atualizar();
    render_run();
    bool nivel_moveu_seta = (levelup_selected == 1);

    quadro_limpo();
    sim_eixo[0][GAMEPAD_AXIS_LEFT_X] = 0.9f;
    controle_atualizar();
    render_run();
    bool nivel_moveu_analogico = (levelup_selected == 2);

    quadro_limpo();
    sim_botao[0][GAMEPAD_BUTTON_RIGHT_FACE_DOWN] = true; /* X escolhe o poder */
    controle_atualizar();
    render_run();
    bool nivel_confirmou_x = (sv_run.phase == SV_PLAYING);

    checar("CTRL-10", "Escolha de poder no novo nivel navega pelas cartas e confirma com X",
           nivel_moveu_seta && nivel_moveu_analogico && nivel_confirmou_x);

    /* 3. Menu pausado da Sobrevivencia (SCREEN_PAUSE) */
    quadro_limpo();
    sim_botao[0][GAMEPAD_BUTTON_MIDDLE_RIGHT] = true; /* Options pausa */
    controle_atualizar();
    render_run();
    bool abriu_pausa = (screen == SCREEN_PAUSE && sv_pause_selected == 0);

    quadro_limpo();
    sim_botao[0][GAMEPAD_BUTTON_LEFT_FACE_DOWN] = true;
    controle_atualizar();
    render_pause();
    bool pausa_moveu_seta = (sv_pause_selected == 1);

    quadro_limpo();
    sim_eixo[0][GAMEPAD_AXIS_LEFT_Y] = 0.9f;
    controle_atualizar();
    render_pause();
    bool pausa_moveu_analogico = (sv_pause_selected == 2);

    checar("CTRL-11", "Menu pausado da Sobrevivencia abre no controle e navega pelas opcoes",
           abriu_pausa && pausa_moveu_seta && pausa_moveu_analogico);

    /* 4. Fim de partida (SCREEN_OVER) e menu na segunda jogada apos morrer */
    quadro_limpo();
    enter_over_screen();
    over_wait = OVER_INPUT_DELAY + 0.1f;

    sim_botao[0][GAMEPAD_BUTTON_LEFT_FACE_RIGHT] = true;
    controle_atualizar();
    render_over();
    bool over_moveu_direita = (over_selected == OVER_MAIN_MENU);

    quadro_limpo();
    sim_eixo[0][GAMEPAD_AXIS_LEFT_X] = -0.9f;
    controle_atualizar();
    render_over();
    bool over_voltou_esquerda = (over_selected == OVER_SURVIVAL_MENU);

    quadro_limpo();
    sim_botao[0][GAMEPAD_BUTTON_RIGHT_FACE_DOWN] = true; /* X volta ao menu da Sobrevivencia */
    controle_atualizar();
    render_over();
    bool voltou_ao_hub = (screen == SCREEN_HUB && hub_selected == 0);

    quadro_limpo();
    sim_botao[0][GAMEPAD_BUTTON_LEFT_FACE_DOWN] = true;
    controle_atualizar();
    render_hub();
    bool segunda_jogada_navega = (hub_selected == 1);

    /* 5. Personagens, Plano de Carreira (loja) e tela de Vitoria / Hora Extra */
    quadro_limpo();
    screen = SCREEN_CHARS;
    char_cursor = 0;
    sim_botao[0][GAMEPAD_BUTTON_LEFT_FACE_RIGHT] = true;
    controle_atualizar();
    render_characters();
    bool chars_moveu = (char_cursor == 1);

    quadro_limpo();
    screen = SCREEN_SHOP;
    shop_selected = 0;
    sim_eixo[0][GAMEPAD_AXIS_LEFT_Y] = 0.9f;
    controle_atualizar();
    render_shop();
    bool shop_moveu = (shop_selected == 1);

    quadro_limpo();
    enter_victory_screen();
    victory_wait = OVER_INPUT_DELAY + 0.1f;
    sim_botao[0][GAMEPAD_BUTTON_LEFT_FACE_DOWN] = true;
    controle_atualizar();
    render_victory();
    bool victory_moveu = (victory_selected == 1);

    remove("build/tests/ctrl_survival.meta");
    loaded = false;

    checar("CTRL-12", "Pos-morte e menu na segunda jogada continuam navegando normalmente no controle",
           over_moveu_direita && over_voltou_esquerda && voltou_ao_hub && segunda_jogada_navega);
    checar("CTRL-13", "Escolha de personagem, Plano de Carreira e tela de Hora Extra navegam no controle",
           chars_moveu && shop_moveu && victory_moveu);
}


/* Dupla: toques ao mesmo tempo, vez de cada um, dicas e nome do save */
static void testar_dupla_nas_telas(void)
{
    titulo("Dupla nas telas: toques, vez de escolher, dicas e nome (CTRL-20 a CTRL-23)");

    limpar_simulacao();
    controle_reiniciar_jogadores();
    sim_conectado[2] = true;
    quadro_limpo();
    sim_conectado[3] = true;
    quadro_limpo();

    /* Um segura o analogico enquanto o outro aperta: o toque nao se perde */
    quadro_limpo();
    sim_botao[2][GAMEPAD_BUTTON_LEFT_FACE_RIGHT] = true;
    controle_atualizar();
    for (int i = 0; i < 10; i++) controle_atualizar();
    sim_botao[3][GAMEPAD_BUTTON_LEFT_FACE_RIGHT] = true;
    controle_atualizar();
    checar("CTRL-20", "O toque de um jogador conta mesmo com o outro segurando a mesma direcao",
           acao_pressionada(ACAO_DIREITA) && acao_do_jogador_pressionada(1, ACAO_DIREITA) && !acao_do_jogador_pressionada(0, ACAO_DIREITA));

    /* Na carta de nivel so vale o controle de quem esta na vez */
    quadro_limpo();
    sim_botao[3][GAMEPAD_BUTTON_RIGHT_FACE_DOWN] = true;
    controle_atualizar();
    checar("CTRL-21", "O X de um jogador nao confirma a escolha do outro",
           acao_do_jogador_pressionada(1, ACAO_CONFIRMAR) && !acao_do_jogador_pressionada(0, ACAO_CONFIRMAR));

    /* As dicas mostram os botoes do controle em uso e voltam ao teclado sem ele */
    bool trocou = strcmp(controle_dica("SETAS: escolher    ENTER: confirmar    ESC: voltar"), "DIRECIONAL: escolher    X: confirmar    CÍRCULO: voltar") == 0;
    bool inteira = strcmp(controle_dica("ESCOLHER"), "ESCOLHER") == 0;
    checar("CTRL-22", "Dicas de tela mostram os botoes do controle quando ele esta em uso", trocou && inteira);

    /* Nome do save sem teclado */
    name_input[0] = '\0';
    quadro_limpo();
    sim_botao[2][GAMEPAD_BUTTON_LEFT_FACE_DOWN] = true;
    controle_atualizar();
    handle_name_pad();
    quadro_limpo();
    sim_botao[2][GAMEPAD_BUTTON_LEFT_FACE_DOWN] = true;
    controle_atualizar();
    handle_name_pad();
    quadro_limpo();
    sim_botao[2][GAMEPAD_BUTTON_LEFT_FACE_RIGHT] = true;
    controle_atualizar();
    handle_name_pad();
    checar("CTRL-23", "O nome do save pode ser escrito pelo controle", strcmp(name_input, "BA") == 0);
    name_input[0] = '\0';
    limpar_simulacao();
    controle_reiniciar_jogadores();
    quadro_limpo();
}

static void testar_dois_controles(void)
{
    titulo("Dois controles: Jogador 1, Jogador 2, aviso e queda (CTRL-14 a CTRL-19)");

    /* O primeiro controle que aparece é do Jogador 1, com aviso */
    limpar_simulacao();
    notice_clear();
    quadro_limpo();
    sim_conectado[2] = true;
    quadro_limpo();
    bool j1_no_slot_2 = controle_do_jogador(0) == 2 && controle_do_jogador(1) == -1;
    bool avisou_j1 = strstr(notice_text_now(), "Jogador 1 conectado") != NULL;

    /* Um segundo controle ligado depois entra direto como Jogador 2 */
    quadro_limpo();
    sim_conectado[0] = true;
    quadro_limpo();
    bool j2_no_slot_0 = controle_do_jogador(1) == 0 && controle_do_jogador(0) == 2;
    bool avisou_j2 = strstr(notice_text_now(), "Jogador 2 conectado") != NULL;

    checar("CTRL-14", "Primeiro controle vira o do Jogador 1 e o segundo o do Jogador 2, com aviso de conexao",
           j1_no_slot_2 && avisou_j1 && j2_no_slot_0 && avisou_j2);

    /* Cada boneco da dupla anda só com o seu controle, e o teclado continua valendo */
    quadro_limpo();
    sim_eixo[2][GAMEPAD_AXIS_LEFT_X] = 1.0f;
    controle_atualizar();
    Vector2 p1 = read_movement_p1();
    Vector2 p2 = read_movement_p2();
    bool so_j1_andou = p1.x > 0.5f && fabsf(p2.x) < 0.01f;

    quadro_limpo();
    sim_eixo[0][GAMEPAD_AXIS_LEFT_X] = -1.0f;
    controle_atualizar();
    p1 = read_movement_p1();
    p2 = read_movement_p2();
    bool so_j2_andou = p2.x < -0.5f && fabsf(p1.x) < 0.01f;

    quadro_limpo();
    sim_tecla_segurada = KEY_D;
    controle_atualizar();
    bool teclado_j1 = read_movement_p1().x > 0.5f;
    sim_tecla_segurada = KEY_LEFT;
    controle_atualizar();
    bool teclado_j2 = read_movement_p2().x < -0.5f;
    sim_tecla_segurada = -1;

    quadro_limpo();
    sim_eixo[2][GAMEPAD_AXIS_LEFT_Y] = 1.0f;
    controle_atualizar();
    bool solo_com_j1 = read_movement().y > 0.5f;
    sim_tecla_segurada = KEY_W;
    controle_atualizar();
    bool solo_teclado_junto = read_movement().y >= -0.01f;   /* W e o analógico para baixo se anulam: os dois contam */
    sim_tecla_segurada = -1;

    checar("CTRL-15", "Na dupla cada um anda so com o seu controle; teclado e controle valem juntos, no solo tambem",
           so_j1_andou && so_j2_andou && teclado_j1 && teclado_j2 && solo_com_j1 && solo_teclado_junto);

    /* Queda: o Jogador 2 perde o controle, a partida recebe o sinal só naquele quadro */
    quadro_limpo();
    sim_conectado[0] = false;
    quadro_limpo();
    bool caiu_agora = controle_jogador_caiu_agora(1) && !controle_jogador_caiu_agora(0);
    bool avisou_queda = strstr(notice_text_now(), "Jogador 2 desconectado") != NULL;
    quadro_limpo();
    bool sinal_unico = !controle_jogador_caiu_agora(1) && controle_jogador_sem_conexao(1);
    bool j1_intacto = controle_do_jogador(0) == 2;

    checar("CTRL-16", "Controle que cai avisa, marca o jogador sem conexao e da o sinal de pausa so uma vez",
           caiu_agora && avisou_queda && sinal_unico && j1_intacto);

    /* O controle volta em outro slot e continua sendo do Jogador 2 */
    sim_conectado[3] = true;
    quadro_limpo();
    bool voltou_j2 = controle_do_jogador(1) == 3 && !controle_jogador_sem_conexao(1);
    bool avisou_volta = strstr(notice_text_now(), "Jogador 2 reconectado") != NULL;

    checar("CTRL-17", "Controle que volta, mesmo em outro slot, continua com o jogador que o perdeu",
           voltou_j2 && avisou_volta);

    /* Dois slots que surgem juntos (Steam Input repetindo o mesmo controle): o repetido não
       vira Jogador 2; um segundo controle de verdade entra ao apertar um botão sozinho */
    limpar_simulacao();
    quadro_limpo();
    sim_conectado[0] = true;
    sim_conectado[1] = true;
    quadro_limpo();
    bool so_um_jogador = controle_do_jogador(0) == 0 && controle_do_jogador(1) == -1;

    sim_botao[0][GAMEPAD_BUTTON_RIGHT_FACE_DOWN] = true;
    sim_botao[1][GAMEPAD_BUTTON_RIGHT_FACE_DOWN] = true;
    controle_atualizar();
    bool espelho_nao_entrou = controle_do_jogador(1) == -1;

    quadro_limpo();
    sim_botao[1][GAMEPAD_BUTTON_RIGHT_FACE_UP] = true;
    controle_atualizar();
    bool entrou_ao_apertar = controle_do_jogador(1) == 1;

    checar("CTRL-18", "Slot repetido nao vira Jogador 2; segundo controle ja ligado entra ao apertar um botao",
           so_um_jogador && espelho_nao_entrou && entrou_ao_apertar);

    /* A partida pausa quando o controle de quem joga cai; no solo, o do Jogador 2 não conta */
    for (int i = 0; i < SPR_COUNT; i++) sv_sprites[i].frames = 1;
    sv_meta_set_path("build/tests/ctrl_dupla.meta");
    remove("build/tests/ctrl_dupla.meta");
    sv_meta_reset();
    loaded = true;
    leave_to_menu = false;
    leave_to_saves = false;

    limpar_simulacao();
    quadro_limpo();
    sim_conectado[0] = true;
    quadro_limpo();
    sim_conectado[1] = true;
    quadro_limpo();

    duo = true;
    start_run();
    sv_run.phase = SV_PLAYING;
    screen = SCREEN_RUN;
    sim_conectado[1] = false;
    quadro_limpo();
    render_run();
    bool dupla_pausou = screen == SCREEN_PAUSE && pause_lost_player == 1;

    sim_conectado[1] = true;
    quadro_limpo();
    bool voltou_na_pausa = controle_do_jogador(1) == 1 && screen == SCREEN_PAUSE;

    finish_run();
    duo = false;
    start_run();
    sv_run.phase = SV_PLAYING;
    screen = SCREEN_RUN;
    sim_conectado[1] = false;
    quadro_limpo();
    render_run();
    bool solo_ignorou_j2 = screen == SCREEN_RUN;

    sim_conectado[0] = false;
    quadro_limpo();
    render_run();
    bool solo_pausou_j1 = screen == SCREEN_PAUSE && pause_lost_player == 0;

    finish_run();
    remove("build/tests/ctrl_dupla.meta");
    loaded = false;
    screen = SCREEN_HUB;

    checar("CTRL-19", "Partida pausa quando o controle de quem joga cai (dupla: qualquer um; solo: so o do Jogador 1)",
           dupla_pausou && voltou_na_pausa && solo_ignorou_j2 && solo_pausou_j1);

    limpar_simulacao();
    quadro_limpo();
    notice_clear();
}

int main(void)
{
    SetTraceLogLevel(LOG_WARNING);

    abrir_janela_de_teste(1280, 720, "IARA - testes de controle");

    screen_width = GetScreenWidth();
    screen_height = GetScreenHeight();
    middle_screen_x = screen_width / 2;
    middle_screen_y = screen_height / 2;

    printf("\n========================================================================\n");
    printf(" IARA - TESTES DE CONTROLE (PS4, PS5 e Steam Input)\n");
    printf("========================================================================\n");

    initialize_fonts();
    save_slots_ensure_folders();

    testar_nucleo_do_controle();
    testar_menus_e_cursor_parado();
    testar_menus_da_sobrevivencia();
    testar_dois_controles();
    testar_dupla_nas_telas();

    printf("\n------------------------------------------------------------------------\n");
    printf(" Controle: %d de %d casos aprovados", casos_ok, total_casos);
    if (casos_ok != total_casos) printf(" | %d FALHA(S)", total_casos - casos_ok);
    printf("\n========================================================================\n\n");

    style_unload();
    unload_accessibility();
    unload_fonts();
    CloseWindow();

    return (casos_ok == total_casos) ? 0 : 1;
}
