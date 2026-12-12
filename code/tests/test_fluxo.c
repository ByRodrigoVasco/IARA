/*
 * Testes de sistema do IARA - Bloco 3: fluxo de telas do jogo inteiro.
 *
 * Monta o jogo completo (todos os modulos, menos a main.c) e o conduz do inicio
 * ao fim, na ordem em que um jogador percorreria:
 *
 *   abertura -> menu -> CREDITOS (e a volta ao menu) -> INICIAR -> cartao do dia
 *   -> escritorio -> computador -> as perguntas do quiz
 *
 * A janela do jogo fica a vista durante todo o bloco: o que aparece na tela e a
 * partida de verdade, e serve de evidencia visual no screencast.
 *
 * Compilar e rodar: tools/tests/run_tests.ps1
 */

#include <stdio.h>
#include <stdbool.h>
#include <string.h>
#include <math.h>

#include "raylib.h"
#include "janela_de_teste.h"
#include "game_state.h"
#include "state_machine.h"
#include "pre_menu.h"
#include "fonts.h"
#include "settings.h"
#include "preferences.h"
#include "mode_select.h"
#include "save_select.h"
#include "save_slots.h"
#include "loading.h"
#include "save.h"
#include "audio.h"
#include "accessibility.h"
#include "helper.h"

/* A main.c define estas globais; aqui o teste assume esse papel. */
unsigned int screen_width = 0;
unsigned int screen_height = 0;
unsigned int middle_screen_x = 0;
unsigned int middle_screen_y = 0;

/* Os .c entram inteiros (e nao so os .h) porque o teste precisa alcancar o
 * estado interno de cada tela: conduzir o personagem, mover a selecao do menu e
 * avancar o roteiro do quiz sem depender de teclado e mouse.
 */
/* A raylib nao permite injetar teclas. Como credits.c e o resto do jogo leem as
 * acoes por controle.c, controle.c entra aqui com o gancho de teclas ativo:
 * creditos_tecla_de_voltar simula ESC nos creditos, e test_sprint03.c soma o
 * gancho de teclas dele quando inclui este arquivo. */
static bool creditos_tecla_de_voltar = false;

#ifdef IsKeyPressed
static bool tecla_apertada_com_creditos(int tecla)
{
    return (creditos_tecla_de_voltar && tecla == KEY_ESCAPE) || tecla_apertada_no_teste(tecla);
}
#undef IsKeyPressed
#define IsKeyPressed(tecla) tecla_apertada_com_creditos(tecla)
#else
static bool tecla_dos_creditos(int tecla)
{
    return (creditos_tecla_de_voltar && tecla == KEY_ESCAPE) || (IsKeyPressed)(tecla);
}
#define IsKeyPressed(tecla) tecla_dos_creditos(tecla)
#endif

#include "controle.c"
#include "computer_loop.c"

#include "menu.c"
#include "game_loop.c"
#include "percurso_do_jogador.h"
#include "credits.c"

/* O modo Sobrevivencia tambem entra direto, para o teste alcancar o estado interno das telas dele. */
#include "survival.c"
#undef IsKeyPressed

#define LARGURA_JANELA 1280
#define ALTURA_JANELA 720

#define LIMITE_DE_QUADROS 3000        /* Teto de seguranca para o pre-menu nao prender o teste */
#define SEGUNDOS_DE_MENU 2.0          /* Tempo com o menu a vista */
#define SEGUNDOS_POR_OPCAO 0.45       /* Tempo em cada opcao ao navegar o menu */
#define SEGUNDOS_ATE_O_ESCRITORIO 20  /* Teto de espera do cartao do dia (leva ~10s) */
#define SEGUNDOS_DE_PASSEIO 2.5       /* Caminhada livre pelo escritorio */
#define SEGUNDOS_DE_TEXTO 0.9         /* Tempo lendo cada tela do computador */
#define SEGUNDOS_DE_RESPOSTA 1.0      /* Tempo com a resposta marcada na tela */

static int total_casos = 0;
static int casos_ok = 0;

static void checar(const char *id, const char *descricao, bool condicao)
{
    total_casos++;

    if (condicao)
    {
        casos_ok++;
        printf("  [ OK  ]  %-6s  %s\n", id, descricao);
    }
    else
    {
        printf("  [FALHA]  %-6s  %s\n", id, descricao);
    }
}

static void titulo(const char *texto)
{
    printf("\n  --- %s ---\n\n", texto);
}

static void etapa(const char *texto)
{
    printf("           %s\n", texto);
}

/* ------------------------------------------------------------------------ */
/* Conducao do jogo                                                           */
/* ------------------------------------------------------------------------ */

/* Deixa o jogo rodando pelo tempo pedido, pela maquina de estados de verdade. */
static void rodar_por(double segundos)
{
    double inicio = GetTime();

    while (GetTime() - inicio < segundos && !WindowShouldClose())
    {
        handle_state_machine();
    }
}

/* Move a seta do menu, uma opcao por vez, ate chegar na escolhida. */
static void navegar_menu_ate(int opcao)
{
    int voltas = 0;

    while (selected_menu_option != opcao && voltas < 6 && !WindowShouldClose())
    {
        move_menu_selection(1);
        rodar_por(SEGUNDOS_POR_OPCAO);
        voltas++;
    }
}

/* Desenha um quadro do escritorio com o personagem andando.
 *
 * E a mesma sequencia do ramo IN_GAME_SCREEN do jogo, trocando apenas
 * handle_player_input() pelos deslocamentos recebidos: a Raylib nao permite
 * injetar teclas, entao o teste entra no lugar do teclado. Todo o resto
 * (colisao, limites do mapa, animacao, desenho) e o codigo do jogo. */
static void conduzir_quadro(int dx, int dy)
{
    estagiario_computer_collision_rectangle = get_computer_collision_rectangle();
    keep_player_place_on_resize();
    update_obstacle_recs();

    if (dx != 0 || dy != 0)
    {
        if      (dx == 0 && dy < 0)  current_direction = NORTH;
        else if (dx == 0 && dy > 0)  current_direction = SOUTH;
        else if (dx < 0  && dy == 0) current_direction = WEST;
        else if (dx > 0  && dy == 0) current_direction = EAST;
        else if (dx < 0  && dy < 0)  current_direction = NORTHWEST;
        else if (dx > 0  && dy < 0)  current_direction = NORTHEAST;
        else if (dx < 0  && dy > 0)  current_direction = SOUTHWEST;
        else                         current_direction = SOUTHEAST;

        current_estagiario_texture_direction = estagiario_texture[current_direction];
        walk_time += GetFrameTime();

        simular_passo(dx, dy);
    }
    else
    {
        walk_time = 0.0f;
        update_collision_rec();
    }

    handle_map_interactables();

    BeginDrawing();
    ClearBackground(BG_COLOR);

    render_game_loop_escritorio();
    render_player();
    render_control_tips();
    render_interact_arrow(estagiario_computer_collision_rectangle);

    EndDrawing();

    bool ignorado = false;
    fade_in_texture(FAST_FADE_SPEED, &color_to_fade, &ignorado);
}

/* Salva um quadro do escritorio em PNG, como evidencia de que a partida
 * realmente desenha. Usa textura de destino porque a Raylib acumula os desenhos
 * em lote: lendo a tela direto, o PNG sairia vazio. */
static void gravar_evidencia_do_jogo(const char *arquivo)
{
    RenderTexture2D alvo = LoadRenderTexture(GetScreenWidth(), GetScreenHeight());

    BeginTextureMode(alvo);
    ClearBackground(BG_COLOR);

    render_game_loop_escritorio();
    render_player();
    render_control_tips();
    render_day_counter();
    render_interact_arrow(get_next_objective_rectangle());

    EndTextureMode();

    Image imagem = LoadImageFromTexture(alvo.texture);
    ImageFlipVertical(&imagem); /* textura de destino vem de cabeca para baixo */
    ExportImage(imagem, arquivo);

    UnloadImage(imagem);
    UnloadRenderTexture(alvo);
}

/* Salva um quadro do cartao do dia que estiver na tela. */
static void gravar_evidencia_do_cartao(const char *arquivo)
{
    RenderTexture2D alvo = LoadRenderTexture(GetScreenWidth(), GetScreenHeight());

    BeginTextureMode(alvo);
    ClearBackground(BG_COLOR);

    render_calendar_day_card();

    EndTextureMode();

    Image imagem = LoadImageFromTexture(alvo.texture);
    ImageFlipVertical(&imagem);
    ExportImage(imagem, arquivo);

    UnloadImage(imagem);
    UnloadRenderTexture(alvo);
}

/* Salva um quadro do Flash do dia ou do salto que estiver na tela. */
static void gravar_evidencia_da_passagem(const char *arquivo)
{
    RenderTexture2D alvo = LoadRenderTexture(GetScreenWidth(), GetScreenHeight());

    BeginTextureMode(alvo);
    ClearBackground(BG_COLOR);

    handle_day_transition();

    EndTextureMode();

    Image imagem = LoadImageFromTexture(alvo.texture);
    ImageFlipVertical(&imagem);
    ExportImage(imagem, arquivo);

    UnloadImage(imagem);
    UnloadRenderTexture(alvo);
}

/* Salva um quadro da tela do computador, com a pergunta e a resposta marcada. */
static void gravar_evidencia_do_quiz(const char *arquivo)
{
    RenderTexture2D alvo = LoadRenderTexture(GetScreenWidth(), GetScreenHeight());

    BeginTextureMode(alvo);

    render_computer_backdrop();
    render_computer_loop();
    render_current_step();
    draw_stuck_cheat_sheet();

    EndTextureMode();

    Image imagem = LoadImageFromTexture(alvo.texture);
    ImageFlipVertical(&imagem);
    ExportImage(imagem, arquivo);

    UnloadImage(imagem);
    UnloadRenderTexture(alvo);
}

/* ------------------------------------------------------------------------ */
/* Casos de teste                                                             */
/* ------------------------------------------------------------------------ */

/* Os saves do teste ficam numa pasta propria, para nao mexer nos saves de quem roda a suite. */
#define RAIZ_DOS_SAVES_DE_TESTE "build/tests/saves_fluxo"

static void limpar_saves_de_teste(void)
{
    for (int modo = 0; modo < SAVE_MODE_COUNT; modo++)
    {
        save_slot_info saves[SAVE_SLOTS_MAX];
        int quantos = save_slots_list((save_mode)modo, saves, SAVE_SLOTS_MAX);

        for (int i = 0; i < quantos; i++) save_slot_delete((save_mode)modo, saves[i].name);
    }
}

static void preparar_saves_de_teste(void)
{
    save_slots_set_root(RAIZ_DOS_SAVES_DE_TESTE);
    save_slots_ensure_folders();
    limpar_saves_de_teste();
    save_slot_create(SAVE_MODE_NORMAL, "Fluxo");
    save_slot_create(SAVE_MODE_SURVIVAL, "Fluxo");
}

/* Espera o carregamento acabar, quadro a quadro, pela maquina de estados de verdade. */
static bool esperar_tela(int tela, double limite_em_segundos)
{
    double inicio = GetTime();

    while (current_game_state_variables.current_screen != tela && GetTime() - inicio < limite_em_segundos && !WindowShouldClose())
    {
        handle_state_machine();
    }
    return current_game_state_variables.current_screen == tela;
}

/* Como apertar INICIAR depois do final da campanha: o save escolhido tem a campanha terminada, e carregar esse save recomeca do Dia 1. */
static void iniciar_partida_nova(void)
{
    char caminho[512];

    unload_game_loop();
    active_save_set(SAVE_MODE_NORMAL, "Fluxo");
    current_game_state_variables.resolved_puzzles[TOTAL_GAME_DAYS] = true;
    if (active_save_path(caminho, sizeof(caminho))) save_game_state(caminho);
    current_game_state_variables.current_screen = start_active_save_now();

    for (int quadro = 0; quadro < 5 && !WindowShouldClose(); quadro++)
    {
        handle_state_machine();
    }
}

/* Grava o estado atual no save "Fluxo" e carrega esse save, como o jogador faz ao escolhe-lo depois de INICIAR. */
static int retomar_partida_do_save(void)
{
    char caminho[512];

    active_save_set(SAVE_MODE_NORMAL, "Fluxo");
    if (active_save_path(caminho, sizeof(caminho))) save_game_state(caminho);
    return start_active_save_now();
}

static void testar_estado_inicial(void)
{
    titulo("Estado inicial da partida (CT-25 e CT-26)");

    initialize_game_state_variables();
    initialize_hidden_statistic();

    checar("CT-25", "Partida comeca no dia 1, em um dia jogavel",
           current_game_state_variables.current_day == 1 &&
           current_game_state_variables.day_type == PLAYABLE_DAY &&
           current_game_state_variables.is_resolved == false &&
           current_game_state_variables.user_investigated == false);

    checar("CT-26", "Estatisticas ocultas comecam no valor base",
           current_hidden_statistic.current_overall_points == 1 &&
           current_hidden_statistic.current_automation_points == 1 &&
           current_hidden_statistic.current_perception_points == 1 &&
           current_hidden_statistic.current_human_bond_points == 1);
}

