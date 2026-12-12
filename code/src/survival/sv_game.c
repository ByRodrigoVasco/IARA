#include <math.h>
#include <stdio.h>
#include <string.h>
#include "raymath.h"
#include "characters.h"
#include "sv_game.h"
#include "sv_meta.h"
#include "sv_audio.h"
#include "sv_map.h"
#include "sv_nav.h"
#include "sv_duo.h"
#include "sv_ajustes.h"
#include "sv_medicao.h"

SvRun sv_run;
int sv_time_scale = 1;

static bool finished_flag = false;

// -----------------------------------------------------------------------------
// Dados
// -----------------------------------------------------------------------------

typedef struct
{
    float hp, speed, damage;
    float xp;              // XP do inimigo, proporcional à dificuldade dele; o chip solto vale o dobro
    float radius;
} EnemyStats;

static const EnemyStats enemy_stats[EN_COUNT] = {
    [EN_CHAMADO]      = {7.0f, SV_CHAMADO_SPEED, 4.0f, 0.75f, 9.0f},
    [EN_NOTIFICACAO]  = {10.0f, SV_NOTIFICACAO_SPEED, SV_NOTIFICACAO_DAMAGE, 1.5f, 9.0f},   // Passo 34: 68 -> 56 px/s e 5 -> 4 de dano
    [EN_ESVAZIADO]    = {SV_ESVAZIADO_BASE_HP, 36.0f, 8.0f, 2.75f, 11.0f},
    [EN_DADO]         = {20.0f, SV_DADO_SPEED, 10.0f, 2.75f, 12.0f},
    [EN_ALUCINACAO]   = {16.0f, 62.0f, 7.0f, 1.75f, 10.0f},
    [EN_AUTORESPOSTA] = {24.0f, 55.0f, 8.0f, 2.5f, 11.0f},
    [EN_CRACHA]       = {28.0f, SV_CRACHA_SPEED, SV_CRACHA_DAMAGE, 4.25f, 10.0f},   // Passo 35: 78 -> 70 px/s e 11 -> 9 de dano
    [EN_AFOGADO]      = {50.0f, 50.0f, 12.0f, 6.0f, 11.0f},
    [EN_AUDITOR]      = {260.0f, 60.0f, 18.0f, 40.0f, 13.0f},
    [EN_ECO]          = {90.0f, 60.0f, 14.0f, 13.0f, 11.0f},
    [EN_MINI]         = {8.0f, SV_MINI_SPEED, SV_MINI_DAMAGE, 0.5f, 7.0f},   // Passo 35: 92 -> 76 px/s (mais lento que o jogador, 86) e 4 -> 3 de dano
};

// Nível de força do inimigo (1 a 5): decide quem solta marmita e quem sempre solta o chip de XP
static const int enemy_levels[EN_COUNT] = {
    [EN_CHAMADO] = 1, [EN_MINI] = 1, [EN_NOTIFICACAO] = 2, [EN_ALUCINACAO] = 2,
    [EN_ESVAZIADO] = 3, [EN_DADO] = 3, [EN_AUTORESPOSTA] = 3, [EN_CRACHA] = 3,
    [EN_AFOGADO] = 4, [EN_ECO] = 5, [EN_AUDITOR] = 5};

int sv_enemy_level(int type)
{
    return type >= 0 && type < EN_COUNT ? enemy_levels[type] : 1;
}

static const SvSpriteId enemy_sprites[EN_COUNT] = {
    SPR_en_chamado, SPR_en_notificacao, SPR_en_esvaziado, SPR_en_dado, SPR_en_alucinacao,
    SPR_en_autoresposta, SPR_en_cracha, SPR_en_afogado, SPR_en_auditor, SPR_en_eco, SPR_en_autorespostaMini};

SvSpriteId sv_enemy_sprite(int type)
{
    return enemy_sprites[type];
}

// Aviso Prévio: o avião de papel persegue o alvo e fere menos quem só estiver no caminho
#define AVISO_SPEED 430.0f
#define AVISO_CURVA 7.0f        // Quanto o rumo se corrige por segundo
#define AVISO_RASPAO 0.5f       // Fração do dano em quem é atravessado antes do alvo

// Não Perturbe: quanto a aura empurra quem está dentro dela
#define NAOPERTURBE_PUSH 125.0f

// Prompt da IARA: alcance para escolher o alvo, tempo de digitação do comando e dano de quem está em volta do alvo
#define PROMPT_RANGE 340.0f
#define PROMPT_TYPING SV_PROMPT_TYPING
#define PROMPT_SPLASH 0.5f
// Mapa de Calor (Prof. Baudel): onde procurar aglomeração, de quanto em quanto tempo queima e o tempo de aparecer/sumir
#define CALOR_RANGE 300.0f
#define CALOR_TICK 0.5f
#define CALOR_FADE 0.35f
// Negação (Prof. Guilherme): quanto tempo o ¬ leva para cair
#define NEGACAO_DELAY 0.5f
#define PROMPT_TEXTS 8

// Deploy em Produção: alcance de mira
#define DEPLOY_RANGE 300.0f

// Vera Fischer: distância em que um inimigo dispara a onda sozinho
#define VERA_TRIGGER 44.0f

// Caneca Arremessada: alcance de mira e tempo entre o arremesso e o impacto
#define CANECA_RANGE 260.0f
#define CANECA_DELAY 0.5f

// Fluxo base: o enxame contínuo, só com os comuns do ato (Parte 2 do plano). Os inimigos que só aparecem em evento
// (Dado, Alucinação) e os especiais com teto (Afogado, Eco, Auditor) não entram aqui. "from" é o segundo do ato em que o
// tipo começa a nascer (o Esvaziado só fecha o ato I).
typedef struct { int type; int weight; float from; } SpawnWeight;

static const SpawnWeight act_spawns[SV_ACT_COUNT][8] = {
    {{EN_CHAMADO, 70, 0.0f}, {EN_ESVAZIADO, 10, 100.0f}, {-1, 0, 0.0f}},   // A Notificação estreia no ato II (passo 17)
    {{EN_CHAMADO, 20, 0.0f}, {EN_NOTIFICACAO, 22, 0.0f}, {EN_ESVAZIADO, 30, 0.0f}, {-1, 0, 0.0f}},   // Passo 34: o Chamado cai de 40 para 20; o espaço vai para a Notificação
    {{EN_NOTIFICACAO, 12, 0.0f}, {EN_ESVAZIADO, 25, 0.0f}, {EN_AUTORESPOSTA, 26, 0.0f}, {EN_CRACHA, 22, 0.0f}, {-1, 0, 0.0f}},   // Passo 35: Auto-resposta 30 -> 26, Crachá 25 -> 22
    {{EN_ESVAZIADO, 30, 0.0f}, {EN_AUTORESPOSTA, 26, 0.0f}, {EN_CRACHA, 24, 0.0f}, {-1, 0, 0.0f}},   // Passo 35: 35 e 35 -> 26 e 24
    {{EN_AUTORESPOSTA, 22, 0.0f}, {EN_CRACHA, 16, 0.0f}, {EN_ESVAZIADO, 30, 0.0f}, {-1, 0, 0.0f}},   // Passo 35: 35 e 35 -> 22 e 16
};

// Hora Extra (ciclo 2 em diante): mistura de todos os atos
static const SpawnWeight overtime_spawns[8] = {
    {EN_CHAMADO, 4, 0.0f}, {EN_NOTIFICACAO, 12, 0.0f}, {EN_ESVAZIADO, 27, 0.0f}, {EN_AUTORESPOSTA, 25, 0.0f}, {EN_CRACHA, 25, 0.0f}, {-1, 0, 0.0f}};

static const SpawnWeight *spawn_table(int act)
{
    return sv_act_cycle(act) > 1 ? overtime_spawns : act_spawns[sv_act_slot(act)];
}

int sv_spawn_weight(int act, int type, float seconds_in_act)
{
    const SpawnWeight *table = spawn_table(act);

    for (int i = 0; table[i].type >= 0; i++)
    {
        if (table[i].type == type) return seconds_in_act >= table[i].from ? table[i].weight : 0;
    }
    return 0;
}

static const char *weapon_names[W_COUNT] = {"Grampeador", "Aviso Prévio", "Caneca Arremessada", "Post-its Orbitais", "Não Perturbe", "Deploy em Produção", "Nota Fiscal", "Modus Ponens", "Tabela-Verdade", "Colega de Plantão", "Nova Conversa", "Prompt da IARA", "Vera Fischer", "Fibra Óptica", "Mapa de Calor", "Negação", "Recursão", "Elástico"};
static const char *weapon_descriptions[W_COUNT] = {
    "Tiros retos no inimigo mais próximo.",
    "Um avião de papel voa até o inimigo mais distante e carimba a demissão em área.",
    "Cai sobre os inimigos mais próximos e derrama café quente em área.",
    "Giram ao seu redor e protegem de perto.",
    "Aura de dano que afasta quem chega perto.",
    "Raios que caem sobre os inimigos mais próximos.",
    "Voa até o inimigo mais próximo, atravessa quem estiver no caminho e volta para a sua mão, ferindo na ida e na volta.",
    "Se acerta A, salta para B, e assim por diante.",
    "Grade no chão que fere quem pisa nas casas acesas.",
    "Colegas de plantão lutam ao seu lado, cada um com uma função: Segurança, Suporte de TI, Enfermeira do RH e Entregador.",
    "Empurra tudo e apaga tiros, com recarga longa.",
    "Digita um comando na janela de terminal da IARA sobre o inimigo mais forte e o executa: dano alto nele e metade em quem está em volta.",
    "Se um golpe te acerta (V), o dano é falso (F): ele é anulado e solta uma onda. Também dispara sozinha quando alguém chega perto.",
    "Feixe de luz muito forte em linha reta, que atravessa todos os inimigos no caminho.",
    "Como num teste de usabilidade: marca onde os inimigos mais se juntam com um mapa de calor que queima quem fica dentro.",
    "Um ¬ gigante cai sobre o maior grupo de inimigos: eles levam dano e ficam negados, andando para longe de você.",
    "Dispara um f() no inimigo mais próximo. Ao acertar, ele chama a si mesmo: divide-se em duas cópias menores que buscam outros inimigos, até chegar ao caso base.",
    "Atira um elástico no inimigo mais próximo, que ricocheteia para o vizinho mais próximo, de inimigo em inimigo."};
static const SvSpriteId weapon_icons[W_COUNT] = {SPR_ic_grampeador, SPR_ic_aviso, SPR_ic_caneca, SPR_ic_postits, SPR_ic_naoperturbe, SPR_ic_deploy, SPR_ic_nota, SPR_ic_modus, SPR_ic_tabela, SPR_ic_colega, SPR_ic_novaconversa, SPR_ic_prompt, SPR_ps_cracha, SPR_ic_fibra, SPR_ic_calor, SPR_ic_negacao, SPR_ic_recursao, SPR_ic_elastico};

static const char *passive_names[P_COUNT] = {"Café", "Manual", "Colinha", "Ergonomia", "Crachá", "Plano de Saúde", "Network", "Hora Extra", "Marmita Térmica", "Sorte de Principiante", "Espinhos Corporativos", "Foco", "Lanterna do Celular"};
static const char *passive_descriptions[P_COUNT] = {
    "Recarga mais rápida.", "Mais área nos poderes.", "Mais XP dos chips.", "Mais velocidade.",
    "Menos dano recebido.", "Mais vida máxima.", "Pega os itens de mais longe.", "Poderes duram mais.",
    "Recupera vida sozinho, aos poucos.", "Mais chance de Banco de Horas e marmita.", "Quem encosta em você leva dano.", "Mais dano em tudo.", "Ilumina mais longe no escuro."};
static const SvSpriteId passive_icons[P_COUNT] = {SPR_ps_cafe, SPR_ps_manual, SPR_ps_colinha, SPR_ps_ergonomia, SPR_ps_cracha, SPR_ps_saude, SPR_ps_network, SPR_ps_horaextra, SPR_it_marmita, SPR_it_moeda, SPR_ic_tarja, SPR_ic_prompt, SPR_ps_lanterna};

static const char *boss_names[BOSS_COUNT] = {"Impressora de Rescisões", "Modelo Enviesado", "Diego, o Crachá Ativo", "Renê, na cabeceira", "IARA, a Mãe-d'Água"};


// -----------------------------------------------------------------------------
// Poderes: cada nível muda atributos próprios (os valores abaixo são os do nível 1 a 10). O nível 10 tem os valores
// que o antigo nível 5 tinha; os degraus do caminho são mais finos (inteiros, como contagens, arredondados).
// -----------------------------------------------------------------------------

typedef struct
{
    float dmg[10], cd[10], n[10], area[10], extra[10];
} WeaponDef;

typedef struct
{
    const char *cd_name, *n_name, *area_name, *extra_name;
    bool extra_is_time, area_scaled, extra_scaled;
} WeaponInfo;

static const WeaponDef weapon_defs[W_COUNT] = {
    // Grampeador: recarga x0,8 (passo 29); a perfuração é linha própria: acerta 1 inimigo até o nível 4, 2 no 5 e 3 no 8 (atravessa = perfuração - 1)
    [W_GRAMPEADOR]   = {{10, 10.9f, 11.8f, 12.7f, 13.6f, 14.7f, 16, 17.3f, 18.7f, 20}, {0.56f, 0.536f, 0.504f, 0.48f, 0.456f, 0.424f, 0.4f, 0.384f, 0.376f, 0.36f}, {1, 1, 1, 2, 2, 2, 2, 3, 3, 3}, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, {1, 1, 1, 1, 2, 2, 2, 3, 3, 3}},
    // Aviso Prévio: dano, recarga, quantos aviões, raio do carimbo e alcance
    [W_AVISO]        = {{18, 19.3f, 20.7f, 22, 23.3f, 25.1f, 27.3f, 29.6f, 31.8f, 34}, {2.0f, 1.95f, 1.9f, 1.85f, 1.78f, 1.72f, 1.65f, 1.58f, 1.52f, 1.45f}, {1, 1, 1, 2, 2, 2, 2, 3, 3, 3}, {36, 38, 40, 42, 45, 47, 50, 53, 55, 58}, {480, 493, 507, 520, 540, 560, 580, 600, 620, 640}},
    [W_CANECA]       = {{20, 21.3f, 22.7f, 24, 25.3f, 27.1f, 29.3f, 31.6f, 33.8f, 36}, {2.2f, 2.13f, 2.07f, 2.0f, 1.93f, 1.87f, 1.8f, 1.73f, 1.67f, 1.6f}, {1, 1, 1, 2, 2, 2, 2, 3, 3, 3}, {40, 42, 44, 46, 48, 50, 52, 54, 56, 58}, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0}},
    [W_POSTITS]      = {{6, 6.4f, 6.9f, 7.3f, 7.8f, 8.4f, 9.3f, 10.2f, 11.1f, 12}, {0.5f, 0.48f, 0.47f, 0.45f, 0.43f, 0.42f, 0.4f, 0.38f, 0.37f, 0.35f}, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, {48, 50, 51, 53, 55, 58, 60, 62, 65, 67}, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0}},
    [W_NAOPERTURBE]  = {{4, 4.4f, 4.9f, 5.3f, 5.8f, 6.4f, 7.3f, 8.2f, 9.1f, 10}, {0.55f, 0.53f, 0.52f, 0.5f, 0.48f, 0.47f, 0.45f, 0.43f, 0.42f, 0.4f}, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, {64, 67, 69, 72, 76, 80, 84, 88, 92, 96}, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0}},
    [W_DEPLOY]       = {{28, 29.8f, 31.6f, 33.3f, 35.1f, 37.3f, 40, 42.7f, 45.3f, 48}, {2.6f, 2.53f, 2.47f, 2.4f, 2.3f, 2.2f, 2.1f, 2.0f, 1.9f, 1.8f}, {1, 1, 1, 2, 2, 2, 2, 3, 3, 3}, {38, 39, 41, 42, 43, 45, 46, 47, 49, 50}, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0}},
    [W_NOTA]         = {{11, 11.9f, 12.8f, 13.7f, 14.6f, 15.7f, 17, 18.3f, 19.7f, 21}, {2.6f, 2.53f, 2.47f, 2.4f, 2.3f, 2.2f, 2.1f, 2.0f, 1.9f, 1.8f}, {1, 1, 1, 2, 2, 2, 2, 3, 3, 3}, {210, 217, 223, 230, 240, 250, 260, 270, 280, 290}, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0}},
    [W_MODUS]        = {{14, 14.9f, 15.8f, 16.7f, 17.6f, 18.7f, 20, 21.3f, 22.7f, 24}, {1.8f, 1.75f, 1.7f, 1.65f, 1.58f, 1.52f, 1.45f, 1.4f, 1.35f, 1.3f}, {3, 3, 3, 4, 4, 4, 4, 5, 5, 5}, {170, 175, 180, 185, 190, 195, 200, 207, 213, 220}, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0}},
    // Tabela-Verdade (passo 25): a área é o lado do tabuleiro em casas de 32 px (3x3 a 7x7); o dano subiu de 6 para 8 no nível 1 (curva antiga x 4/3), já que agora acerta só quem está na casa V. O dano sobe mais depressa do nível 5 em diante
    [W_TABELA]       = {{10, 11.2f, 12.5f, 13.9f, 15.5f, 18.5f, 22, 26, 30.5f, 35}, {0.6f, 0.58f, 0.57f, 0.55f, 0.53f, 0.52f, 0.5f, 0.48f, 0.47f, 0.45f}, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, {3, 3, 3, 5, 5, 5, 5, 7, 7, 7}, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0}},
    [W_COLEGA]       = {{15, 16.2f, 17.4f, 18.7f, 20, 21.7f, 23.6f, 25.5f, 27.5f, 29.5f}, {0.75f, 0.72f, 0.68f, 0.65f, 0.62f, 0.58f, 0.55f, 0.53f, 0.52f, 0.5f}, {1, 1, 1, 2, 2, 2, 2, 3, 3, 3}, {28, 29, 29, 30, 31, 33, 34, 35, 37, 38}, {2, 2, 2, 3, 3, 3, 3, 4, 4, 4}},
    [W_NOVACONVERSA] = {{8, 8.9f, 9.8f, 10.7f, 11.6f, 12.7f, 14, 15.3f, 16.7f, 18}, {15.0f, 14.5f, 14.0f, 13.5f, 13.0f, 12.5f, 12.0f, 11.33f, 10.67f, 10.0f}, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, {240, 250, 260, 270, 280, 290, 300, 310, 320, 330}, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0}},
    [W_PROMPT]       = {{60, 64.4f, 68.9f, 73.3f, 77.8f, 83.9f, 91.7f, 99.4f, 107.2f, 115}, {3.0f, 2.9f, 2.8f, 2.7f, 2.6f, 2.5f, 2.4f, 2.27f, 2.13f, 2.0f}, {1, 1, 1, 1, 1, 2, 2, 2, 2, 2}, {72, 74, 76, 78, 81, 85, 88, 91, 95, 98}, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0}},
    [W_FIBRA]        = {{34, 37.1f, 40.2f, 43.3f, 46.4f, 50.4f, 55.3f, 60.2f, 65.1f, 70}, {2.9f, 2.8f, 2.7f, 2.6f, 2.5f, 2.4f, 2.3f, 2.2f, 2.1f, 2.0f}, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, {300, 307, 313, 320, 330, 340, 350, 360, 370, 380}, {14, 15, 15, 16, 17, 17, 18, 19, 21, 22}},
    [W_VERA]         = {{22, 23.8f, 25.6f, 27.3f, 29.1f, 32.2f, 36.7f, 41.1f, 45.6f, 50}, {2.6f, 2.53f, 2.47f, 2.4f, 2.3f, 2.2f, 2.1f, 2.03f, 1.97f, 1.9f}, {1, 1, 1, 1, 1, 2, 2, 2, 2, 2}, {84, 86, 88, 90, 93, 95, 98, 101, 105, 108}, {0.6f, 0.64f, 0.69f, 0.77f, 0.86f, 0.94f, 1.03f, 1.12f, 1.21f, 1.3f}},
    // Mapa de Calor: dano por queimadura (a cada CALOR_TICK s), recarga, quantos mapas, raio e quanto tempo o mapa fica
    [W_CALOR]        = {{6, 6.4f, 6.9f, 7.3f, 7.8f, 8.4f, 9.3f, 10.2f, 11.1f, 12}, {3.4f, 3.3f, 3.2f, 3.1f, 3.0f, 2.9f, 2.8f, 2.67f, 2.53f, 2.4f}, {1, 1, 1, 2, 2, 2, 2, 3, 3, 3}, {58, 60, 62, 64, 67, 69, 72, 75, 79, 82}, {3.0f, 3.13f, 3.27f, 3.4f, 3.6f, 3.8f, 4.0f, 4.2f, 4.4f, 4.6f}},
    // Negação: dano no impacto, recarga, quantos ¬ caem, raio e quantos segundos os inimigos ficam negados (confusos)
    [W_NEGACAO]      = {{14, 14.9f, 15.8f, 16.7f, 17.6f, 18.9f, 20.7f, 22.4f, 24.2f, 26}, {3.0f, 2.93f, 2.87f, 2.8f, 2.7f, 2.6f, 2.5f, 2.4f, 2.3f, 2.2f}, {1, 1, 1, 1, 1, 2, 2, 2, 2, 2}, {58, 60, 62, 64, 67, 69, 72, 75, 79, 82}, {1.6f, 1.7f, 1.8f, 1.9f, 2.03f, 2.17f, 2.3f, 2.47f, 2.63f, 2.8f}},
    [W_RECURSAO]     = {{11, 11.7f, 12.3f, 13, 13.7f, 14.4f, 15.3f, 16.2f, 17.1f, 18}, {1.7f, 1.65f, 1.6f, 1.55f, 1.5f, 1.45f, 1.4f, 1.33f, 1.27f, 1.2f}, {1, 1, 1, 1, 1, 2, 2, 2, 2, 2}, {300, 307, 313, 320, 327, 333, 340, 347, 353, 360}, {2, 2, 2, 3, 3, 3, 3, 4, 4, 4}},
    // Elástico (passo 24): dano, recarga, quantos ricochetes, alcance de cada salto (px) e (sem uso)
    [W_ELASTICO]     = {{7, 7.6f, 8.2f, 8.9f, 9.6f, 10.4f, 11.4f, 12.5f, 13.7f, 15}, {1.2f, 1.16f, 1.12f, 1.08f, 1.04f, 1.0f, 0.95f, 0.9f, 0.85f, 0.8f}, {2, 2, 3, 3, 3, 4, 4, 5, 5, 6}, {220, 220, 220, 220, 220, 220, 220, 220, 220, 220}, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0}},
};

static const WeaponInfo weapon_infos[W_COUNT] = {
    [W_GRAMPEADOR]   = {"Recarga", "Projéteis", NULL, "Atravessa", false, false, false},
    [W_AVISO]        = {"Recarga", "Aviões", "Raio do carimbo", "Alcance", false, true, false},
    [W_CANECA]       = {"Recarga", "Canecas", "Raio", NULL, false, true, false},
    [W_POSTITS]      = {"Intervalo", NULL, "Raio", NULL, false, true, false},
    [W_NAOPERTURBE]  = {"Intervalo", NULL, "Raio", NULL, false, true, false},
    [W_DEPLOY]       = {"Recarga", "Raios", "Raio", NULL, false, true, false},
    [W_NOTA]         = {"Recarga", "Notas", "Alcance", NULL, false, true, false},
    [W_MODUS]        = {"Recarga", "Saltos", "Alcance do salto", NULL, false, false, false},
    [W_TABELA]       = {"Intervalo", NULL, "Lado (casas)", NULL, false, false, false},
    [W_COLEGA]       = {"Intervalo", "Colegas", "Alcance", "Cura da enfermeira", false, false, false},
    [W_NOVACONVERSA] = {"Recarga", NULL, "Raio", NULL, false, true, false},
    [W_PROMPT]       = {"Recarga", "Comandos", "Raio da onda", NULL, false, true, false},
    [W_FIBRA]        = {"Recarga", NULL, "Comprimento", "Largura", false, true, true},
    [W_VERA]         = {"Recarga", "Ondas", "Raio", "Imunidade", true, true, false},
    [W_CALOR]        = {"Recarga", "Mapas", "Raio", "Duração", true, true, false},
    [W_NEGACAO]      = {"Recarga", "Negações", "Raio", "Confusão", true, true, false},
    [W_RECURSAO]     = {"Recarga", "Chamadas", "Alcance", "Profundidade", false, false, false},
    [W_ELASTICO]     = {"Intervalo", "Ricochetes", NULL, NULL, false, false, false},
};

#define WEAPON_COUNT_MAX 8   // Com os ajustes, um poder solta no máximo isto de uma vez

// Contagem da tabela com o ajuste somado: nunca menos que 1 nem mais que o teto. Quem não tem contagem (0) fica sem
static float count_with_bonus(float base, int bonus, int most)
{
    float count = base + (float)bonus;

    if (base <= 0.0f || bonus == 0) return base;
    return count < 1.0f ? 1.0f : count > (float)most ? (float)most : count;
}

float sv_weapon_stat(int weapon, int stat, int level)
{
    const WeaponDef *def = &weapon_defs[weapon];

    if (level < 1) level = 1;
    if (level > SV_WEAPON_MAX_LEVEL) level = SV_WEAPON_MAX_LEVEL;
    switch (stat)
    {
    case WSTAT_DAMAGE: return def->dmg[level - 1] * sv_ajuste_habilidade(weapon, AJ_HB_DANO);
    case WSTAT_COOLDOWN: return def->cd[level - 1] * sv_ajuste_habilidade(weapon, AJ_HB_RECARGA);
    case WSTAT_COUNT: return count_with_bonus(def->n[level - 1], sv_ajuste_inteiro(sv_ajuste_id_habilidade(weapon, AJ_HB_QUANTIDADE)) + sv_ajuste_inteiro(AJ_HAB_QUANTIDADE), WEAPON_COUNT_MAX);
    case WSTAT_AREA: return def->area[level - 1] * sv_ajuste_habilidade(weapon, AJ_HB_AREA);
    default:
        // A perfuração do Grampeador e a profundidade da Recursão são contagens: o ajuste soma
        if (weapon == W_GRAMPEADOR || weapon == W_RECURSAO)
            return count_with_bonus(def->extra[level - 1], sv_ajuste_inteiro(sv_ajuste_id_habilidade(weapon, AJ_HB_EXTRA)), weapon == W_RECURSAO ? 5 : WEAPON_COUNT_MAX);
        return def->extra[level - 1] * sv_ajuste_habilidade(weapon, AJ_HB_EXTRA);
    }
}

#define WS(id, stat, level) sv_weapon_stat((id), (stat), (level))

const char *sv_weapon_name(int weapon) { return weapon_names[weapon]; }
SvSpriteId sv_weapon_icon(int weapon) { return weapon_icons[weapon]; }
const char *sv_passive_name(int passive) { return passive_names[passive]; }
SvSpriteId sv_passive_icon(int passive) { return passive_icons[passive]; }
const char *sv_boss_name(int boss) { return boss_names[boss]; }
const char *sv_act_name(int act)
{
    // Vários textos de ato podem estar na tela ao mesmo tempo (aviso e HUD), então o buffer gira entre quatro
    static char labels[4][24];
    static int next = 0;
    char *label = labels[next];

    next = (next + 1) % 4;
    sv_act_label(act, label, (int)sizeof(labels[0]));
    return label;
}

// Mapa: área de cada célula (ver o catálogo). OPE alterna entre os dois desenhos.
enum { A_OPE, A_COP, A_REU, A_DIR, A_DAT, A_TRE, A_FIN, A_ARQ, A_SUP, A_RHH, A_CAT, A_REC, A_ALA, A_FUN };

static const int area_grid[SV_ROWS][SV_COLS] = {
    {A_COP, A_COP, A_REU, A_REU, A_DIR, A_DIR, A_DAT, A_DAT},
    {A_FIN, A_FIN, A_REU, A_OPE, A_OPE, A_DIR, A_DAT, A_TRE},
    {A_FIN, A_ARQ, A_OPE, A_OPE, A_OPE, A_SUP, A_SUP, A_TRE},
    {A_ARQ, A_ARQ, A_OPE, A_OPE, A_OPE, A_SUP, A_SUP, A_TRE},
    {A_RHH, A_RHH, A_CAT, A_REC, A_REC, A_ALA, A_FUN, A_FUN},
    {A_RHH, A_RHH, A_CAT, A_REC, A_REC, A_ALA, A_ALA, A_FUN},
};

// Ambiente sonoro de cada área, na ordem de sv_audio.c.
static const int area_ambient[14] = {0, 1, 2, 3, 4, 5, 0, 6, 7, 8, 9, 10, 11, 12};


int sv_area_room(int row, int col)
{
    int area = area_grid[row][col];

    (void)area;
    return SPR_fl_0_0 + row * SV_COLS + col;
}

// -----------------------------------------------------------------------------
// Utilidades
// -----------------------------------------------------------------------------

float sv_rand(void)
{
    unsigned x = sv_run.rng;

    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    sv_run.rng = x;
    return (float)(x & 0xFFFFFF) / 16777216.0f;
}

float sv_rand_range(float lo, float hi)
{
    return lo + (hi - lo) * sv_rand();
}

Vector2 sv_player_pos(void)
{
    return sv_run.player.pos;
}

void sv_banner(const char *text, float seconds)
{
    // Um aviso por vez: quem chega logo depois de outro espera ele ser lido. Na fila só fica o mais novo
    if (text && sv_run.banner > 0.0f && sv_run.banner_text && sv_run.banner_text != text && sv_run.banner_age < SV_BANNER_READ)
    {
        sv_run.banner_next = text;
        sv_run.banner_next_seconds = seconds;
        return;
    }
    sv_banner_now(text, seconds);
}

void sv_banner_now(const char *text, float seconds)
{
    sv_run.banner_text = text;
    sv_run.banner = text ? fmaxf(seconds, SV_BANNER_MIN) : 0.0f;
    sv_run.banner_age = 0.0f;
    sv_run.banner_next = NULL;
}

// O relógio dos avisos anda em segundos reais, para o x2 e o x3 não os encurtarem
static void banner_update(float dt)
{
    dt /= sv_time_scale_factor(sv_time_scale);
    if (sv_run.banner > 0.0f)
    {
        sv_run.banner -= dt;
        sv_run.banner_age += dt;
    }
    if (sv_run.banner_next && (sv_run.banner <= 0.0f || sv_run.banner_age >= SV_BANNER_READ)) sv_banner_now(sv_run.banner_next, sv_run.banner_next_seconds);
}

static Vector2 clamp_to_world(Vector2 p, float margin)
{
    p.x = Clamp(p.x, margin, SV_WORLD_W - margin);
    p.y = Clamp(p.y, margin, SV_WORLD_H - margin);
    return p;
}

static Vector2 direction_of(Vector2 from, Vector2 to)
{
    Vector2 d = Vector2Subtract(to, from);
    float length = Vector2Length(d);

    if (length < 0.001f) return (Vector2){1.0f, 0.0f};
    return Vector2Scale(d, 1.0f / length);
}

