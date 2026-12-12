#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "raylib.h"

#include "controle.h"
#include "notice.h"

// Quantos slots de controle o jogo inspeciona. Com Steam Input ou Bluetooth no Windows,
// o mesmo controle físico (PS4/PS5) pode aparecer em mais de um slot (HID + XInput).
#define MAX_CONTROLES 4

// Abaixo disso o analógico conta como parado. O DualSense raramente devolve zero
// exato, e sem esta folga o personagem andaria sozinho com o controle na mesa.
#define ZONA_MORTA 0.28f

// Quanto o analógico esquerdo precisa inclinar para valer como seta direcional nos menus.
#define LIMIAR_DIRECIONAL 0.40f

// Repetição das direções enquanto seguradas, como uma tecla presa.
#define ESPERA_ATE_REPETIR 0.42f
#define INTERVALO_DA_REPETICAO 0.12f

// O mesmo toque chega por dois slots (Steam Input) com alguns milissegundos de diferença:
// dentro desta folga o segundo conta como eco do primeiro, e não como outro toque.
#define FOLGA_DO_ECO 0.06f

// Velocidade do cursor virtual, em pixels por segundo com o analógico no limite.
#define VELOCIDADE_DO_CURSOR 900.0f

// Quanto o analógico direito precisa sair do centro para mexer o cursor.
#define ZONA_MORTA_DO_CURSOR 0.20f

static int controle_ativo = -1;              // Índice do controle principal, ou -1 sem nenhum
static bool usando_controle = false;         // O jogador mexeu no controle por último?
static bool mostrar_diagnostico = false;     // F3 liga e desliga a tela de diagnóstico
static float tempo_segurando[MAX_CONTROLES][ACAO_TOTAL];   // Há quanto tempo cada ação está presa em cada controle
static bool acionou_no_slot[MAX_CONTROLES][ACAO_TOTAL];    // A ação disparou por este controle neste quadro?
static bool acionou_agora[ACAO_TOTAL];       // A ação disparou por algum controle neste quadro?
static bool clique_no_controle_antes = false;
static bool clique_no_controle_agora = false;
static bool aba_no_controle_antes = false;
static bool aba_no_controle_agora = false;
static bool cursor_virtual_mexeu = false;
static bool cursor_virtual_ativo = false;

// Jogadores e seus controles. A vaga é do jogador, não do slot: o slot muda quando o
// controle cai e volta, e a vaga continua com quem a tinha.
static int slot_do_jogador[CONTROLE_JOGADORES] = {-1, -1};
static bool jogador_sem_conexao[CONTROLE_JOGADORES];   // Caiu e ainda não voltou
static bool jogador_caiu_agora[CONTROLE_JOGADORES];    // Caiu neste quadro (a partida pausa)
static bool slot_conectado_antes[MAX_CONTROLES];
static long quadro_da_conexao[MAX_CONTROLES];          // Quadro em que cada slot apareceu
static bool botao_antes[MAX_CONTROLES][GAMEPAD_BUTTON_RIGHT_THUMB + 1];
static long quadro_atual = 0;

// Protótipos do que só esta tradução usa.
static int botao_da_acao(AcaoDoJogo acao);
static bool eh_acao_direcional(AcaoDoJogo acao);
static bool acao_no_teclado_pressionada(AcaoDoJogo acao);
static bool acao_no_teclado_segurada(AcaoDoJogo acao);
static bool acao_no_controle_indice_segurada(int indice, AcaoDoJogo acao);
static bool acao_no_controle_segurada(AcaoDoJogo acao);
static bool algum_controle_aperta_botao(int botao);
static float com_zona_morta(float valor, float zona);
static void selecionar_controle_ativo(void);
static void atualizar_acoes_do_controle(float passo);
static void mover_cursor_virtual(float passo);
static bool houve_mexida_no_controle_indice(int indice);
static bool houve_tecla_de_jogo(void);
static void atualizar_jogadores(void);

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