static void testar_abertura(void)
{
    titulo("Abertura do jogo, imagens compartilhadas e pular a abertura (CT-27, CT-89 a CT-91, UX-17)");
    etapa("[1/7] tela de abertura e menu principal");

    /* Pular a abertura: com o pedido de pular, ela some em poucos quadros e entrega o menu. */
    handle_state_initialization();
    current_game_state_variables.current_screen = PRE_MENU_SCREEN;
    pre_menu_request_skip();

    int quadros_pulando = 0;

    while (current_game_state_variables.current_screen == PRE_MENU_SCREEN && quadros_pulando < LIMITE_DE_QUADROS)
    {
        handle_state_machine();
        quadros_pulando++;
    }

    checar("UX-17", "Pedir para pular a abertura entrega o menu em poucos quadros",
           current_game_state_variables.current_screen == MENU_SCREEN && quadros_pulando < 60);

    /* Volta ao inicio para o teste da abertura inteira, abaixo */
    unload_menu();

    handle_state_initialization();
    current_game_state_variables.current_screen = PRE_MENU_SCREEN;

    int quadros = 0;

    while (current_game_state_variables.current_screen == PRE_MENU_SCREEN &&
           quadros < LIMITE_DE_QUADROS)
    {
        handle_state_machine();
        quadros++;
    }

    bool entregou_o_menu = (current_game_state_variables.current_screen == MENU_SCREEN);

    etapa(TextFormat("      abertura concluida em %d quadros", quadros));

    /* Menu a vista: o jogo tem que ficar esperando, sem avancar sozinho. */
    rodar_por(SEGUNDOS_DE_MENU);

    checar("CT-27", "Abertura entrega o menu, que aguarda a escolha do jogador",
           entregou_o_menu && quadros < LIMITE_DE_QUADROS &&
           current_game_state_variables.current_screen == MENU_SCREEN &&
           is_menu_to_close == false);

    /* A abertura e o menu usam as mesmas imagens grandes (o escritorio e o nome IARA): cada uma carrega
     * uma vez so, e a abertura, ao terminar, entrega a imagem ao menu em vez de descarregar. */
    checar("CT-89", "A abertura e o menu dividem as imagens grandes: cada uma carrega uma vez so e fica com o menu",
           shared_texture_users(ESCRITORIO_TELA_PNG_PATH) == 1 &&
           shared_texture_users("code/assets/sprites/tela-inicial/iara-nome.png") == 1 &&
           shared_texture_users("code/assets/background/second-background.png") == 1);

    /* Abrir as configuracoes pega o escritorio que o menu ja mantem, sem decodificar de novo, e fechar nao o derruba. */
    initialize_settings_screen();
    bool configuracoes_dividem = shared_texture_users(ESCRITORIO_TELA_PNG_PATH) == 2;
    unload_settings_screen();
    checar("CT-90", "As configuracoes reaproveitam o escritorio do menu, e ele continua carregado depois de fechadas",
           configuracoes_dividem && shared_texture_users(ESCRITORIO_TELA_PNG_PATH) == 1 &&
           menu_textures_loaded == MENU_TEXTURE_COUNT);

    /* A tabela conta os usos: a mesma imagem pedida duas vezes e uma textura so, e ela so sai da memoria na ultima devolucao. */
    {
        const char *caminho = "code/assets/icons/arrow-down.png";
        Texture2D primeira = acquire_smooth_texture(caminho);
        Texture2D segunda = acquire_smooth_texture(caminho);
        bool mesma_textura = primeira.id != 0 && primeira.id == segunda.id && shared_texture_users(caminho) == 2;
        bool ainda_carregada;

        release_smooth_texture(primeira);
        ainda_carregada = shared_texture_users(caminho) == 1;
        release_smooth_texture(segunda);
        release_smooth_texture((Texture2D){0});   /* textura vazia e ignorada */
        checar("CT-91", "A mesma imagem pedida duas vezes e uma textura so, e sai da memoria so quando o ultimo devolve",
               mesma_textura && ainda_carregada && shared_texture_users(caminho) == 0);
    }
}

static void testar_creditos(void)
{
    titulo("Opcao CREDITOS (CT-28 e CT-29)");
    etapa("[2/7] escolhendo CREDITOS: a tela de creditos abre e o jogador volta ao menu");

    /* Caminho real: a seta desce ate CREDITOS e o jogador confirma. */
    navegar_menu_ate(CREDITOS);
    confirm_menu_option();

    /* Tempo com a tela de creditos a vista; sem tecla, ela nao pode sair sozinha. */
    rodar_por(1.5);

    checar("CT-28", "Escolher CREDITOS abre a tela de creditos e ela permanece aberta",
           current_game_state_variables.current_screen == CREDITS_SCREEN);

    /* O jogador aperta a tecla de voltar: o quadro seguinte da maquina de
     * estados descarrega a tela de creditos e devolve o menu. */
    creditos_tecla_de_voltar = true;
    handle_state_machine();
    creditos_tecla_de_voltar = false;

    bool voltou_ao_menu = (current_game_state_variables.current_screen == MENU_SCREEN);

    rodar_por(0.8);

    bool menu_aguarda = (current_game_state_variables.current_screen == MENU_SCREEN);

    /* Tela desconhecida tambem nao pode travar o jogo. */
    current_game_state_variables.current_screen = 99;
    handle_state_machine();
    bool desconhecida_volta = (current_game_state_variables.current_screen == MENU_SCREEN);

    rodar_por(0.8);

    checar("CT-29", "Voltar dos creditos e tela desconhecida devolvem o jogador ao menu",
           voltou_ao_menu && menu_aguarda && desconhecida_volta);
}

static void testar_sobrevivencia(void)
{
    titulo("Modo SOBREVIVENCIA pela escolha do modo e do save (CT-77 e CT-78)");
    etapa("[2/7] INICIAR, modo Sobrevivencia, save: o modo abre, a partida roda sozinha e o jogador volta ao menu");

    /* Sem som: o teste nao deve tocar nada no alto-falante de quem o roda. */
    sv_audio_disable(true);

    navegar_menu_ate(INICIAR);
    confirm_menu_option();
    handle_state_machine();                                   /* escolha do modo */
    mode_select_choose(SAVE_MODE_SURVIVAL);
    handle_state_machine();                                   /* escolha do save */
    save_select_choose_existing("Fluxo");
    handle_state_machine();                                   /* tela de carregamento */
    esperar_tela(SURVIVAL_SCREEN, 20.0);
    rodar_por(0.5);

    checar("CT-77", "Escolher o modo e o save carrega o Sobrevivencia, que aguarda a escolha do jogador",
           current_game_state_variables.current_screen == SURVIVAL_SCREEN && screen == SCREEN_HUB && !leave_to_menu);

    /* JOGAR: a partida comeca e roda com a tela real, sem ninguem mexendo. */
    start_run();
    rodar_por(2.0);

    bool partida_rodando = (current_game_state_variables.current_screen == SURVIVAL_SCREEN) &&
                           (screen == SCREEN_RUN || screen == SCREEN_OVER) && sv_run.time > 1.0f && sv_run.enemy_count > 0;

    /* ESC no inicio do modo devolve o jogador ao menu principal. */
    screen = SCREEN_HUB;
    leave_to_menu = true;
    handle_state_machine();

    checar("CT-78", "A partida roda com a tela real e sair do modo devolve o menu",
           partida_rodando && current_game_state_variables.current_screen == MENU_SCREEN);

    rodar_por(0.8);
}

static void testar_modo_e_saves(void)
{
    char caminho[512];
    float anterior = 0.0f;
    bool subiu_sempre = true;
    bool viu_carregando = false;

    titulo("Escolha do modo, dos saves e carregamento (CT-79 a CT-88)");

    /* Sem som: o teste nao deve tocar nada no alto-falante de quem o roda. */
    sv_audio_disable(true);
    etapa("[2/7] INICIAR abre a escolha do modo; depois a escolha do save, com nome unico, apagar e carregamento");

    navegar_menu_ate(INICIAR);
    confirm_menu_option();
    handle_state_machine();
    rodar_por(0.4);
    checar("CT-79", "INICIAR abre a escolha do modo, em vez de comecar a partida", current_game_state_variables.current_screen == MODE_SELECT_SCREEN);

    mode_select_go_back();
    handle_state_machine();
    bool voltou_ao_menu = (current_game_state_variables.current_screen == MENU_SCREEN);
    navegar_menu_ate(INICIAR);
    confirm_menu_option();
    handle_state_machine();
    mode_select_choose(SAVE_MODE_NORMAL);
    handle_state_machine();
    rodar_por(0.4);
    checar("CT-80", "VOLTAR leva ao menu, e escolher o modo normal abre a escolha do save", voltou_ao_menu && current_game_state_variables.current_screen == SAVE_SELECT_SCREEN);

    checar("CT-81", "um save com nome que ja existe e recusado (sem diferenciar maiusculas)",
           save_select_create_named("fluxo") == SAVE_NAME_EXISTS && save_select_create_named("") == SAVE_NAME_EMPTY && save_select_create_named("a/b") == SAVE_NAME_INVALID &&
               current_game_state_variables.current_screen == SAVE_SELECT_SCREEN);

    /* Um nome novo cria a pasta do save e abre o carregamento. */
    checar("CT-82", "um nome novo cria o save na pasta do modo", save_select_create_named("Ana Teste") == SAVE_NAME_OK && DirectoryExists(RAIZ_DOS_SAVES_DE_TESTE "/normal/Ana Teste"));
    handle_state_machine();
    esperar_tela(PLAYING_SCREEN, 20.0);
    checar("CT-83", "o save novo carrega e leva ao jogo", current_game_state_variables.current_screen == PLAYING_SCREEN && is_loading_finished());

    /* O Sobrevivencia carrega em muitos pedacos: a porcentagem aparece subindo, sem nunca voltar, ate 100. */
    unload_game_loop();
    current_game_state_variables.current_screen = MENU_SCREEN;
    initialize_menu_variables();
    navegar_menu_ate(INICIAR);
    confirm_menu_option();
    handle_state_machine();
    mode_select_choose(SAVE_MODE_SURVIVAL);
    handle_state_machine();
    save_select_create_named("Carga");
    handle_state_machine();
    {
        int valores_diferentes = 0;

        while (current_game_state_variables.current_screen == LOADING_SCREEN && !WindowShouldClose())
        {
            float percentual = loading_percent();

            viu_carregando = true;
            if (percentual + 0.001f < anterior) subiu_sempre = false;
            if (percentual > anterior + 0.5f) valores_diferentes++;
            anterior = percentual;
            handle_state_machine();
        }
        checar("CT-88", "a tela de carregamento mostra a porcentagem subindo aos poucos e leva ao jogo",
               viu_carregando && subiu_sempre && valores_diferentes >= 4 && current_game_state_variables.current_screen == SURVIVAL_SCREEN && is_loading_finished() && loading_percent() >= 100.0f);
    }
    unload_survival();
    active_save_clear();
    current_game_state_variables.current_screen = MENU_SCREEN;
    initialize_menu_variables();
    active_save_set(SAVE_MODE_NORMAL, "Ana Teste");

    /* Cada save guarda o progresso dele, na pasta dele. */
    current_game_state_variables.current_day = 5;
    checar("CT-84", "o progresso vai para a pasta do save ativo e so volta quando o mesmo save e carregado",
           save_active_campaign_progress() && active_save_path(caminho, sizeof(caminho)) && FileExists(caminho) && strstr(caminho, "normal/Ana Teste") != NULL);

    unload_game_loop();
    current_game_state_variables.current_day = 1;
    current_game_state_variables.current_screen = start_active_save_now();
    bool voltou_o_dia_5 = (current_game_state_variables.current_day == 5);
    unload_game_loop();
    active_save_set(SAVE_MODE_NORMAL, "Fluxo");
    current_game_state_variables.current_screen = start_active_save_now();
    bool outro_save_comeca_no_dia_1 = (current_game_state_variables.current_day == 1);
    unload_game_loop();
    checar("CT-85", "cada save e independente: o dia 5 volta no save dele, e outro save comeca no dia 1", voltou_o_dia_5 && outro_save_comeca_no_dia_1);

    /* Apagar remove a pasta e libera o nome. */
    active_save_clear();
    current_game_state_variables.current_screen = MENU_SCREEN;
    initialize_menu_variables();
    initialize_save_select(SAVE_MODE_NORMAL);
    checar("CT-86", "apagar o save remove a pasta dele e libera o nome para um save novo",
           save_select_delete_named("Ana Teste") && !DirectoryExists(RAIZ_DOS_SAVES_DE_TESTE "/normal/Ana Teste") && !save_slot_exists(SAVE_MODE_NORMAL, "Ana Teste") && save_slot_exists(SAVE_MODE_NORMAL, "Fluxo"));

    checar("CT-87", "os dois modos guardam os saves em pastas separadas",
           DirectoryExists(RAIZ_DOS_SAVES_DE_TESTE "/normal/Fluxo") && DirectoryExists(RAIZ_DOS_SAVES_DE_TESTE "/sobrevivencia/Fluxo") && save_mode_folder(SAVE_MODE_NORMAL) != save_mode_folder(SAVE_MODE_SURVIVAL));

    active_save_clear();
    current_game_state_variables.current_screen = MENU_SCREEN;
    initialize_menu_variables();
    rodar_por(0.5);
}

static void testar_iniciar(void)
{
    titulo("Opcao INICIAR (CT-30)");
    etapa("[3/7] INICIAR, modo normal, save: o jogo comeca");

    navegar_menu_ate(INICIAR);
    confirm_menu_option();
    handle_state_machine();                                   /* escolha do modo */
    mode_select_choose(SAVE_MODE_NORMAL);
    handle_state_machine();                                   /* escolha do save */
    save_select_choose_existing("Fluxo");
    handle_state_machine();                                   /* tela de carregamento */
    esperar_tela(PLAYING_SCREEN, 20.0);

    checar("CT-30", "Escolher INICIAR, o modo e o save comeca a partida",
           current_game_state_variables.current_screen == PLAYING_SCREEN);
}

static void testar_cartao_do_dia(void)
{
    titulo("Cartao do dia e escritorio (CT-31)");
    etapa("[4/7] cartao \"Dia 1\": leva cerca de 10s para sair");

    double inicio = GetTime();

    while (current_screen != IN_GAME_SCREEN &&
           GetTime() - inicio < SEGUNDOS_ATE_O_ESCRITORIO &&
           !WindowShouldClose())
    {
        handle_state_machine();
    }

    bool chegou = (current_screen == IN_GAME_SCREEN);

    if (chegou) etapa(TextFormat("      escritorio na tela depois de %.1fs", GetTime() - inicio));

    checar("CT-31", "Cartao do dia termina e o escritorio aparece", chegou);

    /* Deixa o escritorio aparecer por completo antes de andar. */
    for (int quadro = 0; quadro < 30 && !WindowShouldClose(); quadro++)
    {
        handle_state_machine();
    }
}

