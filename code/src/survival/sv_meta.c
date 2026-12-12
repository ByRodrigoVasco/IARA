#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "sv_meta.h"

SvMeta sv_meta;

static char meta_path[512] = SV_SAVE_PATH;

const char *sv_meta_path(void)
{
    return meta_path;
}

void sv_meta_set_path(const char *path)
{
    snprintf(meta_path, sizeof(meta_path), "%s", (path != NULL && path[0] != '\0') ? path : SV_SAVE_PATH);
}

static const char *upgrade_keys[UPG_COUNT] = {"vida", "dano", "velocidade", "recarga", "area", "ima", "xp", "armadura", "recomeco"};

void sv_meta_reset(void)
{
    memset(&sv_meta, 0, sizeof(sv_meta));
    sv_meta.version = SV_META_VERSION;   // Um save novo já nasce no formato atual: nada a reembolsar e o legado vazio
}

#define META_COINS_LIMIT 2000000000   // Teto do saldo, para o reembolso nunca estourar o int

// Maior ato que o tempo de um save antigo já provava (os personagens que pediam 7:30, 9:30 e 11:00 não podem sumir)
static int act_from_legacy_seconds(int seconds)
{
    if (seconds >= 660) return 6;
    if (seconds >= 570) return 5;
    if (seconds >= 450) return 4;
    return 0;
}

// Save antigo: devolve tudo o que foi gasto em upgrades e zera os níveis. Acontece uma vez só, porque o arquivo regravado já é da versão nova.
static void migrate_legacy(void)
{
    long long spent = 0;
    long long balance;

    for (int i = 0; i < UPG_COUNT; i++)
    {
        spent += sv_upgrade_legacy_spent((SvUpgradeId)i, sv_meta.upgrades[i]);
        sv_meta.upgrades[i] = 0;
    }
    balance = (long long)sv_meta.coins + spent;
    // O teto só corta o que o reembolso somaria; um saldo que já passava dele fica como estava
    if (balance > META_COINS_LIMIT) balance = sv_meta.coins > META_COINS_LIMIT ? sv_meta.coins : META_COINS_LIMIT;
    sv_meta.refunded = (int)(balance - sv_meta.coins);
    sv_meta.coins = (int)balance;
    if (act_from_legacy_seconds(sv_meta.best_seconds) > sv_meta.best_act) sv_meta.best_act = act_from_legacy_seconds(sv_meta.best_seconds);
    sv_meta.version = SV_META_REFUND_VERSION;
}

