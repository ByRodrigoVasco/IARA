#include <math.h>
#include <stdio.h>
#include <string.h>
#include "raylib.h"
#include "accessibility.h"
#include "survival.h"
#include "sv_achievements.h"
#include "sv_game.h"
#include "sv_render.h"
#include "sv_light.h"
#include "sv_ranking.h"
#include "sv_ranking_cloud.h"
#include "sv_ajustes.h"
#include "sv_ajustes_cloud.h"
#include "cloud.h"
#include "sv_meta.h"
#include "sv_audio.h"
#include "sv_assets.h"
#include "sv_debug.h"
#include "sv_duo.h"
#include "sv_medicao.h"
#include "characters.h"
#include "macros.h"
#include "loading.h"
#include "save_slots.h"
#include "cloud_sync.h"
#include "confirm_dialog.h"
#include "help.h"
#include "fonts.h"
#include "notice.h"
#include "ui_theme.h"
#include "controle.h"

typedef enum { SCREEN_HUB, SCREEN_SHOP, SCREEN_CHARS, SCREEN_RUN, SCREEN_PAUSE, SCREEN_OVER, SCREEN_VICTORY } SvScreen;

static SvScreen screen = SCREEN_HUB;
static bool loaded = false;
static bool leave_to_menu = false;
static bool leave_to_saves = false;    // TROCAR JOGADOR: volta para a lista de saves do modo
static int hub_selected = 0;
static bool duo = false;               // O save em uso é de uma dupla (saves/dupla): as partidas são em dupla
static int char_cursor = 0;
static int char_editing = 0;           // Dupla: de quem é o personagem que está sendo escolhido (0 ou 1)
static float char_message_timer = 0.0f;
static const char *char_message = "";
static int shop_selected = 0;
static int levelup_selected = 0;
static int pause_selected = 0;
static bool pause_help_open = false;   // O painel de ajuda está aberto por cima da pausa
static int pause_lost_player = -1;     // Jogador cujo controle caiu e pausou a partida (-1: pausa comum)
static int earned_coins = 0;

// Escolha no fim da partida: voltar ao início do modo (onde JOGAR já vem marcado) ou sair para o menu principal
#define OVER_OPTIONS 2
#define OVER_SURVIVAL_MENU 0
#define OVER_MAIN_MENU 1
#define OVER_INPUT_DELAY 0.6f          // Segundos sem ler teclas: quem estava apertando algo ao morrer não escolhe sem querer
static int over_selected = OVER_SURVIVAL_MENU;
static float over_wait = 0.0f;
static int over_tab = 0;   // Dupla: aba do relatório (0 = J1, 1 = J2)
static float shop_message_timer = 0.0f;
static const char *shop_message = "";

// Ranking: cada save é um jogador, e o nome do save é o nome no ranking
static bool run_ranked = false;        // A partida atual já foi registrada no ranking
static bool last_run_record = false;   // A última partida virou o recorde do jogador
static int last_rank_position = 0;     // Posição do jogador depois da última partida (1 = primeiro)
static long last_rank_order = 0;       // Para destacar a linha do jogador no ranking

static void finish_run(void);

static int victory_selected = 0;
static float victory_wait = 0.0f;

static void enter_victory_screen(void)
{
    screen = SCREEN_VICTORY;
    victory_selected = 0;
    victory_wait = 0.0f;
}

// Fim de cada quadro do modo: a notificação de conquista vai por cima de qualquer tela
static void end_frame(void)
{
    sv_ach_draw(GetFrameTime());
    end_game_drawing();
}

// Abre a tela de resultado com MENU DA SOBREVIVÊNCIA marcado
static void enter_over_screen(void)
{
    screen = SCREEN_OVER;
    over_selected = OVER_SURVIVAL_MENU;
    over_wait = 0.0f;
    over_tab = 0;
}

static const char *upgrade_names[UPG_COUNT] = {
    "Plano de Saúde Premium", "Bônus de Desempenho", "Sapato Confortável", "Atalhos de Teclado", "Monitor Ultrawide",
    "Network Ativo", "Mentoria", "Crachá Reforçado", "Ctrl+Z"};
static const char *upgrade_descriptions[UPG_COUNT] = {
    "vida máxima", "dano", "velocidade", "menos tempo de recarga", "área dos poderes",
    "alcance de coleta", "XP ganho", "menos dano em cada golpe", "Ao morrer, volta uma vez com 50% da vida"};

// O efeito de um nível do Banco de Horas em texto ("+26 de vida máxima", "+11% de dano"); o dano é em relação ao dano base.
static void upgrade_effect_text(int id, int level, char *out, int size)
{
    float effect = sv_upgrade_effect((SvUpgradeId)id, level);

    if (id == UPG_RECOMECO) snprintf(out, (size_t)size, "%s", upgrade_descriptions[id]);
    else if (id == UPG_VIDA) snprintf(out, (size_t)size, "%+.0f de %s", effect, upgrade_descriptions[id]);
    else if (id == UPG_DANO) snprintf(out, (size_t)size, "%+.0f%% de %s", effect / SV_BASE_DAMAGE * 100.0f, upgrade_descriptions[id]);
    else if (id == UPG_RECARGA || id == UPG_ARMADURA) snprintf(out, (size_t)size, "-%.0f%% de %s", effect * 100.0f, id == UPG_RECARGA ? "recarga" : "dano em cada golpe");
    else snprintf(out, (size_t)size, "%+.0f%% de %s", effect * 100.0f, upgrade_descriptions[id]);
}

#define HUB_OPTIONS 6
static const char *hub_labels[HUB_OPTIONS] = {"JOGAR", "PERSONAGEM", "PLANO DE CARREIRA", "COMO JOGAR", "TROCAR JOGADOR", "VOLTAR"};
static const char *hub_labels_duo[HUB_OPTIONS] = {"JOGAR EM DUPLA", "PERSONAGENS", "PLANO DE CARREIRA", "COMO JOGAR", "TROCAR DUPLA", "VOLTAR"};
static bool hub_help_open = false;   // A ajuda está aberta por cima do início

// O carregamento é dividido em trabalhos pequenos: a tela de carregamento roda um pedaço por quadro e mostra a porcentagem.
// Se o disco não deixou gravar, o jogador precisa saber: avisar na hora é melhor que perder o progresso em silêncio.
static void warn_if_save_failed(void)
{
    if (!sv_meta_last_save_ok()) notice_show("Não consegui salvar o progresso do Sobrevivência. Confira se há espaço livre no disco e se a pasta de saves permite gravar arquivos.", NOTICE_ERROR);
}

// Grava o progresso no disco e manda para a nuvem
static void save_meta(void)
{
    sv_meta_save(sv_meta_path());
    warn_if_save_failed();
    if (sv_meta_last_save_ok()) cloud_sync_active_save();
}

static int refund_notice_coins = 0;   // Moedas devolvidas na migração do save antigo, a avisar uma vez

static float job_read_save(void)
{
    char path[512];

    // O ranking é um só para todos os saves do modo (a feira inteira joga no mesmo computador).
    // A dupla tem o ranking dela, num arquivo separado: as duplas não entram no ranking solo.
    duo = active_save_is_set() && active_save_mode() == SAVE_MODE_DUO;
    sv_ranking_set_path(duo ? SV_RANKING_DUO_PATH : NULL);
    sv_ranking_load();
    sv_ranking_cloud_open(duo);

    // Cada save tem o seu arquivo de progresso; sem save escolhido (testes), vale o arquivo antigo
    if (active_save_is_set() && save_mode_is_survival(active_save_mode()) && active_save_path(path, sizeof(path))) sv_meta_set_path(path);
    else sv_meta_set_path(NULL);

    sv_meta_load(sv_meta_path());
    if (sv_meta.refunded > 0)
    {
        // Save antigo: o Banco de Horas gasto voltou. Grava na hora (o arquivo passa a ser da versão nova, então o reembolso não se repete)
        save_meta();
        refund_notice_coins = sv_meta.refunded;   // O aviso sai ao chegar no início do modo (a tela de carregamento passa depressa demais)
        sv_meta.refunded = 0;
    }
    else if (sv_meta.migrated)
    {
        save_meta();   // Passo 36: o legado dos personagens fica gravado na hora (o arquivo passa a ser da versão 3)
    }
    sv_meta.migrated = false;
    sv_ach_reset(sv_progress_saved()); // O que o save já tem não é novidade
    sv_meta.character = sv_playable_character(sv_meta.character);
    sv_meta.character2 = sv_playable_character(sv_meta.character2);
    char_cursor = sv_meta.character;
    char_editing = 0;
    return 1.0f;
}

static float job_sprites(void)
{
    return sv_load_sprites_step();
}

// Todos os personagens ficam na memória, um por quadro da tela de carregamento: assim escolher,
// trocar (TAB na dupla) ou começar a partida não lê nada do disco
static float job_characters(void)
{
    float progress = sv_load_characters_step();

    if (progress < 1.0f) return progress;

    sv_load_player(sv_meta.character);
    if (duo)
    {
        // Dupla: o jogador 2 tem o seu conjunto de quadros
        sv_use_player_slot(1);
        sv_load_player(sv_meta.character2);
        sv_use_player_slot(0);
    }
    return 1.0f;
}

static float job_audio(void)
{
    float progress = sv_audio_init_step();

    // Com os sons prontos, deixa aberta a trilha e o ambiente do começo da partida: assim o JOGAR
    // não lê nada do disco (BUG-18)
    if (progress >= 1.0f) sv_audio_prepare(MUS_ATO1, sv_start_ambient());
    return progress;
}

static float job_ready(void)
{
    loaded = true;
    leave_to_menu = false;
    leave_to_saves = false;
    hub_help_open = false;
    screen = SCREEN_HUB;
    hub_selected = 0;
    shop_selected = 0;
    sv_music_play(MUS_MENU);
    sv_ambient_play(-1);
    if (refund_notice_coins > 0)
    {
        char message[200];

        snprintf(message, sizeof(message), "Banco de Horas recalibrado: %d moedas dos upgrades antigos voltaram para você. Compre de novo no Plano de Carreira.", refund_notice_coins);
        notice_show(message, NOTICE_INFO);
        refund_notice_coins = 0;
    }
    return 1.0f;
}

int survival_loading_jobs(loading_job *jobs)
{
    jobs[0] = (loading_job){"Lendo o save", 0.3f, job_read_save};
    jobs[1] = (loading_job){"Imagens do mapa, dos inimigos e dos poderes", 5.0f, job_sprites};
    jobs[2] = (loading_job){"Personagens", 2.0f, job_characters};
    jobs[3] = (loading_job){"Sons e músicas", 3.5f, job_audio};
    jobs[4] = (loading_job){"Preparando o modo", 0.2f, job_ready};
    return 5;
}

void unload_survival(void)
{
    if (!loaded) return;

    // Quem sai no meio da partida leva o que juntou até aqui
    if (screen == SCREEN_RUN || screen == SCREEN_PAUSE || screen == SCREEN_VICTORY) finish_run();

    sv_audio_close();
    sv_unload_characters();   // Também solta os conjuntos dos jogadores
    sv_unload_sprites();
    sv_light_unload();
    SetMouseCursor(MOUSE_CURSOR_ARROW);
    sv_ranking_set_path(NULL);
    duo = false;
    loaded = false;
}

// -----------------------------------------------------------------------------
// Entrada
// -----------------------------------------------------------------------------

static bool pressed_up(void) { return acao_pressionada(ACAO_CIMA); }
static bool pressed_down(void) { return acao_pressionada(ACAO_BAIXO); }
static bool pressed_left(void) { return acao_pressionada(ACAO_ESQUERDA); }
static bool pressed_right(void) { return acao_pressionada(ACAO_DIREITA); }
static bool pressed_confirm(void) { return acao_pressionada(ACAO_CONFIRMAR) || IsKeyPressed(KEY_KP_ENTER); }