// Direção de 8 lados do personagem (EAST, SOUTH, ...) para um vetor de movimento
static int direction_index(Vector2 v)
{
    float degrees = atan2f(v.y, v.x) * RAD2DEG;
    int sector = (int)roundf(degrees / 45.0f);

    switch (sector)
    {
    case 0: return EAST;
    case 1: return SOUTHEAST;
    case 2: return SOUTH;
    case 3: return SOUTHWEST;
    case -1: return NORTHEAST;
    case -2: return NORTH;
    case -3: return NORTHWEST;
    default: return WEST;
    }
}

static int passive_level(int id)
{
    for (int i = 0; i < sv_run.player.passive_count; i++)
    {
        if (sv_run.player.passives[i].id == id) return sv_run.player.passives[i].level;
    }
    return 0;
}

static SvWeapon *find_weapon(int id)
{
    for (int i = 0; i < sv_run.player.weapon_count; i++)
    {
        if (sv_run.player.weapons[i].id == id) return &sv_run.player.weapons[i];
    }
    return NULL;
}

// Quanto uma passiva soma: o valor de cada nível x o nível x o ajuste dela
static float passive_gain(int id, float step)
{
    return step * (float)passive_level(id) * sv_ajuste_passiva(id, AJ_PS_EFEITO);
}

// XP para o próximo nível, com o ajuste
static int xp_needed(int level)
{
    int needed = (int)lroundf((float)sv_xp_to_next(level) * sv_ajuste_target(AJ_NIVEL_XP));

    return needed < 1 ? 1 : needed;
}

static void recompute_stats(void)
{
    SvPlayer *p = &sv_run.player;
    float old_max = p->max_hp;
    const int *u = sv_meta.upgrades;

    // Banco de Horas: o efeito de cada nível vem da tabela de sv_rules.c (ganhos que diminuem a cada nível)
    p->max_hp = SV_BASE_HP + sv_upgrade_effect(UPG_VIDA, u[UPG_VIDA]) + passive_gain(P_SAUDE, 6.0f);
    p->hp_adj = 0.0f;   // Recalculado abaixo, depois do bônus do personagem
    p->dmg_mult = SV_BASE_DAMAGE + sv_upgrade_effect(UPG_DANO, u[UPG_DANO]);
    p->speed_mult = 1.0f + sv_upgrade_effect(UPG_VELOCIDADE, u[UPG_VELOCIDADE]) + passive_gain(P_ERGONOMIA, 0.03f);
    p->cooldown_mult = (1.0f - sv_upgrade_effect(UPG_RECARGA, u[UPG_RECARGA])) * (1.0f - passive_gain(P_CAFE, 0.03f));
    if (p->cooldown_mult < 0.4f) p->cooldown_mult = 0.4f;
    p->area_mult = 1.0f + sv_upgrade_effect(UPG_AREA, u[UPG_AREA]) + passive_gain(P_MANUAL, 0.04f);
    p->area_mult *= sv_ajuste_personagem(p->character, AJ_PE_AREA) * sv_ajuste(AJ_JOGADOR_AREA);   // Lei de Fitts (Baudel): alvos maiores
    p->magnet_range = SV_BASE_MAGNET * (1.0f + sv_upgrade_effect(UPG_IMA, u[UPG_IMA]) + passive_gain(P_NETWORK, 0.1f));
    p->xp_mult = SV_BASE_XP + sv_upgrade_effect(UPG_XP, u[UPG_XP]) + passive_gain(P_COLINHA, 0.05f);   // Colinha: +5% por nível, +50% no nível 10
    p->armor = sv_upgrade_effect(UPG_ARMADURA, u[UPG_ARMADURA]) + passive_gain(P_CRACHA, SV_CRACHA_STEP);   // Fração do golpe (veja sv_damage_reduction)
    p->duration_mult = 1.0f + passive_gain(P_HORAEXTRA, 0.05f);
    p->dmg_mult += passive_gain(P_FOCO, 0.03f);
    p->regen = passive_gain(P_REGEN, 0.2f);
    p->vision_mult = 1.0f + passive_gain(P_LANTERNA, 0.075f);

    // Habilidade do personagem escolhido
    {
        // Os números da ficha passam pelos ajustes: no padrão são exatamente os de sv_rules.c
        #define PE(campo) sv_ajuste_personagem(p->character, AJ_PE_##campo)
        p->max_hp += PE(VIDA) - SV_BASE_HP;
        p->max_hp *= sv_ajuste(AJ_JOGADOR_VIDA);   // Ajustes remotos: o padrão é 1,0
        p->hp_adj = sv_ajuste(AJ_JOGADOR_VIDA);
        p->armor += PE(ARMADURA) / 100.0f + sv_ajuste(AJ_JOGADOR_ARMADURA) / 100.0f;
        p->regen += PE(REGEN);
        p->speed_mult *= PE(VELOCIDADE);
        p->cooldown_mult *= PE(RECARGA);
        if (p->cooldown_mult < 0.4f) p->cooldown_mult = 0.4f;
        p->cooldown_mult *= sv_ajuste(AJ_JOGADOR_RECARGA);
        p->duration_mult *= PE(DURACAO) * sv_ajuste(AJ_JOGADOR_DURACAO);
        p->magnet_range *= PE(COLETA);
        p->xp_mult *= PE(XP);
        p->dmg_mult *= PE(DANO);
        p->dmg_mult *= SV_PLAYER_DAMAGE_MULT;   // passo 28: +12% para todos, por cima do bônus do personagem
        p->crit_chance = PE(CRITICO) / 100.0f + sv_ajuste(AJ_JOGADOR_CRITICO) / 100.0f;
        p->coin_mult = PE(MOEDAS);
        p->coin_luck = (int)lroundf(PE(SORTE));
        p->move_recharge = PE(ANDANDO) / 100.0f;
        p->kill_heal = PE(CURA);
        p->kill_heal_every = (int)lroundf(PE(CURA_CADA));
        p->extra_colleagues = (int)lroundf(PE(COLEGAS));
        p->pure_every = PE(ANULA);
        p->feedback_every = PE(DISPARA);
        #undef PE
        p->adj_signature = sv_ajustes_assinatura(p->character);
    }

    if (old_max > 0.0f) p->hp += p->max_hp - old_max;
    if (p->hp > p->max_hp) p->hp = p->max_hp;
}

// -----------------------------------------------------------------------------
// Efeitos, itens e inimigos
// -----------------------------------------------------------------------------

void sv_spawn_damage_text(Vector2 pos, float amount, int target, bool crit)
{
    int owner = sv_run.duo ? sv_run.active : 0;
    int free_slot = -1, oldest_slot = 0, slot;
    float oldest_t = -1.0f;
    // IARA: o número do dano nela mostra se a janela está aberta (forte) ou se o escudo de água segura quase tudo (fraco)
    int tone = (target < 0 && sv_run.boss.active && sv_run.boss.id == BOSS_IARA) ? (sv_run.boss.window > 0.0f ? 1 : -1) : 0;

    if (amount <= 0.0f) return;

    for (int i = 0; i < SV_MAX_DAMAGE_TEXT; i++)
    {
        SvDamageText *d = &sv_run.damage_text[i];

        if (!d->alive)
        {
            if (free_slot < 0) free_slot = i;
            continue;
        }
        if (d->target == target && d->owner == owner && d->tone == tone && d->t < SV_DAMAGE_TEXT_MERGE)
        {
            d->value += amount;
            d->crit = d->crit || crit;
            return;
        }
        if (d->t > oldest_t)
        {
            oldest_t = d->t;
            oldest_slot = i;
        }
    }
    slot = (free_slot >= 0) ? free_slot : oldest_slot;

    // Um leve desvio para o lado, tirado da vaga (não do sorteio do jogo), para números seguidos não se taparem
    sv_run.damage_text[slot] = (SvDamageText){
        .pos = Vector2Add(pos, (Vector2){(float)((slot * 37) % 17 - 8), -14.0f}),
        .value = amount, .t = 0.0f, .target = target, .owner = owner, .crit = crit, .tone = tone, .alive = true};
}

void sv_spawn_fx(int kind, Vector2 pos, float life, float scale)
{
    for (int i = 0; i < SV_MAX_FX; i++)
    {
        SvFx *fx = &sv_run.fx[i];

        if (fx->alive) continue;
        memset(fx, 0, sizeof(*fx));
        fx->alive = true;
        fx->kind = kind;
        fx->pos = pos;
        fx->life = life;
        fx->scale = scale;
        return;
    }
}

// O elástico esticado entre o inimigo que acabou de acertar e o próximo
static void spawn_band(Vector2 a, Vector2 b)
{
    for (int i = 0; i < SV_MAX_FX; i++)
    {
        SvFx *fx = &sv_run.fx[i];

        if (fx->alive) continue;
        memset(fx, 0, sizeof(*fx));
        fx->alive = true;
        fx->kind = FX_BAND;
        fx->pos = a;
        fx->pos2 = b;
        fx->life = 0.22f;
        fx->scale = 1.0f;
        return;
    }
}

static void spawn_link(Vector2 a, Vector2 b)
{
    for (int i = 0; i < SV_MAX_FX; i++)
    {
        SvFx *fx = &sv_run.fx[i];

        if (fx->alive) continue;
        memset(fx, 0, sizeof(*fx));
        fx->alive = true;
        fx->kind = FX_LINK;
        fx->pos = a;
        fx->pos2 = b;
        fx->life = 0.25f;
        fx->scale = 1.0f;
        return;
    }
}

bool sv_add_gem(Vector2 pos, int kind, float value)
{
    // Chão cheio de chips de XP (passo 18): o chip novo se junta ao vizinho mais perto, sem perder XP, como a gema vermelha do Vampire Survivors
    if (kind == 0)
    {
        int xp_gems = 0, near = -1;
        float best = SV_GEM_MERGE_RADIUS * SV_GEM_MERGE_RADIUS;

        for (int i = 0; i < SV_MAX_GEMS; i++)
        {
            const SvGem *gem = &sv_run.gems[i];
            float dx, dy, d2;

            if (!gem->alive || gem->kind != 0) continue;
            xp_gems++;
            if (gem->pulled) continue;
            dx = gem->pos.x - pos.x;
            dy = gem->pos.y - pos.y;
            d2 = dx * dx + dy * dy;
            if (d2 < best)
            {
                best = d2;
                near = i;
            }
        }
        if (xp_gems >= SV_GEM_MERGE_COUNT && near >= 0)
        {
            sv_run.gems[near].value += value;
            return true;
        }
    }
    for (int i = 0; i < SV_MAX_GEMS; i++)
    {
        SvGem *gem = &sv_run.gems[i];

        if (gem->alive) continue;
        gem->alive = true;
        gem->pulled = false;
        gem->kind = kind;
        gem->value = value;
        gem->pos = pos;
        return true;
    }
    return false;   // Chão cheio: a gema não coube
}

bool sv_run_won(void)
{
    return sv_run.phase == SV_WON || sv_run.iara_defeated;
}

int sv_run_cycle(void)
{
    return sv_act_cycle(sv_run.act_number);
}

// Ajustes remotos por ato (teto e duração): na Hora Extra a primeira posição do ciclo usa o número do ato II, porque o ato I é o começo calmo
static int adjust_slot(int act)
{
    int slot = sv_act_slot(act);

    return act > 0 && slot == 0 ? 1 : slot;
}

// Com a duração do ato ajustada, o relógio do ato anda no passo que faz as ondas, os eventos e a calmaria caberem nela.
// 1,0 no padrão (SV_ACT_SECONDS e SV_ACT_SECONDS_LATER)
static float act_pace(void)
{
    float wanted = sv_ajuste((SvAjusteId)(AJ_DURACAO_ATO1 + adjust_slot(sv_run.act_number)));
    float normal = sv_act_seconds(sv_run.act_number);

    return wanted == normal || wanted <= 0.0f ? 1.0f : normal / wanted;
}

// Segundos do ato no relógio das regras (0 a sv_act_seconds), já com a duração ajustada
float sv_act_elapsed(void)
{
    float elapsed = sv_run.time - sv_run.act_start;

    return elapsed > 0.0f ? elapsed * act_pace() : 0.0f;
}

int sv_overtime_kills(void)
{
    int total = 0;

    for (int i = 0; i < SV_SCORE_LEVELS; i++) total += sv_run.score_extra_kills[i];
    return total;
}

SvScoreInput sv_run_score_input(void)
{
    SvScoreInput in = {0};
    float extra = sv_run.extra_time < sv_run.time ? sv_run.extra_time : sv_run.time;

    for (int i = 0; i < SV_SCORE_LEVELS; i++)
    {
        in.kills[i] = sv_run.score_kills[i];
        in.extra_kills[i] = sv_run.score_extra_kills[i];
    }
    in.seconds = (int)sv_run.time;
    in.extra_seconds = (int)extra;
    in.acts = sv_run.bosses_defeated;
    in.bonus = sv_run.bonus_points;
    return in;
}

int sv_run_score(void)
{
    SvScoreInput in = sv_run_score_input();

    return sv_score_total(&in);
}

// Até onde os nascimentos vão: +50% a cada ciclo da Hora Extra, sem passar do que cabe em tela
static int enemy_limit(void)
{
    SvAjusteId cap_id = (SvAjusteId)(AJ_MAX_ATO1 + adjust_slot(sv_run.act_number));
    float amount = sv_ajuste(AJ_INIMIGO_QUANTIDADE);
    int limit;

    if (sv_ajuste(cap_id) != sv_ajuste_default(cap_id)) amount *= sv_ajuste(cap_id) / sv_ajuste_default(cap_id) * 1.0001f;   // Teto do ato ajustado (a folga evita perder 1 no arredondamento)

    // Ato I (passo 18): teto baixo de vivos; na dupla ele acompanha o fluxo maior
    if (sv_start_flow(sv_run.act_number)) return (int)((float)SV_START_ENEMY_CAP * (sv_run.duo ? sv_ajuste(AJ_DUPLA_INIMIGOS) : 1.0f) * amount);
    limit = (int)((float)sv_enemy_cap(sv_run.act_number) * amount);   // Passo 39: 130 a 160 por ato (antes 320), x o ciclo da Hora Extra

    return limit < SV_MAX_ENEMIES - 20 ? limit : SV_MAX_ENEMIES - 20;
}

static void act_spawns_reset(void);

void sv_act_advance(void)
{
    sv_run.act_number++;
    sv_run.act = sv_act_slot(sv_run.act_number);
    sv_run.act_start = sv_run.time;
    sv_run.boss_pending = true;
    act_spawns_reset();
    sv_banner(sv_act_name(sv_run.act_number), 3.0f);
    sv_sfx(SND_novoAto);
}

bool sv_game_continue(void)
{
    if (sv_run.phase != SV_WON || sv_run.endless) return false;
    sv_run.iara_defeated = true;
    sv_run.endless = true;
    sv_run.spawn_accumulator = 0.0f;
    sv_run.phase = SV_PLAYING;
    sv_act_advance();   // O ato VI repete a Impressora; o aviso abaixo cobre o do ato
    sv_banner_now("HORA EXTRA", 4.0f);
    sv_sfx(SND_horaExtra);
    return true;
}

// O nascimento nunca cai dentro de um objeto: empurra o círculo para fora e, se ainda sobrar objeto (canto do mapa),
// tenta pontos ao redor. O Dado e o Crachá atravessam objetos de propósito e ficam onde foram colocados.
static Vector2 free_of_props(int type, Vector2 pos)
{
    float r = enemy_stats[type].radius * 0.7f;
    Vector2 p = clamp_to_world(pos, 20.0f);

    if (type == EN_CRACHA || type == EN_DADO) return p;
    for (int ring = 0; ring <= 3; ring++)
    {
        for (int k = 0; k < (ring == 0 ? 1 : 8); k++)
        {
            float a = (float)k * PI / 4.0f;
            Vector2 q = ring == 0 ? p : clamp_to_world(Vector2Add(p, (Vector2){cosf(a) * 48.0f * (float)ring, sinf(a) * 48.0f * (float)ring}), 20.0f);
            Vector2 pushed = q;

            sv_map_collide(&pushed, r, 10.0f);
            pushed = clamp_to_world(pushed, 20.0f);
            {
                Vector2 check = pushed;

                if (sv_map_collide(&check, r, 10.0f) <= 0.0f) return pushed;   // Livre também depois de voltar para dentro do mapa
            }
        }
    }
    return p;
}

// Cabe mais um deste tipo? Os tetos ajustados (o total e o do tipo) valem para tudo que nasce: ondas, eventos, especiais e Minis
static bool spawn_allowed(int type)
{
    SvAjusteId own = sv_ajuste_id_inimigo(type, AJ_EN_MAXIMO);

    if ((float)sv_run.enemy_count >= sv_ajuste(AJ_MAX_TOTAL)) return false;
    return sv_ajuste(own) >= sv_ajuste_default(own) || (float)sv_enemy_alive_count(type) < sv_ajuste(own);
}

static SvEnemy *spawn_enemy_ptr(int type, Vector2 pos, bool fake)
{
    float scale = sv_enemy_hp_scale(sv_run.act_number, sv_act_elapsed());

    if (!spawn_allowed(type)) return NULL;

    for (int i = 0; i < SV_MAX_ENEMIES; i++)
    {
        SvEnemy *e = &sv_run.enemies[i];

        if (e->alive) continue;
        memset(e, 0, sizeof(*e));
        e->alive = true;
        e->type = type;
        e->pos = sv_nav_enabled() ? free_of_props(type, pos) : clamp_to_world(pos, 20.0f);
        e->nav_mark = e->pos;
        e->max_hp = enemy_stats[type].hp * scale;
        if (type == EN_ESVAZIADO) e->max_hp *= sv_esvaziado_hp_mult(sv_run.act_number);   // Passo 26: mais vida a cada ato
        if (type == EN_CHAMADO)
        {
            e->tier = sv_chamado_spawn_tier(sv_run.act_number, sv_chamado_tier(sv_run.act_number) > 0 ? sv_rand() : 1.0f);   // Passo 34b: 1 em cada 4 nasce forte (nível do ato); os outros, nível 0
            e->max_hp *= sv_chamado_hp_mult(e->tier);
            if (sv_start_flow(sv_run.act_number)) e->max_hp = SV_START_CHAMADO_HP;   // Ato I: um golpe de qualquer poder inicial
        }
        e->fake = fake;
        if (fake) e->max_hp = 1.0f;
        else if (sv_run.duo) e->max_hp *= sv_ajuste(AJ_DUPLA_INIMIGO_VIDA);
        if (!fake) e->max_hp *= sv_ajuste(AJ_INIMIGO_VIDA) * sv_ajuste_inimigo(type, AJ_EN_VIDA);   // Ajustes remotos: só vale para quem nasce agora
        e->hp = e->max_hp;
        e->id = ++sv_run.next_enemy_id;
        e->timer = sv_rand() * 4.0f;
        sv_run.enemy_count++;
        return e;
    }
    return NULL;
}

void sv_spawn_enemy_at(int type, Vector2 pos, bool fake)
{
    spawn_enemy_ptr(type, pos, fake);
}

static void spawn_ring_position(float distance, Vector2 *out)
{
    float angle = sv_rand() * 2.0f * PI;
    Vector2 center = sv_duo_focus();
    Vector2 p = Vector2Add(center, (Vector2){cosf(angle) * distance, sinf(angle) * distance});

    // Se o ponto cai fora do mapa, tenta o lado oposto
    if (p.x < 20 || p.y < 20 || p.x > SV_WORLD_W - 20 || p.y > SV_WORLD_H - 20)
    {
        p = Vector2Add(center, (Vector2){-cosf(angle) * distance, -sinf(angle) * distance});
    }
    *out = clamp_to_world(p, 20.0f);
}

#define EARLY_WEIGHT 15   // Peso de quem o ajuste adiantou para um ato em que ele não aparece

// O inimigo já estreou neste ato? O ajuste adianta ou atrasa a estreia; na Hora Extra todos já estrearam
static bool enemy_debuted(int type, int act)
{
    if (act >= SV_ACT_COUNT) return true;
    return act + 1 >= (int)(sv_ajuste_target(sv_ajuste_id_inimigo(type, AJ_EN_ATO)) + 0.5f);
}

// Adiantado pelo ajuste: já estreou, mas no jogo padrão ainda não estaria aqui
static bool enemy_early(int type, int act)
{
    return act < sv_enemy_debut(type) && enemy_debuted(type, act);
}

// Estes não têm lugar nas ondas: vêm dos eventos, dos especiais ou da morte da Auto-resposta
static bool wave_enemy(int type)
{
    return type == EN_CHAMADO || type == EN_NOTIFICACAO || type == EN_ESVAZIADO || type == EN_AUTORESPOSTA || type == EN_CRACHA;
}

// Peso do inimigo no sorteio das ondas, com a quantidade e a estreia ajustadas. No padrão é o da tabela do ato
static float adjusted_weight(int type, float elapsed)
{
    int weight = sv_spawn_weight(sv_run.act_number, type, elapsed);

    if (!enemy_debuted(type, sv_run.act_number)) return 0.0f;
    if (weight <= 0 && wave_enemy(type) && enemy_early(type, sv_run.act_number)) weight = EARLY_WEIGHT;
    return (float)weight * sv_ajuste_inimigo(type, AJ_EN_QUANTIDADE);
}

// A ordem do sorteio: a da tabela do ato e, depois, os que só o ajuste pode ter trazido (termina em -1)
static const int *mix_order(int act)
{
    static int order[EN_COUNT + 1];
    const SpawnWeight *table = spawn_table(act);
    int count = 0;

    for (int i = 0; table[i].type >= 0; i++) order[count++] = table[i].type;
    for (int type = 0; type < EN_COUNT; type++)
    {
        bool listed = false;

        for (int i = 0; i < count; i++) listed = listed || order[i] == type;
        if (!listed) order[count++] = type;
    }
    order[count] = -1;
    return order;
}

// Quanto as quantidades individuais mudam o total de nascimentos: dobrar um inimigo soma mais dele, sem tirar os outros. 1,0 no padrão
static float mix_amount(void)
{
    float elapsed = sv_act_elapsed(), base = 0.0f, now = 0.0f;

    for (int type = 0; type < EN_COUNT; type++)
    {
        base += (float)sv_spawn_weight(sv_run.act_number, type, elapsed);
        now += adjusted_weight(type, elapsed);
    }
    return base > 0.0f ? now / base : 1.0f;
}

static int pick_enemy_type(void)
{
    float elapsed = sv_act_elapsed();
    float total = 0.0f, roll;
    int last = -1;

    for (int type = 0; type < EN_COUNT; type++) total += adjusted_weight(type, elapsed);
    if (total <= 0.0f) return -1;   // Todos os inimigos deste ato foram desligados no ajuste
    roll = sv_rand() * total;
    for (const int *type = mix_order(sv_run.act_number); *type >= 0; type++)
    {
        float weight = adjusted_weight(*type, elapsed);

        if (weight <= 0.0f) continue;
        last = *type;
        if (roll < weight) return *type;
        roll -= weight;
    }
    return last;
}

// Fluxo base: faz nascer o próximo do enxame e devolve quantos entraram (o Chamado vem em grupos de 1 a 4).
static int spawn_event(void)
{
    int type = pick_enemy_type();
    Vector2 origin;
    int count = 1;

    if (type < 0) return 1;
    spawn_ring_position(800.0f + sv_rand() * 60.0f, &origin);

    if (type == EN_CHAMADO && !sv_start_flow(sv_run.act_number))   // No ato I o Chamado nasce sozinho, sem grupos (passo 18)
    {
        count = 1 + (int)(sv_rand() * (float)SV_CHAMADO_GROUP_MAX);   // Passo 34: grupos de 1 a 2 (eram de 1 a 4)
        for (int i = 0; i < count; i++)
        {
            sv_spawn_enemy_at(type, Vector2Add(origin, (Vector2){sv_rand_range(-24, 24), sv_rand_range(-24, 24)}), false);
        }
    }
    else
    {
        sv_spawn_enemy_at(type, origin, false);
    }

    return count;
}

// -----------------------------------------------------------------------------
// Eventos do ato e especiais com teto (Parte 2 do plano)
// -----------------------------------------------------------------------------

#define SPECIAL_RESERVE 20      // Quantos especiais cabem acima do limite de inimigos (o limite nunca passa de SV_MAX_ENEMIES - 20)
// De onde as formações surgem (passo 13): dentro da tela, num anel em volta de quem está em cena, perto da borda visível.
// O raio vem do tamanho da tela (sv_event_ring_radius); sem janela (testes) vale a tela de 1280x720.
static float event_ring(void)
{
    return sv_event_ring_radius((float)GetScreenWidth(), (float)GetScreenHeight());
}

static const int special_types[SV_SPECIAL_COUNT] = {EN_AFOGADO, EN_ECO, EN_AUDITOR};

// Há espaço para mais um da formação de um evento? Eles usam 8 vagas acima do limite, para não saírem pela metade com o mapa cheio.
static bool has_room(void)
{
    return sv_run.enemy_count < enemy_limit() + 8;
}

// Os especiais usam a reserva inteira: sobram vagas para eles mesmo depois de um evento
static bool has_room_special(void)
{
    return sv_run.enemy_count < enemy_limit() + SPECIAL_RESERVE;
}

// Quantidade de um grupo deste inimigo: a base vezes o multiplicador do ciclo (a Hora Extra solta mais) e a quantidade ajustada dele.
// Nunca menos que 1, a não ser que o inimigo esteja desligado.
static int scaled_count(int type, int base)
{
    float amount = sv_ajuste_inimigo(type, AJ_EN_QUANTIDADE);
    int n = (int)((float)base * sv_cycle_mult(sv_act_cycle(sv_run.act_number)) * amount + 0.5f);

    if (amount <= 0.0f) return 0;
    return n < 1 ? 1 : n;
}

// Ponto ao redor de quem está em cena (na dupla, do meio dos dois), a esta distância e neste ângulo.
static Vector2 around_focus(float angle, float distance)
{
    return clamp_to_world(Vector2Add(sv_duo_focus(), (Vector2){cosf(angle) * distance, sinf(angle) * distance}), 20.0f);
}

// Nasce um inimigo que anda em linha reta (como as paredes de Dados): não persegue e não bate nos objetos.
static SvEnemy *spawn_straight(int type, Vector2 pos, float heading)
{
    SvEnemy *e;

    if (!has_room()) return NULL;
    e = spawn_enemy_ptr(type, pos, false);
    if (e)
    {
        e->wall = true;
        e->aux_angle = heading;
    }
    return e;
}

int sv_enemy_alive_count(int type)
{
    int count = 0;

    for (int i = 0; i < SV_MAX_ENEMIES; i++)
    {
        if (sv_run.enemies[i].alive && sv_run.enemies[i].type == type) count++;
    }
    return count;
}

// Caixa de entrada cheia: um anel de Chamados fecha o cerco, com uma brecha virada para "gap".
static void event_caixa(float gap)
{
    int count = scaled_count(EN_CHAMADO, sv_caixa_base_count(sv_run.act_number));
    float opening = 0.95f;   // Cerca de 55 graus de brecha

    for (int i = 0; i < count; i++)
    {
        float angle = gap + opening / 2.0f + (2.0f * PI - opening) * ((float)i / (float)(count > 1 ? count - 1 : 1));

        if (!has_room()) return;
        spawn_enemy_ptr(EN_CHAMADO, around_focus(angle, event_ring()), false);
    }
}

// Parede de Dados: sete Dados em linha, com uma brecha de dois lugares, cruzando o mapa na direção de quem está em cena.
static void event_parede(float angle)
{
    Vector2 origin = around_focus(angle, event_ring());
    Vector2 toward = direction_of(origin, sv_duo_focus());
    Vector2 side = {-toward.y, toward.x};
    float heading = atan2f(toward.y, toward.x);
    static const int gap_slots[4] = {1, 2, 5, 6};
    int gap = gap_slots[(int)(sv_rand() * 4.0f) & 3];

    float amount = sv_ajuste_inimigo(EN_DADO, AJ_EN_QUANTIDADE);
    int rows = amount > 1.0f ? (int)(amount + 0.5f) : 1;

    // Quantidade ajustada: acima de 1 vêm mais fileiras, uma atrás da outra; abaixo de 1 a parede tem falhas
    for (int row = 0; row < rows; row++)
    {
        for (int i = 0; i < 9; i++)
        {
            Vector2 place = Vector2Add(origin, Vector2Scale(side, ((float)i - 4.0f) * 40.0f));

            if (i == gap || i == gap + 1) continue;
            if (amount < 1.0f && sv_rand() >= amount) continue;
            spawn_straight(EN_DADO, Vector2Subtract(place, Vector2Scale(toward, 40.0f * (float)row)), heading);
        }
    }
}

// Bando de Alucinações: grupos de 4 rostos, só 1 real em cada.
static void event_alucinacoes(float angle)
{
    Vector2 origin = around_focus(angle, event_ring() * (0.85f + sv_rand() * 0.1f));
    int real = (int)(sv_rand() * 4.0f);
    int count = (int)(4.0f * sv_ajuste_inimigo(EN_ALUCINACAO, AJ_EN_QUANTIDADE) + 0.5f);   // 4 no padrão

    for (int i = 0; i < count; i++)
    {
        if (!has_room()) return;
        spawn_enemy_ptr(EN_ALUCINACAO, Vector2Add(origin, (Vector2){sv_rand_range(-40, 40), sv_rand_range(-40, 40)}), count < 4 ? i != 0 : i % 4 != real);
    }
}

#define CRACHA_RING 0.85f         // A fila fica um pouco mais perto que o anel, para a ponta de trás também caber na tela
#define CRACHA_SPACING 40.0f      // Distância entre os Crachás da fila
#define CRACHA_AIM_JITTER 60.0f   // A fila erra a mira por até isto (a marca no chão mostra a direção sem o erro)

// Invasão de Crachás: uma fila de Crachás cruza o mapa em linha reta, atravessando as paredes, mirada perto de quem está em cena.
static void event_crachas(float angle)
{
    Vector2 origin = around_focus(angle, event_ring() * CRACHA_RING);
    Vector2 aim = Vector2Add(sv_duo_focus(), (Vector2){sv_rand_range(-CRACHA_AIM_JITTER, CRACHA_AIM_JITTER), sv_rand_range(-CRACHA_AIM_JITTER, CRACHA_AIM_JITTER)});
    Vector2 toward = direction_of(origin, aim);
    float heading = atan2f(toward.y, toward.x);
    int count = scaled_count(EN_CRACHA, 4);

    // A fila fica centrada no anel, toda à vista
    for (int i = 0; i < count; i++)
    {
        spawn_straight(EN_CRACHA, Vector2Subtract(origin, Vector2Scale(toward, ((float)i - (float)(count - 1) / 2.0f) * CRACHA_SPACING)), heading);
    }
}

#define RESPOSTA_RING 0.9f        // O grupo nasce um pouco antes do anel, para o espalhamento caber na tela

// Resposta automática em massa: um grupo de Auto-respostas junto; cada uma vira 2 Minis ao morrer.
static void event_resposta(float angle)
{
    Vector2 origin = around_focus(angle, event_ring() * RESPOSTA_RING);
    int count = scaled_count(EN_AUTORESPOSTA, 5);

    for (int i = 0; i < count; i++)
    {
        if (!has_room()) return;
        spawn_enemy_ptr(EN_AUTORESPOSTA, Vector2Add(origin, (Vector2){sv_rand_range(-55, 55), sv_rand_range(-55, 55)}), false);
    }
}

