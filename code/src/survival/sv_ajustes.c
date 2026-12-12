#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "sv_ajustes.h"
#include "cloud_json.h"

typedef struct
{
    const char *key;
    const char *label;
    float def, min, max, step;
} AjusteInfo;

// Tabela do contrato do modo admin: o mesmo que o servidor limita em iara_salvar_ajustes
static const AjusteInfo fixed[AJ_INIMIGO_PRIMEIRO] = {
    [AJ_INIMIGO_VIDA]       = {"inimigo_vida",       "Vida dos inimigos",       1.0f, 0.25f, 3.0f, 0.05f},
    [AJ_INIMIGO_DANO]       = {"inimigo_dano",       "Dano dos inimigos",       1.0f, 0.25f, 3.0f, 0.05f},
    [AJ_INIMIGO_QUANTIDADE] = {"inimigo_quantidade", "Quantidade de inimigos",  1.0f, 0.25f, 3.0f, 0.05f},
    [AJ_INIMIGO_VELOCIDADE] = {"inimigo_velocidade", "Velocidade dos inimigos", 1.0f, 0.5f,  2.0f, 0.05f},
    [AJ_JOGADOR_DANO]       = {"jogador_dano",       "Dano do jogador",         1.0f, 0.25f, 3.0f, 0.05f},
    [AJ_JOGADOR_VELOCIDADE] = {"jogador_velocidade", "Velocidade do jogador",   1.0f, 0.5f,  2.0f, 0.05f},
    [AJ_JOGADOR_VIDA]       = {"jogador_vida",       "Vida do jogador",         1.0f, 0.5f,  3.0f, 0.05f},
    [AJ_XP]                 = {"xp",                 "XP ganha",                1.0f, 0.25f, 3.0f, 0.05f},
    [AJ_CHANCE_CURA]        = {"chance_cura",        "Chance de Marmita",       1.0f, 0.0f,  5.0f, 0.05f},
    [AJ_CHANCE_MOEDA]       = {"chance_moeda",       "Chance de moeda",         1.0f, 0.0f,  5.0f, 0.05f},
    [AJ_CHEFE_VIDA]         = {"chefe_vida",         "Vida dos chefes",         1.0f, 0.25f, 3.0f, 0.05f},
    [AJ_JANELA_DANO]        = {"janela_dano",        "Dano na janela",          1.0f, 0.5f,  3.0f, 0.05f},
    [AJ_JANELA_SEGUNDOS]    = {"janela_segundos",    "Duração da janela (s)",   5.0f, 2.0f,  15.0f, 1.0f},
    [AJ_JANELA_RECARGA]     = {"janela_recarga",     "Recarga da janela (s)",   20.0f, 0.0f, 60.0f, 1.0f},

    [AJ_MAX_TOTAL]          = {"max_total",          "Máximo na tela",          660.0f, 10.0f, 660.0f, 10.0f},
    [AJ_MAX_ATO1]           = {"max_ato1",           "Máximo no ato I",         60.0f,  5.0f,  640.0f, 5.0f},
    [AJ_MAX_ATO2]           = {"max_ato2",           "Máximo no ato II",        130.0f, 5.0f,  640.0f, 5.0f},
    [AJ_MAX_ATO3]           = {"max_ato3",           "Máximo no ato III",       140.0f, 5.0f,  640.0f, 5.0f},
    [AJ_MAX_ATO4]           = {"max_ato4",           "Máximo no ato IV",        150.0f, 5.0f,  640.0f, 5.0f},
    [AJ_MAX_ATO5]           = {"max_ato5",           "Máximo no ato V",         160.0f, 5.0f,  640.0f, 5.0f},
    [AJ_DURACAO_ATO1]       = {"duracao_ato1",       "Duração do ato I (s)",    150.0f, 30.0f, 600.0f, 5.0f},
    [AJ_DURACAO_ATO2]       = {"duracao_ato2",       "Duração do ato II (s)",   120.0f, 30.0f, 600.0f, 5.0f},
    [AJ_DURACAO_ATO3]       = {"duracao_ato3",       "Duração do ato III (s)",  120.0f, 30.0f, 600.0f, 5.0f},
    [AJ_DURACAO_ATO4]       = {"duracao_ato4",       "Duração do ato IV (s)",   120.0f, 30.0f, 600.0f, 5.0f},
    [AJ_DURACAO_ATO5]       = {"duracao_ato5",       "Duração do ato V (s)",    120.0f, 30.0f, 600.0f, 5.0f},
    [AJ_ONDA_RITMO]         = {"onda_ritmo",         "Ritmo de nascimento",     1.0f, 0.25f, 3.0f, 0.05f},
    [AJ_ONDA_CHEFE]         = {"onda_chefe",         "Nascimentos no chefe",    0.25f, 0.0f, 2.0f, 0.05f},
    [AJ_EXTRA_FORCA]        = {"extra_forca",        "Força por ciclo",         0.5f, 0.0f,  2.0f, 0.05f},
    [AJ_EVENTO_PRIMEIRO + 0] = {"evento_caixa",        "Caixa de entrada cheia", 1.0f, 0.0f, 1.0f, 1.0f},
    [AJ_EVENTO_PRIMEIRO + 1] = {"evento_parede",       "Parede de Dados",        1.0f, 0.0f, 1.0f, 1.0f},
    [AJ_EVENTO_PRIMEIRO + 2] = {"evento_alucinacoes",  "Bando de Alucinações",   1.0f, 0.0f, 1.0f, 1.0f},
    [AJ_EVENTO_PRIMEIRO + 3] = {"evento_crachas",      "Invasão de Crachás",     1.0f, 0.0f, 1.0f, 1.0f},
    [AJ_EVENTO_PRIMEIRO + 4] = {"evento_resposta",     "Resposta em massa",      1.0f, 0.0f, 1.0f, 1.0f},
    [AJ_EVENTO_PRIMEIRO + 5] = {"evento_mare",         "Maré",                   1.0f, 0.0f, 1.0f, 1.0f},
    [AJ_EVENTO_PRIMEIRO + 6] = {"evento_tabela",       "Tabela-Verdade",         1.0f, 0.0f, 1.0f, 1.0f},
    [AJ_JOGADOR_REGEN]      = {"jogador_regen",      "Vida por segundo",        0.0f, 0.0f,  5.0f, 0.1f},
    [AJ_JOGADOR_COLETA]     = {"jogador_coleta",     "Alcance de coleta",       1.0f, 0.5f,  5.0f, 0.05f},
    [AJ_MARMITA_CURA]       = {"marmita_cura",       "Cura da Marmita",         1.0f, 0.25f, 4.0f, 0.05f},
    [AJ_MOEDAS_CHEFE]       = {"moedas_chefe",       "Moedas por chefe",        1.0f, 0.0f,  5.0f, 0.05f},
    [AJ_RENE_TROCA]         = {"rene_troca",         "Renê: troca das cores (s)", 10.0f, 3.0f, 60.0f, 1.0f},
    [AJ_IARA_TERMINAL]      = {"iara_terminal",      "IARA: volta do terminal (s)", 20.0f, 4.0f, 90.0f, 1.0f},
    [AJ_IARA_MARE]          = {"iara_mare",          "IARA: velocidade da maré", 1.0f, 0.0f, 3.0f, 0.05f},

    [AJ_JOGO_RITMO] = {"jogo_ritmo", "Ritmo do jogo", 1.0f, 0.5f, 2.0f, 0.05f},
    [AJ_JOGADOR_RECARGA] = {"jogador_recarga", "Intervalo entre disparos", 1.0f, 0.2f, 3.0f, 0.05f},
    [AJ_JOGADOR_AREA] = {"jogador_area", "Área dos poderes", 1.0f, 0.25f, 4.0f, 0.05f},
    [AJ_JOGADOR_DURACAO] = {"jogador_duracao", "Duração dos poderes", 1.0f, 0.25f, 4.0f, 0.05f},
    [AJ_JOGADOR_CRITICO] = {"jogador_critico", "Crítico a mais (%)", 0.0f, 0.0f, 100.0f, 1.0f},
    [AJ_CRITICO_DANO] = {"critico_dano", "Dano do crítico", 2.0f, 1.0f, 10.0f, 0.1f},
    [AJ_JOGADOR_ARMADURA] = {"jogador_armadura", "Armadura a mais (%)", 0.0f, 0.0f, 90.0f, 1.0f},
    [AJ_ARMADURA_TETO] = {"armadura_teto", "Teto da armadura (%)", 50.0f, 0.0f, 90.0f, 1.0f},
    [AJ_CURA_TETO] = {"cura_teto", "Teto da cura contínua (%)", 2.0f, 0.0f, 20.0f, 0.5f},
    [AJ_INVULNERAVEL] = {"invulneravel", "Invencível após golpe (s)", 0.45f, 0.05f, 3.0f, 0.05f},
    [AJ_HAB_QUANTIDADE] = {"hab_quantidade", "Projéteis a mais", 0.0f, -2.0f, 5.0f, 1.0f},
    [AJ_CTRLZ_TODOS] = {"ctrlz_todos", "Todos começam com Ctrl+Z", 0.0f, 0.0f, 1.0f, 1.0f},
    [AJ_CTRLZ_VIDA] = {"ctrlz_vida", "Vida ao voltar no Ctrl+Z (%)", 50.0f, 10.0f, 100.0f, 5.0f},
    [AJ_NIVEL_XP] = {"nivel_xp", "XP para subir de nível", 1.0f, 0.1f, 5.0f, 0.05f},
    [AJ_NIVEL_INICIAL] = {"nivel_inicial", "Nível inicial", 1.0f, 1.0f, 30.0f, 1.0f},
    [AJ_NIVEL_CARTAS] = {"nivel_cartas", "Cartas por nível", 3.0f, 1.0f, 3.0f, 1.0f},
    [AJ_NIVEL_GARANTIA] = {"nivel_garantia", "Níveis com poder garantido", 5.0f, 0.0f, 30.0f, 1.0f},
    [AJ_VAGAS_PODERES] = {"vagas_poderes", "Vagas de poderes", 5.0f, 1.0f, 5.0f, 1.0f},
    [AJ_VAGAS_PASSIVAS] = {"vagas_passivas", "Vagas de passivas", 5.0f, 0.0f, 5.0f, 1.0f},
    [AJ_MAX_PODER] = {"max_poder", "Nível máximo dos poderes", 10.0f, 1.0f, 10.0f, 1.0f},
    [AJ_MAX_PASSIVA] = {"max_passiva", "Nível máximo das passivas", 10.0f, 1.0f, 10.0f, 1.0f},
    [AJ_XP_CHIP] = {"xp_chip", "Chance de XP dos fracos (%)", 75.0f, 0.0f, 100.0f, 5.0f},
    [AJ_MOEDAS_VITORIA] = {"moedas_vitoria", "Moedas da vitória", 300.0f, 0.0f, 5000.0f, 50.0f},
    [AJ_MOEDAS_CARTA] = {"moedas_carta", "Moedas da carta", 15.0f, 0.0f, 500.0f, 5.0f},
    [AJ_MOEDAS_TOTAL] = {"moedas_total", "Total de moedas da partida", 1.0f, 0.0f, 10.0f, 0.05f},
    [AJ_MARMITA_VIDA] = {"marmita_vida", "Carta Marmita abaixo de (%)", 50.0f, 0.0f, 100.0f, 5.0f},
    [AJ_MARMITA_CARTA] = {"marmita_carta", "Cura da carta Marmita (%)", 20.0f, 0.0f, 100.0f, 5.0f},
    [AJ_EVENTOS_ATO] = {"eventos_ato", "Eventos por ato", 2.0f, 0.0f, 2.0f, 1.0f},
    [AJ_EVENTO_FLUXO] = {"evento_fluxo", "Nascimentos no evento", 0.5f, 0.0f, 1.0f, 0.05f},
    [AJ_CALMARIA] = {"calmaria", "Calmaria antes da IARA (s)", 24.0f, 0.0f, 90.0f, 1.0f},
    [AJ_VERDADE_DANO] = {"verdade_dano", "Dano da casa F (%)", 3.0f, 0.0f, 30.0f, 0.5f},
    [AJ_VERDADE_TROCA] = {"verdade_troca", "Troca das casas V e F (s)", 2.0f, 1.0f, 10.0f, 0.5f},
    [AJ_DUPLA_INIMIGOS] = {"dupla_inimigos", "Dupla: inimigos", 1.6f, 0.5f, 3.0f, 0.05f},
    [AJ_DUPLA_INIMIGO_VIDA] = {"dupla_inimigo_vida", "Dupla: vida dos inimigos", 1.25f, 0.5f, 5.0f, 0.05f},
    [AJ_DUPLA_CHEFE_VIDA] = {"dupla_chefe_vida", "Dupla: vida dos chefes", 1.6f, 0.5f, 5.0f, 0.05f},
    [AJ_DUPLA_XP] = {"dupla_xp", "Dupla: XP de cada um", 0.5f, 0.1f, 3.0f, 0.05f},
    [AJ_DUPLA_ESPERA] = {"dupla_espera", "Dupla: espera de quem caiu (s)", 30.0f, 5.0f, 120.0f, 1.0f},
    [AJ_DUPLA_LEVANTAR] = {"dupla_levantar", "Dupla: tempo para levantar (s)", 3.0f, 0.5f, 15.0f, 0.5f},
    [AJ_DUPLA_VIDA] = {"dupla_vida", "Dupla: vida ao levantar (%)", 20.0f, 5.0f, 100.0f, 5.0f},
    [AJ_CHEFE_TETO] = {"chefe_teto", "Teto do golpe de chefe (%)", 30.0f, 5.0f, 100.0f, 5.0f},
    [AJ_CHEFE_COMBO] = {"chefe_combo", "Golpes combinados na Hora Extra", 2.0f, 0.0f, 5.0f, 1.0f},
    [AJ_FURIA_RECARGA] = {"furia_recarga", "Fúria: intervalo dos golpes", 0.7f, 0.2f, 1.0f, 0.05f},
    [AJ_FURIA_AREA] = {"furia_area", "Fúria: área dos golpes", 1.3f, 1.0f, 3.0f, 0.05f},
    [AJ_FURIA_VELOCIDADE] = {"furia_velocidade", "Fúria: velocidade", 1.25f, 1.0f, 3.0f, 0.05f},
    [AJ_RENE_SEGURAR] = {"rene_segurar", "Renê: tempo em cada casa (s)", 1.0f, 0.2f, 5.0f, 0.1f},
    [AJ_RENE_DECISAO] = {"rene_decisao", "Renê: dano da Decisão Final (%)", 20.0f, 0.0f, 60.0f, 1.0f},
    [AJ_IARA_FASE2] = {"iara_fase2", "IARA: fase 2 abaixo de (%)", 66.0f, 1.0f, 99.0f, 1.0f},
    [AJ_IARA_FASE3] = {"iara_fase3", "IARA: fase 3 abaixo de (%)", 33.0f, 1.0f, 99.0f, 1.0f},
    [AJ_IARA_JANELA] = {"iara_janela", "IARA: vida por janela (%)", 20.0f, 5.0f, 100.0f, 5.0f},
    [AJ_IARA_JANELA_DUPLA] = {"iara_janela_dupla", "IARA: vida na janela dupla (%)", 30.0f, 5.0f, 100.0f, 5.0f},
    [AJ_IARA_FALSO_CURA] = {"iara_falso_cura", "IARA: cura do terminal falso (%)", 10.0f, 0.0f, 50.0f, 1.0f},
    [AJ_IARA_AGUA] = {"iara_agua", "IARA: dano da água (%)", 2.0f, 0.0f, 20.0f, 0.5f},
    [AJ_IARA_COPIAS] = {"iara_copias", "IARA: dano das cópias", 0.5f, 0.0f, 2.0f, 0.05f},
    [AJ_IARA_MARE_QUEDA] = {"iara_mare_queda", "IARA: queda da maré (%)", 25.0f, 0.0f, 100.0f, 5.0f},
    [AJ_CHAMADO_FORTE] = {"chamado_forte", "Chamado: chance da versão forte (%)", 25.0f, 0.0f, 100.0f, 5.0f},
    [AJ_AFOGADO_INTERVALO] = {"afogado_intervalo", "Afogado: intervalo do cuspe (s)", 4.5f, 1.0f, 20.0f, 0.5f},
    [AJ_AFOGADO_TIRO] = {"afogado_tiro", "Afogado: velocidade do cuspe", 105.0f, 30.0f, 400.0f, 5.0f},
    [AJ_AFOGADO_TIRO_DANO] = {"afogado_tiro_dano", "Afogado: dano do cuspe", 6.0f, 0.0f, 50.0f, 1.0f},
    [AJ_AFOGADO_ALCANCE] = {"afogado_alcance", "Afogado: alcance do cuspe", 280.0f, 50.0f, 700.0f, 10.0f},
    [AJ_ECO_AVISO] = {"eco_aviso", "Eco: aviso do puxão (s)", 1.0f, 0.2f, 5.0f, 0.1f},
    [AJ_ECO_PUXAO] = {"eco_puxao", "Eco: distância do puxão", 120.0f, 0.0f, 400.0f, 10.0f},
    [AJ_ECO_RECARGA] = {"eco_recarga", "Eco: espera entre puxões (s)", 6.0f, 0.0f, 60.0f, 1.0f},
    [AJ_ECO_ALCANCE] = {"eco_alcance", "Eco: alcance do puxão", 300.0f, 50.0f, 700.0f, 10.0f},
    [AJ_AUDITOR_BONUS] = {"auditor_bonus", "Auditor: XP devolvido a mais (%)", 50.0f, 0.0f, 300.0f, 5.0f},
};