bool sv_meta_load(const char *path)
{
    FILE *file = fopen(path, "r");
    char line[128];

    sv_meta_reset();
    if (!file)
    {
        // Uma gravação interrompida deixa o arquivo antigo como cópia de segurança
        char backup[600];

        snprintf(backup, sizeof(backup), "%s.bak", path);
        file = fopen(backup, "r");
    }
    if (!file) return false;

    sv_meta.version = 1;   // Arquivo existente sem "versao" é o formato antigo
    while (fgets(line, sizeof(line), file))
    {
        char *equals = strchr(line, '=');
        int value;

        if (!equals) continue;
        *equals = '\0';
        value = atoi(equals + 1);
        if (value < 0) value = 0;

        if (!strcmp(line, "coins")) sv_meta.coins = value;
        else if (!strcmp(line, "runs")) sv_meta.runs = value;
        else if (!strcmp(line, "wins")) sv_meta.wins = value;
        else if (!strcmp(line, "best_seconds")) sv_meta.best_seconds = value;
        else if (!strcmp(line, "kills")) sv_meta.kills = value;
        else if (!strcmp(line, "best_level")) sv_meta.best_level = value;
        else if (!strcmp(line, "run_kills")) sv_meta.run_kills = value;
        else if (!strcmp(line, "run_bosses")) sv_meta.run_bosses = value;
        else if (!strcmp(line, "versao")) sv_meta.version = value;
        else if (!strcmp(line, "liberados_legado")) sv_meta.legacy_unlocked = (unsigned)atoi(equals + 1) & ((1u << CH_COUNT) - 1u);
        else if (!strcmp(line, "best_act")) sv_meta.best_act = value > 99 ? 99 : value;
        else if (!strcmp(line, "character")) sv_meta.character = value < CH_COUNT ? value : 0;
        else if (!strcmp(line, "character2")) sv_meta.character2 = value < CH_COUNT ? value : 0;
        else
        {
            for (int i = 0; i < UPG_COUNT; i++)
            {
                // O limite certo depende da versão, que pode vir depois no arquivo: aqui só o limite largo (o antigo)
                if (!strcmp(line, upgrade_keys[i])) sv_meta.upgrades[i] = value > 99 ? 99 : value;
            }
        }
    }

    fclose(file);

    if (sv_meta.version < SV_META_REFUND_VERSION)
    {
        migrate_legacy();
    }
    else
    {
        for (int i = 0; i < UPG_COUNT; i++)
        {
            if (sv_meta.upgrades[i] > sv_upgrade_max((SvUpgradeId)i)) sv_meta.upgrades[i] = sv_upgrade_max((SvUpgradeId)i);
        }
    }
    if (sv_meta.version < SV_META_VERSION)
    {
        // Passo 36: quem as regras antigas já liberavam continua liberado. Feito uma vez; o arquivo regravado já é da versão 3
        SvProgress progress = {sv_meta.runs, sv_meta.wins, sv_meta.best_seconds, sv_meta.kills, sv_meta.best_level, sv_meta.run_kills, sv_meta.run_bosses, sv_meta.best_act, 0};

        sv_meta.legacy_unlocked |= sv_legacy_unlocked_mask(progress);
        sv_meta.version = SV_META_VERSION;
        sv_meta.migrated = true;
    }
    return true;
}

static bool write_meta_file(const char *path)
{
    char temp_path[600];
    char backup_path[600];
    FILE *file;

    snprintf(temp_path, sizeof(temp_path), "%s.tmp", path);
    file = fopen(temp_path, "w");
    if (!file) return false;

    fprintf(file, "versao=%d\ncoins=%d\nruns=%d\nwins=%d\nbest_seconds=%d\nkills=%d\ncharacter=%d\n", SV_META_VERSION, sv_meta.coins, sv_meta.runs, sv_meta.wins, sv_meta.best_seconds, sv_meta.kills, sv_meta.character);
    if (sv_meta.character2 != 0) fprintf(file, "character2=%d\n", sv_meta.character2);   // Só o save da dupla usa
    if (sv_meta.legacy_unlocked != 0) fprintf(file, "liberados_legado=%u\n", sv_meta.legacy_unlocked);   // Só quem veio de um save antigo
    for (int i = 0; i < UPG_COUNT; i++) fprintf(file, "%s=%d\n", upgrade_keys[i], sv_meta.upgrades[i]);
    fprintf(file, "best_level=%d\nrun_kills=%d\nrun_bosses=%d\nbest_act=%d\n", sv_meta.best_level, sv_meta.run_kills, sv_meta.run_bosses, sv_meta.best_act);

    if (fclose(file) != 0) return false;

    // Só troca o arquivo antigo quando o novo está completo: o antigo vira cópia de segurança até lá
    snprintf(backup_path, sizeof(backup_path), "%s.bak", path);
    remove(backup_path);
    rename(path, backup_path);
    if (rename(temp_path, path) != 0)
    {
        rename(backup_path, path);
        return false;
    }
    remove(backup_path);
    return true;
}

// Quem chama precisa saber se gravou: sem isso, um disco cheio perderia o progresso em silêncio.
static bool last_save_ok = true;

bool sv_meta_save(const char *path)
{
    last_save_ok = write_meta_file(path);
    return last_save_ok;
}

bool sv_meta_last_save_ok(void)
{
    return last_save_ok;
}

bool sv_meta_buy(SvUpgradeId id)
{
    int cost;

    if (id < 0 || id >= UPG_COUNT) return false;
    cost = sv_upgrade_cost(id, sv_meta.upgrades[id]);
    if (cost < 0 || sv_meta.coins < cost) return false;

    sv_meta.coins -= cost;
    sv_meta.upgrades[id]++;
    return true;
}
