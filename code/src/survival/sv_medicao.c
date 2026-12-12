#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "sv_medicao.h"
#include "sv_game.h"
#include "sv_duo.h"

typedef struct
{
    bool surgiu;
    float surgiu_em;    // Segundo da partida
    int nivel;
    float luta;         // Segundos de luta; negativo enquanto o chefe não morreu
    float vida_perdida;
} MedicaoChefe;

static MedicaoChefe chefes[BOSS_COUNT];
static SvCausa causa_pendente = SV_CAUSA_NENHUMA;
static int causa_pendente_id = 0;
static SvCausa ultima_causa = SV_CAUSA_NENHUMA;
static int ultima_causa_id = 0;
static SvCausa golpe_causa = SV_CAUSA_NENHUMA;   // A causa do golpe que sv_hurt_player está tratando agora
static int golpe_causa_id = 0;
static bool gravada = false;
static char caminho[512] = SV_MEDICAO_PATH;

// Nomes sem acento, para o arquivo abrir igual em qualquer programa
static const char *inimigo_nome[EN_COUNT] = {"chamado", "notificacao", "esvaziado", "dado", "alucinacao", "autoresposta",
                                             "cracha", "afogado", "auditor", "eco", "mini"};
static const char *chefe_nome[BOSS_COUNT] = {"impressora", "modelo", "diego", "rene", "iara"};
static const char *build_nome[SV_BANCADA_BUILDS] = {"fraca", "media", "forte"};

void sv_medicao_definir_caminho(const char *path)
{
    snprintf(caminho, sizeof(caminho), "%s", (path != NULL && path[0] != '\0') ? path : SV_MEDICAO_PATH);
}

const char *sv_medicao_caminho(void)
{
    return caminho;
}

void sv_medicao_reset(void)
{
    memset(chefes, 0, sizeof(chefes));
    for (int i = 0; i < BOSS_COUNT; i++) chefes[i].luta = -1.0f;
    causa_pendente = SV_CAUSA_NENHUMA;
    golpe_causa = SV_CAUSA_NENHUMA;
    ultima_causa = SV_CAUSA_NENHUMA;
    causa_pendente_id = 0;
    ultima_causa_id = 0;
    gravada = false;
}

void sv_medicao_causa(SvCausa causa, int id)
{
    causa_pendente = causa;
    causa_pendente_id = id;
}

void sv_medicao_golpe_inicio(void)
{
    golpe_causa = causa_pendente;
    golpe_causa_id = causa_pendente_id;
    causa_pendente = SV_CAUSA_NENHUMA;
}

// Na dupla, a vida perdida do chefe soma os dois jogadores: quem apanha é quem estiver em cena
// Só o primeiro ciclo (atos I a V) entra nas colunas dos chefes: na Hora Extra eles voltam, mas a medição guarda a primeira luta de cada um
static bool primeiro_ciclo(void)
{
    return sv_run.act_number < SV_ACT_COUNT;
}

void sv_medicao_dano(float damage)
{
    if (sv_run.boss.active && sv_run.boss.id >= 0 && sv_run.boss.id < BOSS_COUNT && primeiro_ciclo()) chefes[sv_run.boss.id].vida_perdida += damage;
    if (golpe_causa == SV_CAUSA_NENHUMA) sv_medicao_golpe_inicio();   // Quem chama direto, sem passar por sv_hurt_player
    ultima_causa = golpe_causa;
    ultima_causa_id = golpe_causa_id;
    golpe_causa = SV_CAUSA_NENHUMA;
}

static int nivel_maximo(void)
{
    int level = sv_duo_player(0)->level;

    for (int i = 1; i < sv_duo_count(); i++)
    {
        if (sv_duo_player(i)->level > level) level = sv_duo_player(i)->level;
    }
    return level;
}

void sv_medicao_chefe_surgiu(int boss)
{
    if (boss < 0 || boss >= BOSS_COUNT || !primeiro_ciclo()) return;
    chefes[boss].surgiu = true;
    chefes[boss].surgiu_em = sv_run.time;
    chefes[boss].nivel = nivel_maximo();
    chefes[boss].luta = -1.0f;
    chefes[boss].vida_perdida = 0.0f;
}

void sv_medicao_chefe_caiu(int boss)
{
    if (boss < 0 || boss >= BOSS_COUNT || !chefes[boss].surgiu || !primeiro_ciclo()) return;
    chefes[boss].luta = sv_run.time - chefes[boss].surgiu_em;
}

// A partida acabou porque os jogadores caíram? (senão: venceu e saiu, ou desistiu com vida)
static bool todos_cairam(void)
{
    for (int i = 0; i < sv_duo_count(); i++)
    {
        SvPlayer *p = sv_duo_player(i);

        if (!p->down && p->hp > 0.0f) return false;
    }
    return true;
}