// Teto de vivos do especial, com a quantidade ajustada dele (2x = o dobro de vivos e metade do intervalo)
static int special_cap_now(int special)
{
    float amount = sv_ajuste_inimigo(special_types[special], AJ_EN_QUANTIDADE);
    int cap = (int)((float)sv_special_cap((SvSpecialId)special, sv_act_cycle(sv_run.act_number)) * amount + 0.5f);

    return cap < 1 && amount > 0.0f ? 1 : cap;
}

// Maré: Afogados em semicírculo, que atiram juntos; só entram os que cabem no teto de Afogados vivos.
// Quantos Afogados a Maré solta agora: o grupo escalado, limitado pelo teto de Afogados vivos
static int mare_count(void)
{
    int room = special_cap_now(SV_SPECIAL_AFOGADO) - sv_enemy_alive_count(EN_AFOGADO);

    return room < scaled_count(EN_AFOGADO, SV_MARE_GROUP) ? room : scaled_count(EN_AFOGADO, SV_MARE_GROUP);
}

static void event_mare(float angle)
{
    int count = mare_count();

    for (int i = 0; i < count; i++)
    {
        SvEnemy *e;
        float a = angle - PI / 2.0f + PI * ((float)i + 0.5f) / (float)count;

        if (!has_room()) return;
        e = spawn_enemy_ptr(EN_AFOGADO, around_focus(a, event_ring()), false);
        if (e)
        {
            e->timer = 0.0f;   // O relógio do cuspe parte igual, então atiram juntos
            sv_run.special_alive[SV_SPECIAL_AFOGADO]++;
        }
    }
}

// Solta o passo da formação. O lado muda a cada passo (cerca de 120 graus), para as paredes e os grupos virem de lados diferentes.
static void event_run_step(const SvEventState *ev, int step)
{
    float angle = ev->angle + (float)step * 2.1f;
    int slot = sv_act_slot(sv_run.act_number);
    bool early = sv_act_cycle(sv_run.act_number) == 1 && slot <= 1;

    switch (ev->id)
    {
    case EV_CAIXA: event_caixa(angle); break;
    case EV_PAREDE:
        if (!(early && step >= 2)) event_parede(angle);   // 2 paredes no ato II, 3 nos outros
        break;
    case EV_ALUCINACOES:
        if (!(early && step >= 3)) event_alucinacoes(angle);   // 3 grupos no ato II, 4 nos outros
        break;
    case EV_CRACHAS: event_crachas(angle); break;
    case EV_RESPOSTA: event_resposta(angle); break;
    case EV_MARE: event_mare(angle); break;
    default: break;
    }
}

bool sv_event_truth_info(int *phase, float *warn, float *flip_in, bool *grace)
{
    for (int i = 0; i < SV_MAX_EVENTS; i++)
    {
        const SvEventState *ev = &sv_run.events[i];

        if (!ev->alive || ev->id != EV_TABELA) continue;
        if (phase) *phase = sv_truth_phase(ev->truth_start, ev->elapsed);
        if (warn) *warn = ev->warn > 0.0f ? ev->warn : 0.0f;
        if (flip_in) *flip_in = sv_truth_flip_in(ev->elapsed);
        if (grace) *grace = sv_truth_in_grace(ev->elapsed);
        return true;
    }
    return false;
}

// Tabela-Verdade: quem está numa casa F, passada a folga da inversão, perde uma parte da vida máxima a cada 0,7 s
static void truth_event_update(SvEventState *ev, float dt)
{
    int phase = sv_truth_phase(ev->truth_start, ev->elapsed);

    for (int k = 0; k < sv_target_count() && k < 2; k++)
    {
        Vector2 pos;

        if (ev->truth_tick[k] > 0.0f) ev->truth_tick[k] -= dt;
        if (sv_truth_in_grace(ev->elapsed) || !sv_target_alive(k) || ev->truth_tick[k] > 0.0f) continue;
        pos = sv_target_pos(k);
        if (sv_truth_cell_true(sv_truth_cell_of(pos.x), sv_truth_cell_of(pos.y), phase)) continue;
        ev->truth_tick[k] = SV_TRUTH_TICK;
        sv_medicao_causa(SV_CAUSA_CHEFE_GOLPE, BOSS_RENE);
        sv_hurt_target(k, sv_boss_hit_on_max_hp(sv_boss_hit_damage(sv_ajuste(AJ_VERDADE_DANO)), sv_target_max_hp(k)), EFF_NONE, 0.0f);
    }
}

// Quantos eventos estão avisando ou em andamento.
int sv_event_active_count(void)
{
    int count = 0;

    for (int i = 0; i < SV_MAX_EVENTS; i++)
    {
        if (sv_run.events[i].alive) count++;
    }
    return count;
}

static const SvEventState *event_at(int index)
{
    if (index < 0) return NULL;
    for (int i = 0; i < SV_MAX_EVENTS; i++)
    {
        if (!sv_run.events[i].alive) continue;
        if (index-- == 0) return &sv_run.events[i];
    }
    return NULL;
}

const char *sv_event_name_at(int index)
{
    const SvEventState *ev = event_at(index);

    return ev ? sv_event_title((SvEventId)ev->id) : "";
}

float sv_event_warning_left(int index)
{
    const SvEventState *ev = event_at(index);

    return ev && ev->warn > 0.0f ? ev->warn : 0.0f;
}

float sv_event_time_left(int index)
{
    const SvEventState *ev = event_at(index);
    float left;

    if (!ev) return 0.0f;
    left = sv_event_duration((SvEventId)ev->id) - ev->elapsed;
    return left > 0.0f ? left : 0.0f;
}

Vector2 sv_event_origin(int index)
{
    const SvEventState *ev = event_at(index);

    return ev ? around_focus(ev->angle, event_ring()) : sv_duo_focus();
}

int sv_event_marks(int index, SvEventMark *out, int max)
{
    const SvEventState *ev = event_at(index);
    int n = 0;
    int steps;
    float ring;

    if (!ev || !out || max <= 0) return 0;
    steps = sv_event_steps((SvEventId)ev->id);
    ring = event_ring();

    for (int step = ev->step; step < steps; step++)
    {
        float seconds = ev->warn > 0.0f ? ev->warn + sv_event_step_time((SvEventId)ev->id, step) : sv_event_step_time((SvEventId)ev->id, step) - ev->elapsed;
        float angle = ev->angle + (float)step * 2.1f;
        Vector2 origin = around_focus(angle, ring);
        Vector2 toward = direction_of(origin, sv_duo_focus());
        SvEventMark m = {0};
        bool early = sv_act_cycle(sv_run.act_number) == 1 && sv_act_slot(sv_run.act_number) <= 1;

        // Durante o aviso todos os grupos aparecem; depois dele, só o que nasce no próximo segundo
        if (ev->warn <= 0.0f && seconds > SV_EVENT_MARK_LEAD) continue;
        if (seconds < 0.0f) seconds = 0.0f;
        m.seconds = seconds;
        m.step = step;
        m.strong = step == ev->step;

        switch (ev->id)
        {
        case EV_CAIXA:
        {
            float opening = 0.95f;
            int dots = 14;

            for (int i = 0; i < dots && n < max; i++)
            {
                SvEventMark d = m;
                float a = angle + opening / 2.0f + (2.0f * PI - opening) * ((float)i / (float)(dots - 1));

                d.pos = around_focus(a, ring);
                d.radius = 16.0f;
                out[n++] = d;
            }
            continue;
        }
        case EV_PAREDE:
            if (early && step >= 2) continue;   // O ato II só solta duas paredes
            m.kind = 1;
            m.pos = origin;
            m.heading = atan2f(toward.y, toward.x);
            m.half_length = 4.0f * 40.0f + 12.0f;
            break;
        case EV_ALUCINACOES:
            if (early && step >= 3) continue;   // O ato II só solta três grupos
            m.pos = around_focus(angle, ring * 0.9f);
            m.radius = 62.0f;
            break;
        case EV_CRACHAS:
            m.kind = 2;
            m.pos = around_focus(angle, ring * CRACHA_RING);
            toward = direction_of(m.pos, sv_duo_focus());
            m.heading = atan2f(toward.y, toward.x);
            m.half_length = ((float)(scaled_count(EN_CRACHA, 4) - 1) / 2.0f) * CRACHA_SPACING + 16.0f;
            break;
        case EV_RESPOSTA:
            m.pos = around_focus(angle, ring * RESPOSTA_RING);
            m.radius = 72.0f;
            break;
        case EV_MARE:
        {
            int count = mare_count();

            for (int i = 0; i < count && n < max; i++)
            {
                SvEventMark d = m;
                float a = angle - PI / 2.0f + PI * ((float)i + 0.5f) / (float)count;

                d.pos = around_focus(a, ring);
                d.radius = 18.0f;
                out[n++] = d;
            }
            continue;
        }
        default:
            continue;
        }
        if (n < max) out[n++] = m;
    }
    return n;
}

float sv_eco_cooldown(void)
{
    return sv_run.eco_cooldown > 0.0f ? sv_run.eco_cooldown : 0.0f;
}

// O fluxo base cai para a metade enquanto algum evento solta inimigos (o aviso ainda não conta; a Tabela-Verdade não solta, então não corta)
static float event_flux(void)
{
    for (int i = 0; i < SV_MAX_EVENTS; i++)
    {
        if (sv_run.events[i].alive && sv_run.events[i].warn <= 0.0f && sv_event_cuts_flux(sv_run.events[i].id)) return sv_ajuste(AJ_EVENTO_FLUXO);
    }
    return 1.0f;
}

// Marca o evento no primeiro lugar livre e devolve se coube. O aviso aparece no banner.
static bool event_start(int id, float angle)
{
    for (int i = 0; i < SV_MAX_EVENTS; i++)
    {
        SvEventState *ev = &sv_run.events[i];

        if (ev->alive) continue;
        memset(ev, 0, sizeof(*ev));
        ev->alive = true;
        ev->id = id;
        ev->warn = SV_EVENT_WARNING;
        ev->angle = angle;
        ev->truth_start = sv_rand() < 0.5f ? 0 : 1;
        return true;
    }
    return false;
}

// Aviso na tela: o nome do evento, ou os dois nomes quando vêm juntos (se couberem; senão "EVENTO DUPLO")
static void event_announce(void)
{
    static char text[80];

    if (sv_event_active_count() >= 2)
    {
        snprintf(text, sizeof(text), "%s + %s", sv_event_name_at(0), sv_event_name_at(1));
        sv_banner(strlen(text) <= 34 ? text : "EVENTO DUPLO", SV_EVENT_WARNING);
    }
    else
    {
        sv_banner(sv_event_name_at(0), SV_EVENT_WARNING);
    }
    sv_sfx(SND_novoAto);
}

void sv_cheat_event(int event)
{
    if (event < 0 || event >= EV_COUNT) return;
    sv_run.cheated = true;
    if (event_start(event, sv_rand() * 2.0f * PI)) event_announce();
}

// Sorteia um evento da lista do ato, fora os já escolhidos agora e o último do ato (se sobrar outro).
static int event_pick(unsigned mask, unsigned taken)
{
    unsigned pool = mask & ~taken;
    unsigned fresh;
    int count = 0, roll;

    if (sv_run.event_last >= 0 && (pool & ~(1u << sv_run.event_last)) != 0u) pool &= ~(1u << sv_run.event_last);
    fresh = pool != 0u ? pool : mask;
    for (int i = 0; i < EV_COUNT; i++) count += (fresh >> i) & 1u;
    if (count == 0) return EV_CAIXA;
    roll = (int)(sv_rand() * (float)count);
    for (int i = 0; i < EV_COUNT; i++)
    {
        if (!((fresh >> i) & 1u)) continue;
        if (roll-- == 0) return i;
    }
    return EV_CAIXA;
}

// Começo do ato (e da partida): marca os horários dos 2 eventos e os relógios dos especiais. Nada solto ainda.
static void act_spawns_reset(void)
{
    float first_delay[SV_SPECIAL_COUNT] = {10.0f, 25.0f, 0.0f};

    memset(sv_run.events, 0, sizeof(sv_run.events));
    sv_run.calm_warned = false;
    sv_run.event_launched = 0;
    sv_run.event_last = -1;
    for (int i = 0; i < SV_EVENTS_PER_ACT; i++)
    {
        sv_run.event_time[i] = sv_event_trigger_time_for_act(sv_run.act_number, i) + sv_rand_range(-SV_EVENT_JITTER, SV_EVENT_JITTER);
    }
    for (int k = 0; k < SV_SPECIAL_COUNT; k++)
    {
        sv_run.special_timer[k] = first_delay[k] > 0.0f ? first_delay[k] : sv_rand_range(sv_special_interval_min((SvSpecialId)k), sv_special_interval_max((SvSpecialId)k));
        sv_run.special_alive[k] = 0;
    }
    sv_run.special_scan = 0.0f;
}

// Os eventos do ato com os ajustes: sai quem foi desligado ou tem o inimigo desligado ou atrasado; entra quem teve o inimigo adiantado
static unsigned adjusted_event_mask(int act)
{
    static const int owner[EV_COUNT] = {EN_CHAMADO, EN_DADO, EN_ALUCINACAO, EN_CRACHA, EN_AUTORESPOSTA, EN_AFOGADO, -1};
    unsigned mask = sv_event_mask(act);

    for (int i = 0; i < EV_COUNT; i++)
    {
        int type = owner[i];
        bool on = (mask >> i) & 1u;

        if (type >= 0)
        {
            on = (on || enemy_early(type, act)) && enemy_debuted(type, act) && sv_ajuste_target(sv_ajuste_id_inimigo(type, AJ_EN_QUANTIDADE)) > 0.0f;
        }
        if (!sv_ajuste_evento_ligado(i)) on = false;
        mask = on ? mask | (1u << i) : mask & ~(1u << i);
    }
    return mask;
}

// Dispara os eventos do ato nos horários marcados e toca os que estão em andamento.
static void update_events(float dt)
{
    // Sem eventos na luta com o chefe: o que estava marcado acaba aqui (o que já nasceu fica)
    if (sv_run.boss.active)
    {
        memset(sv_run.events, 0, sizeof(sv_run.events));
        sv_run.event_launched = SV_EVENTS_PER_ACT;
        return;
    }

    if (!sv_run.cheats[CHEAT_NO_SPAWN] && sv_run.event_launched < SV_EVENTS_PER_ACT && sv_run.event_launched < sv_ajuste_inteiro(AJ_EVENTOS_ATO) && sv_event_active_count() == 0 &&
        sv_act_elapsed() >= sv_run.event_time[sv_run.event_launched])
    {
        unsigned mask = adjusted_event_mask(sv_run.act_number);
        unsigned taken = 0u;
        int together = sv_event_simultaneous(sv_act_cycle(sv_run.act_number));
        float angle = sv_rand() * 2.0f * PI;

        for (int i = 0; i < together && mask != 0u; i++)   // Sem evento ligado, o horário passa em branco
        {
            int id = event_pick(mask, taken);

            taken |= 1u << id;
            event_start(id, angle + (float)i * PI);   // Dois juntos vêm de lados opostos
            sv_run.event_last = id;
        }
        sv_run.event_launched++;
        if (mask != 0u) event_announce();
    }

    for (int i = 0; i < SV_MAX_EVENTS; i++)
    {
        SvEventState *ev = &sv_run.events[i];
        int steps;

        if (!ev->alive) continue;
        if (ev->warn > 0.0f)
        {
            ev->warn -= dt;
            if (ev->warn > 0.0f) continue;
            ev->elapsed = -ev->warn;   // O resto do quadro já conta como evento
            ev->warn = 0.0f;
        }
        else
        {
            ev->elapsed += dt;
        }

        if (ev->id == EV_TABELA) truth_event_update(ev, dt);
        steps = sv_event_steps((SvEventId)ev->id);
        while (ev->step < steps && ev->elapsed >= sv_event_step_time((SvEventId)ev->id, ev->step))
        {
            event_run_step(ev, ev->step);
            ev->step++;
        }
        if (ev->elapsed >= sv_event_duration((SvEventId)ev->id)) ev->alive = false;
    }
}

// Especiais: cada um tem um teto de vivos e um intervalo entre um e outro, e só nasce no ato em que estreia.
static void update_specials(float dt)
{
    float pace = (sv_run.boss.active ? sv_ajuste(AJ_ONDA_CHEFE) : 1.0f) * sv_ajuste(AJ_ONDA_RITMO);   // Como o fluxo base, na luta com o chefe vem bem menos

    if (sv_run.cheats[CHEAT_NO_SPAWN]) return;
    if (sv_calm_before_iara(sv_run.act_number, sv_act_elapsed())) return;   // Calmaria antes da IARA: nenhum especial novo

    sv_run.special_scan -= dt;
    if (sv_run.special_scan <= 0.0f)
    {
        sv_run.special_scan = 0.25f;
        for (int k = 0; k < SV_SPECIAL_COUNT; k++) sv_run.special_alive[k] = 0;
        for (int i = 0; i < SV_MAX_ENEMIES; i++)
        {
            const SvEnemy *e = &sv_run.enemies[i];

            if (!e->alive) continue;
            for (int k = 0; k < SV_SPECIAL_COUNT; k++)
            {
                if (e->type == special_types[k]) sv_run.special_alive[k]++;
            }
        }
    }

    for (int k = 0; k < SV_SPECIAL_COUNT; k++)
    {
        int type = special_types[k];
        float amount = sv_ajuste_inimigo(type, AJ_EN_QUANTIDADE);
        Vector2 origin;

        if (!sv_special_in_act((SvSpecialId)k, sv_run.act_number) && !enemy_early(type, sv_run.act_number)) continue;
        if (amount <= 0.0f || !enemy_debuted(type, sv_run.act_number) || !spawn_allowed(type)) continue;
        if (sv_run.special_timer[k] > 0.0f) sv_run.special_timer[k] -= dt * pace * amount;
        if (sv_run.special_timer[k] > 0.0f) continue;
        // Os especiais têm uma reserva acima do limite do enxame: com o mapa cheio de comuns eles ainda nascem
        if (sv_run.special_alive[k] >= special_cap_now(k) || !has_room_special()) continue;

        spawn_ring_position(800.0f + sv_rand() * 60.0f, &origin);
        sv_spawn_enemy_at(special_types[k], origin, false);
        sv_run.special_alive[k]++;
        sv_run.special_timer[k] = sv_rand_range(sv_special_interval_min((SvSpecialId)k), sv_special_interval_max((SvSpecialId)k));
        if (special_types[k] == EN_AUDITOR) sv_sfx(SND_auditorPassos);
    }
}

// Ato I (passo 18): garante o mínimo de inimigos em tela, repondo aos poucos (SV_START_REFILL_RATE por segundo).
// Fora da luta com o chefe e sem o cheat de não nascer. O mínimo e o teto crescem na dupla.
static void refill_start_enemies(float dt)
{
    float duo = sv_run.duo ? sv_ajuste(AJ_DUPLA_INIMIGOS) : 1.0f;
    int minimum = (int)((float)sv_start_min_alive(sv_run.act_number, sv_act_elapsed()) * duo * sv_ajuste(AJ_INIMIGO_QUANTIDADE) * mix_amount());

    if (!sv_start_flow(sv_run.act_number) || sv_run.boss.active || sv_run.cheats[CHEAT_NO_SPAWN] || sv_run.enemy_count >= minimum)
    {
        sv_run.refill_accumulator = 0.0f;
        return;
    }
    sv_run.refill_accumulator += SV_START_REFILL_RATE * dt;
    while (sv_run.refill_accumulator >= 1.0f && sv_run.enemy_count < minimum && sv_run.enemy_count < enemy_limit())
    {
        sv_run.refill_accumulator -= (float)spawn_event();
    }
    if (sv_run.refill_accumulator > 2.0f) sv_run.refill_accumulator = 2.0f;
}

// XP que não coube no chão vai direto a quem está de pé e mais perto (na dupla, os dois ganham, como num chip pego)
static void credit_xp(Vector2 near, float value)
{
    int target = sv_duo_nearest(near);
    SvPlayer *p;

    if (target < 0) target = 0;
    p = sv_duo_player(target);
    if (sv_run.duo) value *= sv_ajuste(AJ_DUPLA_XP);
    p->xp += value * p->xp_mult * sv_ajuste(AJ_XP);
    if (sv_run.duo)
    {
        SvPlayer *other = sv_duo_player(1 - target);

        other->xp += value * other->xp_mult * sv_ajuste(AJ_XP);
    }
}

// Cura contínua (regeneração, enfermeira do Colega de Plantão e abates): tira do balde, que enche pelo teto de
// 2% da vida máxima por segundo. Devolve a vida que de fato voltou. Marmita do chão e cartas não passam por aqui.
static float heal_continuous(SvPlayer *p, float amount)
{
    float missing = p->max_hp - p->hp;
    float given;

    if (missing <= 0.0f) return 0.0f;
    given = sv_heal_bucket_take(&p->heal_bucket, amount < missing ? amount : missing);
    p->hp += given;
    return given;
}

int sv_coin_drop_chance(void)
{
    return 7 + sv_run.act + (int)lroundf(passive_gain(P_SORTE, 1.0f)) + sv_run.player.coin_luck;   // base 7% (era 4% antes do passo 30)
}

static void kill_enemy(SvEnemy *e)
{
    float coin_chance = (float)sv_coin_drop_chance() * sv_ajuste(AJ_CHANCE_MOEDA);   // Ajustes remotos: em %, o padrão é 1,0

    e->alive = false;
    sv_run.enemy_count--;
    sv_run.kills++;
    sv_run.player.stats.kills++;   // Dupla: quem está em cena é o dono do tiro, da área ou do golpe
    if (!e->fake)
    {
        int level = sv_enemy_level(e->type);

        // Pontuação: o abate vale pelo nível do inimigo, e o dobro na Hora Extra (do ato VI em diante)
        if (level >= 1 && level <= SV_SCORE_LEVELS)
        {
            if (sv_run.act_number >= SV_OVERTIME_FIRST_ACT) sv_run.score_extra_kills[level - 1]++;
            else sv_run.score_kills[level - 1]++;
        }
    }

    // Nicollas: a cada tantos chamados atendidos, recupera um pouco de vida
    if (!e->fake && sv_run.player.kill_heal_every > 0 && ++sv_run.player.kills_since_heal >= sv_run.player.kill_heal_every)
    {
        sv_run.player.kills_since_heal = 0;
        heal_continuous(&sv_run.player, sv_run.player.kill_heal);
    }

    sv_spawn_fx(FX_DEATH, e->pos, 0.35f, 1.0f);

    if (e->fake) return;

    if (e->type == EN_CHAMADO) sv_sfx(SND_chamadoMorre);
    // Cada chip vale o dobro do XP do inimigo; os mais fracos nem sempre soltam um
    if (sv_enemy_level(e->type) >= SV_STRONG_ENEMY || (int)(sv_rand() * 100.0f) < sv_ajuste_inteiro(AJ_XP_CHIP))
        sv_add_gem(e->pos, 0, (float)(enemy_stats[e->type].xp * 2) * SV_CHIP_XP_MULT * sv_ajuste_inimigo(e->type, AJ_EN_XP) * (e->type == EN_CHAMADO ? sv_chamado_xp_mult(e->tier) : 1.0f));   // Passos 37 e 39: +50% de XP por chip (atos de 2:00 e menos inimigos vivos)

    if (e->type == EN_AUTORESPOSTA)
    {
        sv_sfx(SND_autoRespostaDivide);
        int minis = enemy_debuted(EN_MINI, sv_run.act_number) ? (int)(2.0f * sv_ajuste_inimigo(EN_MINI, AJ_EN_QUANTIDADE) + 0.5f) : 0;   // 2 no padrão

        for (int i = 0; i < minis; i++) sv_spawn_enemy_at(EN_MINI, Vector2Add(e->pos, (Vector2){(i % 2 ? 12.0f : -12.0f) * (float)(1 + i / 2), 0.0f}), false);
    }

    if (e->type == EN_AUDITOR)
    {
        // Devolve ao chão tudo o que recolheu, com bônus, em chips espalhados, e solta moedas (não dá mais nível)
        float refund = sv_auditor_refund(e->carried);
        int pieces = e->chips > 0 ? 1 + (e->chips / 3 < 11 ? e->chips / 3 : 11) : 0;
        int coins = 3 + (e->chips / 10 < 5 ? e->chips / 10 : 5);

        for (int i = 0; i < pieces; i++)
        {
            float angle = 2.0f * PI * (float)i / (float)pieces;
            float radius = 14.0f + sv_rand() * 26.0f;

            if (!sv_add_gem(Vector2Add(e->pos, (Vector2){cosf(angle) * radius, sinf(angle) * radius}), 0, refund / (float)pieces)) credit_xp(e->pos, refund / (float)pieces);
        }
        for (int i = 0; i < coins; i++)
        {
            sv_add_gem(Vector2Add(e->pos, (Vector2){sv_rand_range(-24, 24), sv_rand_range(-24, 24)}), 1, 1.0f);
        }
    }
    else if (sv_rand() * 100.0f < coin_chance)
    {
        sv_add_gem(Vector2Add(e->pos, (Vector2){8, 4}), 1, 1.0f);
    }
    else if (sv_enemy_level(e->type) >= SV_STRONG_ENEMY && sv_rand() * 1000.0f < (float)sv_heal_drop_chance(sv_curve_seconds(sv_run.act_number, sv_act_elapsed()), (int)lroundf(passive_gain(P_SORTE, 1.0f))) * sv_ajuste(AJ_CHANCE_CURA))
    {
        sv_add_gem(Vector2Add(e->pos, (Vector2){-8, 4}), 2, 25.0f);
    }
}

// Dano por poder: o poder que está causando dano agora (-1 = Outros). Quem dispara (ou cria a área) o guarda no tiro e na área.
// Relatório: também a origem do golpe que vem a seguir.
static int damage_source = -1;
static int hit_kind = SV_HIT_NONE, hit_id = 0;

void sv_hit_cause(int kind, int id)
{
    hit_kind = kind;
    hit_id = id;
}

void sv_credit_damage(float amount)
{
    SvPlayerStats *st = &sv_run.player.stats;   // Dupla: quem está em cena é o dono do golpe

    if (amount <= 0.0f) return;
    st->damage_dealt += amount;
    if (damage_source >= 0 && damage_source < W_COUNT) st->weapon_damage[damage_source] += amount;
    else st->other_damage += amount;
}

const char *sv_killer_name(const SvPlayerStats *stats)
{
    if (stats->killed_by_kind == SV_HIT_ENEMY) return sv_enemy_name(stats->killed_by_id);
    if (stats->killed_by_kind == SV_HIT_BOSS) return sv_boss_name(stats->killed_by_id);
    return NULL;
}

static void damage_enemy(SvEnemy *e, float damage, Vector2 from, float knockback)
{
    if (!e->alive) return;

    if (e->fake)
    {
        sv_sfx(SND_alucinacaoSome);
        kill_enemy(e);
        return;
    }

    // Acertar o Eco durante o aviso cancela o puxão
    if (e->type == EN_ECO && e->warn > 0.0f)
    {
        e->warn = 0.0f;
        sv_spawn_fx(FX_FLASH, e->pos, 0.2f, 0.6f);
    }

    bool crit = false;
    float dealt;

    damage *= sv_run.player.dmg_mult * sv_ajuste(AJ_JOGADOR_DANO);
    if (sv_run.player.crit_chance > 0.0f && sv_rand() < sv_run.player.crit_chance)
    {
        damage *= sv_ajuste(AJ_CRITICO_DANO);
        crit = true;
    }
    if (sv_run.cheats[CHEAT_ONE_HIT]) damage *= 1000.0f;
    dealt = fminf(damage, fmaxf(e->hp, 0.0f));
    sv_credit_damage(dealt);   // O mesmo valor do número na tela: a soma dos números bate com o relatório
    sv_spawn_damage_text(e->pos, dealt, (int)(e - sv_run.enemies), crit);
    e->hp -= damage;
    e->hurt_flash = 0.1f;
    sv_sfx(SND_acertaInimigo);

    if (e->type != EN_AUDITOR && knockback > 0.0f)
    {
        e->vel = Vector2Add(e->vel, Vector2Scale(direction_of(from, e->pos), knockback));
    }

    if (e->hp <= 0.0f) kill_enemy(e);
}

// -----------------------------------------------------------------------------
// Jogador
// -----------------------------------------------------------------------------

static void vera_release(SvWeapon *w);

// Feedback Imediato (Baudel): o golpe zera a recarga de todos os poderes, que disparam no próximo passo do jogo.
// A Vera Fischer fica de fora: ela é defesa, não golpe, e reiniciá-la seria um escudo de graça.
static void feedback_trigger(SvPlayer *p)
{
    if (!sv_feedback_ready(p->feedback_every, p->feedback_timer)) return;
    p->feedback_timer = p->feedback_every;
    p->feedback_flash = 0.9f;
    for (int i = 0; i < p->weapon_count; i++)
    {
        if (p->weapons[i].id != W_VERA) p->weapons[i].cooldown = 0.0f;
    }
}

void sv_hurt_player(float amount, int effect, float effect_time)
{
    SvPlayer *p = &sv_run.player;
    float damage;
    int cause_kind = hit_kind, cause_id = hit_id;

    sv_medicao_golpe_inicio();   // A causa declarada é deste golpe, mesmo que ele seja bloqueado logo abaixo
    hit_kind = SV_HIT_NONE;   // A origem vale só para este golpe, mesmo que ele seja anulado
    if (sv_run.cheats[CHEAT_GOD]) return;
    if (p->invulnerable > 0.0f || sv_run.phase != SV_PLAYING || p->down) return;

    // Vera Fischer: o golpe é verdadeiro (V) e o dano é falso (F), então o resultado é falso: V -> F = F
    {
        SvWeapon *vera = find_weapon(W_VERA);

        if (vera && vera->cooldown <= 0.0f)
        {
            vera_release(vera);
            return;
        }
    }

    // Função Pura (Danilo): sem efeitos colaterais, o golpe não muda o estado do jogador
    if (p->pure_every > 0.0f && p->pure_timer <= 0.0f)
    {
        p->pure_timer = p->pure_every;
        p->pure_flash = 0.9f;
        p->invulnerable = sv_ajuste(AJ_INVULNERAVEL);
        sv_spawn_fx(FX_FLASH, p->pos, 0.25f, 1.0f);
        sv_sfx(SND_novaconversa);
        return;
    }

    damage = sv_damage_after_armor(amount, p->armor);   // Armadura em %, com teto de 50% de redução

    p->hp -= damage;
    sv_boss_player_hit(sv_run.active);   // Levar um golpe interrompe o terminal da IARA
    sv_medicao_dano(damage);
    if (p->hp <= 0.0f && cause_kind != SV_HIT_NONE)
    {
        p->stats.killed_by_kind = cause_kind;
        p->stats.killed_by_id = cause_id;
    }
    p->invulnerable = sv_ajuste(AJ_INVULNERAVEL);
    p->hurt_flash = 0.25f;
    sv_run.shake = 0.15f;
    sv_sfx(SND_dano);
    feedback_trigger(p);   // Só chega aqui um golpe de verdade: o anulado (Vera, Função Pura) já saiu acima

    if (effect == EFF_SLOW && effect_time > p->slow) p->slow = effect_time;
    if (effect == EFF_ROOT && effect_time > p->root) p->root = effect_time;
    if (effect == EFF_INVERT && effect_time > p->invert) p->invert = effect_time;
}

