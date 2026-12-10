#include <math.h>
#include <string.h>

#include "raylib.h"

#include "controle.h"

// Primeiro controle conectado. O jogo é de um jogador por teclado, e o Sobrevivência
// em dupla divide o mesmo teclado, então um controle basta.
#define CONTROLE_PRINCIPAL 0

// Abaixo disso o analógico conta como parado. O DualSense raramente devolve zero
// exato, e sem esta folga o personagem andaria sozinho com o controle na mesa.
#define ZONA_MORTA 0.28f

// Repetição das direções enquanto seguradas, como uma tecla presa.
#define ESPERA_ATE_REPETIR 0.42f
#define INTERVALO_DA_REPETICAO 0.12f

// Velocidade do cursor virtual, em pixels por segundo com o analógico no limite.
#define VELOCIDADE_DO_CURSOR 900.0f

// Quanto o analógico direito precisa sair do centro para mexer o cursor.
#define ZONA_MORTA_DO_CURSOR 0.20f

static int controle_ativo = -1;              // Índice do controle, ou -1 sem nenhum
static bool usando_controle = false;         // O jogador mexeu no controle por último?
static bool mostrar_diagnostico = false;     // F3 liga e desliga a tela de diagnóstico
static float tempo_segurando[ACAO_TOTAL];    // Há quanto tempo cada direção está presa
static bool repetiu_agora[ACAO_TOTAL];       // A direção repetiu neste quadro?

// Protótipos do que só esta tradução usa.
static int botao_da_acao(AcaoDoJogo acao);
static bool acao_no_teclado_pressionada(AcaoDoJogo acao);
static bool acao_no_teclado_segurada(AcaoDoJogo acao);
static bool acao_no_controle_segurada(AcaoDoJogo acao);
static float com_zona_morta(float valor, float zona);
static void atualizar_repeticao(float passo);
static void mover_cursor_virtual(float passo);
static bool houve_mexida_no_controle(void);

// Botão do DualSense que corresponde a cada ação. O raylib nomeia os botões pela
// posição, não pelo símbolo: RIGHT_FACE_DOWN é o X do PlayStation, RIGHT_FACE_RIGHT
// é o círculo, RIGHT_FACE_UP é o triângulo.
static int botao_da_acao(AcaoDoJogo acao)
{
    switch (acao)
    {
    case ACAO_CIMA:      return GAMEPAD_BUTTON_LEFT_FACE_UP;
    case ACAO_BAIXO:     return GAMEPAD_BUTTON_LEFT_FACE_DOWN;
    case ACAO_ESQUERDA:  return GAMEPAD_BUTTON_LEFT_FACE_LEFT;
    case ACAO_DIREITA:   return GAMEPAD_BUTTON_LEFT_FACE_RIGHT;
    case ACAO_CONFIRMAR: return GAMEPAD_BUTTON_RIGHT_FACE_DOWN;  // X
    case ACAO_VOLTAR:    return GAMEPAD_BUTTON_RIGHT_FACE_RIGHT; // Círculo
    case ACAO_PAUSAR:    return GAMEPAD_BUTTON_MIDDLE_RIGHT;     // Options
    case ACAO_INTERAGIR: return GAMEPAD_BUTTON_RIGHT_FACE_UP;    // Triângulo
    default:             return GAMEPAD_BUTTON_UNKNOWN;
    }
}

// As teclas que o jogo já usava para cada ação, mantidas como estavam.
static bool acao_no_teclado_pressionada(AcaoDoJogo acao)
{
    switch (acao)
    {
    case ACAO_CIMA:      return IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W);
    case ACAO_BAIXO:     return IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S);
    case ACAO_ESQUERDA:  return IsKeyPressed(KEY_LEFT) || IsKeyPressed(KEY_A);
    case ACAO_DIREITA:   return IsKeyPressed(KEY_RIGHT) || IsKeyPressed(KEY_D);
    case ACAO_CONFIRMAR: return IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_SPACE);
    case ACAO_VOLTAR:    return IsKeyPressed(KEY_ESCAPE);
    case ACAO_PAUSAR:    return IsKeyPressed(KEY_P);
    case ACAO_INTERAGIR: return IsKeyPressed(KEY_SPACE);
    default:             return false;
    }
}

