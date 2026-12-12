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
static const AjusteInfo info[AJ_COUNT] = {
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
};

const char *sv_ajuste_key(SvAjusteId id) { return id >= 0 && id < AJ_COUNT ? info[id].key : ""; }
const char *sv_ajuste_label(SvAjusteId id) { return id >= 0 && id < AJ_COUNT ? info[id].label : ""; }
float sv_ajuste_default(SvAjusteId id) { return id >= 0 && id < AJ_COUNT ? info[id].def : 1.0f; }
float sv_ajuste_min(SvAjusteId id) { return id >= 0 && id < AJ_COUNT ? info[id].min : 1.0f; }
float sv_ajuste_max(SvAjusteId id) { return id >= 0 && id < AJ_COUNT ? info[id].max : 1.0f; }
float sv_ajuste_step(SvAjusteId id) { return id >= 0 && id < AJ_COUNT ? info[id].step : 0.05f; }

float sv_ajuste_clamp(SvAjusteId id, float value)
{
    if (id < 0 || id >= AJ_COUNT) return 1.0f;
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
    for (int i = 0; i < AJ_COUNT; i++) current[i] = target[i] = info[i].def;
    memset(rate, 0, sizeof(rate));
}

static void start_local_once(void)
{
    if (local_started) return;
    local_started = true;
    for (int i = 0; i < AJ_COUNT; i++) local_value[i] = info[i].def;
}

void sv_ajustes_data_default(SvAjustesData *out)
{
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
    char key[32];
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