void sv_apply_status(int effect, float effect_time)
{
    SvPlayer *p = &sv_run.player;

    if (p->down) return;
    if (effect == EFF_SLOW && effect_time > p->slow) p->slow = effect_time;
    if (effect == EFF_ROOT && effect_time > p->root) p->root = effect_time;
    if (effect == EFF_INVERT && effect_time > p->invert) p->invert = effect_time;
}

bool sv_target_still(int index)
{
    return !sv_duo_player(index)->moving;
}

float sv_target_root(int index)
{
    return sv_duo_player(index)->root;
}

void sv_target_release(int index)
{
    sv_duo_player(index)->root = 0.0f;
}

int sv_target_count(void)
{
    return sv_duo_count();
}

bool sv_target_alive(int index)
{
    return sv_duo_standing(index);
}

Vector2 sv_target_pos(int index)
{
    return sv_duo_player(index)->pos;
}

float sv_target_max_hp(int index)
{
    return sv_duo_player(index)->max_hp;
}

void sv_hurt_target(int index, float amount, int effect, float effect_time)
{
    int was = sv_run.active;

    sv_duo_use(index);
    sv_hurt_player(amount, effect, effect_time);
    sv_duo_use(was);
}

void sv_apply_status_to(int index, int effect, float effect_time)
{
    int was = sv_run.active;

    sv_duo_use(index);
    sv_apply_status(effect, effect_time);
    sv_duo_use(was);
}

// -----------------------------------------------------------------------------
// Alvos
// -----------------------------------------------------------------------------

typedef struct
{
    bool found;
    bool is_boss;
    SvEnemy *enemy;
    Vector2 pos;
} Target;

static bool id_listed(unsigned id, const unsigned *list, int count)
{
    for (int i = 0; i < count; i++)
    {
        if (list[i] == id) return true;
    }
    return false;
}

static Target nearest_target(Vector2 from, float max_distance, const unsigned *skip, int skip_count)
{
    Target best = {0};
    float best_distance = max_distance;

    for (int i = 0; i < SV_MAX_ENEMIES; i++)
    {
        SvEnemy *e = &sv_run.enemies[i];
        float d;

        if (!e->alive || id_listed(e->id, skip, skip_count)) continue;
        d = Vector2Distance(from, e->pos);
        if (d < best_distance)
        {
            best_distance = d;
            best.found = true;
            best.is_boss = false;
            best.enemy = e;
            best.pos = e->pos;
        }
    }

    if (sv_run.boss.active && !id_listed(0xB055u, skip, skip_count))
    {
        float d = Vector2Distance(from, sv_run.boss.pos) - sv_run.boss.radius;

        if (d < best_distance)
        {
            best.found = true;
            best.is_boss = true;
            best.enemy = NULL;
            best.pos = sv_run.boss.pos;
        }
    }

    return best;
}

bool sv_aim_point(Vector2 from, float max_distance, Vector2 *pos)
{
    Target t = nearest_target(from, max_distance, NULL, 0);

    if (!t.found) return false;
    if (pos) *pos = t.pos;
    return true;
}

// O alvo mais distante dentro do alcance (as cópias da Alucinação não contam)
static Target farthest_target(Vector2 from, float max_distance, const unsigned *skip, int skip_count)
{
    Target best = {0};
    float best_distance = -1.0f;

    for (int i = 0; i < SV_MAX_ENEMIES; i++)
    {
        SvEnemy *e = &sv_run.enemies[i];
        float d;

        if (!e->alive || e->fake || id_listed(e->id, skip, skip_count)) continue;
        d = Vector2Distance(from, e->pos);
        if (d <= max_distance && d > best_distance)
        {
            best_distance = d;
            best.found = true;
            best.is_boss = false;
            best.enemy = e;
            best.pos = e->pos;
        }
    }

    if (sv_run.boss.active && !id_listed(0xB055u, skip, skip_count))
    {
        float d = Vector2Distance(from, sv_run.boss.pos);

        if (d - sv_run.boss.radius <= max_distance && d > best_distance)
        {
            best.found = true;
            best.is_boss = true;
            best.enemy = NULL;
            best.pos = sv_run.boss.pos;
        }
    }

    return best;
}

// O alvo com mais vida dentro do alcance: o chefe, se estiver perto, ou o inimigo mais resistente
static Target strongest_target(Vector2 from, float max_distance, const unsigned *skip, int skip_count)
{
    Target best = {0};
    float best_hp = -1.0f;

    for (int i = 0; i < SV_MAX_ENEMIES; i++)
    {
        SvEnemy *e = &sv_run.enemies[i];

        if (!e->alive || e->fake || id_listed(e->id, skip, skip_count)) continue;
        if (Vector2Distance(from, e->pos) > max_distance) continue;
        if (e->hp > best_hp)
        {
            best_hp = e->hp;
            best.found = true;
            best.is_boss = false;
            best.enemy = e;
            best.pos = e->pos;
        }
    }

    if (sv_run.boss.active && !id_listed(0xB055u, skip, skip_count) && Vector2Distance(from, sv_run.boss.pos) - sv_run.boss.radius <= max_distance)
    {
        best.found = true;
        best.is_boss = true;
        best.enemy = NULL;
        best.pos = sv_run.boss.pos;
    }

    return best;
}

// O chefe como alvo, quando ele está perto o bastante para este poder: a multidão em volta não o protege da mira
static Target boss_first(int weapon, Vector2 from, const unsigned *skip, int skip_count)
{
    Target t = {0};
    float reach = sv_ajuste_habilidade(weapon, AJ_HB_CHEFE);

    if (reach <= 0.0f || !sv_run.boss.active || id_listed(0xB055u, skip, skip_count)) return t;
    if (Vector2Distance(from, sv_run.boss.pos) - sv_run.boss.radius > reach) return t;
    t.found = true;
    t.is_boss = true;
    t.pos = sv_run.boss.pos;
    return t;
}

// O alvo de um poder: o chefe, se estiver perto (boss_first), senão o inimigo mais próximo
static Target weapon_target(int weapon, Vector2 from, float max_distance, const unsigned *skip, int skip_count)
{
    Target t = boss_first(weapon, from, skip, skip_count);

    return t.found ? t : nearest_target(from, max_distance, skip, skip_count);
}

// Onde cai a próxima área: a primeira em cima do chefe, se ele estiver perto, e as outras na maior aglomeração
static bool densest_spot(Vector2 from, float range, float radius, const Vector2 *avoid, int avoid_count, Vector2 *out);
static bool weapon_spot(int weapon, Vector2 from, float range, float radius, const Vector2 *avoid, int avoid_count, Vector2 *out)
{
    Target t = avoid_count == 0 ? boss_first(weapon, from, NULL, 0) : (Target){0};

    if (!t.found) return densest_spot(from, range, radius, avoid, avoid_count, out);
    *out = t.pos;
    return true;
}

// Mapa de Calor: o ponto com mais inimigos em volta (dentro do raio), longe dos mapas já escolhidos.
// O chefe conta como cinco inimigos, para o mapa preferir ficar em cima dele.
static bool densest_spot(Vector2 from, float range, float radius, const Vector2 *avoid, int avoid_count, Vector2 *out)
{
    float best_score = 0.0f;

    for (int i = -1; i < SV_MAX_ENEMIES; i++)
    {
        Vector2 center;
        float score = 0.0f;
        bool taken = false;

        if (i < 0)
        {
            if (!sv_run.boss.active) continue;
            center = sv_run.boss.pos;
        }
        else
        {
            if (!sv_run.enemies[i].alive || sv_run.enemies[i].fake) continue;
            center = sv_run.enemies[i].pos;
        }
        if (Vector2Distance(from, center) > range) continue;
        for (int k = 0; k < avoid_count; k++)
        {
            if (Vector2Distance(center, avoid[k]) < radius * 1.5f) taken = true;
        }
        if (taken) continue;

        for (int j = 0; j < SV_MAX_ENEMIES; j++)
        {
            if (sv_run.enemies[j].alive && !sv_run.enemies[j].fake && Vector2Distance(center, sv_run.enemies[j].pos) < radius) score += 1.0f;
        }
        if (sv_run.boss.active && Vector2Distance(center, sv_run.boss.pos) < radius + sv_run.boss.radius) score += 5.0f;

        if (score > best_score)
        {
            best_score = score;
            *out = center;
        }
    }
    return best_score > 0.0f;
}

static void damage_target(const Target *target, float damage, Vector2 from, float knockback)
{
    if (!target->found) return;
    if (target->is_boss) sv_damage_boss(damage * sv_run.player.dmg_mult * sv_ajuste(AJ_JOGADOR_DANO));
    else damage_enemy(target->enemy, damage, from, knockback);
}

// -----------------------------------------------------------------------------
// Armas
// -----------------------------------------------------------------------------

static SvShot *new_shot(void)
{
    for (int i = 0; i < SV_MAX_SHOTS; i++)
    {
        if (!sv_run.shots[i].alive)
        {
            memset(&sv_run.shots[i], 0, sizeof(SvShot));
            sv_run.shots[i].alive = true;
            sv_run.shots[i].owner = sv_run.active;
            sv_run.shots[i].weapon = damage_source;
            return &sv_run.shots[i];
        }
    }
    return NULL;
}

static SvZone *new_zone(void)
{
    for (int i = 0; i < SV_MAX_ZONES; i++)
    {
        if (!sv_run.zones[i].alive)
        {
            memset(&sv_run.zones[i], 0, sizeof(SvZone));
            sv_run.zones[i].alive = true;
            sv_run.zones[i].owner = sv_run.active;
            sv_run.zones[i].weapon = damage_source;
            return &sv_run.zones[i];
        }
    }
    return NULL;
}

// Vera Fischer: solta as ondas, recomeça a recarga e dá um tempo de imunidade. Vale para o golpe anulado e para o disparo por proximidade
static void vera_release(SvWeapon *w)
{
    SvPlayer *p = &sv_run.player;
    int level = w->level;
    int pulses = (int)WS(W_VERA, WSTAT_COUNT, level);
    int was = damage_source;
    float immunity, pace_max;

    damage_source = W_VERA;   // Também é chamada de dentro de sv_hurt_player, fora do laço dos poderes
    for (int i = 0; i < pulses; i++)
    {
        SvZone *z = new_zone();

        if (!z) break;
        z->shape = ZONE_CIRCLE;
        z->kind = ZK_VERA;
        z->pos = p->pos;
        z->radius = WS(W_VERA, WSTAT_AREA, level) * p->area_mult * (1.0f + 0.3f * (float)i);
        z->damage = WS(W_VERA, WSTAT_DAMAGE, level);
        z->delay = 0.3f * (float)i;
        z->life = z->max_life = z->delay + 0.3f;
    }
    damage_source = was;

    // A imunidade nunca passa da recarga: sobra sempre uma janela vulnerável, e a recarga tem um piso
    // O ritmo de recarga (Julio e Baudel andando) encurta a recarga real: o piso e a janela valem em tempo real
    pace_max = 1.0f + p->move_recharge;
    w->cooldown = fmaxf(WS(W_VERA, WSTAT_COOLDOWN, level) * p->cooldown_mult, sv_vera_cooldown(0.0f) * pace_max);
    immunity = sv_vera_immunity(WS(W_VERA, WSTAT_EXTRA, level), w->cooldown / pace_max);
    if (p->invulnerable < immunity) p->invulnerable = immunity;
    p->negate_flash = 0.9f;
    sv_spawn_fx(FX_FLASH, p->pos, 0.3f, 1.2f);
    sv_sfx(SND_novaconversa);
}

static Vector2 aim_vector(int weapon, float max_distance)
{
    Target target = weapon_target(weapon, sv_run.player.pos, max_distance, NULL, 0);

    if (target.found) return direction_of(sv_run.player.pos, target.pos);
    return sv_run.player.facing_vector;
}

#define RECURSAO_SPEED 330.0f     // Velocidade do f()
#define RECURSAO_SPLIT 0.65f      // Cada chamada recursiva leva esta fração do dano e do tamanho da anterior

#define ELASTICO_SPEED 440.0f      // Velocidade do elástico
#define ELASTICO_AIM_RANGE 380.0f  // Até onde o primeiro tiro procura o inimigo
#define NOTA_SPEED 360.0f          // Velocidade da nota fiscal, na ida
#define NOTA_AIM_RANGE 380.0f     // Até onde procura o inimigo para mirar
#define NOTA_RETURN_MARGIN 3.0f   // Folga de vida na volta: ela só some ao chegar ao jogador

static void add_strike_zone(Vector2 origin, float angle, float length, float half_width, float damage, float confuse, int kind)
{
    SvZone *z = new_zone();

    if (!z) return;
    z->shape = ZONE_RECT;
    z->kind = kind;
    z->pos = origin;
    z->angle = angle;
    z->length = length;
    z->radius = half_width;
    z->damage = damage;
    z->confuse = confuse;
    z->delay = 0.0f;
    z->life = z->max_life = 0.3f;
}

static void fire_weapon(SvWeapon *w)
{
    SvPlayer *p = &sv_run.player;
    int level = w->level;
    float base_cd = 1.0f;
    float angle;

    switch (w->id)
    {
    case W_GRAMPEADOR:
    {
        int count = (int)WS(W_GRAMPEADOR, WSTAT_COUNT, level);
        Vector2 aim = aim_vector(W_GRAMPEADOR, 380.0f);
        float base_angle = atan2f(aim.y, aim.x);

        base_cd = WS(W_GRAMPEADOR, WSTAT_COOLDOWN, level);
        for (int i = 0; i < count; i++)
        {
            SvShot *s = new_shot();
            float a = base_angle + ((float)i - (count - 1) / 2.0f) * 0.16f;

            if (!s) break;
            s->pos = p->pos;
            s->vel = (Vector2){cosf(a) * 380.0f, sinf(a) * 380.0f};
            s->damage = WS(W_GRAMPEADOR, WSTAT_DAMAGE, level);
            s->radius = 7.0f;
            s->life = 1.3f * p->duration_mult;
            s->pierce = (int)WS(W_GRAMPEADOR, WSTAT_EXTRA, level);
        }
        sv_sfx(SND_grampeador);
        break;
    }
    case W_AVISO:
    {
        // Um avião por alvo, do mais distante para o mais perto; sem ninguém ao alcance, sai para a frente
        int count = (int)WS(W_AVISO, WSTAT_COUNT, level);
        float range = WS(W_AVISO, WSTAT_EXTRA, level);
        unsigned chosen[WEAPON_COUNT_MAX];
        int chosen_count = 0;

        base_cd = WS(W_AVISO, WSTAT_COOLDOWN, level);
        for (int i = 0; i < count && i < WEAPON_COUNT_MAX; i++)
        {
            Target t = boss_first(W_AVISO, p->pos, chosen, chosen_count);
            Vector2 dir;
            SvShot *s;

            if (!t.found) t = farthest_target(p->pos, range, chosen, chosen_count);
            dir = t.found ? direction_of(p->pos, t.pos) : p->facing_vector;
            if (!t.found && i > 0) break;
            s = new_shot();
            if (!s) break;
            if (t.found)
            {
                s->target_id = t.is_boss ? 0xB055u : t.enemy->id;
                chosen[chosen_count++] = s->target_id;
            }
            s->kind = 4;
            s->pos = p->pos;
            s->vel = Vector2Scale(dir, AVISO_SPEED);
            s->damage = WS(W_AVISO, WSTAT_DAMAGE, level);
            s->radius = 8.0f;
            s->blast = WS(W_AVISO, WSTAT_AREA, level) * p->area_mult;
            s->pierce = 9999;
            s->life = (range / AVISO_SPEED) * 1.5f * p->duration_mult;
        }
        sv_sfx(SND_ponteiro);
        break;
    }
    case W_CANECA:
    {
        int count = (int)WS(W_CANECA, WSTAT_COUNT, level);
        unsigned thrown[WEAPON_COUNT_MAX];
        int thrown_count = 0;

        base_cd = WS(W_CANECA, WSTAT_COOLDOWN, level);
        for (int i = 0; i < count && i < WEAPON_COUNT_MAX; i++)
        {
            // Cai sobre os inimigos mais próximos, um por caneca, já contando o passo que eles dão até o impacto
            Target t = weapon_target(W_CANECA, p->pos, CANECA_RANGE, thrown, thrown_count);
            Vector2 target;
            SvZone *z;

            if (!t.found) break;
            target = t.pos;
            if (t.is_boss) thrown[thrown_count++] = 0xB055u;
            else
            {
                thrown[thrown_count++] = t.enemy->id;
                target = Vector2Add(t.pos, Vector2Scale(direction_of(t.pos, p->pos), enemy_stats[t.enemy->type].speed * CANECA_DELAY));
            }

            z = new_zone();
            if (!z) break;
            z->shape = ZONE_CIRCLE;
            z->kind = ZK_CANECA;
            z->pos = target;
            z->radius = WS(W_CANECA, WSTAT_AREA, level) * p->area_mult;
            z->damage = WS(W_CANECA, WSTAT_DAMAGE, level);
            z->delay = CANECA_DELAY;
            z->life = z->max_life = CANECA_DELAY + 0.35f;
        }
        if (thrown_count == 0) base_cd = 0.25f; // Ninguém por perto: tenta de novo logo, sem gastar a recarga
        else sv_sfx(SND_caneca);
        break;
    }
    case W_DEPLOY:
    {
        int count = (int)WS(W_DEPLOY, WSTAT_COUNT, level);
        unsigned struck[WEAPON_COUNT_MAX];
        int struck_count = 0;

        base_cd = WS(W_DEPLOY, WSTAT_COOLDOWN, level);
        for (int i = 0; i < count && i < WEAPON_COUNT_MAX; i++)
        {
            Target t = weapon_target(W_DEPLOY, p->pos, DEPLOY_RANGE, struck, struck_count);
            Vector2 target;
            SvZone *z;

            if (!t.found) break;
            target = t.pos;
            if (t.is_boss) struck[struck_count++] = 0xB055u;
            else
            {
                struck[struck_count++] = t.enemy->id;
                target = Vector2Add(t.pos, Vector2Scale(direction_of(t.pos, p->pos), enemy_stats[t.enemy->type].speed * 0.4f));
            }

            z = new_zone();
            if (!z) break;
            z->shape = ZONE_CIRCLE;
            z->kind = ZK_DEPLOY;
            z->pos = target;
            z->radius = WS(W_DEPLOY, WSTAT_AREA, level) * p->area_mult;
            z->damage = WS(W_DEPLOY, WSTAT_DAMAGE, level);
            z->delay = 0.4f;
            z->life = z->max_life = 0.4f + 0.45f;
        }
        if (struck_count == 0) base_cd = 0.25f; // Ninguém por perto: tenta de novo logo, sem gastar a recarga
        break;
    }
    case W_NOTA:
    {
        // Nota fiscal: vai até onde o alcance deixa, vira e volta ao jogador, ferindo quem estiver no caminho nas duas passagens
        int count = (int)WS(W_NOTA, WSTAT_COUNT, level);
        float range = WS(W_NOTA, WSTAT_AREA, level) * p->area_mult;
        Vector2 aim = aim_vector(W_NOTA, NOTA_AIM_RANGE);
        float base_angle = atan2f(aim.y, aim.x);
        float travel = range / NOTA_SPEED;

        base_cd = WS(W_NOTA, WSTAT_COOLDOWN, level);
        for (int i = 0; i < count; i++)
        {
            SvShot *s = new_shot();
            float a = base_angle + ((float)i - (count - 1) / 2.0f) * 0.42f;

            if (!s) break;
            s->kind = 2;
            s->pos = p->pos;
            s->vel = (Vector2){cosf(a) * NOTA_SPEED, sinf(a) * NOTA_SPEED};
            s->speed = NOTA_SPEED;
            s->damage = WS(W_NOTA, WSTAT_DAMAGE, level);
            s->radius = 15.0f;
            s->pierce = 9999;
            s->life = (travel * p->duration_mult) + NOTA_RETURN_MARGIN;
            s->turn_time = NOTA_RETURN_MARGIN;
            s->spin = (float)i * 120.0f;
        }
        sv_sfx(SND_grampeador);
        break;
    }
    case W_MODUS:
    {
        int hops = (int)WS(W_MODUS, WSTAT_COUNT, level);
        unsigned hit[8];
        int hit_count = 0;
        Vector2 from = p->pos;
        float range = 300.0f;
        float damage = WS(W_MODUS, WSTAT_DAMAGE, level);

        base_cd = WS(W_MODUS, WSTAT_COOLDOWN, level);
        for (int i = 0; i < hops && hit_count < 8; i++)
        {
            Target t = i == 0 ? weapon_target(W_MODUS, from, range, hit, hit_count) : nearest_target(from, range, hit, hit_count);

            if (!t.found) break;
            hit[hit_count++] = t.is_boss ? 0xB055u : t.enemy->id;
            spawn_link(from, t.pos);
            damage_target(&t, damage, from, 20.0f);
            from = t.pos;
            range = WS(W_MODUS, WSTAT_AREA, level);
        }
        if (hit_count > 0) sv_sfx(SND_modus);
        else base_cd = 0.3f;
        break;
    }
    case W_VERA:
    {
        // Fica armada até alguém chegar perto. Se um golpe vier antes, sv_hurt_player a solta no lugar do dano
        Target near_enemy = nearest_target(p->pos, VERA_TRIGGER, NULL, 0);

        if (near_enemy.found) vera_release(w);
        return;
    }
    case W_PROMPT:
    {
        // A IARA digita um comando sobre o inimigo mais forte (e depois o próximo mais forte) e o executa
        int count = (int)WS(W_PROMPT, WSTAT_COUNT, level);
        unsigned chosen[WEAPON_COUNT_MAX];
        int chosen_count = 0;

        base_cd = WS(W_PROMPT, WSTAT_COOLDOWN, level);
        for (int i = 0; i < count && i < WEAPON_COUNT_MAX; i++)
        {
            Target t = strongest_target(p->pos, PROMPT_RANGE, chosen, chosen_count);
            SvZone *z;

            if (!t.found) break;
            chosen[chosen_count++] = t.is_boss ? 0xB055u : t.enemy->id;
            z = new_zone();
            if (!z) break;
            z->shape = ZONE_CIRCLE;
            z->kind = ZK_PROMPT;
            z->pos = t.pos;
            z->radius = WS(W_PROMPT, WSTAT_AREA, level) * p->area_mult;
            z->damage = WS(W_PROMPT, WSTAT_DAMAGE, level);
            z->delay = PROMPT_TYPING;
            z->life = z->max_life = PROMPT_TYPING + 0.4f;
            z->target_id = chosen[chosen_count - 1];
            z->target_boss = t.is_boss;
            z->text = (int)(sv_rand() * (float)PROMPT_TEXTS) % PROMPT_TEXTS;
        }
        if (chosen_count == 0) base_cd = 0.25f; // Ninguém por perto: tenta de novo logo, sem gastar a recarga
        else sv_sfx(SND_escolha);
        break;
    }
    case W_CALOR:
    {
        // Prof. Baudel: um mapa de calor em cima de cada aglomeração, que queima quem fica dentro
        int count = (int)WS(W_CALOR, WSTAT_COUNT, level);
        float radius = WS(W_CALOR, WSTAT_AREA, level) * p->area_mult;
        Vector2 spots[WEAPON_COUNT_MAX];
        int spot_count = 0;

        base_cd = WS(W_CALOR, WSTAT_COOLDOWN, level);
        for (int i = 0; i < count && i < WEAPON_COUNT_MAX; i++)
        {
            SvZone *z;

            if (!weapon_spot(W_CALOR, p->pos, CALOR_RANGE, radius, spots, spot_count, &spots[spot_count])) break;
            z = new_zone();
            if (!z) break;
            z->shape = ZONE_CIRCLE;
            z->kind = ZK_CALOR;
            z->pos = spots[spot_count++];
            z->radius = radius;
            z->damage = WS(W_CALOR, WSTAT_DAMAGE, level);
            z->life = z->max_life = WS(W_CALOR, WSTAT_EXTRA, level) * p->duration_mult;
            z->tick = CALOR_FADE;   // A primeira queimadura vem quando o mapa termina de aparecer
            z->fired = true;
        }
        if (spot_count == 0) base_cd = 0.25f; // Ninguém por perto: tenta de novo logo, sem gastar a recarga
        else sv_sfx(SND_tabela);
        break;
    }
    case W_NEGACAO:
    {
        // Prof. Guilherme: um ¬ cai sobre cada aglomeração e nega quem está embaixo (dano e confusão)
        int count = (int)WS(W_NEGACAO, WSTAT_COUNT, level);
        float radius = WS(W_NEGACAO, WSTAT_AREA, level) * p->area_mult;
        Vector2 spots[WEAPON_COUNT_MAX];
        int spot_count = 0;

        base_cd = WS(W_NEGACAO, WSTAT_COOLDOWN, level);
        for (int i = 0; i < count && i < WEAPON_COUNT_MAX; i++)
        {
            SvZone *z;

            if (!weapon_spot(W_NEGACAO, p->pos, CALOR_RANGE, radius, spots, spot_count, &spots[spot_count])) break;
            z = new_zone();
            if (!z) break;
            z->shape = ZONE_CIRCLE;
            z->kind = ZK_NEGACAO;
            z->pos = spots[spot_count++];
            z->radius = radius;
            z->damage = WS(W_NEGACAO, WSTAT_DAMAGE, level);
            z->confuse = WS(W_NEGACAO, WSTAT_EXTRA, level) * p->duration_mult;
            z->delay = NEGACAO_DELAY;
            z->life = z->max_life = NEGACAO_DELAY + 0.45f;
        }
        if (spot_count == 0) base_cd = 0.25f; // Ninguém por perto: tenta de novo logo, sem gastar a recarga
        break;
    }
    case W_RECURSAO:
    {
        // Prof. Danilo (PIF): f() vai no inimigo mais próximo e, ao acertar, chama a si mesmo duas vezes
        int count = (int)WS(W_RECURSAO, WSTAT_COUNT, level);
        float reach = WS(W_RECURSAO, WSTAT_AREA, level);
        Vector2 aim = aim_vector(W_RECURSAO, reach);
        float base_angle = atan2f(aim.y, aim.x);

        base_cd = WS(W_RECURSAO, WSTAT_COOLDOWN, level);
        for (int i = 0; i < count; i++)
        {
            SvShot *s = new_shot();
            float a = base_angle + ((float)i - (count - 1) / 2.0f) * 0.5f;

            if (!s) break;
            s->kind = 3;
            s->pos = p->pos;
            s->vel = (Vector2){cosf(a) * RECURSAO_SPEED, sinf(a) * RECURSAO_SPEED};
            s->damage = WS(W_RECURSAO, WSTAT_DAMAGE, level);
            s->radius = 9.0f;
            s->life = reach / RECURSAO_SPEED * p->duration_mult;
            s->pierce = 1;
            s->depth = (int)WS(W_RECURSAO, WSTAT_EXTRA, level);
        }
        sv_sfx(SND_grampeador);
        break;
    }
    case W_ELASTICO:
    {
        // Elástico: sai no inimigo mais próximo e, a cada acerto, ricocheteia para o vizinho mais próximo (veja elastico_ricochet)
        Target t = weapon_target(W_ELASTICO, p->pos, ELASTICO_AIM_RANGE, NULL, 0);
        SvShot *s;

        base_cd = WS(W_ELASTICO, WSTAT_COOLDOWN, level);
        if (!t.found)
        {
            base_cd = 0.25f;   // Ninguém por perto: tenta de novo logo, sem gastar a recarga
            break;
        }
        s = new_shot();
        if (!s) break;
        s->kind = 5;
        s->pos = p->pos;
        s->vel = Vector2Scale(direction_of(p->pos, t.pos), ELASTICO_SPEED);
        s->damage = WS(W_ELASTICO, WSTAT_DAMAGE, level);
        s->radius = 7.0f;
        s->pierce = 1;
        s->depth = (int)WS(W_ELASTICO, WSTAT_COUNT, level);
        s->life = (ELASTICO_AIM_RANGE / ELASTICO_SPEED + 0.25f) * p->duration_mult;
        sv_sfx(SND_elastico);
        break;
    }
    case W_FIBRA:
    {
        Vector2 aim = aim_vector(W_FIBRA, 420.0f);

        base_cd = WS(W_FIBRA, WSTAT_COOLDOWN, level);
        angle = atan2f(aim.y, aim.x) * RAD2DEG;
        add_strike_zone(p->pos, angle, WS(W_FIBRA, WSTAT_AREA, level) * p->area_mult, WS(W_FIBRA, WSTAT_EXTRA, level) * p->area_mult, WS(W_FIBRA, WSTAT_DAMAGE, level), 0.0f, ZK_FIBRA);
        sv_sfx(SND_prompt);
        break;
    }
    case W_NOVACONVERSA:
    {
        float radius = WS(W_NOVACONVERSA, WSTAT_AREA, level) * p->area_mult;

        base_cd = WS(W_NOVACONVERSA, WSTAT_COOLDOWN, level);
        for (int i = 0; i < SV_MAX_ENEMIES; i++)
        {
            SvEnemy *e = &sv_run.enemies[i];

            if (e->alive && Vector2Distance(e->pos, p->pos) < radius) damage_enemy(e, WS(W_NOVACONVERSA, WSTAT_DAMAGE, level), p->pos, 520.0f);
        }
        // Apaga os tiros inimigos que estão ao alcance
        for (int i = 0; i < SV_MAX_HAZARDS; i++)
        {
            SvHazard *h = &sv_run.hazards[i];

            if (h->alive && h->kind == HZ_PROJ && Vector2Distance(h->pos, p->pos) < radius) h->alive = false;
        }
        sv_spawn_fx(FX_WAVE, p->pos, 0.5f, radius / 36.0f);
        sv_sfx(SND_novaconversa);
        break;
    }
    default:
        break;
    }

    w->cooldown = base_cd * p->cooldown_mult;
}

// Quantos colegas de plantão estão em campo: os do nível do poder mais os que o personagem traz
int sv_colega_count(void)
{
    for (int i = 0; i < sv_run.player.weapon_count; i++)
    {
        const SvWeapon *w = &sv_run.player.weapons[i];

        if (w->id == W_COLEGA)
        {
            int count = (int)WS(W_COLEGA, WSTAT_COUNT, w->level) + sv_run.player.extra_colleagues;

            return count > SV_MAX_COLEGAS ? SV_MAX_COLEGAS : count;
        }
    }
    return 0;
}

static float recharge_pace(void);

// Funções dos colegas, na ordem em que entram: Segurança, Suporte de TI, Enfermeira do RH e Entregador
enum { COLEGA_SEGURANCA, COLEGA_SUPORTE, COLEGA_ENFERMEIRA, COLEGA_ENTREGADOR };
#define COLEGA_CURA_A_CADA 6.0f
#define COLEGA_VIZINHO 56.0f          // O golpe de perto passa para quem está a até isto (px) de um inimigo já atingido
#define COLEGA_MIRA_CHEFE 300.0f      // O Suporte de TI mira primeiro no chefe a até isto (px) dele
#define COLEGA_SUPORTE_RITMO 1.2f     // Recarga do Suporte de TI sobre o intervalo do poder (antes 1,6)
#define COLEGA_LEQUE 0.08f            // Abertura (radianos) entre dois pacotes no mesmo alvo