static bool acao_no_teclado_segurada(AcaoDoJogo acao)
{
    switch (acao)
    {
    case ACAO_CIMA:      return IsKeyDown(KEY_UP) || IsKeyDown(KEY_W);
    case ACAO_BAIXO:     return IsKeyDown(KEY_DOWN) || IsKeyDown(KEY_S);
    case ACAO_ESQUERDA:  return IsKeyDown(KEY_LEFT) || IsKeyDown(KEY_A);
    case ACAO_DIREITA:   return IsKeyDown(KEY_RIGHT) || IsKeyDown(KEY_D);
    case ACAO_CONFIRMAR: return IsKeyDown(KEY_ENTER) || IsKeyDown(KEY_SPACE);
    case ACAO_VOLTAR:    return IsKeyDown(KEY_ESCAPE);
    case ACAO_PAUSAR:    return IsKeyDown(KEY_P);
    case ACAO_INTERAGIR: return IsKeyDown(KEY_SPACE);
    default:             return false;
    }
}

// No controle, uma direção conta como segurada tanto pelo direcional quanto pelo
// analógico esquerdo, para o jogador escolher o que preferir.
static bool acao_no_controle_segurada(AcaoDoJogo acao)
{
    if (controle_ativo < 0) return false;

    if (IsGamepadButtonDown(controle_ativo, botao_da_acao(acao))) return true;

    switch (acao)
    {
    case ACAO_CIMA:     return controle_eixo_vertical() < -ZONA_MORTA;
    case ACAO_BAIXO:    return controle_eixo_vertical() > ZONA_MORTA;
    case ACAO_ESQUERDA: return controle_eixo_horizontal() < -ZONA_MORTA;
    case ACAO_DIREITA:  return controle_eixo_horizontal() > ZONA_MORTA;
    default:            return false;
    }
}

// Reescala o valor para que ele comece do zero na borda da zona morta, em vez de
// saltar de 0 para 0,28 assim que o analógico sai do centro.
static float com_zona_morta(float valor, float zona)
{
    float tamanho = fabsf(valor);

    if (tamanho < zona) return 0.0f;

    float escalado = (tamanho - zona) / (1.0f - zona);

    if (escalado > 1.0f) escalado = 1.0f;

    return (valor < 0.0f) ? -escalado : escalado;
}

// Conta o tempo que cada direção ficou presa e marca quando ela deve repetir.
static void atualizar_repeticao(float passo)
{
    for (int acao = 0; acao < ACAO_TOTAL; acao++)
    {
        repetiu_agora[acao] = false;

        if (!acao_no_controle_segurada((AcaoDoJogo)acao))
        {
            tempo_segurando[acao] = 0.0f;
            continue;
        }

        float antes = tempo_segurando[acao];
        tempo_segurando[acao] += passo;

        if (antes == 0.0f)
        {
            repetiu_agora[acao] = true; // O primeiro toque vale na hora
            continue;
        }

        if (antes < ESPERA_ATE_REPETIR) continue;

        // Passou da espera: repete a cada intervalo. A conta com fmodf evita perder
        // uma repetição quando o quadro demora mais que o intervalo.
        float desde_a_espera = antes - ESPERA_ATE_REPETIR;

        if (fmodf(desde_a_espera, INTERVALO_DA_REPETICAO) + passo >= INTERVALO_DA_REPETICAO)
        {
            repetiu_agora[acao] = true;
        }
    }
}

// O analógico direito mexe o cursor do sistema, e com isso toda tela que já
// funcionava no mouse passa a funcionar no controle.
static void mover_cursor_virtual(float passo)
{
    if (controle_ativo < 0) return;

    float x = com_zona_morta(GetGamepadAxisMovement(controle_ativo, GAMEPAD_AXIS_RIGHT_X),
                             ZONA_MORTA_DO_CURSOR);
    float y = com_zona_morta(GetGamepadAxisMovement(controle_ativo, GAMEPAD_AXIS_RIGHT_Y),
                             ZONA_MORTA_DO_CURSOR);

    if (x == 0.0f && y == 0.0f) return;

    Vector2 onde = GetMousePosition();
    float largura = (float)GetScreenWidth();
    float altura = (float)GetScreenHeight();

    onde.x += x * VELOCIDADE_DO_CURSOR * passo;
    onde.y += y * VELOCIDADE_DO_CURSOR * passo;

    // Preso à janela: sem isto o cursor sairia da tela e o jogador o perderia.
    if (onde.x < 0.0f) onde.x = 0.0f;
    if (onde.y < 0.0f) onde.y = 0.0f;
    if (onde.x > largura - 1.0f) onde.x = largura - 1.0f;
    if (onde.y > altura - 1.0f) onde.y = altura - 1.0f;

    SetMousePosition((int)onde.x, (int)onde.y);
    usando_controle = true;
}