static void testar_caminhada(void)
{
    titulo("Caminhada pelo escritorio (CT-32)");
    etapa("[5/7] o personagem anda, desvia dos moveis e vai ate o computador");

    /* Passeio livre: mostra o andar, a colisao e o deslize nos moveis. */
    const int rota[8][2] = {{1, 0}, {1, -1}, {0, -1}, {-1, -1},
                            {-1, 0}, {-1, 1}, {0, 1}, {1, 1}};
    double inicio = GetTime();

    while (GetTime() - inicio < SEGUNDOS_DE_PASSEIO && !WindowShouldClose())
    {
        int trecho = (int)((GetTime() - inicio) / (SEGUNDOS_DE_PASSEIO / 8.0));

        if (trecho > 7) trecho = 7;

        conduzir_quadro(rota[trecho][0], rota[trecho][1]);
    }

    /* Agora calcula o caminho ate o computador a partir de onde o personagem esta. */
    Vector2 daqui = current_estagiario_position;
    int passos = 0;

    if (!calcular_caminho_ate_o_computador(daqui, &passos))
    {
        checar("CT-32", "Personagem atravessa o escritorio ate o computador", false);
        return;
    }

    etapa(TextFormat("      caminho de %d passos ate o computador", passos));

    /* O caminho vem do computador para tras, entao percorre do fim para o comeco. */
    for (int k = tamanho_caminho - 2; k >= 0 && !WindowShouldClose(); k--)
    {
        Vector2 atual = posicao_do_caminho(daqui, k + 1);
        Vector2 proxima = posicao_do_caminho(daqui, k);

        int dx = (proxima.x > atual.x) - (proxima.x < atual.x);
        int dy = (proxima.y > atual.y) - (proxima.y < atual.y);

        conduzir_quadro(dx, dy);
    }

    /* Parado em frente ao computador, com a seta piscando por cima. */
    for (int quadro = 0; quadro < 45 && !WindowShouldClose(); quadro++)
    {
        conduzir_quadro(0, 0);
    }

    gravar_evidencia_do_jogo("docs/fds/testes/evidencias/escritorio-em-jogo.png");

    checar("CT-32", "Personagem atravessa o escritorio ate o computador", is_near_computer);
}

static void testar_computador(void)
{
    titulo("Tela do computador (CT-33)");
    etapa("[6/7] apertando ESPACO no computador");

    /* O teste nao pode prender o mouse de quem o executa. */
    computer_mouse_capture_enabled = false;

    /* Mesmo efeito de apertar ESPACO em cima do computador. */
    enter_computer_screen = true;

    double inicio = GetTime();

    while (current_screen != COMPUTER_SCREEN &&
           GetTime() - inicio < 5.0 &&
           !WindowShouldClose())
    {
        handle_state_machine();
    }

    checar("CT-33", "Interagir com o computador abre a tela do quiz",
           current_screen == COMPUTER_SCREEN);
}

/* Coloca cada chamado da mesa de triagem no destino que a norma exige. */
static void resolver_a_mesa(void)
{
    DialogStep *mesa = &dialog_sequence[current_step_index];

    for (int c = 0; c < mesa->card_count; c++)
    {
        triage_choices[c] = get_triage_correct_choice(mesa, c);
    }
}

/* Mesmo efeito de resolver o chamado atual certo e clicar em Continuar. */
static void resolver_o_chamado(void)
{
    if (dialog_sequence[current_step_index].type == STEP_TRIAGE)
    {
        resolver_a_mesa();
        submit_triage();
    }
    else
    {
        answer_current_question(dialog_sequence[current_step_index].correct_option);
    }

    continue_after_answer();
}

static void testar_quiz(void)
{
    titulo("Chamados do dia inicial (CT-34)");
    etapa("[7/7] resolvendo os chamados ate o relatorio do dia");

    int respondidas = 0;
    int perguntas = 0;

    for (int p = 0; p < TOTAL_STEPS; p++) if (step_is_ticket(&dialog_sequence[p])) perguntas++;

    while (current_step_index < TOTAL_STEPS && !WindowShouldClose())
    {
        DialogStep *passo = &dialog_sequence[current_step_index];

        /* Tela na frente do jogador: texto, chamado ou relatorio. */
        rodar_por(SEGUNDOS_DE_TEXTO);

        if (passo->type == STEP_QUIZ)
        {
            if (respondidas == 0)
            {
                /* Um erro antes do acerto, para a evidencia da dica. */
                answer_current_question((passo->correct_option + 1) % passo->option_count);
                rodar_por(SEGUNDOS_DE_RESPOSTA);
                gravar_evidencia_do_quiz("docs/fds/testes/evidencias/erro-com-dica.png");
                continue_after_answer();
            }
            else if (respondidas == 1)
            {
                /* O caminho responsavel: a sugestao, a conferencia e a decisao do jogador. */
                ask_iara();
                rodar_por(SEGUNDOS_DE_TEXTO);
                gravar_evidencia_do_quiz("docs/fds/testes/evidencias/sugestao-da-iara.png");
                start_checking();
                mark_claim(0, CLAIM_CONFIRMED);
                mark_claim(1, CLAIM_CONFIRMED);
                rodar_por(SEGUNDOS_DE_TEXTO);
                gravar_evidencia_do_quiz("docs/fds/testes/evidencias/conferindo-a-iara.png");
                finish_checking();
                rodar_por(0.1);
            }

            /* Mesmo efeito de clicar na alternativa certa. */
            answer_current_question(passo->correct_option);
            respondidas++;

            etapa(TextFormat("      chamado %d resolvido na alternativa %c",
                             respondidas, 'A' + passo->correct_option));

            /* Tempo com o icone de acerto ao lado da resposta. */
            rodar_por(SEGUNDOS_DE_RESPOSTA);

            if (respondidas == 1)
            {
                gravar_evidencia_do_quiz("docs/fds/testes/evidencias/quiz-respondido.png");
            }

            /* Mesmo efeito de clicar em Continuar. */
            continue_after_answer();
        }
        else if (passo->type == STEP_TRIAGE)
        {
            /* Primeiro um destino errado, para a evidencia de que o jogo so diz quantos sao. */
            resolver_a_mesa();
            triage_choices[3] = TRIAGE_TO_IT;
            gravar_evidencia_do_quiz("docs/fds/testes/evidencias/mesa-de-triagem.png");
            submit_triage();
            rodar_por(SEGUNDOS_DE_RESPOSTA);
            gravar_evidencia_do_quiz("docs/fds/testes/evidencias/triagem-com-erro.png");
            continue_after_answer();

            resolver_a_mesa();
            submit_triage();
            respondidas++;
            etapa("      mesa de triagem resolvida");
            rodar_por(SEGUNDOS_DE_RESPOSTA);
            continue_after_answer();
        }
        else
        {
            /* Mesmo efeito de clicar no botao do texto. */
            advance_step();
        }
    }

    /* Passado o ultimo passo, a tela do computador se da por encerrada. */
    rodar_por(1.0);

    checar("CT-34", "Jogador resolve todos os chamados e conclui o dia pelo relatorio",
           respondidas == perguntas && computer_tasks_finished);
}

/* Refaz a conta de largura de render_current_step() e confere se o texto cabe
 * dentro da caixa desenhada. */
static int conferir_layout_do_quiz(float win_w, float font_size)
{
    float letter_spacing = font_size * QUIZ_LETTER_SPACING_RATIO;
    float padding_x = win_w * QUIZ_PADDING_X_RATIO;
    float max_box_width = win_w * QUIZ_MAX_WIDTH_RATIO;
    float min_box_width = win_w * QUIZ_MIN_WIDTH_RATIO;

    int vazamentos = 0;

    for (int p = 0; p < TOTAL_STEPS; p++)
    {
        DialogStep *passo = &dialog_sequence[p];

        float maior_linha = 0.0f;

        for (int l = 0; l < passo->line_count; l++)
        {
            float largura = MeasureTextEx(default_game_font, passo->lines[l],
                                          font_size, letter_spacing).x;

            if (largura > maior_linha) maior_linha = largura;
        }

        float largura_da_caixa = maior_linha + (padding_x * 2.0f);

        if (largura_da_caixa > max_box_width) largura_da_caixa = max_box_width;
        if (largura_da_caixa < min_box_width) largura_da_caixa = min_box_width;

        if (maior_linha > largura_da_caixa)
        {
            printf("           passo %d: texto tem %.0f px e a caixa so tem %.0f px\n",
                   p, maior_linha, largura_da_caixa);
            vazamentos++;
        }

        for (int o = 0; o < passo->option_count; o++)
        {
            float largura = MeasureTextEx(default_game_font, passo->options[o],
                                          font_size, letter_spacing).x;

            if (largura > max_box_width)
            {
                printf("           passo %d, opcao %d: texto tem %.0f px e o botao so tem %.0f px\n",
                       p, o, largura, max_box_width);
                vazamentos++;
            }
        }

        /* Cada afirmacao da IARA divide a faixa com os botoes Sim e Nao. */
        float faixa_da_afirmacao = max_box_width - (2.0f * win_w * (CLAIM_BUTTON_WIDTH_RATIO + OPTION_SPACING_RATIO));

        for (int a = 0; passo->type == STEP_QUIZ && a < MAX_AUTHORED_CLAIMS; a++)
        {
            float largura = MeasureTextEx(default_game_font, passo->claims[a],
                                          font_size, letter_spacing).x;

            if (largura > faixa_da_afirmacao)
            {
                printf("           passo %d, afirmacao %d: texto tem %.0f px e a faixa so tem %.0f px\n",
                       p, a, largura, faixa_da_afirmacao);
                vazamentos++;
            }
        }

        /* Botao de enviar sem conferir: maior no ultimo chamado, depois de crescer a cada uso. */
        float maior_botao = win_w * UNCHECKED_BUTTON_WIDTH_RATIO * (1.0f + (UNCHECKED_BUTTON_GROWTH * (TICKET_COUNT - 1)));

        if ((win_w * CHECK_BUTTON_WIDTH_RATIO) + (win_w * SUGGESTION_BUTTON_GAP_RATIO) + maior_botao > win_w)
        {
            printf("           os botoes da sugestao passam da janela da IARA\n");
            vazamentos++;
        }

        for (int d = 0; passo->type == STEP_QUIZ && d < MAX_HINTS; d++)
        {
            float largura = MeasureTextEx(default_game_font, passo->hints[d],
                                          font_size, letter_spacing).x;

            if (largura > max_box_width)
            {
                printf("           passo %d, dica %d: texto tem %.0f px e a faixa so tem %.0f px\n",
                       p, d, largura, max_box_width);
                vazamentos++;
            }
        }
    }

    return vazamentos;
}

/* Refaz a conta de update_computer_layout() para um tamanho de janela, sem precisar
 * redimensionar a janela do teste. Alem do texto, confere se o maior passo do roteiro
 * cabe na altura da janela da IARA e se a tela do monitor fica dentro da janela do jogo. */