// Valores efetivos da build, para a ficha e o HUD lerem (veja sv_game.h)
float sv_player_armor(const SvPlayer *p)
{
    return p->armor;
}

float sv_player_damage_reduction(const SvPlayer *p)
{
    return sv_damage_reduction(p->armor);
}

float sv_player_heal_cap(const SvPlayer *p)
{
    return sv_heal_cap_per_second(p->max_hp);
}

float sv_player_heal_per_second(const SvPlayer *p)
{
    float per_second = p->regen;

    // A enfermeira só chega com o terceiro colega e cura de COLEGA_CURA_A_CADA em COLEGA_CURA_A_CADA segundos
    for (int i = 0; i < p->weapon_count; i++)
    {
        if (p->weapons[i].id == W_COLEGA && (int)WS(W_COLEGA, WSTAT_COUNT, p->weapons[i].level) + p->extra_colleagues > COLEGA_ENFERMEIRA)
            per_second += WS(W_COLEGA, WSTAT_EXTRA, p->weapons[i].level) / COLEGA_CURA_A_CADA;
    }
    return fminf(per_second, sv_heal_cap_per_second(p->max_hp));
}

int sv_run_bonus_points(void)
{
    return sv_run.bonus_points;
}
#define COLEGA_RESPOSTA 10.0f     // quão depressa a velocidade chega na desejada: maior é mais brusco
#define COLEGA_APROXIMA 5.0f      // quanto da distância até o posto vira velocidade
#define COLEGA_PASSADA 9.0f       // pixels andados a cada quadro da caminhada
#define COLEGA_PASSOS_MIN 5.0f    // quadros por segundo da caminhada, no mínimo e no máximo
#define COLEGA_PASSOS_MAX 12.0f

// O lugar de cada um em volta do jogador, na ordem em que entram
static const Vector2 colega_posto[SV_MAX_COLEGAS] = {{36.0f, -8.0f}, {-36.0f, -8.0f}, {-20.0f, 20.0f}, {26.0f, 22.0f}};

// Vira o colega para onde anda. Só troca entre lado, frente e costas quando a direção muda de verdade,
// para o sprite não ficar piscando quando o caminho é quase diagonal
static void colega_virar(int c, Vector2 vel)
{
    Vector2 dir = sv_run.colega_dir[c];
    float ax = fabsf(vel.x), ay = fabsf(vel.y);
    bool side = fabsf(dir.x) >= fabsf(dir.y);

    side = side ? ay <= ax * 1.35f : ax > ay * 1.35f;
    if (side)
    {
        float sign = ax > 6.0f ? (vel.x < 0.0f ? -1.0f : 1.0f) : (dir.x < 0.0f ? -1.0f : 1.0f);

        sv_run.colega_dir[c] = (Vector2){sign, 0.0f};
    }
    else sv_run.colega_dir[c] = (Vector2){0.0f, vel.y < 0.0f ? -1.0f : 1.0f};
}

// Golpe de perto: acerta todos ao alcance e, se forem menos que targets, passa para os vizinhos de quem foi atingido
static bool colega_strike(Vector2 from, float reach, float damage, float push, int targets)
{
    static Vector2 spot[SV_MAX_ENEMIES];
    static bool hit[SV_MAX_ENEMIES];
    int count = 0;

    for (int i = 0; i < SV_MAX_ENEMIES; i++)
    {
        SvEnemy *e = &sv_run.enemies[i];

        hit[i] = e->alive && Vector2Distance(e->pos, from) < reach;
        if (hit[i]) spot[count++] = e->pos;   // A posição de antes do empurrão
    }
    if (count == 0) return false;
    while (count < targets)
    {
        int next = -1;
        float best = COLEGA_VIZINHO;

        for (int i = 0; i < SV_MAX_ENEMIES; i++)
        {
            if (hit[i] || !sv_run.enemies[i].alive) continue;
            for (int k = 0; k < count; k++)
            {
                float d = Vector2Distance(sv_run.enemies[i].pos, spot[k]);

                if (d < best)
                {
                    best = d;
                    next = i;
                }
            }
        }
        if (next < 0) break;
        hit[next] = true;
        spot[count++] = sv_run.enemies[next].pos;
    }
    for (int i = 0; i < SV_MAX_ENEMIES; i++)
    {
        if (hit[i] && sv_run.enemies[i].alive) damage_enemy(&sv_run.enemies[i], damage, from, push);
    }
    return true;
}

static void update_colegas(SvWeapon *w, float dt)
{
    SvPlayer *p = &sv_run.player;
    int level = w->level;
    int count = sv_colega_count();
    float reach = WS(W_COLEGA, WSTAT_AREA, level);
    float damage = WS(W_COLEGA, WSTAT_DAMAGE, level);
    float interval = WS(W_COLEGA, WSTAT_COOLDOWN, level) * p->cooldown_mult;
    float pace = recharge_pace();
    Vector2 lead = {0};

    // A velocidade do jogador: os colegas andam junto com ele em vez de correr atrás depois
    if (dt > 0.0f && Vector2Distance(sv_run.colega_leader, p->pos) < 24.0f)
        lead = Vector2Scale(Vector2Subtract(p->pos, sv_run.colega_leader), 1.0f / dt);
    sv_run.colega_leader = p->pos;

    w->angle += dt;
    if (sv_run.colega_heal_flash > 0.0f) sv_run.colega_heal_flash -= dt;

    for (int c = 0; c < count; c++)
    {
        Vector2 *pos = &sv_run.colega_pos[c];
        Vector2 before = *pos;
        Vector2 target = Vector2Add(p->pos, colega_posto[c]);
        float speed = 150.0f + Vector2Distance(*pos, p->pos);
        bool chasing = false;
        Target near_enemy = {0};
        Vector2 moved, desired;
        float walked;

        if (sv_run.colega_cd[c] > 0.0f) sv_run.colega_cd[c] -= dt * pace;
        if (sv_run.colega_attack[c] > 0.0f) sv_run.colega_attack[c] -= dt;
        if (Vector2Distance(*pos, p->pos) > 420.0f)
        {
            *pos = before = p->pos;
            sv_run.colega_vel[c] = (Vector2){0};
        }

        switch (c)
        {
        case COLEGA_SEGURANCA:
            // Vai ao inimigo mais próximo, mas não se afasta muito de você
            near_enemy = nearest_target(*pos, 170.0f, NULL, 0);
            if (near_enemy.found && Vector2Distance(near_enemy.pos, p->pos) < 260.0f)
            {
                target = near_enemy.pos;
                speed = 130.0f;
                chasing = true;
            }
            break;
        case COLEGA_SUPORTE:
        {
            // Fica atrás de você, do lado oposto ao perigo, e atira de longe
            Target threat = nearest_target(p->pos, 300.0f, NULL, 0);

            if (threat.found) target = Vector2Add(p->pos, Vector2Scale(direction_of(threat.pos, p->pos), 46.0f));
            near_enemy = nearest_target(*pos, 260.0f, NULL, 0);
            if (sv_run.boss.active && Vector2Distance(*pos, sv_run.boss.pos) - sv_run.boss.radius <= COLEGA_MIRA_CHEFE)
            {
                near_enemy = (Target){0};
                near_enemy.found = near_enemy.is_boss = true;
                near_enemy.pos = sv_run.boss.pos;
            }
            break;
        }
        case COLEGA_ENFERMEIRA:
            // Fica colada em você e protege quem chega perto
            near_enemy = nearest_target(*pos, reach * 1.6f, NULL, 0);
            break;
        default:
            // O Entregador corre atrás de quem estiver mais perto, mesmo longe de você
            near_enemy = nearest_target(*pos, 300.0f, NULL, 0);
            if (near_enemy.found && Vector2Distance(near_enemy.pos, p->pos) < 360.0f)
            {
                target = near_enemy.pos;
                speed = 210.0f;
                chasing = true;
            }
            break;
        }

        // Indo a um inimigo, freia só na chegada; seguindo, soma a velocidade do jogador à correção
        if (chasing) desired = Vector2Scale(direction_of(*pos, target), fminf(speed, Vector2Distance(*pos, target) * 10.0f));
        else
        {
            desired = Vector2Add(lead, Vector2Scale(Vector2Subtract(target, *pos), COLEGA_APROXIMA));
            if (Vector2Length(lead) < 1.0f && Vector2Distance(*pos, target) < 2.5f) desired = (Vector2){0};
            desired = Vector2ClampValue(desired, 0.0f, speed);
        }
        sv_run.colega_vel[c] = Vector2Lerp(sv_run.colega_vel[c], desired, 1.0f - expf(-COLEGA_RESPOSTA * dt));
        *pos = Vector2Add(*pos, Vector2Scale(sv_run.colega_vel[c], dt));
        sv_map_collide(pos, 6.0f, 8.0f);

        // A animação usa o que ele andou de fato: encostado numa mesa, não marcha no lugar
        moved = Vector2Subtract(*pos, before);
        walked = Vector2Length(moved);
        if (dt > 0.0f)
        {
            float real = walked / dt;

            if (!sv_run.colega_moving[c] && real > 16.0f)
            {
                sv_run.colega_moving[c] = true;
                sv_run.colega_walk[c] = 1.0f; // começa já num passo
            }
            else if (sv_run.colega_moving[c] && real < 9.0f) sv_run.colega_moving[c] = false;
        }
        if (sv_run.colega_moving[c])
        {
            sv_run.colega_walk[c] += Clamp(walked / COLEGA_PASSADA, COLEGA_PASSOS_MIN * dt, COLEGA_PASSOS_MAX * dt);
            if (sv_run.colega_attack[c] <= 0.0f) colega_virar(c, sv_run.colega_vel[c]);
        }

        if (c == COLEGA_ENFERMEIRA)
        {
            // A cada 6 s, se você estiver ferido, ela cura um pouco
            if (sv_run.colega_heal > 0.0f) sv_run.colega_heal -= dt;
            else if (p->hp < p->max_hp && p->heal_bucket >= fminf(WS(W_COLEGA, WSTAT_EXTRA, level), p->max_hp - p->hp) &&
                     heal_continuous(p, WS(W_COLEGA, WSTAT_EXTRA, level)) > 0.0f)
            {
                // Só cura com o balde tendo a cura inteira (ou o que falta de vida); senão espera sem gastar os 6 s
                sv_run.colega_heal = COLEGA_CURA_A_CADA;
                sv_run.colega_heal_flash = 0.7f;
                sv_sfx(SND_marmita);
            }
        }

        if (sv_run.colega_cd[c] > 0.0f) continue;

        if (c == COLEGA_SUPORTE)
        {
            // Pacotes de dados: no chefe, se ele está perto, vão todos em leque; senão, um em cada um dos inimigos mais próximos
            if (near_enemy.found)
            {
                int packets = sv_colega_targets(level), used = 0;
                unsigned chosen[SV_COLEGA_TARGETS_MAX];
                Target aim = near_enemy;

                sv_run.colega_dir[c] = direction_of(*pos, near_enemy.pos);
                for (int k = 0; k < packets; k++)
                {
                    SvShot *s;
                    Vector2 dir;

                    if (k > 0 && !near_enemy.is_boss)
                    {
                        Target other = nearest_target(*pos, 260.0f, chosen, used);

                        aim = other.found ? other : near_enemy;   // Faltou alvo: os que sobram vão no primeiro, em leque
                    }
                    if (aim.enemy && aim.pos.x == near_enemy.pos.x && aim.pos.y == near_enemy.pos.y && k > 0)
                        dir = Vector2Rotate(direction_of(*pos, aim.pos), (k % 2 ? 1.0f : -1.0f) * COLEGA_LEQUE);
                    else if (aim.is_boss) dir = Vector2Rotate(direction_of(*pos, aim.pos), ((float)k - (float)(packets - 1) / 2.0f) * COLEGA_LEQUE);
                    else dir = direction_of(*pos, aim.pos);
                    if (aim.enemy && used < SV_COLEGA_TARGETS_MAX) chosen[used++] = aim.enemy->id;
                    s = new_shot();
                    if (!s) break;
                    s->pos = *pos;
                    s->vel = Vector2Scale(dir, 330.0f);
                    s->damage = damage;
                    s->radius = 6.0f;
                    s->life = 0.9f;
                    s->pierce = 1;
                    s->kind = 1;
                    sv_run.colega_cd[c] = interval * COLEGA_SUPORTE_RITMO;
                    sv_run.colega_attack[c] = 0.25f;
                }
                if (sv_run.colega_attack[c] > 0.0f) sv_sfx(SND_colega);
            }
        }
        else
        {
            float strike_reach = c == COLEGA_ENFERMEIRA ? reach * 1.6f : c == COLEGA_ENTREGADOR ? reach * 1.2f : reach;
            float strike_damage = c == COLEGA_ENFERMEIRA ? damage * 0.6f : c == COLEGA_ENTREGADOR ? damage * 0.85f : damage;
            float push = c == COLEGA_ENFERMEIRA ? 130.0f : c == COLEGA_ENTREGADOR ? 140.0f : 90.0f;
            float wait = c == COLEGA_ENFERMEIRA ? interval * 1.6f : c == COLEGA_ENTREGADOR ? interval * 0.9f : interval;
            bool attacked = false;

            attacked = colega_strike(*pos, strike_reach, strike_damage, push, sv_colega_targets(level));
            if (sv_run.boss.active && Vector2Distance(sv_run.boss.pos, *pos) < strike_reach + sv_run.boss.radius)
            {
                sv_damage_boss(strike_damage * p->dmg_mult * sv_ajuste(AJ_JOGADOR_DANO));
                attacked = true;
            }
            if (attacked)
            {
                if (near_enemy.found) sv_run.colega_dir[c] = direction_of(*pos, near_enemy.pos);
                sv_run.colega_cd[c] = wait;
                sv_run.colega_attack[c] = 0.25f;
                sv_sfx(SND_colega);
            }
        }
    }
}


static void update_continuous_weapon(SvWeapon *w, float dt)
{
    SvPlayer *p = &sv_run.player;
    int level = w->level;

    if (w->id == W_POSTITS)
    {
        float radius = WS(W_POSTITS, WSTAT_AREA, level) * p->area_mult;
        float damage = WS(W_POSTITS, WSTAT_DAMAGE, level);
        float tick = WS(W_POSTITS, WSTAT_COOLDOWN, level) * p->cooldown_mult;

        w->angle += dt * 2.6f;
        for (int i = 0; i < SV_MAX_ENEMIES; i++)
        {
            SvEnemy *e = &sv_run.enemies[i];
            float d;

            if (!e->alive || e->wcd[W_POSTITS] > 0.0f) continue;
            d = Vector2Distance(e->pos, p->pos);
            if (fabsf(d - radius) < 13.0f + enemy_stats[e->type].radius)
            {
                e->wcd[W_POSTITS] = tick;
                sv_sfx(SND_postits);
                damage_enemy(e, damage, p->pos, 40.0f);
            }
        }
        if (sv_run.boss.active && fabsf(Vector2Distance(sv_run.boss.pos, p->pos) - radius) < 13.0f + sv_run.boss.radius)
        {
            if (w->cooldown <= 0.0f)
            {
                w->cooldown = tick;
                sv_damage_boss(damage * p->dmg_mult * sv_ajuste(AJ_JOGADOR_DANO));
            }
        }
        if (w->cooldown > 0.0f) w->cooldown -= dt;
    }
    else if (w->id == W_NAOPERTURBE)
    {
        float radius = WS(W_NAOPERTURBE, WSTAT_AREA, level) * p->area_mult;

        w->angle += dt;
        if (w->cooldown > 0.0f)
        {
            w->cooldown -= dt;
            return;
        }
        w->cooldown = WS(W_NAOPERTURBE, WSTAT_COOLDOWN, level) * p->cooldown_mult;
        for (int i = 0; i < SV_MAX_ENEMIES; i++)
        {
            SvEnemy *e = &sv_run.enemies[i];

            if (e->alive && Vector2Distance(e->pos, p->pos) < radius + enemy_stats[e->type].radius)
            {
                damage_enemy(e, WS(W_NAOPERTURBE, WSTAT_DAMAGE, level), p->pos, NAOPERTURBE_PUSH);
            }
        }
        if (sv_run.boss.active && Vector2Distance(sv_run.boss.pos, p->pos) < radius + sv_run.boss.radius)
        {
            sv_damage_boss(WS(W_NAOPERTURBE, WSTAT_DAMAGE, level) * p->dmg_mult * sv_ajuste(AJ_JOGADOR_DANO));
        }
        sv_sfx(SND_naoperturbe);
    }
    else if (w->id == W_TABELA)
    {
        // O tabuleiro anda com o jogador, preso à grade do mundo. O V e o F trocam de lugar a cada SV_TABELA_SWAP segundos; entre uma
        // troca e outra, quem está em cima de um V toma um golpe por intervalo
        int bx, by;

        w->board_cells = sv_tabela_cells(WS(W_TABELA, WSTAT_AREA, level), p->area_mult);
        sv_tabela_board(p->pos.x, p->pos.y, w->board_cells, &bx, &by);
        w->mark = (Vector2){(float)bx, (float)by};
        w->swap -= dt;
        if (w->swap <= 0.0f)
        {
            w->swap += SV_TABELA_SWAP;
            if (w->swap <= 0.0f) w->swap = SV_TABELA_SWAP;
            w->pulse++;
            sv_sfx(SND_tabela);
        }
        if (w->cooldown > 0.0f) w->cooldown -= dt;
        if (w->cooldown > 0.0f) return;
        w->cooldown = WS(W_TABELA, WSTAT_COOLDOWN, level) * p->cooldown_mult;
        {
            int phase = (w->pulse - 1) & 1, gx0 = (int)w->mark.x, gy0 = (int)w->mark.y;
            float damage = WS(W_TABELA, WSTAT_DAMAGE, level);

            for (int i = 0; i < SV_MAX_ENEMIES; i++)
            {
                SvEnemy *e = &sv_run.enemies[i];

                if (e->alive && sv_tabela_point_hot(e->pos.x, e->pos.y, gx0, gy0, w->board_cells, phase)) damage_enemy(e, damage, p->pos, 0.0f);
            }
            // O chefe só toma se o centro dele estiver numa casa V
            if (sv_run.boss.active && sv_tabela_point_hot(sv_run.boss.pos.x, sv_run.boss.pos.y, gx0, gy0, w->board_cells, phase))
            {
                sv_damage_boss(damage * p->dmg_mult * sv_ajuste(AJ_JOGADOR_DANO));
            }
        }
    }
    else if (w->id == W_COLEGA)
    {
        update_colegas(w, dt);
    }
}

// Ritmo das recargas: o Julio recarrega mais rápido enquanto anda
static float recharge_pace(void)
{
    return sv_run.player.moving ? 1.0f + sv_run.player.move_recharge : 1.0f;
}

static void update_weapons(float dt)
{
    SvPlayer *p = &sv_run.player;

    for (int i = 0; i < p->weapon_count; i++)
    {
        SvWeapon *w = &p->weapons[i];

        damage_source = w->id;
        if (w->id == W_POSTITS || w->id == W_NAOPERTURBE || w->id == W_TABELA || w->id == W_COLEGA)
        {
            update_continuous_weapon(w, dt);
            continue;
        }

        w->cooldown -= dt * recharge_pace();
        if (w->cooldown <= 0.0f) fire_weapon(w);
    }
    damage_source = -1;
}

static void apply_zone(SvZone *z)
{
    float angle = z->angle * DEG2RAD;
    Vector2 direction = {cosf(angle), sinf(angle)};
    Vector2 perpendicular = {-direction.y, direction.x};

    for (int i = 0; i < SV_MAX_ENEMIES; i++)
    {
        SvEnemy *e = &sv_run.enemies[i];
        bool inside = false;
        float enemy_radius;

        if (!e->alive) continue;
        enemy_radius = enemy_stats[e->type].radius;

        if (z->shape == ZONE_CIRCLE)
        {
            inside = Vector2Distance(e->pos, z->pos) < z->radius + enemy_radius;
        }
        else
        {
            Vector2 rel = Vector2Subtract(e->pos, z->pos);
            float along = Vector2DotProduct(rel, direction);
            float across = Vector2DotProduct(rel, perpendicular);

            inside = along >= -enemy_radius && along <= z->length + enemy_radius && fabsf(across) <= z->radius + enemy_radius;
        }

        if (!inside) continue;
        if (z->confuse > 0.0f) e->confused = z->confuse;
        damage_enemy(e, z->kind == ZK_PROMPT && e->id != z->target_id ? z->damage * PROMPT_SPLASH : z->damage, z->pos, z->kind == ZK_VERA ? 130.0f : z->kind == ZK_CANECA ? 70.0f : z->kind == ZK_PROMPT ? 50.0f : z->kind == ZK_CALOR ? 0.0f : z->kind == ZK_NEGACAO ? 40.0f : z->kind == ZK_AVISO ? 90.0f : 30.0f);
    }

    if (sv_run.boss.active)
    {
        bool inside;

        if (z->shape == ZONE_CIRCLE)
        {
            inside = Vector2Distance(sv_run.boss.pos, z->pos) < z->radius + sv_run.boss.radius;
        }
        else
        {
            Vector2 rel = Vector2Subtract(sv_run.boss.pos, z->pos);
            float along = Vector2DotProduct(rel, direction);
            float across = Vector2DotProduct(rel, perpendicular);

            inside = along >= -sv_run.boss.radius && along <= z->length + sv_run.boss.radius && fabsf(across) <= z->radius + sv_run.boss.radius;
        }
        if (inside) sv_damage_boss((z->kind == ZK_PROMPT && !z->target_boss ? z->damage * PROMPT_SPLASH : z->damage) * sv_run.player.dmg_mult * sv_ajuste(AJ_JOGADOR_DANO));
    }

}

static void update_zones(float dt)
{
    for (int i = 0; i < SV_MAX_ZONES; i++)
    {
        SvZone *z = &sv_run.zones[i];

        if (!z->alive) continue;
        sv_duo_use(z->owner);   // Dupla: a área usa os bônus de quem a criou
        damage_source = z->weapon;

        // A janela do Prompt acompanha o alvo enquanto o comando é digitado
        if (z->kind == ZK_PROMPT && z->delay > 0.0f)
        {
            if (z->target_boss)
            {
                if (sv_run.boss.active) z->pos = sv_run.boss.pos;
            }
            else
            {
                for (int j = 0; j < SV_MAX_ENEMIES; j++)
                {
                    if (sv_run.enemies[j].alive && sv_run.enemies[j].id == z->target_id)
                    {
                        z->pos = sv_run.enemies[j].pos;
                        break;
                    }
                }
            }
        }

        if (z->delay > 0.0f)
        {
            z->delay -= dt;
            z->life -= dt;
            if (z->delay > 0.0f) continue;
        }

        // Mapa de Calor: queima de tempos em tempos enquanto existir
        if (z->kind == ZK_CALOR)
        {
            z->tick -= dt;
            if (z->tick <= 0.0f && z->life > CALOR_FADE)
            {
                z->tick += CALOR_TICK;
                apply_zone(z);
            }
        }

        if (!z->fired)
        {
            z->fired = true;
            apply_zone(z);
            if (z->kind == ZK_DEPLOY)
            {
                sv_sfx(SND_deploy);
            }
            else if (z->kind == ZK_NEGACAO)
            {
                sv_sfx(SND_modus);
            }
        }

        z->life -= dt;
        if (z->life <= 0.0f) z->alive = false;
    }
}

// A nota fiscal vira e volta: a lista de inimigos já atingidos zera, e ela fere de novo na volta
static void start_nota_return(SvShot *s)
{
    if (s->returning) return;
    s->returning = true;
    memset(s->hit_ids, 0, sizeof(s->hit_ids));
}

// Gira a nota e, na volta, a puxa de volta ao jogador. Devolve false quando ela chegou e sumiu.
static bool update_nota_flight(SvShot *s, float dt)
{
    SvPlayer *p = &sv_run.player;

    s->spin += 720.0f * dt;
    if (!s->returning && s->life <= s->turn_time) start_nota_return(s);

    if (s->returning)
    {
        Vector2 back = direction_of(s->pos, p->pos);

        s->vel = Vector2Scale(back, s->speed * 1.15f);
        if (Vector2Distance(s->pos, p->pos) < 24.0f)
        {
            s->alive = false;
            return false;
        }
    }
    return true;
}

// Recursão: o f() que acertou chama a si mesmo duas vezes. As cópias saem do ponto do golpe,
// menores e mais fracas, cada uma atrás de um inimigo diferente que ainda não foi atingido.
static void recursao_split(const SvShot *parent)
{
    unsigned skip[4];
    Vector2 dir = Vector2Normalize(parent->vel);
    float base = atan2f(dir.y, dir.x);

    if (parent->depth <= 0) return;   // Caso base: não se divide mais
    memcpy(skip, parent->hit_ids, sizeof(skip));
    for (int k = 0; k < 2; k++)
    {
        SvShot *c = new_shot();
        Target t = nearest_target(parent->pos, 220.0f, skip, 4);
        float a = base + (k == 0 ? -0.7f : 0.7f);

        if (!c) return;
        if (t.found)
        {
            Vector2 to = direction_of(parent->pos, t.pos);

            a = atan2f(to.y, to.x);
            if (!t.is_boss && t.enemy)   // A outra cópia procura um alvo diferente
            {
                memmove(&skip[1], &skip[0], sizeof(unsigned) * 3);
                skip[0] = t.enemy->id;
            }
        }
        *c = *parent;
        c->alive = true;
        c->depth = parent->depth - 1;
        c->damage = parent->damage * RECURSAO_SPLIT;
        c->radius = fmaxf(4.0f, parent->radius * 0.8f);
        c->vel = (Vector2){cosf(a) * RECURSAO_SPEED, sinf(a) * RECURSAO_SPEED};
        c->life = 0.75f;
        c->pierce = 1;
    }
}

// Elástico: depois de acertar, vai para o vizinho mais próximo (até o alcance do salto) que ainda não levou nenhum dos últimos 4 acertos.
// Devolve false quando não há mais ricochete ou ninguém ao alcance: o elástico acaba ali.
static bool elastico_ricochet(SvShot *s)
{
    Target t;
    float hop = WS(W_ELASTICO, WSTAT_AREA, 1);   // O alcance do salto é o mesmo em todos os níveis

    if (s->depth <= 0) return false;
    t = nearest_target(s->pos, hop, s->hit_ids, 4);
    if (!t.found) return false;
    s->depth--;
    s->vel = Vector2Scale(direction_of(s->pos, t.pos), ELASTICO_SPEED);
    s->life = (hop / ELASTICO_SPEED + 0.25f) * sv_run.player.duration_mult;
    spawn_band(s->pos, t.pos);
    sv_sfx(SND_elastico);
    return true;
}

// O avião chegou (ou ficou sem fôlego): o carimbo de demissão fere todo mundo em volta
static void aviso_carimbar(SvShot *s)
{
    SvZone *z = new_zone();

    s->alive = false;
    if (!z) return;
    z->shape = ZONE_CIRCLE;
    z->kind = ZK_AVISO;
    z->pos = s->pos;
    z->radius = s->blast;
    z->damage = s->damage;
    z->life = z->max_life = 0.45f;
}

// Corrige o rumo do avião para o alvo; se o alvo caiu, procura outro perto dele. Devolve false se chegou.
static bool update_aviso_flight(SvShot *s, float dt)
{
    Vector2 target = {0};
    float radius = 0.0f;
    bool found = false;

    if (s->target_id == 0xB055u && sv_run.boss.active)
    {
        target = sv_run.boss.pos;
        radius = sv_run.boss.radius;
        found = true;
    }
    else for (int j = 0; j < SV_MAX_ENEMIES && s->target_id; j++)
    {
        SvEnemy *e = &sv_run.enemies[j];

        if (e->alive && e->id == s->target_id)
        {
            target = e->pos;
            radius = enemy_stats[e->type].radius;
            found = true;
            break;
        }
    }

    if (!found)
    {
        Target next = nearest_target(s->pos, 240.0f, NULL, 0);

        s->target_id = !next.found ? 0u : next.is_boss ? 0xB055u : next.enemy->id;
        return true;
    }

    if (Vector2Distance(s->pos, target) < radius + s->radius + AVISO_SPEED * dt * 0.5f)
    {
        s->pos = target;
        aviso_carimbar(s);
        return false;
    }

    {
        Vector2 wanted = Vector2Scale(direction_of(s->pos, target), AVISO_SPEED);
        // Perto do alvo a curva aperta, para o avião não ficar orbitando
        float turn = fminf(1.0f, dt * (Vector2Distance(s->pos, target) < 90.0f ? AVISO_CURVA * 3.0f : AVISO_CURVA));

        s->vel = Vector2Scale(Vector2Normalize(Vector2Lerp(s->vel, wanted, turn)), AVISO_SPEED);
    }
    return true;
}

static void update_shots(float dt)
{
    for (int i = 0; i < SV_MAX_SHOTS; i++)
    {
        SvShot *s = &sv_run.shots[i];

        bool bounced = false;

        if (!s->alive) continue;
        sv_duo_use(s->owner);   // Dupla: o tiro usa os bônus de quem atirou, e a nota volta para ele
        damage_source = s->weapon;

        if (s->kind == 2 && !update_nota_flight(s, dt)) continue;
        if (s->kind == 4 && !update_aviso_flight(s, dt)) continue;

        s->pos = Vector2Add(s->pos, Vector2Scale(s->vel, dt));
        if (s->kind != 4 && sv_map_point_blocked(s->pos, 2.0f))   // O avião voa por cima dos móveis
        {
            if (s->kind == 2) start_nota_return(s);   // Bateu num objeto: a nota volta
            else
            {
                s->alive = false;
                continue;
            }
        }
        if (s->kind != 2 || !s->returning) s->life -= dt;
        if (s->life <= 0.0f && !(s->kind == 2 && s->returning))
        {
            if (s->kind == 2) start_nota_return(s);
            else if (s->kind == 4)
            {
                aviso_carimbar(s);
                continue;
            }
            else
            {
                s->alive = false;
                continue;
            }
        }

        for (int j = 0; j < SV_MAX_ENEMIES && s->alive && !bounced; j++)
        {
            SvEnemy *e = &sv_run.enemies[j];

            if (!e->alive || id_listed(e->id, s->hit_ids, 4)) continue;
            if (Vector2Distance(s->pos, e->pos) < s->radius + enemy_stats[e->type].radius)
            {
                memmove(&s->hit_ids[1], &s->hit_ids[0], sizeof(unsigned) * 3);
                s->hit_ids[0] = e->id;
                damage_enemy(e, s->kind == 4 ? s->damage * AVISO_RASPAO : s->damage, Vector2Subtract(s->pos, s->vel), 30.0f);
                if (s->kind == 3) recursao_split(s);
                if (s->kind == 5)
                {
                    // O elástico acerta um por vez: ricocheteia ou acaba (um quadro só acerta um inimigo)
                    bounced = true;
                    if (!elastico_ricochet(s)) s->alive = false;
                }
                else if (--s->pierce <= 0) s->alive = false;
            }
        }

        if (s->alive && !bounced && sv_run.boss.active && !id_listed(0xB055u, s->hit_ids, 4))
        {
            if (Vector2Distance(s->pos, sv_run.boss.pos) < s->radius + sv_run.boss.radius)
            {
                memmove(&s->hit_ids[1], &s->hit_ids[0], sizeof(unsigned) * 3);
                s->hit_ids[0] = 0xB055u;
                sv_damage_boss((s->kind == 4 ? s->damage * AVISO_RASPAO : s->damage) * sv_run.player.dmg_mult * sv_ajuste(AJ_JOGADOR_DANO));
                if (s->kind == 3) recursao_split(s);
                if (s->kind == 5)
                {
                    if (!elastico_ricochet(s)) s->alive = false;
                }
                else if (--s->pierce <= 0) s->alive = false;
            }
        }
    }
}