static bool eh_acao_direcional(AcaoDoJogo acao)
{
    return acao == ACAO_CIMA || acao == ACAO_BAIXO || acao == ACAO_ESQUERDA || acao == ACAO_DIREITA;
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

// Em um slot específico, uma direção conta como segurada tanto pelo direcional quanto
// pelo analógico esquerdo, para o jogador escolher o que preferir.
static bool acao_no_controle_indice_segurada(int indice, AcaoDoJogo acao)
{
    if (!IsGamepadAvailable(indice)) return false;

    if (IsGamepadButtonDown(indice, botao_da_acao(acao))) return true;

    switch (acao)
    {
    case ACAO_CIMA:     return GetGamepadAxisMovement(indice, GAMEPAD_AXIS_LEFT_Y) < -LIMIAR_DIRECIONAL;
    case ACAO_BAIXO:    return GetGamepadAxisMovement(indice, GAMEPAD_AXIS_LEFT_Y) > LIMIAR_DIRECIONAL;
    case ACAO_ESQUERDA: return GetGamepadAxisMovement(indice, GAMEPAD_AXIS_LEFT_X) < -LIMIAR_DIRECIONAL;
    case ACAO_DIREITA:  return GetGamepadAxisMovement(indice, GAMEPAD_AXIS_LEFT_X) > LIMIAR_DIRECIONAL;
    default:            return false;
    }
}

// Consulta todos os controles conectados: quando o Steam Input ou um driver virtual expõe
// mais de um slot (um silencioso e outro ativo, ou espelhados), a ação responde de primeira
// sem disparar duas vezes.
static bool acao_no_controle_segurada(AcaoDoJogo acao)
{
    for (int i = 0; i < MAX_CONTROLES; i++)
    {
        if (acao_no_controle_indice_segurada(i, acao)) return true;
    }

    return false;
}

static bool algum_controle_aperta_botao(int botao)
{
    for (int i = 0; i < MAX_CONTROLES; i++)
    {
        if (IsGamepadAvailable(i) && IsGamepadButtonDown(i, botao)) return true;
    }

    return false;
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

// Mantém o slot atual se ele continuar disponível e passa para outro slot assim que o
// jogador mexer nele (caso comum quando o slot 0 é um dispositivo virtual parado).
static void selecionar_controle_ativo(void)
{
    if (controle_ativo >= 0 && !IsGamepadAvailable(controle_ativo))
    {
        controle_ativo = -1;
    }

    if (controle_ativo < 0)
    {
        for (int i = 0; i < MAX_CONTROLES; i++)
        {
            if (IsGamepadAvailable(i))
            {
                controle_ativo = i;
                break;
            }
        }
    }

    if (controle_ativo >= 0 && !houve_mexida_no_controle_indice(controle_ativo))
    {
        for (int i = 0; i < MAX_CONTROLES; i++)
        {
            if (i != controle_ativo && IsGamepadAvailable(i) && houve_mexida_no_controle_indice(i))
            {
                controle_ativo = i;
                break;
            }
        }
    }
}

// Detecta o toque inicial de cada ação em cada controle e repete as quatro direções enquanto seguradas.
// A conta é por controle: com dois jogadores, um segurando o analógico não pode engolir o toque do outro.
static void atualizar_acoes_do_controle(float passo)
{
    for (int acao = 0; acao < ACAO_TOTAL; acao++)
    {
        int mais_antigo = -1;

        acionou_agora[acao] = false;

        for (int i = 0; i < MAX_CONTROLES; i++)
        {
            float antes = tempo_segurando[i][acao];

            acionou_no_slot[i][acao] = false;

            if (!acao_no_controle_indice_segurada(i, (AcaoDoJogo)acao))
            {
                tempo_segurando[i][acao] = 0.0f;
                continue;
            }

            tempo_segurando[i][acao] += passo;

            if (antes == 0.0f)
            {
                acionou_no_slot[i][acao] = true; // O primeiro toque vale na hora
                continue;
            }

            if (!eh_acao_direcional((AcaoDoJogo)acao) || antes < ESPERA_ATE_REPETIR) continue;

            // Passou da espera: repete a cada intervalo. A conta com fmodf evita perder
            // uma repetição quando o quadro demora mais que o intervalo.
            if (fmodf(antes - ESPERA_ATE_REPETIR, INTERVALO_DA_REPETICAO) + passo >= INTERVALO_DA_REPETICAO)
            {
                acionou_no_slot[i][acao] = true;
            }
        }

        // Quem está segurando há mais tempo é quem repete; os outros só contam no primeiro toque
        for (int i = 0; i < MAX_CONTROLES; i++)
        {
            if (tempo_segurando[i][acao] > 0.0f && (mais_antigo < 0 || tempo_segurando[i][acao] > tempo_segurando[mais_antigo][acao])) mais_antigo = i;
        }

        for (int i = 0; i < MAX_CONTROLES; i++)
        {
            bool eco = false;

            if (!acionou_no_slot[i][acao]) continue;

            if (i != mais_antigo)
            {
                if (tempo_segurando[i][acao] > passo) continue;   // Repetição de quem não é o mais antigo

                for (int outro = 0; outro < MAX_CONTROLES; outro++)
                {
                    if (outro != i && tempo_segurando[outro][acao] > 0.0f && tempo_segurando[outro][acao] - passo < FOLGA_DO_ECO) eco = true;
                }
            }

            if (!eco) acionou_agora[acao] = true;
        }
    }
}

// O analógico direito mexe o cursor do sistema, e com isso toda tela que já
// funcionava no mouse passa a funcionar no controle.
static void mover_cursor_virtual(float passo)
{
    float maior_x = 0.0f;
    float maior_y = 0.0f;

    cursor_virtual_mexeu = false;

    for (int i = 0; i < MAX_CONTROLES; i++)
    {
        if (!IsGamepadAvailable(i)) continue;

        float x = com_zona_morta(GetGamepadAxisMovement(i, GAMEPAD_AXIS_RIGHT_X), ZONA_MORTA_DO_CURSOR);
        float y = com_zona_morta(GetGamepadAxisMovement(i, GAMEPAD_AXIS_RIGHT_Y), ZONA_MORTA_DO_CURSOR);

        if (fabsf(x) > fabsf(maior_x)) maior_x = x;
        if (fabsf(y) > fabsf(maior_y)) maior_y = y;
    }

    if (maior_x == 0.0f && maior_y == 0.0f) return;

    Vector2 onde = GetMousePosition();
    float largura = (float)GetScreenWidth();
    float altura = (float)GetScreenHeight();

    onde.x += maior_x * VELOCIDADE_DO_CURSOR * passo;
    onde.y += maior_y * VELOCIDADE_DO_CURSOR * passo;

    // Preso à janela: sem isto o cursor sairia da tela e o jogador o perderia.
    if (onde.x < 0.0f) onde.x = 0.0f;
    if (onde.y < 0.0f) onde.y = 0.0f;
    if (onde.x > largura - 1.0f) onde.x = largura - 1.0f;
    if (onde.y > altura - 1.0f) onde.y = altura - 1.0f;

    SetMousePosition((int)onde.x, (int)onde.y);
    cursor_virtual_mexeu = true;
    cursor_virtual_ativo = true;
    usando_controle = true;
}

// Houve qualquer mexida num slot específico de controle neste quadro?
static bool houve_mexida_no_controle_indice(int indice)
{
    if (!IsGamepadAvailable(indice)) return false;

    for (int botao = GAMEPAD_BUTTON_LEFT_FACE_UP; botao <= GAMEPAD_BUTTON_RIGHT_THUMB; botao++)
    {
        if (IsGamepadButtonDown(indice, botao)) return true;
    }

    const int eixos[] = {GAMEPAD_AXIS_LEFT_X, GAMEPAD_AXIS_LEFT_Y,
                         GAMEPAD_AXIS_RIGHT_X, GAMEPAD_AXIS_RIGHT_Y};

    for (int i = 0; i < (int)(sizeof(eixos) / sizeof(eixos[0])); i++)
    {
        if (fabsf(GetGamepadAxisMovement(indice, eixos[i])) > ZONA_MORTA) return true;
    }

    return false;
}

// Confere as teclas do jogo sem consumir a fila de GetKeyPressed() (usada pela abertura).
static bool houve_tecla_de_jogo(void)
{
    for (int acao = 0; acao < ACAO_TOTAL; acao++)
    {
        if (acao_no_teclado_segurada((AcaoDoJogo)acao)) return true;
    }

    return false;
}

// -----------------------------------------------------------------------------
// Jogadores
// -----------------------------------------------------------------------------

static int jogador_do_slot(int slot)
{
    for (int j = 0; j < CONTROLE_JOGADORES; j++)
    {
        if (slot_do_jogador[j] == slot) return j;
    }

    return -1;
}

// Quem recebe o próximo controle: primeiro quem perdeu o seu, depois a primeira vaga livre.
static int proximo_jogador_sem_controle(void)
{
    for (int j = 0; j < CONTROLE_JOGADORES; j++)
    {
        if (jogador_sem_conexao[j]) return j;
    }

    for (int j = 0; j < CONTROLE_JOGADORES; j++)
    {
        if (slot_do_jogador[j] < 0) return j;
    }

    return -1;
}

static bool algum_jogador_tem_controle(void)
{
    for (int j = 0; j < CONTROLE_JOGADORES; j++)
    {
        if (slot_do_jogador[j] >= 0) return true;
    }

    return false;
}

// Um slot que surgiu no mesmo quadro de um controle já dono de vaga pode ser ele mesmo,
// repetido pelo Steam Input ou pelo Bluetooth. Esse só entra apertando um botão.
static bool surgiu_junto_de_outro_jogador(int slot)
{
    for (int j = 0; j < CONTROLE_JOGADORES; j++)
    {
        int outro = slot_do_jogador[j];

        if (outro >= 0 && outro != slot && quadro_da_conexao[outro] == quadro_da_conexao[slot]) return true;
    }

    return false;
}

// Um botão foi apertado agora neste slot e em nenhum controle de jogador ao mesmo tempo.
// Um slot repetido aperta sempre junto com o original, então nunca passa aqui.
static bool apertou_sozinho(int slot)
{
    for (int botao = GAMEPAD_BUTTON_LEFT_FACE_UP; botao <= GAMEPAD_BUTTON_RIGHT_THUMB; botao++)
    {
        if (!IsGamepadButtonDown(slot, botao) || botao_antes[slot][botao]) continue;

        bool espelhado = false;

        for (int j = 0; j < CONTROLE_JOGADORES; j++)
        {
            int outro = slot_do_jogador[j];

            if (outro >= 0 && outro != slot && IsGamepadButtonDown(outro, botao)) espelhado = true;
        }

        if (!espelhado) return true;
    }

    return false;
}

// Junta os avisos do quadro numa frase só: o aviso na tela mostra um por vez.
static void juntar_aviso(char *aviso, size_t tamanho, const char *frase)
{
    size_t usado = strlen(aviso);

    if (usado >= tamanho - 1) return;
    snprintf(aviso + usado, tamanho - usado, "%s%s", usado > 0 ? " " : "", frase);
}

static void atualizar_jogadores(void)
{
    char aviso[200] = "";
    bool aviso_de_queda = false;
    char frase[96];

    quadro_atual++;

    for (int j = 0; j < CONTROLE_JOGADORES; j++) jogador_caiu_agora[j] = false;

    // Quem conectou e quem caiu desde o quadro anterior
    for (int s = 0; s < MAX_CONTROLES; s++)
    {
        bool agora = IsGamepadAvailable(s);

        if (agora && !slot_conectado_antes[s])
        {
            quadro_da_conexao[s] = quadro_atual;
            memset(botao_antes[s], 0, sizeof(botao_antes[s]));
        }

        if (!agora && slot_conectado_antes[s])
        {
            int j = jogador_do_slot(s);

            if (j >= 0)
            {
                slot_do_jogador[j] = -1;
                jogador_sem_conexao[j] = true;
                jogador_caiu_agora[j] = true;
                aviso_de_queda = true;
                snprintf(frase, sizeof(frase), "Controle do Jogador %d desconectado.", j + 1);
                juntar_aviso(aviso, sizeof(aviso), frase);
            }
        }

        slot_conectado_antes[s] = agora;
    }

    // Controles livres entram nas vagas
    for (int s = 0; s < MAX_CONTROLES; s++)
    {
        if (!IsGamepadAvailable(s) || jogador_do_slot(s) >= 0) continue;

        int j = proximo_jogador_sem_controle();
        bool novo = quadro_da_conexao[s] == quadro_atual;
        bool entra = false;

        if (j < 0) break;

        if (novo)
        {
            // O primeiro controle é do Jogador 1; quem perdeu o seu recebe o que chegar;
            // um controle ligado depois dos outros entra direto
            entra = !algum_jogador_tem_controle() || jogador_sem_conexao[j] || !surgiu_junto_de_outro_jogador(s);
        }

        if (!entra) entra = apertou_sozinho(s);

        if (entra)
        {
            bool voltou = jogador_sem_conexao[j];

            slot_do_jogador[j] = s;
            jogador_sem_conexao[j] = false;
            snprintf(frase, sizeof(frase), voltou ? "Controle do Jogador %d reconectado." : "Controle do Jogador %d conectado.", j + 1);
            juntar_aviso(aviso, sizeof(aviso), frase);
        }
        else if (novo)
        {
            snprintf(frase, sizeof(frase), "Outro controle encontrado: aperte um botão nele para entrar como Jogador %d.", j + 1);
            juntar_aviso(aviso, sizeof(aviso), frase);
        }
    }

    for (int s = 0; s < MAX_CONTROLES; s++)
    {
        for (int botao = GAMEPAD_BUTTON_LEFT_FACE_UP; botao <= GAMEPAD_BUTTON_RIGHT_THUMB; botao++)
        {
            botao_antes[s][botao] = IsGamepadAvailable(s) && IsGamepadButtonDown(s, botao);
        }
    }

    // Queda em vermelho, para ninguém confundir com um aviso comum
    if (aviso[0] != '\0') notice_show(aviso, aviso_de_queda ? NOTICE_ERROR : NOTICE_SUCCESS);
}

int controle_do_jogador(int jogador)
{
    if (jogador < 0 || jogador >= CONTROLE_JOGADORES) return -1;

    return slot_do_jogador[jogador];
}

bool controle_jogador_conectado(int jogador)
{
    int slot = controle_do_jogador(jogador);

    return slot >= 0 && IsGamepadAvailable(slot);
}

bool controle_jogador_sem_conexao(int jogador)
{
    return jogador >= 0 && jogador < CONTROLE_JOGADORES && jogador_sem_conexao[jogador];
}

bool controle_jogador_caiu_agora(int jogador)
{
    return jogador >= 0 && jogador < CONTROLE_JOGADORES && jogador_caiu_agora[jogador];
}

void controle_reiniciar_jogadores(void)
{
    for (int j = 0; j < CONTROLE_JOGADORES; j++)
    {
        slot_do_jogador[j] = -1;
        jogador_sem_conexao[j] = false;
        jogador_caiu_agora[j] = false;
    }

    memset(slot_conectado_antes, 0, sizeof(slot_conectado_antes));
    memset(quadro_da_conexao, 0, sizeof(quadro_da_conexao));
    memset(botao_antes, 0, sizeof(botao_antes));
    quadro_atual = 0;
}

void controle_atualizar(void)
{
    atualizar_jogadores();
    selecionar_controle_ativo();

    float passo = GetFrameTime();

    // Num quadro muito longo (a janela ficou sem foco, por exemplo) o passo vem
    // grande e faria o cursor dar um salto. Limitar evita isso.
    if (passo > 0.1f) passo = 0.1f;

    atualizar_acoes_do_controle(passo);

    clique_no_controle_antes = clique_no_controle_agora;
    clique_no_controle_agora = algum_controle_aperta_botao(GAMEPAD_BUTTON_RIGHT_FACE_DOWN);

    aba_no_controle_antes = aba_no_controle_agora;
    aba_no_controle_agora = algum_controle_aperta_botao(GAMEPAD_BUTTON_LEFT_TRIGGER_1) ||
                            algum_controle_aperta_botao(GAMEPAD_BUTTON_RIGHT_TRIGGER_1);

    // Navegar por foco (direcionais ou analógico esquerdo) desativa o apontamento por cursor virtual,
    // para que um cursor estacionado sobre outra opção não roube a confirmação com X.
    if (acionou_agora[ACAO_CIMA] || acionou_agora[ACAO_BAIXO] ||
        acionou_agora[ACAO_ESQUERDA] || acionou_agora[ACAO_DIREITA])
    {
        cursor_virtual_ativo = false;
    }

    mover_cursor_virtual(passo);

    if (IsKeyPressed(KEY_F3)) mostrar_diagnostico = !mostrar_diagnostico;

    if (controle_ativo >= 0 && houve_mexida_no_controle_indice(controle_ativo)) usando_controle = true;

    if (houve_tecla_de_jogo() || GetMouseDelta().x != 0.0f || GetMouseDelta().y != 0.0f ||
        IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
    {
        usando_controle = false;
        cursor_virtual_ativo = false;
    }
}

bool controle_conectado(void)
{
    return controle_ativo >= 0;
}

int controle_indice(void)
{
    return controle_ativo;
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

    return controle_acao_pressionada(acao);
}

bool controle_acao_pressionada(AcaoDoJogo acao)
{
    if (acao < 0 || acao >= ACAO_TOTAL) return false;

    return controle_ativo >= 0 && acionou_agora[acao];
}

void controle_pausar_repeticao(void)
{
    for (int acao = 0; acao < ACAO_TOTAL; acao++)
    {
        if (!eh_acao_direcional((AcaoDoJogo)acao)) continue;

        for (int i = 0; i < MAX_CONTROLES; i++)
        {
            if (tempo_segurando[i][acao] <= 0.0f) continue;
            tempo_segurando[i][acao] = 0.001f;
            acionou_no_slot[i][acao] = false;
        }

        acionou_agora[acao] = false;
    }
}

bool acao_do_jogador_pressionada(int jogador, AcaoDoJogo acao)
{
    int slot = controle_do_jogador(jogador);

    if (slot < 0) return acao_pressionada(acao);
    if (acao < 0 || acao >= ACAO_TOTAL) return false;

    return acao_no_teclado_pressionada(acao) || acionou_no_slot[slot][acao];
}

// Uma tecla só é trocada quando é a palavra inteira: "ESC" sim, "ESCOLHER" não
static bool letra(char c)
{
    return isalnum((unsigned char)c) || (unsigned char)c >= 0x80;
}

const char *controle_dica(const char *texto)
{
    // Da frase mais longa para a mais curta: a primeira que serve é a que vale
    static const char *const trocas[][2] = {
        {"ESC, ENTER ou ESPAÇO", "CÍRCULO ou X"}, {"ESPAÇO ou clique", "X"}, {"ENTER ou ESPAÇO", "X"},
        {"SETAS ou W S", "DIRECIONAL"}, {"Setas ou A/D", "Direcional e analógico"}, {"Setas ou 1, 2, 3", "Direcional"},
        {"WASD ou setas", "analógico esquerdo"}, {"ESC ou P", "CÍRCULO ou OPTIONS"},
        {"F11: tela cheia    ", ""}, {"DEL: apagar    ", ""}, {"DIGITE: buscar    ", ""}, {"Q / E", "L1 / R1"},
        {"SETAS", "DIRECIONAL"}, {"Setas", "Direcional"}, {"ENTER", "X"}, {"Enter", "X"},
        {"ESC", "CÍRCULO"}, {"Esc", "Círculo"}, {"TAB", "L1/R1"}};
    static char saidas[4][256];
    static int vez = 0;
    char *saida;
    size_t n = 0;

    if (texto == NULL || !controle_em_uso()) return texto;

    vez = (vez + 1) % 4;
    saida = saidas[vez];

    for (size_t i = 0; texto[i] != '\0' && n + 1 < sizeof(saidas[0]);)
    {
        const char *novo = NULL;
        size_t tamanho = 0;

        for (int k = 0; k < (int)(sizeof(trocas) / sizeof(trocas[0])) && novo == NULL; k++)
        {
            tamanho = strlen(trocas[k][0]);
            if (strncmp(texto + i, trocas[k][0], tamanho) != 0) continue;
            if (i > 0 && letra(texto[i - 1])) continue;
            if (trocas[k][0][tamanho - 1] != ' ' && letra(texto[i + tamanho])) continue;
            novo = trocas[k][1];
        }

        if (novo == NULL) saida[n++] = texto[i++];
        else
        {
            size_t cabe = sizeof(saidas[0]) - 1 - n, novo_tamanho = strlen(novo);

            if (novo_tamanho > cabe) break;
            memcpy(saida + n, novo, novo_tamanho);
            n += novo_tamanho;
            i += tamanho;
        }
    }

    saida[n] = '\0';
    return saida;
}

bool acao_segurada(AcaoDoJogo acao)
{
    if (acao < 0 || acao >= ACAO_TOTAL) return false;

    return acao_no_teclado_segurada(acao) || acao_no_controle_segurada(acao);
}

float controle_eixo_horizontal(void)
{
    float maior = 0.0f;

    for (int i = 0; i < MAX_CONTROLES; i++)
    {
        if (!IsGamepadAvailable(i)) continue;

        float x = com_zona_morta(GetGamepadAxisMovement(i, GAMEPAD_AXIS_LEFT_X), ZONA_MORTA);
        if (fabsf(x) > fabsf(maior)) maior = x;
    }

    return maior;
}

float controle_eixo_vertical(void)
{
    float maior = 0.0f;

    for (int i = 0; i < MAX_CONTROLES; i++)
    {
        if (!IsGamepadAvailable(i)) continue;

        float y = com_zona_morta(GetGamepadAxisMovement(i, GAMEPAD_AXIS_LEFT_Y), ZONA_MORTA);
        if (fabsf(y) > fabsf(maior)) maior = y;
    }

    return maior;
}

bool controle_clique_pressionado(void)
{
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) return true;

    return controle_ativo >= 0 && clique_no_controle_agora && !clique_no_controle_antes;
}

bool controle_clique_segurado(void)
{
    if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) return true;

    return controle_ativo >= 0 && clique_no_controle_agora;
}

bool controle_clique_solto(void)
{
    if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) return true;

    return controle_ativo >= 0 && !clique_no_controle_agora && clique_no_controle_antes;
}

bool controle_cursor_mexeu(void)
{
    return cursor_virtual_mexeu;
}

bool controle_cursor_ativo(void)
{
    return controle_ativo >= 0 && cursor_virtual_ativo;
}

bool controle_trocar_aba_pressionado(void)
{
    return controle_ativo >= 0 && aba_no_controle_agora && !aba_no_controle_antes;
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

    DrawText("DIAGNOSTICO DO CONTROLE (F3)", margem + 12, y, 18, LIME);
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