static int conferir_layout_na_janela(int largura, int altura)
{
    float screen_h = altura * MONITOR_SCREEN_HEIGHT_RATIO;
    float screen_w = screen_h * MONITOR_SCREEN_ASPECT;

    if (screen_w > largura * MONITOR_SCREEN_MAX_WIDTH_RATIO)
    {
        screen_w = largura * MONITOR_SCREEN_MAX_WIDTH_RATIO;
        screen_h = screen_w / MONITOR_SCREEN_ASPECT;
    }

    float taskbar_h = screen_h * TASKBAR_HEIGHT_RATIO;
    float janela_h = screen_h - taskbar_h - (screen_h * DESKTOP_WINDOW_MARGIN_RATIO * 2.0f);
    float win_w = screen_w * DESKTOP_WINDOW_WIDTH_RATIO;
    float win_h = janela_h - (janela_h * WINDOW_ART_TITLE_RATIO);

    float por_altura = win_h * QUIZ_FONT_SIZE_RATIO;
    float por_largura = (win_w * QUIZ_MAX_WIDTH_RATIO * QUIZ_TEXT_FIT_RATIO) / get_longest_text_width_per_font_size();
    float font_size = (por_altura < por_largura) ? por_altura : por_largura;

    int problemas = conferir_layout_do_quiz(win_w, font_size);

    /* A colinha fica entre a borda do jogo e a janela da IARA, colada na moldura de baixo do monitor. */
    float screen_x = (largura - screen_w) / 2.0f;
    float screen_y = (altura * MONITOR_TOP_RATIO) + (altura * MONITOR_BEZEL_RATIO);
    Rectangle barra = {screen_x, screen_y + screen_h - taskbar_h, screen_w, taskbar_h};
    Rectangle janela = {screen_x + (screen_w * DESKTOP_WINDOW_LEFT_RATIO), screen_y + (screen_h * DESKTOP_WINDOW_MARGIN_RATIO), win_w, janela_h};
    Rectangle moldura = {screen_x - (altura * MONITOR_BEZEL_RATIO), altura * MONITOR_TOP_RATIO, screen_w + (altura * MONITOR_BEZEL_RATIO * 2.0f),
                         screen_h + (altura * MONITOR_BEZEL_RATIO) + (altura * MONITOR_CHIN_RATIO)};
    Rectangle colinha = get_cheat_sheet_rect(janela, moldura, screen_w, screen_h, (float)largura);
    float fonte_da_colinha = get_cheat_sheet_font_size(colinha);

    if (colinha.x < 0.0f || CheckCollisionRecs(colinha, janela) || colinha.y + colinha.height > moldura.y + moldura.height ||
        colinha.y + colinha.height <= barra.y || fonte_da_colinha < 12.0f)
    {
        printf("           janela %dx%d: colinha em %.0f,%.0f de %.0fx%.0f com fonte %.1f\n", largura, altura,
               colinha.x, colinha.y, colinha.width, colinha.height, fonte_da_colinha);
        problemas++;
    }

    /* Maior caso do roteiro: quatro linhas, tres opcoes, a dica de erro e Tentar de novo. */
    float altura_do_quiz = (win_h * QUIZ_BOX_TOP_MARGIN_RATIO) + (4.0f * font_size) + (3.0f * win_h * QUIZ_LINE_SPACING_RATIO) +
                           (win_h * QUIZ_PADDING_Y_RATIO * 2.0f) + (win_h * QUIZ_BUTTONS_TOP_GAP_RATIO) +
                           (4.0f * win_h * (OPTION_BUTTON_HEIGHT_RATIO + OPTION_SPACING_RATIO)) +
                           (win_h * CONTINUE_BUTTON_GAP_RATIO) + (win_h * ACTION_BUTTON_HEIGHT_RATIO);

    /* Maior relatorio: titulo, os chamados, a linha da tarja e Concluir. */
    float altura_do_relatorio = (win_h * QUIZ_BOX_TOP_MARGIN_RATIO) + font_size + (win_h * QUIZ_PADDING_Y_RATIO * 2.0f) +
                                (win_h * QUIZ_BUTTONS_TOP_GAP_RATIO) +
                                ((TICKET_COUNT + 1) * win_h * (OPTION_BUTTON_HEIGHT_RATIO + OPTION_SPACING_RATIO)) +
                                (win_h * CONTINUE_BUTTON_GAP_RATIO) + (win_h * ACTION_BUTTON_HEIGHT_RATIO);

    /* Maior sugestao: o chamado de tres linhas, a caixa da IARA de quatro e as duas fileiras de botoes. */
    float altura_da_sugestao = (win_h * QUIZ_BOX_TOP_MARGIN_RATIO) + (7.0f * font_size) + (5.0f * win_h * QUIZ_LINE_SPACING_RATIO) +
                               (win_h * QUIZ_PADDING_Y_RATIO * 4.0f) + (2.0f * win_h * QUIZ_BUTTONS_TOP_GAP_RATIO) +
                               (2.0f * win_h * ACTION_BUTTON_HEIGHT_RATIO) + (win_h * OPTION_SPACING_RATIO);

    /* Conferencia sem memoria: trecho do manual, as paginas, tres afirmacoes e Decidir. */
    float altura_da_conferencia = (win_h * QUIZ_BOX_TOP_MARGIN_RATIO) + (3.0f * font_size) + (2.0f * win_h * QUIZ_LINE_SPACING_RATIO) +
                                  (win_h * QUIZ_PADDING_Y_RATIO * 2.0f) + (win_h * OPTION_SPACING_RATIO) +
                                  (4.0f * win_h * (OPTION_BUTTON_HEIGHT_RATIO + OPTION_SPACING_RATIO)) +
                                  (win_h * CONTINUE_BUTTON_GAP_RATIO) + (win_h * ACTION_BUTTON_HEIGHT_RATIO);

    /* Mesa de triagem: a norma, os quatro chamados, o resultado do envio e o botao. */
    float altura_da_mesa = (win_h * QUIZ_BOX_TOP_MARGIN_RATIO) + (3.0f * font_size) + (2.0f * win_h * QUIZ_LINE_SPACING_RATIO) +
                           (win_h * QUIZ_PADDING_Y_RATIO * 2.0f) + (win_h * OPTION_SPACING_RATIO) +
                           (5.0f * win_h * (OPTION_BUTTON_HEIGHT_RATIO + OPTION_SPACING_RATIO)) +
                           (win_h * ACTION_BUTTON_HEIGHT_RATIO);

    if (altura_da_conferencia > win_h || altura_da_mesa > win_h)
    {
        printf("           janela %dx%d: conferencia pede %.0f px, mesa %.0f px e so ha %.0f px\n",
               largura, altura, altura_da_conferencia, altura_da_mesa, win_h);
        problemas++;
    }

    if (altura_do_relatorio > win_h || altura_da_sugestao > win_h)
    {
        printf("           janela %dx%d: relatorio pede %.0f px, sugestao %.0f px e so ha %.0f px\n",
               largura, altura, altura_do_relatorio, altura_da_sugestao, win_h);
        problemas++;
    }

    if (altura_do_quiz > win_h)
    {
        printf("           janela %dx%d: o quiz pede %.0f px de altura e so ha %.0f px\n", largura, altura, altura_do_quiz, win_h);
        problemas++;
    }

    if (screen_w > largura || (altura * MONITOR_TOP_RATIO) + (altura * MONITOR_BEZEL_RATIO) + screen_h > altura)
    {
        printf("           janela %dx%d: a tela do monitor sai da janela\n", largura, altura);
        problemas++;
    }

    return problemas;
}

/* Depois do quiz o jogador volta ao mapa, sai pela porta e o dia termina. */
static void testar_fim_do_dia(void)
{
    titulo("Saida do quiz e fim do dia (CT-44 a CT-46)");

    double inicio = GetTime();

    while (current_screen != IN_GAME_SCREEN && GetTime() - inicio < 5.0 && !WindowShouldClose())
    {
        handle_state_machine();
    }

    Vector2 antes = current_estagiario_position;

    for (int quadro = 0; quadro < 20 && !WindowShouldClose(); quadro++)
    {
        conduzir_quadro(-1, 0);
    }

    bool voltou_a_andar = current_estagiario_position.x != antes.x;

    /* O computador nao abre de novo, nem com o jogador em cima dele. */
    current_estagiario_position = (Vector2){
        estagiario_computer_collision_rectangle.x - HITBOX_OFFSET_X_AT_REFERENCE * get_scale(),
        estagiario_computer_collision_rectangle.y - HITBOX_OFFSET_Y_AT_REFERENCE * get_scale()};
    update_collision_rec();
    handle_map_interactables();

    checar("CT-44", "Concluir o quiz devolve o jogador ao mapa, andando e com a tarefa resolvida",
           current_screen == IN_GAME_SCREEN && voltou_a_andar && !computer_loop_loaded &&
           current_game_state_variables.is_resolved && !enter_computer_screen);

    Rectangle zona = get_exit_zone();
    int passos = 0;
    bool alcancavel = calcular_caminho_ate(zona, (Vector2){
        estagiario_computer_collision_rectangle.x - 40.0f * get_scale(),
        estagiario_computer_collision_rectangle.y + 60.0f * get_scale()}, &passos);

    /* Com os pes logo acima da porta, sem encostar no vidro. */
    current_estagiario_position = (Vector2){
        zona.x + (zona.width / 2.0f) - ((HITBOX_OFFSET_X_AT_REFERENCE + (HITBOX_WIDTH_AT_REFERENCE / 2.0f)) * get_scale()),
        zona.y - (HITBOX_OFFSET_Y_AT_REFERENCE * get_scale())};
    update_collision_rec();
    handle_map_interactables();
    bool perto_da_porta = is_near_exit;

    rodar_por(0.5);
    gravar_evidencia_do_jogo("docs/fds/testes/evidencias/saida-pela-porta.png");

    /* Mesmo efeito de apertar ESPACO em frente a porta. */
    leave_office = true;
    rodar_por(2.0);
    gravar_evidencia_do_cartao("docs/fds/testes/evidencias/fim-do-dia.png");

    inicio = GetTime();

    while (current_screen != DAY_TRANSITION_SCREEN && GetTime() - inicio < 20.0 && !WindowShouldClose())
    {
        handle_state_machine();
    }

    printf("           caminho do computador ate a porta: %d passos\n", passos);
    checar("CT-45", "Jogador alcanca a porta, encerra o dia e segue para o Flash do Dia 2, com o Dia 1 salvo",
           alcancavel && perto_da_porta && current_screen == DAY_TRANSITION_SCREEN &&
           current_game_state_variables.current_day == 2 && current_game_state_variables.day_type == FLASH_DAY &&
           current_game_state_variables.resolved_puzzles[1]);

    /* O flash espera o tempo minimo e so avanca com o toque do jogador. */
    rodar_por(0.3);
    gravar_evidencia_da_passagem("docs/fds/testes/evidencias/flash-do-dia-2.png");
    bool flash_espera = current_game_state_variables.current_day == 2;

    transition_time = FLASH_MIN_TIME + 1.0f;
    rodar_por(0.2);
    bool flash_nao_avanca_sozinho = current_game_state_variables.current_day == 2;

    advance_to_next_day();
    rodar_por(0.1);

    checar("CT-46", "Flash do Dia 2 so avanca ao toque e abre o Dia 3, com a tarefa nova e o jogador na porta",
           flash_espera && flash_nao_avanca_sozinho &&
           current_game_state_variables.current_day == 3 && current_game_state_variables.day_type == PLAYABLE_DAY &&
           current_screen == CALENDAR_DAY_CARD_SCREEN && !current_game_state_variables.is_resolved &&
           active_script->day == 3 && current_step_index == 0);

    iniciar_partida_nova();

    computer_mouse_capture_enabled = false;
}

/* Espera o jogo chegar a uma tela interna, rodando pela maquina de estados. */
static void rodar_ate_a_tela(int tela, double limite)
{
    double inicio = GetTime();

    while (current_screen != tela && GetTime() - inicio < limite && !WindowShouldClose())
    {
        handle_state_machine();
    }
}

/* Passa pelas telas de abertura ate o primeiro chamado. */
static void ir_para_o_primeiro_chamado(void)
{
    while (dialog_sequence[current_step_index].type != STEP_QUIZ)
    {
        advance_step();
    }
}

/* Pula o cartao do dia e abre o computador no primeiro chamado. */
static void abrir_o_primeiro_chamado(void)
{
    current_screen = IN_GAME_SCREEN;
    enter_computer_screen = true;
    rodar_ate_a_tela(COMPUTER_SCREEN, 5.0);
    ir_para_o_primeiro_chamado();
}

/* Os outros caminhos do dia, na partida de verdade: mural, colinha, sem conferir e failsafe. */
static void testar_caminhos_do_dia(void)
{
    titulo("Caminhos do Dia 1 na partida (CT-53 a CT-56)");

    /* Partida recomecada pelo CT-46, ainda no cartao do dia. */
    current_screen = IN_GAME_SCREEN;

    bool contador = strcmp(get_day_counter_text(), "Dia 1 de 100") == 0;

    toggle_mural_note();
    bool investigou = current_game_state_variables.user_investigated;
    toggle_mural_note();

    checar("CT-53", "Contador mostra Dia 1 de 100 e ler o mural da a colinha e registra a investigacao, sem somar pontos ainda",
           contador && investigou && current_game_state_variables.has_cheat_sheet && !is_hint_note_open() &&
           current_hidden_statistic.current_overall_points == 1 &&
           current_hidden_statistic.current_perception_points == 1);

    enter_computer_screen = true;
    rodar_ate_a_tela(COMPUTER_SCREEN, 5.0);
    ir_para_o_primeiro_chamado();

    /* A colinha ja esta colada quando o primeiro chamado aparece. */
    rodar_por(1.5);
    gravar_evidencia_do_quiz("docs/fds/testes/evidencias/colinha-no-monitor.png");

    Rectangle colinha = get_cheat_sheet_rect(iara_window_rect, monitor_rect, screen_rect.width, screen_rect.height, (float)GetScreenWidth());

    checar("CT-54", "Colinha fica colada na moldura de baixo, no canto esquerdo do monitor, sem cobrir a janela da IARA",
           current_game_state_variables.has_cheat_sheet &&
           colinha.x + colinha.width <= iara_window_rect.x && colinha.y + colinha.height <= monitor_rect.y + monitor_rect.height &&
           colinha.y + colinha.height > taskbar_rect.y && colinha.y > screen_rect.y + (screen_rect.height / 2.0f));

    /* Enviar tudo sem conferir: o relatorio cobra, o jogador volta ao mapa e sai pela porta. */
    while (step_is_ticket(&dialog_sequence[current_step_index]))
    {
        ask_iara();

        if (current_ticket_view == TICKET_PRIVACY)
        {
            rodar_por(SEGUNDOS_DE_TEXTO);
            gravar_evidencia_do_quiz("docs/fds/testes/evidencias/tarja-de-cpf.png");
            decide_personal_data(false);
        }

        /* Terceiro chamado sem conferir: a IARA ja esta sem memoria e o jogador procura a pagina. */
        if (current_step_index == FIRST_TICKET_STEP + 2)
        {
            rodar_por(SEGUNDOS_DE_TEXTO);
            gravar_evidencia_do_quiz("docs/fds/testes/evidencias/iara-sem-memoria.png");
            current_ticket_view = TICKET_CHECKING;
            rodar_por(0.1);
            gravar_evidencia_do_quiz("docs/fds/testes/evidencias/procurando-no-manual.png");
            current_ticket_view = TICKET_SUGGESTION;
        }

        rodar_por(0.1);
        send_without_checking();
    }

    rodar_por(SEGUNDOS_DE_TEXTO);
    gravar_evidencia_do_quiz("docs/fds/testes/evidencias/relatorio-do-dia.png");
    advance_step();
    rodar_ate_a_tela(IN_GAME_SCREEN, 5.0);

    bool voltou_ao_mapa = current_screen == IN_GAME_SCREEN && !computer_failsafe_triggered;

    leave_office = true;
    rodar_por(0.1);

    checar("CT-55", "Enviar sem conferir devolve o jogador ao mapa e o fim do dia conta que a IARA resolveu",
           voltou_ao_mapa && current_screen == DAY_END_CARD_SCREEN &&
           strcmp(current_card_subtitle_line_1, DAY_END_CARD_DELEGATED_LINE_1) == 0 &&
           current_hidden_statistic.current_overall_points == 1 + POINTS_WITHOUT_CHECKING &&
           current_hidden_statistic.current_automation_points == 2 &&
           current_hidden_statistic.current_perception_points == 2);

    /* Recomecar nao acumula os pontos da partida anterior. */
    iniciar_partida_nova();
    bool pontos_zerados = current_hidden_statistic.current_automation_points == 1 &&
                          current_hidden_statistic.current_perception_points == 1 &&
                          !current_game_state_variables.user_investigated &&
                          !current_game_state_variables.has_cheat_sheet;

    /* Failsafe: tres erros seguidos, o relatorio e o expediente acaba, sem voltar ao mapa. */
    abrir_o_primeiro_chamado();

    for (int erro = 0; erro < FAILSAFE_WRONG_ANSWERS; erro++)
    {
        DialogStep *passo = &dialog_sequence[current_step_index];

        /* Um clique real na janela do teste pode avancar o roteiro: vira falha do CT-56, nao queda. */
        if (passo->type != STEP_QUIZ) break;

        answer_current_question((passo->correct_option + 1) % passo->option_count);
        rodar_por(0.4);

        if (erro == FAILSAFE_WRONG_ANSWERS - 1)
        {
            gravar_evidencia_do_quiz("docs/fds/testes/evidencias/failsafe-terceiro-erro.png");
        }

        continue_after_answer();
    }

    bool foi_ao_relatorio = current_step_index == REPORT_STEP;

    rodar_por(0.1);
    advance_step();
    rodar_ate_a_tela(DAY_END_CARD_SCREEN, 5.0);
    bool cartao_do_failsafe = current_screen == DAY_END_CARD_SCREEN &&
                              strcmp(current_card_subtitle_line_1, DAY_END_CARD_FAILSAFE_LINE_1) == 0;

    rodar_por(2.0);
    gravar_evidencia_do_cartao("docs/fds/testes/evidencias/fim-do-dia-failsafe.png");

    checar("CT-56", "Failsafe passa pelo relatorio e encerra o dia direto no cartao, e recomecar nao acumula pontos",
           pontos_zerados && foi_ao_relatorio && cartao_do_failsafe && !computer_loop_loaded &&
           current_game_state_variables.resolved_puzzles[1] &&
           current_hidden_statistic.current_overall_points == 1);

    iniciar_partida_nova();
}