// Inimigos (na ordem de EN_*) e chefes (na ordem de SvBossId): a chave é en_<nome>_<campo> e ch_<nome>_<campo>
static const char *const enemy_key[SV_AJUSTE_INIMIGOS] = {"chamado", "notificacao", "esvaziado", "dado", "alucinacao", "autoresposta", "cracha", "afogado", "auditor", "eco", "mini"};
static const float enemy_act[SV_AJUSTE_INIMIGOS] = {1, 2, 1, 2, 2, 3, 3, 4, 4, 5, 3};   // Ato de estreia (sv_enemy_debut + 1)
static const char *const boss_key[SV_AJUSTE_CHEFES] = {"impressora", "modelo", "diego", "rene", "iara"};

static const AjusteInfo enemy_field[AJ_EN_CAMPOS] = {
    [AJ_EN_VIDA]       = {"vida",       "Vida",               1.0f,   0.1f, 10.0f,  0.05f},
    [AJ_EN_DANO]       = {"dano",       "Dano",               1.0f,   0.0f, 10.0f,  0.05f},
    [AJ_EN_VELOCIDADE] = {"velocidade", "Velocidade",         1.0f,   0.25f, 3.0f,  0.05f},
    [AJ_EN_XP]         = {"xp",         "XP",                 1.0f,   0.0f, 10.0f,  0.05f},
    [AJ_EN_QUANTIDADE] = {"quantidade", "Quantidade",         1.0f,   0.0f, 5.0f,   0.05f},
    [AJ_EN_MAXIMO]     = {"maximo",     "Máximo vivos",       660.0f, 0.0f, 660.0f, 5.0f},
    [AJ_EN_ATO]        = {"ato",        "Aparece no ato",     1.0f,   1.0f, 5.0f,   1.0f},
};
static const AjusteInfo boss_field[AJ_CH_CAMPOS] = {
    [AJ_CH_VIDA]           = {"vida",           "Vida",                     1.0f,   0.1f,  10.0f,  0.05f},
    [AJ_CH_DANO]           = {"dano",           "Dano",                     1.0f,   0.0f,  5.0f,   0.05f},
    [AJ_CH_VELOCIDADE]     = {"velocidade",     "Velocidade",               1.0f,   0.0f,  3.0f,   0.05f},
    [AJ_CH_RECARGA]        = {"recarga",        "Intervalo entre golpes",   1.0f,   0.25f, 5.0f,   0.05f},
    [AJ_CH_FURIA]          = {"furia",          "Tempo até a fúria (s)",    120.0f, 10.0f, 600.0f, 5.0f},
    [AJ_CH_JANELA_DANO]    = {"janela_dano",    "Dano na janela",           1.0f,   0.25f, 5.0f,   0.05f},
    [AJ_CH_JANELA_DURACAO] = {"janela_duracao", "Duração da janela",        1.0f,   0.25f, 5.0f,   0.05f},
    [AJ_CH_JANELA_RECARGA] = {"janela_recarga", "Recarga da janela",        1.0f,   0.0f,  5.0f,   0.05f},
    [AJ_CH_FORA]           = {"fora",           "Dano fora da janela",      1.0f,   0.0f,  4.0f,   0.05f},
};