static Vector2 add_gamepad(Vector2 move, int gamepad);

static Vector2 read_movement(void)
{
    Vector2 move = {0.0f, 0.0f};
    int gamepad = controle_do_jogador(0);

    // Sem controle do Jogador 1 (caiu, ou só há um controle que ainda não entrou), vale o ativo dos menus
    if (gamepad < 0) gamepad = controle_indice();

    if (IsKeyDown(KEY_LEFT) || IsKeyDown(KEY_A)) move.x -= 1.0f;
    if (IsKeyDown(KEY_RIGHT) || IsKeyDown(KEY_D)) move.x += 1.0f;
    if (IsKeyDown(KEY_UP) || IsKeyDown(KEY_W)) move.y -= 1.0f;
    if (IsKeyDown(KEY_DOWN) || IsKeyDown(KEY_S)) move.y += 1.0f;
    // No solo o controle do Jogador 1 soma ao teclado: quem joga escolhe qual usar, ou os dois.
    return add_gamepad(move, gamepad);
}

// Dupla: o analógico esquerdo do controle soma ao teclado (zona morta pequena para o boneco não andar sozinho)
static Vector2 add_gamepad(Vector2 move, int gamepad)
{
    if (gamepad >= 0 && IsGamepadAvailable(gamepad))
    {
        float x = GetGamepadAxisMovement(gamepad, GAMEPAD_AXIS_LEFT_X);
        float y = GetGamepadAxisMovement(gamepad, GAMEPAD_AXIS_LEFT_Y);

        if (fabsf(x) > 0.25f) move.x += x;
        if (fabsf(y) > 0.25f) move.y += y;
        if (IsGamepadButtonDown(gamepad, GAMEPAD_BUTTON_LEFT_FACE_LEFT)) move.x -= 1.0f;
        if (IsGamepadButtonDown(gamepad, GAMEPAD_BUTTON_LEFT_FACE_RIGHT)) move.x += 1.0f;
        if (IsGamepadButtonDown(gamepad, GAMEPAD_BUTTON_LEFT_FACE_UP)) move.y -= 1.0f;
        if (IsGamepadButtonDown(gamepad, GAMEPAD_BUTTON_LEFT_FACE_DOWN)) move.y += 1.0f;
    }
    return move;
}

// Dupla: jogador 1 no WASD (ou no controle do Jogador 1), jogador 2 nas setas (ou no controle do Jogador 2).
// O controle de cada um vem de controle_do_jogador(), não do slot: com dois controles o slot
// muda quando um cai e volta, e um mesmo controle pode ocupar dois slots.
static Vector2 read_movement_p1(void)
{
    Vector2 move = {0.0f, 0.0f};

    if (IsKeyDown(KEY_A)) move.x -= 1.0f;
    if (IsKeyDown(KEY_D)) move.x += 1.0f;
    if (IsKeyDown(KEY_W)) move.y -= 1.0f;
    if (IsKeyDown(KEY_S)) move.y += 1.0f;
    return add_gamepad(move, controle_do_jogador(0));
}

static Vector2 read_movement_p2(void)
{
    Vector2 move = {0.0f, 0.0f};

    if (IsKeyDown(KEY_LEFT)) move.x -= 1.0f;
    if (IsKeyDown(KEY_RIGHT)) move.x += 1.0f;
    if (IsKeyDown(KEY_UP)) move.y -= 1.0f;
    if (IsKeyDown(KEY_DOWN)) move.y += 1.0f;
    return add_gamepad(move, controle_do_jogador(1));
}

// Retângulo de uma linha de menu centrada
static Rectangle menu_row(int index, float first_y, float spacing, float width)
{
    float ui = sv_ui();

    return (Rectangle){(GetScreenWidth() - width * ui) / 2.0f, first_y * ui + (float)index * spacing * ui, width * ui, spacing * ui * 0.85f};
}

// Seleção por mouse: devolve a linha sob o cursor se ele se moveu, e se houve clique
static int mouse_pick(int count, float first_y, float spacing, float width, bool *clicked)
{
    Vector2 mouse = GetMousePosition();
    Vector2 delta = GetMouseDelta();
    bool moved = delta.x != 0.0f || delta.y != 0.0f || controle_cursor_mexeu();
    int hovered = -1;

    *clicked = false;
    for (int i = 0; i < count; i++)
    {
        if (CheckCollisionPointRec(mouse, menu_row(i, first_y, spacing, width))) hovered = i;
    }

    if (hovered >= 0 && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) *clicked = true;
    if (hovered >= 0 && !moved && !*clicked) return -1;
    return hovered;
}

// -----------------------------------------------------------------------------
// Início e Plano de Carreira
// -----------------------------------------------------------------------------

// Nome do jogador no ranking: o nome do save em uso
static const char *player_name(void)
{
    return active_save_is_set() ? active_save_name() : "Anônimo";
}

// O personagem que vai para o ranking da nuvem; na dupla, os dois (J1 e J2)
static int cloud_characters(void)
{
    _Static_assert(CH_COUNT < SV_CLOUD_CHARACTER_BASE, "os personagens da dupla nao cabem no codigo do ranking");
    if (!sv_run.duo) return sv_run.player.character;
    return SV_CLOUD_DUO_CHARACTERS(sv_duo_player(0)->character, sv_duo_player(1)->character);
}

// Termina a partida: paga o Banco de Horas e registra o resultado no ranking (uma vez só)
static void finish_run(void)
{
    sv_medicao_gravar();   // Uma linha por partida, inclusive as com cheat e a da bancada; falhar só não grava
    earned_coins = sv_game_finish();
    if (!sv_run.cheated) cloud_sync_active_save();   // sv_game_finish gravou o progresso
    if (run_ranked || sv_run.cheated) return;   // Partida com cheat não entra no ranking
    run_ranked = true;
    {
        SvScoreInput score = sv_run_score_input();   // A mesma conta que o relatório mostra

        sv_ranking_cloud_submit(player_name(), &score, sv_run.player.level, cloud_characters(), sv_run_won());
        last_rank_position = sv_ranking_add_score(player_name(), &score, sv_run.player.level, sv_run.player.character, sv_run_won(), &last_run_record);
    }
    last_rank_order = last_rank_position > 0 ? sv_ranking_get(last_rank_position - 1)->order : 0;
}

// Um personagem escolhido com o debug ligado continua salvo depois que o debug é desligado. Antes de
// cada partida ele é conferido de novo: se ainda estiver bloqueado, volta para o Estagiário por
// inteiro (save e aparência), igual à habilidade que sv_game_start monta (BUG-33).
static void revalidate_characters(void)
{
    int first = sv_playable_character(sv_meta.character);
    int second = sv_playable_character(sv_meta.character2);
    bool changed = false;

    if (first != sv_meta.character)
    {
        sv_meta.character = first;
        sv_load_player(first);
        changed = true;
    }
    if (second != sv_meta.character2)
    {
        sv_meta.character2 = second;
        if (duo)
        {
            sv_use_player_slot(1);
            sv_load_player(second);
            sv_use_player_slot(0);
        }
        changed = true;
    }
    if (changed)
    {
        char_cursor = sv_meta.character;
        save_meta();
    }
}

static void start_run(void)
{
    revalidate_characters();
    run_ranked = false;
    last_run_record = false;
    last_rank_position = 0;
    last_rank_order = 0;
    sv_ranking_cloud_new_run();
    sv_ajustes_run_begin();   // O rótulo de dificuldade do ranking vale a partida inteira
    sv_duo_mode = duo;
    sv_game_start((unsigned)(GetTime() * 1000.0) | 1u);
    sv_time_scale = 1;
    screen = SCREEN_RUN;
    levelup_selected = 0;
    pause_selected = 0;
}

static void draw_backdrop(void)
{
    float ui = sv_ui();

    ClearBackground((Color){8, 4, 12, 255});
    sv_draw(SPR_fl_4_6, 0, (Vector2){GetScreenWidth() * 0.5f, GetScreenHeight() * 0.5f}, GetScreenHeight() / 438.0f * 1.05f, 0.0f, false, (Color){70, 40, 60, 255});
    DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(), (Color){6, 2, 10, 150});
    (void)ui;
}

// -----------------------------------------------------------------------------
// Ranking
// -----------------------------------------------------------------------------

// Tabela do ranking: posição, nome, pontos, tempo e abates. A partida que acabou de terminar aparece destacada.
// As colunas de números ficam alinhadas à direita; o nome usa o espaço que sobra.
static void draw_ranking(float x, float y, float width, int rows, float size)
{
    float ui = sv_ui();
    float line = size * 1.25f;
    float pad = 16.0f * ui;
    float gap = size * 0.5f;
    // A tabela da nuvem junta todos os notebooks; sem ela, vale a deste computador
    bool shared = sv_ranking_cloud_online();
    int count = shared ? sv_ranking_cloud_count() : sv_ranking_count();
    char text[96];
    Color header = (Color){160, 150, 165, 255};
    // Cada coluna tem a largura do maior entre o título e o maior número que cabe nela
    float kills_w = fmaxf(sv_text_width("ABATES", size), sv_text_width("9999", size));
    float time_w = fmaxf(sv_text_width("TEMPO", size), sv_text_width("10:00", size));
    float points_w = fmaxf(sv_text_width("PONTOS", size), sv_text_width("99999", size));
    float kills_right = x + width - pad;
    float time_right = kills_right - kills_w - gap;
    float points_right = time_right - time_w - gap;
    float name_x = x + pad + size * 1.6f;
    float name_room = (points_right - points_w - gap) - name_x;

    DrawRectangleRec((Rectangle){x, y, width, pad * 2.0f + line * (float)(rows + 1) + size * 0.4f}, (Color){10, 4, 16, 215});
    DrawRectangleLinesEx((Rectangle){x, y, width, pad * 2.0f + line * (float)(rows + 1) + size * 0.4f}, 2.0f * ui, (Color){120, 30, 44, 255});

    sv_text("#", x + pad, y + pad, size, header);
    sv_text("NOME", name_x, y + pad, size, header);
    if (cloud_enabled())
    {
        sv_text(shared ? "ONLINE" : "OFFLINE", name_x + sv_text_width("NOME  ", size), y + pad + size * 0.15f, size * 0.7f,
                shared ? (Color){120, 230, 160, 255} : (Color){255, 140, 120, 255});
    }
    sv_text("PONTOS", points_right - sv_text_width("PONTOS", size), y + pad, size, (Color){255, 214, 80, 255});
    sv_text("TEMPO", time_right - sv_text_width("TEMPO", size), y + pad, size, header);
    sv_text("ABATES", kills_right - sv_text_width("ABATES", size), y + pad, size, header);

    for (int i = 0; i < rows; i++)
    {
        const SvRankEntry *e = shared ? sv_ranking_cloud_get(i) : sv_ranking_get(i);
        float ry = y + pad + line * (float)(i + 1) + size * 0.4f;
        Color color = i == 0 ? (Color){255, 214, 80, 255} : (i < 3 ? (Color){235, 225, 235, 255} : (Color){200, 190, 205, 255});

        if (!e)
        {
            if (i == 0 && count == 0) sv_text("Ninguém jogou ainda. Seja o primeiro!", x + pad, ry, size * 0.85f, header);
            break;
        }
        // Destaque da partida que acabou: no ranking da nuvem o jogador é achado pelo nome
        if (shared ? sv_ranking_cloud_send_state() == SV_SEND_DONE && _stricmp(e->name, player_name()) == 0
                   : last_rank_order != 0 && e->order == last_rank_order)
        {
            DrawRectangleRec((Rectangle){x + 4.0f * ui, ry - size * 0.1f, width - 8.0f * ui, line}, (Color){90, 20, 34, 230});
            color = (Color){255, 120, 130, 255};
        }
        snprintf(text, sizeof(text), "%d", i + 1);
        sv_text(text, x + pad, ry, size, color);
        {
            // Nome comprido é cortado com ".." para não invadir a coluna dos pontos
            char shown[SV_NAME_BYTES + 4];
            float room = name_room - size * 0.2f;
            int len;

            snprintf(shown, sizeof(shown), "%s", e->name);
            len = (int)strlen(shown);
            if (sv_text_width(shown, size) > room)
            {
                // Tira uma letra de cada vez até o nome com ".." no fim caber
                do
                {
                    len--;
                    while (len > 0 && ((unsigned char)shown[len] & 0xC0) == 0x80) len--;   // não corta no meio de um acento
                    snprintf(shown + len, sizeof(shown) - (size_t)len, "..");
                } while (len > 0 && sv_text_width(shown, size) > room);
            }
            sv_text(shown, name_x, ry, size, color);
        }
        snprintf(text, sizeof(text), "%d", sv_ranking_score(e));
        sv_text(text, points_right - sv_text_width(text, size), ry, size, color);
        snprintf(text, sizeof(text), "%d:%02d", e->seconds / 60, e->seconds % 60);
        sv_text(text, time_right - sv_text_width(text, size), ry, size, e->won ? (Color){120, 230, 160, 255} : color);
        snprintf(text, sizeof(text), "%d", e->kills);
        sv_text(text, kills_right - sv_text_width(text, size), ry, size, color);
    }
}