/* Sair do computador no meio do dia e voltar para o mesmo ponto (CT-59). */
static void testar_saida_no_meio_do_dia(void)
{
    titulo("Sair do computador sem concluir (CT-59)");

    abrir_o_primeiro_chamado();

    /* Primeiro chamado resolvido e o segundo parado na sugestao da IARA. */
    DialogStep *primeiro = &dialog_sequence[current_step_index];

    answer_current_question(primeiro->correct_option);
    continue_after_answer();
    ask_iara();

    int passo_antes = current_step_index;
    int pontos_antes = current_hidden_statistic.current_overall_points;
    int memoria_antes = iara_memory;

    /* A cobranca da chefia precisa caber antes do botao de sair. */
    ticket_time = BOSS_SECOND_DELAY;
    rodar_por(SEGUNDOS_DE_TEXTO);
    gravar_evidencia_do_quiz("docs/fds/testes/evidencias/sair-do-computador.png");

    float tarefa = taskbar_rect.height * 0.62f;
    float inicio_da_cobranca = taskbar_rect.x + (taskbar_rect.height * 0.14f * 5.0f) + (taskbar_rect.width * 0.34f);
    float fim_da_cobranca = inicio_da_cobranca + MeasureTextEx(default_game_font, get_boss_message(), tarefa, tarefa * QUIZ_LETTER_SPACING_RATIO).x;
    bool barra_cabe = fim_da_cobranca <= get_taskbar_exit_rect().x;

    bool esc_nao_fecha = !escape_closes_current_screen();

    leave_computer();
    rodar_ate_a_tela(IN_GAME_SCREEN, 5.0);

    bool voltou_ao_mapa = current_screen == IN_GAME_SCREEN && !computer_loop_loaded &&
                          !current_game_state_variables.is_resolved && !computer_failsafe_triggered &&
                          current_hidden_statistic.current_overall_points == pontos_antes;

    rodar_por(0.2);
    enter_computer_screen = true;
    rodar_ate_a_tela(COMPUTER_SCREEN, 5.0);
    rodar_por(0.5);

    bool retomou = current_screen == COMPUTER_SCREEN && current_step_index == passo_antes &&
                   current_ticket_view == TICKET_SUGGESTION && ticket_asked_iara &&
                   ticket_results[0].outcome == TASK_SOLVED_ALONE && !computer_exit_finished &&
                   iara_memory == memoria_antes;

    /* Termina o dia e confirma que o que foi feito antes de sair conta uma vez so. */
    send_without_checking();

    while (step_is_ticket(&dialog_sequence[current_step_index]))
    {
        resolver_o_chamado();
    }

    bool pontos_certos = current_hidden_statistic.current_overall_points ==
                         pontos_antes + ((TICKET_COUNT - 1) * POINTS_SOLVED_ALONE);

    rodar_por(0.1);
    advance_step();
    rodar_ate_a_tela(IN_GAME_SCREEN, 5.0);
    leave_office = true;
    rodar_por(0.1);
    iniciar_partida_nova();

    checar("CT-59", "Sair do computador volta ao mapa sem concluir, e voltar retoma o mesmo ponto com os pontos certos",
           barra_cabe && esc_nao_fecha && voltou_ao_mapa && retomou && pontos_certos);

    /* O INICIAR acima e uma partida nova: os chamados recomecam, sem herdar o ponto anterior. */
    checar("CT-60", "Partida nova recomeca os chamados do inicio",
           current_step_index == 0 && ticket_results[0].outcome == TASK_PENDING && unchecked_sends == 0);
}

/* Acha a marcacao que resolve a mesa aberta, testando todas, como prova de que ela existe. */
static void preencher_a_mesa_certa(DialogStep *mesa)
{
    int choices[MAX_TRIAGE_CARDS] = {0};

    for (int combinacao = 0; combinacao < (1 << mesa->card_count); combinacao++)
    {
        for (int c = 0; c < mesa->card_count; c++) choices[c] = (combinacao >> c) & 1;

        if (count_board_wrong(mesa, choices) == 0)
        {
            for (int c = 0; c < mesa->card_count; c++) triage_choices[c] = choices[c];
            return;
        }
    }
}

/* Joga um dia dentro do computador: resolve cada chamado, responde as conversas e assina. */
static void jogar_o_computador(int opcao_das_conversas)
{
    char arquivo[96];
    int dia = current_game_state_variables.current_day;

    while (current_step_index < REPORT_STEP && !WindowShouldClose())
    {
        DialogStep *passo = &dialog_sequence[current_step_index];

        rodar_por(0.3);

        if (passo->type == STEP_STATEMENT)
        {
            advance_step();
        }
        else if (passo->type == STEP_CHOICE)
        {
            snprintf(arquivo, sizeof(arquivo), "docs/fds/testes/evidencias/dia-%d-conversa.png", dia);
            gravar_evidencia_do_quiz(arquivo);
            choose_day_option(passo, opcao_das_conversas);
        }
        else if (passo->type == STEP_QUIZ)
        {
            resolver_o_chamado();
        }
        else if (dia == 1)
        {
            resolver_o_chamado();
        }
        else
        {
            snprintf(arquivo, sizeof(arquivo), "docs/fds/testes/evidencias/dia-%d-mesa.png", dia);
            preencher_a_mesa_certa(passo);
            rodar_por(0.1);
            gravar_evidencia_do_quiz(arquivo);

            /* Mostra o que o jogador ve depois de enviar, inclusive o resultado da mini-IA. */
            submit_triage();
            rodar_por(0.1);
            snprintf(arquivo, sizeof(arquivo), "docs/fds/testes/evidencias/dia-%d-enviada.png", dia);
            gravar_evidencia_do_quiz(arquivo);
            continue_after_answer();
        }
    }

    rodar_por(0.1);
    advance_step();
}

/* A campanha inteira pela maquina de estados: do Dia 1 ao final (CT-71 e CT-72). */
static void testar_campanha(void)
{
    titulo("Campanha do Dia 1 ao Dia 100 (CT-71 e CT-72)");

    double inicio = GetTime();
    int dias_jogados = 0;
    int flashes_vistos = 0;
    int dias_de_salto = 0;
    int dia_anterior = 0;
    bool dias_em_ordem = true;

    iniciar_partida_nova();

    while (current_screen != ENDING_CARD_SCREEN && GetTime() - inicio < 240.0 && !WindowShouldClose())
    {
        int dia = current_game_state_variables.current_day;

        if (dia != dia_anterior)
        {
            if (dia != dia_anterior + 1) dias_em_ordem = false;
            dia_anterior = dia;
        }

        if (current_screen == DAY_TRANSITION_SCREEN)
        {
            if (current_game_state_variables.day_type == FLASH_DAY)
            {
                flashes_vistos++;
                rodar_por(0.05);
                advance_to_next_day();
            }
            else
            {
                dias_de_salto++;
                while (current_game_state_variables.current_day == dia && !WindowShouldClose()) handle_state_machine();
            }
            continue;
        }

        if (current_screen == SCREEN_NONE) handle_state_machine();

        /* Pula o cartao de chegada e joga o dia. */
        current_screen = IN_GAME_SCREEN;
        dias_jogados++;

        /* Investiga todo dia que tem o que investigar: e o que abre as evidencias. */
        if (calendar_has_investigation(dia))
        {
            toggle_mural_note();
            if (dia == 58)
            {
                rodar_por(0.05);
                gravar_evidencia_do_jogo("docs/fds/testes/evidencias/mural-do-dia-58.png");
            }
            toggle_mural_note();
        }

        enter_computer_screen = true;
        rodar_ate_a_tela(COMPUTER_SCREEN, 5.0);
        jogar_o_computador((dia == 12) ? 1 : 0);
        rodar_ate_a_tela(IN_GAME_SCREEN, 5.0);

        if (dia == 89)
        {
            rodar_por(0.3);
            gravar_evidencia_do_jogo("docs/fds/testes/evidencias/escritorio-no-dia-89.png");
        }

        leave_office = true;
        rodar_ate_a_tela(DAY_END_CARD_SCREEN, 5.0);
        render_calendar_day_card_finished = true;
        handle_state_machine();
    }

    GameEnding final_da_partida = get_game_ending();

    rodar_por(0.1);
    rodar_por(2.0);
    gravar_evidencia_do_cartao("docs/fds/testes/evidencias/final-ruptura.png");

    printf("           %d dias jogados, %d flashes, %d dias de salto, em %.0fs\n", dias_jogados, flashes_vistos, dias_de_salto, GetTime() - inicio);
    printf("           Automacao %u, Percepcao %u, Vinculo %u, pontos %d\n",
           current_hidden_statistic.current_automation_points - HIDDEN_STATISTIC_START,
           current_hidden_statistic.current_perception_points - HIDDEN_STATISTIC_START,
           current_hidden_statistic.current_human_bond_points - HIDDEN_STATISTIC_START,
           current_hidden_statistic.current_overall_points);

    checar("CT-71", "Campanha passa pelos 100 dias em ordem: 9 jogaveis, 14 flashes e o resto em salto",
           dias_jogados == 9 && flashes_vistos == 14 && dias_de_salto == 100 - 9 - 14 && dias_em_ordem &&
           current_game_state_variables.resolved_puzzles[TOTAL_GAME_DAYS]);
    checar("CT-72", "Investigar, conversar e fechar a prova leva ao Final D, com as 3 evidencias e a Mariana",
           current_screen == ENDING_CARD_SCREEN && final_da_partida == ENDING_RUPTURE &&
           current_game_state_variables.found_mariana && current_game_state_variables.proof_succeeded &&
           current_game_state_variables.evidence_mask == (EVIDENCE_NO_RESIGNATION_LETTER | EVIDENCE_BADGE_AFTER_LEAVING | EVIDENCE_NO_HUMAN_ORDER));

    /* Depois do final o jogo pergunta o que fazer; SAIR PARA O MENU volta ao menu e INICIAR comeca outra partida do Dia 1. */
    render_calendar_day_card_finished = true;
    handle_state_machine();

    bool abriu_a_escolha = current_screen == ENDING_CHOICE_SCREEN && current_game_state_variables.current_screen == PLAYING_SCREEN;

    choose_ending_option(ENDING_CHOICE_MENU);
    handle_state_machine();

    bool voltou_ao_menu = abriu_a_escolha && current_game_state_variables.current_screen == MENU_SCREEN;

    unload_menu();
    iniciar_partida_nova();   /* o save tem a campanha terminada: carregar esse save recomeca do Dia 1 */

    checar("CT-73", "Depois do final, SAIR PARA O MENU volta ao menu e INICIAR recomeca do Dia 1 sem herdar nada",
           voltou_ao_menu && current_game_state_variables.current_day == 1 &&
           current_game_state_variables.evidence_mask == 0 && !current_game_state_variables.found_mariana &&
           current_hidden_statistic.current_perception_points == HIDDEN_STATISTIC_START);

    /* Retomar um save: o jogo volta no dia em que parou, seja qual for o tipo dele (CA4). */
    unload_game_loop();
    start_game_day(5);
    current_game_state_variables.current_screen = retomar_partida_do_save();
    bool retomou_no_salto = current_screen == DAY_TRANSITION_SCREEN && current_game_state_variables.current_day == 5 &&
                            current_game_state_variables.day_type == JUMP_DAY;

    unload_game_loop();
    start_game_day(27);
    current_game_state_variables.current_screen = retomar_partida_do_save();
    bool retomou_no_dia = current_screen == SCREEN_NONE && current_game_state_variables.current_day == 27 && active_script->day == 27;

    /* Fechado no cartao de fim do dia: o dia ja estava encerrado, entao segue para o proximo. */
    unload_game_loop();
    start_game_day(12);
    current_game_state_variables.resolved_puzzles[12] = true;
    current_game_state_variables.current_screen = retomar_partida_do_save();
    bool seguiu_para_o_proximo = current_game_state_variables.current_day == 13 && current_screen == DAY_TRANSITION_SCREEN;

    checar("CT-75", "Save retoma no salto, no dia jogavel com o roteiro certo e depois de um dia ja encerrado",
           retomou_no_salto && retomou_no_dia && seguiu_para_o_proximo);

    iniciar_partida_nova();
}

/* ------------------------------------------------------------------------ */
/* US14: ignorar os NPCs nao bloqueia o progresso (CT-79, PI2-251)            */
/* ------------------------------------------------------------------------ */

/* Mesma lista de obstaculos que o jogo usa para andar: moveis e NPCs que barram a passagem. */
static Rectangle obstaculos_com_npcs[OBSTACLE_COUNT + NPC_COUNT];
static int total_obstaculos_com_npcs = 0;

static void atualizar_obstaculos_com_npcs(void)
{
    update_obstacle_recs();
    total_obstaculos_com_npcs = get_player_movement_obstacles(obstaculos_com_npcs);
}