// Poderes, passivas e personagens: hab_<nome>_<campo>, pas_<nome>_<campo> e pe_<nome>_<campo>
static const char *const weapon_key[SV_AJUSTE_HABILIDADES] = {"grampeador", "aviso", "caneca", "postits", "naoperturbe", "deploy", "nota", "modus", "tabela", "colega", "novaconversa", "prompt", "vera", "fibra", "calor", "negacao", "recursao", "elastico"};
static const char *const passive_key[SV_AJUSTE_PASSIVAS] = {"cafe", "manual", "colinha", "ergonomia", "cracha", "saude", "network", "horaextra", "regen", "sorte", "espinhos", "foco", "lanterna"};
static const char *const character_key[SV_AJUSTE_PERSONAGENS] = {"estagiario", "laura", "anderson", "julio", "nicollas", "vasco", "zito", "jv", "lucas", "baudel", "guilherme", "danilo"};

static const AjusteInfo weapon_field[AJ_HB_CAMPOS] = {
    [AJ_HB_DANO]       = {"dano",       "Dano",            1.0f, 0.0f,  10.0f, 0.05f},
    [AJ_HB_RECARGA]    = {"recarga",    "Recarga",         1.0f, 0.2f,  5.0f,  0.05f},
    [AJ_HB_QUANTIDADE] = {"quantidade", "Quantidade",      0.0f, -2.0f, 5.0f,  1.0f},
    [AJ_HB_AREA]       = {"area",       "Alcance ou área", 1.0f, 0.25f, 4.0f,  0.05f},
    [AJ_HB_EXTRA]      = {"extra",      "Efeito próprio",  1.0f, 0.0f,  5.0f,  0.05f},
    [AJ_HB_CHANCE]     = {"chance",     "Chance da carta", 1.0f, 0.0f,  10.0f, 0.1f},
    [AJ_HB_CHEFE]      = {"chefe",      "Mira no chefe a até", 0.0f, 0.0f, 600.0f, 10.0f},
};
// Distância em que cada poder que mira prioriza o chefe, mesmo com inimigos mais perto; -1 = não mira (ou, no Prompt, já escolhe o mais forte)
static const float weapon_boss_reach[SV_AJUSTE_HABILIDADES] = {260, 300, 260, -1, -1, 300, 300, 0, -1, -1, -1, -1, -1, 320, 300, 260, 240, 0};
// O que cada poder tem além de dano, recarga e chance: q = quantidade, a = área, x = extra que multiplica, s = extra que soma
static const char *const weapon_has[SV_AJUSTE_HABILIDADES] = {"qs", "qax", "qa", "a", "a", "qa", "qa", "qa", "a", "qax", "a", "qa", "qax", "ax", "qax", "qax", "qas", "qa"};