// Estado do controle de um jogador em poucas palavras, para o texto do início do modo
static const char *controller_status_word(int player)
{
    if (controle_jogador_conectado(player)) return "conectado";
    if (controle_jogador_sem_conexao(player)) return "desconectado";
    return "sem controle";
}

static void render_hub(void)
{
    float ui = sv_ui();
    float w = (float)GetScreenWidth();
    char text[192];
    bool clicked = false;
    int hovered;

    // Com a ajuda aberta, só ela responde às teclas e ao mouse
    if (!hub_help_open)
    {
        if (pressed_down()) { hub_selected = (hub_selected + 1) % HUB_OPTIONS; sv_sfx(SND_escolha); }
        if (pressed_up()) { hub_selected = (hub_selected + HUB_OPTIONS - 1) % HUB_OPTIONS; sv_sfx(SND_escolha); }

        hovered = mouse_pick(HUB_OPTIONS, 540.0f, 72.0f, 620.0f, &clicked);
        if (hovered >= 0 && hovered != hub_selected) { hub_selected = hovered; sv_sfx(SND_escolha); }

        if (pressed_confirm() || clicked)
        {
            sv_sfx(SND_confirma);
            if (hub_selected == 0) start_run();
            else if (hub_selected == 1) { revalidate_characters(); screen = SCREEN_CHARS; char_editing = 0; char_cursor = sv_meta.character; char_message_timer = 0.0f; }
            else if (hub_selected == 2) { screen = SCREEN_SHOP; shop_selected = 0; sv_music_play(MUS_LOJA); }
            else if (hub_selected == 3) { help_select_page(1); hub_help_open = true; }
            else if (hub_selected == 4) leave_to_saves = true;
            else leave_to_menu = true;
        }

        if (acao_pressionada(ACAO_VOLTAR)) leave_to_menu = true;
    }

    begin_game_drawing();
    draw_backdrop();

    if (duo)
    {
        sv_text_centered("SOBREVIVÊNCIA EM DUPLA", w / 2.0f, 100.0f * ui, 96.0f * ui, (Color){230, 40, 50, 255});
        sv_text_centered("Cinco atos de expediente, dois funcionários. Se um cair, o outro levanta.", w / 2.0f, 235.0f * ui, 30.0f * ui, (Color){220, 205, 215, 255});
    }
    else
    {
        sv_text_centered("SOBREVIVÊNCIA", w / 2.0f, 90.0f * ui, 120.0f * ui, (Color){230, 40, 50, 255});
        sv_text_centered("Cinco atos de expediente. Vença o chefe de cada área e desligue a IARA.", w / 2.0f, 235.0f * ui, 30.0f * ui, (Color){220, 205, 215, 255});
    }

    // O nome do save vem com rótulo: sozinho, um nome curto (ex.: "a") parecia um caractere solto na tela
    snprintf(text, sizeof(text), "%s: %s     BANCO DE HORAS: %d", duo ? "DUPLA" : "JOGADOR", player_name(), sv_meta.coins);
    sv_text_centered(text, w / 2.0f, 310.0f * ui, 44.0f * ui, (Color){255, 214, 80, 255});
    snprintf(text, sizeof(text), "Partidas %d   Vitórias %d   Melhor tempo %d:%02d   Abates %d", sv_meta.runs, sv_meta.wins, sv_meta.best_seconds / 60, sv_meta.best_seconds % 60, sv_meta.kills);
    sv_text_centered(text, w / 2.0f, 370.0f * ui, 26.0f * ui, (Color){180, 170, 185, 255});

    // Quem está com controle aparece aqui, para a dupla conferir antes de começar
    if (duo)
    {
        snprintf(text, sizeof(text), "Jogador 1: WASD ou controle (%s).   Jogador 2: setas ou controle (%s).",
                 controller_status_word(0), controller_status_word(1));
        sv_text_centered(text, w / 2.0f, 425.0f * ui, 26.0f * ui, controle_jogador_conectado(0) && controle_jogador_conectado(1) ? (Color){150, 225, 160, 255} : (Color){180, 170, 185, 255});
        sv_text_centered("Fique ao lado de quem caiu para levantar.", w / 2.0f, 462.0f * ui, 26.0f * ui, (Color){180, 170, 185, 255});
    }
    else
    {
        snprintf(text, sizeof(text), "Mover: WASD, setas ou controle (%s). Os poderes atacam sozinhos. ESC ou Options pausa.", controller_status_word(0));
        sv_text_centered(text, w / 2.0f, 440.0f * ui, 26.0f * ui, (Color){180, 170, 185, 255});
    }

    for (int i = 0; i < HUB_OPTIONS; i++)
    {
        Rectangle row = menu_row(i, 540.0f, 72.0f, 620.0f);
        bool selected = i == hub_selected;

        if (selected) DrawRectangleRec(row, (Color){70, 14, 26, 220});
        sv_text_centered(duo ? hub_labels_duo[i] : hub_labels[i], w / 2.0f, row.y + 8.0f * ui, 52.0f * ui, selected ? (Color){255, 70, 80, 255} : (Color){225, 215, 225, 255});
    }

    sv_text_centered(duo ? "RANKING DAS DUPLAS" : "RANKING", w - 300.0f * ui, 470.0f * ui, (duo ? 40.0f : 52.0f) * ui, (Color){255, 214, 80, 255});
    draw_ranking(w - 560.0f * ui, 530.0f * ui, 520.0f * ui, 10, 30.0f * ui);

    if (hub_help_open)
    {
        if (help_update_and_draw_panel()) hub_help_open = false;
    }
    else
    {
        ui_draw_hint("SETAS: escolher    ENTER: confirmar    ESC: voltar ao menu");
    }

    end_frame();
}

// -----------------------------------------------------------------------------
// Escolha do personagem
// -----------------------------------------------------------------------------

static bool character_unlocked(int id)
{
    // No modo debug todos os personagens estão liberados
    return sv_debug_mode || sv_character_unlocked(id, sv_progress_saved());
}

static Rectangle roster_cell(int index)
{
    float ui = sv_ui();
    float cell_w = 210.0f * ui;
    float total;

    // Com muitos personagens a fileira encolhe para caber na tela
    if (cell_w * CH_COUNT > (float)GetScreenWidth() - 20.0f * ui) cell_w = ((float)GetScreenWidth() - 20.0f * ui) / CH_COUNT;
    total = cell_w * CH_COUNT;

    return (Rectangle){(GetScreenWidth() - total) / 2.0f + cell_w * (float)index, 790.0f * ui, cell_w - 10.0f * ui, 190.0f * ui};
}

// Personagem salvo de quem está escolhendo (na dupla, o do jogador 1 ou o do jogador 2)
static int saved_character(void)
{
    return char_editing == 1 ? sv_meta.character2 : sv_meta.character;
}

// Carrega os quadros da partida no conjunto de quem está escolhendo (no solo, sempre o 0)
static void load_chosen_player(int id)
{
    sv_use_player_slot(char_editing);
    sv_load_player(id);
    sv_use_player_slot(0);
}

// Só move o cursor: o retrato e a fileira usam os quadros já carregados na tela de carregamento.
// O conjunto da partida (sv_load_player) só troca quando o jogador confirma, também sem ler o disco.
static void choose_character(int id)
{
    if (id == char_cursor) return;
    char_cursor = id;
    sv_sfx(SND_escolha);
}

// Dupla: TAB passa a escolha para o outro jogador (quem saiu sem confirmar continua com o personagem salvo)
static void switch_character_editor(void)
{
    char_editing = 1 - char_editing;
    char_cursor = saved_character();
    char_message_timer = 0.0f;
    sv_sfx(SND_escolha);
}

// Desenha um quadro de frente do personagem, centrado
static void draw_roster_frame(int id, int frame, Rectangle dest, Color tint)
{
    Texture2D texture = sv_character_frame(id, SOUTH, frame);

    if (!texture.id) return;
    DrawTexturePro(texture, (Rectangle){0, 0, (float)texture.width, (float)texture.height}, dest, (Vector2){0, 0}, 0.0f, tint);
}

// Texto centralizado que encolhe até caber na largura, sem sair do lugar na vertical
static void draw_fitted(const char *text, float center_x, float y, float size, float max_width, Color color)
{
    float width = sv_text_width(text, size);
    float fitted = width > max_width && width > 0.0f ? size * max_width / width : size;

    sv_text_centered(text, center_x, y + (size - fitted) / 2.0f, fitted, color);
}