// -----------------------------------------------------------------------------
// Inimigos
// -----------------------------------------------------------------------------

// Auditor: anda até o chip de XP solto mais perto e foge do jogador quando ele chega perto (o medo pesa mais que o chip).
// Com a navegação nova (slot >= 0) o medo foge pelo mapa de caminho, para longe do jogador contornando os objetos,
// e o caminho até um chip atrás de um objeto vem de um campo apontado para ele (chip_slot, 2 ou 3; -1 = desvio comum).
static float auditor_goal_distance = 1.0e9f;   // Distância até o chip que o Auditor persegue neste quadro (o olhar à frente não conta o que está depois dele)

static Vector2 auditor_heading(const SvEnemy *e, Vector2 toward, float distance, int slot, int chip_slot)
{
    Vector2 v = {0.0f, 0.0f};
    float fear = (340.0f - distance) / 340.0f;
    float best = 700.0f * 700.0f;
    const SvGem *target = NULL;
    float length;

    auditor_goal_distance = 1.0e9f;
    if (fear < 0.0f) fear = 0.0f;
    for (int g = 0; g < SV_MAX_GEMS; g++)
    {
        const SvGem *gem = &sv_run.gems[g];
        float dx, dy, d2;

        if (!gem->alive || gem->kind != 0 || gem->pulled) continue;
        dx = gem->pos.x - e->pos.x;
        dy = gem->pos.y - e->pos.y;
        d2 = dx * dx + dy * dy;
        if (d2 < best)
        {
            best = d2;
            target = gem;
        }
    }

    if (target)
    {
        Vector2 foot = {e->pos.x, e->pos.y + 10.0f}, chip = {target->pos.x, target->pos.y + 10.0f}, d;

        v = direction_of(e->pos, target->pos);
        auditor_goal_distance = sqrtf(best);
        // Com a navegação nova, se há objeto entre ele e o chip o caminho vem de um campo apontado para o chip (só 2 Auditores por vez)
        if (chip_slot >= 0 && !sv_nav_los(foot, chip))
        {
            sv_nav_aim(chip_slot, chip);
            if (sv_nav_direction(chip_slot, foot, &d)) v = d;
        }
    }
    if (fear > 0.0f)
    {
        Vector2 away = Vector2Scale(toward, -1.0f);

        if (slot >= 0) sv_nav_flee_direction(slot, (Vector2){e->pos.x, e->pos.y + 10.0f}, &away);   // Sem rota de fuga, foge em linha reta
        v = Vector2Add(v, Vector2Scale(away, 2.2f * fear));
    }

    // Perto da borda do mapa, o medo não pode encurralá-lo: puxa para o centro
    if (e->pos.x < 220.0f || e->pos.y < 220.0f || e->pos.x > SV_WORLD_W - 220.0f || e->pos.y > SV_WORLD_H - 220.0f)
    {
        v = Vector2Add(v, Vector2Scale(direction_of(e->pos, (Vector2){SV_WORLD_W / 2.0f, SV_WORLD_H / 2.0f}), 1.2f));
    }

    length = Vector2Length(v);
    if (length < 0.05f) return (Vector2){cosf(e->timer * 0.7f), sinf(e->timer * 0.7f)};   // Sem chip e sem medo: vagueia
    return Vector2Scale(v, 1.0f / length);
}

// -----------------------------------------------------------------------------
// Navegação dos inimigos (passo 3): desvio por nível, mapa de caminho e separação (veja sv_nav.h e sv_rules.h)
// -----------------------------------------------------------------------------

#define NAV_DETOUR_HOLD 0.3f     // O desvio dura mais um pouco depois que o caminho abre, para passar da quina
#define NAV_SIDE_MEMORY 1.2f     // Quanto tempo o lado escolhido é lembrado (evita ir e voltar na mesma quina)
#define SEP_CELL 48.0f
#define SEP_CELL_I 48
#define SEP_COLS (SV_WORLD_W / SEP_CELL_I + 2)
#define SEP_ROWS (SV_WORLD_H / SEP_CELL_I + 2)

static short sep_head[SEP_COLS * SEP_ROWS];
static short sep_next[SV_MAX_ENEMIES];

// Vetor unitário, ou o reserva se o tamanho é zero ou inválido (normalizar zero dá valor inválido)
static Vector2 safe_unit(Vector2 v, Vector2 fallback)
{
    float length = sqrtf(v.x * v.x + v.y * v.y);

    if (!(length > 0.0001f) || !isfinite(length)) return fallback;
    return (Vector2){v.x / length, v.y / length};
}

// Todo quadro: entrega ao mapa de caminho onde está cada jogador de pé (pé = onde o círculo de colisão fica)
static void nav_prepare(float dt)
{
    Vector2 goals[SV_DUO_PLAYERS];
    bool standing[SV_DUO_PLAYERS];
    int count = sv_duo_count();

    if (!sv_nav_enabled()) return;
    for (int i = 0; i < count && i < SV_DUO_PLAYERS; i++)
    {
        standing[i] = sv_duo_standing(i);
        goals[i] = (Vector2){sv_duo_player(i)->pos.x, sv_duo_player(i)->pos.y + 10.0f};
    }
    sv_nav_tick(dt, goals, standing, count);

    // Grade de vizinhança para a separação dos inimigos de nível 3 em diante
    memset(sep_head, 0xFF, sizeof(sep_head));
    for (int i = 0; i < SV_MAX_ENEMIES; i++)
    {
        const SvEnemy *e = &sv_run.enemies[i];
        int c, r;

        if (!e->alive || e->wall) continue;
        c = (int)(e->pos.x / SEP_CELL);
        r = (int)(e->pos.y / SEP_CELL);
        if (c < 0 || r < 0 || c >= SEP_COLS || r >= SEP_ROWS) continue;
        sep_next[i] = sep_head[r * SEP_COLS + c];
        sep_head[r * SEP_COLS + c] = (short)i;
    }
}

// Empurrão para longe dos vizinhos muito colados (soma ponderada, tamanho no máximo 1,5)
static Vector2 nav_separation(int index)
{
    const SvEnemy *e = &sv_run.enemies[index];
    Vector2 push = {0.0f, 0.0f};
    int c = (int)(e->pos.x / SEP_CELL), r = (int)(e->pos.y / SEP_CELL);
    float length;

    for (int dr = -1; dr <= 1; dr++)
    {
        for (int dc = -1; dc <= 1; dc++)
        {
            int cc = c + dc, rr = r + dr;

            if (cc < 0 || rr < 0 || cc >= SEP_COLS || rr >= SEP_ROWS) continue;
            for (int j = sep_head[rr * SEP_COLS + cc]; j >= 0; j = sep_next[j])
            {
                const SvEnemy *o = &sv_run.enemies[j];
                float dx, dy, d2, reach;

                if (j == index || !o->alive || o->wall) continue;
                dx = e->pos.x - o->pos.x;
                dy = e->pos.y - o->pos.y;
                d2 = dx * dx + dy * dy;
                reach = fminf((enemy_stats[e->type].radius + enemy_stats[o->type].radius) * SV_SEP_SOFT, SEP_CELL);   // Passo 39: folga de ~1 raio
                if (d2 >= reach * reach) continue;
                if (d2 < 0.0001f)
                {
                    float a = (float)(e->id % 628u) * 0.01f;   // Exatamente no mesmo ponto: cada um sai para um lado

                    push = Vector2Add(push, (Vector2){cosf(a), sinf(a)});
                }
                else
                {
                    float d = sqrtf(d2), w = (reach - d) / reach;

                    push = Vector2Add(push, (Vector2){dx / d * w, dy / d * w});
                }
            }
        }
    }
    length = sqrtf(push.x * push.x + push.y * push.y);
    if (!isfinite(length)) return (Vector2){0.0f, 0.0f};
    if (length > 1.5f) push = Vector2Scale(push, 1.5f / length);
    return push;
}

// Escolhe o lado do desvio: o que está livre; com os dois livres, o que aproxima do jogador; com os dois fechados, deixa
// para a troca de lado do travamento. O lado já escolhido há pouco vale de novo, para não ir e voltar na mesma quina.
static void nav_begin_detour(SvEnemy *e, Vector2 normal, Vector2 toward, float probe, float radius)
{
    Vector2 foot = {e->pos.x, e->pos.y + 10.0f};
    Vector2 tangent = {-normal.y, normal.x};
    float reach = probe + radius + 6.0f;
    bool free_a = !sv_map_point_blocked(Vector2Add(foot, Vector2Scale(tangent, reach)), radius);
    bool free_b = !sv_map_point_blocked(Vector2Subtract(foot, Vector2Scale(tangent, reach)), radius);
    int sign;

    if (e->nav_side_mem > 0.0f && e->detour_sign != 0) sign = e->detour_sign;
    else if (free_a != free_b) sign = free_a ? 1 : -1;
    else if (free_a) sign = Vector2DotProduct(tangent, toward) >= 0.0f ? 1 : -1;
    else sign = e->detour_sign != 0 ? e->detour_sign : ((e->id & 1u) ? 1 : -1);

    e->detour_sign = sign;
    e->nav_n = normal;
    e->nav_side_mem = NAV_SIDE_MEMORY;
}

// Afogado: com um objeto entre ele e o jogador, procura em volta (até 200 px) o ponto livre mais perto que tem linha de tiro
// até o jogador dentro do alcance do cuspe e vai até lá; o ponto é escolhido de novo a cada 0,5 s. Falso se não achou (usa o mapa de caminho).
static bool nav_shot_heading(SvEnemy *e, Vector2 foot, Vector2 goal, float dt, Vector2 *dir)
{
    if (Vector2Distance(foot, goal) > 340.0f)
    {
        e->nav_aim_ok = false;
        return false;
    }
    e->nav_aim_time -= dt;
    if (e->nav_aim_time <= 0.0f)
    {
        float best = 0.0f;

        // Períodos um pouco diferentes por id, para os Afogados não recalcularem todos no mesmo quadro
        e->nav_aim_time = 0.42f + (float)(e->id % 8) * 0.02f;
        e->nav_aim_ok = false;
        for (int ring = 1; ring <= 5; ring++)
        {
            for (int k = 0; k < 12; k++)
            {
                float a = (float)k * PI / 6.0f;
                Vector2 c = {foot.x + cosf(a) * 40.0f * (float)ring, foot.y + sinf(a) * 40.0f * (float)ring};
                float d = Vector2Distance(c, goal);

                if (d > 260.0f || sv_nav_cell_blocked((int)floorf(c.x / SV_NAV_CELL), (int)floorf(c.y / SV_NAV_CELL))) continue;
                if (e->nav_aim_ok && d >= best) continue;
                if (!sv_nav_los(c, goal) || !sv_nav_los(foot, c)) continue;
                e->nav_aim = c;
                e->nav_aim_ok = true;
                best = d;
            }
            if (e->nav_aim_ok) break;   // O anel mais perto que tem ponto bom
        }
    }
    if (!e->nav_aim_ok || Vector2Distance(foot, e->nav_aim) < 6.0f) return false;
    if (!sv_nav_los(foot, e->nav_aim)) return false;
    *dir = direction_of(foot, e->nav_aim);
    return true;
}

// Níveis 4 e 5: sem linha livre até o jogador, a direção vem do mapa de caminho. Falso se não há direção (usa o desvio comum).
static bool nav_flow_heading(int slot, SvEnemy *e, const SvPlayer *p, float dt, Vector2 *desired)
{
    Vector2 foot = {e->pos.x, e->pos.y + 10.0f};
    Vector2 goal = {p->pos.x, p->pos.y + 10.0f};
    Vector2 d;

    if (sv_nav_los(foot, goal)) return false;
    if (e->type == EN_AFOGADO && nav_shot_heading(e, foot, goal, dt, &d))
    {
        *desired = d;
        return true;
    }
    if (!sv_nav_direction(slot, foot, &d)) return false;
    *desired = d;
    return true;
}

// Desvio dos objetos: olha à frente (mais longe nos níveis altos), começa a contornar pelo lado livre e segue até o caminho abrir.
static void nav_avoid(SvEnemy *e, float radius, int tier, Vector2 toward, float goal_distance, bool used_flow, float dt, Vector2 *desired)
{
    float probe = tier >= SV_NAV_TIER_OLHA ? 42.0f : 14.0f;

    if (e->nav_side_mem > 0.0f) e->nav_side_mem -= dt;

    if (!used_flow && goal_distance > probe + radius + 6.0f)   // Perto do alvo não há o que olhar: o objeto que sobra está depois dele
    {
        Vector2 heading = safe_unit(*desired, toward);
        Vector2 ahead = {e->pos.x + heading.x * (probe + radius), e->pos.y + 10.0f + heading.y * (probe + radius)};

        if (sv_map_point_blocked(ahead, radius))
        {
            if (e->detour <= 0.0f) nav_begin_detour(e, Vector2Scale(heading, -1.0f), toward, probe, radius);
            if (e->detour < NAV_DETOUR_HOLD) e->detour = NAV_DETOUR_HOLD;   // Segue contornando enquanto o caminho reto estiver fechado
        }
    }

    if (e->detour > 0.0f)
    {
        Vector2 normal = safe_unit(e->nav_n, Vector2Scale(toward, -1.0f));
        Vector2 side = {-normal.y * (float)e->detour_sign, normal.x * (float)e->detour_sign};

        e->detour -= dt;
        *desired = safe_unit(Vector2Add(Vector2Scale(side, 1.0f), Vector2Scale(toward, 0.35f)), side);
    }
}

// Bateu num objeto: guarda a normal do contato e começa (ou renova) o desvio
static void nav_contact(SvEnemy *e, Vector2 before, float pushed, Vector2 toward, bool used_flow, float radius, int tier)
{
    Vector2 moved;
    float length;

    if (pushed <= 0.05f || used_flow) return;
    moved = Vector2Subtract(e->pos, before);
    length = sqrtf(moved.x * moved.x + moved.y * moved.y);
    if (!(length > 0.01f) || !isfinite(length)) return;   // Sem direção do empurrão: não há o que contornar
    moved = Vector2Scale(moved, 1.0f / length);

    if (e->detour <= 0.0f) nav_begin_detour(e, moved, toward, tier >= SV_NAV_TIER_OLHA ? 42.0f : 14.0f, radius);
    else e->nav_n = moved;
    if (e->detour < NAV_DETOUR_HOLD) e->detour = NAV_DETOUR_HOLD;
}

// Zera a memória de navegação (depois de renascer em outro ponto)
static void nav_forget(SvEnemy *e)
{
    e->detour = 0.0f;
    e->nav_side_mem = 0.0f;
    e->nav_time = 0.0f;
    e->nav_lost = 0.0f;
    e->nav_mark = e->pos;
}

// Percebe que travou: se quase não saiu do lugar em SV_NAV_STUCK_WINDOW, troca de lado e recua um pouco.
// Devolve true se ficou preso e fora da tela por SV_NAV_LOST_SECONDS (quem chama o faz renascer na borda).
static bool nav_stuck_check(SvEnemy *e, float speed, float dt, Vector2 toward, float distance, Vector2 player_delta)
{
    float moved;

    e->nav_time += dt;
    if (e->nav_time < SV_NAV_STUCK_WINDOW) return false;

    moved = Vector2Distance(e->pos, e->nav_mark);
    if (sv_nav_stuck(moved, speed, e->nav_time) && distance > 40.0f)
    {
        e->detour_sign = e->detour_sign != 0 ? -e->detour_sign : 1;
        e->detour = 0.9f;
        e->nav_side_mem = 1.5f;
        e->vel = Vector2Add(e->vel, Vector2Scale(toward, -70.0f));
        if (sv_nav_offscreen(player_delta.x, player_delta.y)) e->nav_lost += e->nav_time;
        else e->nav_lost = 0.0f;
    }
    else
    {
        e->nav_lost = 0.0f;
    }
    e->nav_time = 0.0f;
    e->nav_mark = e->pos;
    return e->nav_lost >= SV_NAV_LOST_SECONDS;
}

static void update_enemies(float dt)
{
    SvPlayer *p = &sv_run.player;
    float danger_scale = sv_enemy_damage_scale(sv_run.act_number, sv_act_elapsed()) * sv_ajuste(AJ_INIMIGO_DANO);
    bool nav = sv_nav_enabled();
    int auditors_seen = 0;

    if (sv_run.cheats[CHEAT_FREEZE]) return;   // Trapaça: inimigos parados

    for (int i = 0; i < SV_MAX_ENEMIES; i++)
    {
        SvEnemy *e = &sv_run.enemies[i];
        const EnemyStats *stats;
        Vector2 toward, desired;
        float distance, speed, damage;
        int slot = 0, tier;
        bool used_flow = false;

        if (!e->alive) continue;
        stats = &enemy_stats[e->type];
        speed = stats->speed * sv_ajuste(AJ_INIMIGO_VELOCIDADE) * sv_ajuste_inimigo(e->type, AJ_EN_VELOCIDADE);   // Ajustes remotos: vale também para o detector de inimigo travado
        damage = stats->damage * sv_ajuste_inimigo(e->type, AJ_EN_DANO);
        if (e->type == EN_CHAMADO)   // Passo 34: o Chamado de ato avançado é mais rápido e bate mais forte
        {
            speed *= sv_chamado_speed_mult(e->tier);
            damage *= sv_chamado_damage_mult(e->tier);
        }
        tier = sv_nav_tier(sv_enemy_level(e->type));

        // Dupla: o inimigo vai atrás de quem está de pé e mais perto. p passa a ser esse jogador
        if (sv_run.duo)
        {
            int target = sv_duo_nearest(e->pos);

            slot = target;   // -1 se os dois caíram: sem mapa de caminho
            if (target >= 0) sv_duo_use(target);
        }

        e->anim += dt;
        e->timer += dt;
        if (e->hurt_flash > 0.0f) e->hurt_flash -= dt;
        if (e->confused > 0.0f) e->confused -= dt;
        for (int w = 0; w < W_COUNT; w++)
        {
            if (e->wcd[w] > 0.0f) e->wcd[w] -= dt * recharge_pace();
        }

        toward = direction_of(e->pos, p->pos);
        distance = Vector2Distance(e->pos, p->pos);

        if (e->wall) desired = (Vector2){cosf(e->aux_angle), sinf(e->aux_angle)};
        else if (e->confused > 0.0f) desired = Vector2Scale((Vector2){-toward.x + sinf(e->timer * 9.0f) * 0.8f, -toward.y + cosf(e->timer * 7.0f) * 0.8f}, 0.7f);
        else if (e->type == EN_AUDITOR)
        {
            int chip_slot = nav && auditors_seen < SV_NAV_SLOTS - SV_NAV_PLAYER_SLOTS ? SV_NAV_PLAYER_SLOTS + auditors_seen : -1;

            auditors_seen++;
            desired = auditor_heading(e, toward, distance, nav ? slot : -1, chip_slot);
        }
        else desired = toward;

        // Níveis 4 e 5: sem linha livre até o jogador, seguem o mapa de caminho
        if (nav && !e->wall && e->confused <= 0.0f && e->type != EN_AUDITOR && e->type != EN_CRACHA && tier == SV_NAV_TIER_CAMINHO && slot >= 0)
        {
            used_flow = nav_flow_heading(slot, e, p, dt, &desired);
        }

        if (e->type == EN_NOTIFICACAO && !e->wall && e->confused <= 0.0f)
        {
            Vector2 perpendicular = {-toward.y, toward.x};

            desired = Vector2Add(desired, Vector2Scale(perpendicular, sinf(e->timer * 6.0f) * 0.9f));
        }

        if (!nav)
        {
            // Navegação antiga (só no debug, para comparar): contorna por 0,6 s para o lado do número do inimigo
            if (e->detour > 0.0f)
            {
                Vector2 side = {-toward.y * (float)e->detour_sign, toward.x * (float)e->detour_sign};

                e->detour -= dt;
                desired = Vector2Normalize(Vector2Add(Vector2Scale(desired, 0.4f), Vector2Scale(side, 0.9f)));
            }
        }
        else
        {
            // Bateu num objeto ou vai bater: contorna pelo lado livre até o caminho abrir
            if (!e->wall && e->type != EN_CRACHA) nav_avoid(e, stats->radius * 0.7f, tier, e->type == EN_AUDITOR ? safe_unit(desired, toward) : toward, e->type == EN_AUDITOR ? auditor_goal_distance : distance, used_flow, dt, &desired);

            // Passo 39: todos (não só o nível 3 em diante) mantêm distância dos vizinhos, para não formar bolos; a fila de Crachás fica como está
            if (!e->wall && e->confused <= 0.0f && e->type != EN_CRACHA)
            {
                float pace = fmaxf(Vector2Length(desired), 1.0f);   // O desvio não tira velocidade de ninguém (a Notificação, em zigue-zague, passa de 1)

                desired = Vector2Scale(safe_unit(Vector2Add(desired, Vector2Scale(nav_separation(i), 0.9f)), safe_unit(desired, toward)), pace);
            }
        }

        e->pos = Vector2Add(e->pos, Vector2Scale(desired, speed * dt));
        e->pos = Vector2Add(e->pos, Vector2Scale(e->vel, dt));
        e->vel = Vector2Scale(e->vel, expf(-8.0f * dt));

        // O Dado Enviesado e o Crachá Fantasma atravessam objetos; os outros batem neles
        if (!e->wall && e->type != EN_CRACHA)
        {
            Vector2 before = e->pos;
            float pushed = sv_map_collide(&e->pos, stats->radius * 0.7f, 10.0f);

            if (nav)
            {
                nav_contact(e, before, pushed, e->type == EN_AUDITOR ? safe_unit(desired, toward) : toward, used_flow, stats->radius * 0.7f, tier);
            }
            else if (pushed > 0.4f && e->detour <= 0.0f)
            {
                e->detour = 0.6f;
                e->detour_sign = (e->id & 1u) ? 1 : -1;
            }
        }

        // Percebe que travou (trocando de lado) e, preso de vez e fora da tela, renasce na borda
        if (nav && !e->wall && e->type != EN_CRACHA)
        {
            if (nav_stuck_check(e, speed, dt, toward, distance, Vector2Subtract(e->pos, p->pos)))
            {
                spawn_ring_position(820.0f, &e->pos);
                e->pos = free_of_props(e->type, e->pos);
                nav_forget(e);
                distance = Vector2Distance(e->pos, p->pos);
            }
        }

        if (fabsf(desired.x) > fabsf(desired.y))
        {
            e->facing = 1;
            e->flip = desired.x < 0.0f;
        }
        else
        {
            e->facing = desired.y > 0.0f ? 0 : 2;
        }

        // Quem ficou longe demais volta para a borda da tela, como em todo jogo do gênero
        if (distance > 1150.0f)
        {
            if (e->wall)
            {
                e->alive = false;
                sv_run.enemy_count--;
                continue;
            }
            spawn_ring_position(820.0f, &e->pos);
            if (nav)
            {
                e->pos = free_of_props(e->type, e->pos);
                nav_forget(e);
            }
            distance = Vector2Distance(e->pos, p->pos);
        }

        // Comportamentos próprios
        if (e->type == EN_AFOGADO && distance < sv_ajuste(AJ_AFOGADO_ALCANCE) && e->timer > sv_ajuste(AJ_AFOGADO_INTERVALO))
        {
            SvHazard *h = NULL;

            e->timer = 0.0f;
            for (int j = 0; j < SV_MAX_HAZARDS; j++)
            {
                if (!sv_run.hazards[j].alive) { h = &sv_run.hazards[j]; break; }
            }
            if (h)
            {
                memset(h, 0, sizeof(*h));
                h->alive = true;
                h->kind = HZ_PROJ;
                h->sprite = -2;
                h->pos = e->pos;
                h->vel = Vector2Scale(toward, sv_ajuste(AJ_AFOGADO_TIRO));
                h->radius = 6.0f;
                h->life = h->max_life = 3.0f;
                h->damage = sv_ajuste(AJ_AFOGADO_TIRO_DANO) * danger_scale * sv_ajuste_inimigo(EN_AFOGADO, AJ_EN_DANO);
                sv_sfx(SND_afogadoCospe);
            }
        }
        else if (e->type == EN_ECO)
        {
            if (e->pull > 0.0f)
            {
                // O puxão: um único empurrão de SV_ECO_PULL px, espalhado em SV_ECO_PULL_TIME para não parecer teletransporte
                float step = sv_ajuste(AJ_ECO_PUXAO) / SV_ECO_PULL_TIME * (dt < e->pull ? dt : e->pull);

                if (step > distance - 20.0f) step = distance - 20.0f;
                if (step > 0.0f)
                {
                    p->pos = Vector2Add(p->pos, Vector2Scale(toward, -step));
                    sv_map_collide(&p->pos, 7.0f, 10.0f);   // A mesma resolução do movimento: nunca termina dentro de um objeto
                }
                e->pull -= dt;
            }
            else if (e->warn > 0.0f)
            {
                e->warn -= dt;
                if (e->warn <= 0.0f)
                {
                    e->warn = 0.0f;
                    if (distance < sv_ajuste(AJ_ECO_ALCANCE) * 1.25f) e->pull = SV_ECO_PULL_TIME;   // Quem já se afastou demais não é puxado
                }
            }
            else if (distance < sv_ajuste(AJ_ECO_ALCANCE) && sv_run.eco_cooldown <= 0.0f)
            {
                // Só um Eco puxa por vez: a espera começa no aviso e vale para todos os Ecos
                e->warn = sv_ajuste(AJ_ECO_AVISO);
                sv_run.eco_cooldown = sv_ajuste(AJ_ECO_AVISO) + sv_ajuste(AJ_ECO_RECARGA);
                sv_sfx(SND_ecoSussurro);
            }
        }
        else if (e->type == EN_AUDITOR)
        {
            // Recolhe os chips de XP que estiverem ao alcance (os que o jogador já puxou ficam para ele)
            for (int g = 0; g < SV_MAX_GEMS; g++)
            {
                SvGem *gem = &sv_run.gems[g];

                if (!gem->alive || gem->kind != 0 || gem->pulled) continue;
                if (Vector2Distance(gem->pos, e->pos) < 16.0f)
                {
                    gem->alive = false;
                    e->carried += gem->value;
                    e->chips++;
                }
            }
            if (distance < 320.0f && e->timer > 1.3f)
            {
                e->timer = 0.0f;
                sv_sfx(SND_auditorPassos);
            }
        }
        else if (e->type == EN_NOTIFICACAO && e->timer > 2.5f && distance < 300.0f)
        {
            e->timer = 0.0f;
            sv_sfx(SND_notificacaoPing);
        }
        else if (e->type == EN_CRACHA && e->timer > 3.0f && distance < 260.0f)
        {
            e->timer = 0.0f;
            sv_sfx(SND_crachaAtravessa);
        }

        // Contato com o jogador
        if (distance < stats->radius + 8.0f)
        {
            if (e->fake)
            {
                sv_sfx(SND_alucinacaoSome);
                kill_enemy(e);
                continue;
            }
            sv_medicao_causa(SV_CAUSA_INIMIGO, e->type);
            sv_hit_cause(SV_HIT_ENEMY, e->type);
            sv_hurt_player(damage * danger_scale, EFF_NONE, 0.0f);

            // Espinhos Corporativos: quem encosta também leva dano
            if (passive_level(P_ESPINHOS) > 0 && e->wcd[W_GRAMPEADOR] <= 0.0f)
            {
                e->wcd[W_GRAMPEADOR] = 0.5f;
                damage_source = -1;   // Espinhos é passivo: conta em "Outros"
                damage_enemy(e, passive_gain(P_ESPINHOS, 4.0f), p->pos, 80.0f);
            }
        }

        // Dupla: quem não é o alvo também se machuca se encostar
        if (sv_run.duo && e->alive)
        {
            int other = 1 - sv_run.active;
            SvPlayer *o = sv_duo_player(other);

            if (!o->down && Vector2Distance(e->pos, o->pos) < stats->radius + 8.0f)
            {
                if (e->fake)
                {
                    sv_sfx(SND_alucinacaoSome);
                    kill_enemy(e);
                    continue;
                }
                sv_medicao_causa(SV_CAUSA_INIMIGO, e->type);
                sv_hit_cause(SV_HIT_ENEMY, e->type);
                sv_hurt_target(other, damage * danger_scale, EFF_NONE, 0.0f);
            }
        }
    }

    // Separação: ninguém fica em cima do outro
    if (nav)
    {
        // Com a navegação nova os vizinhos vêm da grade de nav_prepare (custo linear em vez de comparar todos os pares)
        for (int i = 0; i < SV_MAX_ENEMIES; i++)
        {
            SvEnemy *a = &sv_run.enemies[i];
            int c, r;

            if (!a->alive || a->wall) continue;
            c = (int)(a->pos.x / SEP_CELL);
            r = (int)(a->pos.y / SEP_CELL);
            for (int rr = r - 1; rr <= r + 1; rr++)
            {
                for (int cc = c - 1; cc <= c + 1; cc++)
                {
                    if (cc < 0 || rr < 0 || cc >= SEP_COLS || rr >= SEP_ROWS) continue;
                    for (int j = sep_head[rr * SEP_COLS + cc]; j >= 0; j = sep_next[j])
                    {
                        SvEnemy *b = &sv_run.enemies[j];
                        float dx, dy, d2, minimum;

                        if (j <= i || !b->alive || b->wall) continue;
                        dx = a->pos.x - b->pos.x;
                        dy = a->pos.y - b->pos.y;
                        d2 = dx * dx + dy * dy;
                        minimum = (enemy_stats[a->type].radius + enemy_stats[b->type].radius) * SV_SEP_HARD;
                        if (d2 < minimum * minimum && d2 > 0.01f)
                        {
                            float d = sqrtf(d2);
                            float push = (minimum - d) * 0.5f;

                            a->pos.x += dx / d * push;
                            a->pos.y += dy / d * push;
                            b->pos.x -= dx / d * push;
                            b->pos.y -= dy / d * push;
                        }
                    }
                }
            }
        }
        return;
    }
    for (int i = 0; i < SV_MAX_ENEMIES; i++)
    {
        SvEnemy *a = &sv_run.enemies[i];

        if (!a->alive || a->wall) continue;
        for (int j = i + 1; j < SV_MAX_ENEMIES; j++)
        {
            SvEnemy *b = &sv_run.enemies[j];
            float dx, dy, d2, minimum;

            if (!b->alive || b->wall) continue;
            dx = a->pos.x - b->pos.x;
            if (dx > 30.0f || dx < -30.0f) continue;
            dy = a->pos.y - b->pos.y;
            d2 = dx * dx + dy * dy;
            minimum = (enemy_stats[a->type].radius + enemy_stats[b->type].radius) * SV_SEP_HARD;
            if (d2 < minimum * minimum && d2 > 0.01f)
            {
                float d = sqrtf(d2);
                float push = (minimum - d) * 0.5f;

                a->pos.x += dx / d * push;
                a->pos.y += dy / d * push;
                b->pos.x -= dx / d * push;
                b->pos.y -= dy / d * push;
            }
        }
    }
}