static const AjusteInfo passive_field[AJ_PS_CAMPOS] = {
    [AJ_PS_EFEITO] = {"efeito", "Efeito por nível", 1.0f, 0.0f, 10.0f, 0.05f},
    [AJ_PS_CHANCE] = {"chance", "Chance da carta",  1.0f, 0.0f, 10.0f, 0.1f},
};

static const AjusteInfo character_field[AJ_PE_CAMPOS] = {
    [AJ_PE_VIDA]       = {"vida",       "Vida máxima",                100.0f, 10.0f, 1000.0f, 5.0f},
    [AJ_PE_ARMADURA]   = {"armadura",   "Armadura (%)",               0.0f,   0.0f,  90.0f,   1.0f},
    [AJ_PE_REGEN]      = {"regen",      "Vida por segundo",           0.0f,   0.0f,  10.0f,   0.1f},
    [AJ_PE_VELOCIDADE] = {"velocidade", "Velocidade",                 1.0f,   0.25f, 3.0f,    0.01f},
    [AJ_PE_DANO]       = {"dano",       "Dano",                       1.0f,   0.1f,  10.0f,   0.01f},
    [AJ_PE_CRITICO]    = {"critico",    "Crítico (%)",                0.0f,   0.0f,  100.0f,  1.0f},
    [AJ_PE_RECARGA]    = {"recarga",    "Intervalo entre disparos",   1.0f,   0.2f,  3.0f,    0.01f},
    [AJ_PE_ANDANDO]    = {"andando",    "Recarga andando (%)",        0.0f,   0.0f,  200.0f,  1.0f},
    [AJ_PE_AREA]       = {"area",       "Área dos poderes",           1.0f,   0.25f, 4.0f,    0.01f},
    [AJ_PE_DURACAO]    = {"duracao",    "Duração dos poderes",        1.0f,   0.25f, 4.0f,    0.01f},
    [AJ_PE_COLETA]     = {"coleta",     "Alcance de coleta",          1.0f,   0.25f, 5.0f,    0.01f},
    [AJ_PE_XP]         = {"xp",         "XP ganho",                   1.0f,   0.1f,  10.0f,   0.01f},
    [AJ_PE_MOEDAS]     = {"moedas",     "Moedas da partida",          1.0f,   0.1f,  10.0f,   0.01f},
    [AJ_PE_SORTE]      = {"sorte",      "Chance de moeda a mais (%)", 0.0f,   0.0f,  100.0f,  1.0f},
    [AJ_PE_CURA]       = {"cura",       "Cura por abates",            0.0f,   0.0f,  50.0f,   1.0f},
    [AJ_PE_CURA_CADA]  = {"cura_cada",  "Abates para curar",          0.0f,   0.0f,  200.0f,  1.0f},
    [AJ_PE_COLEGAS]    = {"colegas",    "Colegas a mais",             0.0f,   0.0f,  3.0f,    1.0f},
    [AJ_PE_ANULA]      = {"anula",      "Anula um golpe a cada (s)",  0.0f,   0.0f,  120.0f,  1.0f},
    [AJ_PE_DISPARA]    = {"dispara",    "Contra-ataque a cada (s)",   0.0f,   0.0f,  120.0f,  1.0f},
    [AJ_PE_CTRLZ]      = {"ctrlz",      "Começa com Ctrl+Z",          0.0f,   0.0f,  1.0f,    1.0f},
    [AJ_PE_PODER]      = {"poder",      "Poder inicial",              0.0f,   0.0f,  17.0f,   1.0f},
};
// Os padrões de cada personagem, iguais aos da ficha em sv_rules.c (o teste SV-2221 confere os dois)
static const float character_def[SV_AJUSTE_PERSONAGENS][AJ_PE_CAMPOS] = {
    //                vida arm reg vel    dano   crit rec    anda area   dur   coleta xp     moedas sorte cura cada col anula disp ctz poder
    /* Estagiário */ {100, 0,  0,  1.0f,  1.0f,  0,   1.0f,  0,   1.0f,  1.0f, 1.0f,  1.10f, 1.0f,  0,    0,   0,   0,  0,    0,   0,  0},
    /* Laura      */ {90,  0,  0,  1.0f,  1.0f,  15,  1.0f,  0,   1.0f,  1.0f, 1.0f,  1.0f,  1.0f,  0,    0,   0,   0,  0,    0,   0,  3},
    /* Anderson   */ {160, 8,  0,  0.95f, 1.0f,  0,   1.0f,  0,   1.0f,  1.0f, 1.0f,  1.0f,  1.0f,  0,    0,   0,   0,  0,    0,   0,  12},
    /* Julio      */ {90,  0,  0,  1.18f, 1.0f,  0,   1.0f,  12,  1.0f,  1.0f, 1.0f,  1.0f,  1.0f,  0,    0,   0,   0,  0,    0,   0,  5},
    /* Nicollas   */ {90,  0,  0,  1.0f,  1.0f,  0,   0.88f, 0,   1.0f,  1.0f, 1.0f,  1.0f,  1.0f,  0,    4,   20,  0,  0,    0,   0,  9},
    /* Vasco      */ {100, 0,  0,  1.0f,  1.0f,  0,   1.0f,  0,   1.0f,  1.0f, 1.80f, 1.15f, 1.0f,  0,    0,   0,   1,  0,    0,   0,  4},
    /* Zito       */ {100, 0,  0,  1.0f,  1.0f,  0,   1.0f,  0,   1.0f,  1.0f, 1.0f,  1.0f,  1.25f, 4,    0,   0,   0,  0,    0,   0,  6},
    /* JV         */ {100, 0,  0,  1.0f,  1.05f, 0,   1.0f,  0,   1.0f,  1.0f, 1.0f,  1.0f,  1.0f,  0,    0,   0,   0,  0,    0,   1,  7},
    /* Lucas      */ {90,  0,  0,  1.0f,  1.0f,  0,   0.90f, 0,   1.0f,  1.0f, 1.0f,  1.10f, 1.0f,  0,    0,   0,   0,  0,    0,   0,  11},
    /* Baudel     */ {100, 0,  0,  1.0f,  1.0f,  0,   1.0f,  0,   1.10f, 1.0f, 1.0f,  1.0f,  1.0f,  0,    0,   0,   0,  0,    8,   0,  14},
    /* Guilherme  */ {120, 4,  0,  1.0f,  1.0f,  0,   1.0f,  0,   1.0f,  1.0f, 1.0f,  1.0f,  1.0f,  0,    0,   0,   0,  0,    0,   0,  15},
    /* Danilo     */ {100, 0,  0,  1.0f,  1.0f,  0,   1.0f,  0,   1.0f,  1.0f, 1.0f,  1.0f,  1.0f,  0,    0,   0,   0,  20,   0,   0,  16},
};