/* Livre de moveis, de NPCs e dentro das paredes. */
static bool posicao_livre_com_npcs(float px, float py)
{
    Rectangle hitbox = hitbox_em(px, py);

    if (collides_with_any(hitbox, obstaculos_com_npcs, total_obstaculos_com_npcs)) return false;

    return dentro_do_mapa(hitbox);
}

/* Na zona do objetivo e longe de todo NPC: ali o ESPACO vai para o objetivo, e nao para uma conversa. */
static bool chegou_sem_npc_por_perto(float px, float py, Rectangle zona)
{
    Rectangle hitbox = hitbox_em(px, py);

    return CheckCollisionRecs(hitbox, zona) && npc_get_nearby(hitbox, get_scale()) < 0;
}

/* Mesma busca de percurso_do_jogador.h, mas com os NPCs no caminho e o destino longe deles. */
static bool calcular_caminho_desviando_dos_npcs(Rectangle zona, Vector2 origem, int *passos_do_caminho)
{
    float passo = DEFAULT_PLAYER_MOVEMENT_SPEED * get_scale();

    const int di[4] = {1, -1, 0, 0};
    const int dj[4] = {0, 0, 1, -1};

    memset(veio_de, 0, sizeof(veio_de));
    tamanho_caminho = 0;

    int inicio = 0;
    int fim = 0;

    veio_de[GRADE_CENTRO][GRADE_CENTRO] = 5;
    fila[fim++] = GRADE_CENTRO * GRADE + GRADE_CENTRO;

    while (inicio < fim)
    {
        int atual = fila[inicio++];
        int i = atual / GRADE;
        int j = atual % GRADE;

        if (chegou_sem_npc_por_perto(origem.x + (i - GRADE_CENTRO) * passo,
                                     origem.y + (j - GRADE_CENTRO) * passo, zona))
        {
            while (veio_de[i][j] != 5)
            {
                caminho_i[tamanho_caminho] = i;
                caminho_j[tamanho_caminho] = j;
                tamanho_caminho++;

                int de_onde = veio_de[i][j] - 1;
                i -= di[de_onde];
                j -= dj[de_onde];
            }

            caminho_i[tamanho_caminho] = GRADE_CENTRO;
            caminho_j[tamanho_caminho] = GRADE_CENTRO;
            tamanho_caminho++;

            *passos_do_caminho = tamanho_caminho - 1;
            return true;
        }

        for (int d = 0; d < 4; d++)
        {
            int ni = i + di[d];
            int nj = j + dj[d];

            if (ni < 0 || ni >= GRADE || nj < 0 || nj >= GRADE) continue;
            if (veio_de[ni][nj] != 0) continue;

            if (!posicao_livre_com_npcs(origem.x + (ni - GRADE_CENTRO) * passo,
                                        origem.y + (nj - GRADE_CENTRO) * passo)) continue;

            veio_de[ni][nj] = (unsigned char)(d + 1);
            fila[fim++] = ni * GRADE + nj;
        }
    }

    return false;
}

/* Um quadro de andar como o handle_player_input(), com os NPCs como obstaculo, e sem
 * nunca apertar ESPACO: handle_map_interactables() roda, mas nenhuma conversa abre. */
static void andar_um_passo_ignorando_npcs(int dx, int dy, bool desenhar)
{
    float speed = DEFAULT_PLAYER_MOVEMENT_SPEED * get_scale();

    if (dx != 0 && dy != 0) speed *= 0.7071f;

    if      (dx == 0 && dy < 0)  current_direction = NORTH;
    else if (dx == 0 && dy > 0)  current_direction = SOUTH;
    else if (dx < 0  && dy == 0) current_direction = WEST;
    else                         current_direction = EAST;

    current_estagiario_texture_direction = estagiario_texture[current_direction];
    walk_time += 1.0f / 60.0f;

    update_collision_rec();
    current_estagiario_position.x = move_axis(current_estagiario_position.x, dx * speed,
                                              estagiario_collision_rec, true,
                                              obstaculos_com_npcs, total_obstaculos_com_npcs);
    update_collision_rec();
    current_estagiario_position.y = move_axis(current_estagiario_position.y, dy * speed,
                                              estagiario_collision_rec, false,
                                              obstaculos_com_npcs, total_obstaculos_com_npcs);
    update_collision_rec();
    handle_map_collisions();
    handle_map_interactables();

    if (!desenhar) return;

    /* Mesmo desenho do jogo: escritorio, NPCs e jogador na ordem certa. */
    BeginDrawing();
    ClearBackground(BG_COLOR);
    render_office_with_glass();
    render_control_tips();
    render_day_counter();
    render_interact_arrow(get_next_objective_rectangle());
    EndDrawing();
}

/* Evidencia da US14: o mesmo quadro de gravar_evidencia_do_jogo(), mas com os NPCs no escritorio. */
static void gravar_evidencia_com_npcs(const char *arquivo)
{
    RenderTexture2D alvo = LoadRenderTexture(GetScreenWidth(), GetScreenHeight());

    BeginTextureMode(alvo);
    ClearBackground(BG_COLOR);

    render_office_scene();
    render_control_tips();
    render_day_counter();
    render_interact_arrow(get_next_objective_rectangle());

    EndTextureMode();

    Image imagem = LoadImageFromTexture(alvo.texture);
    ImageFlipVertical(&imagem);
    ExportImage(imagem, arquivo);

    UnloadImage(imagem);
    UnloadRenderTexture(alvo);
}

/* Leva a partida do save "Fluxo" ate a escolha que vem depois do cartao do final. */
static void chegar_na_escolha_do_final(void)
{
    iniciar_partida_nova();
    start_game_day(TOTAL_GAME_DAYS);
    current_game_state_variables.resolved_puzzles[TOTAL_GAME_DAYS] = true;
    current_game_state_variables.evidence_mask = EVIDENCE_NO_RESIGNATION_LETTER;
    current_hidden_statistic.current_perception_points = HIDDEN_STATISTIC_START + 3;
    show_ending();
    render_calendar_day_card_finished = true;
    handle_state_machine();
}

/* PI2-318: no fim da campanha e no fim de uma partida da Sobrevivencia, o jogador escolhe entre jogar de novo e sair. */
static void testar_escolha_depois_do_final(void)
{
    titulo("Escolha no fim da partida (CT-106 e CT-107)");
    etapa("depois do cartao do final, JOGAR NOVAMENTE recomeca do Dia 1 no mesmo save e SAIR pede confirmacao");

    chegar_na_escolha_do_final();

    bool abriu_a_escolha = current_screen == ENDING_CHOICE_SCREEN && ending_choice_selected == ENDING_CHOICE_PLAY_AGAIN &&
                           !is_game_loop_finished();

    /* Os primeiros quadros nao leem teclas: quem pulou o cartao com ESPACO nao escolhe sem querer. */
    rodar_por(0.2);
    bool esperou_antes_de_ler = current_screen == ENDING_CHOICE_SCREEN && !is_game_loop_finished();

    /* SAIR PARA A AREA DE TRABALHO so abre a confirmacao: nada fecha sem o jogador confirmar. */
    choose_ending_option(ENDING_CHOICE_QUIT);
    bool sair_pede_confirmacao = confirm_is_open() && !is_game_loop_finished() && !is_game_loop_quit_requested();
    confirm_close();

    choose_ending_option(ENDING_CHOICE_PLAY_AGAIN);
    handle_state_machine();
    bool foi_para_o_carregamento = current_game_state_variables.current_screen == LOADING_SCREEN;
    bool voltou_a_partida = esperar_tela(PLAYING_SCREEN, 20.0);
    rodar_por(0.2);

    checar("CT-106", "Depois do final, JOGAR NOVAMENTE recomeca do Dia 1 no mesmo save, sem herdar nada, e SAIR pede confirmacao",
           abriu_a_escolha && esperou_antes_de_ler && sair_pede_confirmacao && foi_para_o_carregamento && voltou_a_partida &&
           active_save_is_set() && strcmp(active_save_name(), "Fluxo") == 0 &&
           current_game_state_variables.current_day == 1 && !current_game_state_variables.resolved_puzzles[TOTAL_GAME_DAYS] &&
           current_game_state_variables.evidence_mask == 0 &&
           current_hidden_statistic.current_perception_points == HIDDEN_STATISTIC_START);

    etapa("no fim de uma partida da Sobrevivencia: MENU DA SOBREVIVENCIA e SAIR PARA O MENU");

    unload_game_loop();
    current_game_state_variables.current_screen = MENU_SCREEN;
    initialize_menu_variables();
    sv_audio_disable(true);
    active_save_set(SAVE_MODE_SURVIVAL, "Fluxo");
    current_game_state_variables.current_screen = begin_loading_active_save();
    esperar_tela(SURVIVAL_SCREEN, 20.0);

    /* Partidas marcadas como "com cheat": nao entram no ranking de verdade de quem roda os testes. */
    start_run();
    sv_run.cheated = true;
    abandon_run();
    bool tela_com_escolha = screen == SCREEN_OVER && over_selected == OVER_SURVIVAL_MENU;

    choose_over_option(OVER_SURVIVAL_MENU);
    bool voltou_ao_inicio_do_modo = screen == SCREEN_HUB && hub_selected == 0 && !leave_to_menu;

    start_run();
    sv_run.cheated = true;
    abandon_run();
    choose_over_option(OVER_MAIN_MENU);
    handle_state_machine();
    bool saiu_para_o_menu = current_game_state_variables.current_screen == MENU_SCREEN;

    checar("CT-107", "No fim da partida da Sobrevivencia, MENU DA SOBREVIVENCIA volta ao inicio do modo, com JOGAR marcado, e SAIR PARA O MENU leva ao menu",
           tela_com_escolha && voltou_ao_inicio_do_modo && saiu_para_o_menu);

    rodar_por(0.5);
}

/* Percorre o caminho calculado. Devolve false se algum passo travar ou abrir conversa. */
static bool percorrer_caminho_ignorando_npcs(Vector2 origem, bool desenhar, bool *abriu_conversa)
{
    for (int k = tamanho_caminho - 2; k >= 0 && !WindowShouldClose(); k--)
    {
        Vector2 atual = posicao_do_caminho(origem, k + 1);
        Vector2 proxima = posicao_do_caminho(origem, k);

        int dx = (proxima.x > atual.x) - (proxima.x < atual.x);
        int dy = (proxima.y > atual.y) - (proxima.y < atual.y);

        andar_um_passo_ignorando_npcs(dx, dy, desenhar);

        if (active_npc_id >= 0) *abriu_conversa = true;

        /* Um NPC no meio do caminho faria o jogador parar antes da proxima casa. */
        if (fabsf(current_estagiario_position.x - proxima.x) > 0.5f ||
            fabsf(current_estagiario_position.y - proxima.y) > 0.5f) return false;
    }

    walk_time = 0.0f;
    return true;
}

/* Joga os 9 dias jogaveis sem nunca conversar com um NPC: so anda, usa o computador e sai pela porta. */
static void testar_ignorar_npcs(void)
{
    titulo("US14: ignorar os NPCs nao bloqueia o progresso (CT-79)");
    etapa("anda desviando dos NPCs, nunca aperta ESPACO perto deles e conclui cada dia");

    double inicio = GetTime();
    int dias_jogados = 0;
    int dias_concluidos = 0;
    int dia_com_falha = 0;
    bool algum_npc_barra_o_caminho = false;
    bool abriu_conversa = false;

    iniciar_partida_nova();

    while (current_screen != ENDING_CARD_SCREEN && GetTime() - inicio < 240.0 && !WindowShouldClose())
    {
        int dia = current_game_state_variables.current_day;

        if (current_screen == DAY_TRANSITION_SCREEN)
        {
            if (current_game_state_variables.day_type == FLASH_DAY)
            {
                rodar_por(0.05);
                advance_to_next_day();
            }
            else
            {
                while (current_game_state_variables.current_day == dia && !WindowShouldClose()) handle_state_machine();
            }
            continue;
        }

        if (current_screen == SCREEN_NONE) handle_state_machine();

        /* Pula o cartao de chegada: o jogador esta na porta de entrada. */
        current_screen = IN_GAME_SCREEN;
        dias_jogados++;

        bool desenhar = (dias_jogados == 1);
        color_to_fade.a = 255; /* O escritorio ja apareceu por inteiro, como depois do fade do jogo. */
        estagiario_computer_collision_rectangle = get_computer_collision_rectangle();
        atualizar_obstaculos_com_npcs();

        for (int npc = 0; npc < NPC_COUNT; npc++)
        {
            if (npc_blocks_player(npc)) algum_npc_barra_o_caminho = true;
        }

        /* 1. Da entrada ate o computador, sem conversar com ninguem. */
        Vector2 entrada = current_estagiario_position;
        int passos_ate_o_computador = 0;
        bool chegou_ao_computador =
            calcular_caminho_desviando_dos_npcs(estagiario_computer_collision_rectangle, entrada, &passos_ate_o_computador) &&
            percorrer_caminho_ignorando_npcs(entrada, desenhar, &abriu_conversa);

        handle_map_interactables();

        /* Com nenhum NPC por perto, o ESPACO cai no ramo do computador de handle_map_interactables(). */
        bool espaco_abre_o_computador = chegou_ao_computador && is_near_computer && nearby_npc_id < 0 &&
                                        !is_hint_note_open() && !current_game_state_variables.is_resolved;

        if (desenhar) gravar_evidencia_com_npcs("docs/fds/testes/evidencias/us14-computador-sem-npc.png");

        if (!espaco_abre_o_computador)
        {
            if (dia_com_falha == 0) dia_com_falha = dia;
            break;
        }

        enter_computer_screen = true;
        rodar_ate_a_tela(COMPUTER_SCREEN, 5.0);
        jogar_o_computador(0);
        rodar_ate_a_tela(IN_GAME_SCREEN, 5.0);

        /* 2. Do computador ate a porta, de novo sem conversar. */
        atualizar_obstaculos_com_npcs();
        Vector2 computador = current_estagiario_position;
        int passos_ate_a_porta = 0;
        bool chegou_a_porta =
            calcular_caminho_desviando_dos_npcs(get_exit_zone(), computador, &passos_ate_a_porta) &&
            percorrer_caminho_ignorando_npcs(computador, desenhar, &abriu_conversa);

        handle_map_interactables();

        bool espaco_abre_a_porta = chegou_a_porta && is_near_exit && nearby_npc_id < 0 && !is_near_hint;

        if (desenhar)
        {
            etapa(TextFormat("      Dia %d: %d passos ate o computador e %d ate a porta, sem conversa",
                             dia, passos_ate_o_computador, passos_ate_a_porta));
            gravar_evidencia_com_npcs("docs/fds/testes/evidencias/us14-porta-sem-npc.png");
        }

        if (!espaco_abre_a_porta)
        {
            if (dia_com_falha == 0) dia_com_falha = dia;
            break;
        }

        leave_office = true;
        rodar_ate_a_tela(DAY_END_CARD_SCREEN, 5.0);
        render_calendar_day_card_finished = true;
        handle_state_machine();

        /* O dia conta como concluido se foi salvo e o jogo seguiu: para o proximo dia ou, no ultimo, para o final. */
        if (current_game_state_variables.resolved_puzzles[dia] &&
            (current_game_state_variables.current_day > dia || current_screen == ENDING_CARD_SCREEN))
        {
            dias_concluidos++;
        }
        else if (dia_com_falha == 0)
        {
            dia_com_falha = dia;
        }
    }

    if (dia_com_falha != 0) etapa(TextFormat("      travou no Dia %d", dia_com_falha));
    etapa(TextFormat("      %d de 9 dias concluidos sem falar com nenhum NPC, em %.0fs",
                     dias_concluidos, GetTime() - inicio));

    checar("CT-79", "Sem falar com nenhum NPC, o jogador conclui os 9 dias jogaveis e chega ao final",
           algum_npc_barra_o_caminho && !abriu_conversa && active_npc_id < 0 && dia_com_falha == 0 &&
           dias_jogados == 9 && dias_concluidos == 9 && current_screen == ENDING_CARD_SCREEN);

    iniciar_partida_nova();
}