// -----------------------------------------------------------------------------
// Itens
// -----------------------------------------------------------------------------

// Dupla: um chip de XP pego por um sobe a barra dos dois (cada um com o seu bônus de XP).
// Quem está caído (esperando ou já fora) não ganha nada: nem XP nem o nível do baú. Senão, ao
// levantar, subiria vários níveis de uma vez com o que o parceiro juntou sozinho
static void share_with_partner(int kind, float value)
{
    SvPlayer *partner;

    if (!sv_run.duo) return;
    partner = sv_duo_player(1 - sv_run.active);
    if (partner->down) return;
    if (kind == 0) partner->xp += value * partner->xp_mult * sv_ajuste(AJ_XP);
    else if (kind == 3) partner->pending_levels++;
}

static void update_gems(float dt)
{
    SvPlayer *p = &sv_run.player;
    float magnet_mult = sv_start_flow(sv_run.act_number) ? SV_START_MAGNET_MULT : 1.0f;   // Ato I: raio de coleta maior (passo 18)

    for (int i = 0; i < SV_MAX_GEMS; i++)
    {
        SvGem *g = &sv_run.gems[i];
        float d, magnet;

        if (!g->alive) continue;

        // Dupla: o item vai para quem está de pé e mais perto
        if (sv_run.duo)
        {
            int nearest = sv_duo_nearest(g->pos);

            if (nearest < 0) continue;
            sv_duo_use(nearest);
        }
        d = Vector2Distance(g->pos, p->pos);
        magnet = p->magnet_range * magnet_mult * sv_ajuste(AJ_JOGADOR_COLETA);

        if (g->kind == 3 || g->kind == 2) { if (d < magnet * 0.5f) g->pulled = true; }
        else if (d < magnet) g->pulled = true;

        if (g->pulled) g->pos = Vector2Add(g->pos, Vector2Scale(direction_of(g->pos, p->pos), 300.0f * dt));

        if (d < 11.0f)
        {
            g->alive = false;
            switch (g->kind)
            {
            case 0:
            {
                // Na dupla cada chip vale menos (SV_DUO_XP_MULT): caem mais chips e os dois ganham o valor inteiro
                float value = g->value * (sv_run.duo ? sv_ajuste(AJ_DUPLA_XP) : 1.0f);

                p->xp += value * p->xp_mult * sv_ajuste(AJ_XP);
                share_with_partner(0, value);
                sv_sfx(SND_coletaXp);
                break;
            }
            case 1:
            {
                sv_run.coins++;
                p->stats.coins++;   // Dupla: p é quem pegou a moeda (sv_duo_use acima)
                sv_sfx(SND_coletaMoeda);
                break;
            }
            case 2:
                p->hp += g->value * sv_ajuste(AJ_MARMITA_CURA);
                if (p->hp > p->max_hp) p->hp = p->max_hp;
                sv_sfx(SND_marmita);
                break;
            case 3:
                p->pending_levels++;
                share_with_partner(3, 0.0f);
                sv_sfx(SND_bau);
                break;
            }
        }
    }
}

// -----------------------------------------------------------------------------
// Nível e escolhas
// -----------------------------------------------------------------------------

#define CARD_WEIGHT 10             // Peso de uma carta comum no sorteio (poder novo pesa conforme o tier)
#define LANTERNA_WEIGHT 40         // Peso da Lanterna: no escuro ela faz falta

static void check_level_up_duo(void);

// Peso de uma carta nova com a chance que o ajuste dá. Os pesos são inteiros: uma chance pequena ainda pesa 1
static int card_weight(int weight, float chance)
{
    int scaled = (int)lroundf((float)weight * chance);

    return scaled < 1 ? 1 : scaled;
}

static int new_weapon_weight(int weapon)
{
    return card_weight(sv_weapon_weight(weapon), sv_ajuste_target(sv_ajuste_id_habilidade(weapon, AJ_HB_CHANCE)));
}

// O poder pode vir como carta nova: liberado e com a chance acima de zero
static bool weapon_offered(int weapon)
{
    return sv_weapon_available(weapon) && sv_ajuste_target(sv_ajuste_id_habilidade(weapon, AJ_HB_CHANCE)) > 0.0f;
}

static int weapon_slots(void) { return sv_ajuste_inteiro(AJ_VAGAS_PODERES); }
static int weapon_level_cap(void) { return sv_ajuste_inteiro(AJ_MAX_PODER); }

// Passo 23: a carta de subir o poder inicial do personagem pesa 4x enquanto ele está abaixo do nível 5
static int choice_weight(const SvChoice *c)
{
    if (c->kind == 0) return new_weapon_weight(c->id);
    if (c->kind == 1)
    {
        SvWeapon *owned = find_weapon(c->id);

        if (owned && c->id == sv_run.player.start_weapon) return sv_start_card_weight(CARD_WEIGHT, owned->level);
        return CARD_WEIGHT;
    }
    if (c->kind == 2) return card_weight(c->id == P_LANTERNA ? LANTERNA_WEIGHT : CARD_WEIGHT, sv_ajuste_target(sv_ajuste_id_passiva(c->id, AJ_PS_CHANCE)));
    return c->kind == 3 && c->id == P_LANTERNA ? LANTERNA_WEIGHT : CARD_WEIGHT;
}

int sv_passive_slots_used(const SvPlayer *p)
{
    bool lanterna = false;

    for (int i = 0; i < p->passive_count; i++)
    {
        if (p->passives[i].id == P_LANTERNA) lanterna = true;
    }
    return sv_passive_slots(p->passive_count, lanterna);
}

// A Lanterna é um espaço extra: cabe sempre (uma só); as outras passivas disputam as 5 vagas
bool sv_passive_has_room(const SvPlayer *p, int passive)
{
    if (passive == P_LANTERNA) return p->passive_count < SV_PASSIVE_SLOTS;
    return sv_passive_slots_used(p) < sv_ajuste_inteiro(AJ_VAGAS_PASSIVAS);
}

static int max_int(int a, int b)
{
    return a > b ? a : b;
}

// O maior nível da partida (na dupla, o dos dois)
static int run_level(void)
{
    if (sv_run.duo) return max_int(sv_duo_player(0)->level, sv_duo_player(1)->level);
    return sv_run.player.level;
}

// O maior ato que a partida alcançou (1 = ato I). O ato novo começa quando o chefe do anterior cai; o ato VI (Hora Extra)
// só abre quando o jogador escolhe continuar depois da IARA.
static int run_act_reached(void)
{
    return sv_run.act_number + 1;
}

SvProgress sv_progress_saved(void)
{
    return (SvProgress){sv_meta.runs, sv_meta.wins, sv_meta.best_seconds, sv_meta.kills, sv_meta.best_level, sv_meta.run_kills, sv_meta.run_bosses, sv_meta.best_act, sv_meta.legacy_unlocked};
}

SvProgress sv_progress_now(void)
{
    SvProgress progress = sv_progress_saved();

    // O que a partida atual já garantiu: depois de paga (finished_flag) isso já está no save
    if (!finished_flag && !sv_run.cheated)
    {
        progress.kills += sv_run.kills;
        if ((int)sv_run.time > progress.best_seconds) progress.best_seconds = (int)sv_run.time;
        if (sv_run_won()) progress.wins++;
        progress.best_level = max_int(progress.best_level, run_level());
        progress.run_kills = max_int(progress.run_kills, sv_run.kills);
        progress.run_bosses = max_int(progress.run_bosses, sv_run.bosses_defeated);
        progress.best_act = max_int(progress.best_act, run_act_reached());
    }
    return progress;
}

bool sv_weapon_available(int weapon)
{
    return sv_debug_mode || sv_weapon_unlocked(weapon, sv_progress_now());
}

// Passo 23: se nenhuma carta é de poder (nova ou de subir um poder que já tem), a última vira a de subir o poder inicial do
// personagem; com ele no máximo (ou sem ele), vira a de um poder novo sorteado com o peso do tier. Sem nenhum dos dois, fica como está.
static void guarantee_power_card(SvPlayer *p)
{
    int start = p->start_weapon;
    SvWeapon *own = find_weapon(start);
    SvChoice card = {-1, 0};
    int last = sv_run.choice_count - 1;

    for (int i = 0; i < sv_run.choice_count; i++)
    {
        if (sv_run.choices[i].kind == 0 || sv_run.choices[i].kind == 1) return;
    }
    if (last < 0) return;

    if (own && own->level < weapon_level_cap()) card = (SvChoice){1, start};
    else if (p->weapon_count < weapon_slots())
    {
        int total = 0;

        for (int w = 0; w < W_COUNT; w++)
        {
            if (!find_weapon(w) && weapon_offered(w)) total += new_weapon_weight(w);
        }
        if (total > 0)
        {
            float roll = sv_rand() * (float)total;

            for (int w = 0; w < W_COUNT && card.kind < 0; w++)
            {
                if (find_weapon(w) || !weapon_offered(w)) continue;
                roll -= (float)new_weapon_weight(w);
                if (roll < 0.0f) card = (SvChoice){0, w};
            }
            if (card.kind < 0)
            {
                for (int w = W_COUNT - 1; w >= 0 && card.kind < 0; w--)
                {
                    if (!find_weapon(w) && weapon_offered(w)) card = (SvChoice){0, w};
                }
            }
        }
    }
    if (card.kind < 0) return;

    while (last > 0 && sv_run.choices[last].kind == 7) last--;   // O Socorro da dupla fica onde está
    sv_run.choices[last] = card;
}

static void build_choices(void)
{
    SvChoice pool[32];
    int count = 0, cards = sv_ajuste_inteiro(AJ_NIVEL_CARTAS);
    SvPlayer *p = &sv_run.player;

    for (int w = 0; w < W_COUNT; w++)
    {
        SvWeapon *owned = find_weapon(w);

        if (owned && owned->level < weapon_level_cap()) pool[count++] = (SvChoice){1, w};
        else if (!owned && p->weapon_count < weapon_slots() && weapon_offered(w)) pool[count++] = (SvChoice){0, w};
    }

    for (int i = 0; i < P_COUNT; i++)
    {
        int level = passive_level(i);

        if (level > 0 && level < sv_ajuste_inteiro(AJ_MAX_PASSIVA)) pool[count++] = (SvChoice){3, i};
        else if (level == 0 && sv_passive_has_room(p, i) && sv_ajuste_target(sv_ajuste_id_passiva(i, AJ_PS_CHANCE)) > 0.0f) pool[count++] = (SvChoice){2, i};
    }

    // Sorteia até 3 cartas sem repetir. A Lanterna pesa mais que as outras: no escuro ela faz falta
    sv_run.choice_count = 0;
    while (count > 0 && sv_run.choice_count < cards)
    {
        int total = 0, pick = count - 1;
        float roll;

        for (int i = 0; i < count; i++) total += choice_weight(&pool[i]);
        roll = sv_rand() * (float)total;
        for (int i = 0; i < count; i++)
        {
            roll -= (float)choice_weight(&pool[i]);
            if (roll < 0.0f)
            {
                pick = i;
                break;
            }
        }
        sv_run.choices[sv_run.choice_count++] = pool[pick];
        pool[pick] = pool[--count];
    }
    // Nível máximo (nada mais para subir): Marmita só com a vida abaixo de 50%, Banco de Horas e pontos de ranking.
    // Nenhuma dessas cartas deixa o jogador mais difícil de matar; sem a Marmita podem sobrar só duas cartas.
    if (sv_run.choice_count < cards && sv_marmita_card_available(p->hp, p->max_hp)) sv_run.choices[sv_run.choice_count++] = (SvChoice){4, 0};
    if (sv_run.choice_count < cards) sv_run.choices[sv_run.choice_count++] = (SvChoice){5, 0};
    if (sv_run.choice_count < cards) sv_run.choices[sv_run.choice_count++] = (SvChoice){6, 0};

    // Dupla: com o parceiro caído (esperando ou já fora), a carta Socorro entra na primeira posição.
    // Só aparece nesse caso; as outras duas continuam sorteadas
    if (sv_run.duo && sv_duo_player(1 - sv_run.chooser)->down)
    {
        for (int i = 2; i > 0; i--) sv_run.choices[i] = sv_run.choices[i - 1];
        sv_run.choices[0] = (SvChoice){7, 1 - sv_run.chooser};
        if (sv_run.choice_count < 3) sv_run.choice_count++;
    }

    // Passo 23: nas primeiras subidas de nível uma das cartas é de poder (o resto do sorteio fica como saiu)
    if (sv_start_guarantee_due(p->level_ups)) guarantee_power_card(p);
    p->level_ups++;
}

// -----------------------------------------------------------------------------
// O que cada escolha muda (mostrado na carta: atributo, de -> para)
// -----------------------------------------------------------------------------

typedef struct
{
    const char *label;
    float step;       // quanto cada nível soma
    int kind;         // 0 percentual, 1 inteiro, 2 com uma casa decimal, 3 percentual negativo
} PassiveDef;

static const PassiveDef passive_defs[P_COUNT] = {
    [P_CAFE] = {"Recarga", 3.0f, 3},
    [P_MANUAL] = {"Área dos poderes", 4.0f, 0},
    [P_COLINHA] = {"XP ganho", 5.0f, 0},
    [P_ERGONOMIA] = {"Velocidade", 3.0f, 0},
    [P_CRACHA] = {"Dano recebido a menos", 2.0f, 3},
    [P_SAUDE] = {"Vida máxima", 6.0f, 1},
    [P_NETWORK] = {"Alcance de coleta", 10.0f, 0},
    [P_HORAEXTRA] = {"Duração dos poderes", 5.0f, 0},
    [P_REGEN] = {"Vida por segundo", 0.2f, 2},
    [P_SORTE] = {"Chance de Banco de Horas", 1.0f, 0},
    [P_ESPINHOS] = {"Dano a quem encosta", 4.0f, 1},
    [P_FOCO] = {"Dano", 3.0f, 0},
    [P_LANTERNA] = {"Campo de visão", 7.5f, 0},
};

// Escreve um número com vírgula, sem zeros sobrando
static void format_number(char *out, size_t size, float value)
{
    char text[32];
    char *dot;

    if (fabsf(value - roundf(value)) < 0.05f) snprintf(text, sizeof(text), "%.0f", value);
    else if (fabsf(value * 10.0f - roundf(value * 10.0f)) < 0.05f) snprintf(text, sizeof(text), "%.1f", value);
    else snprintf(text, sizeof(text), "%.2f", value);
    dot = strchr(text, '.');
    if (dot) *dot = ',';
    snprintf(out, size, "%s", text);
}

static void format_passive_value(char *out, size_t size, int passive, int level)
{
    const PassiveDef *def = &passive_defs[passive];
    float value = def->step * (float)level * sv_ajuste_passiva(passive, AJ_PS_EFEITO);
    char number[32];

    format_number(number, sizeof(number), value);
    switch (def->kind)
    {
    case 0: snprintf(out, size, "+%s%%", number); break;
    case 3: snprintf(out, size, "-%s%%", number); break;
    case 2: snprintf(out, size, "+%s", number); break;
    default: snprintf(out, size, "+%s", number); break;
    }
}

// Valor efetivo de um atributo do poder, já com os bônus do jogador
static float weapon_effective(int weapon, int stat, int level)
{
    const WeaponInfo *info = &weapon_infos[weapon];
    SvPlayer *p = &sv_run.player;
    float value = sv_weapon_stat(weapon, stat, level);

    switch (stat)
    {
    case WSTAT_DAMAGE: return value * p->dmg_mult;
    case WSTAT_COOLDOWN: return weapon == W_VERA ? fmaxf(value * p->cooldown_mult, sv_vera_cooldown(0.0f) * (1.0f + p->move_recharge)) : value * p->cooldown_mult;
    case WSTAT_AREA: return info->area_scaled ? value * p->area_mult : value;
    case WSTAT_EXTRA:
        // A imunidade da Vera nunca passa da recarga dela (menos a janela vulnerável)
        if (weapon == W_VERA) return sv_vera_immunity(value, fmaxf(sv_weapon_stat(weapon, WSTAT_COOLDOWN, level) * p->cooldown_mult / (1.0f + p->move_recharge), sv_vera_cooldown(0.0f)));
        return info->extra_scaled ? value * p->area_mult : value;
    default: return value;
    }
}

static const char *weapon_stat_label(int weapon, int stat)
{
    const WeaponInfo *info = &weapon_infos[weapon];

    switch (stat)
    {
    case WSTAT_DAMAGE: return "Dano";
    case WSTAT_COOLDOWN: return info->cd_name;
    case WSTAT_COUNT: return info->n_name;
    case WSTAT_AREA: return info->area_name;
    default: return info->extra_name;
    }
}

int sv_choice_lines(const SvChoice *c, char lines[SV_CHOICE_LINES][96])
{
    int count = 0;
    char a[32], b[32];

    if (c->kind == 0 || c->kind == 1)
    {
        SvWeapon *owned = find_weapon(c->id);
        int to = c->kind == 0 ? 1 : (owned ? owned->level + 1 : 1);
        int from = to - 1;

        for (int stat = 0; stat < 5 && count < SV_CHOICE_LINES; stat++)
        {
            const char *label = weapon_stat_label(c->id, stat);
            float now, next;
            bool is_time;

            if (!label) continue;
            next = weapon_effective(c->id, stat, to);
            now = from >= 1 ? weapon_effective(c->id, stat, from) : next;
            is_time = stat == WSTAT_COOLDOWN || (stat == WSTAT_EXTRA && weapon_infos[c->id].extra_is_time);

            // O dano aparece com no máximo uma casa decimal
            if (stat == WSTAT_DAMAGE)
            {
                now = roundf(now * 10.0f) / 10.0f;
                next = roundf(next * 10.0f) / 10.0f;
            }

            // Alcances, raios e contagens aparecem arredondados
            if (stat == WSTAT_AREA || stat == WSTAT_COUNT || (stat == WSTAT_EXTRA && !is_time && weapon_infos[c->id].extra_scaled))
            {
                now = roundf(now);
                next = roundf(next);
            }

            // Grampeador: "Atravessa N" é a perfuração menos 1; sem atravessar nada, a linha nem aparece
            if (c->id == W_GRAMPEADOR && stat == WSTAT_EXTRA)
            {
                now -= 1.0f;
                next -= 1.0f;
                if (next < 0.5f) continue;
                if (from >= 1 && now < 0.5f)
                {
                    snprintf(lines[count++], 96, "Novo: atravessa %d inimigo%s", (int)(next + 0.5f), next > 1.5f ? "s" : "");
                    continue;
                }
            }

            if (from >= 1 && fabsf(now - next) < 0.001f) continue; // só o que muda

            format_number(a, sizeof(a), now);
            format_number(b, sizeof(b), next);
            if (from < 1) snprintf(lines[count++], 96, "%s: %s%s", label, b, is_time ? " s" : "");
            else snprintf(lines[count++], 96, "%.20s: %s%s -> %s%s", label, a, is_time ? " s" : "", b, is_time ? " s" : "");
        }
        // Colega de Plantão: nos níveis 3 e 6 cada um passa a acertar um inimigo a mais
        if (c->id == W_COLEGA && from >= 1 && sv_colega_targets(to) != sv_colega_targets(from) && count < SV_CHOICE_LINES)
            snprintf(lines[count++], 96, "Alvos por ataque: %d -> %d", sv_colega_targets(from), sv_colega_targets(to));
        return count;
    }

    if (c->kind == 2 || c->kind == 3)
    {
        int to = passive_level(c->id) + 1;
        char text_a[32], text_b[32];

        format_passive_value(text_b, sizeof(text_b), c->id, to);
        if (c->kind == 2) snprintf(lines[count++], 96, "%s: %s", passive_defs[c->id].label, text_b);
        else
        {
            format_passive_value(text_a, sizeof(text_a), c->id, to - 1);
            snprintf(lines[count++], 96, "%s: %s -> %s", passive_defs[c->id].label, text_a, text_b);
        }
        return count;
    }

    if (c->kind == 4)
    {
        SvPlayer *p = &sv_run.player;
        float after = fminf(p->max_hp, p->hp + sv_marmita_card_heal(p->max_hp));

        format_number(a, sizeof(a), ceilf(p->hp));
        format_number(b, sizeof(b), ceilf(after));
        snprintf(lines[count++], 96, "Vida: %s -> %s", a, b);
    }
    else if (c->kind == 7)
    {
        SvPlayer *partner = sv_duo_player(c->id);

        format_number(b, sizeof(b), ceilf(partner->max_hp * (sv_ajuste(AJ_DUPLA_VIDA) / 100.0f)));
        snprintf(lines[count++], 96, "Vida do J%d: 0 -> %s", c->id + 1, b);
        format_number(b, sizeof(b), SV_DUO_REVIVE_INVULNERABLE);
        snprintf(lines[count++], 96, "Invencível: %s s", b);
    }
    else if (c->kind == 5)
    {
        format_number(a, sizeof(a), (float)sv_run.coins);
        format_number(b, sizeof(b), (float)(sv_run.coins + sv_ajuste_inteiro(AJ_MOEDAS_CARTA)));
        snprintf(lines[count++], 96, "Banco de Horas: %s -> %s", a, b);
    }
    else
    {
        format_number(a, sizeof(a), (float)sv_run.bonus_points);
        format_number(b, sizeof(b), (float)(sv_run.bonus_points + sv_bonus_card_points(sv_act_cycle(sv_run.act_number))));
        snprintf(lines[count++], 96, "Pontos: %s -> %s", a, b);
    }
    return count;
}

const char *sv_choice_title(const SvChoice *c)
{
    switch (c->kind)
    {
    case 0: case 1: return weapon_names[c->id];
    case 2: case 3: return passive_names[c->id];
    case 4: return "Marmita";
    case 6: return "Pontos";
    case 7: return c->id == 0 ? "Socorro ao J1" : "Socorro ao J2";
    default: return "Banco de Horas";
    }
}

const char *sv_choice_text(const SvChoice *c)
{
    switch (c->kind)
    {
    case 0: case 1: return weapon_descriptions[c->id];
    case 2: case 3: return passive_descriptions[c->id];
    case 4: return "Recupera 20% da vida. Só aparece com menos da metade.";
    case 6: return "Soma pontos direto no ranking, mais a cada ciclo da Hora Extra.";
    case 7: return "Levanta o parceiro na hora, ao seu lado, mesmo que ele já esteja fora.";
    default: return "Ganha 15 de Banco de Horas.";
    }
}

SvSpriteId sv_choice_icon(const SvChoice *c)
{
    switch (c->kind)
    {
    case 0: case 1: return weapon_icons[c->id];
    case 2: case 3: return passive_icons[c->id];
    case 4: return SPR_it_marmita;
    case 6: return SPR_it_bau;
    case 7: return SPR_ps_saude;
    default: return SPR_it_moeda;
    }
}

// Nível que a escolha leva a arma ou o passivo (0 se não for um deles)
int sv_choice_level(const SvChoice *c)
{
    switch (c->kind)
    {
    case 0: case 2: return 1;
    case 1:
    {
        SvWeapon *w = find_weapon(c->id);
        return w ? w->level + 1 : 1;
    }
    case 3: return passive_level(c->id) + 1;
    default: return 0;
    }
}

// -----------------------------------------------------------------------------
// Ficha do funcionário
// -----------------------------------------------------------------------------

static const struct { const char *label; int group; } stat_defs[SV_STAT_COUNT] = {
    [SV_STAT_VIDA] = {"Vida", 0},
    [SV_STAT_REGEN] = {"Vida por segundo", 0},
    [SV_STAT_ARMADURA] = {"Dano a menos", 0},
    [SV_STAT_VELOCIDADE] = {"Velocidade", 0},
    [SV_STAT_DANO] = {"Dano", 1},
    [SV_STAT_RECARGA] = {"Recarga", 1},
    [SV_STAT_AREA] = {"Área", 1},
    [SV_STAT_DURACAO] = {"Duração", 1},
    [SV_STAT_CRITICO] = {"Crítico", 1},
    [SV_STAT_COLETA] = {"Alcance de coleta", 2},
    [SV_STAT_XP] = {"XP ganho", 2},
    [SV_STAT_SORTE] = {"Chance de Banco de Horas", 2},
    [SV_STAT_VISAO] = {"Campo de visão", 2},
};

// Linha da ficha de cada passivo. Os Espinhos não têm linha: acendem só o ícone dele.
static const int passive_stat[P_COUNT] = {
    [P_CAFE] = SV_STAT_RECARGA, [P_MANUAL] = SV_STAT_AREA, [P_COLINHA] = SV_STAT_XP,
    [P_ERGONOMIA] = SV_STAT_VELOCIDADE, [P_CRACHA] = SV_STAT_ARMADURA, [P_SAUDE] = SV_STAT_VIDA,
    [P_NETWORK] = SV_STAT_COLETA, [P_HORAEXTRA] = SV_STAT_DURACAO, [P_REGEN] = SV_STAT_REGEN,
    [P_SORTE] = SV_STAT_SORTE, [P_ESPINHOS] = -1, [P_FOCO] = SV_STAT_DANO, [P_LANTERNA] = SV_STAT_VISAO,
};

const char *sv_stat_group_name(int group)
{
    static const char *names[SV_STAT_GROUPS] = {"SOBREVIVÊNCIA", "ATAQUE", "COLETA"};
    return group >= 0 && group < SV_STAT_GROUPS ? names[group] : "";
}

int sv_stat_group(SvStat stat) { return stat_defs[stat].group; }
const char *sv_stat_label(SvStat stat) { return stat_defs[stat].label; }

// Multiplicador como variação sobre 100%: 1,06 vira "+6%", 0,88 vira "-12%"
static bool format_mult(char *out, size_t size, float mult)
{
    int percent = (int)lroundf((mult - 1.0f) * 100.0f);

    if (percent == 0) snprintf(out, size, "0%%");
    else snprintf(out, size, "%+d%%", percent);
    return percent != 0;
}

bool sv_stat_value(SvStat stat, char *out, size_t size)
{
    const SvPlayer *p = &sv_run.player;
    char number[32];

    switch (stat)
    {
    case SV_STAT_VIDA:
        snprintf(out, size, "%d / %d", (int)ceilf(p->hp > 0.0f ? p->hp : 0.0f), (int)ceilf(p->max_hp));
        return true;
    case SV_STAT_REGEN:
        format_number(number, sizeof(number), p->regen);
        snprintf(out, size, "%s/s", number);
        return p->regen > 0.0f;
    case SV_STAT_ARMADURA:
        snprintf(out, size, "%d%% menos dano", (int)lroundf(sv_damage_reduction(p->armor) * 100.0f));
        return p->armor > 0.0f;
    case SV_STAT_VELOCIDADE: return format_mult(out, size, p->speed_mult);
    case SV_STAT_DANO: return format_mult(out, size, p->dmg_mult);
    case SV_STAT_RECARGA: return format_mult(out, size, p->cooldown_mult);
    case SV_STAT_AREA: return format_mult(out, size, p->area_mult);
    case SV_STAT_DURACAO: return format_mult(out, size, p->duration_mult);
    case SV_STAT_CRITICO:
        snprintf(out, size, "%d%%", (int)lroundf(p->crit_chance * 100.0f));
        return p->crit_chance > 0.0f;
    case SV_STAT_COLETA:
        snprintf(out, size, "%d", (int)lroundf(p->magnet_range));
        return true;
    case SV_STAT_XP: return format_mult(out, size, p->xp_mult);
    case SV_STAT_SORTE:
        snprintf(out, size, "%d%%", sv_coin_drop_chance());
        return true;
    case SV_STAT_VISAO: return format_mult(out, size, p->vision_mult);
    default:
        snprintf(out, size, "-");
        return false;
    }
}

int sv_choice_stat(const SvChoice *c)
{
    if (c->kind == 2 || c->kind == 3) return passive_stat[c->id];
    if (c->kind == 4) return SV_STAT_VIDA;
    return -1;
}

bool sv_stat_preview(const SvChoice *c, SvStat stat, char *out, size_t size)
{
    SvPlayer saved;

    if (sv_choice_stat(c) != (int)stat) return false;

    // Aplica a carta numa cópia e recalcula com as mesmas contas do jogo; depois devolve o jogador como estava
    saved = sv_run.player;
    if (c->kind == 4)
    {
        sv_run.player.hp = fminf(sv_run.player.max_hp, sv_run.player.hp + sv_marmita_card_heal(sv_run.player.max_hp));
    }
    else
    {
        SvPlayer *p = &sv_run.player;
        int i;

        for (i = 0; i < p->passive_count && p->passives[i].id != c->id; i++) { }
        if (i < p->passive_count) p->passives[i].level++;
        else if (sv_passive_has_room(p, c->id)) p->passives[p->passive_count++] = (SvPassive){c->id, 1};
        recompute_stats();
    }
    sv_stat_value(stat, out, size);
    sv_run.player = saved;
    return true;
}

// Dupla: os dois sobem de nível juntos (a XP é dividida) e escolhem um de cada vez, primeiro o jogador 1
static void check_level_up_duo(void)
{
    for (int k = 0; k < SV_DUO_PLAYERS; k++)
    {
        SvPlayer *p = sv_duo_player(k);

        while (p->xp >= (float)p->xp_needed)
        {
            p->xp -= (float)p->xp_needed;
            p->level++;
            p->xp_needed = xp_needed(p->level);
            p->pending_levels++;
        }
    }

    if (sv_run.phase != SV_PLAYING) return;

    for (int k = 0; k < SV_DUO_PLAYERS; k++)
    {
        SvPlayer *p = sv_duo_player(k);

        // Quem caiu guarda o nível para escolher quando levantar
        if (p->pending_levels <= 0 || p->down) continue;
        sv_duo_use(k);
        sv_run.player.pending_levels--;
        sv_run.chooser = k;
        build_choices();
        sv_run.phase = SV_LEVELUP;
        sv_sfx(SND_subirNivel);
        return;
    }
}