// A tabela completa, montada na primeira consulta: os campos fixos e um bloco por inimigo, chefe, poder, passiva e personagem
static AjusteInfo info[AJ_COUNT];
static char block_key[AJ_COUNT - AJ_INIMIGO_PRIMEIRO][40];
static bool info_ready = false;

static const struct
{
    int first, count, fields;
    const char *prefix;
    const char *const *names;
    const AjusteInfo *field;
} blocks[] = {
    {AJ_INIMIGO_PRIMEIRO, SV_AJUSTE_INIMIGOS, AJ_EN_CAMPOS, "en", enemy_key, enemy_field},
    {AJ_CHEFE_PRIMEIRO, SV_AJUSTE_CHEFES, AJ_CH_CAMPOS, "ch", boss_key, boss_field},
    {AJ_HABILIDADE_PRIMEIRO, SV_AJUSTE_HABILIDADES, AJ_HB_CAMPOS, "hab", weapon_key, weapon_field},
    {AJ_PASSIVA_PRIMEIRO, SV_AJUSTE_PASSIVAS, AJ_PS_CAMPOS, "pas", passive_key, passive_field},
    {AJ_PERSONAGEM_PRIMEIRO, SV_AJUSTE_PERSONAGENS, AJ_PE_CAMPOS, "pe", character_key, character_field},
};