static void render_characters(void)
{
    float ui = sv_ui();
    float w = (float)GetScreenWidth();
    const SvCharacter *c = sv_character(char_cursor);
    bool unlocked = character_unlocked(char_cursor);
    Vector2 mouse = GetMousePosition();
    bool confirm = pressed_confirm();
    int frame = get_walk_frame((float)GetTime());

    if (duo && (IsKeyPressed(KEY_TAB) || controle_trocar_aba_pressionado())) switch_character_editor();
    if (pressed_right()) choose_character((char_cursor + 1) % CH_COUNT);
    if (pressed_left()) choose_character((char_cursor + CH_COUNT - 1) % CH_COUNT);

    for (int i = 0; i < CH_COUNT; i++)
    {
        if (!CheckCollisionPointRec(mouse, roster_cell(i))) continue;
        if (controle_cursor_mexeu()) choose_character(i);
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
        {
            choose_character(i);
            confirm = true;
        }
    }
    c = sv_character(char_cursor);
    unlocked = character_unlocked(char_cursor);

    if (confirm)
    {
        if (!unlocked)
        {
            char_message = "Personagem bloqueado.";
            sv_sfx(SND_semSaldo);
        }
        else
        {
            if (saved_character() != char_cursor) load_chosen_player(char_cursor);
            if (char_editing == 1) sv_meta.character2 = char_cursor;
            else sv_meta.character = char_cursor;
            save_meta();
            char_message = "Personagem escolhido.";
            sv_sfx(SND_confirma);
        }
        char_message_timer = 2.0f;
    }

    if (acao_pressionada(ACAO_VOLTAR) || IsKeyPressed(KEY_BACKSPACE))
    {
        // Quem sai sem escolher continua com o personagem salvo (já carregado)
        char_editing = 0;
        char_cursor = sv_meta.character;
        screen = SCREEN_HUB;
        sv_sfx(SND_confirma);
    }

    if (char_message_timer > 0.0f) char_message_timer -= GetFrameTime();

    begin_game_drawing();
    draw_backdrop();

    if (duo)
    {
        // Dupla: de quem é a vez de escolher, na cor do marcador da partida
        static const Color colors[2] = {{255, 90, 100, 255}, {90, 170, 255, 255}};

        sv_text_centered(char_editing == 0 ? "PERSONAGEM DO JOGADOR 1" : "PERSONAGEM DO JOGADOR 2", w / 2.0f, 40.0f * ui, 64.0f * ui, colors[char_editing]);
        sv_text_centered(controle_dica("TAB troca de jogador"), w / 2.0f, 112.0f * ui, 24.0f * ui, (Color){190, 180, 195, 255});
    }
    else sv_text_centered("PERSONAGEM", w / 2.0f, 40.0f * ui, 80.0f * ui, (Color){230, 40, 50, 255});

    // Retrato grande. Bloqueado aparece como silhueta.
    DrawRectangleRounded((Rectangle){w / 2.0f - 170.0f * ui, 150.0f * ui, 340.0f * ui, 300.0f * ui}, 0.08f, 8, (Color){18, 8, 22, 220});
    {
        Texture2D portrait = sv_character_frame(char_cursor, SOUTH, 0);
        float pw = CHARACTER_BASE_SIZE * 8.0f * ui;
        float ph = portrait.width > 0 ? pw * (float)portrait.height / (float)portrait.width : pw;

        draw_roster_frame(char_cursor, unlocked ? frame : 0, (Rectangle){w / 2.0f - pw / 2.0f, 300.0f * ui - ph / 2.0f, pw, ph}, unlocked ? WHITE : (Color){12, 8, 18, 255});
    }

    sv_text_centered(unlocked ? c->name : "???", w / 2.0f, 465.0f * ui, 64.0f * ui, WHITE);
    sv_text_centered(c->title, w / 2.0f, 535.0f * ui, 30.0f * ui, (Color){180, 170, 185, 255});

    sv_text_centered(c->ability_name, w / 2.0f, 600.0f * ui, 38.0f * ui, (Color){255, 214, 80, 255});
    sv_text_centered(c->ability_text, w / 2.0f, 650.0f * ui, 26.0f * ui, (Color){225, 215, 225, 255});

    if (unlocked) sv_text_centered(char_cursor == saved_character() ? "EM USO" : controle_dica("ENTER para escolher"), w / 2.0f, 715.0f * ui, 30.0f * ui, char_cursor == saved_character() ? (Color){120, 230, 140, 255} : (Color){190, 180, 195, 255});
    else
    {
        char text[160];

        snprintf(text, sizeof(text), "BLOQUEADO: %s", c->unlock_text);
        sv_text_centered(text, w / 2.0f, 715.0f * ui, 30.0f * ui, (Color){240, 90, 90, 255});
    }

    for (int i = 0; i < CH_COUNT; i++)
    {
        Rectangle cell = roster_cell(i);
        bool open = character_unlocked(i);
        bool selected = i == char_cursor;

        DrawRectangleRec(cell, selected ? (Color){70, 14, 26, 230} : (Color){18, 8, 22, 200});
        if (selected) DrawRectangleLinesEx(cell, 3.0f * ui, (Color){240, 50, 60, 255});
        if (duo)
        {
            // Dupla: contorno vermelho no personagem do jogador 1 e azul no do jogador 2
            if (i == sv_meta.character) DrawRectangleLinesEx(cell, 3.0f * ui, (Color){255, 90, 100, 255});
            if (i == sv_meta.character2) DrawRectangleLinesEx((Rectangle){cell.x + 5.0f * ui, cell.y + 5.0f * ui, cell.width - 10.0f * ui, cell.height - 10.0f * ui}, 3.0f * ui, (Color){90, 170, 255, 255});
        }
        else if (i == sv_meta.character) DrawRectangleLinesEx(cell, 3.0f * ui, (Color){120, 230, 140, 255});

        {
            float size = 96.0f * ui;

            draw_roster_frame(i, 0, (Rectangle){cell.x + (cell.width - size) / 2.0f, cell.y + 20.0f * ui, size, size}, open ? WHITE : (Color){12, 8, 18, 255});
        }
        {
            // "Prof. Fulano" vai em duas linhas: numa só, os nomes compridos ficavam miúdos
            const char *label = open ? sv_character(i)->name : "Bloqueado";
            Color color = open ? WHITE : (Color){120, 100, 125, 255};
            float max_w = cell.width - 14.0f * ui;
            float center = cell.x + cell.width / 2.0f;
            float y = cell.y + 145.0f * ui;

            if (strncmp(label, "Prof. ", 6) == 0)
            {
                draw_fitted("Prof.", center, cell.y + 124.0f * ui, 22.0f * ui, max_w, color);
                label += 6;
                y = cell.y + 150.0f * ui;
            }
            // Mesmo numa linha só o nome encolhe para caber na célula (com muitos personagens ela é estreita)
            draw_fitted(label, center, y, 28.0f * ui, max_w, color);
        }
    }

    sv_text_centered(controle_dica(duo ? "Setas ou A/D trocam. Enter escolhe. TAB troca de jogador. ESC volta." : "Setas ou A/D trocam. Enter escolhe. ESC volta."), w / 2.0f, GetScreenHeight() - 60.0f * ui, 26.0f * ui, (Color){190, 180, 195, 255});
    if (char_message_timer > 0.0f) sv_text_centered(char_message, w / 2.0f, GetScreenHeight() - 105.0f * ui, 30.0f * ui, (Color){255, 214, 80, 255});

    end_frame();
}

static void render_shop(void)
{
    float ui = sv_ui();
    float w = (float)GetScreenWidth();
    char text[128];
    bool clicked;
    int hovered;
    float first_y = 190.0f, spacing = 74.0f;

    if (pressed_down()) { shop_selected = (shop_selected + 1) % UPG_COUNT; sv_sfx(SND_escolha); }
    if (pressed_up()) { shop_selected = (shop_selected + UPG_COUNT - 1) % UPG_COUNT; sv_sfx(SND_escolha); }

    hovered = mouse_pick(UPG_COUNT, first_y, spacing, 1300.0f, &clicked);
    if (hovered >= 0 && hovered != shop_selected) { shop_selected = hovered; sv_sfx(SND_escolha); }

    if (pressed_confirm() || clicked)
    {
        int cost = sv_upgrade_cost(shop_selected, sv_meta.upgrades[shop_selected]);

        if (cost < 0)
        {
            shop_message = "Já está no máximo.";
            sv_sfx(SND_semSaldo);
        }
        else if (sv_meta_buy(shop_selected))
        {
            shop_message = "Comprado.";
            sv_sfx(SND_compra);
            save_meta();
        }
        else
        {
            shop_message = "Banco de Horas insuficiente.";
            sv_sfx(SND_semSaldo);
        }
        shop_message_timer = 2.0f;
    }

    if (acao_pressionada(ACAO_VOLTAR) || IsKeyPressed(KEY_BACKSPACE))
    {
        screen = SCREEN_HUB;
        sv_music_play(MUS_MENU);
        sv_sfx(SND_confirma);
    }

    if (shop_message_timer > 0.0f) shop_message_timer -= GetFrameTime();

    begin_game_drawing();
    draw_backdrop();

    sv_text_centered("PLANO DE CARREIRA", w / 2.0f, 40.0f * ui, 80.0f * ui, (Color){230, 40, 50, 255});
    snprintf(text, sizeof(text), "BANCO DE HORAS  %d", sv_meta.coins);
    sv_text_centered(text, w / 2.0f, 125.0f * ui, 40.0f * ui, (Color){255, 214, 80, 255});

    for (int i = 0; i < UPG_COUNT; i++)
    {
        Rectangle row = menu_row(i, first_y, spacing, 1300.0f);
        bool selected = i == shop_selected;
        int level = sv_meta.upgrades[i];
        int max = sv_upgrade_max(i);
        int cost = sv_upgrade_cost(i, level);

        DrawRectangleRec(row, selected ? (Color){70, 14, 26, 230} : (Color){18, 8, 22, 200});
        if (selected) DrawRectangleLinesEx(row, 3.0f * ui, (Color){240, 50, 60, 255});

        sv_text(upgrade_names[i], row.x + 20.0f * ui, row.y + 4.0f * ui, 32.0f * ui, WHITE);
        {
            // Mostra o que o nível atual dá e o que o próximo acrescenta
            char now[64], next[64], line[160];

            upgrade_effect_text(i, level, now, sizeof(now));
            upgrade_effect_text(i, level + 1 <= max ? level + 1 : max, next, sizeof(next));
            if (i == UPG_RECOMECO) snprintf(line, sizeof(line), "%s", upgrade_descriptions[i]);
            else if (level <= 0) snprintf(line, sizeof(line), "Próximo nível: %s", next);
            else if (level >= max) snprintf(line, sizeof(line), "No máximo: %s", now);
            else snprintf(line, sizeof(line), "Agora %s   |   Próximo: %s", now, next);
            sv_text(line, row.x + 20.0f * ui, row.y + 34.0f * ui, 22.0f * ui, (Color){190, 180, 195, 255});
        }

        // Pontos do nível
        for (int p = 0; p < max; p++)
        {
            Rectangle pip = {row.x + row.width - 420.0f * ui + (float)p * 18.0f * ui, row.y + 20.0f * ui, 12.0f * ui, 22.0f * ui};

            DrawRectangleRec(pip, p < level ? (Color){240, 50, 60, 255} : (Color){60, 40, 60, 255});
        }

        if (cost < 0) snprintf(text, sizeof(text), "MÁX");
        else snprintf(text, sizeof(text), "%d", cost);
        sv_text(text, row.x + row.width - 120.0f * ui, row.y + 12.0f * ui, 34.0f * ui, cost >= 0 && sv_meta.coins >= cost ? (Color){255, 214, 80, 255} : (Color){150, 120, 120, 255});
    }

    sv_text_centered(controle_dica("Setas e Enter para comprar. ESC volta."), w / 2.0f, GetScreenHeight() - 70.0f * ui, 26.0f * ui, (Color){190, 180, 195, 255});
    if (shop_message_timer > 0.0f) sv_text_centered(shop_message, w / 2.0f, GetScreenHeight() - 110.0f * ui, 30.0f * ui, (Color){255, 214, 80, 255});

    end_frame();
}

// -----------------------------------------------------------------------------
// Partida
// -----------------------------------------------------------------------------

// O controle de quem está jogando caiu neste quadro? No solo só conta o do Jogador 1;
// na dupla, o de qualquer um dos dois. Devolve o jogador (0 ou 1) ou -1.
static int run_lost_controller(void)
{
    int players = duo ? SV_DUO_PLAYERS : 1;

    for (int p = 0; p < players && p < CONTROLE_JOGADORES; p++)
    {
        if (controle_jogador_caiu_agora(p)) return p;
    }

    return -1;
}