void sv_game_choose(int index)
{
    SvPlayer *p = &sv_run.player;
    SvChoice c;

    if (sv_run.phase != SV_LEVELUP || index < 0 || index >= sv_run.choice_count) return;
    c = sv_run.choices[index];

    switch (c.kind)
    {
    case 0:
        p->stats.weapon_since[c.id] = sv_run.time;
        p->weapons[p->weapon_count++] = (SvWeapon){c.id, 1, 0.3f, 0.0f};
        break;
    case 1:
    {
        SvWeapon *w = find_weapon(c.id);

        if (w) w->level++;
        if (w && w->level == SV_WEAPON_MAX_LEVEL) sv_sfx(SND_evolucao);
        break;
    }
    case 2:
        p->passives[p->passive_count++] = (SvPassive){c.id, 1};
        break;
    case 3:
        for (int i = 0; i < p->passive_count; i++)
        {
            if (p->passives[i].id == c.id) p->passives[i].level++;
        }
        break;
    case 4:
        p->hp += sv_marmita_card_heal(p->max_hp);
        if (p->hp > p->max_hp) p->hp = p->max_hp;
        sv_sfx(SND_marmita);
        break;
    case 6:
        sv_run.bonus_points += sv_bonus_card_points(sv_act_cycle(sv_run.act_number));
        sv_sfx(SND_coletaMoeda);
        break;
    case 7:
    {
        // O parceiro volta ao lado de quem escolheu: se voltasse onde caiu, longe, a dupla seria
        // puxada de uma vez para o meio (veja keep_together em sv_duo.c)
        SvPlayer *partner = sv_duo_player(c.id);

        partner->pos = Vector2Add(p->pos, (Vector2){24.0f, 0.0f});
        sv_map_collide(&partner->pos, 7.0f, 10.0f);
        sv_duo_raise(c.id, sv_run.chooser);
        break;
    }
    default:
        sv_run.coins += sv_ajuste_inteiro(AJ_MOEDAS_CARTA);
        p->stats.coins += sv_ajuste_inteiro(AJ_MOEDAS_CARTA);   // Dupla: p é quem escolheu a carta
        sv_sfx(SND_coletaMoeda);
        break;
    }

    recompute_stats();
    sv_sfx(SND_confirma);
    sv_run.phase = SV_PLAYING;

    // Dupla: se o parceiro também subiu de nível, a vez de escolher passa para ele agora
    if (sv_run.duo) check_level_up_duo();
}

static void check_level_up(void)
{
    SvPlayer *p = &sv_run.player;

    if (sv_run.duo)
    {
        check_level_up_duo();
        return;
    }

    while (p->xp >= (float)p->xp_needed)
    {
        p->xp -= (float)p->xp_needed;
        p->level++;
        p->xp_needed = xp_needed(p->level);
        p->pending_levels++;
    }

    if (p->pending_levels > 0 && sv_run.phase == SV_PLAYING)
    {
        p->pending_levels--;
        build_choices();
        sv_run.phase = SV_LEVELUP;
        sv_sfx(SND_subirNivel);
    }
}

// -----------------------------------------------------------------------------
// Partida
// -----------------------------------------------------------------------------

// Monta o jogador em cena no ponto de partida, com o personagem pedido
static void setup_player(Vector2 pos, int character)
{
    SvPlayer *p = &sv_run.player;

    memset(p, 0, sizeof(*p));
    p->pos = pos;
    p->facing_vector = (Vector2){0.0f, 1.0f};
    p->direction = SOUTH;
    p->level = 1;
    p->xp_needed = xp_needed(1);

    // Personagem ainda bloqueado volta para o Estagiário
    p->character = sv_playable_character(character);
    p->start_weapon = sv_ajuste_inteiro(sv_ajuste_id_personagem(p->character, AJ_PE_PODER));   // Vale até o fim da partida
    p->weapons[0] = (SvWeapon){p->start_weapon, 1, 0.5f, 0.0f};
    p->weapon_count = 1;
    p->hp = 0.0f;
    p->max_hp = 0.0f;
    recompute_stats();
    p->hp = p->max_hp;
    p->heal_bucket = sv_heal_cap_per_second(p->max_hp) * SV_HEAL_BUCKET_SECONDS;   // Começa cheio: a primeira cura não espera
    p->revive_ready = sv_meta.upgrades[UPG_RECOMECO] > 0 || sv_ajuste_inteiro(sv_ajuste_id_personagem(p->character, AJ_PE_CTRLZ)) > 0 || sv_ajuste_inteiro(AJ_CTRLZ_TODOS) > 0;
    if (sv_ajuste_inteiro(AJ_NIVEL_INICIAL) > 1)
    {
        // Começa mais adiante: cada nível pulado vira uma escolha logo na abertura
        p->level = sv_ajuste_inteiro(AJ_NIVEL_INICIAL);
        p->pending_levels = p->level - 1;
        p->xp_needed = xp_needed(p->level);
    }
}

// Onde a partida começa: no meio da célula (coluna 3, linha 2) do mapa
#define SV_START_COL 3
#define SV_START_ROW 2

int sv_start_ambient(void)
{
    return area_ambient[area_grid[SV_START_ROW][SV_START_COL]];
}

void sv_game_start(unsigned seed)
{
    Vector2 start = {(SV_START_COL + 0.5f) * SV_CELL_W, (SV_START_ROW + 0.5f) * SV_CELL_H};

    sv_map_init();
    sv_nav_reset();
    memset(&sv_run, 0, sizeof(sv_run));
    sv_medicao_reset();
    finished_flag = false;
    sv_run.rng = seed ? seed : 2463534242u;
    sv_run.phase = SV_PLAYING;
    sv_run.next_enemy_id = 0;

    if (!sv_duo_mode)
    {
        setup_player(start, sv_meta.character);
    }
    else
    {
        // Dupla: o jogador 2 é montado primeiro e guardado; o jogador 1 fica em cena
        sv_run.duo = true;
        sv_run.active = 1;
        setup_player((Vector2){start.x + SV_DUO_START_GAP / 2.0f, start.y}, sv_meta.character2);
        sv_run.seats[1].player = sv_run.player;
        sv_run.active = 0;
        setup_player((Vector2){start.x - SV_DUO_START_GAP / 2.0f, start.y}, sv_meta.character);
    }

    sv_run.act = 0;
    sv_run.act_number = 0;
    sv_run.act_start = 0.0f;
    sv_run.boss_pending = true;
    act_spawns_reset();
    sv_banner("ATO I", 3.0f);
    sv_music_play(MUS_ATO1);
}

static void update_music_and_ambient(void)
{
    Vector2 at = sv_duo_focus();
    int col = (int)(at.x / SV_CELL_W);
    int row = (int)(at.y / SV_CELL_H);

    if (col < 0) col = 0;
    if (col >= SV_COLS) col = SV_COLS - 1;
    if (row < 0) row = 0;
    if (row >= SV_ROWS) row = SV_ROWS - 1;

    sv_run.area = area_grid[row][col];
    sv_ambient_play(area_ambient[sv_run.area]);

    if (sv_run.endless) sv_music_play(MUS_HORAEXTRA);
    else if (sv_run.boss.active)
    {
        static const SvMusic boss_tracks[BOSS_COUNT] = {MUS_IMPRESSORA, MUS_MODELO, MUS_DIEGO, MUS_RENE, MUS_IARA};
        SvMusic track = boss_tracks[sv_run.boss.id];

        if (sv_run.boss.id == BOSS_IARA && sv_run.boss.hp < sv_run.boss.max_hp * 0.3f) track = MUS_HORAEXTRA;
        sv_music_play(track);
    }
    else
    {
        sv_music_play((SvMusic)(MUS_ATO1 + sv_run.act));
    }
}

// Ajustes remotos: a vida máxima acompanha o ajuste aos poucos (ele caminha em ~20 s), mantendo a proporção da vida atual
static void follow_hp_adjust(void)
{
    float wanted = sv_ajuste(AJ_JOGADOR_VIDA);

    for (int k = 0; k < sv_duo_count(); k++)
    {
        SvPlayer *p = sv_duo_player(k);
        float applied = p->hp_adj > 0.0f ? p->hp_adj : 1.0f;

        if (fabsf(wanted - applied) < 0.00001f) continue;
        if (p->max_hp > 0.0f)
        {
            float ratio = p->hp / p->max_hp;

            p->max_hp = p->max_hp / applied * wanted;
            if (p->hp > 0.0f) p->hp = ratio * p->max_hp;
        }
        p->hp_adj = wanted;
    }
}

// Os atributos do personagem e das passivas também acompanham os ajustes, com a vida atual na mesma proporção
static void follow_stats_adjust(void)
{
    int active = sv_run.active;

    for (int k = 0; k < sv_duo_count(); k++)
    {
        float ratio;

        if (sv_duo_player(k)->adj_signature == sv_ajustes_assinatura(sv_duo_player(k)->character)) continue;
        if (sv_run.duo) sv_duo_use(k);
        ratio = sv_run.player.max_hp > 0.0f ? sv_run.player.hp / sv_run.player.max_hp : 1.0f;
        recompute_stats();
        sv_run.player.hp = ratio * sv_run.player.max_hp;
    }
    if (sv_run.duo) sv_duo_use(active);
}

static void update_player(float dt, Vector2 move)
{
    SvPlayer *p = &sv_run.player;
    float length = Vector2Length(move);
    float speed = SV_PLAYER_BASE_SPEED * p->speed_mult * sv_ajuste(AJ_JOGADOR_VELOCIDADE);

    if (p->invert > 0.0f) move = Vector2Negate(move);
    if (length > 1.0f) move = Vector2Scale(move, 1.0f / length);
    if (p->slow > 0.0f) speed *= 0.5f;
    if (p->root > 0.0f) speed = 0.0f;

    p->slow = p->slow > dt ? p->slow - dt : 0.0f;
    p->root = p->root > dt ? p->root - dt : 0.0f;
    p->invert = p->invert > dt ? p->invert - dt : 0.0f;
    if (p->invulnerable > 0.0f) p->invulnerable -= dt;
    if (p->negate_flash > 0.0f) p->negate_flash -= dt;
    if (p->pure_flash > 0.0f) p->pure_flash -= dt;
    if (p->pure_timer > 0.0f) p->pure_timer -= dt;
    if (p->feedback_flash > 0.0f) p->feedback_flash -= dt;
    if (p->feedback_timer > 0.0f) p->feedback_timer -= dt;
    p->heal_bucket = sv_heal_bucket_refill(p->heal_bucket, p->max_hp, dt);
    if (p->regen + sv_ajuste(AJ_JOGADOR_REGEN) > 0.0f && p->hp < p->max_hp) heal_continuous(p, (p->regen + sv_ajuste(AJ_JOGADOR_REGEN)) * dt);
    if (p->hurt_flash > 0.0f) p->hurt_flash -= dt;

    p->moving = length > 0.05f && p->root <= 0.0f;

    if (length > 0.05f)
    {
        Vector2 unit = Vector2Normalize(move);

        p->pos = Vector2Add(p->pos, Vector2Scale(move, speed * dt));
        p->facing_vector = unit;
        p->direction = direction_index(unit);
        p->walk_time += dt;
        p->step_timer -= dt;
        if (p->step_timer <= 0.0f)
        {
            sv_sfx(SND_passo);
            p->step_timer = 0.34f;
        }
    }
    else
    {
        p->walk_time = 0.0f;
    }

    p->pos = clamp_to_world(p->pos, 18.0f);
    sv_map_collide(&p->pos, 7.0f, 10.0f);

    // Rastro dos últimos passos (o Modelo Enviesado o usa)
    sv_run.trail_timer -= dt;
    if (sv_run.trail_timer <= 0.0f)
    {
        sv_run.trail_timer = 0.25f;
        memmove(&sv_run.trail[1], &sv_run.trail[0], sizeof(Vector2) * (SV_TRAIL - 1));
        sv_run.trail[0] = p->pos;
    }
}

static void update_fx(float dt)
{
    for (int i = 0; i < SV_MAX_FX; i++)
    {
        SvFx *fx = &sv_run.fx[i];

        if (!fx->alive) continue;
        fx->t += dt;
        if (fx->t >= fx->life) fx->alive = false;
    }
    for (int i = 0; i < SV_MAX_DAMAGE_TEXT; i++)
    {
        SvDamageText *d = &sv_run.damage_text[i];

        if (!d->alive) continue;
        d->t += dt;
        if (d->t >= SV_DAMAGE_TEXT_LIFE) d->alive = false;
    }
}

// Ctrl+Z: o jogador em cena volta com metade da vida e empurra todo mundo para longe. Falso se não tinha.
static bool use_ctrl_z(void)
{
    SvPlayer *p = &sv_run.player;

    if (p->revive_ready)
    {
        // Ctrl+Z: volta com metade da vida e empurra todo mundo para longe
        p->revive_ready = false;
        p->hp = p->max_hp * (sv_ajuste(AJ_CTRLZ_VIDA) / 100.0f);
        p->invulnerable = 2.5f;
        for (int i = 0; i < SV_MAX_ENEMIES; i++)
        {
            SvEnemy *e = &sv_run.enemies[i];

            if (e->alive && Vector2Distance(e->pos, p->pos) < 320.0f && e->type != EN_AUDITOR) kill_enemy(e);
        }
        sv_boss_clear_hazards();
        sv_spawn_fx(FX_EXPLOSION, p->pos, 0.5f, 3.0f);
        sv_sfx(SND_evolucao);
        sv_banner("CTRL+Z", 2.0f);
        return true;
    }
    return false;
}

static void finish_dead(void)
{
    sv_run.phase = SV_DEAD;
    sv_sfx(SND_morte);
    sv_music_play(MUS_GAMEOVER);
}

static void check_death(void)
{
    if (sv_run.duo)
    {
        // Dupla: quem fica sem vida usa o Ctrl+Z ou cai; a partida acaba quando os dois caem
        for (int k = 0; k < SV_DUO_PLAYERS; k++)
        {
            SvPlayer *p = sv_duo_player(k);

            if (p->down || p->hp > 0.0f) continue;
            sv_duo_use(k);
            if (!use_ctrl_z()) sv_duo_fall(k);
        }
        if (sv_duo_all_down()) finish_dead();
        return;
    }

    if (sv_run.player.hp > 0.0f) return;
    if (use_ctrl_z()) return;
    finish_dead();
}

void sv_game_update(float dt, Vector2 move)
{
    sv_game_update_duo(dt, move, (Vector2){0.0f, 0.0f});
}

void sv_game_update_duo(float dt, Vector2 move, Vector2 move2)
{
    int budget;

    if (sv_run.phase != SV_PLAYING) return;
    if (dt > SV_STEP_MAX) dt = SV_STEP_MAX;

    sv_run.time += dt;
    follow_hp_adjust();
    follow_stats_adjust();
    if (sv_run.act_number >= SV_OVERTIME_FIRST_ACT) sv_run.extra_time += dt;   // Segundo vivo da Hora Extra vale mais
    if (sv_run.eco_cooldown > 0.0f) sv_run.eco_cooldown -= dt;
    banner_update(dt);
    if (sv_run.shake > 0.0f) sv_run.shake -= dt;

    // Chefe do ato: surge depois de 2:30 de ondas no ato I e 2:00 nos outros. O ato seguinte só começa quando ele morre (sv_act_advance)
    if (sv_run.boss_pending && !sv_run.boss.active && sv_act_elapsed() >= sv_act_seconds(sv_run.act_number))
    {
        sv_run.boss_pending = false;
        sv_boss_spawn(sv_act_boss(sv_run.act_number));
        if (sv_run.duo)
        {
            sv_run.boss.max_hp *= sv_ajuste(AJ_DUPLA_CHEFE_VIDA);
            sv_run.boss.hp = sv_run.boss.max_hp;
        }
    }

    if (!sv_run.duo) update_player(dt, move);
    else
    {
        // Dupla: cada um anda com o seu controle; quem caiu fica parado no chão
        for (int k = 0; k < SV_DUO_PLAYERS; k++)
        {
            if (!sv_duo_standing(k)) continue;
            sv_duo_use(k);
            update_player(dt, k == 0 ? move : move2);
        }
        sv_duo_update(dt);
    }

    // Calmaria antes da IARA (passo 22): nos últimos 30 s do ato V não nasce inimigo novo, só os eventos do ato; um aviso marca o começo
    if (sv_calm_before_iara(sv_run.act_number, sv_act_elapsed()))
    {
        if (!sv_run.calm_warned)
        {
            sv_run.calm_warned = true;
            sv_banner("A IARA ESTÁ CHEGANDO", 3.0f);
        }
        sv_run.spawn_accumulator = 0.0f;   // O que ficou guardado não sai de uma vez quando a calmaria acaba
    }

    // Nascimentos
    sv_run.spawn_accumulator += sv_spawn_rate(sv_run.act_number, sv_act_elapsed()) * dt * (sv_run.boss.active ? sv_ajuste(AJ_ONDA_CHEFE) : 1.0f) * event_flux() * (sv_calm_before_iara(sv_run.act_number, sv_act_elapsed()) ? 0.0f : 1.0f) * (sv_run.cheats[CHEAT_NO_SPAWN] ? 0.0f : 1.0f) * (sv_run.duo ? sv_ajuste(AJ_DUPLA_INIMIGOS) : 1.0f) * sv_ajuste(AJ_INIMIGO_QUANTIDADE) * sv_ajuste(AJ_ONDA_RITMO) * mix_amount();
    budget = sv_act_cycle(sv_run.act_number) > 1 ? 12 : 6;
    while (sv_run.spawn_accumulator >= 1.0f && budget-- > 0 && sv_run.enemy_count < enemy_limit())
    {
        sv_run.spawn_accumulator -= (float)spawn_event();
    }
    if (sv_run.spawn_accumulator > 8.0f) sv_run.spawn_accumulator = 8.0f;
    refill_start_enemies(dt);
    update_events(dt);
    update_specials(dt);

    if (!sv_run.duo) update_weapons(dt);
    else
    {
        for (int k = 0; k < SV_DUO_PLAYERS; k++)
        {
            if (!sv_duo_standing(k)) continue;
            sv_duo_use(k);
            update_weapons(dt);
        }
    }
    update_shots(dt);
    update_zones(dt);
    damage_source = -1;   // Daqui em diante, o dano não vem de um poder
    nav_prepare(dt);
    update_enemies(dt);

    // Dupla: o chefe mira em quem está de pé e mais perto dele
    if (sv_run.duo && sv_run.boss.active)
    {
        int target = sv_duo_nearest(sv_run.boss.pos);

        if (target >= 0) sv_duo_use(target);
    }
    sv_boss_update(dt);
    sv_hazards_update(dt);
    update_gems(dt);
    update_fx(dt);
    update_music_and_ambient();

    check_level_up();
    check_death();

    // Dupla: fora da escolha de nível, quem fica em cena entre um quadro e outro é o jogador 1
    if (sv_run.duo && sv_run.phase != SV_LEVELUP) sv_duo_use(0);
}

int sv_game_finish(void)
{
    int earned;

    if (finished_flag) return 0;
    finished_flag = true;
    sv_duo_use(0);
    if (sv_run.cheated) return 0;   // Partida com trapaça não conta para o progresso do save

    // Moedas do chão e dos atos concluídos (já somadas em sv_run.coins quando cada chefe caiu) e a vitória; o tempo não rende mais moeda
    earned = sv_run.coins + (sv_run_won() ? sv_ajuste_inteiro(AJ_MOEDAS_VITORIA) : 0);
    if (sv_run.player.coin_mult > 0.0f) earned = (int)((float)earned * sv_run.player.coin_mult + 0.5f);
    if (sv_ajuste(AJ_MOEDAS_TOTAL) != 1.0f) earned = (int)((float)earned * sv_ajuste(AJ_MOEDAS_TOTAL) + 0.5f);
    sv_meta.coins += earned;
    sv_meta.runs++;
    sv_meta.kills += sv_run.kills;
    if (sv_run_won()) sv_meta.wins++;
    if ((int)sv_run.time > sv_meta.best_seconds) sv_meta.best_seconds = (int)sv_run.time;
    sv_meta.best_level = max_int(sv_meta.best_level, run_level());
    sv_meta.run_kills = max_int(sv_meta.run_kills, sv_run.kills);
    sv_meta.run_bosses = max_int(sv_meta.run_bosses, sv_run.bosses_defeated);
    sv_meta.best_act = max_int(sv_meta.best_act, run_act_reached());
    sv_meta_save(sv_meta_path());

    return earned;
}

// -----------------------------------------------------------------------------
// Modo debug: trapaças
// -----------------------------------------------------------------------------

bool sv_debug_mode = false;

int sv_playable_character(int character)
{
    if (character < 0 || character >= CH_COUNT) return CH_ESTAGIARIO;
    if (sv_debug_mode || sv_character_unlocked(character, sv_progress_saved())) return character;
    return CH_ESTAGIARIO;
}

bool sv_cheat_active(int cheat)
{
    return cheat >= 0 && cheat < CHEAT_COUNT && sv_run.cheats[cheat];
}

void sv_cheat_toggle(int cheat)
{
    if (cheat < 0 || cheat >= CHEAT_COUNT) return;
    sv_run.cheats[cheat] = !sv_run.cheats[cheat];
    if (sv_run.cheats[cheat]) sv_run.cheated = true;
}

void sv_cheat_clear_toggles(void)
{
    for (int i = 0; i < CHEAT_COUNT; i++) sv_run.cheats[i] = false;
}

int sv_cheat_weapon_level(int weapon)
{
    SvWeapon *owned = find_weapon(weapon);

    return owned ? owned->level : 0;
}

int sv_cheat_passive_level(int passive)
{
    return passive_level(passive);
}

// Na dupla, as trapaças de jogador valem para os dois: cada um entra em cena, recebe e o ativo
// volta no fim. No solo sv_duo_count() é 1 e sv_duo_use() não faz nada.
static bool set_weapon_on_active(int weapon, int level)
{
    SvPlayer *p = &sv_run.player;
    SvWeapon *owned = find_weapon(weapon);

    if (weapon < 0 || weapon >= W_COUNT) return false;
    if (level > SV_WEAPON_MAX_LEVEL) level = SV_WEAPON_MAX_LEVEL;

    if (level <= 0)
    {
        if (!owned) return false;
        sv_run.cheated = true;
        memmove(owned, owned + 1, sizeof(SvWeapon) * (size_t)(p->weapon_count - 1 - (int)(owned - p->weapons)));
        p->weapon_count--;
    }
    else if (owned)
    {
        sv_run.cheated = true;
        owned->level = level;
    }
    else
    {
        if (p->weapon_count >= SV_MAX_WEAPONS) return false;
        sv_run.cheated = true;
        p->stats.weapon_since[weapon] = sv_run.time;
        p->weapons[p->weapon_count++] = (SvWeapon){weapon, level, 0.3f, 0.0f};
    }

    recompute_stats();
    return true;
}

bool sv_cheat_set_weapon(int weapon, int level)
{
    int active = sv_run.active;
    bool changed = false;

    for (int i = 0; i < sv_duo_count(); i++)
    {
        sv_duo_use(i);
        if (set_weapon_on_active(weapon, level)) changed = true;
    }
    sv_duo_use(active);
    return changed;
}

static bool set_passive_on_active(int passive, int level)
{
    SvPlayer *p = &sv_run.player;
    SvPassive *owned = NULL;

    if (passive < 0 || passive >= P_COUNT) return false;
    if (level > SV_PASSIVE_MAX_LEVEL) level = SV_PASSIVE_MAX_LEVEL;
    for (int i = 0; i < p->passive_count; i++)
    {
        if (p->passives[i].id == passive) owned = &p->passives[i];
    }

    if (level <= 0)
    {
        if (!owned) return false;
        sv_run.cheated = true;
        memmove(owned, owned + 1, sizeof(SvPassive) * (size_t)(p->passive_count - 1 - (int)(owned - p->passives)));
        p->passive_count--;
    }
    else if (owned)
    {
        sv_run.cheated = true;
        owned->level = level;
    }
    else
    {
        if (!sv_passive_has_room(p, passive)) return false;
        sv_run.cheated = true;
        p->passives[p->passive_count++] = (SvPassive){passive, level};
    }

    recompute_stats();
    return true;
}

bool sv_cheat_set_passive(int passive, int level)
{
    int active = sv_run.active;
    bool changed = false;

    for (int i = 0; i < sv_duo_count(); i++)
    {
        sv_duo_use(i);
        if (set_passive_on_active(passive, level)) changed = true;
    }
    sv_duo_use(active);
    return changed;
}

// Bancada: os poderes e passivas das builds, em ordem. A build de N poderes usa os N primeiros (o poder inicial
// do personagem sempre é um deles; se ele também está na lista, a lista pula esse). Mexa aqui e em sv_rules.c.
// O Elástico (passo 24) entra no fim da lista: as builds de até 5 poderes não mudam, e a lista o tem se alguma build crescer.
static const int bancada_weapon_list[] = {W_GRAMPEADOR, W_CANECA, W_POSTITS, W_NAOPERTURBE, W_DEPLOY, W_NOTA, W_MODUS, W_TABELA, W_ELASTICO};
static const int bancada_passive_list[] = {P_CAFE, P_FOCO, P_SAUDE, P_CRACHA, P_ERGONOMIA, P_MANUAL};

// Troca tudo o que o jogador em cena tem pela build e o leva ao nível que ela representa
static void apply_bancada_build(int build)
{
    SvPlayer *p = &sv_run.player;
    const SvBancadaBuild *b = sv_bancada_build(build);
    int start = sv_character(p->character)->start_weapon;
    int count = (int)(sizeof(bancada_weapon_list) / sizeof(bancada_weapon_list[0]));

    memset(p->weapons, 0, sizeof(p->weapons));
    memset(p->passives, 0, sizeof(p->passives));
    p->weapons[0] = (SvWeapon){start, b->level, 0.3f, 0.0f};
    p->weapon_count = 1;
    for (int i = 0; i < count && p->weapon_count < b->weapons && p->weapon_count < SV_MAX_WEAPONS; i++)
    {
        if (bancada_weapon_list[i] == start) continue;
        p->weapons[p->weapon_count++] = (SvWeapon){bancada_weapon_list[i], b->level, 0.3f, 0.0f};
    }
    p->passive_count = 0;
    for (int i = 0; i < b->passives && i < (int)(sizeof(bancada_passive_list) / sizeof(bancada_passive_list[0])) && sv_passive_has_room(p, bancada_passive_list[i]); i++)
    {
        p->passives[p->passive_count++] = (SvPassive){bancada_passive_list[i], b->level};
    }

    p->level = sv_bancada_player_level(build);
    p->xp = 0.0f;
    p->xp_needed = xp_needed(p->level);
    p->pending_levels = 0;
    recompute_stats();
    p->hp = p->max_hp;
    p->down = false;
    p->revive = 0.0f;
    p->invulnerable = 1.0f;
}

void sv_cheat_bancada(int act, int build)
{
    int active = sv_run.active;

    if (act < 0) act = 0;
    if (act >= SV_ACT_COUNT) act = SV_ACT_COUNT - 1;
    if (build < 0 || build >= SV_BANCADA_BUILDS) build = 0;

    sv_run.cheated = true;
    sv_run.bancada = true;
    sv_run.bancada_act = act;
    sv_run.bancada_build = build;

    sv_cheat_clear_enemies();
    sv_cheat_clear_hazards();
    memset(&sv_run.boss, 0, sizeof(sv_run.boss));
    for (int i = 0; i < SV_MAX_SHOTS; i++) sv_run.shots[i].alive = false;
    for (int i = 0; i < SV_MAX_ZONES; i++) sv_run.zones[i].alive = false;

    for (int i = 0; i < sv_duo_count(); i++)
    {
        sv_duo_use(i);
        apply_bancada_build(build);
    }
    sv_duo_use(active);

    // A bancada começa no início do ato: os chefes dos atos anteriores já caíram e o do ato surge depois das ondas do ato
    sv_run.time = sv_act_nominal_start(act);
    sv_run.act_number = act;
    sv_run.act = sv_act_slot(act);
    sv_run.act_start = sv_run.time;
    sv_run.boss_pending = true;
    sv_run.bosses_defeated = act;
    sv_run.spawn_accumulator = 0.0f;
    sv_run.eco_cooldown = 0.0f;
    act_spawns_reset();
}

void sv_cheat_spawn_boss(int boss)
{
    if (boss < 0 || boss >= BOSS_COUNT) return;
    sv_run.cheated = true;
    sv_boss_clear_hazards();
    sv_run.boss_pending = false;
    sv_boss_spawn(boss);
}

void sv_cheat_kill_boss(void)
{
    if (!sv_run.boss.active) return;
    sv_run.cheated = true;
    sv_run.boss.invulnerable = 0.0f;
    sv_run.boss.shields = 0;   // O cheat também derruba os escudos do Renê (sem eles não há piso de vida)
    sv_run.boss.window_cap = 0.0f;   // e o teto de 20% da janela da IARA (o cheat mata de uma vez)
    sv_damage_boss(sv_run.boss.max_hp * 8.0f);   // Folga para a resistência (25% no pior caso)
}

int sv_cheat_boss_rage(void)
{
    SvBoss *b = &sv_run.boss;

    if (!b->active) return 0;
    if (b->rage) return 2;
    sv_run.cheated = true;
    // Adianta o relógio da luta em vez de ligar a fúria direto: ela entra pelo caminho normal (enter_rage)
    if (b->fight < sv_boss_rage_seconds()) b->fight = sv_boss_rage_seconds();
    return 1;
}

void sv_cheat_spawn_enemies(int type, int count)
{
    if (type < 0 || type >= EN_COUNT) return;
    sv_run.cheated = true;
    for (int i = 0; i < count; i++)
    {
        float angle = sv_rand() * 2.0f * PI;
        float distance = sv_rand_range(190.0f, 330.0f);

        sv_spawn_enemy_at(type, Vector2Add(sv_run.player.pos, (Vector2){cosf(angle) * distance, sinf(angle) * distance}), false);
    }
}

void sv_cheat_level_up(void)
{
    sv_run.cheated = true;
    for (int i = 0; i < sv_duo_count(); i++)
    {
        SvPlayer *p = sv_duo_player(i);

        p->xp = (float)p->xp_needed;
    }
}

// Na dupla, curar também levanta quem caiu
void sv_cheat_heal(void)
{
    sv_run.cheated = true;
    for (int i = 0; i < sv_duo_count(); i++)
    {
        SvPlayer *p = sv_duo_player(i);

        p->down = false;
        p->out = false;
        p->revive = 0.0f;
        p->hp = p->max_hp;
    }
}

void sv_cheat_revive(void)
{
    sv_run.cheated = true;
    for (int i = 0; i < sv_duo_count(); i++) sv_duo_player(i)->revive_ready = true;
}

void sv_cheat_jump_time(float seconds)
{
    if (seconds <= 0.0f) return;
    sv_run.cheated = true;
    sv_run.time += seconds;
}

void sv_cheat_jump_to_boss(float lead_seconds)
{
    float target = sv_act_seconds(sv_run.act_number) - lead_seconds;

    if (!sv_run.boss_pending || sv_act_elapsed() >= target) return;
    sv_cheat_jump_time((target - sv_act_elapsed()) / act_pace());
}

void sv_cheat_clear_enemies(void)
{
    sv_run.cheated = true;
    for (int i = 0; i < SV_MAX_ENEMIES; i++)
    {
        if (!sv_run.enemies[i].alive) continue;
        sv_run.enemies[i].alive = false;
        sv_run.enemy_count--;
    }
}

void sv_cheat_clear_hazards(void)
{
    sv_run.cheated = true;
    sv_boss_clear_hazards();
}

const char *sv_enemy_name(int type)
{
    static const char *names[EN_COUNT] = {"Chamado", "Notificação", "Esvaziado", "Dado Enviesado", "Alucinação", "Auto-Resposta",
                                          "Crachá Fantasma", "Afogado", "Auditor", "Eco da Iara", "Auto-Resposta menor"};

    return (type >= 0 && type < EN_COUNT) ? names[type] : "?";
}

float sv_enemy_radius(int type)
{
    return (type >= 0 && type < EN_COUNT) ? enemy_stats[type].radius : 10.0f;
}