static void build_info(void)
{
    if (info_ready) return;
    for (int i = 0; i < AJ_INIMIGO_PRIMEIRO; i++) info[i] = fixed[i];
    for (int b = 0; b < (int)(sizeof(blocks) / sizeof(blocks[0])); b++)
    {
        for (int at = 0; at < blocks[b].count * blocks[b].fields; at++)
        {
            int who = at / blocks[b].fields, field = at % blocks[b].fields;
            AjusteInfo *out = &info[blocks[b].first + at];
            char *key = block_key[blocks[b].first + at - AJ_INIMIGO_PRIMEIRO];

            *out = blocks[b].field[field];
            snprintf(key, sizeof(block_key[0]), "%s_%s_%s", blocks[b].prefix, blocks[b].names[who], out->key);
            out->key = key;
            if (blocks[b].first == AJ_INIMIGO_PRIMEIRO && field == AJ_EN_ATO) out->def = enemy_act[who];
            if (blocks[b].first == AJ_PERSONAGEM_PRIMEIRO) out->def = character_def[who][field];
            if (blocks[b].first == AJ_HABILIDADE_PRIMEIRO)
            {
                bool counts = strchr(weapon_has[who], 'q') != NULL, reaches = strchr(weapon_has[who], 'a') != NULL;
                bool adds = strchr(weapon_has[who], 's') != NULL, scales = strchr(weapon_has[who], 'x') != NULL;

                if (field == AJ_HB_EXTRA && adds) { out->def = 0.0f; out->min = -2.0f; out->step = 1.0f; }
                if (field == AJ_HB_CHEFE)
                {
                    if (weapon_boss_reach[who] < 0.0f) out->max = 0.0f;
                    else out->def = weapon_boss_reach[who];
                }
                if ((field == AJ_HB_QUANTIDADE && !counts) || (field == AJ_HB_AREA && !reaches) || (field == AJ_HB_EXTRA && !adds && !scales)) out->min = out->max = out->def;
            }
            // A Lanterna não muda de tamanho: só a chance da carta
            if (blocks[b].first == AJ_PASSIVA_PRIMEIRO && who == SV_AJUSTE_PASSIVAS - 1 && field == AJ_PS_EFEITO) out->min = out->max = out->def;
        }
    }
    info_ready = true;
}

static const AjusteInfo *info_of(SvAjusteId id)
{
    build_info();
    return id >= 0 && id < AJ_COUNT ? &info[id] : NULL;
}

const char *sv_ajuste_key(SvAjusteId id) { return info_of(id) ? info_of(id)->key : ""; }
const char *sv_ajuste_label(SvAjusteId id) { return info_of(id) ? info_of(id)->label : ""; }
float sv_ajuste_default(SvAjusteId id) { return info_of(id) ? info_of(id)->def : 1.0f; }
float sv_ajuste_min(SvAjusteId id) { return info_of(id) ? info_of(id)->min : 1.0f; }
float sv_ajuste_max(SvAjusteId id) { return info_of(id) ? info_of(id)->max : 1.0f; }
float sv_ajuste_step(SvAjusteId id) { return info_of(id) ? info_of(id)->step : 0.05f; }

SvAjusteId sv_ajuste_id_inimigo(int type, SvAjusteInimigo campo)
{
    if (type < 0 || type >= SV_AJUSTE_INIMIGOS || campo < 0 || campo >= AJ_EN_CAMPOS) return AJ_COUNT;
    return (SvAjusteId)(AJ_INIMIGO_PRIMEIRO + type * AJ_EN_CAMPOS + (int)campo);
}

SvAjusteId sv_ajuste_id_chefe(int boss, SvAjusteChefe campo)
{
    if (boss < 0 || boss >= SV_AJUSTE_CHEFES || campo < 0 || campo >= AJ_CH_CAMPOS) return AJ_COUNT;
    return (SvAjusteId)(AJ_CHEFE_PRIMEIRO + boss * AJ_CH_CAMPOS + (int)campo);
}

SvAjusteId sv_ajuste_id_habilidade(int weapon, SvAjusteHabilidade campo)
{
    if (weapon < 0 || weapon >= SV_AJUSTE_HABILIDADES || campo < 0 || campo >= AJ_HB_CAMPOS) return AJ_COUNT;
    return (SvAjusteId)(AJ_HABILIDADE_PRIMEIRO + weapon * AJ_HB_CAMPOS + (int)campo);
}

SvAjusteId sv_ajuste_id_passiva(int passive, SvAjustePassiva campo)
{
    if (passive < 0 || passive >= SV_AJUSTE_PASSIVAS || campo < 0 || campo >= AJ_PS_CAMPOS) return AJ_COUNT;
    return (SvAjusteId)(AJ_PASSIVA_PRIMEIRO + passive * AJ_PS_CAMPOS + (int)campo);
}

SvAjusteId sv_ajuste_id_personagem(int character, SvAjustePersonagem campo)
{
    if (character < 0 || character >= SV_AJUSTE_PERSONAGENS || campo < 0 || campo >= AJ_PE_CAMPOS) return AJ_COUNT;
    return (SvAjusteId)(AJ_PERSONAGEM_PRIMEIRO + character * AJ_PE_CAMPOS + (int)campo);
}

bool sv_ajuste_existe(SvAjusteId id)
{
    return info_of(id) != NULL && info[id].max > info[id].min;
}

float sv_ajuste_clamp(SvAjusteId id, float value)
{
    if (info_of(id) == NULL) return 1.0f;
    if (value != value) return info[id].def;   // NaN
    if (value < info[id].min) return info[id].min;
    if (value > info[id].max) return info[id].max;
    return value;
}

// -----------------------------------------------------------------------------
// Presets (os mesmos números que o site aplica)
// -----------------------------------------------------------------------------