static void render_run(void)
{
    float dt = GetFrameTime();

    pause_lost_player = -1;   // Só a pausa usa: cada pausa nova diz de novo se foi um controle que caiu
    bool debug_pause = sv_debug_update();   // F2 abre o menu de cheats (só no modo debug) e a partida fica parada

    if (sv_run.phase == SV_LEVELUP && run_lost_controller() >= 0)
    {
        // A escolha de poder espera: a partida pausa e a escolha volta quando continuar
        screen = SCREEN_PAUSE;
        pause_selected = 0;
        pause_help_open = false;
        pause_lost_player = run_lost_controller();
        controle_pausar_repeticao();
        sv_sfx(SND_confirma);
    }
    else if (sv_run.phase == SV_LEVELUP)
    {
        bool clicked = false;

        // Na dupla cada um escolhe a sua carta: só vale o controle de quem está na vez (o teclado vale sempre)
        int owner = sv_run.chooser;
        bool left = duo ? acao_do_jogador_pressionada(owner, ACAO_ESQUERDA) : pressed_left();
        bool right = duo ? acao_do_jogador_pressionada(owner, ACAO_DIREITA) : pressed_right();
        bool confirm = duo ? acao_do_jogador_pressionada(owner, ACAO_CONFIRMAR) || IsKeyPressed(KEY_KP_ENTER) : pressed_confirm();

        if (left) { levelup_selected = (levelup_selected + sv_run.choice_count - 1) % sv_run.choice_count; sv_sfx(SND_escolha); }
        if (right) { levelup_selected = (levelup_selected + 1) % sv_run.choice_count; sv_sfx(SND_escolha); }

        for (int i = 0; i < sv_run.choice_count; i++)
        {
            if (IsKeyPressed(KEY_ONE + i)) { levelup_selected = i; clicked = true; }
            if (CheckCollisionPointRec(GetMousePosition(), sv_levelup_card(i)) &&
                (GetMouseDelta().x != 0.0f || GetMouseDelta().y != 0.0f || controle_cursor_mexeu()))
            {
                if (levelup_selected != i) sv_sfx(SND_escolha);
                levelup_selected = i;
            }
            if (CheckCollisionPointRec(GetMousePosition(), sv_levelup_card(i)) && IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
            {
                levelup_selected = i;
                clicked = true;
            }
        }

        if (confirm || clicked)
        {
            sv_game_choose(levelup_selected);
            levelup_selected = 0;
            controle_pausar_repeticao();
        }
    }
    else if (!debug_pause)
    {
        int lost = run_lost_controller();

        if (lost >= 0 || acao_pressionada(ACAO_VOLTAR) || acao_pressionada(ACAO_PAUSAR))
        {
            screen = SCREEN_PAUSE;
            pause_selected = 0;
            pause_help_open = false;
            pause_lost_player = lost;
            controle_pausar_repeticao();
            sv_sfx(SND_confirma);
        }
        else
        {
            // Acelerar o tempo (TAB, L1/R1 ou clique no botão) vale a partida inteira
            if (IsKeyPressed(KEY_TAB) || controle_trocar_aba_pressionado() ||
                ((IsMouseButtonPressed(MOUSE_BUTTON_LEFT) || (controle_cursor_ativo() && controle_clique_pressionado())) &&
                 CheckCollisionPointRec(GetMousePosition(), sv_speed_button_rect())))
            {
                sv_time_scale = sv_time_scale % 3 + 1;
                sv_sfx(SND_escolha);
            }

            // Passo 38: o x1 corre 1,25 vez o tempo real (um passo maior); x2 e x3 repetem o passo (sv_time_scale_*)
            {
                int steps = sv_time_scale_steps(sv_time_scale);
                float step_dt = sv_time_scale_step_dt(sv_time_scale, dt);

                for (int step = 0; step < steps && sv_run.phase == SV_PLAYING; step++)
                {
                    if (duo) sv_game_update_duo(step_dt, read_movement_p1(), read_movement_p2());
                    else sv_game_update(step_dt, read_movement());
                }
            }

            if (sv_run.phase == SV_LEVELUP) controle_pausar_repeticao();
        }
    }

    sv_audio_update(dt);

    // A IARA caiu: antes de fechar a conta, o jogador decide se continua na hora extra
    if (sv_run.phase == SV_WON)
    {
        enter_victory_screen();
        return;
    }
    if (sv_run.phase == SV_DEAD)
    {
        finish_run(); warn_if_save_failed();
        enter_over_screen();
        return;
    }

    begin_game_drawing();
    sv_render_game();
    if (sv_run.phase == SV_LEVELUP) sv_render_levelup(levelup_selected);
    sv_debug_draw_menu();
    end_frame();
}

#define PAUSE_OPTIONS 3


// Desistir vale como derrota: o Banco de Horas coletado fica
static void abandon_run(void)
{
    sv_run.phase = SV_DEAD;
    finish_run(); warn_if_save_failed();
    enter_over_screen();
    sv_music_play(sv_run_won() ? MUS_VITORIA : MUS_GAMEOVER);
}

static void choose_pause_option(int option)
{
    sv_sfx(SND_confirma);
    if (option == 0)
    {
        screen = SCREEN_RUN;
    }
    else if (option == 1)
    {
        help_select_page(1);   // A página do Sobrevivência
        pause_help_open = true;
    }
    else
    {
        if (sv_run.endless) confirm_open("ENCERRAR A PARTIDA?", "A vitória, os pontos e o Banco de Horas até aqui ficam com você.", "ENCERRAR", "CONTINUAR", true);
        else confirm_open("DESISTIR DA PARTIDA?", "Desistir conta como derrota. O Banco de Horas que você juntou até aqui fica com você.", "DESISTIR", "CONTINUAR", true);
    }
}

// Na pausa, diz de quem é o controle que caiu e se ele já voltou. Também cobre um
// controle que cai com a partida já pausada.
static void draw_pause_controller_status(float w, float h, float ui)
{
    char line[160];
    int players = duo ? SV_DUO_PLAYERS : 1;
    int lost = -1;

    for (int p = 0; p < players && p < CONTROLE_JOGADORES; p++)
    {
        if (controle_jogador_sem_conexao(p)) { lost = p; break; }
    }

    if (lost >= 0)
    {
        snprintf(line, sizeof(line), "Controle do Jogador %d desconectado. Reconecte ou continue no teclado.", lost + 1);
        sv_text_centered(line, w / 2.0f, h * 0.36f, 32.0f * ui, (Color){255, 120, 110, 255});
    }
    else if (pause_lost_player >= 0)
    {
        snprintf(line, sizeof(line), "Controle do Jogador %d reconectado. Escolha CONTINUAR para voltar.", pause_lost_player + 1);
        sv_text_centered(line, w / 2.0f, h * 0.36f, 32.0f * ui, (Color){120, 230, 140, 255});
    }
}

static void render_pause(void)
{
    float ui = sv_ui();
    float w = (float)GetScreenWidth(), h = (float)GetScreenHeight();
    // Na hora extra a partida já está ganha: sair dela é encerrar, não desistir
    const char *labels[PAUSE_OPTIONS] = {"CONTINUAR", "COMO JOGAR", sv_run.endless ? "ENCERRAR PARTIDA" : "DESISTIR"};
    bool dialog_blocks = confirm_is_open() || pause_help_open;   // Com uma janela aberta, só ela responde às teclas
    bool clicked = false;
    int hovered = -1;

    if (!dialog_blocks)
    {
        if (pressed_down()) { pause_selected = (pause_selected + 1) % PAUSE_OPTIONS; sv_sfx(SND_escolha); }
        if (pressed_up()) { pause_selected = (pause_selected + PAUSE_OPTIONS - 1) % PAUSE_OPTIONS; sv_sfx(SND_escolha); }

        hovered = mouse_pick(PAUSE_OPTIONS, h * 0.45f / ui, 90.0f, 620.0f, &clicked);
        if (hovered >= 0 && hovered != pause_selected) { pause_selected = hovered; sv_sfx(SND_escolha); }

        if (acao_pressionada(ACAO_VOLTAR) || acao_pressionada(ACAO_PAUSAR)) { screen = SCREEN_RUN; sv_sfx(SND_confirma); }
        else if (pressed_confirm() || clicked) choose_pause_option(pause_selected);
    }

    sv_audio_update(GetFrameTime());

    begin_game_drawing();
    sv_render_game();
    DrawRectangle(0, 0, (int)w, (int)h, (Color){4, 0, 8, 190});

    if (pause_help_open)
    {
        if (help_update_and_draw_panel()) pause_help_open = false;
    }
    else
    {
        sv_text_centered("PAUSADO", w / 2.0f, h * 0.25f, 100.0f * ui, (Color){230, 40, 50, 255});
        draw_pause_controller_status(w, h, ui);
        for (int i = 0; i < PAUSE_OPTIONS; i++)
        {
            sv_text_centered(labels[i], w / 2.0f, h * 0.45f + (float)i * 90.0f * ui, 56.0f * ui, i == pause_selected ? (Color){255, 70, 80, 255} : (Color){225, 215, 225, 255});
        }
        ui_draw_hint("SETAS: escolher    ENTER: confirmar    ESC ou P: continuar");

        if (confirm_is_open() && confirm_update_and_draw() == CONFIRM_YES) abandon_run();
    }
    end_frame();
}

// -----------------------------------------------------------------------------
// Relatório do expediente: o fim de cada partida
// -----------------------------------------------------------------------------

#define REPORT_LEFT_W 760.0f    // Resumo da partida
#define REPORT_RIGHT_W 900.0f   // Poderes (e, na dupla, os números de cada jogador)
#define REPORT_GAP 60.0f
#define REPORT_TOP 240.0f
#define REPORT_H 660.0f

// 37715 vira "37.715"
static void format_thousands(char *out, size_t size, int value)
{
    char digits[24];
    int len, j = 0;

    snprintf(digits, sizeof(digits), "%d", value < 0 ? 0 : value);
    len = (int)strlen(digits);
    for (int i = 0; i < len && j + 2 < (int)size; i++)
    {
        if (i > 0 && (len - i) % 3 == 0) out[j++] = '.';
        out[j++] = digits[i];
    }
    out[j] = '\0';
}

// Nível no solo; na dupla, o de cada um ("6 · 5")
static void report_levels(char *out, size_t size)
{
    if (sv_run.duo) snprintf(out, size, "%d · %d", sv_duo_player(0)->level, sv_duo_player(1)->level);
    else snprintf(out, size, "%d", sv_run.player.level);
}

// Um número do resumo: rótulo pequeno em cima, valor grande embaixo
static void draw_report_cell(float x, float y, float width, const char *label, const char *value, Color color)
{
    float ui = sv_ui();
    float size = 50.0f * ui;

    sv_text(label, x, y, 21.0f * ui, (Color){160, 150, 165, 255});
    while (size > 24.0f * ui && sv_text_width(value, size) > width - 16.0f * ui) size -= 2.0f * ui;
    sv_text(value, x, y + 26.0f * ui, size, color);
}

static float report_fit(const char *text, float size, float width)
{
    float ui = sv_ui();

    while (size > 14.0f * ui && sv_text_width(text, size) > width) size -= 1.0f * ui;
    return size;
}

// Retrato do personagem de um jogador (na dupla, o conjunto de sprites dele)
static void draw_report_portrait(int index, float x, float y, float box, Color frame)
{
    float ui = sv_ui();

    DrawRectangleRec((Rectangle){x, y, box, box}, (Color){6, 3, 10, 255});
    DrawRectangleLinesEx((Rectangle){x, y, box, box}, 2.0f * ui, frame);
    if (sv_run.duo) sv_use_player_slot(index);
    sv_draw_player(SOUTH, 0, (Vector2){x + box / 2.0f, y + box / 2.0f}, box * 0.9f / (float)CHARACTER_BASE_SIZE, WHITE);
    if (sv_run.duo) sv_use_player_slot(0);
}

// Dupla: a comparação dos dois fica no alto da coluna e as abas logo abaixo, junto da tabela de poderes que elas trocam
#define COMPARE_ROWS 5
#define COMPARE_ROW_H 30.0f
#define COMPARE_SPLIT_H 10.0f   // Folga em volta da linha que separa as barras das contagens
#define COMPARE_PIPS_MAX 8      // Passou disso, o último quadradinho vira "+"
#define REPORT_TABS_Y (COMPARE_ROWS * COMPARE_ROW_H + COMPARE_SPLIT_H + 8.0f)

static Rectangle report_tab(int index)
{
    float ui = sv_ui();
    float x0 = GetScreenWidth() / 2.0f - (REPORT_LEFT_W + REPORT_GAP + REPORT_RIGHT_W) * ui / 2.0f;
    float right = x0 + (REPORT_LEFT_W + REPORT_GAP) * ui;

    return (Rectangle){right + (float)index * 190.0f * ui, (REPORT_TOP + REPORT_TABS_Y) * ui, 180.0f * ui, 44.0f * ui};
}

// Coluna da esquerda: quem jogou, os números da partida, os pontos e o Banco de Horas
static void draw_report_summary(float x, float y, float width, bool won)
{
    float ui = sv_ui();
    float box = 84.0f * ui;
    float cell = width / 2.0f;
    const char *labels6[6] = {"SOBREVIVEU", "NÍVEL", "INIMIGOS", "CHEFES", "DANO TOTAL", "PONTOS"};
    char values[6][32];
    char text[160];
    float damage = 0.0f;

    // Quem jogou. Na dupla, o MVP ("Funcionário do mês") ganha moldura dourada e a faixa MVP no retrato,
    // e a terceira linha diz quem foi e por quê (ou empate técnico, se os pontos ficaram muito perto)
    if (sv_run.duo)
    {
        char reason[96];
        int mvp = sv_duo_mvp(reason, sizeof(reason));
        float tx = x + box * 2.0f + 36.0f * ui;
        float text_w = width - box * 2.0f - 36.0f * ui;
        Color gold = (Color){255, 214, 80, 255};

        for (int k = 0; k < SV_DUO_PLAYERS; k++)
        {
            float px = x + (float)k * (box + 12.0f * ui);

            draw_report_portrait(k, px, y, box, k == mvp ? gold : sv_duo_color(k));
            if (k == mvp)
            {
                float band = 22.0f * ui;

                DrawRectangleRec((Rectangle){px, y + box - band, box, band}, gold);
                // Sem a sombra do sv_text: escura no dourado, ela embola as letras
                DrawTextEx(default_game_font, "MVP", (Vector2){px + (box - sv_text_width("MVP", 22.0f * ui)) / 2.0f, y + box - band}, 22.0f * ui, 22.0f * ui / 12.0f, (Color){40, 26, 6, 255});
            }
        }
        snprintf(text, sizeof(text), "%s e %s", sv_character(sv_duo_player(0)->character)->name, sv_character(sv_duo_player(1)->character)->name);
        sv_text(text, tx, y, report_fit(text, 30.0f * ui, text_w), WHITE);
        snprintf(text, sizeof(text), "Dupla · %s", sv_act_name(sv_run.act_number));
        sv_text(text, tx, y + 34.0f * ui, 22.0f * ui, (Color){200, 170, 170, 255});
        if (mvp >= 0) snprintf(text, sizeof(text), "FUNCIONÁRIO DO MÊS: J%d%s%s", mvp + 1, reason[0] ? " · " : "", reason);
        else snprintf(text, sizeof(text), "EMPATE TÉCNICO NO EXPEDIENTE · %s", reason);
        sv_text(text, tx, y + 60.0f * ui, report_fit(text, 24.0f * ui, text_w), mvp >= 0 ? gold : (Color){230, 220, 230, 255});
    }
    else
    {
        draw_report_portrait(0, x, y, box, won ? (Color){120, 230, 160, 255} : (Color){230, 40, 50, 255});
        sv_text(sv_character(sv_run.player.character)->name, x + box + 20.0f * ui, y + 6.0f * ui, 36.0f * ui, WHITE);
        snprintf(text, sizeof(text), "Solo · %s", sv_act_name(sv_run.act_number));
        sv_text(text, x + box + 20.0f * ui, y + 48.0f * ui, 26.0f * ui, (Color){200, 170, 170, 255});
    }
    y += box + 26.0f * ui;

    // Os números
    for (int k = 0; k < sv_duo_count(); k++) damage += sv_duo_player(k)->stats.damage_dealt;

    snprintf(values[0], sizeof(values[0]), "%d:%02d", (int)sv_run.time / 60, (int)sv_run.time % 60);
    report_levels(values[1], sizeof(values[1]));
    format_thousands(values[2], sizeof(values[2]), sv_run.kills);
    snprintf(values[3], sizeof(values[3]), "%d", sv_run.bosses_defeated);
    format_thousands(values[4], sizeof(values[4]), (int)(damage + 0.5f));
    format_thousands(values[5], sizeof(values[5]), sv_run_score());   // A mesma conta do ranking

    for (int i = 0; i < 6; i++)
    {
        draw_report_cell(x + cell * (float)(i % 2), y + (float)(i / 2) * 92.0f * ui, cell, labels6[i], values[i], i == 5 ? (Color){255, 214, 80, 255} : WHITE);
    }
    y += 3.0f * 92.0f * ui;

    snprintf(text, sizeof(text), "Pontos: segundo %d · abate %d x nível · ato %d x número%s", SV_SCORE_PER_SECOND, SV_SCORE_PER_KILL_LEVEL, SV_SCORE_PER_ACT,
             sv_run.endless ? " · hora extra em dobro" : "");
    sv_text(text, x, y, report_fit(text, 21.0f * ui, width), (Color){160, 150, 165, 255});
    y += 36.0f * ui;

    // Quem demitiu: na dupla, o último golpe de cada um que caiu
    if (!won)
    {
        char who[160] = "";

        for (int k = 0; k < sv_duo_count(); k++)
        {
            const char *name = sv_killer_name(&sv_duo_player(k)->stats);
            size_t used = strlen(who);

            if (!name) continue;
            if (sv_run.duo) snprintf(who + used, sizeof(who) - used, "%sJ%d: %s", used ? "   " : "", k + 1, name);
            else snprintf(who + used, sizeof(who) - used, "%s", name);
        }
        if (who[0])
        {
            snprintf(text, sizeof(text), "Demitido por %s", who);
            sv_text(text, x, y, report_fit(text, 30.0f * ui, width), (Color){255, 120, 110, 255});
        }
    }
    y += 44.0f * ui;

    // Banco de Horas
    DrawRectangle((int)x, (int)y, (int)width, (int)(2.0f * ui + 0.5f), (Color){110, 70, 90, 255});
    y += 18.0f * ui;
    if (sv_run.cheated)
    {
        sv_text("Partida de teste: não conta para o progresso nem para o ranking.", x, y + 10.0f * ui, report_fit("Partida de teste: não conta para o progresso nem para o ranking.", 26.0f * ui, width), (Color){255, 140, 120, 255});
    }
    else
    {
        snprintf(text, sizeof(text), "+%d BANCO DE HORAS", earned_coins);
        sv_text(text, x, y, 54.0f * ui, (Color){255, 214, 80, 255});
        snprintf(text, sizeof(text), "Saldo %d", sv_meta.coins);
        sv_text(text, x, y + 62.0f * ui, 30.0f * ui, (Color){255, 214, 80, 255});
    }
}

// Tabela por poder: nível, dano, tempo com o poder e DPS, do maior dano para o menor. O maior dano
// e o maior DPS ficam em dourado. Embaixo, "Outros" (Espinhos e o resto) e a linha das passivas.
static void draw_report_powers(const SvPlayer *p, float x, float y, float width)
{
    static const char *heads[5] = {"PODER", "NV.", "DANO", "TEMPO", "DPS"};
    float ui = sv_ui();
    float icon = 36.0f * ui;
    float row = 44.0f * ui;
    float head = 21.0f * ui, size = 26.0f * ui;
    // Bordas direitas das colunas numéricas
    float right[5] = {0.0f, x + width * 0.50f, x + width * 0.68f, x + width * 0.84f, x + width};
    const SvPlayerStats *st = &p->stats;
    int order[SV_MAX_WEAPONS];
    float dps[SV_MAX_WEAPONS];
    float best_damage = 0.0f, best_dps = 0.0f;
    char text[32];

    for (int i = 0; i < 5; i++)
    {
        float hx = i == 0 ? x : right[i] - sv_text_width(heads[i], head);

        sv_text(heads[i], hx, y, head, (Color){160, 150, 165, 255});
    }
    y += 30.0f * ui;
    DrawRectangle((int)x, (int)y, (int)width, (int)(2.0f * ui + 0.5f), (Color){110, 70, 90, 255});
    y += 10.0f * ui;

    for (int i = 0; i < p->weapon_count; i++)
    {
        int id = p->weapons[i].id;
        float held = fmaxf(sv_run.time - st->weapon_since[id], 1.0f);

        order[i] = i;
        dps[i] = st->weapon_damage[id] / held;
        if (st->weapon_damage[id] > best_damage) best_damage = st->weapon_damage[id];
        if (dps[i] > best_dps) best_dps = dps[i];
    }
    // Do maior dano para o menor (são no máximo SV_MAX_WEAPONS linhas)
    for (int i = 1; i < p->weapon_count; i++)
    {
        for (int j = i; j > 0 && st->weapon_damage[p->weapons[order[j]].id] > st->weapon_damage[p->weapons[order[j - 1]].id]; j--)
        {
            int t = order[j]; order[j] = order[j - 1]; order[j - 1] = t;
        }
    }

    for (int r = 0; r < p->weapon_count; r++)
    {
        const SvWeapon *wp = &p->weapons[order[r]];
        float damage = st->weapon_damage[wp->id];
        float held = fmaxf(sv_run.time - st->weapon_since[wp->id], 0.0f);
        Color gold = (Color){255, 214, 80, 255};
        float ty = y + (icon - size) / 2.0f;

        DrawRectangle((int)x, (int)y, (int)icon, (int)icon, (Color){0, 0, 0, 185});
        sv_draw(sv_weapon_icon(wp->id), 0, (Vector2){x + icon / 2.0f, y + icon / 2.0f}, 1.4f * ui, 0.0f, false, WHITE);
        sv_text(sv_weapon_name(wp->id), x + icon + 14.0f * ui, ty, fminf(size, report_fit(sv_weapon_name(wp->id), size, right[1] - x - icon - 70.0f * ui)), WHITE);

        snprintf(text, sizeof(text), "%d", wp->level);
        sv_text(text, right[1] - sv_text_width(text, size), ty, size, (Color){255, 220, 120, 255});
        format_thousands(text, sizeof(text), (int)(damage + 0.5f));
        sv_text(text, right[2] - sv_text_width(text, size), ty, size, damage > 0.0f && damage >= best_damage ? gold : WHITE);
        snprintf(text, sizeof(text), "%d:%02d", (int)held / 60, (int)held % 60);
        sv_text(text, right[3] - sv_text_width(text, size), ty, size, (Color){220, 205, 215, 255});
        format_thousands(text, sizeof(text), (int)(dps[order[r]] + 0.5f));
        sv_text(text, right[4] - sv_text_width(text, size), ty, size, dps[order[r]] > 0.0f && dps[order[r]] >= best_dps ? gold : WHITE);
        y += row;
    }

    if (st->other_damage >= 0.5f)
    {
        float ty = y + (icon - size) / 2.0f;

        sv_text("Outros (Espinhos e afins)", x + icon + 14.0f * ui, ty, size * 0.9f, (Color){160, 150, 165, 255});
        format_thousands(text, sizeof(text), (int)(st->other_damage + 0.5f));
        sv_text(text, right[2] - sv_text_width(text, size), ty, size, (Color){160, 150, 165, 255});
        y += row;
    }
    sv_text("DPS: dano dividido pelo tempo com o poder.", x, y + 4.0f * ui, 20.0f * ui, (Color){140, 130, 145, 255});
    y += 34.0f * ui;

    if (p->passive_count > 0)
    {
        float small = 32.0f * ui;
        float px = x;

        sv_text("PASSIVAS", x, y, head, (Color){160, 150, 165, 255});
        y += 28.0f * ui;
        // A Lanterna é um espaço extra, fora das 5 vagas: vem por último e à parte
        for (int pass = 0; pass < 2; pass++)
        {
            for (int i = 0; i < p->passive_count; i++)
            {
                const SvPassive *ps = &p->passives[i];

                if ((ps->id == P_LANTERNA) != (pass == 1)) continue;
                if (pass == 1 && px > x) px += 14.0f * ui;
                DrawRectangle((int)px, (int)y, (int)small, (int)small, (Color){0, 0, 0, 185});
                sv_draw(sv_passive_icon(ps->id), 0, (Vector2){px + small / 2.0f, y + small / 2.0f}, 1.2f * ui, 0.0f, false, WHITE);
                snprintf(text, sizeof(text), "%d", ps->level);
                sv_text(text, px + small + 6.0f * ui, y + 3.0f * ui, 24.0f * ui, (Color){170, 230, 255, 255});
                px += small + 6.0f * ui + sv_text_width(text, 24.0f * ui) + 22.0f * ui;
            }
        }
    }
}

// Dupla: os números dos dois lado a lado, sem trocar de aba. Uma linha por número, todas com o mesmo
// desenho: rótulo, valor do J1, o meio e o valor do J2 (o J1 sempre à esquerda e o J2 à direita: a
// posição diz quem é, não só a cor). No meio, dano, abates e Banco de Horas têm uma barra fina dividida
// na parte de cada um; quedas e levantadas, que são poucas, têm um quadradinho por vez, o do J1 crescendo
// da esquerda e o do J2 da direita. ("Foi levantado" sai: é o "levantou o parceiro" do outro.)

static void draw_compare_pips(float x, float y, float width, float pip, int count, Color color, bool from_right)
{
    float ui = sv_ui();
    float gap = 5.0f * ui;
    int shown = count > COMPARE_PIPS_MAX ? COMPARE_PIPS_MAX : count;

    for (int i = 0; i < shown; i++)
    {
        float px = from_right ? x + width - (float)(i + 1) * pip - (float)i * gap : x + (float)i * (pip + gap);

        if (i == COMPARE_PIPS_MAX - 1 && count > COMPARE_PIPS_MAX) sv_text_centered("+", px + pip / 2.0f, y - 6.0f * ui, 22.0f * ui, color);
        else DrawRectangleRounded((Rectangle){px, y, pip, pip}, 0.3f, 4, color);
    }
}

static void draw_duo_compare(float x, float y, float width)
{
    static const char *labels[COMPARE_ROWS] = {"DANO", "ABATES", "BANCO DE HORAS", "QUEDAS", "LEVANTOU O PARCEIRO"};
    float ui = sv_ui();
    float row = COMPARE_ROW_H * ui;
    float size = 24.0f * ui;
    float label_w = 280.0f * ui;
    float value_w = 125.0f * ui;
    float mid_x = x + label_w + value_w + 16.0f * ui;
    float mid_w = width - label_w - 2.0f * value_w - 32.0f * ui;
    const SvPlayerStats *a = &sv_duo_player(0)->stats, *b = &sv_duo_player(1)->stats;
    int values[COMPARE_ROWS][2] = {{(int)(a->damage_dealt + 0.5f), (int)(b->damage_dealt + 0.5f)}, {a->kills, b->kills}, {a->coins, b->coins},
                                   {a->falls, b->falls}, {a->revives_given, b->revives_given}};
    char text[32];

    for (int i = 0; i < COMPARE_ROWS; i++)
    {
        float cy = y + (float)i * row + (i >= 3 ? COMPARE_SPLIT_H * ui : 0.0f);
        float center = cy + size / 2.0f + 1.0f * ui;
        Color c0 = sv_duo_color(0), c1 = sv_duo_color(1);

        // Uma linha bem fina separa as barras das contagens
        if (i == 3) DrawRectangle((int)x, (int)(cy - 8.0f * ui), (int)width, (int)(1.0f * ui + 0.5f), (Color){70, 50, 70, 255});

        sv_text(labels[i], x, cy, size, (Color){160, 150, 165, 255});
        format_thousands(text, sizeof(text), values[i][0]);
        sv_text(text, x + label_w + value_w - sv_text_width(text, size), cy, size, c0);
        format_thousands(text, sizeof(text), values[i][1]);
        sv_text(text, x + width - value_w, cy, size, c1);

        c0.a = 200;
        c1.a = 200;
        if (i < 3)
        {
            float bar_h = 12.0f * ui;
            float share = sv_duo_share((float)values[i][0], (float)values[i][1]);

            if (values[i][0] == 0 && values[i][1] == 0) DrawRectangleRec((Rectangle){mid_x, center - bar_h / 2.0f, mid_w, bar_h}, (Color){60, 50, 65, 255});
            else
            {
                DrawRectangleRec((Rectangle){mid_x, center - bar_h / 2.0f, mid_w * share, bar_h}, c0);
                DrawRectangleRec((Rectangle){mid_x + mid_w * share, center - bar_h / 2.0f, mid_w * (1.0f - share), bar_h}, c1);
            }
        }
        else
        {
            float pip = 14.0f * ui;
            float half = mid_w / 2.0f - 6.0f * ui;

            // Nenhuma vez: um traço apagado no lugar, para a linha não parecer vazia por engano
            if (values[i][0] == 0 && values[i][1] == 0) DrawRectangle((int)(mid_x + mid_w / 2.0f - 12.0f * ui), (int)center, (int)(24.0f * ui), (int)(2.0f * ui + 0.5f), (Color){90, 80, 95, 255});
            draw_compare_pips(mid_x, center - pip / 2.0f, half, pip, values[i][0], c0, false);
            draw_compare_pips(mid_x + mid_w - half, center - pip / 2.0f, half, pip, values[i][1], c1, true);
        }
    }
}

// Coluna da direita: no solo, os poderes; na dupla, abas J1 e J2 com os números e os poderes de cada um
static void draw_report_players(float x, float y, float width)
{
    float ui = sv_ui();

    if (!sv_run.duo)
    {
        sv_text("PODERES DO EXPEDIENTE", x, y, 30.0f * ui, (Color){255, 214, 80, 255});
        draw_report_powers(&sv_run.player, x, y + 50.0f * ui, width);
        return;
    }

    for (int k = 0; k < SV_DUO_PLAYERS; k++)
    {
        Rectangle tab = report_tab(k);
        Color color = sv_duo_color(k);
        bool active = k == over_tab;
        char label[8];

        DrawRectangleRec(tab, active ? (Color){(unsigned char)(color.r / 4), (unsigned char)(color.g / 4), (unsigned char)(color.b / 4), 240} : (Color){10, 4, 16, 200});
        DrawRectangleLinesEx(tab, (active ? 3.0f : 2.0f) * ui, active ? color : (Color){90, 70, 90, 255});
        snprintf(label, sizeof(label), "J%d", k + 1);
        sv_text_centered(label, tab.x + tab.width / 2.0f, tab.y + 6.0f * ui, 32.0f * ui, active ? color : (Color){160, 150, 165, 255});
    }
    {
        // A troca de aba também vale no L1/R1 do controle, então a dica mostra o que estiver em uso
        const char *switch_hint = controle_em_uso() ? "L1 / R1: trocar poderes" : "Q / E: trocar poderes";

        sv_text(switch_hint, x + width - sv_text_width(switch_hint, 22.0f * ui), y + (REPORT_TABS_Y + 11.0f) * ui, 22.0f * ui, (Color){160, 150, 165, 255});
    }
    draw_duo_compare(x, y, width);
    draw_report_powers(sv_duo_player(over_tab), x, y + (REPORT_TABS_Y + 56.0f) * ui, width);
}

// -----------------------------------------------------------------------------
// IARA desligada: continuar na hora extra ou encerrar
// -----------------------------------------------------------------------------

#define VICTORY_OPTIONS 2

static void render_victory(void)
{
    static const char *labels[VICTORY_OPTIONS] = {"CONTINUAR", "ENCERRAR PARTIDA"};
    float ui = sv_ui();
    float w = (float)GetScreenWidth(), h = (float)GetScreenHeight();
    bool clicked = false;
    int hovered = -1, choice = -1;

    sv_audio_update(GetFrameTime());
    victory_wait += GetFrameTime();
    if (victory_wait >= OVER_INPUT_DELAY)
    {
        if (pressed_down() || pressed_right()) { victory_selected = (victory_selected + 1) % VICTORY_OPTIONS; sv_sfx(SND_escolha); }
        if (pressed_up() || pressed_left()) { victory_selected = (victory_selected + VICTORY_OPTIONS - 1) % VICTORY_OPTIONS; sv_sfx(SND_escolha); }
        hovered = mouse_pick(VICTORY_OPTIONS, h * 0.54f / ui, 90.0f, 620.0f, &clicked);
        if (hovered >= 0 && hovered != victory_selected) { victory_selected = hovered; sv_sfx(SND_escolha); }
        if (pressed_confirm() || clicked) choice = victory_selected;
    }

    if (choice == 0 && sv_game_continue())
    {
        sv_sfx(SND_confirma);
        SetMouseCursor(MOUSE_CURSOR_ARROW);
        screen = SCREEN_RUN;
    }
    else if (choice == 1)
    {
        sv_sfx(SND_confirma);
        finish_run(); warn_if_save_failed();
        enter_over_screen();
    }

    begin_game_drawing();
    sv_render_game();
    DrawRectangle(0, 0, (int)w, (int)h, (Color){4, 0, 8, 215});
    if (screen == SCREEN_VICTORY)
    {
        sv_text_centered("A IARA FOI DESLIGADA", w / 2.0f, h * 0.12f, 100.0f * ui, (Color){120, 230, 160, 255});
        // O mesmo resumo do relatório, em uma linha de quatro números
        {
            const char *labels4[4] = {"SOBREVIVEU", "NÍVEL", "INIMIGOS", "CHEFES"};
            char values[4][24];
            float cell = 300.0f * ui;
            float x0 = w / 2.0f - cell * 2.0f;

            snprintf(values[0], sizeof(values[0]), "%d:%02d", (int)sv_run.time / 60, (int)sv_run.time % 60);
            report_levels(values[1], sizeof(values[1]));
            format_thousands(values[2], sizeof(values[2]), sv_run.kills);
            snprintf(values[3], sizeof(values[3]), "%d", sv_run.bosses_defeated);
            for (int i = 0; i < 4; i++) draw_report_cell(x0 + cell * (float)i, h * 0.25f, cell, labels4[i], values[i], WHITE);
        }
        sv_text_centered("Fazer hora extra? Os chefes voltam, do ato VI em diante,", w / 2.0f, h * 0.40f, 34.0f * ui, (Color){255, 214, 80, 255});
        sv_text_centered("e a cada ciclo as ondas e os chefes ficam 50% mais fortes.", w / 2.0f, h * 0.45f, 34.0f * ui, (Color){255, 214, 80, 255});
        for (int i = 0; i < VICTORY_OPTIONS; i++)
        {
            sv_text_centered(labels[i], w / 2.0f, h * 0.54f + (float)i * 90.0f * ui, 56.0f * ui, i == victory_selected ? (Color){255, 70, 80, 255} : (Color){225, 215, 225, 255});
        }
        ui_draw_hint("SETAS: escolher    ENTER: confirmar");
    }
    end_frame();
}

// Botões do fim da partida, lado a lado embaixo do ranking (medidas em 1080p, como o resto do modo)
static Rectangle over_button(int index)
{
    float ui = sv_ui();
    float width = 540.0f * ui;
    float gap = 30.0f * ui;
    float total = width * OVER_OPTIONS + gap * (OVER_OPTIONS - 1);

    return (Rectangle){(GetScreenWidth() - total) / 2.0f + (float)index * (width + gap), 925.0f * ui, width, 62.0f * ui};
}

// Executa a escolha do fim da partida. O resultado já foi pago e registrado em finish_run().
static void choose_over_option(int option)
{
    sv_sfx(SND_confirma);
    sv_ambient_play(-1);
    SetMouseCursor(MOUSE_CURSOR_ARROW);

    screen = SCREEN_HUB;
    hub_selected = 0;
    sv_music_play(MUS_MENU);
    sv_audio_prepare(MUS_ATO1, sv_start_ambient());   // Para a próxima partida começar sem ler o disco

    if (option == OVER_MAIN_MENU) leave_to_menu = true;
}

static void render_over(void)
{
    static const char *labels[OVER_OPTIONS] = {"MENU DA SOBREVIVÊNCIA", "SAIR PARA O MENU"};
    float ui = sv_ui();
    float w = (float)GetScreenWidth();
    bool won = sv_run_won();
    char text[160];
    int hovered = -1;

    sv_audio_update(GetFrameTime());
    if (won && sv_music_current() != MUS_VITORIA) sv_music_play(MUS_VITORIA);

    over_wait += GetFrameTime();
    for (int i = 0; i < OVER_OPTIONS; i++)
    {
        if (CheckCollisionPointRec(GetMousePosition(), over_button(i))) hovered = i;
    }

    if (over_wait >= OVER_INPUT_DELAY)
    {
        Vector2 delta = GetMouseDelta();
        bool moved = delta.x != 0.0f || delta.y != 0.0f || controle_cursor_mexeu();
        bool clicked_tab = false;

        if (pressed_right() || pressed_down()) { over_selected = (over_selected + 1) % OVER_OPTIONS; sv_sfx(SND_escolha); }
        if (pressed_left() || pressed_up()) { over_selected = (over_selected + OVER_OPTIONS - 1) % OVER_OPTIONS; sv_sfx(SND_escolha); }
        if (hovered >= 0 && hovered != over_selected && moved) { over_selected = hovered; sv_sfx(SND_escolha); }

        // Dupla: Q, E ou L1/R1 trocam a aba do relatório; um clique na aba também
        if (sv_run.duo)
        {
            if (IsKeyPressed(KEY_Q) || IsKeyPressed(KEY_E) || controle_trocar_aba_pressionado()) { over_tab = 1 - over_tab; sv_sfx(SND_escolha); }
            for (int k = 0; k < SV_DUO_PLAYERS; k++)
            {
                bool tab_click = IsMouseButtonPressed(MOUSE_BUTTON_LEFT) || (controle_cursor_ativo() && controle_clique_pressionado());

                if (tab_click && CheckCollisionPointRec(GetMousePosition(), report_tab(k)))
                {
                    clicked_tab = true;
                    if (k != over_tab) { over_tab = k; sv_sfx(SND_escolha); }
                }
            }
        }

        if (acao_pressionada(ACAO_VOLTAR)) choose_over_option(OVER_SURVIVAL_MENU);   // Como antes: ESC volta ao início do modo
        else if (!clicked_tab && pressed_confirm()) choose_over_option(over_selected);
        else if (hovered >= 0 && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) { over_selected = hovered; choose_over_option(hovered); }
    }

    // A escolha já trocou de tela: este quadro só limpa o fundo
    if (screen != SCREEN_OVER)
    {
        begin_game_drawing();
        draw_backdrop();
        end_frame();
        return;
    }

    begin_game_drawing();
    draw_backdrop();

    sv_text_centered(won ? "A IARA FOI DESLIGADA" : (sv_run.duo ? "VOCÊS FORAM DEMITIDOS" : "VOCÊ FOI DEMITIDO"), w / 2.0f, 50.0f * ui, 100.0f * ui, won ? (Color){120, 230, 160, 255} : (Color){230, 40, 50, 255});
    sv_text_centered("RELATÓRIO DO EXPEDIENTE", w / 2.0f, 150.0f * ui, 26.0f * ui, (Color){160, 150, 165, 255});

    // Posição no ranking: só a linha, o top 5 completo fica no menu da Sobrevivência
    {
        float y = 186.0f * ui;

        if (sv_run.cheated) { }
        else if (sv_ranking_cloud_send_state() == SV_SEND_DONE)
        {
            snprintf(text, sizeof(text), "%s está em %dº no ranking geral!", player_name(), sv_ranking_cloud_position());
            sv_text_centered(text, w / 2.0f, y, 34.0f * ui, sv_ranking_cloud_position() <= 5 ? (Color){255, 214, 80, 255} : (Color){230, 220, 230, 255});
        }
        else if (sv_ranking_cloud_send_state() == SV_SEND_WAITING) sv_text_centered("Enviando a partida ao ranking...", w / 2.0f, y, 30.0f * ui, (Color){230, 220, 230, 255});
        else if (sv_ranking_cloud_send_state() == SV_SEND_OFFLINE) sv_text_centered("Sem conexão: a partida vai para o ranking geral quando a rede voltar.", w / 2.0f, y, 30.0f * ui, (Color){255, 140, 120, 255});
        else if (sv_ranking_cloud_send_state() == SV_SEND_REFUSED) sv_text_centered("O servidor não aceitou esta partida no ranking geral.", w / 2.0f, y, 30.0f * ui, (Color){255, 140, 120, 255});
        else if (last_rank_position > 0)
        {
            if (last_run_record) snprintf(text, sizeof(text), "NOVO RECORDE! %s agora está em %dº de %d no ranking!", player_name(), last_rank_position, sv_ranking_count());
            else snprintf(text, sizeof(text), "%s, seu recorde continua em %dº de %d no ranking.", player_name(), last_rank_position, sv_ranking_count());
            sv_text_centered(text, w / 2.0f, y, 34.0f * ui, last_rank_position <= 5 ? (Color){255, 214, 80, 255} : (Color){230, 220, 230, 255});
        }
    }

    // O painel: resumo à esquerda, poderes (e cada jogador, na dupla) à direita
    {
        float total = (REPORT_LEFT_W + REPORT_GAP + REPORT_RIGHT_W) * ui;
        float x0 = w / 2.0f - total / 2.0f;
        Rectangle panel = {x0 - 30.0f * ui, (REPORT_TOP - 24.0f) * ui, total + 60.0f * ui, REPORT_H * ui};

        DrawRectangleRec(panel, (Color){10, 4, 16, 215});
        DrawRectangleLinesEx(panel, 2.0f * ui, (Color){120, 30, 44, 255});
        DrawRectangle((int)(x0 + (REPORT_LEFT_W + REPORT_GAP / 2.0f) * ui), (int)panel.y + (int)(24.0f * ui), (int)(2.0f * ui + 0.5f), (int)(panel.height - 48.0f * ui), (Color){70, 40, 60, 255});
        draw_report_summary(x0, REPORT_TOP * ui, REPORT_LEFT_W * ui, won);
        draw_report_players(x0 + (REPORT_LEFT_W + REPORT_GAP) * ui, REPORT_TOP * ui, REPORT_RIGHT_W * ui);
    }

    for (int i = 0; i < OVER_OPTIONS; i++)
    {
        Rectangle button = over_button(i);
        bool selected = i == over_selected;

        DrawRectangleRec(button, selected ? (Color){70, 14, 26, 220} : (Color){10, 4, 16, 200});
        DrawRectangleLinesEx(button, 2.0f * ui, selected ? (Color){255, 70, 80, 255} : (Color){120, 30, 44, 255});
        sv_text_centered(labels[i], button.x + button.width / 2.0f, button.y + 12.0f * ui, 38.0f * ui, selected ? (Color){255, 70, 80, 255} : (Color){225, 215, 225, 255});
    }
    SetMouseCursor(hovered >= 0 ? MOUSE_CURSOR_POINTING_HAND : MOUSE_CURSOR_ARROW);

    ui_draw_hint(sv_run.duo ? "SETAS: escolher    ENTER: confirmar    Q / E: trocar jogador    ESC: menu da Sobrevivência" : "SETAS: escolher    ENTER: confirmar    ESC: menu da Sobrevivência");

    end_frame();
}

// -----------------------------------------------------------------------------
// Senha do modo debug
// -----------------------------------------------------------------------------

static bool cheat_prompt = false;
static bool cheat_wrong = false;
static char cheat_code[9] = "";

static void open_cheat_prompt(void)
{
    cheat_prompt = true;
    cheat_wrong = false;
    cheat_code[0] = '\0';
    while (GetCharPressed() > 0) { }
}

// Enquanto a senha está na tela, o resto do modo (inclusive a partida) fica parado
static void render_cheat_prompt(void)
{
    float ui = sv_ui();
    float w = (float)GetScreenWidth(), h = (float)GetScreenHeight();
    size_t length = strlen(cheat_code);
    char hidden[sizeof(cheat_code) * 2] = "";
    int codepoint = GetCharPressed();

    while (codepoint > 0)
    {
        if (codepoint >= '0' && codepoint <= '9' && length + 1 < sizeof(cheat_code))
        {
            cheat_code[length++] = (char)codepoint;
            cheat_code[length] = '\0';
            cheat_wrong = false;
        }
        codepoint = GetCharPressed();
    }
    if (IsKeyPressed(KEY_BACKSPACE) && length > 0) cheat_code[--length] = '\0';
    if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER))
    {
        if (sv_debug_unlock(cheat_code)) cheat_prompt = false;
        else
        {
            cheat_wrong = true;
            cheat_code[0] = '\0';
            length = 0;
        }
    }
    if (acao_pressionada(ACAO_VOLTAR)) cheat_prompt = false;

    for (size_t i = 0; i < length; i++) strcat(hidden, i > 0 ? " *" : "*");

    sv_audio_update(GetFrameTime());
    begin_game_drawing();
    draw_backdrop();
    DrawRectangleRec((Rectangle){w / 2.0f - 420.0f * ui, h / 2.0f - 200.0f * ui, 840.0f * ui, 400.0f * ui}, (Color){10, 4, 16, 235});
    DrawRectangleLinesEx((Rectangle){w / 2.0f - 420.0f * ui, h / 2.0f - 200.0f * ui, 840.0f * ui, 400.0f * ui}, 3.0f * ui, (Color){255, 70, 80, 255});
    sv_text_centered("SENHA DOS CHEATS", w / 2.0f, h / 2.0f - 160.0f * ui, 60.0f * ui, (Color){255, 214, 80, 255});
    sv_text_centered(hidden[0] != '\0' ? hidden : "_", w / 2.0f, h / 2.0f - 40.0f * ui, 64.0f * ui, WHITE);
    if (cheat_wrong) sv_text_centered("Senha errada.", w / 2.0f, h / 2.0f + 60.0f * ui, 36.0f * ui, (Color){255, 140, 120, 255});
    ui_draw_hint("ENTER: confirmar    ESC: voltar");
    end_frame();
}