static void causa_texto(char *out, size_t size)
{
    if (!todos_cairam())
    {
        // Venceu e saiu na tela de vitória: sem causa. Qualquer outro fim com vida é desistência (inclusive na Hora Extra)
        snprintf(out, size, "%s", sv_run.phase == SV_WON ? "" : "abandono");
        return;
    }
    if (ultima_causa == SV_CAUSA_INIMIGO && ultima_causa_id >= 0 && ultima_causa_id < EN_COUNT) snprintf(out, size, "inimigo:%s", inimigo_nome[ultima_causa_id]);
    else if (ultima_causa == SV_CAUSA_CHEFE_CONTATO && ultima_causa_id >= 0 && ultima_causa_id < BOSS_COUNT) snprintf(out, size, "chefe-contato:%s", chefe_nome[ultima_causa_id]);
    else if (ultima_causa == SV_CAUSA_CHEFE_GOLPE && ultima_causa_id >= 0 && ultima_causa_id < BOSS_COUNT) snprintf(out, size, "chefe-golpe:%s", chefe_nome[ultima_causa_id]);
    else snprintf(out, size, "desconhecida");
}

const char *sv_medicao_cabecalho(void)
{
    return "regras,data_hora,personagens,modo,venceu,tempo_s,abates,nivel,hora_extra,"
           "c1_surgiu_s,c1_nivel,c1_luta_s,c1_vida,c2_surgiu_s,c2_nivel,c2_luta_s,c2_vida,"
           "c3_surgiu_s,c3_nivel,c3_luta_s,c3_vida,c4_surgiu_s,c4_nivel,c4_luta_s,c4_vida,"
           "c5_surgiu_s,c5_nivel,c5_luta_s,c5_vida,causa_morte,bancada,bancada_ato,bancada_build,trapaca";
}

// Junta texto ao fim de out sem passar do tamanho. Devolve false se não coube.
static bool juntar(char *out, size_t size, const char *format, ...)
{
    size_t used = strlen(out);
    va_list args;
    int written;

    if (used + 1 >= size) return false;
    va_start(args, format);
    written = vsnprintf(out + used, size - used, format, args);
    va_end(args);
    return written >= 0 && (size_t)written < size - used;
}

size_t sv_medicao_linha(char *out, size_t size)
{
    char data[24] = "";
    char causa[40];
    char personagens[64];
    time_t now = time(NULL);
    struct tm *local = localtime(&now);
    bool ok;

    if (size == 0) return 0;
    out[0] = '\0';
    if (local != NULL) strftime(data, sizeof(data), "%Y-%m-%d %H:%M:%S", local);

    snprintf(personagens, sizeof(personagens), "%s", sv_character(sv_duo_player(0)->character)->folder);
    if (sv_run.duo) juntar(personagens, sizeof(personagens), "+%s", sv_character(sv_duo_player(1)->character)->folder);
    causa_texto(causa, sizeof(causa));

    ok = juntar(out, size, "%s,%s,%s,%s,%s,%d,%d,%d,%s", SV_MEDICAO_REGRAS, data, personagens, sv_run.duo ? "dupla" : "solo",
                sv_run_won() ? "sim" : "nao", (int)sv_run.time, sv_run.kills, nivel_maximo(), sv_run.endless ? "sim" : "nao");
    for (int i = 0; i < BOSS_COUNT && ok; i++)
    {
        const MedicaoChefe *c = &chefes[i];

        if (!c->surgiu) ok = juntar(out, size, ",,,,");
        else
        {
            ok = juntar(out, size, ",%.1f,%d,", c->surgiu_em, c->nivel);
            if (ok && c->luta >= 0.0f) ok = juntar(out, size, "%.1f", c->luta);
            if (ok) ok = juntar(out, size, ",%.1f", c->vida_perdida);
        }
    }
    if (ok)
    {
        ok = juntar(out, size, ",%s,%s,", causa, sv_run.bancada ? "sim" : "nao");
        if (ok && sv_run.bancada) ok = juntar(out, size, "%d,%s", sv_run.bancada_act + 1, build_nome[sv_run.bancada_build % SV_BANCADA_BUILDS]);
        else if (ok) ok = juntar(out, size, ",");
        if (ok) ok = juntar(out, size, ",%s", sv_run.cheated ? "sim" : "nao");
    }
    return ok ? strlen(out) : 0;
}

bool sv_medicao_gravar(void)
{
    char line[640];
    FILE *file;
    bool empty;

    if (gravada) return false;
    gravada = true;   // Uma tentativa por partida, deu certo ou não
    if (sv_medicao_linha(line, sizeof(line)) == 0) return false;

    file = fopen(caminho, "a");
    if (file == NULL) return false;
    fseek(file, 0, SEEK_END);
    empty = ftell(file) <= 0;
    if (empty) fprintf(file, "%s\n", sv_medicao_cabecalho());
    fprintf(file, "%s\n", line);
    return fclose(file) == 0;
}