// Houve qualquer mexida no controle neste quadro?
static bool houve_mexida_no_controle(void)
{
    if (controle_ativo < 0) return false;

    if (GetGamepadButtonPressed() != GAMEPAD_BUTTON_UNKNOWN) return true;

    const int eixos[] = {GAMEPAD_AXIS_LEFT_X, GAMEPAD_AXIS_LEFT_Y,
                         GAMEPAD_AXIS_RIGHT_X, GAMEPAD_AXIS_RIGHT_Y};

    for (int i = 0; i < (int)(sizeof(eixos) / sizeof(eixos[0])); i++)
    {
        if (fabsf(GetGamepadAxisMovement(controle_ativo, eixos[i])) > ZONA_MORTA) return true;
    }

    return false;
}

void controle_atualizar(void)
{
    // Procura o primeiro controle conectado a cada quadro, para o jogo aceitar um
    // controle ligado no meio da partida, que é o caso normal no Bluetooth.
    controle_ativo = -1;

    for (int i = 0; i < 4; i++)
    {
        if (IsGamepadAvailable(i))
        {
            controle_ativo = i;
            break;
        }
    }

    float passo = GetFrameTime();

    // Num quadro muito longo (a janela ficou sem foco, por exemplo) o passo vem
    // grande e faria o cursor dar um salto. Limitar evita isso.
    if (passo > 0.1f) passo = 0.1f;

    atualizar_repeticao(passo);
    mover_cursor_virtual(passo);

    if (IsKeyPressed(KEY_F3)) mostrar_diagnostico = !mostrar_diagnostico;

    if (houve_mexida_no_controle()) usando_controle = true;

    if (GetKeyPressed() != 0 || GetMouseDelta().x != 0.0f || GetMouseDelta().y != 0.0f ||
        IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
    {
        usando_controle = false;
    }
}

bool controle_conectado(void)
{
    return controle_ativo >= 0;
}

const char *controle_nome(void)
{
    if (controle_ativo < 0) return "";

    const char *nome = GetGamepadName(controle_ativo);

    return (nome != NULL) ? nome : "";
}

bool acao_pressionada(AcaoDoJogo acao)
{
    if (acao < 0 || acao >= ACAO_TOTAL) return false;

    if (acao_no_teclado_pressionada(acao)) return true;

    if (controle_ativo < 0) return false;

    // As direções repetem enquanto seguradas; os botões valem uma vez por toque.
    if (acao == ACAO_CIMA || acao == ACAO_BAIXO || acao == ACAO_ESQUERDA || acao == ACAO_DIREITA)
    {
        return repetiu_agora[acao];
    }

    return IsGamepadButtonPressed(controle_ativo, botao_da_acao(acao));
}

bool acao_segurada(AcaoDoJogo acao)
{
    if (acao < 0 || acao >= ACAO_TOTAL) return false;

    return acao_no_teclado_segurada(acao) || acao_no_controle_segurada(acao);
}

float controle_eixo_horizontal(void)
{
    if (controle_ativo < 0) return 0.0f;

    return com_zona_morta(GetGamepadAxisMovement(controle_ativo, GAMEPAD_AXIS_LEFT_X), ZONA_MORTA);
}

float controle_eixo_vertical(void)
{
    if (controle_ativo < 0) return 0.0f;

    return com_zona_morta(GetGamepadAxisMovement(controle_ativo, GAMEPAD_AXIS_LEFT_Y), ZONA_MORTA);
}

bool controle_clique_pressionado(void)
{
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) return true;

    return controle_ativo >= 0 &&
           IsGamepadButtonPressed(controle_ativo, GAMEPAD_BUTTON_RIGHT_FACE_DOWN);
}

bool controle_clique_segurado(void)
{
    if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) return true;

    return controle_ativo >= 0 &&
           IsGamepadButtonDown(controle_ativo, GAMEPAD_BUTTON_RIGHT_FACE_DOWN);
}

bool controle_em_uso(void)
{
    return controle_ativo >= 0 && usando_controle;
}

void controle_vibrar(float forca, float segundos)
{
    if (controle_ativo < 0) return;

    if (forca < 0.0f) forca = 0.0f;
    if (forca > 1.0f) forca = 1.0f;

    SetGamepadVibration(controle_ativo, forca, forca, segundos);
}