/* Confere, em cada dia, se os textos dos botoes da mesa cabem neles e se a mesa cabe na janela da IARA. */
static int conferir_mesas_na_janela(int largura, int altura)
{
    float screen_h = altura * MONITOR_SCREEN_HEIGHT_RATIO;
    float screen_w = screen_h * MONITOR_SCREEN_ASPECT;

    if (screen_w > largura * MONITOR_SCREEN_MAX_WIDTH_RATIO)
    {
        screen_w = largura * MONITOR_SCREEN_MAX_WIDTH_RATIO;
        screen_h = screen_w / MONITOR_SCREEN_ASPECT;
    }

    float janela_h = screen_h - (screen_h * TASKBAR_HEIGHT_RATIO) - (screen_h * DESKTOP_WINDOW_MARGIN_RATIO * 2.0f);
    float win_w = screen_w * DESKTOP_WINDOW_WIDTH_RATIO;
    float win_h = janela_h - (janela_h * WINDOW_ART_TITLE_RATIO);
    float vao = win_h * OPTION_SPACING_RATIO;
    float largura_da_linha = win_w * QUIZ_MAX_WIDTH_RATIO;
    float largura_da_marca = win_w * BOARD_BUTTON_WIDTH_RATIO;
    float largura_do_envio = (largura_da_linha - (win_w * SUGGESTION_BUTTON_GAP_RATIO)) / 2.0f;
    int problemas = 0;

    quiz_area_rect = (Rectangle){0, 0, win_w, win_h};

    for (int d = 0; d < DAY_SCRIPT_COUNT; d++)
    {
        select_day_script(day_scripts[d].day);

        float por_altura = win_h * QUIZ_FONT_SIZE_RATIO;
        float por_largura = (largura_da_linha * QUIZ_TEXT_FIT_RATIO) / get_longest_text_width_per_font_size();

        quiz_font_size = (por_altura < por_largura) ? por_altura : por_largura;

        for (int p = 0; p < TOTAL_STEPS; p++)
        {
            const DialogStep *passo = &dialog_sequence[p];

            if (passo->type != STEP_TRIAGE) continue;

            float primeira_linha = (win_h * QUIZ_BOX_TOP_MARGIN_RATIO) + (passo->line_count * quiz_font_size) +
                                   ((passo->line_count - 1) * win_h * QUIZ_LINE_SPACING_RATIO) +
                                   (win_h * QUIZ_PADDING_Y_RATIO * 2.0f) + vao;
            bool tem_mini_ia = passo->board_mode == BOARD_TRAINING;
            float altura_da_linha = get_board_row_height(passo, primeira_linha, tem_mini_ia);
            int linhas_depois = passo->card_count + (tem_mini_ia ? 1 : 0);
            float fim_da_mesa = primeira_linha + (linhas_depois * (altura_da_linha + vao)) + (2.0f * altura_da_linha) + vao;
            const char *textos[] = {TextFormat("[%s]", passo->choice_labels[0]), TextFormat("[%s]", passo->choice_labels[1]),
                                    "Perguntar à IARA", passo->submit_label};
            float larguras[] = {largura_da_marca, largura_da_marca, largura_do_envio, largura_do_envio};

            if (fim_da_mesa > win_h)
            {
                printf("           Dia %d em %dx%d: a mesa pede %.0f px e so ha %.0f px\n", day_scripts[d].day, largura, altura, fim_da_mesa, win_h);
                problemas++;
            }

            for (int t = 0; t < 4; t++)
            {
                Rectangle botao = {0, 0, larguras[t], altura_da_linha};
                float fonte = get_board_button_font_size(textos[t], botao);
                float texto = MeasureTextEx(default_game_font, textos[t], fonte, fonte * BUTTON_LETTER_SPACING_RATIO).x;

                if (texto > botao.width || fonte > botao.height || fonte < 9.0f)
                {
                    printf("           Dia %d em %dx%d: \"%s\" tem %.0f px, fonte %.1f, em botao de %.0fx%.0f\n",
                           day_scripts[d].day, largura, altura, textos[t], texto, fonte, botao.width, botao.height);
                    problemas++;
                }
            }
        }
    }

    select_day_script(current_game_state_variables.current_day);

    return problemas;
}

static void testar_layout_do_quiz(void)
{
    titulo("Layout da tela do computador (CT-35)");

    /* Minima, padrao em monitor 1080p, 1080p, 1440p, 4:3 e 21:9. */
    int janelas[][2] = {{960, 540}, {1280, 720}, {1632, 918}, {1920, 1080}, {2560, 1440}, {1024, 768}, {2560, 1080}};
    int problemas = 0;
    int problemas_nas_mesas = 0;

    for (int i = 0; i < (int)(sizeof(janelas) / sizeof(janelas[0])); i++)
    {
        problemas += conferir_layout_na_janela(janelas[i][0], janelas[i][1]);
        problemas_nas_mesas += conferir_mesas_na_janela(janelas[i][0], janelas[i][1]);
    }

    checar("CT-35", "Texto do computador cabe na caixa, nos botoes e na janela em 7 tamanhos",
           problemas == 0);
    checar("CT-76", "Botoes das mesas de todos os dias cabem, com o texto legivel, em 7 tamanhos",
           problemas_nas_mesas == 0);
}

/* Textos do Sobrevivencia: nenhuma carta de escolha deixa texto sobre texto ou fora da carta,
 * e o botao de velocidade nao toca no resto do HUD, em varios tamanhos de janela. */
static int problemas_da_carta(const SvChoice *escolha)
{
    SvCardLayout layout;
    char mudancas[SV_CHOICE_LINES][96];
    int n = sv_choice_lines(escolha, mudancas);
    int problemas = 0;

    sv_levelup_layout(escolha, &layout);

    if (layout.bottom > SV_CARD_H - SV_CARD_BOTTOM_MARGIN + 0.01f) problemas++;                       /* passa do fim da carta */
    if (layout.desc_size < SV_CARD_DESC_MIN) problemas++;                                              /* descricao ilegivel */
    if (layout.desc_lines > SV_CARD_MAX_DESC_LINES) problemas++;
    if (sv_text_width(sv_choice_title(escolha), layout.title_size) > SV_CARD_W - 2.0f * SV_CARD_TEXT_MARGIN + 0.5f) problemas++;
    if (layout.changes_y < SV_CARD_DESC_Y + layout.desc_lines * layout.desc_size * 1.15f) problemas++; /* mudancas por cima da descricao */

    for (int k = 0; k < n; k++)
    {
        if (sv_text_width(mudancas[k], SV_CARD_CHANGE_MIN) > SV_CARD_W - 2.0f * SV_CARD_TEXT_MARGIN) problemas++;
    }
    return problemas;
}

static void testar_textos_do_sobrevivencia(void)
{
    int problemas = 0;
    int cartas = 0;
    int janelas[][2] = {{960, 540}, {1280, 720}, {1920, 1080}, {1024, 768}, {2560, 1080}};
    int problemas_do_botao = 0;

    titulo("Textos das cartas e do HUD do Sobrevivencia (UX-23 e UX-24)");
    sv_audio_disable(true);
    sv_game_start(11);

    for (int w = 0; w < W_COUNT; w++)
    {
        SvChoice nova = {0, w};

        problemas += problemas_da_carta(&nova);
        cartas++;
        for (int nivel = 1; nivel < 5; nivel++)
        {
            SvChoice evolui = {1, w};

            sv_cheat_set_weapon(w, nivel);
            problemas += problemas_da_carta(&evolui);
            cartas++;
        }
        sv_cheat_set_weapon(w, 0);
    }
    for (int p = 0; p < P_COUNT; p++)
    {
        SvChoice novo = {2, p};

        problemas += problemas_da_carta(&novo);
        cartas++;
        for (int nivel = 1; nivel < 5; nivel++)
        {
            SvChoice evolui = {3, p};

            sv_cheat_set_passive(p, nivel);
            problemas += problemas_da_carta(&evolui);
            cartas++;
        }
        sv_cheat_set_passive(p, 0);
    }
    {
        SvChoice marmita = {4, 0};
        SvChoice banco = {5, 0};

        problemas += problemas_da_carta(&marmita) + problemas_da_carta(&banco);
        cartas += 2;
    }

    checar("UX-23", "O texto de todas as cartas de escolha (poderes e passivos, novos e em cada nivel) cabe na carta sem ficar por cima de outro", problemas == 0 && cartas > 80);

    for (int i = 0; i < (int)(sizeof(janelas) / sizeof(janelas[0])); i++)
    {
        float ui;
        Rectangle botao;
        float largura_do_texto;

        SetWindowSize(janelas[i][0], janelas[i][1]);
        rodar_por(0.1);
        ui = sv_ui();
        botao = sv_speed_button_rect();
        largura_do_texto = sv_text_width("TEMPO  x3  [TAB]", 24.0f * ui);

        /* Dentro da tela */
        if (botao.x < 0.0f || botao.y < 0.0f || botao.x + botao.width > (float)GetScreenWidth() || botao.y + botao.height > (float)GetScreenHeight()) problemas_do_botao++;
        /* O texto cabe no botao */
        if (largura_do_texto > botao.width - 2.0f * ui) problemas_do_botao++;
        /* Abaixo do bloco do chefe (nome, barra e escudos terminam em 170) */
        if (botao.y < 170.0f * ui) problemas_do_botao++;
        /* Depois da fileira de poderes (ate 6 icones) */
        if (botao.x < 18.0f * ui + 6.0f * (48.0f + 8.0f) * ui) problemas_do_botao++;
        /* No canto de baixo, rente a borda */
        if (botao.y + botao.height < (float)GetScreenHeight() - 40.0f * ui) problemas_do_botao++;
    }
    SetWindowSize(LARGURA_JANELA, ALTURA_JANELA);
    rodar_por(0.1);

    checar("UX-24", "O botao de velocidade fica no canto de baixo, com o texto dentro dele, sem tocar no bloco do chefe nem nos poderes, em 5 tamanhos de janela", problemas_do_botao == 0);
}

/* Modos da janela: ou tela cheia, ou janela (fixa ou maximizada). */
static void testar_modos_de_janela(void)
{
    WindowMode inicial = get_windowed_mode();
    bool inicial_cheia = is_fullscreen_enabled();
    bool exclusivos = true;
    bool f11_volta = true;
    bool configuracoes_certas;
    bool preferencias_voltam;
    const char *arquivo = "iara_teste_janela.ini";

    titulo("Modos da janela: fixa, maximizada e tela cheia (UX-25 e UX-26)");

    set_window_mode(WINDOW_MODE_FIXED);
    exclusivos = exclusivos && !is_fullscreen_enabled() && !is_window_maximized_enabled() && get_window_mode() == WINDOW_MODE_FIXED;

    set_window_mode(WINDOW_MODE_MAXIMIZED);
    exclusivos = exclusivos && !is_fullscreen_enabled() && is_window_maximized_enabled();

    set_window_mode(WINDOW_MODE_FULLSCREEN);
    exclusivos = exclusivos && is_fullscreen_enabled() && !is_window_maximized_enabled();

    /* F11 sai da tela cheia para a janela que estava antes (a maximizada) e volta */
    toggle_fullscreen();
    f11_volta = f11_volta && !is_fullscreen_enabled() && is_window_maximized_enabled();
    toggle_fullscreen();
    f11_volta = f11_volta && is_fullscreen_enabled();

    /* Escolher "Janela maximizada" nas configuracoes tira da tela cheia */
    activate_settings_option(SETTINGS_MAXIMIZED);
    configuracoes_certas = !is_fullscreen_enabled() && is_window_maximized_enabled();
    activate_settings_option(SETTINGS_MAXIMIZED);
    configuracoes_certas = configuracoes_certas && !is_window_maximized_enabled() && !is_fullscreen_enabled();
    activate_settings_option(SETTINGS_FULLSCREEN);
    configuracoes_certas = configuracoes_certas && is_fullscreen_enabled() && !is_window_maximized_enabled();

    checar("UX-25", "A janela esta sempre em um so modo (fixa, maximizada ou tela cheia), e F11 e as configuracoes alternam sem deixar dois ligados",
           exclusivos && f11_volta && configuracoes_certas);

    /* As preferencias guardam a tela cheia e a janela a que ela volta */
    set_window_mode(WINDOW_MODE_MAXIMIZED);
    set_window_mode(WINDOW_MODE_FULLSCREEN);
    save_preferences(arquivo);
    set_window_mode(WINDOW_MODE_FIXED);
    load_preferences(arquivo);
    preferencias_voltam = is_fullscreen_enabled();
    toggle_fullscreen();
    preferencias_voltam = preferencias_voltam && is_window_maximized_enabled();
    remove(arquivo);

    checar("UX-26", "O iara.ini guarda a tela cheia e a janela maximizada, e carregar o arquivo reproduz os dois", preferencias_voltam);

    /* Devolve a janela como estava para os casos seguintes */
    set_window_mode(inicial);
    if (inicial_cheia) set_window_mode(WINDOW_MODE_FULLSCREEN);
    SetWindowSize(LARGURA_JANELA, ALTURA_JANELA);
    rodar_por(0.1);
}