bool sv_ajustes_preset_values(const char *preset, float out[AJ_COUNT])
{
    build_info();
    for (int i = 0; i < AJ_COUNT; i++) out[i] = info[i].def;
    if (preset == NULL) return false;
    if (strcmp(preset, "normal") == 0) return true;
    if (strcmp(preset, "facil") == 0)
    {
        out[AJ_INIMIGO_VIDA] = 0.8f;
        out[AJ_INIMIGO_DANO] = 0.75f;
        out[AJ_INIMIGO_QUANTIDADE] = 0.85f;
        out[AJ_JOGADOR_VIDA] = 1.2f;
        out[AJ_XP] = 1.15f;
        out[AJ_CHANCE_CURA] = 1.5f;
        out[AJ_CHEFE_VIDA] = 0.8f;
        return true;
    }
    if (strcmp(preset, "dificil") == 0)
    {
        out[AJ_INIMIGO_VIDA] = 1.25f;
        out[AJ_INIMIGO_DANO] = 1.3f;
        out[AJ_INIMIGO_QUANTIDADE] = 1.2f;
        out[AJ_JOGADOR_VIDA] = 0.9f;
        out[AJ_CHANCE_CURA] = 0.75f;
        out[AJ_CHEFE_VIDA] = 1.25f;
        return true;
    }
    return false;
}

// -----------------------------------------------------------------------------
// Estado
// -----------------------------------------------------------------------------

static float current[AJ_COUNT];     // Em vigor
static float target[AJ_COUNT];      // Para onde caminha
static float rate[AJ_COUNT];        // Por segundo, com sinal
static bool started = false;

static SvAjustesData site;
static bool have_site = false;

static bool ignore_site = false;
static float local_value[AJ_COUNT];
static bool local_started = false;

static bool run_active = false;
static bool run_changed = false;
static bool run_local = false;
static char run_preset[SV_AJUSTE_PRESET_BYTES] = "normal";

static void start_once(void)
{
    if (started) return;
    started = true;
    build_info();
    for (int i = 0; i < AJ_COUNT; i++) current[i] = target[i] = info[i].def;
    memset(rate, 0, sizeof(rate));
}

static void start_local_once(void)
{
    if (local_started) return;
    local_started = true;
    build_info();
    for (int i = 0; i < AJ_COUNT; i++) local_value[i] = info[i].def;
}

void sv_ajustes_data_default(SvAjustesData *out)
{
    build_info();
    for (int i = 0; i < AJ_COUNT; i++) out->value[i] = info[i].def;
    snprintf(out->preset, sizeof(out->preset), "normal");
    out->version = 0;
}

// O alvo muda: cada valor em vigor parte de onde está e chega ao novo alvo em SV_AJUSTE_SMOOTH_SECONDS
static void retarget(void)
{
    const float *wanted;

    start_once();
    start_local_once();
    wanted = ignore_site ? local_value : (have_site ? site.value : NULL);
    for (int i = 0; i < AJ_COUNT; i++)
    {
        float goal = wanted != NULL ? wanted[i] : info[i].def;

        if (goal == target[i]) continue;
        target[i] = goal;
        rate[i] = (goal - current[i]) / SV_AJUSTE_SMOOTH_SECONDS;
    }
}

float sv_ajuste(SvAjusteId id)
{
    start_once();
    return id >= 0 && id < AJ_COUNT ? current[id] : 1.0f;
}

float sv_ajuste_inimigo(int type, SvAjusteInimigo campo)
{
    return sv_ajuste(sv_ajuste_id_inimigo(type, campo));
}

float sv_ajuste_chefe(int boss, SvAjusteChefe campo)
{
    return sv_ajuste(sv_ajuste_id_chefe(boss, campo));
}

float sv_ajuste_habilidade(int weapon, SvAjusteHabilidade campo)
{
    return sv_ajuste(sv_ajuste_id_habilidade(weapon, campo));
}

float sv_ajuste_passiva(int passive, SvAjustePassiva campo)
{
    return sv_ajuste(sv_ajuste_id_passiva(passive, campo));
}

float sv_ajuste_personagem(int character, SvAjustePersonagem campo)
{
    return sv_ajuste(sv_ajuste_id_personagem(character, campo));
}

int sv_ajuste_inteiro(SvAjusteId id)
{
    return (int)lroundf(sv_ajuste_target(id));
}

static unsigned hash_values(unsigned hash, int first, int count)
{
    for (int i = first; i < first + count; i++)
    {
        unsigned bits;

        memcpy(&bits, &current[i], sizeof(bits));
        hash = (hash ^ bits) * 16777619u;
    }
    return hash;
}

unsigned sv_ajustes_assinatura(int character)
{
    int first = sv_ajuste_id_personagem(character, AJ_PE_VIDA);
    unsigned hash = 2166136261u;

    start_once();
    hash = hash_values(hash, AJ_JOGADOR_RECARGA, AJ_JOGADOR_ARMADURA - AJ_JOGADOR_RECARGA + 1);
    hash = hash_values(hash, AJ_PASSIVA_PRIMEIRO, SV_AJUSTE_PASSIVAS * AJ_PS_CAMPOS);
    return first < AJ_COUNT ? hash_values(hash, first, AJ_PE_CAMPOS) : hash;
}

// Liga e desliga não caminham: valem quando o alvo muda (o evento em andamento termina)
bool sv_ajuste_evento_ligado(int event)
{
    return event < 0 || event > AJ_EVENTO_ULTIMO - AJ_EVENTO_PRIMEIRO || sv_ajuste_target((SvAjusteId)(AJ_EVENTO_PRIMEIRO + event)) >= 0.5f;
}

float sv_ajuste_target(SvAjusteId id)
{
    start_once();
    return id >= 0 && id < AJ_COUNT ? target[id] : 1.0f;
}

void sv_ajustes_tick(float dt)
{
    start_once();
    if (dt <= 0.0f) return;
    for (int i = 0; i < AJ_COUNT; i++)
    {
        if (current[i] == target[i]) continue;
        current[i] += rate[i] * dt;
        if ((rate[i] > 0.0f && current[i] >= target[i]) || (rate[i] < 0.0f && current[i] <= target[i]) || rate[i] == 0.0f)
        {
            current[i] = target[i];
            rate[i] = 0.0f;
        }
    }
}

void sv_ajustes_snap(void)
{
    start_once();
    for (int i = 0; i < AJ_COUNT; i++)
    {
        current[i] = target[i];
        rate[i] = 0.0f;
    }
}