// Nome curto de cada botao do raylib, na ordem do enum GamepadButton, com o
// simbolo do PlayStation ao lado quando ele ajuda a reconhecer o botao.
static const char *nome_do_botao(int botao)
{
    switch (botao)
    {
    case GAMEPAD_BUTTON_LEFT_FACE_UP:     return "direcional cima";
    case GAMEPAD_BUTTON_LEFT_FACE_RIGHT:  return "direcional direita";
    case GAMEPAD_BUTTON_LEFT_FACE_DOWN:   return "direcional baixo";
    case GAMEPAD_BUTTON_LEFT_FACE_LEFT:   return "direcional esquerda";
    case GAMEPAD_BUTTON_RIGHT_FACE_UP:    return "triangulo";
    case GAMEPAD_BUTTON_RIGHT_FACE_RIGHT: return "circulo";
    case GAMEPAD_BUTTON_RIGHT_FACE_DOWN:  return "X";
    case GAMEPAD_BUTTON_RIGHT_FACE_LEFT:  return "quadrado";
    case GAMEPAD_BUTTON_LEFT_TRIGGER_1:   return "L1";
    case GAMEPAD_BUTTON_LEFT_TRIGGER_2:   return "L2";
    case GAMEPAD_BUTTON_RIGHT_TRIGGER_1:  return "R1";
    case GAMEPAD_BUTTON_RIGHT_TRIGGER_2:  return "R2";
    case GAMEPAD_BUTTON_MIDDLE_LEFT:      return "Create";
    case GAMEPAD_BUTTON_MIDDLE:           return "PS";
    case GAMEPAD_BUTTON_MIDDLE_RIGHT:     return "Options";
    case GAMEPAD_BUTTON_LEFT_THUMB:       return "L3";
    case GAMEPAD_BUTTON_RIGHT_THUMB:      return "R3";
    default:                              return "?";
    }
}

void controle_desenhar_diagnostico(void)
{
    if (!mostrar_diagnostico) return;

    const int margem = 16;
    const int linha = 20;
    int y = margem;

    DrawRectangle(margem, margem, 420, 440, Fade(BLACK, 0.82f));
    DrawRectangleLines(margem, margem, 420, 440, LIME);
    y += 10;

    DrawText("DIAGNOSTICO DO CONTROLE (F2)", margem + 12, y, 18, LIME);
    y += linha + 6;

    if (controle_ativo < 0)
    {
        DrawText("Nenhum controle conectado.", margem + 12, y, 16, RAYWHITE);
        y += linha;
        DrawText("No Bluetooth: segure PS + Create ate", margem + 12, y, 16, GRAY);
        y += linha;
        DrawText("a barra piscar, e pareie pelo Windows.", margem + 12, y, 16, GRAY);
        return;
    }

    DrawText(TextFormat("indice: %d", controle_ativo), margem + 12, y, 16, RAYWHITE);
    y += linha;
    DrawText(TextFormat("nome: %s", controle_nome()), margem + 12, y, 16, RAYWHITE);
    y += linha;
    DrawText(TextFormat("eixos: %d", GetGamepadAxisCount(controle_ativo)), margem + 12, y, 16, RAYWHITE);
    y += linha + 6;

    DrawText(TextFormat("analogico esq: %+.2f  %+.2f",
                        GetGamepadAxisMovement(controle_ativo, GAMEPAD_AXIS_LEFT_X),
                        GetGamepadAxisMovement(controle_ativo, GAMEPAD_AXIS_LEFT_Y)),
             margem + 12, y, 16, SKYBLUE);
    y += linha;
    DrawText(TextFormat("analogico dir: %+.2f  %+.2f",
                        GetGamepadAxisMovement(controle_ativo, GAMEPAD_AXIS_RIGHT_X),
                        GetGamepadAxisMovement(controle_ativo, GAMEPAD_AXIS_RIGHT_Y)),
             margem + 12, y, 16, SKYBLUE);
    y += linha + 6;

    DrawText("botoes (acende o que estiver apertado):", margem + 12, y, 16, GRAY);
    y += linha;

    for (int botao = GAMEPAD_BUTTON_LEFT_FACE_UP; botao <= GAMEPAD_BUTTON_RIGHT_THUMB; botao++)
    {
        bool apertado = IsGamepadButtonDown(controle_ativo, botao);

        DrawText(TextFormat("%2d  %-20s %s", botao, nome_do_botao(botao), apertado ? "APERTADO" : ""),
                 margem + 12, y, 15, apertado ? LIME : DARKGRAY);
        y += 17;
    }
}