/* Ajustes pedidos depois do teste com jogadores: fala digitada, porta, lugares dos colegas e aviso da dica. */
/* Confere as cinco opcoes de CONFIGURACOES de uma vez. */
static bool configuracoes_iguais(bool contraste, bool tela_cheia, float brilho, float musica, float efeitos)
{
    return is_high_contrast_enabled() == contraste && is_fullscreen_enabled() == tela_cheia &&
           fabsf(get_game_brightness() - brilho) < 0.001f &&
           fabsf(audio_get_music_volume() - musica) < 0.001f &&
           fabsf(audio_get_effects_volume() - efeitos) < 0.001f;
}

/* O que o jogador escolhe em CONFIGURACOES vale a sessao inteira (US20, PI2-281):
 * nenhuma tela do caminho volta as opcoes para o padrao. */
static void testar_configuracoes_na_sessao(void)
{
    titulo("Configuracoes valem a sessao inteira (CT-80)");

    bool contraste_inicial = is_high_contrast_enabled();
    bool tela_cheia_inicial = is_fullscreen_enabled();
    float brilho_inicial = get_game_brightness();
    float musica_inicial = audio_get_music_volume();
    float efeitos_inicial = audio_get_effects_volume();

    /* Todas as opcoes mudam, para nenhuma passar por ja estar no padrao. */
    bool contraste = !contraste_inicial;
    bool tela_cheia = !tela_cheia_inicial;
    float brilho = 0.8f;
    float musica = 0.3f;
    float efeitos = 0.6f;

    current_game_state_variables.current_screen = handle_menu_action(CONFIGURACOES);
    rodar_por(0.2);

    activate_settings_option(SETTINGS_CONTRAST);
    activate_settings_option(SETTINGS_FULLSCREEN);
    set_game_brightness(brilho);
    audio_set_music_volume(musica);
    audio_set_effects_volume(efeitos);
    rodar_por(0.3);

    bool nas_configuracoes = configuracoes_iguais(contraste, tela_cheia, brilho, musica, efeitos);

    /* VOLTAR AO MENU, pelo mesmo caminho da maquina de estados. Sem gravar o iara.ini:
     * o teste nao pode mexer nas preferencias de quem o executa. */
    unload_settings_screen();
    initialize_menu_variables();
    current_game_state_variables.current_screen = MENU_SCREEN;
    rodar_por(0.3);

    bool no_menu = configuracoes_iguais(contraste, tela_cheia, brilho, musica, efeitos);

    iniciar_partida_nova();
    rodar_por(0.5);

    bool no_cartao_do_dia = configuracoes_iguais(contraste, tela_cheia, brilho, musica, efeitos);

    current_screen = IN_GAME_SCREEN;
    rodar_por(0.3);

    bool no_escritorio = configuracoes_iguais(contraste, tela_cheia, brilho, musica, efeitos);

    enter_computer_screen = true;
    rodar_ate_a_tela(COMPUTER_SCREEN, 5.0);
    rodar_por(0.3);

    bool no_computador = current_screen == COMPUTER_SCREEN && configuracoes_iguais(contraste, tela_cheia, brilho, musica, efeitos);

    leave_computer();
    rodar_ate_a_tela(IN_GAME_SCREEN, 5.0);

    /* Reabrir CONFIGURACOES mostra o que foi escolhido, e nao o padrao. */
    current_game_state_variables.current_screen = handle_menu_action(CONFIGURACOES);
    rodar_por(0.2);

    bool ao_reabrir = configuracoes_iguais(contraste, tela_cheia, brilho, musica, efeitos);

    checar("CT-80", "Configuracoes escolhidas seguem valendo no menu, no cartao do dia, no escritorio, no computador e ao reabrir",
           nas_configuracoes && no_menu && no_cartao_do_dia && no_escritorio && no_computador && ao_reabrir);

    /* Devolve tudo como estava, para os casos seguintes */
    if (is_high_contrast_enabled() != contraste_inicial) activate_settings_option(SETTINGS_CONTRAST);
    if (is_fullscreen_enabled() != tela_cheia_inicial) activate_settings_option(SETTINGS_FULLSCREEN);
    set_game_brightness(brilho_inicial);
    audio_set_music_volume(musica_inicial);
    audio_set_effects_volume(efeitos_inicial);

    unload_settings_screen();
    initialize_menu_variables();
    current_game_state_variables.current_screen = MENU_SCREEN;
    rodar_por(0.2);
}

static void testar_ajustes_do_modo_historia(void)
{
    titulo("Ajustes do modo historia (UX-18 a UX-22)");

    checar("UX-18", "A fala digitada conta letras e nao bytes, entao os acentos nao quebram no meio",
           utf8_length("ação") == 4 && utf8_prefix_bytes("ação", 2) == 3 &&
           utf8_prefix_bytes("ação", 99) == (int)strlen("ação") && utf8_length(NULL) == 0);

    /* A zona de saida vai do comeco da porta ate a soleira: o jogador que chega por qualquer ponto da passagem encerra o dia. */
    bool zona_cobre_a_passagem = EXIT_ZONE_REFERENCE.y <= glass_door_reference.y &&
                                 EXIT_ZONE_REFERENCE.y + EXIT_ZONE_REFERENCE.height >= OFFICE_FRONT_BOUNDARY_Y - HITBOX_HEIGHT_AT_REFERENCE &&
                                 EXIT_ZONE_REFERENCE.x <= glass_door_reference.x &&
                                 EXIT_ZONE_REFERENCE.x + EXIT_ZONE_REFERENCE.width >= glass_door_reference.x + glass_door_reference.width;

    checar("UX-19", "A zona de saida cobre toda a faixa da porta por onde o jogador consegue chegar", zona_cobre_a_passagem);

    npc_arrange_for_day(1, get_scale(), get_map_center());
    Vector2 dia_1[NPC_COUNT];
    for (int npc = 0; npc < NPC_COUNT; npc++) dia_1[npc] = npc_get_position(npc);

    npc_arrange_for_day(3, get_scale(), get_map_center());
    bool todos_mudaram = true;
    for (int npc = 0; npc < NPC_COUNT; npc++)
    {
        Vector2 hoje = npc_get_position(npc);
        if (hoje.x == dia_1[npc].x && hoje.y == dia_1[npc].y) todos_mudaram = false;
    }
    npc_arrange_for_day(1, get_scale(), get_map_center());

    checar("UX-20", "Cada colega aparece em outro lugar no dia jogavel seguinte", todos_mudaram);

    for (int npc = 0; npc < NPC_COUNT; npc++) npc_greeted_today[npc] = true;
    active_npc_id = NPC_VASCO;
    npc_greeted_today[NPC_VASCO] = true;
    open_playable_day();
    bool todos_cumprimentam = active_npc_id == -1;
    for (int npc = 0; npc < NPC_COUNT; npc++) todos_cumprimentam = todos_cumprimentam && !npc_greeted_today[npc];

    checar("UX-21", "Num dia novo todos voltam a cumprimentar e a conversa em curso se encerra", todos_cumprimentam);

    select_day_script(1);
    current_step_index = FIRST_TICKET_STEP;
    current_wrong_answers = 0;
    ticket_time = 0.0f;
    computer_set_hint_giver("JV");
    bool calado_no_comeco = get_hint_notification() == NULL;
    current_wrong_answers = 1;
    const char *aviso = get_hint_notification();
    bool avisa_ao_errar = aviso != NULL && strstr(aviso, "JV") != NULL;
    current_wrong_answers = 0;
    ticket_time = HINT_NOTICE_DELAY;
    bool avisa_ao_demorar = get_hint_notification() != NULL;
    computer_set_hint_giver(NULL);
    bool sem_dono_sem_aviso = get_hint_notification() == NULL;
    ticket_time = 0.0f;

    checar("UX-22", "O aviso da dica aparece no computador so ao errar ou demorar, e so se alguem tem a dica do dia",
           calado_no_comeco && avisa_ao_errar && avisa_ao_demorar && sem_dono_sem_aviso);
}

int main(int argc, char **argv)
{
    bool so_sobrevivencia = argc > 1 && strcmp(argv[1], "sobrevivencia") == 0;

    SetTraceLogLevel(LOG_WARNING);

    abrir_janela_de_teste(LARGURA_JANELA, ALTURA_JANELA, "IARA - testes de fluxo");

    screen_width = GetScreenWidth();
    screen_height = GetScreenHeight();
    middle_screen_x = screen_width / 2;
    middle_screen_y = screen_height / 2;

    SetTargetFPS(60);

    printf("\n========================================================================\n");
    printf(" IARA - TESTES DE SISTEMA | Bloco 3: o jogo do inicio ao fim\n");
    printf("========================================================================\n");
    printf("\n  A janela do jogo mostra a partida de verdade durante este bloco.\n");

    /* Mesma ordem de preparo da main.c. */
    initialize_fonts();
    initialize_menu_variables();
    preparar_saves_de_teste();

    if (so_sobrevivencia)
    {
        testar_abertura();        /* o jogo precisa estar no menu */
        testar_sobrevivencia();
        testar_textos_do_sobrevivencia();

        printf("\n Bloco 3 (so Sobrevivencia): %d de %d casos aprovados\n\n", casos_ok, total_casos);
        limpar_saves_de_teste();
        save_slots_set_root(NULL);
        unload_fonts();
        CloseWindow();
        return (casos_ok == total_casos) ? 0 : 1;
    }

    testar_estado_inicial();
    testar_abertura();
    testar_creditos();
    testar_modo_e_saves();
    testar_sobrevivencia();
    testar_iniciar();
    testar_cartao_do_dia();
    testar_caminhada();
    testar_computador();
    testar_quiz();
    testar_layout_do_quiz();
    testar_textos_do_sobrevivencia();
    testar_modos_de_janela();
    testar_fim_do_dia();
    testar_caminhos_do_dia();
    testar_saida_no_meio_do_dia();
    testar_campanha();
    testar_escolha_depois_do_final();
    testar_ignorar_npcs();
    testar_ajustes_do_modo_historia();

    /* CONFIGURACOES abre a propria tela e VOLTAR devolve o jogador ao menu. */
    current_game_state_variables.current_screen = handle_menu_action(CONFIGURACOES);
    bool abriu_configuracoes = (current_game_state_variables.current_screen == SETTINGS_SCREEN);

    for (int quadro = 0; quadro < 5; quadro++)
    {
        handle_state_machine();
    }

    bool continua_nas_configuracoes = (current_game_state_variables.current_screen == SETTINGS_SCREEN);

    checar("CT-42", "Escolher CONFIGURACOES abre a tela e ela permanece aberta",
           abriu_configuracoes && continua_nas_configuracoes && activate_settings_option(SETTINGS_BACK));

    unload_settings_screen();

    testar_configuracoes_na_sessao();

    /* SAIR nao fecha a janela na hora: a main.c ainda precisa salvar e descarregar tudo. */
    int tela_apos_sair = handle_menu_action(SAIR);
    checar("CT-36", "Escolher SAIR pede o fechamento e mantem a janela viva para o save",
           is_game_to_close && tela_apos_sair == NONE && IsWindowReady());
    is_game_to_close = false;

    /* Uma tecla so nunca fecha o jogo: no menu o ESC abre a pergunta, no escritorio abre a pausa. */
    int tela_antes = current_game_state_variables.current_screen;
    bool esc_nao_fecha_nenhuma = true;
    int telas_protegidas[] = {PRE_MENU_SCREEN, MENU_SCREEN, PLAYING_SCREEN, CREDITS_SCREEN, SETTINGS_SCREEN, HELP_SCREEN};

    for (int i = 0; i < (int)(sizeof(telas_protegidas) / sizeof(telas_protegidas[0])); i++)
    {
        current_game_state_variables.current_screen = telas_protegidas[i];
        if (escape_closes_current_screen()) esc_nao_fecha_nenhuma = false;
    }
    current_game_state_variables.current_screen = tela_antes;
    checar("UX-15", "ESC na abertura, no menu, no escritorio, nos creditos, nas configuracoes e na ajuda nao fecha o jogo", esc_nao_fecha_nenhuma);

    /* A ajuda abre pelo menu e voltar leva ao menu. */
    int tela_da_ajuda = handle_menu_action(AJUDA);
    checar("UX-16", "Escolher AJUDA no menu abre a tela de ajuda", tela_da_ajuda == HELP_SCREEN);

    printf("\n------------------------------------------------------------------------\n");
    printf(" Bloco 3: %d de %d casos aprovados", casos_ok, total_casos);

    if (casos_ok != total_casos) printf(" | %d FALHA(S)", total_casos - casos_ok);

    printf("\n========================================================================\n\n");

    /* Encerrar com a partida recomecada libera tudo, e uma segunda chamada nao faz nada. */
    unload_game_loop();
    unload_game_loop();

    limpar_saves_de_teste();
    save_slots_set_root(NULL);

    unload_fonts();
    CloseWindow();

    return (casos_ok == total_casos) ? 0 : 1;
}