void sv_ajustes_reset(void)
{
    started = false;
    local_started = false;
    have_site = false;
    ignore_site = false;
    run_active = run_changed = run_local = false;
    snprintf(run_preset, sizeof(run_preset), "normal");
    start_once();
    start_local_once();
}

bool sv_ajustes_all_default(void)
{
    start_once();
    for (int i = 0; i < AJ_COUNT; i++)
    {
        if (current[i] != info[i].def) return false;
    }
    return true;
}

// -----------------------------------------------------------------------------
// JSON do servidor
// -----------------------------------------------------------------------------

static bool known_preset(const char *text)
{
    return strcmp(text, "facil") == 0 || strcmp(text, "normal") == 0 || strcmp(text, "dificil") == 0 || strcmp(text, "personalizado") == 0;
}

static bool all_default(const float *values)
{
    for (int i = 0; i < AJ_COUNT; i++)
    {
        if (values[i] != info[i].def) return false;
    }
    return true;
}

bool sv_ajustes_parse(const char *json, SvAjustesData *out)
{
    cj_reader reader;
    char key[48];
    bool has_preset = false;

    sv_ajustes_data_default(out);
    if (json == NULL) return false;
    cj_init(&reader, json);
    if (!cj_expect(&reader, '{')) return false;
    if (!cj_consume(&reader, '}'))
    {
        do
        {
            if (!cj_read_key(&reader, key, sizeof(key))) break;
            if (strcmp(key, "versao") == 0)
            {
                long long version = 0;

                cj_read_long(&reader, &version);
                out->version = version < 0 ? 0 : version > 2000000000LL ? 2000000000 : (int)version;
            }
            else if (strcmp(key, "dados") == 0)
            {
                if (!cj_expect(&reader, '{')) break;
                if (!cj_consume(&reader, '}'))
                {
                    do
                    {
                        if (!cj_read_key(&reader, key, sizeof(key))) break;
                        if (strcmp(key, "preset") == 0)
                        {
                            char *text = cj_read_string(&reader);

                            if (text != NULL && known_preset(text))
                            {
                                snprintf(out->preset, sizeof(out->preset), "%s", text);
                                has_preset = true;
                            }
                            free(text);
                        }
                        else
                        {
                            int id = -1;

                            for (int i = 0; i < AJ_COUNT; i++)
                            {
                                if (strcmp(key, info[i].key) == 0) id = i;
                            }
                            if (id < 0) cj_skip(&reader);
                            else
                            {
                                double number = 0.0;

                                if (cj_read_double(&reader, &number)) out->value[id] = sv_ajuste_clamp((SvAjusteId)id, (float)number);
                            }
                        }
                    } while (cj_consume(&reader, ','));
                    cj_expect(&reader, '}');
                }
            }
            else cj_skip(&reader);
        } while (cj_consume(&reader, ','));
        cj_expect(&reader, '}');
    }
    if (reader.error)
    {
        sv_ajustes_data_default(out);
        return false;
    }
    // Sem rótulo no servidor: números todos no padrão são o Normal, qualquer outra coisa é personalizada
    if (!has_preset) snprintf(out->preset, sizeof(out->preset), "%s", all_default(out->value) ? "normal" : "personalizado");
    return true;
}

void sv_ajustes_set_site(const SvAjustesData *data)
{
    bool first, changed;

    if (data == NULL) return;
    first = !have_site;
    changed = first || data->version != site.version;
    // A primeira leitura da sessão só vale como mudança no meio da partida se trouxe números fora do padrão
    if (run_active && !ignore_site && changed)
    {
        if (!first || !all_default(data->value)) run_changed = true;
    }
    site = *data;
    have_site = true;
    retarget();
}

// -----------------------------------------------------------------------------
// Local
// -----------------------------------------------------------------------------

bool sv_ajustes_ignore_site(void)
{
    return ignore_site;
}

void sv_ajustes_set_ignore_site(bool ignore)
{
    start_local_once();
    ignore_site = ignore;
    if (ignore && run_active) run_local = true;
    retarget();
}

float sv_ajuste_local(SvAjusteId id)
{
    start_local_once();
    return id >= 0 && id < AJ_COUNT ? local_value[id] : 1.0f;
}

void sv_ajuste_set_local(SvAjusteId id, float value)
{
    if (id < 0 || id >= AJ_COUNT) return;
    start_local_once();
    local_value[id] = sv_ajuste_clamp(id, value);
    if (ignore_site) retarget();
}

bool sv_ajustes_local_preset(const char *preset)
{
    float values[AJ_COUNT];

    if (!sv_ajustes_preset_values(preset, values)) return false;
    start_local_once();
    for (int i = 0; i < AJ_COUNT; i++) local_value[i] = values[i];
    if (ignore_site) retarget();
    return true;
}

void sv_ajustes_local_write(FILE *file)
{
    start_local_once();
    fprintf(file, "ajuste_local=%d\n", ignore_site ? 1 : 0);
    for (int i = 0; i < AJ_COUNT; i++)
    {
        if (local_value[i] != info[i].def) fprintf(file, "ajuste_%s=%.2f\n", info[i].key, local_value[i]);
    }
}

bool sv_ajustes_local_read_line(const char *line)
{
    int flag;

    if (line == NULL || strncmp(line, "ajuste_", 7) != 0) return false;
    if (sscanf(line, "ajuste_local=%d", &flag) == 1)
    {
        sv_ajustes_set_ignore_site(flag != 0);
        return true;
    }
    for (int i = 0; i < AJ_COUNT; i++)
    {
        size_t length = strlen(info[i].key);
        float value;

        if (strncmp(line + 7, info[i].key, length) == 0 && line[7 + length] == '=')
        {
            if (sscanf(line + 7 + length + 1, "%f", &value) == 1) sv_ajuste_set_local((SvAjusteId)i, value);
            return true;
        }
    }
    return true;   // Campo que esta versão não conhece: ignorado
}

// -----------------------------------------------------------------------------
// Rótulo da partida
// -----------------------------------------------------------------------------

void sv_ajustes_run_begin(void)
{
    run_active = true;
    run_changed = false;
    run_local = ignore_site;
    snprintf(run_preset, sizeof(run_preset), "%s", have_site ? site.preset : "normal");
}

const char *sv_ajustes_run_label(void)
{
    if (run_local) return "local";
    if (run_changed) return "misto";
    return run_preset;
}