bool render_survival(void)
{
    sv_ajustes_cloud_update(GetFrameTime());   // Ajustes de dificuldade: caminhada suave e leitura a cada ~60 s, sem nada na tela

    // Shift+F1 liga (com senha) e desliga o modo debug em qualquer tela do modo
    if (!cheat_prompt && IsKeyPressed(KEY_F1) && (IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT)))
    {
        if (sv_debug_mode) sv_debug_toggle();
        else open_cheat_prompt();
    }
    if (cheat_prompt)
    {
        render_cheat_prompt();
        return false;
    }
    // Durante a partida a tabela não aparece: as respostas são lidas fora dela
    if (screen != SCREEN_RUN && screen != SCREEN_PAUSE && screen != SCREEN_VICTORY) sv_ranking_cloud_update();

    // Vale durante a partida (tempo e abates) e logo depois dela (número de partidas)
    sv_ach_check(sv_progress_now());

    switch (screen)
    {
    case SCREEN_HUB:
        sv_audio_update(GetFrameTime());
        render_hub();
        break;
    case SCREEN_SHOP:
        sv_audio_update(GetFrameTime());
        render_shop();
        break;
    case SCREEN_CHARS:
        sv_audio_update(GetFrameTime());
        render_characters();
        break;
    case SCREEN_RUN:
        render_run();
        break;
    case SCREEN_PAUSE:
        render_pause();
        break;
    case SCREEN_VICTORY:
        render_victory();
        break;
    case SCREEN_OVER:
        render_over();
        break;
    }

    return leave_to_menu || leave_to_saves;
}

bool survival_in_menu(void)
{
    return screen != SCREEN_RUN;
}

bool survival_wants_player_switch(void)
{
    return leave_to_saves;
}
