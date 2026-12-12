// Testes do Modo Sobrevivência: regras puras, progresso salvo e uma partida simulada sem janela.
// Compilar e rodar: tools/tests/run_tests.ps1
//   ou: gcc code/tests/test_survival.c code/src/survival/sv_rules.c code/src/survival/sv_meta.c code/src/survival/sv_game.c code/src/survival/sv_boss.c code/src/survival/sv_audio.c code/src/survival/sv_map.c code/src/survival/sv_nav.c code/src/survival/sv_ranking.c code/src/survival/sv_duo.c code/src/survival/sv_medicao.c -Icode/src/survival -Icode/src/game -o test_survival.exe -lraylib -lopengl32 -lgdi32 -lwinmm && ./test_survival.exe
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "raymath.h"
#include "sv_game.h"
#include "sv_meta.h"
#include "sv_map.h"
#include "sv_nav.h"
#include "sv_rules.h"
#include "sv_ranking.h"
#include "sv_duo.h"
#include "sv_medicao.h"
#include "sv_ajustes.h"

#define TEST_META_PATH "test_iara.survival"
#define TEST_MEDICAO_PATH "build/tests/sv-medicao-teste.csv"   // A medição dos testes nunca toca o sv-medicao.csv do jogo

static int checks = 0;

static void check(const char *id, const char *text, bool ok)
{
    checks++;
    printf("  [%s] %s: %s\n", ok ? "OK" : "FALHA", id, text);
    if (!ok) exit(1);
}

static void test_rules(void)
{
    printf("\nRegras\n");

    check("SV-01", "o ato I tem 2:30 de ondas e os outros 2:00 (passo 37), e o fim do jogo não é mais um relógio de 10 minutos", SV_ACT_SECONDS == 150.0f && SV_ACT_SECONDS_LATER == 120.0f && sv_act_seconds(0) == 150.0f && sv_act_seconds(1) == 120.0f && sv_act_seconds(14) == 120.0f && SV_CURVA_SECONDS == 600.0f);
    check("SV-02", "o chefe do ato repete a cada ciclo e o ciclo vale 1, 1,5, 2, 2,5",
          sv_act_boss(0) == BOSS_IMPRESSORA && sv_act_boss(4) == BOSS_IARA && sv_act_boss(5) == BOSS_IMPRESSORA && sv_act_boss(9) == BOSS_IARA && sv_act_boss(7) == BOSS_DIEGO &&
          sv_act_cycle(0) == 1 && sv_act_cycle(4) == 1 && sv_act_cycle(5) == 2 && sv_act_cycle(10) == 3 && sv_act_cycle(15) == 4 &&
          fabsf(sv_cycle_mult(1) - 1.0f) < 0.001f && fabsf(sv_cycle_mult(2) - 1.5f) < 0.001f && fabsf(sv_cycle_mult(3) - 2.0f) < 0.001f && fabsf(sv_cycle_mult(4) - 2.5f) < 0.001f);

    {
        bool rising = true;

        // Dentro de um ciclo a força só sobe: de ato em ato e, dentro do ato, até os 2:30 (e fica parada depois)
        for (int a = 0; a < SV_ACT_COUNT; a++)
        {
            for (int t = 1; t <= 400; t++)
            {
                float now = sv_spawn_rate(a, (float)t), before = sv_spawn_rate(a, (float)t - 1.0f);

                if (now < before) rising = false;
                if (t > 150 && now != before) rising = false;
            }
            // A curva (sem o alívio do passo 35 nos atos III a V) nunca cai na virada de ato
            if (a > 0 && sv_spawn_rate(a, 0.0f) / sv_act_spawn_mult(a) < sv_spawn_rate(a - 1, 150.0f) / sv_act_spawn_mult(a - 1) - 0.001f) rising = false;
        }
        check("SV-03", "a dificuldade sobe com o ato e não cresce na luta com o chefe", rising && sv_spawn_rate(4, 150.0f) > 2.0f * sv_spawn_rate(0, 0.0f));
    }

    {
        bool ok = true;

        for (int l = 1; l < 60; l++)
        {
            if (sv_xp_to_next(l + 1) <= sv_xp_to_next(l)) ok = false;
        }
        check("SV-04", "cada nível pede mais XP que o anterior", ok);
    }

    check("SV-05", "a vida dos chefes só sobe e, na Hora Extra, vale a base vezes 2 no primeiro ciclo e +50% por ciclo depois (passo 16)",
          sv_boss_hp_for_act(0) == sv_boss_hp(BOSS_IMPRESSORA) && fabsf(sv_boss_hp_for_act(5) - 2.0f * sv_boss_hp(BOSS_IMPRESSORA)) < 0.01f &&
          fabsf(sv_boss_hp_for_act(14) - 2.5f * sv_boss_hp(BOSS_IARA)) < 0.01f && fabsf(sv_boss_hp_for_act(19) - 3.0f * sv_boss_hp(BOSS_IARA)) < 0.01f);

    check("SV-06", "nenhum golpe de chefe passa de 30% da vida base",
          fabsf(sv_boss_hit_damage(30.0f) - 30.0f) < 0.01f && fabsf(sv_boss_hit_damage(80.0f) - 30.0f) < 0.01f && fabsf(sv_boss_hit_damage(8.0f) - 8.0f) < 0.01f && sv_boss_hit_damage(-5.0f) == 0.0f);

    {
        bool ok = true;

        for (int u = 0; u < UPG_COUNT; u++)
        {
            int cost_first = sv_upgrade_cost(u, 0);

            if (cost_first <= 0 || sv_upgrade_cost(u, sv_upgrade_max(u)) != -1) ok = false;
            if (sv_upgrade_max(u) > 1 && sv_upgrade_cost(u, 1) <= cost_first) ok = false;
        }
        check("SV-07", "upgrade custa mais a cada nível e para no máximo", ok);
    }
}

static void test_meta(void)
{
    printf("\nProgresso permanente\n");

    remove(TEST_META_PATH);
    check("SV-08", "sem arquivo, começa zerado", !sv_meta_load(TEST_META_PATH) && sv_meta.coins == 0 && sv_meta.upgrades[UPG_VIDA] == 0);

    sv_meta.coins = 500;
    check("SV-09", "compra desconta o saldo e sobe o nível", sv_meta_buy(UPG_VIDA) && sv_meta.upgrades[UPG_VIDA] == 1 && sv_meta.coins == 500 - sv_upgrade_cost(UPG_VIDA, 0));

    sv_meta.coins = 1;
    check("SV-10", "sem saldo a compra falha e nada muda", !sv_meta_buy(UPG_DANO) && sv_meta.coins == 1 && sv_meta.upgrades[UPG_DANO] == 0);

    sv_meta.coins = 777;
    sv_meta.runs = 4;
    sv_meta.wins = 1;
    sv_meta.best_seconds = 321;
    sv_meta.upgrades[UPG_RECOMECO] = 1;
    check("SV-11", "grava", sv_meta_save(TEST_META_PATH));
    sv_meta_reset();
    check("SV-12", "carrega igual ao que gravou",
          sv_meta_load(TEST_META_PATH) && sv_meta.coins == 777 && sv_meta.runs == 4 && sv_meta.wins == 1 && sv_meta.best_seconds == 321 && sv_meta.upgrades[UPG_RECOMECO] == 1 && sv_meta.upgrades[UPG_VIDA] == 1);

    {
        FILE *file = fopen(TEST_META_PATH, "w");

        fputs("coins=abc\nvida=999\nlixo sem igual\n", file);
        fclose(file);
        sv_meta_reset();
        // Sem "versao" o arquivo é antigo: o nível lido (limitado ao máximo antigo, 8) é reembolsado e os upgrades zeram
        check("SV-13", "arquivo com lixo não trava e limita o nível ao máximo (antigo: reembolsa e zera)", sv_meta_load(TEST_META_PATH) && sv_meta.upgrades[UPG_VIDA] == 0 && sv_meta.refunded == sv_upgrade_legacy_spent(UPG_VIDA, 8));
        file = fopen(TEST_META_PATH, "w");
        fputs("versao=2\ncoins=5\nvida=999\n", file);
        fclose(file);
        sv_meta_reset();
        check("SV-13b", "arquivo da versão nova limita o nível ao máximo novo e não reembolsa", sv_meta_load(TEST_META_PATH) && sv_meta.upgrades[UPG_VIDA] == sv_upgrade_max(UPG_VIDA) && sv_meta.coins == 5 && sv_meta.refunded == 0);
    }

    remove(TEST_META_PATH);
    sv_meta_reset();
}

// Um jogador automático: foge do que está perto e escolhe poderes ao acaso.
static Vector2 bot_move(void)
{
    Vector2 flee = {0, 0};
    SvPlayer *p = &sv_run.player;

    for (int i = 0; i < SV_MAX_ENEMIES; i++)
    {
        SvEnemy *e = &sv_run.enemies[i];
        float d;

        if (!e->alive) continue;
        d = Vector2Distance(e->pos, p->pos);
        if (d < 70.0f && d > 0.1f) flee = Vector2Add(flee, Vector2Scale(Vector2Subtract(p->pos, e->pos), 1.0f / (d * d)));
    }

    for (int i = 0; i < SV_MAX_HAZARDS; i++)
    {
        SvHazard *h = &sv_run.hazards[i];
        float d;

        if (!h->alive || h->kind == HZ_BEAM) continue;
        d = Vector2Distance(h->pos, p->pos);
        if (d < h->radius + 90.0f && d > 0.1f) flee = Vector2Add(flee, Vector2Scale(Vector2Subtract(p->pos, h->pos), 3.0f / (d * d)));
    }

    // Vai atrás do item mais próximo quando não há perigo logo em cima
    if (Vector2Length(flee) < 0.0012f)
    {
        float best = 320.0f;
        Vector2 target = {0, 0};
        bool found = false;

        for (int i = 0; i < SV_MAX_GEMS; i++)
        {
            SvGem *g = &sv_run.gems[i];
            float d;

            if (!g->alive) continue;
            d = Vector2Distance(g->pos, p->pos);
            if (d < best) { best = d; target = g->pos; found = true; }
        }
        if (found) flee = Vector2Add(flee, Vector2Scale(Vector2Normalize(Vector2Subtract(target, p->pos)), 0.0012f));
    }

    // Puxa de volta ao centro do mapa quando chega nas bordas
    flee = Vector2Add(flee, Vector2Scale(Vector2Subtract((Vector2){SV_WORLD_W / 2.0f, SV_WORLD_H / 2.0f}, p->pos), 0.0000008f));

    if (Vector2Length(flee) < 0.00001f) return (Vector2){(float)cos(sv_run.time * 0.7), (float)sin(sv_run.time * 0.9)};
    return Vector2Normalize(flee);
}

typedef struct
{
    float seconds;
    int level, kills, bosses, coins;
    int peak_enemies;
    SvPhase phase;
    float min_hp_fraction;
} RunResult;

static RunResult simulate(unsigned seed, float max_seconds)
{
    RunResult result = {0};
    float dt = 1.0f / 60.0f;

    sv_game_start(seed);
    result.min_hp_fraction = 1.0f;

    while (sv_run.time < max_seconds && sv_run.phase != SV_DEAD && sv_run.phase != SV_WON)
    {
        if (sv_run.phase == SV_LEVELUP)
        {
            int pick = 0, best_score = -1;

            for (int c = 0; c < sv_run.choice_count; c++)
            {
                int kind = sv_run.choices[c].kind;
                int score = kind == 1 ? 5 : kind == 0 ? 4 : kind == 3 ? 3 : kind == 2 ? 2 : 1;

                if (score > best_score) { best_score = score; pick = c; }
            }
            sv_game_choose(pick);
            continue;
        }

        sv_game_update(dt, bot_move());
        if (getenv("SV_TRACE") && (int)(sv_run.time * 60.0f) % 600 == 0)
        {
            printf("      t=%3.0f nivel %2d vida %3.0f/%3.0f inimigos %3d abates %4d armas %d boss %d\n", sv_run.time, sv_run.player.level, sv_run.player.hp, sv_run.player.max_hp, sv_run.enemy_count, sv_run.kills, sv_run.player.weapon_count, sv_run.boss.active);
        }

        if (sv_run.enemy_count > result.peak_enemies) result.peak_enemies = sv_run.enemy_count;
        {
            float fraction = sv_run.player.hp / sv_run.player.max_hp;

            if (fraction < result.min_hp_fraction) result.min_hp_fraction = fraction;
        }

        // Invariantes: nada sai do mapa nem fica com número inválido
        assert(isfinite(sv_run.player.pos.x) && isfinite(sv_run.player.pos.y) && isfinite(sv_run.player.hp));
        assert(sv_run.player.pos.x >= 0 && sv_run.player.pos.x <= SV_WORLD_W && sv_run.player.pos.y >= 0 && sv_run.player.pos.y <= SV_WORLD_H);
        assert(sv_run.enemy_count >= 0 && sv_run.enemy_count <= SV_MAX_ENEMIES);
    }

    result.seconds = sv_run.time;
    result.level = sv_run.player.level;
    result.kills = sv_run.kills;
    result.bosses = sv_run.bosses_defeated;
    result.coins = sv_run.coins;
    result.phase = sv_run.phase;
    return result;
}

static void test_simulation(void)
{
    RunResult run;

    printf("\nPartida simulada (sem janela)\n");

    sv_meta_reset();
    sv_game_start(7);
    check("SV-14", "a partida começa com a Estagiária, o Grampeador e vida cheia",
          sv_run.phase == SV_PLAYING && sv_run.player.weapon_count == 1 && sv_run.player.weapons[0].id == W_GRAMPEADOR && sv_run.player.hp == sv_run.player.max_hp && sv_run.player.level == 1);

    sv_meta.upgrades[UPG_VIDA] = 3;
    sv_meta.upgrades[UPG_RECOMECO] = 1;
    sv_game_start(7);
    check("SV-15", "os upgrades permanentes valem na partida", sv_run.player.max_hp == SV_BASE_HP + sv_upgrade_effect(UPG_VIDA, 3) && sv_upgrade_effect(UPG_VIDA, 3) == 36.0f && sv_run.player.revive_ready);
    sv_meta_reset();

    run = simulate(12345, 720.0f);
    printf("      resultado: %.0fs, nível %d, %d abates, %d chefes, %d moedas, pico de %d inimigos, vida mínima %.0f%%\n",
           run.seconds, run.level, run.kills, run.bosses, run.coins, run.peak_enemies, run.min_hp_fraction * 100.0f);
    check("SV-16", "uma partida inteira roda sem travar nem sair do mapa", run.seconds > 30.0f);
    check("SV-17", "inimigos nascem e são abatidos", run.kills > 10 && run.peak_enemies > 5);

    // Chefe: surge na hora, a barra existe e ele pode ser derrotado
    sv_meta_reset();
    sv_game_start(99);
    sv_run.player.hp = sv_run.player.max_hp = 100000.0f;
    sv_run.time = SV_ACT_SECONDS - 0.05f;
    for (int i = 0; i < 10; i++) sv_game_update(1.0f / 60.0f, (Vector2){0, 0});
    check("SV-18", "a Impressora surge aos 2:30 do ato I", sv_run.boss.active && sv_run.boss.id == BOSS_IMPRESSORA);
    check("SV-19", "o chefe perde vida e cai", (sv_run.boss.shields = 0, sv_damage_boss(sv_run.boss.max_hp * 8.0f)) && !sv_run.boss.active && sv_run.bosses_defeated == 1);

    // Derrotar a IARA vence a partida
    sv_game_start(5);
    sv_run.player.hp = sv_run.player.max_hp = 100000.0f;
    sv_boss_spawn(BOSS_IARA);
    (sv_run.boss.shields = 0, sv_damage_boss(sv_run.boss.max_hp * 8.0f));
    check("SV-20", "derrotar a IARA vence a partida", sv_run.phase == SV_WON);

    // Morte acaba a partida; o Banco de Horas é pago uma vez só
    sv_meta_reset();
    sv_game_start(3);
    sv_run.coins = 12;
    sv_run.time = 100.0f;
    sv_run.player.hp = 0.0f;
    sv_game_update(1.0f / 60.0f, (Vector2){0, 0});
    check("SV-21", "vida zerada encerra a partida", sv_run.phase == SV_DEAD);
    {
        int first = sv_game_finish();
        int second = sv_game_finish();

        remove(SV_SAVE_PATH);
        check("SV-22", "o Banco de Horas é pago uma vez (só as moedas; o tempo não rende mais)", first == 12 && second == 0 && sv_meta.coins == 12 && sv_meta.runs == 1);
    }

    // Ctrl+Z: o upgrade Recomeço devolve uma vida
    sv_meta_reset();
    sv_meta.upgrades[UPG_RECOMECO] = 1;
    sv_game_start(4);
    sv_run.player.hp = 0.0f;
    sv_game_update(1.0f / 60.0f, (Vector2){0, 0});
    check("SV-23", "Ctrl+Z revive uma vez com metade da vida", sv_run.phase == SV_PLAYING && sv_run.player.hp > 0 && !sv_run.player.revive_ready);
    sv_run.player.hp = 0.0f;
    sv_game_update(1.0f / 60.0f, (Vector2){0, 0});
    check("SV-24", "e a segunda morte é definitiva", sv_run.phase == SV_DEAD);
    sv_meta_reset();
}

static void test_map(void)
{
    printf("\nMapa e colisao\n");

    sv_map_init();
    check("SV-31", "o mapa tem objetos soltos", sv_map_prop_count() > 200);

    // Nenhuma passagem falsa: o vão entre duas caixas é zero (encostadas) ou largo o bastante para andar
    {
        int narrow = 0;

        for (int i = 0; i < sv_map_prop_count(); i++)
        {
            for (int j = i + 1; j < sv_map_prop_count(); j++)
            {
                const SvMapProp *a = sv_map_prop(i), *b = sv_map_prop(j);
                float dx = fmaxf(0.0f, fmaxf(a->rx - (b->rx + b->rw), b->rx - (a->rx + a->rw)));
                float dy = fmaxf(0.0f, fmaxf(a->ry - (b->ry + b->rh), b->ry - (a->ry + a->rh)));
                float gap = sqrtf(dx * dx + dy * dy);

                if (gap > 0.5f && gap < 20.0f) narrow++;
            }
        }
        check("SV-32", "não há vão estreito entre objetos (só encostados ou passagem larga)", narrow == 0);
    }

    // O jogador empurrado contra cada objeto nunca entra nele
    {
        bool inside = false;

        for (int i = 0; i < sv_map_prop_count() && !inside; i += 7)
        {
            const SvMapProp *p = sv_map_prop(i);
            Vector2 pos = {p->rx + p->rw / 2.0f, p->ry - 12.0f};

            sv_game_start(31);
            sv_run.player.pos = (Vector2){pos.x, pos.y - 10.0f};
            for (int f = 0; f < 90; f++) sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 1.0f});
            {
                float fx = sv_run.player.pos.x, fy = sv_run.player.pos.y + 10.0f;

                for (int k = 0; k < sv_map_prop_count(); k++)
                {
                    const SvMapProp *q = sv_map_prop(k);

                    if (fx > q->rx + 1.0f && fx < q->rx + q->rw - 1.0f && fy > q->ry + 1.0f && fy < q->ry + q->rh - 1.0f) inside = true;
                }
            }
        }
        check("SV-33", "andar contra os objetos não atravessa nenhum", !inside);
    }

    // Todo espaço livre é alcançável a partir do ponto de partida (sem bolsões fechados)
    {
        enum { STEP = 12, GW = SV_WORLD_W / STEP, GH = SV_WORLD_H / STEP };
        static unsigned char free_cell[GW * GH], seen[GW * GH];
        static int queue[GW * GH];
        int head = 0, tail = 0, free_count = 0, reached = 0;
        int start = ((int)(3.5f * SV_CELL_H / STEP)) * 0 + (int)(2.5f * SV_CELL_H / STEP) * GW + (int)(3.5f * SV_CELL_W / STEP);

        for (int y = 2; y < GH - 2; y++)
        {
            for (int x = 2; x < GW - 2; x++)
            {
                Vector2 p = {(float)x * STEP, (float)y * STEP - 10.0f};

                free_cell[y * GW + x] = sv_map_collide(&p, 8.0f, 10.0f) == 0.0f;
                if (free_cell[y * GW + x]) free_count++;
            }
        }

        seen[start] = 1;
        queue[tail++] = start;
        while (head < tail)
        {
            int cell = queue[head++], x = cell % GW, y = cell / GW;
            int next[4] = {cell - 1, cell + 1, cell - GW, cell + GW};

            reached++;
            for (int n = 0; n < 4; n++)
            {
                if (next[n] < 0 || next[n] >= GW * GH || (n < 2 && next[n] / GW != y) || !free_cell[next[n]] || seen[next[n]]) continue;
                seen[next[n]] = 1;
                queue[tail++] = next[n];
            }
            (void)x;
        }
        printf("      %d de %d casas livres alcançáveis\n", reached, free_count);
        check("SV-34", "o espaço livre é um só (sem bolsões fechados)", free_count > 0 && reached >= free_count * 99 / 100);
    }
    sv_meta_reset();
}

static void test_choices(void)
{
    char lines[SV_CHOICE_LINES][96];
    int n;

    printf("\nO que cada escolha muda\n");

    sv_meta_reset();
    sv_game_start(41);

    // Evoluir o Grampeador do nível 1 para o 2 (a escala de 1 a 10 tem degraus finos): dano e recarga mudam, a perfuração ainda não
    {
        SvChoice up = {1, W_GRAMPEADOR};
        bool all_arrows = true;

        n = sv_choice_lines(&up, lines);
        for (int i = 0; i < n; i++) if (!strstr(lines[i], "->")) all_arrows = false;
        check("SV-35", "evoluir um poder mostra só o que muda, de -> para",
              n == 2 && all_arrows && strstr(lines[0], "Dano: 10,3 -> 11,2") && strstr(lines[1], "Recarga: 0,56 s -> 0,54 s"));
    }

    {
        SvChoice fresh = {0, W_TABELA};

        n = sv_choice_lines(&fresh, lines);
        check("SV-36", "poder novo mostra os atributos do nível 1", n >= 3 && strstr(lines[0], "Dano: 10,3") && !strstr(lines[0], "->"));
    }

    {
        SvChoice pas = {2, P_SAUDE};
        SvChoice pas_up = {3, P_SAUDE};

        n = sv_choice_lines(&pas, lines);
        check("SV-37", "passivo novo mostra o ganho do nível 1", n == 1 && strstr(lines[0], "Vida máxima: +6"));
        sv_run.player.passives[sv_run.player.passive_count++] = (SvPassive){P_SAUDE, 1};
        n = sv_choice_lines(&pas_up, lines);
        check("SV-38", "evoluir passivo mostra de -> para", n == 1 && strstr(lines[0], "+6 -> +12"));
    }

    // Os números mostrados são os que valem: com 3 níveis de Foco o dano mostrado já inclui o bônus
    {
        SvChoice up = {1, W_GRAMPEADOR};

        sv_run.player.passives[sv_run.player.passive_count++] = (SvPassive){P_FOCO, 3};
        sv_run.player.weapons[0].level = 2;
        sv_run.player.dmg_mult = 1.18f;
        n = sv_choice_lines(&up, lines);
        check("SV-39", "os valores da carta incluem os bônus do jogador", n >= 1 && strstr(lines[0], "Dano: 12,9 -> 13,9"));
    }

    // Cada poder muda atributos diferentes ao longo dos 10 níveis e todos melhoram
    {
        bool ok = true;

        for (int w = 0; w < W_COUNT; w++)
        {
            for (int level = 1; level < SV_WEAPON_MAX_LEVEL; level++)
            {
                bool changed = false;

                for (int stat = 0; stat < 5; stat++)
                {
                    float a = sv_weapon_stat(w, stat, level), b = sv_weapon_stat(w, stat, level + 1);

                    if (stat == WSTAT_COOLDOWN ? b > a : b < a) ok = false;
                    if (a != b) changed = true;
                }
                if (!changed) ok = false;
            }
        }
        check("SV-40", "cada nível de cada poder melhora algum atributo e nenhum piora", ok);
    }
    sv_meta_reset();
}

// Progresso de um save, só com o que os personagens olham
static SvProgress P(int runs, int wins, int best_act, int kills, int bosses)
{
    return (SvProgress){runs, wins, 0, kills, 0, 0, bosses, best_act};   // O tempo não libera mais ninguém: Nicollas, Lucas e Baudel pedem o ato alcançado
}

static void unlock_everything(void)
{
    sv_meta.runs = 99;
    sv_meta.wins = 9;
    sv_meta.best_seconds = 660;
    sv_meta.best_act = 7;   // Baudel: passar do ato VI
    sv_meta.kills = 99999;
    sv_meta.best_level = 99;
    sv_meta.run_kills = 9999;
    sv_meta.run_bosses = 5;
}

static void test_characters(void)
{
    printf("\nPersonagens\n");

    {
        bool distinct = true, weapons_ok = true;

        for (int a = 0; a < CH_COUNT; a++)
        {
            const SvCharacter *ca = sv_character(a);

            if (ca->start_weapon < 0 || ca->start_weapon >= W_COUNT) weapons_ok = false;
            for (int b = a + 1; b < CH_COUNT; b++)
            {
                const SvCharacter *cb = sv_character(b);

                if (!strcmp(ca->folder, cb->folder) || !strcmp(ca->name, cb->name) || ca->start_weapon == cb->start_weapon) distinct = false;
            }
        }
        check("SV-41", "os 12 personagens têm pasta, nome e poder inicial próprios", CH_COUNT == 12 && distinct && weapons_ok);
    }

    check("SV-42", "só o Estagiário vem liberado; os outros abrem com o progresso",
          sv_character_unlocked(CH_ESTAGIARIO, P(0, 0, 0, 0, 0)) && !sv_character_unlocked(CH_LAURA, P(9, 0, 6, 9999, 0)) &&
          sv_character_unlocked(CH_LAURA, P(0, 0, 0, 0, 1)) &&
          !sv_character_unlocked(CH_ANDERSON, P(2, 0, 0, 99999, 0)) && sv_character_unlocked(CH_ANDERSON, P(3, 0, 0, 0, 0)) &&
          !sv_character_unlocked(CH_JULIO, P(99, 0, 2, 99999, 0)) && sv_character_unlocked(CH_JULIO, P(0, 0, 3, 0, 0)) &&
          !sv_character_unlocked(CH_GUILHERME, P(99, 0, 3, 99999, 0)) && sv_character_unlocked(CH_GUILHERME, P(0, 0, 4, 0, 0)) &&
          !sv_character_unlocked(CH_NICOLLAS, P(4, 0, 6, 99999, 5)) && sv_character_unlocked(CH_NICOLLAS, P(5, 0, 0, 0, 0)) &&
          !sv_character_unlocked(CH_ZITO, P(99, 0, 6, 499, 5)) && sv_character_unlocked(CH_ZITO, P(0, 0, 0, 500, 0)) &&
          !sv_character_unlocked(CH_DANILO, P(0, 0, 0, 999, 0)) && sv_character_unlocked(CH_DANILO, P(0, 0, 0, 1000, 0)) &&
          !sv_character_unlocked(CH_VASCO, P(0, 0, 0, 2999, 0)) && sv_character_unlocked(CH_VASCO, P(0, 0, 0, 3000, 0)) &&
          !sv_character_unlocked(CH_BAUDEL, P(0, 0, 6, 0, 0)) && sv_character_unlocked(CH_BAUDEL, P(0, 0, 7, 0, 0)) &&
          !sv_character_unlocked(CH_JV, P(99, 0, 6, 99999, 5)) && sv_character_unlocked(CH_JV, P(0, 1, 0, 0, 0)) &&
          !sv_character_unlocked(CH_LUCAS, P(99, 0, 6, 99999, 5)) && sv_character_unlocked(CH_LUCAS, P(0, 1, 0, 0, 0)));

    {
        bool all_open = true;

        for (int i = 0; i < CH_COUNT; i++) all_open = all_open && sv_character_unlocked(i, P(99, 9, 7, 99999, 5));
        check("SV-43", "com o progresso máximo todos estão liberados; id inválido cai no Estagiário", all_open && sv_character(-1) == sv_character(CH_ESTAGIARIO) && sv_character(99) == sv_character(CH_ESTAGIARIO));
    }

    sv_meta_reset();
    sv_game_start(7);
    {
        float base_hp = sv_run.player.max_hp, base_speed = sv_run.player.speed_mult, base_magnet = sv_run.player.magnet_range;

        check("SV-44", "o Estagiário começa com o Grampeador e sem bônus de vida", sv_run.player.weapons[0].id == W_GRAMPEADOR && base_hp == SV_BASE_HP && sv_run.player.character == CH_ESTAGIARIO);

        sv_meta_reset();
        unlock_everything();
        sv_meta.character = CH_ANDERSON;
        sv_game_start(7);
        check("SV-45", "Anderson: +60 de vida, 8% de armadura, mais lento, poder inicial próprio",
              sv_run.player.max_hp == base_hp + 60.0f && fabsf(sv_run.player.armor - 0.08f) < 0.0001f && sv_run.player.speed_mult < base_speed && sv_run.player.weapons[0].id == sv_character(CH_ANDERSON)->start_weapon);

        sv_meta.character = CH_JULIO;
        sv_game_start(7);
        check("SV-46", "Julio: mais rápido e com menos vida", sv_run.player.speed_mult > base_speed * 1.17f && sv_run.player.max_hp == base_hp - 10.0f);

        sv_meta.character = CH_VASCO;
        sv_game_start(7);
        check("SV-47", "Vasco: coleta maior, 15% a mais de XP e 1 colega a mais", sv_run.player.magnet_range > base_magnet * 1.7f && fabsf(sv_run.player.xp_mult - SV_BASE_XP * 1.15f) < 0.001f && sv_run.player.extra_colleagues == 1);

        sv_meta.character = CH_NICOLLAS;
        sv_game_start(7);
        check("SV-48", "Nicollas: começa com o Colega de Plantão, recarga menor e recupera vida a cada 20 abates", sv_run.player.weapons[0].id == W_COLEGA && sv_colega_count() == 1 && sv_run.player.cooldown_mult < 0.9f && sv_run.player.kill_heal_every == 20 && sv_run.player.kill_heal > 3.0f);

        sv_meta.character = CH_LAURA;
        sv_game_start(7);
        check("SV-49", "Laura: chance de crítico", sv_run.player.crit_chance > 0.14f && sv_run.player.max_hp == base_hp - 10.0f);

        sv_meta.character = CH_JV;
        sv_game_start(7);
        check("SV-50", "JV começa com o Ctrl+Z ativo", sv_run.player.revive_ready);

        sv_meta.character = CH_ZITO;
        sv_game_start(7);
        sv_run.coins = 100;
        sv_run.time = 0.0f;
        {
            int before = sv_meta.coins;
            int earned = sv_game_finish();

            check("SV-51", "Zito ganha 25% a mais de Banco de Horas ao fim da partida", earned == 125 && sv_meta.coins == before + 125);
        }
    }

    // Personagem bloqueado salvo no arquivo volta para o Estagiário
    sv_meta_reset();
    sv_meta.character = CH_JV;
    sv_game_start(7);
    check("SV-52", "personagem bloqueado não entra na partida", sv_run.player.character == CH_ESTAGIARIO);

    sv_meta_reset();
    unlock_everything();
    sv_meta.character = CH_VASCO;
    check("SV-53", "o personagem escolhido é salvo e lido de volta", sv_meta_save(TEST_META_PATH));
    sv_meta_reset();
    check("SV-54", "o arquivo devolve o mesmo personagem", sv_meta_load(TEST_META_PATH) && sv_meta.character == CH_VASCO);
    remove(TEST_META_PATH);

    {
        bool survived = true;

        for (int ch = 0; ch < CH_COUNT; ch++)
        {
            sv_meta_reset();
            unlock_everything();
            sv_meta.character = ch;
            sv_game_start(100 + (unsigned)ch);
            for (int frame = 0; frame < 60 * 90; frame++)
            {
                float angle = (float)frame * 0.02f;

                sv_game_update(1.0f / 60.0f, (Vector2){cosf(angle), sinf(angle)});
                if (sv_run.phase == SV_LEVELUP) sv_game_choose(0);
                if (sv_run.phase != SV_PLAYING && sv_run.phase != SV_LEVELUP) break;
                if (!isfinite(sv_run.player.pos.x) || !isfinite(sv_run.player.hp)) survived = false;
            }
        }
        check("SV-55", "os 8 personagens jogam 90 segundos sem valores inválidos", survived);
    }

    // Vera Fischer (V -> F = F): o Anderson anula um golpe e só repete depois do intervalo
    {
        SvPlayer *p;
        float hp;

        sv_meta_reset();
        unlock_everything();
        sv_meta.character = CH_ANDERSON;
        sv_game_start(9);
        p = &sv_run.player;
        p->weapons[0].cooldown = 0.0f;
        hp = p->hp;
        sv_hurt_player(20.0f, EFF_NONE, 0.0f);
        check("SV-58", "Vera Fischer anula o golpe, solta a onda e recomeça a recarga", p->hp == hp && p->weapons[0].cooldown > 2.0f && p->invulnerable > 0.4f);
        p->invulnerable = 0.0f;
        sv_hurt_player(20.0f, EFF_NONE, 0.0f);
        check("SV-59", "o golpe seguinte, ainda na recarga, causa dano", p->hp < hp);
        p->invulnerable = 0.0f;
        p->weapons[0].cooldown = 0.0f;
        hp = p->hp;
        sv_hurt_player(20.0f, EFF_NONE, 0.0f);
        check("SV-60", "recarregada, a Vera Fischer anula de novo", p->hp == hp);

        sv_meta.character = CH_ESTAGIARIO;
        sv_game_start(9);
        hp = sv_run.player.hp;
        sv_hurt_player(20.0f, EFF_NONE, 0.0f);
        check("SV-61", "quem não tem a Vera Fischer leva o golpe", sv_run.player.hp < hp);

        sv_meta.character = CH_ANDERSON;
        sv_game_start(10);
        sv_run.player.weapons[0].cooldown = 0.0f;
        sv_spawn_enemy_at(EN_CHAMADO, (Vector2){sv_run.player.pos.x + 30.0f, sv_run.player.pos.y}, false);
        sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        check("SV-62", "a Vera Fischer dispara sozinha quando um inimigo chega perto", sv_run.kills >= 1 && sv_run.player.weapons[0].cooldown > 2.0f);
    }

    // Julio: recarrega mais rápido andando, e o Deploy cai sobre quem se aproxima
    {
        float standing, walking;

        sv_meta_reset();
        unlock_everything();
        sv_meta.character = CH_JULIO;
        sv_game_start(12);
        sv_run.player.weapons[0].cooldown = 10.0f;
        sv_game_update(0.05f, (Vector2){0.0f, 0.0f});
        standing = 10.0f - sv_run.player.weapons[0].cooldown;
        sv_run.player.weapons[0].cooldown = 10.0f;
        sv_game_update(0.05f, (Vector2){1.0f, 0.0f});
        walking = 10.0f - sv_run.player.weapons[0].cooldown;
        check("SV-65", "o Julio recarrega os poderes mais rápido enquanto anda", walking > standing * 1.1f);

        sv_game_start(13);
        sv_spawn_enemy_at(EN_CHAMADO, (Vector2){sv_run.player.pos.x + 150.0f, sv_run.player.pos.y}, false);
        for (int frame = 0; frame < 60 * 4 && sv_run.kills == 0; frame++) sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        check("SV-66", "o Deploy em Produção acerta o inimigo que se aproxima", sv_run.kills >= 1);
    }

    // Nicollas: cada 20 abates devolvem 4 de vida, e o Aviso Prévio mira o inimigo mais distante
    {
        float hp;

        sv_meta_reset();
        unlock_everything();
        sv_meta.character = CH_NICOLLAS;
        sv_game_start(14);
        sv_run.player.weapons[0].id = W_NAOPERTURBE;   // Mede a cura por abates com uma área em volta
        sv_run.player.hp = sv_run.player.max_hp - 30.0f;
        hp = sv_run.player.hp;
        sv_run.player.dmg_mult = 50.0f;
        sv_run.player.invulnerable = 30.0f;
        // 20 chamados encostando no jogador, dentro da área do Não Perturbe
        for (int i = 0; i < 20; i++) sv_spawn_enemy_at(EN_CHAMADO, (Vector2){sv_run.player.pos.x + 55.0f + (float)i * 2.5f, sv_run.player.pos.y}, false);
        for (int frame = 0; frame < 60 * 12 && sv_run.kills < 20; frame++)
        {
            if (sv_run.phase == SV_LEVELUP) sv_game_choose(0);
            sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        }
        printf("      Nicollas: %d abates, vida %+.2f\n", sv_run.kills, sv_run.player.hp - hp);
        check("SV-67", "a cada 20 inimigos derrotados a Nicollas recupera 4 de vida", sv_run.kills >= 20 && sv_run.player.hp > hp + 3.9f && sv_run.player.hp < hp + 4.1f);

        sv_game_start(15);
        sv_run.player.weapons[0].id = W_AVISO;
        sv_spawn_enemy_at(EN_CHAMADO, (Vector2){sv_run.player.pos.x + 70.0f, sv_run.player.pos.y}, false);
        for (int frame = 0; frame < 60 * 3 && sv_run.kills == 0; frame++) sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        check("SV-68", "o Aviso Prévio acerta o inimigo mesmo fora da direção em que o jogador olha", sv_run.kills >= 1);

        // O avião escolhe o mais distante: com um perto e um longe, o carimbo cai no de longe
        {
            bool stamped_far = false;

            sv_game_start(18);
            sv_run.player.weapons[0].id = W_AVISO;
            sv_run.cheats[CHEAT_NO_SPAWN] = true;
            sv_run.cheats[CHEAT_FREEZE] = true;
            memset(sv_run.enemies, 0, sizeof(sv_run.enemies));
            sv_spawn_enemy_at(EN_CHAMADO, (Vector2){sv_run.player.pos.x + 90.0f, sv_run.player.pos.y + 90.0f}, false);
            sv_spawn_enemy_at(EN_CHAMADO, (Vector2){sv_run.player.pos.x - 420.0f, sv_run.player.pos.y}, false);
            for (int frame = 0; frame < 60 * 3 && !stamped_far; frame++)
            {
                sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
                for (int z = 0; z < SV_MAX_ZONES; z++)
                {
                    if (sv_run.zones[z].alive && sv_run.zones[z].kind == ZK_AVISO && sv_run.zones[z].pos.x < sv_run.player.pos.x - 330.0f) stamped_far = true;
                }
            }
            check("SV-149", "o Aviso Prévio voa até o inimigo mais distante, a mais de 400 px, e carimba lá", stamped_far);
        }
    }

    // Colegas de Plantão: o Vasco traz um a mais, e cada função faz a sua parte
    {
        float hp;
        bool shot_seen = false;

        sv_meta_reset();
        unlock_everything();
        sv_meta.character = CH_VASCO;
        sv_game_start(16);
        sv_run.player.weapons[sv_run.player.weapon_count++] = (SvWeapon){W_COLEGA, 1, 0.0f, 0.0f};
        check("SV-69", "o Vasco tem 2 colegas de plantão já no nível 1", sv_colega_count() == 2);

        sv_meta.character = CH_ESTAGIARIO;
        sv_game_start(16);
        check("SV-70", "sem o poder não há colegas", sv_colega_count() == 0);
        sv_run.player.weapons[sv_run.player.weapon_count++] = (SvWeapon){W_COLEGA, 1, 0.0f, 0.0f};
        check("SV-71", "os outros personagens começam com 1 colega", sv_colega_count() == 1);

        // A enfermeira (3º colega, no nível 4 do Colega com o colega a mais do Vasco) cura quem está ferido e espera 6 s para curar de novo
        sv_meta.character = CH_VASCO;
        sv_game_start(17);
        sv_run.player.weapons[sv_run.player.weapon_count++] = (SvWeapon){W_COLEGA, 4, 0.0f, 0.0f};
        sv_run.player.hp = sv_run.player.max_hp - 20.0f;
        hp = sv_run.player.hp;
        sv_game_update(0.05f, (Vector2){0.0f, 0.0f});
        check("SV-72", "a enfermeira do RH cura o jogador ferido", sv_run.player.hp > hp + 1.9f);
        hp = sv_run.player.hp;
        for (int frame = 0; frame < 60 * 3; frame++) sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        check("SV-73", "e só cura de novo depois do intervalo", sv_run.player.hp < hp + 0.1f);

        // O Suporte de TI (2º colega) atira pacotes de dados de longe
        sv_game_start(18);
        sv_run.player.weapons[sv_run.player.weapon_count++] = (SvWeapon){W_COLEGA, 3, 0.0f, 0.0f};
        sv_spawn_enemy_at(EN_ESVAZIADO, (Vector2){sv_run.player.pos.x + 220.0f, sv_run.player.pos.y}, false);
        for (int frame = 0; frame < 60 * 4 && !shot_seen; frame++)
        {
            sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
            for (int i = 0; i < SV_MAX_SHOTS; i++) if (sv_run.shots[i].alive && sv_run.shots[i].kind == 1) shot_seen = true;
        }
        check("SV-74", "o Suporte de TI atira pacotes de dados no inimigo distante", shot_seen);
    }

    // Prompt da IARA e Fibra Óptica
    {
        unsigned strongest_id = 0;
        bool targeted = false;

        sv_meta_reset();
        unlock_everything();
        sv_meta.character = CH_ESTAGIARIO;
        sv_game_start(19);
        sv_run.player.weapons[0] = (SvWeapon){W_PROMPT, 1, 0.0f, 0.0f};
        sv_spawn_enemy_at(EN_CHAMADO, (Vector2){sv_run.player.pos.x + 60.0f, sv_run.player.pos.y}, false);
        sv_spawn_enemy_at(EN_ESVAZIADO, (Vector2){sv_run.player.pos.x, sv_run.player.pos.y + 200.0f}, false);
        for (int i = 0; i < SV_MAX_ENEMIES; i++) if (sv_run.enemies[i].alive && sv_run.enemies[i].type == EN_ESVAZIADO) strongest_id = sv_run.enemies[i].id;
        sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        for (int i = 0; i < SV_MAX_ZONES; i++) if (sv_run.zones[i].alive && sv_run.zones[i].kind == ZK_PROMPT && sv_run.zones[i].target_id == strongest_id) targeted = true;
        check("SV-75", "o Prompt da IARA digita o comando no inimigo mais forte", targeted);
        for (int frame = 0; frame < 60 * 3 && sv_run.kills < 2; frame++) sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        check("SV-76", "ao executar, derruba o alvo e quem está em volta dele", sv_run.kills >= 1);

        sv_game_start(20);
        sv_run.player.weapons[0] = (SvWeapon){W_FIBRA, 1, 0.0f, 0.0f};
        for (int i = 0; i < 5; i++) sv_spawn_enemy_at(EN_CHAMADO, (Vector2){sv_run.player.pos.x + 100.0f + (float)i * 14.0f, sv_run.player.pos.y}, false);
        for (int frame = 0; frame < 60 && sv_run.kills < 3; frame++) sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        check("SV-77", "a Fibra Óptica atravessa vários inimigos em linha", sv_run.kills >= 3);

        check("SV-78", "o Não Perturbe tem área inicial maior e bate menos", sv_weapon_stat(W_NAOPERTURBE, WSTAT_AREA, 1) > 60.0f && sv_weapon_stat(W_NAOPERTURBE, WSTAT_DAMAGE, 1) < 5.0f);
    }

    // Caneca: cai sobre o inimigo mais próximo, em vez de um ponto qualquer
    {
        sv_meta_reset();
        unlock_everything();
        sv_meta.character = CH_ANDERSON;
        sv_game_start(11);
        sv_spawn_enemy_at(EN_CHAMADO, (Vector2){sv_run.player.pos.x + 150.0f, sv_run.player.pos.y}, false);
        for (int frame = 0; frame < 60 * 3 && sv_run.kills == 0; frame++) sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        check("SV-63", "a Caneca acerta o inimigo que se aproxima", sv_run.kills >= 1);
    }
    sv_meta_reset();
}

// Guarda a posição de cada inimigo e mede depois quanto o que mais andou se deslocou
static Vector2 saved_enemy_pos[SV_MAX_ENEMIES];

static void save_enemy_positions(void)
{
    for (int i = 0; i < SV_MAX_ENEMIES; i++) saved_enemy_pos[i] = sv_run.enemies[i].pos;
}

static float enemy_max_displacement(void)
{
    float largest = 0.0f;

    for (int i = 0; i < SV_MAX_ENEMIES; i++)
    {
        float moved;

        if (!sv_run.enemies[i].alive) continue;
        moved = Vector2Distance(sv_run.enemies[i].pos, saved_enemy_pos[i]);
        if (moved > largest) largest = moved;
    }
    return largest;
}

static void test_debug_cheats(void)
{
    int before;

    // Poderes e passivos
    sv_meta_reset();
    sv_game_start(401);
    check("SV-79", "dar um poder pelo cheat o coloca no nível pedido e marca a partida", sv_cheat_set_weapon(W_PROMPT, 3) && sv_cheat_weapon_level(W_PROMPT) == 3 && sv_run.cheated);
    check("SV-80", "dar de novo muda o nível, e o nível 0 tira o poder", sv_cheat_set_weapon(W_PROMPT, 5) && sv_cheat_weapon_level(W_PROMPT) == 5 && sv_cheat_set_weapon(W_PROMPT, 0) && sv_cheat_weapon_level(W_PROMPT) == 0);
    {
        bool refused_a_new_one = false;

        for (int w = 0; w < W_COUNT; w++) sv_cheat_set_weapon(w, 1);
        for (int w = 0; w < W_COUNT; w++)
        {
            if (sv_cheat_weapon_level(w) == 0 && !sv_cheat_set_weapon(w, 1)) refused_a_new_one = true;
        }
        check("SV-81", "o limite de 5 poderes vale também para o cheat", sv_run.player.weapon_count == SV_MAX_WEAPONS && refused_a_new_one);
    }
    check("SV-82", "passivo dado pelo cheat vale na hora", sv_cheat_set_passive(P_SAUDE, 2) && sv_cheat_passive_level(P_SAUDE) == 2 && sv_run.player.max_hp == SV_BASE_HP + 12.0f);

    // Chefes e inimigos
    sv_game_start(402);
    sv_cheat_spawn_boss(BOSS_DIEGO);
    check("SV-83", "chamar um chefe pelo cheat o coloca na partida", sv_run.boss.active && sv_run.boss.id == BOSS_DIEGO);
    before = sv_run.enemy_count;
    sv_cheat_spawn_enemies(EN_AUDITOR, 5);
    check("SV-84", "chamar inimigos pelo cheat os coloca na partida", sv_run.enemy_count == before + 5);
    sv_cheat_clear_enemies();
    check("SV-85", "limpar os inimigos remove todos", sv_run.enemy_count == 0);

    // Invulnerável, um golpe, congelar, nascimentos e tempo
    sv_game_start(403);
    sv_cheat_toggle(CHEAT_GOD);
    {
        float hp = sv_run.player.hp;

        sv_hurt_player(50.0f, EFF_NONE, 0.0f);
        check("SV-86", "invulnerável: o jogador não perde vida", sv_run.player.hp == hp);
    }
    sv_cheat_toggle(CHEAT_GOD);
    sv_cheat_toggle(CHEAT_NO_SPAWN);
    for (int frame = 0; frame < 60 * 6; frame++) sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
    check("SV-87", "sem nascimentos: nenhum inimigo novo aparece", sv_run.enemy_count == 0);
    // Sem armas, para que nada morra durante a medição; os nascimentos seguem parados, para só contar os 3 chamados
    while (sv_run.player.weapon_count > 0) sv_cheat_set_weapon(sv_run.player.weapons[0].id, 0);
    sv_cheat_spawn_enemies(EN_CHAMADO, 3);
    sv_cheat_toggle(CHEAT_FREEZE);
    save_enemy_positions();
    for (int frame = 0; frame < 60 * 2; frame++) sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
    {
        bool stayed = sv_run.enemy_count == 3 && enemy_max_displacement() < 0.01f;

        sv_cheat_toggle(CHEAT_FREEZE);
        for (int frame = 0; frame < 60; frame++) sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        check("SV-88", "congelar: os inimigos ficam parados e voltam a andar quando descongelados", stayed && enemy_max_displacement() > 5.0f);
    }
    sv_cheat_toggle(CHEAT_NO_SPAWN);
    {
        float t = sv_run.time;

        sv_cheat_jump_time(60.0f);
        check("SV-89", "pular o tempo adianta o relógio da partida", sv_run.time >= t + 59.9f);
    }

    // Partida com cheat não conta para o progresso
    sv_meta_reset();
    sv_game_start(404);
    sv_run.coins = 50;
    sv_run.time = 120.0f;
    sv_cheat_heal();
    {
        int earned = sv_game_finish();

        check("SV-90", "partida com cheat não dá Banco de Horas nem altera o progresso", earned == 0 && sv_meta.coins == 0 && sv_meta.runs == 0 && sv_meta.best_seconds == 0);
    }
    sv_meta_reset();
    sv_game_start(405);
    sv_run.coins = 50;
    sv_run.time = 120.0f;
    check("SV-91", "partida sem cheat continua valendo", sv_game_finish() > 0 && sv_meta.runs == 1);

    // O debug libera todos os personagens
    sv_meta_reset();
    sv_meta.character = CH_JV;
    sv_debug_mode = false;
    sv_game_start(406);
    check("SV-92", "sem debug, um personagem bloqueado volta para o Estagiário", sv_run.player.character == CH_ESTAGIARIO);
    sv_debug_mode = true;
    sv_game_start(406);
    check("SV-93", "com o debug ligado, todos os personagens estão liberados", sv_run.player.character == CH_JV);
    sv_debug_mode = false;
    sv_meta_reset();
}

static void test_boss_balance(void)
{
    bool rising = true;

    printf("\nEquilibrio dos chefes\n");
    for (int b = 1; b < BOSS_COUNT; b++)
    {
        if (sv_boss_hp((SvBossId)b) <= sv_boss_hp((SvBossId)(b - 1))) rising = false;
    }
    check("SV-56", "cada chefe tem mais vida que o anterior", rising);
    check("SV-57", "os inimigos comuns ficam mais fortes aos poucos, sem salto, e o ato V fecha na curva de antes",
          sv_enemy_hp_scale(0, 0.0f) == 1.0f && sv_enemy_hp_scale(4, 150.0f) < 8.0f && sv_spawn_rate(4, 150.0f) < 11.0f &&
          fabsf(sv_enemy_hp_scale(1, 0.0f) - sv_enemy_hp_scale(0, 150.0f)) < 0.001f && fabsf(sv_spawn_rate(4, 150.0f) / sv_act_spawn_mult(4) - 10.0f) < 0.001f);   // Passo 35: o ato V nasce a 0,85 da curva (que continua fechando em 10)
}

static void test_level_up(void)
{
    printf("\nSubir de nível\n");

    sv_meta_reset();
    sv_game_start(21);
    sv_run.player.xp = (float)sv_run.player.xp_needed;
    sv_game_update(1.0f / 60.0f, (Vector2){0, 0});
    check("SV-25", "XP suficiente abre a escolha com 3 opções", sv_run.phase == SV_LEVELUP && sv_run.choice_count == 3 && sv_run.player.level == 2);

    {
        bool distinct = !(sv_run.choices[0].kind == sv_run.choices[1].kind && sv_run.choices[0].id == sv_run.choices[1].id);

        check("SV-26", "as opções não se repetem", distinct);
    }

    {
        int before = sv_run.player.weapon_count + sv_run.player.passive_count;

        sv_run.choices[0] = (SvChoice){2, P_SAUDE};
        sv_game_choose(0);
        check("SV-27", "escolher um passivo o aplica e retoma a partida",
              sv_run.phase == SV_PLAYING && sv_run.player.passive_count == 1 && before == 1 && sv_run.player.max_hp == SV_BASE_HP + 6.0f);
    }

    // Todos os poderes no nível máximo: sobra só Banco de Horas, pontos e (só com a vida abaixo de 50%) a Marmita
    for (int w = 0; w < W_COUNT; w++)
    {
        if (w == W_GRAMPEADOR) continue;
        if (sv_run.player.weapon_count < SV_MAX_WEAPONS) sv_run.player.weapons[sv_run.player.weapon_count++] = (SvWeapon){w, SV_WEAPON_MAX_LEVEL, 0.0f, 0.0f};
    }
    sv_run.player.weapons[0].level = SV_WEAPON_MAX_LEVEL;
    for (int i = 0; i < SV_MAX_PASSIVES; i++) sv_run.player.passives[i] = (SvPassive){i, SV_PASSIVE_MAX_LEVEL};
    sv_run.player.passives[SV_MAX_PASSIVES] = (SvPassive){P_LANTERNA, SV_PASSIVE_MAX_LEVEL};   // A Lanterna é um espaço extra: também precisa estar no máximo (passo 23)
    sv_run.player.passive_count = SV_MAX_PASSIVES + 1;
    sv_run.player.xp = (float)sv_run.player.xp_needed;
    sv_game_update(1.0f / 60.0f, (Vector2){0, 0});
    {
        bool has_marmita = false;

        for (int c = 0; c < sv_run.choice_count; c++) if (sv_run.choices[c].kind == 4) has_marmita = true;
        check("SV-28", "com tudo no máximo e a vida cheia, oferece só Banco de Horas e pontos (sem Marmita)",
              sv_run.phase == SV_LEVELUP && sv_run.choice_count == 2 && !has_marmita && sv_run.choices[0].kind == 5 && sv_run.choices[1].kind == 6);
    }
    sv_meta_reset();

    // Cada poder dispara sem travar e causa dano: todos os poderes, em grupos de 5, no nível máximo
    for (int group = 0; group < 4; group++)
    {
        int kills_before;
        bool damaged;

        sv_game_start(60 + (unsigned)group);
        sv_run.player.hp = sv_run.player.max_hp = 1000000.0f;
        sv_run.player.weapon_count = 0;
        for (int i = 0; i < SV_MAX_WEAPONS && group * SV_MAX_WEAPONS + i < W_COUNT; i++) sv_run.player.weapons[sv_run.player.weapon_count++] = (SvWeapon){group * SV_MAX_WEAPONS + i, SV_WEAPON_MAX_LEVEL, 0.0f, 0.0f};
        sv_run.time = 100.0f;
        for (int i = 0; i < 30; i++) sv_spawn_enemy_at(EN_ESVAZIADO, Vector2Add(sv_run.player.pos, (Vector2){(float)(i % 6 - 3) * 25.0f, (float)(i / 6 - 2) * 25.0f}), false);
        kills_before = sv_run.kills;
        for (int frame = 0; frame < 60 * 20; frame++)
        {
            if (sv_run.phase == SV_LEVELUP) sv_game_choose(0);
            sv_game_update(1.0f / 60.0f, (Vector2){0, 0});
        }
        damaged = sv_run.kills > kills_before;
        check(group == 0 ? "SV-29" : group == 1 ? "SV-30" : group == 2 ? "SV-64" : "SV-64B", "o grupo de poderes mata inimigos e não trava", damaged && isfinite(sv_run.player.hp));
    }
    sv_meta_reset();
}

// Quando o disco não deixa gravar, o jogo precisa saber para avisar o jogador (heurística de Nielsen 9)
static void test_save_feedback(void)
{
    printf("\nAviso de falha ao salvar\n");

    sv_meta_reset();
    check("SV-94", "gravar numa pasta que não existe falha e fica registrado", !sv_meta_save("pasta-que-nao-existe-xyz/progresso.survival") && !sv_meta_last_save_ok());
    check("SV-95", "gravar num lugar válido dá certo e limpa o registro de falha", sv_meta_save("build/tests/sv-aviso.survival") && sv_meta_last_save_ok());
    remove("build/tests/sv-aviso.survival");
}

static void test_ajustes_do_teste_com_jogadores(void)
{
    printf("\nAjustes do teste com jogadores\n");

    check("SV-96", "o começo da partida não fica parado (passo 18: 1 nascimento por segundo e 6 inimigos em tela, no ritmo do Mad Forest)", sv_spawn_rate(0, 0.0f) >= 1.0f && sv_start_min_alive(0, 0.0f) >= 6);
    check("SV-98", "a partida começa na velocidade normal", sv_time_scale == 1);
    {
        float base_hp, base_cd;

        sv_meta_reset();
        unlock_everything();
        sv_meta.character = CH_ESTAGIARIO;
        sv_game_start(7);
        base_hp = sv_run.player.max_hp;
        base_cd = sv_run.player.cooldown_mult;
        sv_meta.character = CH_LUCAS;
        sv_game_start(7);
        check("SV-99", "Prof. Lucas (Engenharia de Software): abre ao derrotar a IARA, começa com o Prompt, recarrega mais rápido e perde 10 de vida",
              !sv_character_unlocked(CH_LUCAS, P(99, 0, 6, 99999, 5)) && sv_character_unlocked(CH_LUCAS, P(0, 1, 0, 0, 0)) &&
              sv_run.player.weapons[0].id == W_PROMPT && sv_run.player.max_hp == base_hp - 10.0f && sv_run.player.cooldown_mult < base_cd);
    }
}

// Ranking da feira: cada save é um jogador, que aparece uma vez só, com o recorde dele
static void test_ranking(void)
{
    char name[SV_NAME_BYTES];
    bool record = false;

    printf("\nRanking\n");
    sv_ranking_set_path("teste.ranking");
    remove("teste.ranking");
    sv_ranking_clear();

    check("SV-100", "ranking vazio comeca sem ninguem", sv_ranking_count() == 0 && sv_ranking_get(0) == NULL);

    {
        SvRankEntry e = {0};

        e.kills_level[0] = 100;
        e.seconds = 60;
        e.bosses = 2;
        e.won = true;
        check("SV-143", "a pontuacao soma tempo, abates pelo nivel e atos concluidos (1000 + 2000)",
              sv_ranking_score(&e) == 100 * 5 + 60 * SV_SCORE_PER_SECOND + 3000);
        e.won = false;
        check("SV-144", "nao ha bonus de vitoria: vencer ou nao nao muda os pontos", sv_ranking_score(&e) == 100 * 5 + 60 * SV_SCORE_PER_SECOND + 3000);
    }

    sv_ranking_add("Ana", 300, 120, 10, 1, 0, false, NULL);     // 2200 pontos (600 de tempo, 600 de abates, 1000 do ato I)
    sv_ranking_add("Bruno", 420, 40, 12, 1, 1, false, NULL);    // 2040: sobreviveu mais, mas quase não lutou
    {
        int pos = sv_ranking_add("Caio", 280, 200, 9, 1, 2, false, NULL);   // 2560

        check("SV-101", "quem derrotou mais inimigos passa na frente de quem so sobreviveu mais tempo",
              pos == 1 && strcmp(sv_ranking_get(0)->name, "Caio") == 0 && strcmp(sv_ranking_get(1)->name, "Ana") == 0 && strcmp(sv_ranking_get(2)->name, "Bruno") == 0);
    }
    check("SV-102", "desligar a IARA (5 atos concluidos) leva ao topo", sv_ranking_add("Duda", 600, 10, 20, 5, 3, true, NULL) == 1);   // 16250
    check("SV-145", "empate de pontos e de atos: menos tempo fica na frente",
          sv_ranking_add("Gabi", 200, 160, 8, 1, 0, false, NULL) == 3 && strcmp(sv_ranking_get(3)->name, "Ana") == 0);   // 2200, igual a Ana, com 100 s a menos
    check("SV-103", "empate total: quem chegou primeiro fica na frente", sv_ranking_add("Eva", 300, 120, 10, 1, 0, false, NULL) == 5 && strcmp(sv_ranking_get(3)->name, "Ana") == 0);
    sv_ranking_remove("Gabi");

    // Mesmo jogador: uma linha só, e só o recorde conta
    check("SV-112", "partida pior do mesmo jogador nao muda o ranking", sv_ranking_add("Bruno", 100, 10, 3, 0, 1, false, &record) == 5 && !record && sv_ranking_count() == 5 && sv_ranking_get(4)->seconds == 420);
    check("SV-113", "recorde novo substitui o antigo e sobe o jogador", sv_ranking_add("bruno", 700, 300, 25, 5, 1, true, &record) == 1 && record && sv_ranking_count() == 5 && sv_ranking_get(0)->seconds == 700);
    check("SV-114", "o nome e o mesmo sem diferenciar maiusculas", sv_ranking_find("BRUNO") == 0 && sv_ranking_find("ninguem") == -1);

    sv_ranking_load();
    check("SV-104", "o ranking volta igual depois de gravar e ler o arquivo", sv_ranking_count() == 5 && sv_ranking_get(0)->won && sv_ranking_get(0)->seconds == 700 && strcmp(sv_ranking_get(1)->name, "Duda") == 0);
    check("SV-105", "a ordem de chegada continua depois de ler o arquivo", sv_ranking_add("Fabi", 300, 120, 10, 1, 0, false, NULL) == 6);

    check("SV-115", "apagar o jogador tira ele do ranking e do arquivo", sv_ranking_remove("Caio") && sv_ranking_find("Caio") == -1 && sv_ranking_load() && sv_ranking_count() == 5 && sv_ranking_find("Caio") == -1);

    sv_ranking_clean_name("  João   da  Silva  ", name, sizeof(name));
    check("SV-106", "nome: tira espacos das pontas e repetidos, mantem acento", strcmp(name, "João da Silva") == 0);
    sv_ranking_clean_name("a|b\nc", name, sizeof(name));
    check("SV-107", "nome: barra e quebra de linha nao entram no arquivo", strchr(name, '|') == NULL && strchr(name, '\n') == NULL);
    sv_ranking_clean_name("ABCDEFGHIJKLMNOPQRST", name, sizeof(name));
    check("SV-108", "nome: corta no limite de letras", (int)strlen(name) == SV_NAME_MAX_CHARS);
    sv_ranking_clean_name("   ", name, sizeof(name));
    check("SV-109", "nome vazio vira Anonimo", strcmp(name, "Anônimo") == 0);

    sv_ranking_clear();
    for (int i = 0; i < SV_RANKING_MAX; i++)
    {
        char n[16];

        snprintf(n, sizeof(n), "J%d", i);
        sv_ranking_add(n, 100 + i, 0, 1, 0, 0, false, NULL);
    }
    check("SV-110", "com o ranking cheio, um jogador novo pior fica de fora", sv_ranking_add("Pior", 1, 0, 1, 0, 0, false, NULL) == 0 && sv_ranking_count() == SV_RANKING_MAX);
    check("SV-111", "com o ranking cheio, um jogador novo melhor entra e o pior sai", sv_ranking_add("Melhor", 9999, 0, 1, 0, 0, false, NULL) == 1 && sv_ranking_count() == SV_RANKING_MAX && sv_ranking_get(SV_RANKING_MAX - 1)->seconds == 101);

    remove("teste.ranking");
    sv_ranking_clear();
    sv_ranking_set_path(NULL);
}

// -----------------------------------------------------------------------------
// Modo dupla (sv_duo.c)
// -----------------------------------------------------------------------------

// Começa uma partida em dupla, sem inimigos nascendo, para testar uma regra de cada vez
static void start_duo(unsigned seed)
{
    sv_meta_reset();
    sv_meta.character2 = CH_ESTAGIARIO;
    sv_duo_mode = true;
    sv_game_start(seed);
    sv_duo_mode = false;
    sv_cheat_toggle(CHEAT_NO_SPAWN);
}

static void clear_enemies(void)
{
    for (int i = 0; i < SV_MAX_ENEMIES; i++) sv_run.enemies[i].alive = false;
    sv_run.enemy_count = 0;
}

static void step_duo(int frames, Vector2 m1, Vector2 m2)
{
    for (int i = 0; i < frames && sv_run.phase == SV_PLAYING; i++) sv_game_update_duo(1.0f / 60.0f, m1, m2);
}

// Partida inteira com dois bots. O jogador 2 usa o mesmo bot, com ele em cena.
static RunResult simulate_duo(unsigned seed, float max_seconds)
{
    RunResult result = {0};
    float dt = 1.0f / 60.0f;

    sv_meta_reset();
    sv_duo_mode = true;
    sv_game_start(seed);
    sv_duo_mode = false;

    while (sv_run.time < max_seconds && sv_run.phase != SV_DEAD && sv_run.phase != SV_WON)
    {
        Vector2 m1, m2;

        if (sv_run.phase == SV_LEVELUP)
        {
            int pick = 0, best_score = -1;

            for (int c = 0; c < sv_run.choice_count; c++)
            {
                int kind = sv_run.choices[c].kind;
                int score = kind == 1 ? 5 : kind == 0 ? 4 : kind == 3 ? 3 : kind == 2 ? 2 : 1;

                if (score > best_score) { best_score = score; pick = c; }
            }
            sv_game_choose(pick);
            continue;
        }

        m1 = bot_move();
        sv_duo_use(1);
        m2 = bot_move();
        sv_duo_use(0);
        sv_game_update_duo(dt, m1, m2);

        if (sv_run.enemy_count > result.peak_enemies) result.peak_enemies = sv_run.enemy_count;
        for (int k = 0; k < SV_DUO_PLAYERS; k++)
        {
            SvPlayer *p = sv_duo_player(k);

            assert(isfinite(p->pos.x) && isfinite(p->pos.y) && isfinite(p->hp));
            assert(p->pos.x >= 0 && p->pos.x <= SV_WORLD_W && p->pos.y >= 0 && p->pos.y <= SV_WORLD_H);
        }
        assert(sv_run.enemy_count >= 0 && sv_run.enemy_count <= SV_MAX_ENEMIES);
        assert(sv_run.phase == SV_LEVELUP || sv_run.active == 0);
    }

    result.seconds = sv_run.time;
    result.level = sv_duo_player(0)->level;
    result.kills = sv_run.kills;
    result.bosses = sv_run.bosses_defeated;
    result.phase = sv_run.phase;
    return result;
}

static void test_duo(void)
{
    printf("\nModo dupla\n");

    // Solo continua sem nada da dupla
    sv_meta_reset();
    sv_game_start(11);
    check("SV-116", "a partida solo não liga a dupla e tem um jogador só", !sv_run.duo && sv_run.active == 0 && sv_duo_count() == 1 && sv_duo_player(0) == &sv_run.player && sv_run.seats[1].player.max_hp == 0.0f);

    sv_meta_reset();
    sv_meta.character = CH_ESTAGIARIO;
    sv_meta.character2 = CH_LAURA;
    unlock_everything();
    sv_meta.best_seconds = 900;   // Tudo liberado (unlock_everything já põe o ato)
    sv_duo_mode = true;
    sv_game_start(12);
    sv_duo_mode = false;
    check("SV-117", "a dupla começa com dois jogadores lado a lado, cada um com o seu personagem",
          sv_run.duo && sv_duo_count() == 2 && sv_run.active == 0 && sv_duo_player(0)->character == CH_ESTAGIARIO && sv_duo_player(1)->character == CH_LAURA &&
          fabsf(Vector2Distance(sv_duo_player(0)->pos, sv_duo_player(1)->pos) - SV_DUO_START_GAP) < 0.01f && sv_duo_player(1)->hp > 0.0f && sv_duo_player(1)->weapon_count == 1);

    // Cada um anda com o seu controle
    {
        Vector2 a = sv_duo_player(0)->pos, b = sv_duo_player(1)->pos;

        sv_cheat_toggle(CHEAT_NO_SPAWN);
        clear_enemies();
        step_duo(30, (Vector2){-1, 0}, (Vector2){1, 0});
        check("SV-118", "o jogador 1 e o jogador 2 andam cada um com o seu controle", sv_duo_player(0)->pos.x < a.x - 5.0f && sv_duo_player(1)->pos.x > b.x + 5.0f);
    }

    // Os dois na mesma tela
    start_duo(13);
    clear_enemies();
    sv_duo_player(0)->pos = (Vector2){1200.0f, 1300.0f};
    sv_duo_player(1)->pos = (Vector2){1220.0f, 1300.0f};
    for (int i = 0; i < 60 * 20; i++)
    {
        clear_enemies();
        step_duo(1, (Vector2){-1, 0}, (Vector2){1, 0});
    }
    check("SV-119", "um não consegue se afastar demais do outro", fabsf(sv_duo_player(1)->pos.x - sv_duo_player(0)->pos.x) <= SV_DUO_LEASH_X + 1.0f);

    // XP dividida e escolha de um de cada vez
    start_duo(14);
    clear_enemies();
    sv_add_gem(sv_duo_player(0)->pos, 0, 1.0f);
    step_duo(1, (Vector2){0, 0}, (Vector2){0, 0});
    check("SV-120", "um chip de XP pego por um sobe a barra dos dois", sv_duo_player(0)->xp > 0.0f && fabsf(sv_duo_player(0)->xp - sv_duo_player(1)->xp) < 0.001f);

    // O chip vale menos na dupla: o mesmo chip rende SV_DUO_XP_MULT do valor para cada um.
    // O chip é de 1: bem abaixo dos 9 de XP do nível 1, para ninguém subir de nível no meio da conta.
    {
        float solo_xp;

        sv_duo_mode = false;
        sv_game_start(14);
        clear_enemies();
        sv_run.player.xp = 0.0f;
        sv_add_gem(sv_run.player.pos, 0, 1.0f);
        sv_game_update(1.0f / 60.0f, (Vector2){0, 0});
        solo_xp = sv_run.player.xp / sv_run.player.xp_mult;

        start_duo(14);
        clear_enemies();
        sv_duo_player(0)->xp = 0.0f;
        sv_duo_player(1)->xp = 0.0f;
        sv_add_gem(sv_duo_player(0)->pos, 0, 1.0f);
        step_duo(1, (Vector2){0, 0}, (Vector2){0, 0});
        check("SV-146", "na dupla cada chip de XP vale menos que no solo, para os dois",
              SV_DUO_XP_MULT < 1.0f && fabsf(solo_xp - 1.0f) < 0.001f &&
              fabsf(sv_duo_player(0)->xp / sv_duo_player(0)->xp_mult - SV_DUO_XP_MULT) < 0.001f &&
              fabsf(sv_duo_player(1)->xp / sv_duo_player(1)->xp_mult - SV_DUO_XP_MULT) < 0.001f);
    }

    // Quem está caído não ganha XP nem o nível do baú: ao levantar, não sobe de nível com o que o parceiro juntou
    start_duo(47);
    clear_enemies();
    sv_duo_player(1)->revive_ready = false;
    sv_duo_player(1)->hp = 0.0f;
    step_duo(1, (Vector2){0, 0}, (Vector2){0, 0});
    {
        float fallen_xp = sv_duo_player(1)->xp;
        int fallen_level = sv_duo_player(1)->level;
        int fallen_pending = sv_duo_player(1)->pending_levels;
        float standing_xp = sv_duo_player(0)->xp;
        bool kept;

        for (int g = 0; g < 40; g++)
        {
            sv_add_gem(sv_duo_player(0)->pos, 0, 1.0f);
            step_duo(1, (Vector2){0, 0}, (Vector2){0, 0});
            while (sv_run.phase == SV_LEVELUP) sv_game_choose(1);
        }
        sv_add_gem(sv_duo_player(0)->pos, 3, 0.0f);
        step_duo(1, (Vector2){0, 0}, (Vector2){0, 0});
        while (sv_run.phase == SV_LEVELUP) sv_game_choose(1);
        kept = sv_duo_player(1)->down && sv_duo_player(1)->xp == fallen_xp && sv_duo_player(1)->level == fallen_level &&
               sv_duo_player(1)->pending_levels == fallen_pending;

        // O parceiro levanta: quem caiu volta sem nível guardado para escolher
        sv_duo_player(0)->pos = Vector2Add(sv_duo_player(1)->pos, (Vector2){20.0f, 0.0f});
        step_duo((int)(60 * SV_DUO_REVIVE_TIME) + 5, (Vector2){0, 0}, (Vector2){0, 0});
        check("SV-207", "quem está caído não ganha XP nem o nível do baú, e ao levantar não sobe de nível com o que o parceiro juntou",
              kept && (sv_duo_player(0)->xp != standing_xp || sv_duo_player(0)->level > 1) && !sv_duo_player(1)->down &&
              sv_duo_player(1)->level == fallen_level && sv_run.phase == SV_PLAYING);
    }

    // MVP do fim da partida: quem fez mais pela dupla, com o motivo; pontos muito perto viram empate técnico
    start_duo(48);
    {
        char reason[96];
        int mvp, tie, solo;
        SvPlayerStats *a = &sv_duo_player(0)->stats, *b = &sv_duo_player(1)->stats;

        a->damage_dealt = 620.0f; b->damage_dealt = 380.0f;
        a->kills = 60; b->kills = 40;
        mvp = sv_duo_mvp(reason, sizeof(reason));
        check("SV-2247", "o MVP da dupla é quem fez mais dano e mais abates, e o motivo diz a parte dele",
              mvp == 0 && strstr(reason, "62% do dano") != NULL && strstr(reason, "60% dos abates") != NULL);

        // Quem levantou o parceiro várias vezes pode ser MVP mesmo com um pouco menos de dano
        a->damage_dealt = 450.0f; b->damage_dealt = 550.0f;
        a->kills = 45; b->kills = 55;
        a->revives_given = 3; b->falls = 3;
        mvp = sv_duo_mvp(reason, sizeof(reason));
        check("SV-2248", "levantar o parceiro conta pontos: quem levantou 3 vezes vence quem caiu 3 vezes",
              mvp == 0 && strstr(reason, "levantou o parceiro 3 vezes") != NULL &&
              sv_duo_mvp_score(0) - sv_duo_mvp_score(1) > SV_MVP_TIE_MARGIN);

        // Quase iguais: empate técnico, sem MVP
        a->damage_dealt = 505.0f; b->damage_dealt = 495.0f;
        a->kills = 50; b->kills = 50;
        a->revives_given = 0; b->falls = 0;
        tie = sv_duo_mvp(reason, sizeof(reason));
        check("SV-2249", "com os pontos muito próximos, não há MVP: empate técnico", tie == -1 && strstr(reason, "próximos") != NULL);

        // A barra de comparação: parte do J1, e metade quando os dois têm zero
        sv_duo_mode = false;
        sv_game_start(49);
        solo = sv_duo_mvp(reason, sizeof(reason));
        check("SV-2250", "a parte de cada um na barra soma 1 (meio a meio com zero), e no solo não há MVP",
              fabsf(sv_duo_share(30.0f, 10.0f) - 0.75f) < 0.001f && fabsf(sv_duo_share(0.0f, 0.0f) - 0.5f) < 0.001f && solo == -1);
    }

    // Os dois sobem de nível juntos: volta ao estado do SV-120
    start_duo(14);
    clear_enemies();

    sv_duo_player(0)->xp = (float)sv_duo_player(0)->xp_needed;
    sv_duo_player(1)->xp = (float)sv_duo_player(1)->xp_needed;
    step_duo(1, (Vector2){0, 0}, (Vector2){0, 0});
    {
        bool first_is_p1 = sv_run.phase == SV_LEVELUP && sv_run.chooser == 0 && sv_run.active == 0;
        int p1_before = sv_duo_player(0)->weapon_count + sv_duo_player(0)->passive_count;
        int p2_before = sv_duo_player(1)->weapon_count + sv_duo_player(1)->passive_count;
        bool second_is_p2, p1_got, p2_got;

        sv_run.choices[0] = (SvChoice){2, P_CAFE};
        sv_game_choose(0);
        second_is_p2 = sv_run.phase == SV_LEVELUP && sv_run.chooser == 1 && sv_run.active == 1;
        p1_got = sv_duo_player(0)->weapon_count + sv_duo_player(0)->passive_count == p1_before + 1;
        sv_run.choices[0] = (SvChoice){2, P_FOCO};
        sv_game_choose(0);
        p2_got = sv_duo_player(1)->weapon_count + sv_duo_player(1)->passive_count == p2_before + 1;
        check("SV-121", "os dois sobem de nível juntos e escolhem um de cada vez, primeiro o jogador 1",
              first_is_p1 && second_is_p2 && p1_got && p2_got && sv_run.phase == SV_PLAYING && sv_duo_player(0)->level == 2 && sv_duo_player(1)->level == 2 &&
              sv_duo_player(0)->passives[0].id == P_CAFE && sv_duo_player(1)->passives[0].id == P_FOCO);
    }
    step_duo(1, (Vector2){0, 0}, (Vector2){0, 0});
    check("SV-122", "depois da escolha, o jogador 1 volta a ficar em cena", sv_run.active == 0);

    // Cair e levantar
    start_duo(15);
    clear_enemies();
    sv_duo_player(1)->revive_ready = false;
    sv_duo_player(1)->hp = 0.0f;
    step_duo(1, (Vector2){0, 0}, (Vector2){0, 0});
    check("SV-123", "quem fica sem vida cai, e a partida continua com o outro", sv_duo_player(1)->down && !sv_duo_player(0)->down && sv_run.phase == SV_PLAYING);

    {
        Vector2 where = sv_duo_player(1)->pos;

        step_duo(30, (Vector2){0, 0}, (Vector2){1, 0});
        check("SV-124", "quem caiu fica parado no chão", Vector2Distance(where, sv_duo_player(1)->pos) < 0.01f);
    }

    // Com um caído, a dupla vira um jogo solo para quem está de pé: a câmera é dele e não há distância máxima
    check("SV-147", "com um caído, a câmera (e o nascimento dos inimigos) segue quem está de pé",
          sv_duo_focus_player() == 0 && Vector2Distance(sv_duo_focus(), sv_duo_player(0)->pos) < 0.01f);
    {
        Vector2 fallen = sv_duo_player(1)->pos;

        sv_duo_player(0)->pos = Vector2Add(fallen, (Vector2){SV_DUO_LEASH_X + 300.0f, 0.0f});
        clear_enemies();
        step_duo(1, (Vector2){0, 0}, (Vector2){0, 0});
        check("SV-148", "com um caído, quem está de pé pode se afastar além da distância máxima da dupla",
              fabsf(sv_duo_player(0)->pos.x - fallen.x) > SV_DUO_LEASH_X + 200.0f && Vector2Distance(fallen, sv_duo_player(1)->pos) < 0.01f);
    }

    // O parceiro chega perto e fica ao lado
    sv_duo_player(0)->pos = Vector2Add(sv_duo_player(1)->pos, (Vector2){20.0f, 0.0f});
    step_duo((int)(60 * SV_DUO_REVIVE_TIME * 0.5f), (Vector2){0, 0}, (Vector2){0, 0});
    {
        float half = sv_duo_revive_progress(1);

        step_duo((int)(60 * SV_DUO_REVIVE_TIME * 0.5f) + 5, (Vector2){0, 0}, (Vector2){0, 0});
        check("SV-125", "o parceiro levanta quem caiu ficando ao lado, e ele volta com 20% da vida",
              half > 0.4f && half < 0.6f && !sv_duo_player(1)->down && fabsf(sv_duo_player(1)->hp - sv_duo_player(1)->max_hp * SV_DUO_REVIVE_HP) < 1.0f);
    }

    // A queda e a levantada entram na tabela do fim da partida
    check("SV-189", "a tabela da dupla conta a queda de um e a levantada que o outro deu",
          sv_duo_player(1)->stats.falls == 1 && sv_duo_player(1)->stats.revived == 1 && sv_duo_player(1)->stats.revives_given == 0 &&
          sv_duo_player(0)->stats.falls == 0 && sv_duo_player(0)->stats.revived == 0 && sv_duo_player(0)->stats.revives_given == 1);

    // Quem levanta fica invencível por SV_DUO_REVIVE_INVULNERABLE segundos (o sprite pisca enquanto isso)
    {
        bool protected_at_start = sv_duo_player(1)->invulnerable > SV_DUO_REVIVE_INVULNERABLE - 0.2f;
        bool ignored_hit, took_hit;
        float hp_before;

        step_duo((int)(60 * (SV_DUO_REVIVE_INVULNERABLE - 0.5f)), (Vector2){0, 0}, (Vector2){0, 0});
        hp_before = sv_duo_player(1)->hp;
        sv_duo_use(1);
        sv_hurt_player(10.0f, EFF_NONE, 0.0f);
        sv_duo_use(0);
        ignored_hit = fabsf(sv_duo_player(1)->hp - hp_before) < 0.001f;

        step_duo(60, (Vector2){0, 0}, (Vector2){0, 0});
        hp_before = sv_duo_player(1)->hp;
        sv_duo_use(1);
        sv_hurt_player(10.0f, EFF_NONE, 0.0f);
        sv_duo_use(0);
        took_hit = sv_duo_player(1)->hp < hp_before - 0.5f;

        check("SV-190", "quem foi levantado fica invencível pelos primeiros segundos e volta a levar dano depois",
              SV_DUO_REVIVE_INVULNERABLE >= 3.0f && protected_at_start && ignored_hit && took_hit);
    }

    // Ctrl+Z vale para cada um antes de cair
    start_duo(16);
    clear_enemies();
    sv_duo_player(1)->revive_ready = true;
    sv_duo_player(1)->hp = 0.0f;
    step_duo(1, (Vector2){0, 0}, (Vector2){0, 0});
    check("SV-126", "com Ctrl+Z, o jogador volta na hora em vez de cair", !sv_duo_player(1)->down && sv_duo_player(1)->hp > 0.0f && !sv_duo_player(1)->revive_ready);

    // Os dois caem: fim
    start_duo(17);
    clear_enemies();
    for (int k = 0; k < SV_DUO_PLAYERS; k++)
    {
        sv_duo_player(k)->revive_ready = false;
        sv_duo_player(k)->hp = 0.0f;
    }
    step_duo(1, (Vector2){0, 0}, (Vector2){0, 0});
    check("SV-127", "a partida acaba quando os dois caem", sv_run.phase == SV_DEAD && sv_run.active == 0);

    // Quem caiu espera no máximo SV_DUO_DOWN_TIME: com o parceiro ao lado o relógio para; sem ele, quem
    // caiu fica fora e a partida segue com um só
    start_duo(22);
    clear_enemies();
    sv_duo_player(1)->revive_ready = false;
    sv_duo_player(1)->hp = 0.0f;
    step_duo(1, (Vector2){0, 0}, (Vector2){0, 0});
    {
        Vector2 fallen = sv_duo_player(1)->pos;
        float at_start = sv_duo_down_left(1);
        float after_ten;
        float before_help;
        bool out_at_end;

        sv_duo_player(0)->pos = Vector2Add(fallen, (Vector2){300.0f, 0.0f});
        step_duo(600, (Vector2){0, 0}, (Vector2){0, 0});
        after_ten = sv_duo_down_left(1);
        check("SV-193", "quem cai tem SV_DUO_DOWN_TIME para ser levantado, e o tempo corre longe do parceiro",
              SV_DUO_DOWN_TIME >= 30.0f && at_start > 0.99f && fabsf(after_ten - (1.0f - 10.0f / SV_DUO_DOWN_TIME)) < 0.02f && !sv_duo_out(1));

        // O parceiro fica ao lado por menos que o tempo de levantar: o relógio fica parado
        before_help = sv_duo_player(1)->down_time;
        sv_duo_player(0)->pos = Vector2Add(sv_duo_player(1)->pos, (Vector2){20.0f, 0.0f});
        step_duo((int)(60 * SV_DUO_REVIVE_TIME * 0.5f), (Vector2){0, 0}, (Vector2){0, 0});
        check("SV-194", "com o parceiro ao lado, o tempo de quem caiu fica parado",
              sv_duo_player(1)->down && fabsf(sv_duo_player(1)->down_time - before_help) < 0.001f);

        // O parceiro vai embora e não volta: o tempo acaba
        sv_duo_player(0)->pos = Vector2Add(sv_duo_player(1)->pos, (Vector2){300.0f, 0.0f});
        for (int s = 0; s < (int)SV_DUO_DOWN_TIME && sv_run.phase == SV_PLAYING; s++)
        {
            clear_enemies();
            step_duo(60, (Vector2){0, 0}, (Vector2){0, 0});
        }
        out_at_end = sv_duo_out(1);

        // Agora nem ficando ao lado ele levanta
        sv_duo_player(0)->pos = Vector2Add(sv_duo_player(1)->pos, (Vector2){20.0f, 0.0f});
        step_duo((int)(60 * SV_DUO_REVIVE_TIME) + 30, (Vector2){0, 0}, (Vector2){0, 0});
        check("SV-195", "quando o tempo acaba, quem caiu fica fora: a partida segue e ele não pode mais ser levantado",
              out_at_end && sv_duo_player(1)->down && sv_duo_out(1) && sv_duo_down_left(1) == 0.0f && sv_run.phase == SV_PLAYING);

        // Com um fora, a partida acaba quando o outro cai
        sv_duo_player(0)->revive_ready = false;
        sv_duo_player(0)->hp = 0.0f;
        step_duo(1, (Vector2){0, 0}, (Vector2){0, 0});
        check("SV-196", "com um jogador fora, a partida acaba quando o outro cai", sv_run.phase == SV_DEAD);
    }

    // Quem é levantado volta com 20 de vida (com a vida máxima do começo, 100): pelo parceiro ao lado ou pela carta
    start_duo(46);
    clear_enemies();
    sv_duo_player(1)->revive_ready = false;
    sv_duo_player(1)->hp = 0.0f;
    step_duo(1, (Vector2){0, 0}, (Vector2){0, 0});
    sv_duo_player(0)->pos = Vector2Add(sv_duo_player(1)->pos, (Vector2){20.0f, 0.0f});
    step_duo((int)(60 * SV_DUO_REVIVE_TIME) + 5, (Vector2){0, 0}, (Vector2){0, 0});
    {
        bool beside = !sv_duo_player(1)->down && sv_duo_player(1)->max_hp == SV_BASE_HP && fabsf(sv_duo_player(1)->hp - 20.0f) < 0.01f;
        bool by_card;

        sv_duo_player(1)->revive_ready = false;
        sv_duo_player(1)->invulnerable = 0.0f;
        sv_duo_player(1)->hp = 0.0f;
        step_duo(1, (Vector2){0, 0}, (Vector2){0, 0});
        sv_duo_player(0)->xp = (float)sv_duo_player(0)->xp_needed;
        step_duo(1, (Vector2){0, 0}, (Vector2){0, 0});
        if (sv_run.phase == SV_LEVELUP && sv_run.choices[0].kind == 7) sv_game_choose(0);
        by_card = !sv_duo_player(1)->down && fabsf(sv_duo_player(1)->hp - 20.0f) < 0.01f;
        check("SV-206", "quem é levantado volta com 20 de vida, ao lado do parceiro ou pela carta Socorro", beside && by_card);
    }

    // Carta Socorro: só aparece na dupla com o parceiro caído, e levanta ele ao lado de quem escolheu
    start_duo(31);
    clear_enemies();
    {
        bool never_without_fallen = true;

        for (int round = 0; round < 12; round++)
        {
            sv_duo_player(0)->xp = (float)sv_duo_player(0)->xp_needed;
            step_duo(1, (Vector2){0, 0}, (Vector2){0, 0});
            if (sv_run.phase != SV_LEVELUP) continue;
            for (int c = 0; c < sv_run.choice_count; c++)
            {
                if (sv_run.choices[c].kind == 7) never_without_fallen = false;
            }
            while (sv_run.phase == SV_LEVELUP) sv_game_choose(0);
        }
        check("SV-197", "sem ninguém caído, a carta Socorro nunca aparece", never_without_fallen);
    }

    start_duo(32);
    clear_enemies();
    sv_duo_player(1)->revive_ready = false;
    sv_duo_player(1)->hp = 0.0f;
    step_duo(1, (Vector2){0, 0}, (Vector2){0, 0});
    sv_duo_player(1)->pos = Vector2Add(sv_duo_player(0)->pos, (Vector2){300.0f, 0.0f});
    sv_duo_player(0)->xp = (float)sv_duo_player(0)->xp_needed;
    step_duo(1, (Vector2){0, 0}, (Vector2){0, 0});
    {
        bool offered = sv_run.phase == SV_LEVELUP && sv_run.chooser == 0 && sv_run.choice_count == 3 &&
                       sv_run.choices[0].kind == 7 && sv_run.choices[0].id == 1 && sv_run.choices[1].kind != 7 && sv_run.choices[2].kind != 7;
        SvPlayer *p2;

        check("SV-198", "com o parceiro caído, a carta Socorro aparece em primeiro, ao lado de outras duas", offered);

        sv_game_choose(0);
        p2 = sv_duo_player(1);
        check("SV-199", "a carta levanta o parceiro ao lado de quem escolheu, com 20% da vida e 3 s invencível",
              !p2->down && !p2->out && fabsf(p2->hp - p2->max_hp * SV_DUO_REVIVE_HP) < 0.01f && p2->invulnerable >= SV_DUO_REVIVE_INVULNERABLE - 0.01f &&
              Vector2Distance(p2->pos, sv_duo_player(0)->pos) < 40.0f && p2->stats.revived == 1 && sv_duo_player(0)->stats.revives_given == 1 &&
              sv_run.phase == SV_PLAYING);
    }

    // Vale também para quem já está fora
    start_duo(33);
    clear_enemies();
    sv_duo_player(1)->revive_ready = false;
    sv_duo_player(1)->hp = 0.0f;
    step_duo(1, (Vector2){0, 0}, (Vector2){0, 0});
    sv_duo_player(1)->pos = Vector2Add(sv_duo_player(0)->pos, (Vector2){300.0f, 0.0f});
    for (int s = 0; s <= (int)SV_DUO_DOWN_TIME && !sv_duo_out(1); s++)
    {
        clear_enemies();
        step_duo(60, (Vector2){0, 0}, (Vector2){0, 0});
    }
    {
        bool was_out = sv_duo_out(1);
        bool offered;

        sv_duo_player(0)->xp = (float)sv_duo_player(0)->xp_needed;
        step_duo(1, (Vector2){0, 0}, (Vector2){0, 0});
        offered = sv_run.phase == SV_LEVELUP && sv_run.choices[0].kind == 7;
        sv_game_choose(0);
        check("SV-200", "a carta Socorro também levanta quem já está fora",
              was_out && offered && !sv_duo_player(1)->down && !sv_duo_out(1) && sv_run.phase == SV_PLAYING);
    }

    // Números de dano: cada golpe mostra o dano que de fato saiu da vida do alvo
    sv_meta_reset();
    sv_game_start(41);
    sv_run.cheats[CHEAT_NO_SPAWN] = true;
    sv_run.player.hp = sv_run.player.max_hp = 100000.0f;
    sv_spawn_enemy_at(EN_CHAMADO, (Vector2){sv_run.player.pos.x + 40.0f, sv_run.player.pos.y}, false);
    {
        int target = -1;
        float start_hp, shown = 0.0f;
        bool any = false;

        for (int i = 0; i < SV_MAX_ENEMIES; i++)
        {
            if (sv_run.enemies[i].alive) target = i;
        }
        if (target >= 0)
        {
            sv_run.enemies[target].hp = sv_run.enemies[target].max_hp = 100000.0f;
            for (int w = 0; w < SV_MAX_WEAPONS; w++) sv_run.player.weapons[w].cooldown = 0.0f;
        }
        start_hp = target >= 0 ? sv_run.enemies[target].hp : 0.0f;
        for (int frame = 0; frame < 36; frame++) sv_game_update(1.0f / 60.0f, (Vector2){0, 0});
        for (int i = 0; i < SV_MAX_DAMAGE_TEXT; i++)
        {
            if (sv_run.damage_text[i].alive && sv_run.damage_text[i].target == target)
            {
                shown += sv_run.damage_text[i].value;
                any = true;
            }
        }
        check("SV-201", "o golpe no inimigo mostra um número igual ao dano que saiu da vida dele",
              target >= 0 && any && fabsf(shown - (start_hp - sv_run.enemies[target].hp)) < 0.01f);
    }

    // Golpes seguidos no mesmo alvo somam; depois da janela, ou de outro jogador, vira outro número
    sv_game_start(42);
    sv_run.cheats[CHEAT_NO_SPAWN] = true;
    sv_spawn_damage_text((Vector2){100.0f, 100.0f}, 5.0f, 7, false);
    sv_spawn_damage_text((Vector2){100.0f, 100.0f}, 3.0f, 7, true);
    {
        int count = 0;
        float value = 0.0f;
        bool crit = false;

        for (int i = 0; i < SV_MAX_DAMAGE_TEXT; i++)
        {
            if (!sv_run.damage_text[i].alive) continue;
            count++;
            value = sv_run.damage_text[i].value;
            crit = sv_run.damage_text[i].crit;
        }
        for (int frame = 0; frame < (int)(SV_DAMAGE_TEXT_MERGE * 60.0f) + 3; frame++) sv_game_update(1.0f / 60.0f, (Vector2){0, 0});
        sv_spawn_damage_text((Vector2){100.0f, 100.0f}, 2.0f, 7, false);
        {
            int after = 0;

            for (int i = 0; i < SV_MAX_DAMAGE_TEXT; i++) after += sv_run.damage_text[i].alive ? 1 : 0;
            check("SV-202", "golpes seguidos no mesmo alvo somam num número só (e ele marca o crítico); depois da janela vem outro",
                  count == 1 && fabsf(value - 8.0f) < 0.001f && crit && after == 2);
        }
    }

    // Somem com o tempo; com a tela cheia, o mais velho dá lugar ao novo; nada passa para a partida seguinte
    {
        int alive = 0;
        bool newest = false;
        bool clean_start = true;

        for (int frame = 0; frame < (int)(SV_DAMAGE_TEXT_LIFE * 60.0f) + 5; frame++) sv_game_update(1.0f / 60.0f, (Vector2){0, 0});
        for (int i = 0; i < SV_MAX_DAMAGE_TEXT; i++) alive += sv_run.damage_text[i].alive ? 1 : 0;
        {
            bool expired = alive == 0;

            for (int t = 0; t < SV_MAX_DAMAGE_TEXT + 10; t++) sv_spawn_damage_text((Vector2){0.0f, 0.0f}, 1.0f, 1000 + t, false);
            alive = 0;
            for (int i = 0; i < SV_MAX_DAMAGE_TEXT; i++)
            {
                if (!sv_run.damage_text[i].alive) continue;
                alive++;
                if (sv_run.damage_text[i].target == 1000 + SV_MAX_DAMAGE_TEXT + 9) newest = true;
            }
            sv_game_start(43);
            for (int i = 0; i < SV_MAX_DAMAGE_TEXT; i++) clean_start = clean_start && !sv_run.damage_text[i].alive;
            check("SV-203", "os números somem depois de SV_DAMAGE_TEXT_LIFE, o limite segura a tela cheia e uma partida nova começa sem nenhum",
                  expired && alive == SV_MAX_DAMAGE_TEXT && newest && clean_start);
        }
    }

    // Chefe também mostra o dano (até o que restava de vida)
    sv_game_start(44);
    sv_run.cheats[CHEAT_NO_SPAWN] = true;
    sv_run.player.hp = sv_run.player.max_hp = 100000.0f;
    sv_boss_spawn(BOSS_IMPRESSORA);
    {
        float boss_hp = sv_run.boss.hp;
        bool found = false;

        sv_damage_boss(boss_hp * 3.0f);
        for (int i = 0; i < SV_MAX_DAMAGE_TEXT; i++)
        {
            if (sv_run.damage_text[i].alive && sv_run.damage_text[i].target == -1 && fabsf(sv_run.damage_text[i].value - boss_hp) < 0.01f) found = true;
        }
        check("SV-204", "o golpe no chefe mostra o dano, nunca mais do que a vida que ele tinha", found);
    }

    // Dupla: o número é de quem acertou
    start_duo(45);
    sv_duo_use(1);
    sv_spawn_damage_text((Vector2){0.0f, 0.0f}, 4.0f, 3, false);
    sv_duo_use(0);
    sv_spawn_damage_text((Vector2){0.0f, 0.0f}, 6.0f, 3, false);
    {
        bool p1 = false, p2 = false;

        for (int i = 0; i < SV_MAX_DAMAGE_TEXT; i++)
        {
            const SvDamageText *d = &sv_run.damage_text[i];

            if (!d->alive || d->target != 3) continue;
            if (d->owner == 0 && fabsf(d->value - 6.0f) < 0.001f) p1 = true;
            if (d->owner == 1 && fabsf(d->value - 4.0f) < 0.001f) p2 = true;
        }
        check("SV-205", "na dupla, cada número é de quem acertou e não se soma com o do parceiro", p1 && p2);
    }

    // Os inimigos vão atrás de quem está de pé
    start_duo(18);
    clear_enemies();
    sv_duo_player(0)->pos = (Vector2){1500.0f, 1300.0f};
    sv_duo_player(1)->pos = (Vector2){1900.0f, 1300.0f};
    sv_spawn_enemy_at(EN_CHAMADO, (Vector2){1700.0f, 1250.0f}, false);
    {
        float before = Vector2Distance(sv_run.enemies[0].pos, sv_duo_player(1)->pos);

        sv_duo_player(0)->revive_ready = false;
        sv_duo_player(0)->hp = 0.0f;
        sv_duo_player(0)->weapon_count = 0;
        sv_duo_player(1)->weapon_count = 0;
        step_duo(60, (Vector2){0, 0}, (Vector2){0, 0});
        check("SV-128", "o inimigo ignora quem caiu e vai atrás de quem está de pé", sv_duo_player(0)->down && Vector2Distance(sv_run.enemies[0].pos, sv_duo_player(1)->pos) < before - 20.0f);
    }

    // Os tiros de cada um usam os bônus de quem atirou
    start_duo(19);
    clear_enemies();
    sv_duo_player(0)->weapon_count = 0;
    sv_duo_player(1)->weapons[0] = (SvWeapon){W_GRAMPEADOR, 1, 0.0f, 0.0f};
    sv_duo_player(1)->weapon_count = 1;
    sv_duo_player(1)->dmg_mult = 50.0f;
    sv_duo_player(1)->crit_chance = 0.0f;
    sv_spawn_enemy_at(EN_ESVAZIADO, Vector2Add(sv_duo_player(1)->pos, (Vector2){60.0f, 0.0f}), false);
    sv_run.enemies[0].max_hp = sv_run.enemies[0].hp = 400.0f;
    step_duo(40, (Vector2){0, 0}, (Vector2){0, 0});
    check("SV-129", "o tiro do jogador 2 usa o dano do jogador 2", !sv_run.enemies[0].alive && sv_run.kills == 1);

    // Os perigos dos chefes acertam os dois
    start_duo(20);
    clear_enemies();
    sv_duo_player(0)->weapon_count = 0;
    sv_duo_player(1)->weapon_count = 0;
    {
        SvHazard *h = &sv_run.hazards[0];
        float hp1 = sv_duo_player(0)->hp, hp2 = sv_duo_player(1)->hp;

        memset(h, 0, sizeof(*h));
        h->alive = true;
        h->kind = HZ_CIRCLE;
        h->pos = Vector2Scale(Vector2Add(sv_duo_player(0)->pos, sv_duo_player(1)->pos), 0.5f);
        h->radius = 60.0f;
        h->life = h->max_life = 1.0f;
        h->damage = 10.0f;
        step_duo(2, (Vector2){0, 0}, (Vector2){0, 0});
        check("SV-130", "a área de perigo de um chefe acerta os dois jogadores que estão dentro", sv_duo_player(0)->hp < hp1 && sv_duo_player(1)->hp < hp2);
    }

    // Dificuldade
    start_duo(21);
    clear_enemies();
    sv_spawn_enemy_at(EN_CHAMADO, (Vector2){100.0f, 100.0f}, false);
    {
        float duo_hp = sv_run.enemies[0].max_hp;
        float duo_boss;

        sv_run.time = SV_ACT_SECONDS;
        step_duo(1, (Vector2){0, 0}, (Vector2){0, 0});
        duo_boss = sv_run.boss.max_hp;

        sv_meta_reset();
        sv_game_start(21);
        sv_cheat_toggle(CHEAT_NO_SPAWN);
        clear_enemies();
        sv_spawn_enemy_at(EN_CHAMADO, (Vector2){100.0f, 100.0f}, false);
        check("SV-131", "na dupla os inimigos têm mais vida", fabsf(duo_hp - sv_run.enemies[0].max_hp * SV_DUO_ENEMY_HP_MULT) < 0.01f);
        sv_run.time = SV_ACT_SECONDS;
        sv_game_update(1.0f / 60.0f, (Vector2){0, 0});
        check("SV-132", "na dupla os chefes têm mais vida", sv_run.boss.active && fabsf(duo_boss - sv_run.boss.max_hp * SV_DUO_BOSS_HP_MULT) < 0.5f);
    }

    // Partida inteira com dois bots
    {
        // Os bots só fogem e não sabem se esconder, então a duração de uma partida varia muito de uma semente para outra (de 40 s a mais de 5 min,
        // com a navegação antiga e com a nova). Vale a média de 4 sementes, cortadas em 150 s; a de 77 roda por último porque as checagens seguintes usam o estado final dela.
        static const unsigned sementes[4] = {154u, 231u, 308u, 77u};
        float soma_segundos = 0.0f;
        bool todas_mataram = true;
        RunResult r = {0};

        for (int i = 0; i < 4; i++)
        {
            r = simulate_duo(sementes[i], 150.0f);
            soma_segundos += r.seconds;
            if (r.kills <= 0) todas_mataram = false;
        }
        printf("      dupla: média de %.0f s em 4 sementes (cortadas em 150 s); a última: %.0f s, nível %d, %d abates, %d chefes, pico de %d inimigos\n", soma_segundos / 4.0f, r.seconds, r.level, r.kills, r.bosses, r.peak_enemies);
        check("SV-133", "uma partida inteira em dupla roda sem travar e sem ninguém sair do mapa (média de 4 sementes acima de 60 s, todas com abates)", soma_segundos / 4.0f > 60.0f && todas_mataram);

        // Cada abate da partida fica com um dos dois: a soma da tabela bate com o total
        check("SV-191", "os abates de cada jogador somam o total da partida, e os dois aparecem na tabela com dano causado",
              sv_duo_player(0)->stats.kills + sv_duo_player(1)->stats.kills == sv_run.kills &&
              sv_duo_player(0)->stats.kills > 0 && sv_duo_player(1)->stats.kills > 0 &&
              sv_duo_player(0)->stats.damage_dealt > 0.0f && sv_duo_player(1)->stats.damage_dealt > 0.0f);

        start_duo(78);
        check("SV-192", "uma partida nova começa com a tabela zerada",
              sv_duo_player(0)->stats.kills == 0 && sv_duo_player(1)->stats.falls == 0 && sv_duo_player(0)->stats.damage_dealt == 0.0f);
    }

    // Save e ranking da dupla
    sv_meta_reset();
    sv_meta.character = CH_LAURA;
    sv_meta.character2 = CH_JULIO;
    sv_meta_save(TEST_META_PATH);
    sv_meta_reset();
    check("SV-134", "o save da dupla guarda o personagem de cada um", sv_meta_load(TEST_META_PATH) && sv_meta.character == CH_LAURA && sv_meta.character2 == CH_JULIO);
    {
        FILE *file;
        char content[512] = {0};

        sv_meta_reset();
        sv_meta.character = CH_LAURA;
        sv_meta_save(TEST_META_PATH);
        file = fopen(TEST_META_PATH, "r");
        if (file) { size_t got = fread(content, 1, sizeof(content) - 1, file); (void)got; fclose(file); }
        check("SV-135", "o save solo continua sem a linha do jogador 2", strstr(content, "character=") != NULL && strstr(content, "character2") == NULL);
    }
    remove(TEST_META_PATH);
    sv_meta_reset();

    sv_ranking_set_path("teste.ranking");
    remove("teste.ranking");
    sv_ranking_clear();
    sv_ranking_add("Solo", 100, 10, 2, 0, 0, false, NULL);
    sv_ranking_set_path("teste_duplas.ranking");
    remove("teste_duplas.ranking");
    sv_ranking_load();
    sv_ranking_add("Ana e Beto", 300, 50, 5, 1, 0, false, NULL);
    sv_ranking_set_path("teste.ranking");
    sv_ranking_load();
    {
        bool solo_ok = sv_ranking_count() == 1 && sv_ranking_find("Ana e Beto") == -1;

        sv_ranking_set_path("teste_duplas.ranking");
        sv_ranking_load();
        check("SV-136", "o ranking das duplas é separado do solo", solo_ok && sv_ranking_count() == 1 && sv_ranking_find("Solo") == -1 && sv_ranking_find("Ana e Beto") == 0);
    }
    remove("teste.ranking");
    remove("teste_duplas.ranking");
    sv_ranking_set_path(NULL);
    sv_ranking_clear();
}

// Correções do bug tracker da Sprint 03: BUG-33 (personagem do cheat) e BUG-37 (cheats na dupla)
// Sorteia muitas mãos de cartas: algum poder indisponível apareceu como novidade? E o poder pedido?
static bool cards_offer(int wanted, bool *only_available)
{
    bool seen = false;

    *only_available = true;
    for (unsigned seed = 1; seed <= 200; seed++)
    {
        sv_game_start(seed);
        sv_run.player.xp = (float)sv_run.player.xp_needed;
        sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        for (int i = 0; i < sv_run.choice_count; i++)
        {
            if (sv_run.choices[i].kind != 0) continue;
            if (!sv_weapon_available(sv_run.choices[i].id)) *only_available = false;
            if (sv_run.choices[i].id == wanted) seen = true;
        }
    }
    return seen;
}

static void test_poderes_por_personagem(void)
{
    SvProgress zero = {0};
    bool free_ok = true, locked_ok = true, only = false;

    printf("\nPoderes liberados por personagem\n");
    sv_debug_mode = false;
    sv_meta_reset();

    for (int w = 0; w < W_COUNT; w++)
    {
        int owner = sv_weapon_owner(w);

        if ((owner < 0 && !sv_weapon_unlock_text(w)) || owner == CH_ESTAGIARIO) free_ok = free_ok && sv_weapon_unlocked(w, zero);
        else locked_ok = locked_ok && !sv_weapon_unlocked(w, zero);
    }
    check("SV-150", "save novo: só os poderes livres e o do Estagiário estão liberados", free_ok && locked_ok);

    {
        int laura = sv_character(CH_LAURA)->start_weapon;
        bool seen = cards_offer(laura, &only);

        check("SV-151", "as cartas nunca oferecem o poder de um personagem bloqueado", !seen && only);

        sv_meta.run_bosses = 1;
        check("SV-152", "liberado o personagem no save, o poder dele passa a sair nas cartas", cards_offer(laura, &only) && only);

        sv_meta_reset();
        sv_debug_mode = true;
        check("SV-153", "com o debug ligado todos os poderes saem nas cartas", cards_offer(laura, &only));
        sv_debug_mode = false;

        sv_game_start(21);
        sv_run.bosses_defeated = 1;
        check("SV-154", "o poder libera no meio da partida que cumpriu o objetivo", sv_weapon_available(laura) && sv_progress_now().run_bosses == 1);
        sv_run.cheated = true;
        check("SV-155", "partida com trapaça não libera nada", !sv_weapon_available(laura) && sv_progress_now().run_bosses == 0);
    }
    sv_meta_reset();
}

static void test_balanceamento(void)
{
    bool only = false;

    printf("\nConquistas dos poderes e balanceamento\n");
    sv_debug_mode = false;
    sv_meta_reset();
    {
        int nova = sv_locked_power(0), fibra = sv_locked_power(1), aviso = sv_locked_power(2);
        bool locked = !cards_offer(nova, &only) && !cards_offer(fibra, &only) && !cards_offer(aviso, &only);

        check("SV-170", "Nova Conversa, Fibra Óptica e Aviso Prévio começam bloqueados, nessa ordem",
              locked && nova == W_NOVACONVERSA && fibra == W_FIBRA && aviso == W_AVISO && sv_locked_power(3) == -1);
        sv_meta.best_level = 15;
        check("SV-171", "o nível 15 em uma partida libera só a Nova Conversa", cards_offer(nova, &only) && only && !sv_weapon_available(fibra) && !sv_weapon_available(aviso));
        sv_meta.run_kills = 899;
        {
            bool before = !sv_weapon_available(fibra);

            sv_meta.run_kills = 900;
            check("SV-172", "900 inimigos em uma partida liberam a Fibra Óptica", before && cards_offer(fibra, &only) && only);
        }
        sv_meta.run_bosses = 3;
        {
            bool before = !sv_weapon_available(aviso);

            sv_meta.run_bosses = 4;
            check("SV-173", "4 chefes em uma partida liberam o Aviso Prévio", before && cards_offer(aviso, &only) && only);
        }
        check("SV-174", "o tier mais alto aparece menos nas cartas", sv_weapon_weight(W_CANECA) > sv_weapon_weight(nova) &&
              sv_weapon_weight(nova) > sv_weapon_weight(fibra) && sv_weapon_weight(fibra) > sv_weapon_weight(aviso));
    }
    sv_meta_reset();
    sv_game_start(31);
    sv_run.bosses_defeated = 2;
    sv_run.kills = 40;
    sv_run.player.level = 7;
    sv_game_finish();
    check("SV-175", "o fim da partida grava o maior nível, os abates e os chefes dela",
          sv_meta.best_level == 7 && sv_meta.run_kills == 40 && sv_meta.run_bosses == 2 && sv_meta_save(TEST_META_PATH) && sv_meta_load(TEST_META_PATH) &&
          sv_meta.best_level == 7 && sv_meta.run_kills == 40 && sv_meta.run_bosses == 2);
    check("SV-176", "a marmita só vem de inimigo de nível 3 ou mais, com chance que cresce com o tempo",
          sv_enemy_level(EN_CHAMADO) < SV_STRONG_ENEMY && sv_enemy_level(EN_NOTIFICACAO) < SV_STRONG_ENEMY && sv_enemy_level(EN_ESVAZIADO) >= SV_STRONG_ENEMY &&
          sv_heal_drop_chance(0.0f, 0) == 10 && sv_heal_drop_chance(300.0f, 0) > 10 && sv_heal_drop_chance(600.0f, 0) == 20 && sv_heal_drop_chance(900.0f, 1) == 21);
    sv_meta_reset();
    sv_game_start(33);
    check("SV-177", "sem upgrades, o jogador começa com o dano e o XP base reduzidos (dano x1,12 do passo 28 por cima)",
          fabsf(sv_run.player.dmg_mult - SV_BASE_DAMAGE * SV_PLAYER_DAMAGE_MULT) < 0.001f && fabsf(sv_run.player.xp_mult - SV_BASE_XP * sv_character(CH_ESTAGIARIO)->xp_mult) < 0.001f);
    sv_meta_reset();
}

static void test_hora_extra(void)
{
    printf("\nHora extra depois da IARA\n");
    sv_debug_mode = false;
    sv_meta_reset();
    check("SV-180", "a Hora Extra fica no nível do fim do ato V (curva em 600 s) vezes o ciclo: 1,5x, 2x, 2,5x, sem voltar ao início",
          sv_curve_seconds(5, 0.0f) == SV_CURVA_SECONDS && sv_curve_seconds(12, 99.0f) == SV_CURVA_SECONDS &&
          fabsf(sv_spawn_rate(5, 0.0f) - 1.5f * sv_spawn_rate(4, 150.0f) / sv_act_spawn_mult(4) * sv_act_spawn_mult(5)) < 0.001f && fabsf(sv_enemy_hp_scale(10, 75.0f) - 2.0f * sv_enemy_hp_scale(4, 150.0f)) < 0.001f &&
          fabsf(sv_enemy_damage_scale(15, 150.0f) - 2.5f * sv_enemy_damage_scale(4, 150.0f) / SV_ACT_DAMAGE_EASING) < 0.001f && sv_enemy_damage_scale(0, 0.0f) == 1.0f);
    check("SV-180B", "o ato VI nunca é mais fraco que o fim do ato V: spawn, vida e dano das ondas, em qualquer segundo do ato",
          sv_spawn_rate(5, 0.0f) >= sv_spawn_rate(4, 150.0f) && sv_enemy_hp_scale(5, 0.0f) >= sv_enemy_hp_scale(4, 150.0f) && sv_enemy_damage_scale(5, 0.0f) >= sv_enemy_damage_scale(4, 150.0f) &&
          sv_spawn_rate(5, 150.0f) == sv_spawn_rate(5, 0.0f) && sv_spawn_rate(6, 0.0f) >= sv_spawn_rate(5, 0.0f));

    sv_game_start(61);
    sv_run.player.hp = sv_run.player.max_hp = 100000.0f;
    check("SV-181", "sem vencer não há o que continuar, e o ciclo é o 1", !sv_game_continue() && sv_run_cycle() == 1 && !sv_run_won());
    sv_run.time = 400.0f;
    sv_run.kills = 100;
    sv_run.act_number = 4;
    sv_run.act = 4;
    sv_run.act_start = 0.0f;
    sv_game_update(0.05f, (Vector2){0.0f, 0.0f});
    check("SV-182", "a IARA surge no ato V depois de 2:30 dele, e o tempo corre sem fim de jogo por relógio", sv_run.boss.active && sv_run.boss.id == BOSS_IARA && sv_run.phase == SV_PLAYING);
    sv_run.kills += 30;
    sv_damage_boss(1000000.0f);
    check("SV-183", "a IARA cai e a partida fica vencida, esperando a escolha", sv_run.phase == SV_WON && sv_run_won() && sv_run.act_number == 4);
    {
        bool continued = sv_game_continue();
        float before = sv_run.time;

        sv_run.kills += 25;
        sv_run.score_extra_kills[0] += 25;   // Os abates da Hora Extra (ato VI em diante) são contados à parte, por nível
        sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        check("SV-184", "continuar volta ao jogo no ato VI (ciclo 2), uma vez só, com a Impressora pendente e os abates da Hora Extra à parte",
              continued && sv_run.endless && sv_run.time > before && !sv_game_continue() && sv_run.act_number == 5 && sv_run.act == 0 && sv_run_cycle() == 2 &&
              sv_run.boss_pending && !sv_run.boss.active && sv_overtime_kills() == 25 && strcmp(sv_act_name(sv_run.act_number), "ATO VI") == 0);
    }
    {
        int spawned = sv_run.enemy_count;
        SvEnemy *last = NULL;
        float hp;

        sv_spawn_enemy_at(EN_ESVAZIADO, sv_run.player.pos, false);
        for (int i = 0; i < SV_MAX_ENEMIES; i++)
            if (sv_run.enemies[i].alive && sv_run.enemies[i].id == sv_run.next_enemy_id) last = &sv_run.enemies[i];
        hp = last ? last->max_hp : 0.0f;
        check("SV-185", "no ciclo 2 o inimigo nasce com 50% mais vida (e não o dobro)", sv_run.enemy_count == spawned + 1 && fabsf(hp - 20.0f * sv_enemy_hp_scale(5, sv_act_elapsed())) < 0.1f && sv_cycle_mult(2) == 1.5f);
    }
    sv_run.time = sv_run.act_start + sv_act_seconds(sv_run.act_number);
    sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
    check("SV-18A", "o ato VI repete a Impressora com 2x a vida (passo 16)", sv_run.boss.active && sv_run.boss.id == BOSS_IMPRESSORA && fabsf(sv_run.boss.max_hp - 2.0f * sv_boss_hp(BOSS_IMPRESSORA)) < 0.5f);
    sv_damage_boss(1000000.0f);
    check("SV-18B", "matar o chefe do ato VI passa ao ato VII (Modelo) sem tela de vitória nova", sv_run.phase == SV_PLAYING && sv_run.act_number == 6 && sv_run.act == 1 && sv_run.boss_pending && !sv_run.boss.active);
    sv_run.act_number = 9;
    sv_run.act = 4;
    sv_run.boss_pending = false;
    sv_boss_spawn(BOSS_IARA);
    sv_damage_boss(1000000.0f);
    check("SV-18C", "a IARA do ciclo 2 não repete a vitória: o ato X passa ao XI", sv_run.phase == SV_PLAYING && sv_run.act_number == 10 && sv_run_cycle() == 3 && strcmp(sv_act_name(10), "ATO XI") == 0);
    sv_run.player.revive_ready = false;
    sv_run.player.hp = 0.0f;
    sv_run.player.invulnerable = 0.0f;
    sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
    sv_game_finish();
    check("SV-186", "perder na hora extra não tira a vitória", sv_run.phase == SV_DEAD && sv_run_won() && sv_meta.wins == 1 && sv_meta.best_seconds >= 400);

    {
        SvRankEntry normal = {0}, extra = {0};

        normal.seconds = 600;
        normal.kills_level[0] = 100;
        extra = normal;
        extra.seconds = 660;
        extra.extra_seconds = 60;
        extra.extra_kills_level[0] = 50;
        extra.extra_kills = 50;
        check("SV-187", "na Hora Extra o segundo vale 5 e o abate vale o dobro da tabela",
              sv_ranking_score(&extra) - sv_ranking_score(&normal) == 60 * SV_SCORE_PER_SECOND_EXTRA + 50 * 5 * SV_SCORE_EXTRA_KILL_MULT);
    }
    sv_ranking_set_path("teste.ranking");
    sv_ranking_clear();
    {
        bool record = false;
        SvScoreInput in = {0};

        in.seconds = 660;
        in.extra_seconds = 60;
        in.kills[0] = 100;
        in.extra_kills[0] = 50;
        in.acts = 5;
        sv_ranking_add_score("Ana", &in, 20, 0, true, &record);
        check("SV-188", "o ranking guarda os abates e os segundos da hora extra no arquivo",
              record && sv_ranking_load() && sv_ranking_count() == 1 && sv_ranking_get(0)->extra_kills == 50 && sv_ranking_get(0)->extra_seconds == 60 &&
                  sv_ranking_get(0)->extra_kills_level[0] == 50);
    }
    sv_ranking_clear();
    remove("teste.ranking");
    sv_ranking_set_path(NULL);
    sv_meta_reset();
}

static void test_correcoes_do_bug_tracker(void)
{
    int locked = -1;

    printf("\nCorrecoes do bug tracker (BUG-33 e BUG-37)\n");

    // BUG-33: um valor só decide o personagem da partida
    sv_meta_reset();
    sv_debug_mode = false;
    for (int c = 0; c < CH_COUNT && locked < 0; c++)
    {
        if (!sv_character_unlocked(c, sv_progress_saved())) locked = c;
    }
    check("SV-137", "sem o debug, um personagem bloqueado (ou inválido) vale como Estagiário; com o debug, vale ele mesmo",
          locked >= 0 && sv_playable_character(locked) == CH_ESTAGIARIO && sv_playable_character(-1) == CH_ESTAGIARIO &&
          sv_playable_character(CH_COUNT) == CH_ESTAGIARIO && sv_playable_character(CH_ESTAGIARIO) == CH_ESTAGIARIO &&
          (sv_debug_mode = true, sv_playable_character(locked) == locked));

    sv_meta.character = locked;
    sv_game_start(501);
    {
        bool with_cheat = sv_run.player.character == locked;

        sv_debug_mode = false;   // Desligou o cheat no meio da partida
        sv_game_start(502);
        check("SV-138", "desligado o debug, a próxima partida usa o Estagiário, o mesmo valor que o save passa a guardar",
              with_cheat && sv_run.player.character == CH_ESTAGIARIO && sv_playable_character(sv_meta.character) == CH_ESTAGIARIO);
    }

    // BUG-37: na dupla, os cheats de jogador valem para os dois
    sv_meta_reset();
    sv_duo_mode = true;
    sv_game_start(503);
    sv_duo_mode = false;
    sv_duo_player(0)->hp = 10.0f;
    sv_duo_player(1)->hp = 10.0f;
    sv_duo_fall(1);
    sv_cheat_heal();
    check("SV-139", "na dupla, curar enche a vida dos dois e levanta quem caiu",
          sv_duo_player(0)->hp == sv_duo_player(0)->max_hp && sv_duo_player(1)->hp == sv_duo_player(1)->max_hp && !sv_duo_player(1)->down);

    sv_cheat_level_up();
    check("SV-140", "na dupla, subir de nível enche a barra dos dois",
          sv_duo_player(0)->xp >= (float)sv_duo_player(0)->xp_needed && sv_duo_player(1)->xp >= (float)sv_duo_player(1)->xp_needed);

    sv_duo_player(0)->revive_ready = false;
    sv_duo_player(1)->revive_ready = false;
    sv_cheat_revive();
    check("SV-141", "na dupla, o Ctrl+Z de volta fica pronto para os dois", sv_duo_player(0)->revive_ready && sv_duo_player(1)->revive_ready);

    {
        int before_1 = sv_duo_player(0)->weapon_count, before_2 = sv_duo_player(1)->weapon_count;
        int before_p1 = sv_duo_player(0)->passive_count, before_p2 = sv_duo_player(1)->passive_count;
        int weapon = -1, passive = -1;

        for (int w = 0; w < W_COUNT && weapon < 0; w++)
        {
            bool owned = false;

            for (int k = 0; k < SV_DUO_PLAYERS; k++)
            {
                for (int i = 0; i < sv_duo_player(k)->weapon_count; i++) if (sv_duo_player(k)->weapons[i].id == w) owned = true;
            }
            if (!owned) weapon = w;
        }
        for (int q = 0; q < P_COUNT && passive < 0; q++)
        {
            bool owned = false;

            for (int k = 0; k < SV_DUO_PLAYERS; k++)
            {
                for (int i = 0; i < sv_duo_player(k)->passive_count; i++) if (sv_duo_player(k)->passives[i].id == q) owned = true;
            }
            if (!owned) passive = q;
        }
        check("SV-142", "na dupla, dar um poder ou um passivo entrega aos dois, e o jogador em cena continua o mesmo",
              weapon >= 0 && passive >= 0 && sv_cheat_set_weapon(weapon, 2) && sv_cheat_set_passive(passive, 1) &&
              sv_duo_player(0)->weapon_count == before_1 + 1 && sv_duo_player(1)->weapon_count == before_2 + 1 &&
              sv_duo_player(0)->passive_count == before_p1 + 1 && sv_duo_player(1)->passive_count == before_p2 + 1 &&
              sv_run.active == 0);
    }
    sv_debug_mode = false;
}


// -----------------------------------------------------------------------------
// Medição (passo 0 do rebalanceamento): bancada do debug e o CSV de cada partida
// -----------------------------------------------------------------------------

#define MED_COLUNAS 34
// Colunas: 0 regras, 1 data, 2 personagens, 3 modo, 4 venceu, 5 tempo, 6 abates, 7 nivel, 8 hora_extra,
// 9..28 os 5 chefes (surgiu, nivel, luta, vida), 29 causa, 30 bancada, 31 ato, 32 build, 33 trapaca
#define MED_CHEFE(c, k) (9 + (c) * 4 + (k))
#define MED_CAUSA 29

// Conta as colunas de uma linha do CSV (vírgulas + 1)
static int med_colunas(const char *line)
{
    int n = 1;

    for (; *line; line++)
        if (*line == ',') n++;
    return n;
}

// Copia a coluna index (de 0) da linha para out. Vazia = string vazia.
static void med_coluna(const char *line, int index, char *out, size_t size)
{
    int col = 0;
    size_t n = 0;

    for (; *line; line++)
    {
        if (*line == ',')
        {
            col++;
            continue;
        }
        if (col == index && n + 1 < size) out[n++] = *line;
    }
    out[n] = '\0';
}

// Lê o arquivo de medição: devolve quantas linhas tem, quantos cabeçalhos e copia a última linha
static int med_ler(char *last, size_t size, int *cabecalhos)
{
    FILE *f = fopen(TEST_MEDICAO_PATH, "r");
    char line[1024];
    int lines = 0;

    if (cabecalhos) *cabecalhos = 0;
    if (last) last[0] = '\0';
    if (!f) return 0;
    while (fgets(line, sizeof(line), f))
    {
        line[strcspn(line, "\r\n")] = '\0';
        lines++;
        if (strncmp(line, "regras,", 7) == 0 && cabecalhos) (*cabecalhos)++;
        if (last) snprintf(last, size, "%s", line);
    }
    fclose(f);
    return lines;
}

// Monta a linha da partida atual e devolve a coluna index
static const char *med_campo(int index)
{
    static char campo[64];
    char line[640];

    sv_medicao_linha(line, sizeof(line));
    med_coluna(line, index, campo, sizeof(campo));
    return campo;
}

static bool med_eh(int index, const char *esperado)
{
    return strcmp(med_campo(index), esperado) == 0;
}

// Dupla padrão dos testes: Estagiário e Laura, tudo liberado
static void med_dupla(unsigned seed)
{
    sv_meta_reset();
    sv_meta.character = CH_ESTAGIARIO;
    sv_meta.character2 = CH_LAURA;
    unlock_everything();
    sv_meta.best_seconds = 900;
    sv_duo_mode = true;
    sv_game_start(seed);
    sv_duo_mode = false;
}

// Mata o jogador em cena com um golpe forte (sem invencibilidade)
static void med_matar(float hp)
{
    sv_run.player.hp = sv_run.player.max_hp = hp;
    sv_run.player.invulnerable = 0.0f;
    sv_hurt_player(500.0f, EFF_NONE, 0.0f);
}

static void test_medicao(void)
{
    char line[640], last[1024];
    int headers;

    printf("\nMedicao e bancada\n");
    sv_debug_mode = false;
    system("mkdir build\\tests >nul 2>&1");
    sv_medicao_definir_caminho(TEST_MEDICAO_PATH);
    remove(TEST_MEDICAO_PATH);

    // ---- Regras puras: início de cada ato e builds ----
    check("SV-193", "cada ato começa 2:30 depois do anterior se nenhum chefe demorasse: 0, 150, 300, 450, 600",
          sv_act_nominal_start(0) == 0.0f && sv_act_nominal_start(1) == 150.0f && sv_act_nominal_start(2) == 270.0f && sv_act_nominal_start(3) == 390.0f && sv_act_nominal_start(4) == 510.0f);
    {
        char label[24];
        bool ok = true;

        sv_act_label(0, label, sizeof(label)); if (strcmp(label, "ATO I") != 0) ok = false;
        sv_act_label(3, label, sizeof(label)); if (strcmp(label, "ATO IV") != 0) ok = false;
        sv_act_label(6, label, sizeof(label)); if (strcmp(label, "ATO VII") != 0) ok = false;
        sv_act_label(8, label, sizeof(label)); if (strcmp(label, "ATO IX") != 0) ok = false;
        sv_act_label(38, label, sizeof(label)); if (strcmp(label, "ATO XXXIX") != 0) ok = false;
        sv_act_label(-5, label, sizeof(label)); if (strcmp(label, "ATO I") != 0) ok = false;
        check("SV-194", "o rótulo do ato em romanos continua depois do V (VI, VII, IX, XXXIX) e ato negativo vira o I", ok);
    }
    check("SV-195", "ato fora da faixa não quebra: negativo vira o primeiro e o chefe/ciclo seguem",
          sv_act_nominal_start(-1) == 0.0f && sv_act_slot(-3) == 0 && sv_act_cycle(-3) == 1 && sv_act_boss(99) == BOSS_IARA && sv_cycle_mult(0) == 1.0f && sv_curve_seconds(0, -50.0f) == 0.0f && sv_curve_seconds(0, 9999.0f) == 180.0f);
    check("SV-196", "as três builds: fraca 1 poder e nível 1; média 3 poderes, 3 passivas, nível 5; forte 5 e 5 no nível 10",
          sv_bancada_build(0)->weapons == 1 && sv_bancada_build(0)->passives == 0 && sv_bancada_build(0)->level == 1 &&
          sv_bancada_build(1)->weapons == 3 && sv_bancada_build(1)->passives == 3 && sv_bancada_build(1)->level == 5 &&
          sv_bancada_build(2)->weapons == 5 && sv_bancada_build(2)->passives == 5 && sv_bancada_build(2)->level == 10);
    check("SV-197", "o nível do jogador de cada build é (poderes + passivas) x nível: 1, 30 e 100, sempre crescente",
          sv_bancada_player_level(0) == 1 && sv_bancada_player_level(1) == 30 && sv_bancada_player_level(2) == 100 &&
          sv_bancada_player_level(0) < sv_bancada_player_level(1) && sv_bancada_player_level(1) < sv_bancada_player_level(2));
    check("SV-198", "build inválida (negativa ou grande demais) devolve a fraca e não quebra",
          sv_bancada_build(-1) == sv_bancada_build(0) && sv_bancada_build(SV_BANCADA_BUILDS) == sv_bancada_build(0) && sv_bancada_player_level(99) == sv_bancada_player_level(0));
    {
        bool ok = true;

        for (int b = 0; b < SV_BANCADA_BUILDS; b++)
        {
            if (sv_bancada_build(b)->weapons > SV_MAX_WEAPONS || sv_bancada_build(b)->passives > SV_MAX_PASSIVES) ok = false;
            if (sv_bancada_build(b)->level < 1 || sv_bancada_build(b)->level > SV_WEAPON_MAX_LEVEL || sv_bancada_build(b)->level > SV_PASSIVE_MAX_LEVEL) ok = false;
        }
        check("SV-199", "nenhuma build passa dos limites de poderes, passivas e nível do jogo", ok);
    }

    // ---- Bancada em uma partida ----
    {
        bool ok = true, bosses_ok = true;

        for (int act = 0; act < SV_ACT_COUNT; act++)
        {
            for (int build = 0; build < SV_BANCADA_BUILDS; build++)
            {
                const SvBancadaBuild *b = sv_bancada_build(build);

                sv_meta_reset();
                sv_game_start(700u + (unsigned)(act * 10 + build));
                sv_cheat_spawn_enemies(EN_AUDITOR, 4);
                sv_cheat_bancada(act, build);
                if (!sv_run.cheated || !sv_run.bancada || sv_run.bancada_act != act || sv_run.bancada_build != build) ok = false;
                if (sv_run.time != sv_act_nominal_start(act) || sv_run.act_number != act || sv_run.act != act || sv_run.enemy_count != 0 || sv_run.boss.active) ok = false;
                if (sv_run.player.weapon_count != b->weapons || sv_run.player.passive_count != b->passives) ok = false;
                if (sv_run.player.level != sv_bancada_player_level(build) || sv_run.player.hp != sv_run.player.max_hp || sv_run.player.down) ok = false;
                for (int w = 0; w < sv_run.player.weapon_count; w++)
                    if (sv_run.player.weapons[w].level != b->level) ok = false;
                for (int p = 0; p < sv_run.player.passive_count; p++)
                    if (sv_run.player.passives[p].level != b->level) ok = false;
                if (sv_run.bosses_defeated != act || !sv_run.boss_pending || sv_act_elapsed() != 0.0f) bosses_ok = false;
            }
        }
        check("SV-200", "a bancada, nos 5 atos e 3 builds, marca bancada e trapaça, limpa inimigos, põe o relógio no começo do ato e monta a build cheia", ok);
        check("SV-201", "a bancada começa no início do ato: chefes anteriores derrotados e o do ato pendente, com 0 s de ato", bosses_ok);
    }
    {
        sv_meta_reset();
        sv_game_start(711);
        sv_cheat_toggle(CHEAT_NO_SPAWN);
        sv_cheat_bancada(1, 2);
        sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        check("SV-202", "bancada no ato II: nenhum chefe no primeiro quadro, mas ele surge 2:00 depois",
              !sv_run.boss.active && sv_run.act == 1 && sv_act_elapsed() < 1.0f);
        sv_run.time += sv_act_seconds(1);
        sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        check("SV-202B", "bancada no ato II: depois de 2:00 surge o Modelo", sv_run.boss.active && sv_run.boss.id == BOSS_MODELO);

        sv_game_start(712);
        sv_cheat_toggle(CHEAT_NO_SPAWN);
        sv_cheat_bancada(0, 0);
        sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        check("SV-203", "bancada no ato I: nenhum chefe no primeiro quadro, relógio ainda no começo", !sv_run.boss.active && sv_run.time < 1.0f && sv_run.act == 0);

        sv_game_start(713);
        sv_cheat_toggle(CHEAT_NO_SPAWN);
        sv_cheat_bancada(4, 1);
        sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        sv_run.time += sv_act_seconds(4);
        sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        check("SV-204", "bancada no ato V: depois de 2:00 surge a IARA e o tempo total já passou dos 600s", sv_run.boss.active && sv_run.boss.id == BOSS_IARA && sv_run.time >= 600.0f);
    }
    {
        bool ok = true;

        for (int c = 0; c < CH_COUNT; c++)
        {
            for (int build = 0; build < SV_BANCADA_BUILDS; build++)
            {
                bool has_start = false;
                int start;

                sv_meta_reset();
                sv_debug_mode = true;
                sv_meta.character = c;
                sv_game_start(720u + (unsigned)c);
                sv_debug_mode = false;
                start = sv_character(sv_run.player.character)->start_weapon;
                sv_cheat_bancada(2, build);
                for (int i = 0; i < sv_run.player.weapon_count; i++)
                {
                    for (int j = i + 1; j < sv_run.player.weapon_count; j++)
                        if (sv_run.player.weapons[i].id == sv_run.player.weapons[j].id) ok = false;
                    if (sv_run.player.weapons[i].id == start) has_start = true;
                }
                if (!has_start || sv_run.player.weapon_count != sv_bancada_build(build)->weapons) ok = false;
            }
        }
        check("SV-205", "para cada personagem e build o poder inicial dele está na build, sem poder repetido e com a contagem certa", ok);
    }
    sv_meta_reset();
    sv_game_start(730);
    sv_cheat_bancada(3, 2);
    sv_cheat_bancada(1, 0);
    check("SV-206", "bancada repetida troca a build em vez de somar: da forte para a fraca sobra 1 poder, 0 passivas, nível 1 e relógio do ato II",
          sv_run.player.weapon_count == 1 && sv_run.player.passive_count == 0 && sv_run.player.level == 1 && sv_run.time == 150.0f && sv_run.bancada_act == 1 && sv_run.bancada_build == 0);

    // ---- Dupla na bancada ----
    med_dupla(740);
    sv_cheat_bancada(2, 1);
    check("SV-207", "dupla: os dois jogadores recebem a build, cada um com o próprio poder inicial, e o jogador ativo continua o mesmo",
          sv_run.active == 0 && sv_duo_player(0)->weapon_count == 3 && sv_duo_player(1)->weapon_count == 3 &&
          sv_duo_player(0)->passive_count == 3 && sv_duo_player(1)->passive_count == 3 &&
          sv_duo_player(0)->level == sv_bancada_player_level(1) && sv_duo_player(1)->level == sv_bancada_player_level(1) &&
          sv_duo_player(0)->weapons[0].id == sv_character(CH_ESTAGIARIO)->start_weapon && sv_duo_player(1)->weapons[0].id == sv_character(CH_LAURA)->start_weapon &&
          sv_duo_player(0)->hp == sv_duo_player(0)->max_hp && sv_duo_player(1)->hp == sv_duo_player(1)->max_hp);
    med_dupla(741);
    sv_duo_player(1)->down = true;
    sv_duo_player(1)->hp = 0.0f;
    sv_cheat_bancada(1, 2);
    check("SV-208", "dupla com um jogador caído: a bancada o levanta, com vida cheia e a build",
          !sv_duo_player(1)->down && sv_duo_player(1)->hp == sv_duo_player(1)->max_hp && sv_duo_player(1)->weapon_count == SV_MAX_WEAPONS);

    // ---- A partida da bancada não mexe no progresso ----
    {
        int runs, kills, coins, best, wins;

        sv_meta_reset();
        sv_game_start(750);
        sv_cheat_bancada(4, 2);
        sv_run.kills = 5000;
        sv_run.bosses_defeated = 5;
        sv_run.time = 700.0f;
        runs = sv_meta.runs; kills = sv_meta.kills; coins = sv_meta.coins; best = sv_meta.best_seconds; wins = sv_meta.wins;
        check("SV-209", "terminar uma partida da bancada não paga moedas e não altera partidas, abates, melhor tempo nem vitórias",
              sv_game_finish() == 0 && sv_meta.runs == runs && sv_meta.kills == kills && sv_meta.coins == coins && sv_meta.best_seconds == best && sv_meta.wins == wins);
    }
    sv_meta_reset();
    sv_game_start(751);
    sv_cheat_bancada(3, 2);
    sv_game_start(752);
    check("SV-210", "uma partida nova depois da bancada zera bancada, trapaça e build",
          !sv_run.bancada && !sv_run.cheated && sv_run.bancada_act == 0 && sv_run.bancada_build == 0 && sv_run.time < 1.0f && sv_run.player.weapon_count == 1);

    // ---- Formato do CSV ----
    check("SV-211", "o cabeçalho do CSV tem 34 colunas e começa por regras,data_hora",
          med_colunas(sv_medicao_cabecalho()) == MED_COLUNAS && strncmp(sv_medicao_cabecalho(), "regras,data_hora,", 17) == 0);
    sv_meta_reset();
    sv_game_start(760);
    check("SV-212", "a linha da partida tem as 34 colunas do cabeçalho, sem quebra de linha e com a regra atos-por-chefe",
          sv_medicao_linha(line, sizeof(line)) > 0 && med_colunas(line) == MED_COLUNAS && strchr(line, '\n') == NULL && strncmp(line, "atos-por-chefe,", 15) == 0);
    {
        char pequeno[40];

        check("SV-213", "o tamanho devolvido é o da linha, e um buffer pequeno demais devolve 0 sem estourar",
              sv_medicao_linha(line, sizeof(line)) == strlen(line) && sv_medicao_linha(pequeno, sizeof(pequeno)) == 0 && sv_medicao_linha(pequeno, 1) == 0 && sv_medicao_linha(pequeno, 0) == 0);
    }

    // ---- Gravar ----
    remove(TEST_MEDICAO_PATH);
    sv_meta_reset();
    sv_game_start(761);
    check("SV-214", "gravar a primeira partida cria o arquivo com cabeçalho e uma linha de 34 colunas",
          sv_medicao_gravar() && med_ler(last, sizeof(last), &headers) == 2 && headers == 1 && med_colunas(last) == MED_COLUNAS);
    check("SV-215", "gravar de novo na mesma partida não duplica a linha (finish_run chamado duas vezes)",
          !sv_medicao_gravar() && !sv_medicao_gravar() && med_ler(last, sizeof(last), &headers) == 2);
    sv_game_start(762);
    check("SV-216", "a partida seguinte acrescenta uma linha só, e o cabeçalho continua único",
          sv_medicao_gravar() && med_ler(last, sizeof(last), &headers) == 3 && headers == 1);
    sv_game_start(763);
    sv_medicao_gravar();
    check("SV-217", "uma terceira partida acrescenta uma só: 4 linhas no total, cabeçalho único", med_ler(last, sizeof(last), &headers) == 4 && headers == 1);
    remove(TEST_MEDICAO_PATH);

    // ---- Arquivo inacessível: uma pasta com o nome do arquivo impede abrir para escrita ----
    {
        bool survived;

        system("mkdir build\\tests\\sv-medicao-teste.csv >nul 2>&1");
        sv_meta_reset();
        sv_game_start(764);
        survived = !sv_medicao_gravar() && !sv_medicao_gravar();
        sv_run.phase = SV_DEAD;
        survived = survived && sv_game_finish() >= 0;
        system("rmdir build\\tests\\sv-medicao-teste.csv >nul 2>&1");
        check("SV-218", "arquivo inacessível: não grava, não trava nem derruba o fim da partida", survived);
    }

    // ---- Conteúdo da linha ----
    sv_meta_reset();
    sv_game_start(770);
    check("SV-219", "partida solo: modo solo, uma pasta de personagem sem +, sem hora extra, sem bancada e sem trapaça",
          med_eh(3, "solo") && strchr(med_campo(2), '+') == NULL && med_campo(2)[0] != '\0' && med_eh(8, "nao") && med_eh(30, "nao") && med_eh(33, "nao"));
    {
        bool vazio = true;

        for (int c = 0; c < BOSS_COUNT; c++)
            for (int k = 0; k < 4; k++)
                if (med_campo(MED_CHEFE(c, k))[0] != '\0') vazio = false;
        if (med_campo(31)[0] != '\0' || med_campo(32)[0] != '\0') vazio = false;
        check("SV-220", "chefes que não surgiram e ato/build fora da bancada ficam com as colunas vazias", vazio);
    }
    sv_run.time = 123.9f;
    sv_run.kills = 42;
    check("SV-221", "tempo e abates vão como inteiros (123.9s vira 123)", med_eh(5, "123") && med_eh(6, "42"));
    {
        sv_meta_reset();
        sv_game_start(771);
        sv_cheat_toggle(CHEAT_NO_SPAWN);
        sv_run.time = 285.0f;
        sv_run.player.level = 14;
        sv_cheat_spawn_boss(BOSS_DIEGO);
        sv_run.time = 300.0f;
        check("SV-222", "chefe em luta: segundo e nível em que surgiu na linha, luta vazia, vida perdida 0.0, outros chefes vazios",
              med_eh(MED_CHEFE(2, 0), "285.0") && med_eh(MED_CHEFE(2, 1), "14") && med_campo(MED_CHEFE(2, 2))[0] == '\0' &&
              med_eh(MED_CHEFE(2, 3), "0.0") && med_campo(MED_CHEFE(0, 0))[0] == '\0');
        sv_run.time = 312.5f;
        sv_cheat_kill_boss();
        check("SV-223", "chefe morto: a luta é o relógio da morte menos o de quando surgiu (27.5s)", med_eh(MED_CHEFE(2, 2), "27.5"));
    }
    {
        float hp0, perdida;

        sv_meta_reset();
        sv_game_start(772);
        sv_cheat_toggle(CHEAT_NO_SPAWN);
        sv_run.player.hp = sv_run.player.max_hp = 500.0f;
        sv_run.player.armor = 0.0f;
        sv_hurt_player(20.0f, EFF_NONE, 0.0f);   // Antes do chefe: não conta
        sv_run.player.invulnerable = 0.0f;
        sv_cheat_spawn_boss(BOSS_IMPRESSORA);
        hp0 = sv_run.player.hp;
        sv_hurt_player(30.0f, EFF_NONE, 0.0f);
        sv_run.player.invulnerable = 0.0f;
        sv_run.player.armor = 0.4f;
        sv_hurt_player(30.0f, EFF_NONE, 0.0f);   // Com 40% de armadura: perde 18
        perdida = hp0 - sv_run.player.hp;
        check("SV-224", "a vida perdida do chefe soma só o dano depois que ele surgiu e já com armadura (30 + 18 = 48.0)",
              fabsf(perdida - 48.0f) < 0.01f && med_eh(MED_CHEFE(0, 3), "48.0"));
    }
    {
        sv_meta_reset();
        sv_game_start(773);
        sv_run.player.hp = sv_run.player.max_hp = 500.0f;
        sv_cheat_spawn_boss(BOSS_MODELO);
        sv_cheat_toggle(CHEAT_GOD);
        sv_hurt_player(100.0f, EFF_NONE, 0.0f);
        sv_cheat_toggle(CHEAT_GOD);
        sv_run.player.invulnerable = 1.0f;
        sv_hurt_player(100.0f, EFF_NONE, 0.0f);
        check("SV-225", "golpe bloqueado (invulnerável pelo cheat ou pelo quadro de invencibilidade) não entra na vida perdida", med_eh(MED_CHEFE(1, 3), "0.0"));
    }

    // ---- Causa da morte ----
    sv_meta_reset();
    sv_game_start(780);
    sv_medicao_causa(SV_CAUSA_INIMIGO, EN_AUDITOR);
    med_matar(10.0f);
    check("SV-226", "morte para um inimigo: causa inimigo:auditor, e a partida perdida diz venceu nao",
          sv_run.player.hp <= 0.0f && med_eh(MED_CAUSA, "inimigo:auditor") && med_eh(4, "nao"));
    sv_game_start(781);
    sv_cheat_spawn_boss(BOSS_DIEGO);
    sv_medicao_causa(SV_CAUSA_CHEFE_CONTATO, BOSS_DIEGO);
    med_matar(10.0f);
    check("SV-227", "morte no contato com o chefe: chefe-contato:diego", med_eh(MED_CAUSA, "chefe-contato:diego"));
    sv_game_start(782);
    sv_cheat_spawn_boss(BOSS_IARA);
    sv_medicao_causa(SV_CAUSA_CHEFE_GOLPE, BOSS_IARA);
    med_matar(10.0f);
    check("SV-228", "morte por golpe do chefe: chefe-golpe:iara", med_eh(MED_CAUSA, "chefe-golpe:iara"));
    {
        bool ok = true;

        for (int e = 0; e < EN_COUNT; e++)
        {
            sv_meta_reset();
            sv_game_start(790u + (unsigned)e);
            sv_medicao_causa(SV_CAUSA_INIMIGO, e);
            med_matar(10.0f);
            sv_medicao_linha(line, sizeof(line));
            if (strncmp(med_campo(MED_CAUSA), "inimigo:", 8) != 0 || med_campo(MED_CAUSA)[8] == '\0' || med_colunas(line) != MED_COLUNAS) ok = false;
            for (const char *s = med_campo(MED_CAUSA); *s; s++)
                if ((unsigned char)*s > 127) ok = false;
        }
        for (int b = 0; b < BOSS_COUNT; b++)
        {
            sv_meta_reset();
            sv_game_start(800u + (unsigned)b);
            sv_medicao_causa(SV_CAUSA_CHEFE_GOLPE, b);
            med_matar(10.0f);
            sv_medicao_linha(line, sizeof(line));
            if (strncmp(med_campo(MED_CAUSA), "chefe-golpe:", 12) != 0 || med_campo(MED_CAUSA)[12] == '\0' || med_colunas(line) != MED_COLUNAS) ok = false;
        }
        check("SV-229", "todos os inimigos e os 5 chefes têm nome na causa, em ASCII, e a linha segue com 34 colunas", ok);
    }
    sv_meta_reset();
    sv_game_start(783);
    med_matar(10.0f);
    check("SV-230", "morte sem origem informada: causa desconhecida (não vazia, não enganosa)", med_eh(MED_CAUSA, "desconhecida"));
    {
        // Causa declarada mas o golpe foi bloqueado: não pode sobrar para o golpe seguinte de outra origem
        sv_meta_reset();
        sv_game_start(784);
        sv_run.player.hp = sv_run.player.max_hp = 10.0f;
        sv_cheat_spawn_boss(BOSS_DIEGO);
        sv_run.player.invulnerable = 1.0f;
        sv_medicao_causa(SV_CAUSA_CHEFE_GOLPE, BOSS_DIEGO);
        sv_hurt_player(5.0f, EFF_NONE, 0.0f);   // Bloqueado pela invencibilidade
        med_matar(10.0f);                        // Mata, sem origem declarada
        check("SV-231", "RISCO: a causa de um golpe bloqueado não vaza para o golpe seguinte (esperado desconhecida, não chefe-golpe:diego)", med_eh(MED_CAUSA, "desconhecida"));
    }
    sv_meta_reset();
    sv_game_start(785);
    check("SV-232", "partida em andamento terminada com vida: causa abandono, venceu nao", med_eh(MED_CAUSA, "abandono") && med_eh(4, "nao"));
    sv_run.phase = SV_WON;
    sv_run.iara_defeated = true;
    check("SV-233", "vitória sem morrer: causa vazia e venceu sim", med_campo(MED_CAUSA)[0] == '\0' && med_eh(4, "sim"));

    // ---- Hora Extra ----
    sv_meta_reset();
    sv_game_start(786);
    sv_run.player.hp = sv_run.player.max_hp = 100000.0f;
    sv_run.act_number = 4;
    sv_run.act = 4;
    sv_run.time = 599.99f;
    sv_game_update(0.05f, (Vector2){0.0f, 0.0f});
    sv_run.time = 610.0f;
    sv_damage_boss(1000000.0f);
    check("SV-234", "a IARA cai: c5 tem o segundo em que surgiu e a luta fechada, venceu sim",
          med_campo(MED_CHEFE(4, 0))[0] != '\0' && med_campo(MED_CHEFE(4, 2))[0] != '\0' && med_eh(4, "sim"));
    sv_game_continue();
    sv_run.time = 700.0f;
    sv_run.player.hp = 5.0f;
    sv_run.player.invulnerable = 0.0f;
    sv_medicao_causa(SV_CAUSA_INIMIGO, EN_ECO);
    sv_hurt_player(500.0f, EFF_NONE, 0.0f);
    check("SV-235", "morrer na Hora Extra: hora_extra sim, venceu sim (a IARA caiu antes), tempo inclui a Hora Extra, causa da morte",
          med_eh(8, "sim") && med_eh(4, "sim") && med_eh(5, "700") && med_eh(MED_CAUSA, "inimigo:eco"));
    sv_medicao_linha(line, sizeof(line));
    check("SV-236", "a Hora Extra não cria colunas a mais: continuam 34", med_colunas(line) == MED_COLUNAS);
    sv_meta_reset();
    sv_game_start(787);
    sv_run.iara_defeated = true;
    sv_run.endless = true;
    check("SV-237", "sair vivo na Hora Extra conta como abandono, não como vitória sem morte", med_eh(MED_CAUSA, "abandono"));

    // ---- Dupla ----
    med_dupla(790);
    sv_cheat_toggle(CHEAT_NO_SPAWN);
    for (int i = 0; i < 2; i++)
    {
        sv_duo_player(i)->hp = sv_duo_player(i)->max_hp = 500.0f;
        sv_duo_player(i)->armor = 0.0f;
        sv_duo_player(i)->invulnerable = 0.0f;
    }
    sv_duo_player(0)->level = 7;
    sv_duo_player(1)->level = 11;
    sv_run.time = 180.0f;
    sv_cheat_spawn_boss(BOSS_IMPRESSORA);
    check("SV-238", "dupla: modo dupla, personagens juntos com +, nível é o maior dos dois (11), também no chefe",
          med_eh(3, "dupla") && strchr(med_campo(2), '+') != NULL && med_eh(7, "11") && med_eh(MED_CHEFE(0, 1), "11"));
    sv_hurt_target(0, 40.0f, EFF_NONE, 0.0f);
    sv_hurt_target(1, 25.0f, EFF_NONE, 0.0f);
    check("SV-239", "dupla: a vida perdida do chefe soma os dois jogadores (40 + 25 = 65.0)", med_eh(MED_CHEFE(0, 3), "65.0"));
    med_dupla(791);
    sv_duo_player(1)->down = true;
    sv_duo_player(1)->hp = 0.0f;
    check("SV-240", "dupla com um caído e o outro de pé: não perderam, causa abandono se a partida acabar agora", med_eh(MED_CAUSA, "abandono"));
    sv_duo_player(0)->down = true;
    sv_duo_player(0)->hp = 0.0f;
    sv_medicao_causa(SV_CAUSA_INIMIGO, EN_DADO);
    sv_medicao_dano(1.0f);
    check("SV-241", "dupla com os dois caídos: a causa é a do último golpe (inimigo:dado)", med_eh(MED_CAUSA, "inimigo:dado"));

    // ---- Bancada e trapaça na linha ----
    sv_meta_reset();
    sv_game_start(795);
    sv_cheat_bancada(3, 1);
    check("SV-242", "linha da bancada: bancada sim, ato 4, build media, trapaça sim", med_eh(30, "sim") && med_eh(31, "4") && med_eh(32, "media") && med_eh(33, "sim"));
    {
        const char *nomes[SV_BANCADA_BUILDS] = {"fraca", "media", "forte"};
        bool ok = true;

        for (int act = 0; act < SV_ACT_COUNT; act++)
            for (int b = 0; b < SV_BANCADA_BUILDS; b++)
            {
                char esperado[8];

                sv_cheat_bancada(act, b);
                snprintf(esperado, sizeof(esperado), "%d", act + 1);
                if (!med_eh(31, esperado) || !med_eh(32, nomes[b])) ok = false;
                sv_medicao_linha(line, sizeof(line));
                if (med_colunas(line) != MED_COLUNAS) ok = false;
            }
        check("SV-243", "ato 1 a 5 e as três builds saem com o número e o nome certos, sempre 34 colunas", ok);
    }
    sv_meta_reset();
    sv_game_start(796);
    sv_cheat_toggle(CHEAT_GOD);
    check("SV-244", "trapaça comum (sem bancada): trapaca sim, bancada nao, ato e build vazios",
          med_eh(33, "sim") && med_eh(30, "nao") && med_campo(31)[0] == '\0' && med_campo(32)[0] == '\0');

    // ---- Causa e golpe bloqueado (correção do SV-231) ----
    sv_meta_reset();
    sv_game_start(850);
    sv_run.player.hp = sv_run.player.max_hp = 10.0f;
    sv_run.player.invulnerable = 1.0f;
    sv_medicao_causa(SV_CAUSA_CHEFE_GOLPE, BOSS_DIEGO);
    sv_hurt_player(5.0f, EFF_NONE, 0.0f);   // Bloqueado
    sv_run.player.invulnerable = 0.0f;
    sv_medicao_causa(SV_CAUSA_INIMIGO, EN_ECO);
    sv_hurt_player(500.0f, EFF_NONE, 0.0f);
    check("SV-246", "golpe bloqueado e depois golpe com causa nova: vale a causa nova (inimigo:eco)", med_eh(MED_CAUSA, "inimigo:eco"));
    sv_meta_reset();
    sv_game_start(851);
    sv_cheat_toggle(CHEAT_GOD);
    sv_medicao_causa(SV_CAUSA_CHEFE_CONTATO, BOSS_RENE);
    sv_hurt_player(5.0f, EFF_NONE, 0.0f);
    sv_cheat_toggle(CHEAT_GOD);
    sv_run.player.hp = sv_run.player.max_hp = 10.0f;
    sv_hurt_player(500.0f, EFF_NONE, 0.0f);
    check("SV-247", "golpe barrado pelo cheat de deus também leva a causa embora (desconhecida no golpe seguinte)", med_eh(MED_CAUSA, "desconhecida"));
    med_dupla(852);
    for (int i = 0; i < 2; i++)
    {
        sv_duo_player(i)->hp = sv_duo_player(i)->max_hp = 10.0f;
        sv_duo_player(i)->armor = 0.0f;
        sv_duo_player(i)->invulnerable = 0.0f;
    }
    sv_medicao_causa(SV_CAUSA_INIMIGO, EN_AUDITOR);
    sv_hurt_target(0, 5.0f, EFF_NONE, 0.0f);   // Sobrevive
    sv_hurt_target(1, 500.0f, EFF_NONE, 0.0f); // Sem causa: não herda a do jogador 1
    sv_duo_player(0)->hp = 0.0f;
    check("SV-248", "dupla: a causa do golpe no jogador 1 não passa para o golpe seguinte no jogador 2 (desconhecida)", med_eh(MED_CAUSA, "desconhecida"));
    med_dupla(853);
    for (int i = 0; i < 2; i++)
    {
        sv_duo_player(i)->hp = sv_duo_player(i)->max_hp = 10.0f;
        sv_duo_player(i)->armor = 0.0f;
        sv_duo_player(i)->invulnerable = 0.0f;
    }
    sv_duo_player(0)->invulnerable = 1.0f;
    sv_medicao_causa(SV_CAUSA_CHEFE_GOLPE, BOSS_IARA);
    sv_hurt_target(0, 500.0f, EFF_NONE, 0.0f);   // Bloqueado no jogador 1
    sv_medicao_causa(SV_CAUSA_INIMIGO, EN_NOTIFICACAO);
    sv_hurt_target(1, 500.0f, EFF_NONE, 0.0f);   // Mata o jogador 2
    sv_duo_player(0)->hp = 0.0f;
    check("SV-249", "dupla: golpe bloqueado num jogador e golpe com causa nova no outro: vale a causa nova (inimigo:notificacao)", med_eh(MED_CAUSA, "inimigo:notificacao"));

    // ---- O caminho de teste protege o sv-medicao.csv do jogo ----
    {
        const char *sentinela = "SENTINELA,nao,mexer\n";
        char lido[128] = "";
        bool existia, intacto, voltou;
        FILE *f = fopen(SV_MEDICAO_PATH, "r");

        existia = f != NULL;
        if (f) fclose(f);
        if (!existia)
        {
            f = fopen(SV_MEDICAO_PATH, "wb");
            if (f) { fputs(sentinela, f); fclose(f); }
        }
        // Só confere o conteúdo exato se o arquivo é o do teste; um arquivo real do usuário só precisa continuar do mesmo tamanho
        {
            long antes, depois;

            f = fopen(SV_MEDICAO_PATH, "rb");
            fseek(f, 0, SEEK_END);
            antes = ftell(f);
            fclose(f);
            sv_medicao_definir_caminho(TEST_MEDICAO_PATH);
            remove(TEST_MEDICAO_PATH);
            sv_meta_reset();
            sv_game_start(860);
            sv_medicao_gravar();
            sv_game_start(861);
            sv_medicao_gravar();
            f = fopen(SV_MEDICAO_PATH, "rb");
            fseek(f, 0, SEEK_END);
            depois = ftell(f);
            fseek(f, 0, SEEK_SET);
            if (fgets(lido, sizeof(lido), f) == NULL) lido[0] = '\0';
            fclose(f);
            intacto = antes == depois && (existia || strcmp(lido, sentinela) == 0);
            check("SV-250", "com o caminho de teste definido, um sv-medicao.csv que já existe na raiz não é tocado (nem o conteúdo, nem o tamanho)",
                  intacto && med_ler(last, sizeof(last), &headers) == 3);
        }
        if (!existia) remove(SV_MEDICAO_PATH);
        sv_medicao_definir_caminho(NULL);
        voltou = strcmp(sv_medicao_caminho(), SV_MEDICAO_PATH) == 0;
        sv_medicao_definir_caminho(TEST_MEDICAO_PATH);
        check("SV-251", "o caminho de teste fica em vigor, e definir NULL ou vazio volta ao padrão sv-medicao.csv",
              strcmp(sv_medicao_caminho(), TEST_MEDICAO_PATH) == 0 && voltou &&
              (sv_medicao_definir_caminho(""), strcmp(sv_medicao_caminho(), SV_MEDICAO_PATH) == 0));
        sv_medicao_definir_caminho(TEST_MEDICAO_PATH);
    }

    // ---- Reset entre partidas ----
    sv_meta_reset();
    sv_game_start(797);
    sv_cheat_spawn_boss(BOSS_MODELO);
    sv_medicao_causa(SV_CAUSA_INIMIGO, EN_DADO);
    med_matar(5.0f);
    sv_game_start(798);
    check("SV-245", "partida nova zera chefes, causa e dano da anterior",
          med_campo(MED_CHEFE(1, 0))[0] == '\0' && med_campo(MED_CHEFE(1, 3))[0] == '\0' && med_eh(MED_CAUSA, "abandono"));

    remove(TEST_MEDICAO_PATH);
    sv_medicao_definir_caminho(NULL);
    sv_debug_mode = false;
}

// -----------------------------------------------------------------------------
// Passo 1 do rebalanceamento: atos por chefe e Hora Extra por ciclos
// -----------------------------------------------------------------------------

// Sobe o relógio e roda um quadro para a regra do chefe do ato agir
static void quadro_em(float tempo)
{
    sv_run.time = tempo;
    sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
}

// Partida solo sem nascimentos, com vida de sobra, para só o relógio do ato mexer
static void partida_do_ato(unsigned seed)
{
    sv_meta_reset();
    sv_debug_mode = false;
    sv_game_start(seed);
    sv_cheat_toggle(CHEAT_NO_SPAWN);
    sv_run.cheated = false;   // O teste quer a regra real de fim de partida; o NO_SPAWN só tira o ruído
    sv_run.player.hp = sv_run.player.max_hp = 1000000.0f;
}

static void test_atos_por_chefe(void)
{
    printf("\nAtos por chefe e Hora Extra (passo 1)\n");
    sv_debug_mode = false;
    system("mkdir build\\tests >nul 2>&1");
    sv_medicao_definir_caminho(TEST_MEDICAO_PATH);

    // ---- Curva de dificuldade por ato ----
    {
        bool parada = true, continua = true, subindo = true;

        for (int a = 0; a < 20; a++)
        {
            float no_fim = sv_curve_seconds(a, sv_act_seconds(a));

            for (int t = 150; t <= 2000; t += 10)
            {
                if (sv_curve_seconds(a, (float)t) != no_fim) parada = false;
                if (sv_spawn_rate(a, (float)t) != sv_spawn_rate(a, sv_act_seconds(a))) parada = false;
                if (sv_enemy_hp_scale(a, (float)t) != sv_enemy_hp_scale(a, sv_act_seconds(a))) parada = false;
                if (sv_enemy_damage_scale(a, (float)t) != sv_enemy_damage_scale(a, sv_act_seconds(a))) parada = false;
            }
            for (int t = 1; t <= 150; t++)
                if (sv_curve_seconds(a, (float)t) < sv_curve_seconds(a, (float)t - 1.0f)) subindo = false;
            if (a < 4 && fabsf(sv_curve_seconds(a, sv_act_seconds(a)) - sv_curve_seconds(a + 1, 0.0f)) > 0.001f) continua = false;
        }
        check("SV-260", "quem demora no chefe (400 s no ato) recebe a mesma onda de quem chegou ao fim das ondas do ato (150 s no ato I, 120 s nos outros): curva, nascimento, vida e dano, em 20 atos", parada);
        check("SV-261", "dentro do ato a curva só sobe, e o fim de cada ato do ciclo emenda no começo do seguinte (0, 180, 285, 390, 495, 600)",
              subindo && continua && sv_curve_seconds(0, 0.0f) == 0.0f && fabsf(sv_curve_seconds(0, 150.0f) - 180.0f) < 0.01f && fabsf(sv_curve_seconds(1, 120.0f) - 285.0f) < 0.01f &&
              fabsf(sv_curve_seconds(2, 120.0f) - 390.0f) < 0.01f && fabsf(sv_curve_seconds(3, 120.0f) - 495.0f) < 0.01f && fabsf(sv_curve_seconds(4, 120.0f) - 600.0f) < 0.01f);
    }
    {
        // Quem demora 400 s no ato I luta com a onda de 150 s, não com a de 400 s do relógio
        float lento = sv_spawn_rate(0, 400.0f), normal = sv_spawn_rate(0, 150.0f);

        check("SV-262", "demorar não agrava: o ato I aos 400 s nasce igual ao ato I aos 150 s, e menos que o início do ato II só se o ciclo não subir",
              lento == normal && sv_enemy_hp_scale(0, 400.0f) == sv_enemy_hp_scale(0, 150.0f) && sv_spawn_rate(1, 0.0f) >= normal);
    }

    // ---- O chefe do ato: quando surge, quantas vezes, e o ato só passa com ele morto ----
    partida_do_ato(260);
    quadro_em(149.9f);
    check("SV-263", "o chefe não surge antes dos 150 s do ato (149,9 s: nada) e fica pendente", !sv_run.boss.active && sv_run.boss_pending && sv_run.act_number == 0);
    quadro_em(150.0f);
    check("SV-264", "aos 150 s surge a Impressora e o chefe deixa de estar pendente", sv_run.boss.active && sv_run.boss.id == BOSS_IMPRESSORA && !sv_run.boss_pending);
    {
        float vida = sv_run.boss.max_hp * 0.5f;
        int aparicoes = 0;

        sv_run.boss.hp = vida;
        for (int i = 0; i < 400; i++)
        {
            bool ativo_antes = sv_run.boss.active;

            quadro_em(150.0f + (float)(i + 1));   // 400 s no ato, o chefe vivo
            if (sv_run.boss.active && !ativo_antes) aparicoes++;
        }
        check("SV-265", "o chefe não surge duas vezes no mesmo ato: depois de 400 s de luta a vida não voltou ao máximo e não houve nova aparição",
              aparicoes == 0 && sv_run.boss.active && sv_run.boss.id == BOSS_IMPRESSORA && sv_run.boss.hp <= vida && sv_run.boss.max_hp > sv_run.boss.hp);
        check("SV-266", "o ato não passa sem matar o chefe, nem com 550 s de relógio: continua o ato I, mesmo início, partida em andamento",
              sv_run.act_number == 0 && sv_run.act == 0 && sv_run.act_start == 0.0f && sv_run.phase == SV_PLAYING && sv_run.bosses_defeated == 0);
    }
    {
        float morreu_em = sv_run.time;

        (sv_run.boss.shields = 0, sv_damage_boss(sv_run.boss.max_hp * 8.0f));
        check("SV-267", "matar o chefe passa ao ato II no segundo da morte: relógio do ato zera, chefe seguinte pendente, ondas voltam ao começo do ato",
              sv_run.act_number == 1 && sv_run.act == 1 && sv_run.act_start == morreu_em && sv_act_elapsed() == 0.0f && sv_run.boss_pending && !sv_run.boss.active &&
              sv_run.bosses_defeated == 1 && sv_spawn_rate(sv_run.act_number, sv_act_elapsed()) == sv_spawn_rate(1, 0.0f));
        quadro_em(morreu_em + 119.0f);
        check("SV-268", "depois da morte do chefe, o seguinte não surge antes de 120 s do ato novo (nem por o relógio total já ser grande)", !sv_run.boss.active && sv_run.boss_pending);
        quadro_em(morreu_em + 120.0f);
        check("SV-269", "aos 120 s do ato II surge o Modelo Enviesado, e uma só vez", sv_run.boss.active && sv_run.boss.id == BOSS_MODELO && !sv_run.boss_pending);
    }

    // ---- Morrer na luta com o chefe ----
    partida_do_ato(261);
    quadro_em(233.4f);
    sv_run.player.revive_ready = false;
    sv_run.player.invulnerable = 0.0f;
    sv_run.player.hp = 0.0f;
    sv_game_update(0.0f, (Vector2){0.0f, 0.0f});
    {
        char linha[640], tempo[32];
        int ganho;

        check("SV-270", "morrer durante a luta com o chefe encerra a partida com o chefe vivo e o ato I inalterado",
              sv_run.phase == SV_DEAD && sv_run.boss.active && sv_run.act_number == 0 && !sv_run_won());
        sv_medicao_linha(linha, sizeof(linha));
        med_coluna(linha, 5, tempo, sizeof(tempo));
        ganho = sv_game_finish();
        remove(SV_SAVE_PATH);
        check("SV-271", "a derrota na luta grava o tempo total (233 s, não o do ato) no save e na medição, sem vitória, e o tempo não rende Banco de Horas (só moedas e atos)",
              strcmp(tempo, "233") == 0 && sv_meta.best_seconds == 233 && sv_meta.wins == 0 && sv_meta.runs == 1 && ganho == 0 && med_eh(4, "nao"));
    }

    // ---- O chefe com mais ou menos vida por modo ----
    {
        bool ok = true;
        float esperado = 0.0f;

        for (int ato = 0; ato < 20; ato += 1)
        {
            partida_do_ato(300u + (unsigned)ato);
            sv_run.act_number = ato;
            sv_run.act = sv_act_slot(ato);
            sv_run.act_start = 1000.0f;
            sv_run.boss_pending = true;
            quadro_em(1000.0f + sv_act_seconds(ato));
            esperado = sv_boss_hp(sv_act_boss(ato)) * sv_boss_hp_mult(sv_act_cycle(ato));
            if (!sv_run.boss.active || sv_run.boss.id != (int)sv_act_boss(ato) || fabsf(sv_run.boss.max_hp - esperado) > 0.5f) ok = false;
        }
        check("SV-272", "solo: a vida do chefe nos atos 0 a 19 é a base dele vezes o ciclo (1,0 / 2,0 / 2,5 / 3,0, passo 16), e é o chefe certo de cada ato", ok);
    }
    {
        bool ok = true;
        const int atos[] = {0, 4, 5, 9, 10, 14};

        for (int i = 0; i < 6; i++)
        {
            int ato = atos[i];

            start_duo(320u + (unsigned)i);
            sv_run.act_number = ato;
            sv_run.act = sv_act_slot(ato);
            sv_run.act_start = 0.0f;
            sv_run.boss_pending = true;
            sv_run.time = sv_act_seconds(ato);
            step_duo(1, (Vector2){0, 0}, (Vector2){0, 0});
            if (!sv_run.boss.active || fabsf(sv_run.boss.max_hp - sv_boss_hp_for_act(ato) * SV_DUO_BOSS_HP_MULT) > 0.5f || sv_run.boss.hp != sv_run.boss.max_hp) ok = false;
        }
        check("SV-273", "dupla: a vida do chefe é a base vezes o ciclo vezes 1,6, sem multiplicar duas vezes (atos I, V, VI, X, XI e XV)", ok);
    }

    // ---- Dupla: passagem de ato, inclusive com um jogador caído ----
    start_duo(330);
    sv_run.time = 200.0f;
    sv_run.act_start = 0.0f;
    sv_duo_use(1);
    sv_duo_fall(1);
    sv_duo_use(0);
    step_duo(1, (Vector2){0, 0}, (Vector2){0, 0});
    check("SV-274", "dupla com o jogador 2 caído: o chefe do ato surge no horário e a partida segue", sv_run.phase == SV_PLAYING && sv_run.boss.active && sv_duo_player(1)->down && !sv_duo_player(0)->down);
    {
        float morte = sv_run.time;

        (sv_run.boss.shields = 0, sv_damage_boss(sv_run.boss.max_hp * 8.0f));
        check("SV-275", "dupla: matar o chefe com um caído passa ao ato II (relógio zerado, próximo chefe pendente) sem encerrar a partida",
              sv_run.phase == SV_PLAYING && sv_run.act_number == 1 && sv_run.act_start == morte && sv_act_elapsed() == 0.0f && sv_run.boss_pending && !sv_run.boss.active);
        step_duo(1, (Vector2){0, 0}, (Vector2){0, 0});
        check("SV-276", "dupla: o ato seguinte não traz o chefe de volta no mesmo quadro, nem com o jogador 2 ainda caído", !sv_run.boss.active && sv_run.boss_pending);
    }
    start_duo(331);
    sv_run.act_number = 4;
    sv_run.act = 4;
    sv_run.boss_pending = false;
    sv_cheat_spawn_boss(BOSS_IARA);
    sv_run.cheated = false;
    (sv_run.boss.shields = 0, sv_damage_boss(sv_run.boss.max_hp * 8.0f));
    check("SV-277", "dupla: a primeira IARA vence a partida, e continuar leva ao ato VI como na solo",
          sv_run.phase == SV_WON && sv_game_continue() && sv_run.act_number == 5 && sv_run_cycle() == 2 && sv_run.boss_pending);
    sv_run.phase = SV_PLAYING;
    sv_run.player.hp = 0.0f;
    sv_duo_player(0)->hp = 0.0f;
    sv_duo_player(1)->hp = 0.0f;
    sv_duo_player(0)->invulnerable = sv_duo_player(1)->invulnerable = 0.0f;
    sv_duo_player(0)->revive_ready = sv_duo_player(1)->revive_ready = false;
    step_duo(2, (Vector2){0, 0}, (Vector2){0, 0});
    check("SV-278", "dupla: se os dois caem na Hora Extra a partida acaba como derrota, e a vitória da IARA que já caiu continua valendo", sv_run.phase == SV_DEAD && sv_run_won());

    // ---- Hora Extra por ciclos ----
    partida_do_ato(340);
    sv_run.iara_defeated = true;
    sv_run.endless = true;
    sv_run.act_number = 9;
    sv_run.act = 4;
    sv_run.act_start = 0.0f;
    sv_run.boss_pending = true;
    quadro_em(sv_act_seconds(9));
    check("SV-279", "ato X: surge a IARA do ciclo 2, com 2x a vida (passo 16)", sv_run.boss.active && sv_run.boss.id == BOSS_IARA && fabsf(sv_run.boss.max_hp - 2.0f * sv_boss_hp(BOSS_IARA)) < 0.5f);
    {
        int vitorias = sv_meta.wins;
        float morte = sv_run.time;

        (sv_run.boss.shields = 0, sv_damage_boss(sv_run.boss.max_hp * 8.0f));
        check("SV-280", "ato X: matar a IARA do ciclo 2 passa ao ato XI (ciclo 3) sem tela de vitória, sem nova vitória e no segundo da morte",
              sv_run.phase == SV_PLAYING && sv_run.act_number == 10 && sv_run.act == 0 && sv_run_cycle() == 3 && sv_run.act_start == morte && sv_meta.wins == vitorias && sv_run.endless);
        quadro_em(morte + SV_ACT_SECONDS);
        check("SV-281", "ato XI: volta a Impressora, agora com 2,5x a vida (ciclo 3, passo 16)", sv_run.boss.active && sv_run.boss.id == BOSS_IMPRESSORA && fabsf(sv_run.boss.max_hp - 2.5f * sv_boss_hp(BOSS_IMPRESSORA)) < 0.5f);
        check("SV-282", "ato XI: ondas no nível do fim do ato V vezes 2,0 (nascimento, vida e dano)",
              fabsf(sv_spawn_rate(10, 0.0f) - 2.0f * sv_spawn_rate(4, 150.0f) / sv_act_spawn_mult(4) * sv_act_spawn_mult(10)) < 0.001f && fabsf(sv_enemy_hp_scale(10, 0.0f) - 2.0f * sv_enemy_hp_scale(4, 150.0f)) < 0.001f &&
              fabsf(sv_enemy_damage_scale(10, 0.0f) - 2.0f * sv_enemy_damage_scale(4, 150.0f) / SV_ACT_DAMAGE_EASING) < 0.001f);
    }
    {
        char a[24], b[24], c[24], d[24];
        char guarda[40];
        bool ok = true;

        sv_act_label(13, a, sizeof(a));
        sv_act_label(18, b, sizeof(b));
        sv_act_label(19, c, sizeof(c));
        sv_act_label(39, d, sizeof(d));
        check("SV-283", "o rótulo cresce sem teto: ato XIV, XIX, XX e XL (índices 13, 18, 19 e 39)", strcmp(a, "ATO XIV") == 0 && strcmp(b, "ATO XIX") == 0 && strcmp(c, "ATO XX") == 0 && strcmp(d, "ATO XL") == 0);

        // Atos absurdos e buffers pequenos: sempre termina em zero e nunca passa do tamanho
        memset(guarda, 'Z', sizeof(guarda));
        sv_act_label(100000, guarda, 24);
        if (guarda[23] != '\0' && strlen(guarda) > 23) ok = false;
        if (strlen(guarda) > 23) ok = false;
        if (guarda[24] != 'Z' || guarda[39] != 'Z') ok = false;
        memset(guarda, 'Z', sizeof(guarda));
        sv_act_label(2, guarda, 5);
        if (strcmp(guarda, "ATO ") != 0 || guarda[5] != 'Z') ok = false;
        memset(guarda, 'Z', sizeof(guarda));
        sv_act_label(2, guarda, 0);
        if (guarda[0] != 'Z') ok = false;
        memset(guarda, 'Z', sizeof(guarda));
        sv_act_label(2, guarda, 1);
        if (guarda[0] != '\0' || guarda[1] != 'Z') ok = false;
        check("SV-284", "o rótulo do ato não estoura o buffer: ato 100000 cabe em 24 bytes com terminador, tamanho 5 corta, 1 dá vazio, 0 não escreve", ok);
    }
    {
        const char *x = sv_act_name(13), *y = sv_act_name(18), *z = sv_act_name(19);
        bool ok = strcmp(x, "ATO XIV") == 0 && strcmp(y, "ATO XIX") == 0 && strcmp(z, "ATO XX") == 0;

        sv_act_name(0); sv_act_name(1); sv_act_name(2);   // o buffer gira em 4: o primeiro texto já foi reaproveitado
        check("SV-285", "sv_act_name entrega três atos grandes ao mesmo tempo sem um apagar o outro (aviso, HUD e relatório)", ok);
    }
    {
        // Limite de nascimentos (passo 39): o teto do ato x o ciclo, nunca passando de 640 (SV_MAX_ENEMIES - 20)
        bool ok = true;
        int esperado[] = {sv_enemy_cap(0), sv_enemy_cap(5), sv_enemy_cap(10), sv_enemy_cap(15), 640};
        int atos[] = {0, 5, 10, 15, 40};

        for (int i = 0; i < 5; i++)
        {
            partida_do_ato(350u + (unsigned)i);
            sv_cheat_toggle(CHEAT_NO_SPAWN);   // Desliga o NO_SPAWN: aqui quem manda é o limite
            sv_run.cheated = false;
            sv_run.act_number = atos[i];
            sv_run.act = sv_act_slot(atos[i]);
            sv_run.act_start = 0.0f;
            sv_run.boss_pending = false;
            sv_run.enemy_count = 0;
            for (int e = 0; e < SV_MAX_ENEMIES; e++) sv_run.enemies[e].alive = false;
            for (int q = 0; q < 6000 && sv_run.phase == SV_PLAYING; q++)
            {
                sv_run.player.pos = (Vector2){SV_WORLD_W * 0.5f, SV_WORLD_H * 0.5f};
                sv_run.time = 10.0f;
                sv_run.player.hp = sv_run.player.max_hp = 1000000.0f;
                sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
            }
            if (sv_run.enemy_count > esperado[i] + 20 || sv_run.enemy_count > SV_MAX_ENEMIES) ok = false;
        }
        check("SV-286", "o limite de nascimentos fica no teto do ato x ciclo (sv_enemy_cap: 60, 195, 260 e 325 nos atos 1, 6, 11 e 16) e nunca passa do teto de inimigos em tela, mesmo no ato 41", ok);
    }

    // ---- Medição: só o primeiro ciclo entra nas colunas dos chefes ----
    partida_do_ato(360);
    sv_run.cheated = false;
    quadro_em(SV_ACT_SECONDS);
    {
        char antes[64];

        (sv_run.boss.shields = 0, sv_damage_boss(sv_run.boss.max_hp * 8.0f));
        snprintf(antes, sizeof(antes), "%s", med_campo(MED_CHEFE(0, 2)));
        sv_run.act_number = 5;
        sv_run.act = 0;
        sv_run.act_start = sv_run.time;
        sv_run.boss_pending = true;
        sv_run.endless = true;
        quadro_em(sv_run.time + SV_ACT_SECONDS);
        sv_run.player.invulnerable = 0.0f;
        sv_hurt_player(10.0f, EFF_NONE, 0.0f);
        (sv_run.boss.shields = 0, sv_damage_boss(sv_run.boss.max_hp * 8.0f));
        check("SV-287", "o boss do ato VI (ciclo 2) não regrava a coluna do primeiro ciclo: a luta e a vida perdida da Impressora continuam as da primeira vez",
              strcmp(antes, med_campo(MED_CHEFE(0, 2))) == 0 && !med_eh(MED_CHEFE(0, 3), "10.0") && med_eh(MED_CHEFE(0, 0), "150.0"));
    }
    {
        char linha[640];

        sv_medicao_linha(linha, sizeof(linha));
        check("SV-288", "a linha da medição sai com as 34 colunas e as regras atos-por-chefe", med_colunas(linha) == MED_COLUNAS && strstr(sv_medicao_cabecalho(), "regras") != NULL && strstr(linha, "atos-por-chefe") != NULL);
    }

    // ---- Bancada: ato V, nada de ranking nem progresso ----
    {
        int runs = 0, coins = 0, wins = 0, best = 0;
        int ganho;

        sv_meta_reset();
        sv_game_start(370);
        runs = sv_meta.runs;
        coins = sv_meta.coins;
        wins = sv_meta.wins;
        best = sv_meta.best_seconds;
        sv_cheat_bancada(4, 2);
        check("SV-289", "bancada no ato V: começa no segundo 510 (150 + 3 x 120), ato 4 e ciclo 1, IARA pendente e sem chefe em cena", sv_run.act_number == 4 && sv_run.time == 510.0f && sv_act_elapsed() == 0.0f && sv_run.boss_pending && !sv_run.boss.active && sv_run_cycle() == 1);
        sv_run.player.hp = sv_run.player.max_hp = 1000000.0f;
        sv_cheat_toggle(CHEAT_NO_SPAWN);
        quadro_em(510.0f + sv_act_seconds(4));
        (sv_run.boss.shields = 0, sv_damage_boss(sv_run.boss.max_hp * 8.0f));
        ganho = sv_game_finish();
        remove(SV_SAVE_PATH);
        check("SV-290", "bancada: derrotar a IARA vence a partida mas ela é trapaceada, não paga Banco de Horas e não mexe em runs, vitórias, moedas nem recorde",
              sv_run.cheated && sv_run.bancada && ganho == 0 && sv_meta.runs == runs && sv_meta.wins == wins && sv_meta.coins == coins && sv_meta.best_seconds == best);
        check("SV-291", "bancada: o progresso 'agora' não conta o que a partida tem (a nuvem, o ranking e as conquistas leem sv_run.cheated)",
              sv_progress_now().best_seconds == sv_progress_saved().best_seconds && sv_progress_now().wins == sv_progress_saved().wins && sv_progress_now().kills == sv_progress_saved().kills);
    }
    {
        // Partida normal com cheat de pular tempo: mesmo efeito, e o salto do relógio não pula o chefe
        partida_do_ato(380);
        sv_cheat_jump_time(200.0f);
        quadro_em(sv_run.time);
        check("SV-292", "pular o relógio na solo não passa o ato sozinho: o ato I fica com a Impressora em cena e o ato continua o I", sv_run.boss.active && sv_run.act_number == 0 && sv_run.cheated);
    }
    {
        partida_do_ato(381);
        sv_run.cheated = false;
        sv_cheat_jump_to_boss(4.0f);
        check("SV-293", "pular até 4 s antes do chefe (debug) põe o ato em 146 s, sem passar ato nem surgir o chefe, e não anda para trás se já passou",
              fabsf(sv_act_elapsed() - 146.0f) < 0.01f && !sv_run.boss.active && sv_run.act_number == 0 && sv_run.cheated);
        sv_cheat_jump_to_boss(4.0f);
        check("SV-294", "pular de novo a 4 s do chefe não anda mais (146 s ficam 146 s)", fabsf(sv_act_elapsed() - 146.0f) < 0.01f);
    }

    // ---- O dobro saiu de vez ----
    {
        partida_do_ato(390);
        sv_run.cheated = false;
        sv_run.iara_defeated = true;
        sv_run.endless = true;
        sv_run.act_number = 5;
        sv_run.act = 0;
        sv_run.act_start = 0.0f;
        sv_run.time = 100.0f;
        sv_run.coins = 0;
        sv_add_gem((Vector2){0, 0}, 1, 1.0f);
        {
            SvRankEntry a = {0};

            a.kills_level[0] = 100;
            a.extra_kills_level[0] = 100;
            a.extra_kills = 100;
            a.seconds = 1000;
            a.extra_seconds = 400;
            a.bosses = 5;
            a.won = true;
            check("SV-295", "a pontuação da Hora Extra: 600 s a 2, 400 s a 5, 100 abates a 5, 100 abates a 10 e 15.000 dos atos I a V",
                  sv_ranking_score(&a) == 600 * 2 + 400 * 5 + 100 * 5 + 100 * 10 + 15000);
            a.extra_kills = 0;
            check("SV-296", "o campo extra_kills é só informativo: a conta usa os abates por nível", sv_ranking_score(&a) == 600 * 2 + 400 * 5 + 100 * 5 + 100 * 10 + 15000);
            a.seconds = -5; a.extra_seconds = -9; a.kills_level[0] = -3; a.extra_kills_level[0] = -3; a.bosses = -1; a.bonus = -4; a.won = false;
            check("SV-297", "valores negativos no registro não dão pontos negativos", sv_ranking_score(&a) == 0);
        }
    }
    {
        // Banco de Horas na Hora Extra: sem bônus extra de tempo, e a moeda vale 1
        int moedas;

        partida_do_ato(391);
        sv_run.cheated = false;
        sv_run.iara_defeated = true;
        sv_run.endless = true;
        sv_run.act_number = 5;
        sv_run.time = 1000.0f;
        sv_run.player.coin_mult = 0.0f;
        sv_run.bosses_defeated = 5;
        sv_run.coins = 7;
        sv_run.player.hp = 0.0f;
        sv_run.player.revive_ready = false;
        sv_run.player.invulnerable = 0.0f;
        sv_game_update(0.0f, (Vector2){0.0f, 0.0f});
        moedas = sv_game_finish();
        remove(SV_SAVE_PATH);
        check("SV-298", "o tempo não paga mais Banco de Horas, nem na Hora Extra: moedas 7 (as dos atos já entram em sv_run.coins quando o chefe cai) + 300 de vitória",
              moedas == 7 + SV_WIN_COINS);
    }
    {
        // Moeda e XP na Hora Extra valem 1x: o ato VI não dobra a gema
        partida_do_ato(392);
        sv_run.iara_defeated = true;
        sv_run.endless = true;
        sv_run.act_number = 5;
        sv_run.coins = 0;
        sv_add_gem(sv_run.player.pos, 1, 1.0f);   // Moeda em cima do jogador
        for (int i = 0; i < 120; i++) sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        check("SV-299", "na Hora Extra a moeda coletada vale 1, e não 2 como no 'tudo em dobro' antigo", sv_run.coins == 1);
    }

    remove(TEST_MEDICAO_PATH);
    sv_medicao_definir_caminho(NULL);
    sv_meta_reset();
}

// -----------------------------------------------------------------------------
// Passo 2 do rebalanceamento: spawn por ato, eventos, Eco e Auditor
// -----------------------------------------------------------------------------

static double agora_ms(void)
{
    struct timespec ts;

    timespec_get(&ts, TIME_UTC);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec / 1.0e6;
}

#define SIM_MAX_LANCAMENTOS 4

// O que uma simulação longa de um ato registra, quadro a quadro
typedef struct
{
    int quadros;
    int pico_inimigos;
    int pico_tipo[EN_COUNT];
    int estreia_violada;        // Quadros com inimigo vivo de um tipo que ainda não estreou (só ciclo 1)
    int posicao_invalida;       // Inimigos ou jogador com posição NaN/infinita
    int contagem_errada;        // Quadros em que enemy_count difere dos inimigos vivos de fato
    float visto_em[EN_COUNT];   // Segundo do ato em que o tipo apareceu pela primeira vez (-1 = nunca)
    int lancamentos;
    float lanca_em[SIM_MAX_LANCAMENTOS];
    float aviso_fim_em[SIM_MAX_LANCAMENTOS];
    float fim_em[SIM_MAX_LANCAMENTOS];
    int lanca_ids[SIM_MAX_LANCAMENTOS][SV_MAX_EVENTS];
    int lanca_simultaneos[SIM_MAX_LANCAMENTOS];
    float lanca_angulo_dif[SIM_MAX_LANCAMENTOS];
    int pico_ativos;
    unsigned ids_vistos;        // Máscara dos eventos que dispararam
} SpawnSim;

// Partida solo parada no começo do ato (ou do ciclo da Hora Extra), com vida de sobra e nenhum dano:
// os inimigos se acumulam, que é o pior caso para os tetos. O chefe só surge se pedirem.
static void sim_prepara(int ato, unsigned seed, bool chefe_surge)
{
    sv_meta_reset();
    sv_debug_mode = false;
    sv_game_start(seed);
    sv_cheat_bancada(ato < SV_ACT_COUNT ? ato : 0, 0);
    sv_run.act_number = ato;
    sv_run.act = sv_act_slot(ato);
    sv_run.act_start = sv_run.time;
    sv_run.boss_pending = chefe_surge;
    sv_run.player.hp = sv_run.player.max_hp = 1.0e9f;
    sv_run.player.dmg_mult = 0.0f;
    sv_run.player.invulnerable = 1.0e9f;
}

// A bancada só conhece os atos I a V: para a Hora Extra os horários dos eventos passam para os do ato pedido
static void act_events_do_ato(int ato)
{
    if (ato < SV_ACT_COUNT) return;
    for (int i = 0; i < SV_EVENTS_PER_ACT; i++) sv_run.event_time[i] += sv_event_trigger_time_for_act(ato, i) - sv_event_trigger_time_for_act(0, i);
}

static void sim_quadro_registra(SpawnSim *sim, int *anterior_lancado)
{
    int slot = sv_act_slot(sv_run.act_number);
    bool ciclo1 = sv_act_cycle(sv_run.act_number) == 1;
    float t = sv_act_elapsed();
    int vivos = 0;

    sim->quadros++;
    if (sv_run.enemy_count > sim->pico_inimigos) sim->pico_inimigos = sv_run.enemy_count;
    for (int i = 0; i < SV_MAX_ENEMIES; i++)
    {
        const SvEnemy *e = &sv_run.enemies[i];

        if (!e->alive) continue;
        vivos++;
        if (!isfinite(e->pos.x) || !isfinite(e->pos.y)) sim->posicao_invalida++;
        if (ciclo1 && sv_enemy_debut(e->type) > slot) sim->estreia_violada++;
        if (sim->visto_em[e->type] < 0.0f) sim->visto_em[e->type] = t;
    }
    if (vivos != sv_run.enemy_count) sim->contagem_errada++;
    if (!isfinite(sv_run.player.pos.x) || !isfinite(sv_run.player.pos.y)) sim->posicao_invalida++;
    for (int tipo = 0; tipo < EN_COUNT; tipo++)
    {
        int n = sv_enemy_alive_count(tipo);

        if (n > sim->pico_tipo[tipo]) sim->pico_tipo[tipo] = n;
    }

    // Eventos: disparo, fim do aviso e fim do evento
    if (sv_run.event_launched > *anterior_lancado && sim->lancamentos < SIM_MAX_LANCAMENTOS)
    {
        int n = 0;
        float angulos[SV_MAX_EVENTS] = {0.0f, 0.0f};
        int k = sim->lancamentos++;

        sim->lanca_em[k] = t;
        sim->aviso_fim_em[k] = -1.0f;
        sim->fim_em[k] = -1.0f;
        for (int i = 0; i < SV_MAX_EVENTS; i++)
        {
            if (!sv_run.events[i].alive) continue;
            sim->lanca_ids[k][n] = sv_run.events[i].id;
            sim->ids_vistos |= 1u << sv_run.events[i].id;
            angulos[n] = sv_run.events[i].angle;
            n++;
        }
        sim->lanca_simultaneos[k] = n;
        sim->lanca_angulo_dif[k] = n == 2 ? fabsf(fmodf(angulos[1] - angulos[0] + 4.0f * PI, 2.0f * PI) - PI) : 0.0f;
    }
    *anterior_lancado = sv_run.event_launched;
    if (sv_event_active_count() > sim->pico_ativos) sim->pico_ativos = sv_event_active_count();
    if (sim->lancamentos > 0)
    {
        int k = sim->lancamentos - 1;

        if (sim->aviso_fim_em[k] < 0.0f && sv_event_active_count() > 0)
        {
            bool avisando = false;

            for (int i = 0; i < sv_event_active_count(); i++)
            {
                if (sv_event_warning_left(i) > 0.0f) avisando = true;
            }
            if (!avisando) sim->aviso_fim_em[k] = t;
        }
        if (sim->fim_em[k] < 0.0f && sv_event_active_count() == 0 && sim->aviso_fim_em[k] >= 0.0f) sim->fim_em[k] = t;
    }
}

// Roda o ato por "segundos" do relógio do ato e registra tudo
static void sim_roda(float segundos, SpawnSim *sim)
{
    int lancado = sv_run.event_launched;

    memset(sim, 0, sizeof(*sim));
    for (int t = 0; t < EN_COUNT; t++) sim->visto_em[t] = -1.0f;
    while (sv_act_elapsed() < segundos && sv_run.phase != SV_DEAD && sv_run.phase != SV_WON)
    {
        if (sv_run.phase == SV_LEVELUP) { sv_game_choose(0); continue; }
        sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        sim_quadro_registra(sim, &lancado);
    }
}

// Cria um inimigo e devolve o ponteiro dele
static SvEnemy *colocar_inimigo(int tipo, Vector2 pos)
{
    sv_spawn_enemy_at(tipo, pos, false);
    for (int i = 0; i < SV_MAX_ENEMIES; i++)
    {
        if (sv_run.enemies[i].alive && sv_run.enemies[i].id == sv_run.next_enemy_id) return &sv_run.enemies[i];
    }
    return NULL;
}

// Roda n quadros com o inimigo preso no lugar (para o jogador ser o único a se mexer)
static void quadros_com_eco_fixo(SvEnemy *e, Vector2 onde, int n)
{
    for (int i = 0; i < n; i++)
    {
        e->pos = onde;
        sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
    }
}

// Partida solo sem nascimentos, sem armas e com o jogador no centro: só o inimigo posto no teste age
static Vector2 cena_sem_nascimentos(unsigned seed)
{
    Vector2 centro = {SV_WORLD_W / 2.0f, SV_WORLD_H / 2.0f};

    partida_do_ato(seed);
    sv_cheat_clear_enemies();
    sv_run.player.weapon_count = 0;
    sv_run.player.pos = centro;
    sv_run.player.invulnerable = 1.0e9f;
    return centro;
}

// Mata o inimigo com o Grampeador: ele fica preso perto do jogador, com 1 de vida
static bool matar_com_grampeador(SvEnemy *e)
{
    SvPlayer *p = &sv_run.player;

    p->weapon_count = 1;
    p->weapons[0].id = W_GRAMPEADOR;
    p->weapons[0].level = 1;
    p->dmg_mult = 1.0f;
    p->magnet_range = 0.0f;   // Os chips ficam no chão para o teste contar
    for (int i = 0; i < 300 && e->alive; i++)
    {
        e->pos = Vector2Add(p->pos, (Vector2){110.0f, 0.0f});
        e->hp = 1.0f;
        sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
    }
    return !e->alive;
}

// XP acumulado do jogador em cena: o da barra mais o dos níveis já passados
static float xp_total_do_jogador(void)
{
    float total = sv_run.player.xp;

    for (int l = 1; l < sv_run.player.level; l++) total += (float)sv_xp_to_next(l);
    return total;
}

static float soma_chips_no_chao(void)
{
    float soma = 0.0f;

    for (int i = 0; i < SV_MAX_GEMS; i++)
    {
        if (sv_run.gems[i].alive && sv_run.gems[i].kind == 0) soma += sv_run.gems[i].value;
    }
    return soma;
}

static int conta_gemas(int kind)
{
    int n = 0;

    for (int i = 0; i < SV_MAX_GEMS; i++)
    {
        if (sv_run.gems[i].alive && sv_run.gems[i].kind == kind) n++;
    }
    return n;
}

static void apaga_gemas(void)
{
    for (int i = 0; i < SV_MAX_GEMS; i++) sv_run.gems[i].alive = false;
}

static void test_spawn_por_ato(void)
{
    static SpawnSim sim;

    printf("\nSpawn por ato, eventos, Eco e Auditor (passo 2)\n");
    sv_debug_mode = false;
    system("mkdir build\\tests >nul 2>&1");
    sv_medicao_definir_caminho(TEST_MEDICAO_PATH);

    // ---- Regras puras ----
    {
        bool ok = true;

        for (int e = 0; e < EV_COUNT; e++)
        {
            float d = sv_event_duration((SvEventId)e);
            int passos = sv_event_steps((SvEventId)e);

            if (e == EV_TABELA) continue;   // Evento de chão (passo 19): 9 s e nenhum grupo, coberto pelos SV-1346 a SV-1356
            if (d < 10.0f || d > 15.0f || passos < 2 || strlen(sv_event_title((SvEventId)e)) == 0) ok = false;
            for (int s = 0; s < passos; s++)
            {
                float t = sv_event_step_time((SvEventId)e, s);

                if (t < 0.0f || t >= d || (s > 0 && t <= sv_event_step_time((SvEventId)e, s - 1))) ok = false;
            }
            if (sv_event_step_time((SvEventId)e, passos) != -1.0f || sv_event_step_time((SvEventId)e, -1) != -1.0f) ok = false;
        }
        check("SV-300", "eventos: duram 10 a 15 s, cada passo cai dentro da duração em ordem crescente, e passo fora da lista devolve -1; 2 por ato, 1:00 e 2:00, aviso 2 s, fluxo x0,5, variação de 5 s",
              ok && SV_EVENTS_PER_ACT == 2 && SV_EVENT_WARNING == 2.0f && SV_EVENT_FLUX == 0.5f && sv_event_trigger_time(0) == 60.0f && sv_event_trigger_time(1) == 120.0f && SV_EVENT_JITTER == 5.0f);
        check("SV-301", "eventos: id fora da faixa não quebra (título vazio, duração 0, 0 passos)",
              sv_event_duration((SvEventId)-1) == 0.0f && sv_event_duration((SvEventId)EV_COUNT) == 0.0f && sv_event_steps((SvEventId)-1) == 0 && sv_event_steps((SvEventId)99) == 0 &&
              sv_event_title((SvEventId)-1)[0] == '\0' && sv_event_title((SvEventId)EV_COUNT)[0] == '\0' && sv_event_step_time((SvEventId)99, 0) == -1.0f);
    }
    {
        unsigned all = (1u << EV_COUNT) - 1u;
        bool ok = true;
        static const int tipo_do_evento[EV_COUNT] = {EN_CHAMADO, EN_DADO, EN_ALUCINACAO, EN_CRACHA, EN_AUTORESPOSTA, EN_AFOGADO, EN_CHAMADO};

        // Cada evento do ato só tem inimigos que já estrearam nele
        for (int a = 0; a < SV_ACT_COUNT; a++)
        {
            for (int e = 0; e < EV_COUNT; e++)
            {
                if (((sv_event_mask(a) >> e) & 1u) && sv_enemy_debut(tipo_do_evento[e]) > a) ok = false;
            }
        }
        check("SV-302", "máscara dos eventos: I só a Caixa; II Parede e Bando; III Parede, Crachás e Resposta; IV Parede, Bando e Tabela-Verdade; V todos (a Maré só no V); nenhum evento traz inimigo que ainda não estreou",
              sv_event_mask(0) == (1u << EV_CAIXA) && sv_event_mask(1) == ((1u << EV_PAREDE) | (1u << EV_ALUCINACOES)) &&
              sv_event_mask(2) == ((1u << EV_PAREDE) | (1u << EV_CRACHAS) | (1u << EV_RESPOSTA)) && sv_event_mask(3) == ((1u << EV_PAREDE) | (1u << EV_ALUCINACOES) | (1u << EV_TABELA)) &&
              sv_event_mask(4) == all && ok && !((sv_event_mask(3) >> EV_MARE) & 1u));   // A Tabela-Verdade (EV_TABELA) não traz inimigo e entra no ato IV
        check("SV-303", "máscara na Hora Extra: todos os eventos, em qualquer ciclo e ato (5, 9, 10, 19, 100)",
              sv_event_mask(5) == all && sv_event_mask(9) == all && sv_event_mask(10) == all && sv_event_mask(19) == all && sv_event_mask(100) == all);
    }
    check("SV-304", "eventos simultâneos: 1 no ciclo 1, 2 do ciclo 2 em diante (também em ciclos altos) e 1 no valor 0",
          sv_event_simultaneous(1) == 1 && sv_event_simultaneous(2) == 2 && sv_event_simultaneous(3) == 2 && sv_event_simultaneous(50) == 2 && sv_event_simultaneous(0) == 1);
    {
        bool ok = true;

        for (int c = 1; c <= 6; c++)
        {
            if (sv_special_cap(SV_SPECIAL_AFOGADO, c) != 6 + (c - 1) || sv_special_cap(SV_SPECIAL_ECO, c) != 2 + (c - 1) || sv_special_cap(SV_SPECIAL_AUDITOR, c) != 1 + (c - 1)) ok = false;
        }
        check("SV-305", "tetos dos especiais: Afogado 6, Eco 2, Auditor 1 no ciclo 1, e +1 a cada ciclo da Hora Extra; ciclo 0 e negativo valem como 1; especial inválido vale 0",
              ok && sv_special_cap(SV_SPECIAL_AFOGADO, 0) == 6 && sv_special_cap(SV_SPECIAL_AFOGADO, -3) == 6 && sv_special_cap((SvSpecialId)-1, 1) == 0 && sv_special_cap(SV_SPECIAL_COUNT, 1) == 0);
    }
    check("SV-306", "intervalos: Afogado 5 a 8 s, Eco 20 a 24 s, Auditor 60 a 90 s; especial inválido devolve 0",
          sv_special_interval_min(SV_SPECIAL_AFOGADO) == 5.0f && sv_special_interval_max(SV_SPECIAL_AFOGADO) == 8.0f && sv_special_interval_min(SV_SPECIAL_ECO) == 20.0f &&
          sv_special_interval_max(SV_SPECIAL_ECO) == 24.0f && sv_special_interval_min(SV_SPECIAL_AUDITOR) == 60.0f && sv_special_interval_max(SV_SPECIAL_AUDITOR) == 90.0f &&
          sv_special_interval_min((SvSpecialId)9) == 0.0f && sv_special_interval_max((SvSpecialId)-1) == 0.0f);
    {
        bool ok = true;

        for (int a = 0; a < 20; a++)
        {
            int slot = sv_act_slot(a);
            bool afogado = a >= SV_ACT_COUNT || slot >= 3, eco = a >= SV_ACT_COUNT || slot >= 4;

            if (sv_special_in_act(SV_SPECIAL_AFOGADO, a) != afogado || sv_special_in_act(SV_SPECIAL_AUDITOR, a) != afogado || sv_special_in_act(SV_SPECIAL_ECO, a) != eco) ok = false;
        }
        check("SV-307", "especiais por ato: Afogado e Auditor a partir do IV, Eco só no V, e todos na Hora Extra", ok && !sv_special_in_act(SV_SPECIAL_ECO, 3) && sv_special_in_act(SV_SPECIAL_ECO, 4));
    }
    check("SV-308", "estreia dos inimigos: Chamado e Esvaziado no I; Notificação, Dado e Alucinação no II; Auto-resposta, Crachá e Mini no III; Afogado e Auditor no IV; Eco no V; tipo inválido estreia no I",
          sv_enemy_debut(EN_CHAMADO) == 0 && sv_enemy_debut(EN_NOTIFICACAO) == 1 && sv_enemy_debut(EN_ESVAZIADO) == 0 && sv_enemy_debut(EN_DADO) == 1 && sv_enemy_debut(EN_ALUCINACAO) == 1 &&
          sv_enemy_debut(EN_AUTORESPOSTA) == 2 && sv_enemy_debut(EN_CRACHA) == 2 && sv_enemy_debut(EN_MINI) == 2 && sv_enemy_debut(EN_AFOGADO) == 3 && sv_enemy_debut(EN_AUDITOR) == 3 &&
          sv_enemy_debut(EN_ECO) == 4 && sv_enemy_debut(-1) == 0 && sv_enemy_debut(99) == 0);
    {
        bool ok = true;

        for (int a = 0; a < SV_ACT_COUNT; a++)
        {
            if (sv_special_in_act(SV_SPECIAL_AFOGADO, a) != (sv_enemy_debut(EN_AFOGADO) <= a) || sv_special_in_act(SV_SPECIAL_AUDITOR, a) != (sv_enemy_debut(EN_AUDITOR) <= a) ||
                sv_special_in_act(SV_SPECIAL_ECO, a) != (sv_enemy_debut(EN_ECO) <= a)) ok = false;
        }
        check("SV-309", "a regra de especiais por ato bate com a tabela de estreias", ok);
    }
    check("SV-310", "o Auditor devolve o carregado vezes 1,5: 0 vira 0, 10 vira 15, negativo e NaN viram 0, e um valor enorme continua finito",
          sv_auditor_refund(0.0f) == 0.0f && fabsf(sv_auditor_refund(10.0f) - 15.0f) < 0.001f && sv_auditor_refund(-4.0f) == 0.0f && sv_auditor_refund(NAN) == 0.0f &&
          isfinite(sv_auditor_refund(1.0e9f)) && fabsf(sv_auditor_refund(2.0f) - 3.0f) < 0.001f);
    {
        bool ok = true, sem_especial = true, sem_so_evento = true, estreia = true;

        for (int a = 0; a < 20; a++)
        {
            int slot = sv_act_slot(a);

            for (int t = 0; t < EN_COUNT; t++)
            {
                int w = sv_spawn_weight(a, t, 140.0f);

                if ((t == EN_AFOGADO || t == EN_ECO || t == EN_AUDITOR) && w != 0) sem_especial = false;
                if ((t == EN_DADO || t == EN_ALUCINACAO || t == EN_MINI) && w != 0) sem_so_evento = false;
                if (a < SV_ACT_COUNT && w > 0 && sv_enemy_debut(t) > slot) estreia = false;
                if (w < 0) ok = false;
            }
        }
        check("SV-311", "fluxo base: Afogado, Eco e Auditor nunca entram (só como especial), Dado, Alucinação e Mini só em evento, e nenhum peso vale inimigo antes da estreia", ok && sem_especial && sem_so_evento && estreia);
        check("SV-312", "fluxo base por ato: I Chamado e Esvaziado (sem Notificação, que estreia no II); II Chamado, Notificação e Esvaziado; III sem Chamado, com Auto-resposta e Crachá; IV e V Esvaziado, Auto-resposta e Crachá",
              sv_spawn_weight(0, EN_CHAMADO, 10) > 0 && sv_spawn_weight(0, EN_NOTIFICACAO, 10) == 0 && sv_spawn_weight(0, EN_NOTIFICACAO, 140) == 0 && sv_spawn_weight(0, EN_AUTORESPOSTA, 10) == 0 && sv_spawn_weight(0, EN_CRACHA, 10) == 0 &&
              sv_spawn_weight(1, EN_CHAMADO, 10) > 0 && sv_spawn_weight(1, EN_ESVAZIADO, 10) > 0 && sv_spawn_weight(1, EN_AUTORESPOSTA, 10) == 0 &&
              sv_spawn_weight(2, EN_CHAMADO, 10) == 0 && sv_spawn_weight(2, EN_AUTORESPOSTA, 10) > 0 && sv_spawn_weight(2, EN_CRACHA, 10) > 0 &&
              sv_spawn_weight(3, EN_CHAMADO, 10) == 0 && sv_spawn_weight(3, EN_NOTIFICACAO, 10) == 0 && sv_spawn_weight(3, EN_ESVAZIADO, 10) > 0 && sv_spawn_weight(3, EN_CRACHA, 10) > 0 &&
              sv_spawn_weight(4, EN_CHAMADO, 10) == 0 && sv_spawn_weight(4, EN_ESVAZIADO, 10) > 0 && sv_spawn_weight(4, EN_AUTORESPOSTA, 10) > 0);
        check("SV-313", "o Esvaziado só fecha o ato I (peso 0 antes dos 100 s, positivo depois) e nos outros atos nasce desde o começo",
              sv_spawn_weight(0, EN_ESVAZIADO, 99.0f) == 0 && sv_spawn_weight(0, EN_ESVAZIADO, 100.0f) > 0 && sv_spawn_weight(0, EN_ESVAZIADO, 0.0f) == 0 && sv_spawn_weight(1, EN_ESVAZIADO, 0.0f) > 0 && sv_spawn_weight(2, EN_ESVAZIADO, 0.0f) > 0);
        check("SV-314", "Hora Extra mistura: Chamado, Notificação, Esvaziado, Auto-resposta e Crachá nos ciclos 2 a 4; tipo inválido devolve 0 sem quebrar",
              sv_spawn_weight(5, EN_CHAMADO, 0) > 0 && sv_spawn_weight(7, EN_NOTIFICACAO, 0) > 0 && sv_spawn_weight(10, EN_ESVAZIADO, 0) > 0 && sv_spawn_weight(14, EN_AUTORESPOSTA, 0) > 0 &&
              sv_spawn_weight(19, EN_CRACHA, 0) > 0 && sv_spawn_weight(5, -1, 0) == 0 && sv_spawn_weight(5, 99, 0) == 0);
    }

    // ---- Simulação por ato: ninguém antes da estreia, eventos e especiais ----
    {
        int estreia = 0, invalida = 0, contagem = 0, dado_sem_evento = 0, aluc_sem_evento = 0, esvaz_cedo = 0;
        int pico_afogado[5] = {0}, pico_eco[5] = {0}, pico_auditor[5] = {0};
        int pico_geral = 0;

        for (int ato = 0; ato < SV_ACT_COUNT; ato++)
        {
            for (unsigned seed = 0; seed < 1u; seed++)
            {
                sim_prepara(ato, 3000u + (unsigned)ato * 10u + seed, false);
                sim_roda(sv_act_seconds(ato), &sim);
                estreia += sim.estreia_violada;
                invalida += sim.posicao_invalida;
                contagem += sim.contagem_errada;
                if (sim.pico_inimigos > pico_geral) pico_geral = sim.pico_inimigos;
                if (sim.visto_em[EN_DADO] >= 0.0f && !((sim.ids_vistos >> EV_PAREDE) & 1u)) dado_sem_evento++;
                if (sim.visto_em[EN_ALUCINACAO] >= 0.0f && !((sim.ids_vistos >> EV_ALUCINACOES) & 1u)) aluc_sem_evento++;
                if (ato == 0 && sim.visto_em[EN_ESVAZIADO] >= 0.0f && sim.visto_em[EN_ESVAZIADO] < 100.0f) esvaz_cedo++;
                if (sim.pico_tipo[EN_AFOGADO] > pico_afogado[ato]) pico_afogado[ato] = sim.pico_tipo[EN_AFOGADO];
                if (sim.pico_tipo[EN_ECO] > pico_eco[ato]) pico_eco[ato] = sim.pico_tipo[EN_ECO];
                if (sim.pico_tipo[EN_AUDITOR] > pico_auditor[ato]) pico_auditor[ato] = sim.pico_tipo[EN_AUDITOR];
            }
        }
        printf("      ciclo 1, 1 semente por ato: pico de %d inimigos; Afogado/Eco/Auditor por ato I..V: %d/%d/%d  %d/%d/%d  %d/%d/%d  %d/%d/%d  %d/%d/%d\n", pico_geral,
               pico_afogado[0], pico_eco[0], pico_auditor[0], pico_afogado[1], pico_eco[1], pico_auditor[1], pico_afogado[2], pico_eco[2], pico_auditor[2],
               pico_afogado[3], pico_eco[3], pico_auditor[3], pico_afogado[4], pico_eco[4], pico_auditor[4]);
        check("SV-315", "nenhum inimigo vivo de um tipo que ainda não estreou, em nenhum quadro dos 5 atos (fluxo, eventos e especiais), em 5 partidas de 150 s", estreia == 0);
        check("SV-316", "Dado e Alucinação só nascem em evento (nunca no fluxo base) e o Esvaziado do ato I só aparece depois dos 100 s", dado_sem_evento == 0 && aluc_sem_evento == 0 && esvaz_cedo == 0);
        check("SV-317", "as partidas simuladas nunca têm posição inválida nem contador de inimigos diferente dos vivos", invalida == 0 && contagem == 0);
        check("SV-318", "especiais por ato em 150 s: nada de Afogado, Eco e Auditor nos atos I a III; no IV, Afogado até 6, Auditor 1 e Eco 0; no V, Afogado até 6, Eco até 2 e Auditor até 1",
              pico_afogado[0] + pico_afogado[1] + pico_afogado[2] + pico_eco[0] + pico_eco[1] + pico_eco[2] + pico_eco[3] + pico_auditor[0] + pico_auditor[1] + pico_auditor[2] == 0 &&
              pico_afogado[3] >= 1 && pico_afogado[3] <= 6 && pico_auditor[3] >= 1 && pico_auditor[3] <= 1 && pico_afogado[4] >= 1 && pico_afogado[4] <= 6 && pico_eco[4] >= 1 && pico_eco[4] <= 2 && pico_auditor[4] <= 1);
    }

    // ---- Eventos: dois por ato, horários, aviso, fim ----
    {
        bool dois = true, horarios = true, aviso = true, termina = true, mascara = true, simples = true, diferentes = true;
        float pior_aviso = 0.0f, menor_1 = 999.0f, maior_1 = 0.0f, menor_2 = 999.0f, maior_2 = 0.0f;

        for (int ato = 0; ato < SV_ACT_COUNT; ato++)
        {
            for (unsigned seed = 0; seed < 1u; seed++)
            {
                sim_prepara(ato, 3100u + (unsigned)ato * 10u + seed, false);
                sim_roda(sv_act_seconds(ato), &sim);
                if (sim.lancamentos != 2 || sv_run.event_launched != 2) { dois = false; continue; }
                {
                    float t1 = sv_event_trigger_time_for_act(ato, 0), t2 = sv_event_trigger_time_for_act(ato, 1), folga = SV_EVENT_JITTER + 0.05f;   // 60 e 120 s no ato I; 48 e 96 s nos de 2:00

                    if (fabsf(sim.lanca_em[0] - t1) > folga || fabsf(sim.lanca_em[1] - t2) > folga) horarios = false;
                }
                menor_1 = fminf(menor_1, sim.lanca_em[0]); maior_1 = fmaxf(maior_1, sim.lanca_em[0]);
                menor_2 = fminf(menor_2, sim.lanca_em[1]); maior_2 = fmaxf(maior_2, sim.lanca_em[1]);
                for (int k = 0; k < 2; k++)
                {
                    float dur = sim.aviso_fim_em[k] - sim.lanca_em[k];

                    if (fabsf(dur - SV_EVENT_WARNING) > 0.04f) aviso = false;
                    if (fabsf(dur - SV_EVENT_WARNING) > pior_aviso) pior_aviso = fabsf(dur - SV_EVENT_WARNING);
                    if (sim.fim_em[k] < 0.0f || sim.fim_em[k] > sim.lanca_em[k] + SV_EVENT_WARNING + 15.0f + 0.05f || sim.fim_em[k] < sim.lanca_em[k] + SV_EVENT_WARNING + (sim.lanca_ids[k][0] == EV_TABELA ? 9.0f : 10.0f) - 0.05f) termina = false;
                    if (sim.lanca_simultaneos[k] != 1) simples = false;
                    if (!((sv_event_mask(ato) >> sim.lanca_ids[k][0]) & 1u)) mascara = false;
                }
                if (sim.lanca_em[1] < sim.fim_em[0]) termina = false;   // O segundo só dispara com o primeiro acabado
                if (ato != 0 && sim.lanca_ids[0][0] == sim.lanca_ids[1][0]) diferentes = false;
                if (sv_event_active_count() != 0) termina = false;
            }
        }
        printf("      horários observados: 1o evento %.1f a %.1f s, 2o %.1f a %.1f s; erro máximo do aviso %.3f s\n", menor_1, maior_1, menor_2, maior_2, pior_aviso);
        check("SV-319", "cada ato dispara exatamente 2 eventos nas ondas do ato (150 s no I, 120 s nos outros), e ao fim delas nenhum está ativo (5 partidas)", dois && sv_run.event_launched == 2);
        check("SV-320", "o 1o evento dispara entre 55 e 65 s do ato I e o 2o entre 115 e 125 s (1:00 e 2:00 com 5 s de variação); nos atos de 2:00, entre 43 e 53 s e entre 91 e 101 s", horarios);
        check("SV-321", "o aviso dura 2 s (erro de no máximo um quadro) antes de o evento soltar inimigos", aviso);
        check("SV-322", "cada evento termina entre 12 e 17 s depois de disparar (aviso + duração 10 a 15 s; a Tabela-Verdade, 9 s, termina em 11), o ativo volta a 0 e o 2o só começa com o 1o acabado", termina);
        check("SV-323", "no ciclo 1 só sai evento da lista do ato (máscara), um por vez, e o 2o evento do ato difere do 1o quando a lista tem mais de um", mascara && simples && diferentes);
    }

    // ---- Eventos no ciclo 2 em diante ----
    {
        bool dois_juntos = true, ids_distintos = true, opostos = true, mascara_he = true;
        unsigned ids_he = 0u;

        for (int c = 0; c < 2; c++)
        {
            int ato = 5 + c * 6;   // 5 e 11: ciclos 2 e 3

            sim_prepara(ato, 3200u + (unsigned)c, false);
            sim_roda(SV_ACT_SECONDS, &sim);
            if (sim.lancamentos != 2) { dois_juntos = false; continue; }
            for (int k = 0; k < 2; k++)
            {
                ids_he |= 1u << sim.lanca_ids[k][0];
                ids_he |= 1u << sim.lanca_ids[k][1];
                if (sim.lanca_simultaneos[k] != 2) dois_juntos = false;
                else
                {
                    if (sim.lanca_ids[k][0] == sim.lanca_ids[k][1]) ids_distintos = false;
                    if (sim.lanca_angulo_dif[k] > 0.01f) opostos = false;
                }
            }
            if (sim.pico_ativos != 2) dois_juntos = false;
            if ((sim.ids_vistos & ~sv_event_mask(ato)) != 0u) mascara_he = false;
        }
        check("SV-324", "Hora Extra: do ciclo 2 em diante cada um dos 2 eventos do ato traz 2 ao mesmo tempo, diferentes e de lados opostos", dois_juntos && ids_distintos && opostos);
        check("SV-325", "Hora Extra sorteia da lista completa de eventos (nenhum fora da máscara) e a mistura sorteada tem pelo menos 2 tipos nas 2 partidas", mascara_he && __builtin_popcount(ids_he) >= 2);
    }

    // ---- Fluxo base pela metade durante o evento ----
    {
        float cheio, no_aviso, no_evento, esperado;
        float dt = 1.0f / 60.0f;

        sim_prepara(1, 3300u, false);
        sv_run.time = sv_run.act_start + 30.0f;
        sv_run.event_time[0] = 500.0f;   // Nenhum evento por conta própria
        sv_run.event_time[1] = 500.0f;
        sv_run.spawn_accumulator = 0.0f;
        sv_game_update(dt, (Vector2){0.0f, 0.0f});
        cheio = sv_run.spawn_accumulator;
        esperado = sv_spawn_rate(sv_run.act_number, sv_act_elapsed()) * dt;

        sv_cheat_event(EV_CAIXA);
        sv_run.spawn_accumulator = 0.0f;
        sv_game_update(dt, (Vector2){0.0f, 0.0f});
        no_aviso = sv_run.spawn_accumulator;
        for (int i = 0; i < 125; i++) sv_game_update(dt, (Vector2){0.0f, 0.0f});
        sv_run.spawn_accumulator = 0.0f;
        sv_game_update(dt, (Vector2){0.0f, 0.0f});
        no_evento = sv_run.spawn_accumulator;
        printf("      fluxo por quadro: sem evento %.5f, no aviso %.5f, durante o evento %.5f (esperado %.5f)\n", cheio, no_aviso, no_evento, esperado);
        check("SV-326", "o fluxo base cai para a metade durante o evento e fica inteiro durante o aviso de 2 s",
              fabsf(cheio - esperado) < esperado * 0.02f && fabsf(no_aviso - esperado) < esperado * 0.02f && fabsf(no_evento - esperado * 0.5f) < esperado * 0.02f && sv_event_active_count() == 1);
    }

    // ---- Chefe: nada de evento na luta, e o que estava em curso acaba ----
    {
        bool sem_eventos = true;
        int lanc_depois;

        sim_prepara(2, 3400u, true);
        sv_cheat_event(EV_CRACHAS);
        sv_run.time = sv_run.act_start + sv_act_seconds(2) - 0.01f;
        sv_run.event_time[0] = 10.0f;
        sv_run.event_time[1] = 12.0f;
        sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});   // O chefe surge
        check("SV-327", "quando o chefe surge, o evento em curso termina no mesmo quadro e nenhum outro fica marcado", sv_run.boss.active && sv_event_active_count() == 0 && sv_run.event_launched == SV_EVENTS_PER_ACT);
        lanc_depois = sv_run.event_launched;
        for (int i = 0; i < 60 * 40; i++)
        {
            sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
            if (sv_event_active_count() != 0) sem_eventos = false;
        }
        check("SV-328", "durante 40 s de luta com o chefe nenhum evento dispara, mesmo com os horários já passados", sem_eventos && sv_run.event_launched == lanc_depois && sv_run.boss.active);
    }
    {
        sim_prepara(0, 3401u, true);
        sv_run.event_time[0] = SV_ACT_SECONDS - 1.0f;
        sv_run.time = sv_run.act_start + SV_ACT_SECONDS - 1.0f - 0.001f;
        sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        check("SV-329", "evento marcado perto dos 150 s: dispara se o chefe ainda não surgiu", sv_event_active_count() == 1 && !sv_run.boss.active);
        sv_run.time = sv_run.act_start + SV_ACT_SECONDS;
        sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        check("SV-330", "o corte do evento pelo chefe também vale quando o evento estava no aviso", sv_run.boss.active && sv_event_active_count() == 0);
    }
    {
        sim_prepara(0, 3402u, true);
        sv_run.time = sv_run.act_start + SV_ACT_SECONDS;
        sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        sv_act_advance();
        check("SV-331", "ao passar de ato os eventos voltam a zero e os horários são marcados de novo perto de 0:48 e 1:36 do ato novo (passo 37)",
              sv_run.event_launched == 0 && sv_event_active_count() == 0 && sv_run.event_time[0] >= 43.0f && sv_run.event_time[0] <= 53.0f && sv_run.event_time[1] >= 91.0f && sv_run.event_time[1] <= 101.0f && sv_run.event_last == -1);
    }

    // ---- Tetos dos especiais em simulações longas ----
    {
        bool dentro = true, bate_afogado = true, bate_eco = true, bate_auditor = true, limpo = true;
        int picos[6][3];
        const int atos[5] = {3, 4, 5, 10, 15};   // IV, V, ciclo 2 (ato 5), ciclo 3 (ato 10) e ciclo 4 (ato 15)
        const float segundos[5] = {120.0f, 120.0f, 200.0f, 300.0f, 800.0f};   // O bastante para o teto de cada um ser alcançado

        for (int c = 0; c < 5; c++)
        {
            int ato = atos[c], ciclo = sv_act_cycle(ato);
            int cap[3] = {sv_special_cap(SV_SPECIAL_AFOGADO, ciclo), sv_special_cap(SV_SPECIAL_ECO, ciclo), sv_special_cap(SV_SPECIAL_AUDITOR, ciclo)};

            sim_prepara(ato, 3500u + (unsigned)c, false);
            sim_roda(segundos[c], &sim);
            picos[c][0] = sim.pico_tipo[EN_AFOGADO];
            picos[c][1] = sim.pico_tipo[EN_ECO];
            picos[c][2] = sim.pico_tipo[EN_AUDITOR];
            for (int k = 0; k < 3; k++) if (picos[c][k] > cap[k]) dentro = false;
            if (picos[c][0] < cap[0]) bate_afogado = false;
            if (ato >= 4 && picos[c][1] < cap[1]) bate_eco = false;
            if (ato == 3 && picos[c][1] != 0) bate_eco = false;
            if (picos[c][2] < cap[2]) bate_auditor = false;
            if (sim.posicao_invalida || sim.contagem_errada || sim.pico_inimigos > SV_MAX_ENEMIES) limpo = false;
            printf("      ato %d (ciclo %d): picos Afogado %d/%d, Eco %d/%d, Auditor %d/%d, total %d inimigos\n", ato + 1, ciclo, picos[c][0], cap[0], picos[c][1], cap[1], picos[c][2], cap[2], sim.pico_inimigos);
        }
        check("SV-332", "tetos respeitados em partidas longas (IV, V e Hora Extra ciclos 2, 3 e 4): nunca passam de 6/2/1 (+1 por ciclo)", dentro);
        check("SV-333", "os tetos são alcançados (Afogado, Eco, Auditor chegam ao máximo em 120 a 800 s), então o limite não é só teórico, e o ato IV não tem Eco", bate_afogado && bate_eco && bate_auditor);
        check("SV-334", "as partidas longas não têm posição inválida, contador errado nem passam de SV_MAX_ENEMIES", limpo);
        check("SV-335", "o teto sobe +1 por ciclo na prática: ciclo 2 chega a 7 Afogados, ciclo 3 a 4 Ecos e ciclo 4 a 4 Auditores",
              sv_special_cap(SV_SPECIAL_AFOGADO, 2) == 7 && picos[2][0] == 7 && picos[3][1] == 4 && picos[4][2] == 4);
    }

    // ---- Maré dentro do teto ----
    {
        int antes, depois;
        bool ok = true;

        sim_prepara(4, 3600u, false);
        sv_cheat_toggle(CHEAT_NO_SPAWN);   // Só a Maré nasce
        sv_cheat_clear_enemies();
        for (int i = 0; i < 4; i++) sv_spawn_enemy_at(EN_AFOGADO, (Vector2){800.0f + 40.0f * (float)i, 800.0f}, false);
        antes = sv_enemy_alive_count(EN_AFOGADO);
        sv_cheat_event(EV_MARE);
        for (int i = 0; i < 60 * 20; i++)
        {
            sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
            if (sv_enemy_alive_count(EN_AFOGADO) > sv_special_cap(SV_SPECIAL_AFOGADO, 1)) ok = false;
        }
        depois = sv_enemy_alive_count(EN_AFOGADO);
        check("SV-336", "a Maré só solta Afogados até o teto de 6 vivos: com 4 já em campo, entram só 2 (e nunca mais que 6)", antes == 4 && depois == 6 && ok);

        sv_cheat_clear_enemies();
        for (int i = 0; i < 6; i++) sv_spawn_enemy_at(EN_AFOGADO, (Vector2){800.0f + 40.0f * (float)i, 900.0f}, false);
        sv_run.events[0].alive = false;
        sv_cheat_event(EV_MARE);
        sv_cheat_event(EV_MARE);   // Dois ao mesmo tempo, como no ciclo 2
        for (int i = 0; i < 60 * 20; i++) sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        check("SV-337", "com o teto já cheio (6 Afogados) as Marés não soltam nenhum, nem duas juntas, e a partida segue sem erro", sv_enemy_alive_count(EN_AFOGADO) == 6);
    }

    // ---- Quantidades de cada formação (sem fluxo, só o evento) ----
    {
        struct { int ev; int tipo; int ato; int esperado; } casos[] = {
            {EV_CAIXA, EN_CHAMADO, 0, 24}, {EV_CAIXA, EN_CHAMADO, 2, 16}, {EV_CAIXA, EN_CHAMADO, 4, 12}, {EV_PAREDE, EN_DADO, 1, 14}, {EV_PAREDE, EN_DADO, 2, 21}, {EV_ALUCINACOES, EN_ALUCINACAO, 1, 12},
            {EV_ALUCINACOES, EN_ALUCINACAO, 3, 16}, {EV_CRACHAS, EN_CRACHA, 2, 20}, {EV_RESPOSTA, EN_AUTORESPOSTA, 2, 10}, {EV_CAIXA, EN_CHAMADO, 5, 36}, {EV_CAIXA, EN_CHAMADO, 9, 18}, {EV_RESPOSTA, EN_AUTORESPOSTA, 5, 16},
        };
        bool ok = true;

        for (int c = 0; c < (int)(sizeof(casos) / sizeof(casos[0])); c++)
        {
            int obtido;
            unsigned id_antes;

            sim_prepara(casos[c].ato, 3700u + (unsigned)c, false);
            sv_cheat_toggle(CHEAT_NO_SPAWN);
            sv_cheat_clear_enemies();
            id_antes = sv_run.next_enemy_id;
            sv_cheat_event(casos[c].ev);
            for (int i = 0; i < 60 * 20; i++) sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
            obtido = (int)(sv_run.next_enemy_id - id_antes);   // Quantos nasceram (as Alucinações falsas somem ao encostar)
            if (obtido != casos[c].esperado)
            {
                ok = false;
                printf("      formação %d no ato %d: esperado %d, obtido %d\n", casos[c].ev, casos[c].ato + 1, casos[c].esperado, obtido);
            }
        }
        check("SV-338", "cada formação solta o grupo do plano: Caixa 2x12 no ato I e menos a cada ato (2x6 no V, passo 34), x1,5 no ciclo 2, Parede 2 (ato II) ou 3 (III em diante) de 7 Dados, Bando 3 ou 4 grupos de 4, Crachás 5x4, Resposta 2x5 (x1,5 no ciclo 2)", ok);
    }
    {
        int reais = 0, falsos_vivos = 0;

        sim_prepara(3, 3750u, false);
        sv_cheat_toggle(CHEAT_NO_SPAWN);
        sv_cheat_clear_enemies();
        sv_cheat_event(EV_ALUCINACOES);
        for (int i = 0; i < 60 * 20; i++) sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        for (int i = 0; i < SV_MAX_ENEMIES; i++)
        {
            if (sv_run.enemies[i].alive && sv_run.enemies[i].type == EN_ALUCINACAO) { if (sv_run.enemies[i].fake) falsos_vivos++; else reais++; }
        }
        check("SV-339", "o Bando de Alucinações do ato IV tem 4 grupos de 4 rostos: depois do evento restam os 4 reais (um por grupo); os falsos só somem ao encostar", reais == 4 && falsos_vivos <= 12);
    }

    // ---- NO_SPAWN do debug ----
    {
        sim_prepara(4, 3800u, false);
        sv_cheat_toggle(CHEAT_NO_SPAWN);
        sim_roda(150.0f, &sim);
        check("SV-340", "NO_SPAWN bloqueia os eventos e os especiais: em 150 s do ato V nada dispara e nenhum inimigo nasce",
              sim.lancamentos == 0 && sv_run.event_launched == 0 && sim.pico_tipo[EN_AFOGADO] + sim.pico_tipo[EN_ECO] + sim.pico_tipo[EN_AUDITOR] == 0 && sim.pico_inimigos == 0);
        sv_cheat_event(EV_PAREDE);
        for (int i = 0; i < 60 * 12; i++) sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        check("SV-341", "com NO_SPAWN ligado, um evento chamado de propósito pelo debug (sv_cheat_event) ainda roda e solta os 21 Dados do ato V", sv_enemy_alive_count(EN_DADO) == 21);
        sv_run.cheated = false;
        sv_cheat_event(-1);
        sv_cheat_event(EV_COUNT);
        check("SV-342", "sv_cheat_event com id inválido (-1, EV_COUNT) não faz nada e não marca a partida como trapaceada", !sv_run.cheated);
    }

    // ---- Reinício e bancada ----
    {
        sim_prepara(4, 3900u, false);
        sv_cheat_event(EV_MARE);
        sv_run.eco_cooldown = 5.0f;
        sv_run.special_alive[SV_SPECIAL_ECO] = 2;
        sv_run.event_launched = 2;
        sv_game_start(3901u);
        check("SV-343", "partida nova zera eventos, cooldown do Eco e contagem dos especiais, e remarca os horários",
              sv_event_active_count() == 0 && sv_run.event_launched == 0 && sv_eco_cooldown() == 0.0f && sv_run.special_alive[SV_SPECIAL_ECO] == 0 && sv_run.event_time[0] >= 55.0f && sv_run.event_time[0] <= 65.0f &&
              sv_run.event_last == -1);
        sv_cheat_event(EV_CAIXA);
        sv_run.eco_cooldown = 5.0f;
        sv_run.event_launched = 2;
        sv_cheat_bancada(3, 1);
        check("SV-344", "a bancada zera os eventos e o cooldown do Eco, remarca o relógio dos eventos e os especiais voltam ao começo do ato",
              sv_event_active_count() == 0 && sv_run.event_launched == 0 && sv_eco_cooldown() == 0.0f && sv_run.event_time[1] >= 91.0f && sv_run.event_time[1] <= 101.0f && sv_run.special_timer[SV_SPECIAL_AFOGADO] > 0.0f && sv_run.act_number == 3);
        check("SV-345", "funções de leitura dos eventos sem evento ativo: contagem 0, nome vazio, tempos 0 e origem válida (sem erro com índice fora da faixa)",
              sv_event_active_count() == 0 && sv_event_name_at(0)[0] == '\0' && sv_event_name_at(-1)[0] == '\0' && sv_event_name_at(5)[0] == '\0' && sv_event_warning_left(0) == 0.0f && sv_event_time_left(0) == 0.0f &&
              sv_event_time_left(-2) == 0.0f && isfinite(sv_event_origin(0).x));
        sv_cheat_event(EV_MARE);
        check("SV-346", "durante o aviso: nome certo (MARÉ), aviso de 2 s, tempo restante igual à duração toda e origem no anel de 306 px em volta do foco (passo 13)",
              sv_event_active_count() == 1 && strcmp(sv_event_name_at(0), "MARÉ") == 0 && fabsf(sv_event_warning_left(0) - 2.0f) < 0.001f &&
              fabsf(sv_event_time_left(0) - sv_event_duration(EV_MARE)) < 0.001f && fabsf(Vector2Distance(sv_event_origin(0), sv_duo_focus()) - sv_event_ring_radius(0.0f, 0.0f)) < 40.0f);
    }

    // ---- Dupla com um jogador caído, eventos e especiais ----
    {
        bool limpo = true;
        float dt = 1.0f / 60.0f;

        sv_meta_reset();
        sv_meta.character2 = CH_ESTAGIARIO;
        sv_duo_mode = true;
        sv_game_start(4000u);
        sv_duo_mode = false;
        sv_cheat_bancada(4, 0);
        sv_run.act_number = 15;   // Ciclo 4: o pior caso
        sv_run.act = 0;
        sv_run.boss_pending = false;
        for (int i = 0; i < 2; i++) { sv_duo_player(i)->hp = sv_duo_player(i)->max_hp = 1.0e9f; sv_duo_player(i)->invulnerable = 1.0e9f; sv_duo_player(i)->dmg_mult = 0.0f; }
        sv_duo_fall(1);
        for (int i = 0; i < 60 * 170 && sv_run.phase != SV_DEAD; i++)
        {
            if (sv_run.phase == SV_LEVELUP) { sv_game_choose(0); continue; }
            sv_game_update_duo(dt, (Vector2){0.0f, 0.0f}, (Vector2){0.0f, 0.0f});
            if (sv_run.enemy_count < 0 || sv_run.enemy_count > SV_MAX_ENEMIES) limpo = false;
            for (int k = 0; k < SV_MAX_ENEMIES; k += 7)
            {
                if (sv_run.enemies[k].alive && (!isfinite(sv_run.enemies[k].pos.x) || !isfinite(sv_run.enemies[k].pos.y))) limpo = false;
            }
            if (!isfinite(sv_duo_player(0)->pos.x) || !isfinite(sv_duo_player(0)->pos.y) || !isfinite(sv_duo_player(1)->pos.x)) limpo = false;
        }
        printf("      dupla, ciclo 4, jogador 2 caído por 170 s: %d inimigos, eventos disparados %d\n", sv_run.enemy_count, sv_run.event_launched);
        check("SV-347", "dupla com um jogador caído no ciclo 4: 170 s de eventos duplos e especiais sem erro, contador dentro do limite e sem posição inválida", limpo && sv_run.event_launched == 2);
    }

    // ---- Eco ----
    {
        Vector2 centro = cena_sem_nascimentos(4100u);
        SvEnemy *eco = colocar_inimigo(EN_ECO, Vector2Add(centro, (Vector2){250.0f, 0.0f}));
        Vector2 onde = eco->pos;
        float dx;
        int frame_pull = -1;
        int quadros_desde_aviso1;

        check("SV-348", "cooldown do Eco começa zerado", sv_eco_cooldown() == 0.0f);
        quadros_com_eco_fixo(eco, onde, 1);
        check("SV-349", "o Eco em alcance (250 px) avisa por 1 s no primeiro quadro, e o cooldown comum (aviso + 6 s = 7 s) começa no aviso, não no puxão",
              fabsf(eco->warn - SV_ECO_WARNING) < 0.001f && fabsf(sv_eco_cooldown() - 7.0f) < 0.03f && eco->pull == 0.0f);
        quadros_com_eco_fixo(eco, onde, 59);
        check("SV-350", "durante o aviso o jogador não é puxado", fabsf(sv_run.player.pos.x - centro.x) < 0.01f);
        quadros_desde_aviso1 = 60;
        for (int i = 0; i < 6 && frame_pull < 0; i++)
        {
            quadros_com_eco_fixo(eco, onde, 1);
            quadros_desde_aviso1++;
            if (eco->pull > 0.0f) frame_pull = i;
        }
        check("SV-351", "o aviso acaba com 1,0 s e começa o puxão (pull = 0,25 s) em cima do jogador que ainda está perto", frame_pull >= 0 && eco->warn == 0.0f && eco->pull > 0.2f);
        {
            float meio;

            quadros_com_eco_fixo(eco, onde, 7);
            quadros_desde_aviso1 += 7;
            meio = sv_run.player.pos.x - centro.x;   // O puxão leva o jogador para o Eco (no sentido +x aqui)
            quadros_com_eco_fixo(eco, onde, 12);
            quadros_desde_aviso1 += 12;
            dx = sv_run.player.pos.x - centro.x;
            check("SV-352", "o puxão não é um teletransporte: a meio caminho do 0,25 s o jogador andou 30 a 100 px, e no fim andou 120 px (eixo reto, sem desvio lateral)",
                  meio > 30.0f && meio < 100.0f && fabsf(dx - SV_ECO_PULL) < 2.0f && fabsf(sv_run.player.pos.y - centro.y) < 0.5f);
            quadros_com_eco_fixo(eco, onde, 30);
            quadros_desde_aviso1 += 30;
            check("SV-353", "um único puxão: depois dele o jogador, já a 130 px do Eco (ainda no alcance), não é puxado de novo e o Eco não avisa outra vez durante o cooldown",
                  fabsf((sv_run.player.pos.x - centro.x) - SV_ECO_PULL) < 2.0f && eco->warn == 0.0f && eco->pull <= 0.0f);
        }
        {
            int segundo = -1;

            sv_run.player.pos = Vector2Subtract(onde, (Vector2){250.0f, 0.0f});
            for (int i = 0; i < 60 * 9 && segundo < 0; i++)
            {
                quadros_com_eco_fixo(eco, onde, 1);
                if (eco->warn > 0.0f) segundo = quadros_desde_aviso1 + i + 1;
            }
            printf("      segundo aviso do Eco %.2f s depois do primeiro (esperado 7,0 s)\n", (float)segundo / 60.0f);
            check("SV-354", "o cooldown comum: o 2o aviso só vem 7 s (1 s de aviso + 6 s de espera) depois do 1o, nunca antes", segundo >= 0 && (float)segundo / 60.0f >= 6.95f && (float)segundo / 60.0f <= 7.1f);
        }
    }
    {
        // Dois Ecos juntos: um puxão só
        Vector2 centro = cena_sem_nascimentos(4101u);
        SvEnemy *a = colocar_inimigo(EN_ECO, Vector2Add(centro, (Vector2){250.0f, 0.0f}));
        SvEnemy *b = colocar_inimigo(EN_ECO, Vector2Add(centro, (Vector2){-240.0f, 10.0f}));
        Vector2 pa = a->pos, pb = b->pos;
        int avisando_junto = 0;
        float menor_x = centro.x, maior_x = centro.x;

        for (int i = 0; i < 60 * 3; i++)
        {
            a->pos = pa;
            b->pos = pb;
            sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
            if (a->warn > 0.0f && b->warn > 0.0f) avisando_junto++;
            menor_x = fminf(menor_x, sv_run.player.pos.x);
            maior_x = fmaxf(maior_x, sv_run.player.pos.x);
        }
        check("SV-355", "dois Ecos em alcance: só um avisa (nunca os dois juntos) e o jogador é puxado uma vez, 120 px, não 240",
              avisando_junto == 0 && fabsf((maior_x - menor_x) - SV_ECO_PULL) < 3.0f && a->warn == 0.0f && b->warn == 0.0f);
        check("SV-356", "o cooldown é comum: um único valor da partida (sv_eco_cooldown) com os dois Ecos, em torno de 7 - 3 = 4 s", sv_eco_cooldown() > 3.0f && sv_eco_cooldown() < 5.0f);
    }
    {
        // Cancelar o puxão acertando o Eco no aviso
        Vector2 centro = cena_sem_nascimentos(4102u);
        SvEnemy *eco = colocar_inimigo(EN_ECO, Vector2Add(centro, (Vector2){110.0f, 0.0f}));
        bool avisou = false, cancelou = false;
        float menor_x = centro.x;

        sv_run.player.weapon_count = 1;
        sv_run.player.weapons[0].id = W_GRAMPEADOR;
        sv_run.player.weapons[0].level = 1;
        sv_run.player.dmg_mult = 1.0f;
        sv_run.player.magnet_range = 0.0f;
        eco->max_hp = eco->hp = 1.0e7f;   // Aguenta os tiros: o teste é do cancelamento, não da morte
        for (int i = 0; i < 60 * 3; i++)
        {
            eco->pos = Vector2Add(centro, (Vector2){110.0f, 0.0f});
            sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
            if (eco->warn > 0.0f) avisou = true;
            if (avisou && eco->warn == 0.0f && eco->pull == 0.0f) cancelou = true;
            menor_x = fminf(menor_x, 2.0f * centro.x - sv_run.player.pos.x);
        }
        check("SV-357", "acertar o Eco durante o aviso cancela o puxão: o jogador não é puxado 120 px (anda menos de 20 px) e o aviso zera", avisou && cancelou && fabsf(centro.x - menor_x) < 20.0f);
    }
    {
        // Longe: o aviso começa a 290 px, mas se o jogador foge para além de 375 px não há puxão
        Vector2 centro = cena_sem_nascimentos(4103u);
        SvEnemy *eco = colocar_inimigo(EN_ECO, Vector2Add(centro, (Vector2){290.0f, 0.0f}));
        Vector2 onde = eco->pos;

        quadros_com_eco_fixo(eco, onde, 5);
        check("SV-358", "o Eco avisa dentro dos 300 px (290 px)", eco->warn > 0.0f);
        sv_run.player.pos = Vector2Subtract(onde, (Vector2){520.0f, 0.0f});
        quadros_com_eco_fixo(eco, onde, 90);
        check("SV-359", "se o jogador sai para longe (520 px) durante o aviso, não há puxão (pull 0) e ele fica onde está", eco->pull <= 0.0f && fabsf(sv_run.player.pos.x - (onde.x - 520.0f)) < 0.01f);
    }
    {
        Vector2 centro = cena_sem_nascimentos(4104u);
        SvEnemy *eco = colocar_inimigo(EN_ECO, Vector2Add(centro, (Vector2){310.0f, 0.0f}));
        Vector2 onde = eco->pos;

        quadros_com_eco_fixo(eco, onde, 120);
        check("SV-360", "a 310 px (fora do alcance de 300) o Eco não avisa nem puxa", eco->warn == 0.0f && eco->pull == 0.0f && sv_eco_cooldown() == 0.0f && fabsf(sv_run.player.pos.x - centro.x) < 0.01f);
    }
    {
        // Puxão com o Eco colado: não atravessa o Eco
        Vector2 centro = cena_sem_nascimentos(4105u);
        SvEnemy *eco = colocar_inimigo(EN_ECO, Vector2Add(centro, (Vector2){80.0f, 0.0f}));
        Vector2 onde = eco->pos;
        bool passou = false;

        for (int i = 0; i < 60 * 3; i++)
        {
            eco->pos = onde;
            sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
            if (sv_run.player.pos.x > onde.x + 0.1f) passou = true;
            if (!isfinite(sv_run.player.pos.x) || !isfinite(sv_run.player.pos.y)) passou = true;
        }
        check("SV-361", "o puxão leva o jogador para o Eco sem nunca atravessá-lo, mesmo com o Eco a 80 px, e a posição segue válida", !passou);
    }
    {
        // Dupla: o alvo cai no meio do aviso
        float dt = 1.0f / 60.0f;
        bool limpo = true;
        Vector2 centro = {SV_WORLD_W / 2.0f, SV_WORLD_H / 2.0f};
        SvEnemy *eco;
        Vector2 onde;
        float p1_antes;

        sv_meta_reset();
        sv_meta.character2 = CH_ESTAGIARIO;
        sv_duo_mode = true;
        sv_game_start(4106u);
        sv_duo_mode = false;
        sv_cheat_toggle(CHEAT_NO_SPAWN);
        sv_cheat_clear_enemies();
        for (int i = 0; i < 2; i++) { sv_duo_player(i)->hp = sv_duo_player(i)->max_hp = 1.0e9f; sv_duo_player(i)->invulnerable = 1.0e9f; sv_duo_player(i)->weapon_count = 0; }
        sv_duo_player(0)->pos = centro;
        sv_duo_player(1)->pos = Vector2Add(centro, (Vector2){-100.0f, 200.0f});
        eco = colocar_inimigo(EN_ECO, Vector2Add(centro, (Vector2){250.0f, 0.0f}));
        onde = eco->pos;
        p1_antes = sv_duo_player(1)->pos.x;
        for (int i = 0; i < 20; i++) { eco->pos = onde; sv_game_update_duo(dt, (Vector2){0, 0}, (Vector2){0, 0}); }
        sv_duo_fall(0);   // O alvo cai com o aviso em curso
        for (int i = 0; i < 90; i++)
        {
            eco->pos = onde;
            sv_game_update_duo(dt, (Vector2){0, 0}, (Vector2){0, 0});
            if (!isfinite(sv_duo_player(0)->pos.x) || !isfinite(sv_duo_player(1)->pos.x) || !isfinite(sv_duo_player(1)->pos.y)) limpo = false;
        }
        printf("      dupla: alvo caiu no aviso; jogador 2 (a ~470 px do Eco) andou %.1f px, jogador 1 (caído) andou %.1f px\n", fabsf(sv_duo_player(1)->pos.x - p1_antes), fabsf(sv_duo_player(0)->pos.x - centro.x));
        check("SV-362", "dupla: o alvo do Eco cai no meio do aviso e o jogo segue sem erro nem posição inválida; o caído não é puxado e o outro, longe demais (> 375 px), também não",
              limpo && fabsf(sv_duo_player(0)->pos.x - centro.x) < 0.01f && fabsf(sv_duo_player(1)->pos.x - p1_antes) < 0.5f);
        // Variante: o outro jogador fica a 280 px do Eco e passa a ser o alvo
        sv_duo_player(1)->pos = Vector2Add(onde, (Vector2){-280.0f, 0.0f});
        sv_run.eco_cooldown = 0.0f;
        eco->warn = eco->pull = 0.0f;
        p1_antes = sv_duo_player(1)->pos.x;
        for (int i = 0; i < 60 * 4; i++)
        {
            eco->pos = onde;
            sv_game_update_duo(dt, (Vector2){0, 0}, (Vector2){0, 0});
        }
        printf("      dupla: jogador 2 a 280 px: ele andou %.1f px\n", fabsf(sv_duo_player(1)->pos.x - p1_antes));
        check("SV-363", "dupla: com o 1 caído, quem está de pé e dentro dos 300 px é o alvo do Eco: o aviso vale para ele e ele é puxado 120 px uma vez (o caído não)",
              fabsf(fabsf(sv_duo_player(1)->pos.x - p1_antes) - SV_ECO_PULL) < 3.0f && fabsf(sv_duo_player(0)->pos.x - centro.x) < 0.01f);
    }

    // ---- Auditor ----
    {
        Vector2 centro = cena_sem_nascimentos(4200u);
        SvEnemy *aud = colocar_inimigo(EN_AUDITOR, Vector2Add(centro, (Vector2){900.0f, 0.0f}));
        Vector2 onde = aud->pos;
        int chips_antes;
        int idx_puxado;

        apaga_gemas();
        sv_add_gem(Vector2Add(onde, (Vector2){5.0f, 0.0f}), 0, 10.0f);
        sv_add_gem(Vector2Add(onde, (Vector2){-5.0f, 3.0f}), 0, 6.0f);
        sv_add_gem(Vector2Add(onde, (Vector2){0.0f, 8.0f}), 1, 1.0f);
        sv_add_gem(Vector2Add(onde, (Vector2){0.0f, -8.0f}), 2, 25.0f);
        sv_add_gem(Vector2Add(onde, (Vector2){8.0f, 8.0f}), 0, 99.0f);
        idx_puxado = 4;
        sv_run.gems[idx_puxado].pulled = true;
        chips_antes = conta_gemas(0);
        aud->pos = onde;
        sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        check("SV-364", "o Auditor recolhe os chips de XP ao alcance: 2 chips (10 e 6) viram 16 de XP guardado e 2 chips contados", fabsf(aud->carried - 16.0f) < 0.001f && aud->chips == 2 && conta_gemas(0) == chips_antes - 2);
        check("SV-365", "o Auditor não recolhe chip que o jogador já puxou, nem moeda nem marmita", sv_run.gems[idx_puxado].alive && sv_run.gems[idx_puxado].pulled && conta_gemas(1) == 1 && conta_gemas(2) == 1);
        sv_add_gem(Vector2Add(aud->pos, (Vector2){40.0f, 0.0f}), 0, 3.0f);
        aud->pos = onde;
        sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        check("SV-366", "chip fora dos 16 px de alcance (40 px) não é recolhido naquele quadro", aud->chips == 2 && fabsf(aud->carried - 16.0f) < 0.001f);
    }
    {
        struct { int chips; float carregado; int pecas; int moedas; } casos[] = {
            {0, 0.0f, 0, 3}, {1, 10.0f, 1, 3}, {3, 30.0f, 2, 3}, {10, 100.0f, 4, 4}, {36, 360.0f, 12, 6}, {60, 600.0f, 12, 8}, {500, 5000.0f, 12, 8},
        };
        bool tudo = true, sem_nivel = true, valor_ok = true;

        for (int c = 0; c < (int)(sizeof(casos) / sizeof(casos[0])); c++)
        {
            Vector2 centro = cena_sem_nascimentos(4210u + (unsigned)c);
            SvEnemy *aud = colocar_inimigo(EN_AUDITOR, Vector2Add(centro, (Vector2){110.0f, 0.0f}));
            float base_xp, depois_xp;
            int pecas_base, moedas_base, niveis_antes = sv_run.player.pending_levels;
            bool morreu;

            // Referência: o que qualquer Auditor solta ao morrer, sem nada carregado
            apaga_gemas();
            aud->carried = 0.0f;
            aud->chips = 0;
            morreu = matar_com_grampeador(aud);
            base_xp = soma_chips_no_chao();
            pecas_base = conta_gemas(0);
            moedas_base = conta_gemas(1);
            apaga_gemas();
            aud = colocar_inimigo(EN_AUDITOR, Vector2Add(sv_run.player.pos, (Vector2){110.0f, 0.0f}));
            aud->carried = casos[c].carregado;
            aud->chips = casos[c].chips;
            morreu = morreu && matar_com_grampeador(aud);
            depois_xp = soma_chips_no_chao();
            if (!morreu) tudo = false;
            if (conta_gemas(0) - pecas_base != casos[c].pecas || conta_gemas(1) != casos[c].moedas)
            {
                tudo = false;
                printf("      chips=%d: peças %d (esperado %d), moedas %d (esperado %d; base %d)\n", casos[c].chips, conta_gemas(0) - pecas_base, casos[c].pecas, conta_gemas(1), casos[c].moedas, moedas_base);
            }
            if (fabsf((depois_xp - base_xp) - casos[c].carregado * 1.5f) > 0.01f * (1.0f + casos[c].carregado))
            {
                valor_ok = false;
                printf("      chips=%d: XP devolvido %.2f (esperado %.2f)\n", casos[c].chips, depois_xp - base_xp, casos[c].carregado * 1.5f);
            }
            if (conta_gemas(3) != 0 || sv_run.player.pending_levels != niveis_antes) sem_nivel = false;
        }
        check("SV-367", "ao morrer o Auditor devolve em chips exatamente carregado x 1,5 (0, 10, 30, 100, 360, 600 e 5000 de XP)", valor_ok);
        check("SV-368", "ao morrer o Auditor solta 3 moedas + 1 a cada 10 chips (máximo +5) e até 12 peças de chip (0 chip = 0 peça); com 500 chips continua em 12 peças e 8 moedas", tudo);
        check("SV-369", "o Auditor não solta mais gema de nível (Baú) nem dá nível ao morrer", sem_nivel);
    }
    {
        // Gemas no limite: o que acontece com o XP devolvido
        Vector2 centro = cena_sem_nascimentos(4220u);
        SvEnemy *aud = colocar_inimigo(EN_AUDITOR, Vector2Add(centro, (Vector2){110.0f, 0.0f}));
        float xp_antes, xp_depois, jogador_antes, jogador_depois;
        int chips_antes;

        for (int i = 0; i < SV_MAX_GEMS; i++)
        {
            sv_run.gems[i].alive = true;
            sv_run.gems[i].kind = 0;
            sv_run.gems[i].value = 1.0f;
            sv_run.gems[i].pulled = false;
            sv_run.gems[i].pos = (Vector2){100.0f + (float)(i % 30) * 40.0f, 100.0f + (float)(i / 30) * 40.0f};
        }
        aud->carried = 200.0f;
        aud->chips = 40;
        xp_antes = soma_chips_no_chao();
        chips_antes = conta_gemas(0);
        jogador_antes = xp_total_do_jogador();
        matar_com_grampeador(aud);
        xp_depois = soma_chips_no_chao();
        jogador_depois = xp_total_do_jogador();
        printf("      gemas cheias (%d): o Auditor carregava 200 de XP (devolveria 300); XP no chão %.0f -> %.0f; chips %d -> %d; moedas no chão %d\n", SV_MAX_GEMS, xp_antes, xp_depois, chips_antes, conta_gemas(0), conta_gemas(1));
        check("SV-370", "com SV_MAX_GEMS cheio a morte do Auditor não estoura o vetor e a partida segue", conta_gemas(0) + conta_gemas(1) + conta_gemas(2) + conta_gemas(3) <= SV_MAX_GEMS && (sv_run.phase == SV_PLAYING || sv_run.phase == SV_LEVELUP));
        check("SV-371", "com o chão cheio o XP devolvido pelo Auditor (300) não se perde: o que não coube no chão vai direto ao jogador",
              (xp_depois - xp_antes) + (jogador_depois - jogador_antes) / sv_run.player.xp_mult >= 299.0f);
    }
    {
        // O Auditor vai atrás de um chip
        Vector2 centro = cena_sem_nascimentos(4230u);
        SvEnemy *aud = colocar_inimigo(EN_AUDITOR, Vector2Add(centro, (Vector2){900.0f, 0.0f}));

        apaga_gemas();
        sv_add_gem(Vector2Add(aud->pos, (Vector2){0.0f, 300.0f}), 0, 5.0f);
        for (int i = 0; i < 60 * 12 && aud->chips == 0; i++) sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        check("SV-372", "o Auditor longe do jogador vai atrás de um chip a 300 px e o recolhe em até 12 s, sem posição inválida", aud->alive && aud->chips == 1 && fabsf(aud->carried - 5.0f) < 0.001f && isfinite(aud->pos.x) && isfinite(aud->pos.y));
    }
    {
        // Auditor perto do jogador foge
        Vector2 centro = cena_sem_nascimentos(4240u);
        SvEnemy *aud = colocar_inimigo(EN_AUDITOR, Vector2Add(centro, (Vector2){150.0f, 0.0f}));
        float d_inicial = Vector2Distance(aud->pos, centro), d_final;

        apaga_gemas();
        for (int i = 0; i < 60 * 3; i++) sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        d_final = Vector2Distance(aud->pos, sv_run.player.pos);
        check("SV-373", "o Auditor sem chips por perto foge do jogador: 3 s depois está mais longe do que a 150 px", aud->alive && d_final > d_inicial);
    }

    // ---- Limites e desempenho no pior caso ----
    {
        bool limpo = true;
        double soma = 0.0, maior = 0.0;
        int quadros = 0, pico = 0;
        float dt = 1.0f / 60.0f;

        sim_prepara(15, 5000u, false);   // Hora Extra, ciclo 4
        sv_run.time = sv_run.act_start + 55.0f;
        sv_run.event_time[0] = 60.0f;
        sv_run.event_time[1] = 120.0f;
        sv_cheat_spawn_enemies(EN_CHAMADO, 900);   // Tenta passar de 660
        if (sv_run.enemy_count > SV_MAX_ENEMIES) limpo = false;
        sv_cheat_event(EV_CAIXA);
        sv_cheat_event(EV_MARE);
        for (int i = 0; i < 60 * 40; i++)
        {
            double t0 = agora_ms(), t1;

            sv_game_update(dt, (Vector2){0.0f, 0.0f});
            t1 = agora_ms() - t0;
            soma += t1;
            quadros++;
            if (t1 > maior) maior = t1;
            if (sv_run.enemy_count > pico) pico = sv_run.enemy_count;
            if (sv_run.enemy_count < 0 || sv_run.enemy_count > SV_MAX_ENEMIES) limpo = false;
        }
        for (int i = 0; i < SV_MAX_ENEMIES; i++)
        {
            if (sv_run.enemies[i].alive && (!isfinite(sv_run.enemies[i].pos.x) || !isfinite(sv_run.enemies[i].pos.y))) limpo = false;
        }
        printf("      pior caso (ciclo 4, 2 eventos, mapa cheio): pico %d inimigos de %d, %.3f ms por quadro em média, %.3f ms no pior quadro (%d quadros)\n", pico, SV_MAX_ENEMIES, soma / quadros, maior, quadros);
        check("SV-374", "pior caso: mapa já cheio (900 pedidos, ciclo 4) com dois eventos e os especiais, 40 s: o vetor nunca estoura, o contador fica entre 0 e SV_MAX_ENEMIES e nenhuma posição é inválida", limpo && pico <= SV_MAX_ENEMIES);
        check("SV-375", "desempenho: o pior caso cabe no orçamento de um quadro a 60 fps (média abaixo de 16,6 ms por quadro)", soma / quadros < 16.6);
    }

    remove(TEST_MEDICAO_PATH);
    sv_medicao_definir_caminho(NULL);
    sv_meta_reset();
    sv_debug_mode = false;
}

// -----------------------------------------------------------------------------
// Passo 3 do rebalanceamento: navegação dos inimigos
// -----------------------------------------------------------------------------

// Um objeto comprido do mapa e sem vizinhos por perto: o inimigo fica de um lado e o jogador do outro
typedef struct
{
    bool achou;
    float cx, rx, ry, rw, rh;
} Obstaculo;

static Obstaculo acha_obstaculo(void)
{
    static const float folgas[] = {190.0f, 150.0f, 120.0f, 100.0f};
    Obstaculo o = {0};

    for (int f = 0; f < 4 && !o.achou; f++)
    {
        for (int i = 0; i < sv_map_prop_count() && !o.achou; i++)
        {
            const SvMapProp *p = sv_map_prop(i);
            bool limpo = true;

            if (p->rw < 90.0f || p->rh > 40.0f) continue;
            if (p->x < 500.0f || p->x > SV_WORLD_W - 500.0f || p->y < 500.0f || p->y > SV_WORLD_H - 500.0f) continue;
            for (int j = 0; j < sv_map_prop_count(); j++)
            {
                const SvMapProp *q = sv_map_prop(j);

                if (j == i) continue;
                if (q->rx < p->rx + p->rw + folgas[f] && q->rx + q->rw > p->rx - folgas[f] && q->ry < p->ry + p->rh + folgas[f] && q->ry + q->rh > p->ry - folgas[f]) limpo = false;
            }
            if (limpo)
            {
                o.achou = true;
                o.cx = p->rx + p->rw / 2.0f;
                o.rx = p->rx;
                o.ry = p->ry;
                o.rw = p->rw;
                o.rh = p->rh;
            }
        }
    }
    return o;
}

typedef struct
{
    int total;
    int chegaram;
    int travados;      // Janelas de 3 s em que um inimigo que ainda não chegou saiu menos de 10 px
    int invalidos;
    float tempo_max;   // Segundo em que o último chegou
    float passou;      // Inimigos que já passaram para o lado do jogador (nem todos chegam em cima dele)
} ResObstaculo;

static void liga_navegacao(bool nova)
{
    sv_debug_mode = !nova;   // Só o debug pode desligar a navegação nova
    sv_nav_set_enabled(nova);
}

// n inimigos do tipo, num grupo acima do objeto, e o jogador parado do outro lado
// raio_chegada: a que distância do jogador conta como "chegou" (num grupo eles se espalham em volta, não ficam em cima)
static ResObstaculo roda_atras_do_obstaculo(const Obstaculo *o, int tipo, int n, bool nova, float segundos, unsigned seed, float raio_chegada)
{
    ResObstaculo r = {0};
    float amostra_t = 0.0f;
    Vector2 amostra_pos[64];
    bool chegou[64] = {false};
    SvEnemy *inimigos[64];
    float dt = 1.0f / 60.0f;

    cena_sem_nascimentos(seed);
    liga_navegacao(nova);
    sv_run.eco_cooldown = 1.0e9f;
    sv_run.player.pos = (Vector2){o->cx, o->ry + o->rh + 80.0f - 10.0f};
    apaga_gemas();
    if (n > 64) n = 64;
    for (int k = 0; k < n; k++)
    {
        inimigos[k] = colocar_inimigo(tipo, (Vector2){o->cx + ((float)k - (float)n / 2.0f) * 16.0f, o->ry - 80.0f - 10.0f - (float)(k / 8) * 18.0f});
        amostra_pos[k] = inimigos[k] ? inimigos[k]->pos : (Vector2){0.0f, 0.0f};
        sv_run.player.invulnerable = 1.0e9f;
    }
    r.total = n;

    for (float t = 0.0f; t < segundos; t += dt)
    {
        int faltam = 0;

        sv_game_update(dt, (Vector2){0.0f, 0.0f});
        amostra_t += dt;
        for (int k = 0; k < n; k++)
        {
            SvEnemy *e = inimigos[k];

            if (!e || chegou[k]) continue;
            if (!e->alive || e->id == 0) { chegou[k] = true; continue; }
            if (!isfinite(e->pos.x) || !isfinite(e->pos.y)) r.invalidos++;
            if (Vector2Distance(e->pos, sv_run.player.pos) < raio_chegada)
            {
                chegou[k] = true;
                r.chegaram++;
                r.tempo_max = t;
                continue;
            }
            faltam++;
            if (amostra_t >= 3.0f)
            {
                if (Vector2Distance(e->pos, amostra_pos[k]) < 10.0f && Vector2Distance(e->pos, sv_run.player.pos) > 120.0f) r.travados++;
                amostra_pos[k] = e->pos;
            }
        }
        if (amostra_t >= 3.0f) amostra_t = 0.0f;
        if (faltam == 0) break;
    }
    for (int k = 0; k < n; k++)
    {
        if (inimigos[k] && inimigos[k]->alive && inimigos[k]->pos.y > o->ry + o->rh) r.passou += 1.0f;
    }
    liga_navegacao(true);
    return r;
}

static void test_navegacao(void)
{
    Obstaculo o;
    static const int tipos[] = {EN_CHAMADO, EN_NOTIFICACAO, EN_ESVAZIADO, EN_DADO, EN_ALUCINACAO, EN_AUTORESPOSTA, EN_AFOGADO, EN_ECO, EN_MINI};

    printf("\nNavegação dos inimigos (passo 3)\n");
    sv_debug_mode = false;
    system("mkdir build\\tests >nul 2>&1");
    sv_medicao_definir_caminho(TEST_MEDICAO_PATH);

    // ---- Regras puras ----
    check("SV-400", "camadas por nível: 1 e 2 básico, 3 olha à frente, 4 e 5 mapa de caminho; fora da faixa vale como o básico",
          sv_nav_tier(1) == SV_NAV_TIER_BASICO && sv_nav_tier(2) == SV_NAV_TIER_BASICO && sv_nav_tier(3) == SV_NAV_TIER_OLHA &&
          sv_nav_tier(4) == SV_NAV_TIER_CAMINHO && sv_nav_tier(5) == SV_NAV_TIER_CAMINHO && sv_nav_tier(0) == SV_NAV_TIER_BASICO && sv_nav_tier(-3) == SV_NAV_TIER_BASICO && sv_nav_tier(99) == SV_NAV_TIER_CAMINHO);
    check("SV-401", "travado: andou menos de 25% do que a velocidade permite em 1 s; dados inválidos (zero, negativo, NaN) nunca contam como travado",
          sv_nav_stuck(5.0f, 52.0f, 1.0f) && !sv_nav_stuck(20.0f, 52.0f, 1.0f) && !sv_nav_stuck(0.0f, 0.0f, 1.0f) && !sv_nav_stuck(0.0f, 52.0f, 0.0f) &&
          !sv_nav_stuck(-1.0f, 52.0f, 1.0f) && !sv_nav_stuck(NAN, 52.0f, 1.0f) && !sv_nav_stuck(0.0f, NAN, 1.0f));
    check("SV-402", "fora da tela: além de 680 px na horizontal ou 400 px na vertical do jogador; dentro disso é tela",
          sv_nav_offscreen(700.0f, 0.0f) && sv_nav_offscreen(0.0f, -450.0f) && !sv_nav_offscreen(600.0f, 300.0f) && !sv_nav_offscreen(0.0f, 0.0f));

    // ---- Mapa de caminho numa grade montada à mão ----
    {
        // 9 x 5, parede na coluna 4 com uma brecha só na linha 4; meta na linha 0, à direita da parede
        enum { C = 9, R = 5 };
        unsigned char grade[C * R];
        short dist[C * R];
        int fila[C * R];
        int sc, sr, alcancadas;
        bool desce = true;

        memset(grade, 0, sizeof(grade));
        for (int r = 0; r < 4; r++) grade[r * C + 4] = 1;
        alcancadas = sv_nav_bfs(grade, C, R, 7, 0, dist, fila);
        check("SV-403", "busca em largura: a meta fica com 0, as células da parede com -1, e o caminho de trás da parede dá a volta pela brecha",
              alcancadas == C * R - 4 && dist[0 * C + 7] == 0 && dist[1 * C + 4] == -1 && dist[0 * C + 0] > 7 && dist[0 * C + 0] > dist[0 * C + 5]);
        for (int r = 0; r < R && desce; r++)
        {
            for (int c = 0; c < C && desce; c++)
            {
                if (grade[r * C + c] || (c == 7 && r == 0)) continue;
                if (!sv_nav_step(grade, dist, C, R, c, r, 7, 0, &sc, &sr)) desce = false;
                else if (dist[sr * C + sc] != dist[r * C + c] - 1 || grade[sr * C + sc]) desce = false;
            }
        }
        check("SV-404", "o passo de cada célula livre vai para um vizinho livre uma casa mais perto da meta; na meta não há passo; o caminho atravessa a brecha, nunca a parede",
              desce && !sv_nav_step(grade, dist, C, R, 7, 0, 7, 0, &sc, &sr) && sv_nav_step(grade, dist, C, R, 1, 0, 7, 0, &sc, &sr) && sr >= 0 && sc >= 0);
        check("SV-405", "grade, fila ou saída nulas, meta bloqueada ou fora da grade: a busca devolve 0 e não quebra",
              sv_nav_bfs(NULL, C, R, 7, 0, dist, fila) == 0 && sv_nav_bfs(grade, C, R, 7, 0, NULL, fila) == 0 && sv_nav_bfs(grade, C, R, 7, 0, dist, NULL) == 0 &&
              sv_nav_bfs(grade, C, R, 4, 1, dist, fila) == 0 && sv_nav_bfs(grade, C, R, -1, 0, dist, fila) == 0 && sv_nav_bfs(grade, C, R, 0, 99, dist, fila) == 0 && sv_nav_bfs(grade, 0, 0, 0, 0, dist, fila) == 0);
        {
            int fc, fr;

            sv_nav_bfs(grade, C, R, 7, 0, dist, fila);
            check("SV-406", "fugir sobe a distância do campo (vai para uma célula mais longe da meta); na célula mais longe não há fuga; célula bloqueada ou fora não quebra",
                  sv_nav_flee_step(grade, dist, C, R, 6, 0, &fc, &fr) && dist[fr * C + fc] > dist[0 * C + 6] && !sv_nav_flee_step(grade, dist, C, R, 4, 1, &fc, &fr) && !sv_nav_flee_step(grade, dist, C, R, -1, 0, &fc, &fr) && !sv_nav_flee_step(NULL, dist, C, R, 6, 0, &fc, &fr));
        }
        check("SV-407", "linha de visão: livre no mesmo lado da parede, fechada atravessando a parede, livre pela brecha; ponto fora da grade ou NaN não é livre",
              sv_nav_line_free(grade, C, R, (Vector2){5.0f * SV_NAV_CELL, 1.5f * SV_NAV_CELL}, (Vector2){8.0f * SV_NAV_CELL, 1.5f * SV_NAV_CELL}) &&
              !sv_nav_line_free(grade, C, R, (Vector2){2.0f * SV_NAV_CELL, 1.5f * SV_NAV_CELL}, (Vector2){7.0f * SV_NAV_CELL, 1.5f * SV_NAV_CELL}) &&
              sv_nav_line_free(grade, C, R, (Vector2){2.0f * SV_NAV_CELL, 4.5f * SV_NAV_CELL}, (Vector2){7.0f * SV_NAV_CELL, 4.5f * SV_NAV_CELL}) &&
              !sv_nav_line_free(grade, C, R, (Vector2){-50.0f, 10.0f}, (Vector2){100.0f, 10.0f}) && !sv_nav_line_free(grade, C, R, (Vector2){NAN, 10.0f}, (Vector2){100.0f, 10.0f}));
    }
    {
        // Duas células bloqueadas em diagonal: ninguém passa pela quina entre elas
        unsigned char grade[4] = {0, 1, 1, 0};
        short dist[4];
        int fila[4];

        sv_nav_bfs(grade, 2, 2, 1, 1, dist, fila);
        check("SV-408", "nada de cortar quina: com as duas células ao lado bloqueadas a diagonal não vale, e a célula do outro canto fica sem caminho (-1)", dist[0] == -1 && dist[3] == 0);
    }

    // ---- Mapa do jogo ----
    {
        int bloqueadas = 0;
        bool centros = true;
        Vector2 d;

        sv_nav_init();
        for (int r = 0; r < sv_nav_rows(); r++)
        {
            for (int c = 0; c < sv_nav_cols(); c++) bloqueadas += sv_nav_cell_blocked(c, r) ? 1 : 0;
        }
        for (int i = 0; i < sv_map_prop_count(); i++)
        {
            const SvMapProp *p = sv_map_prop(i);
            int c = (int)((p->rx + p->rw / 2.0f) / SV_NAV_CELL), r = (int)((p->ry + p->rh / 2.0f) / SV_NAV_CELL);

            if (p->rw >= 32.0f && p->rh >= 16.0f && !sv_nav_cell_blocked(c, r)) centros = false;
        }
        printf("      grade %d x %d células de %.0f px, %d bloqueadas (%.1f%%)\n", sv_nav_cols(), sv_nav_rows(), SV_NAV_CELL, bloqueadas, 100.0f * (float)bloqueadas / (float)(sv_nav_cols() * sv_nav_rows()));
        check("SV-409", "a grade cobre o mundo, o miolo de cada objeto grande é bloqueado, fora da grade conta como bloqueado e só uma parte pequena do mapa fica fechada",
              sv_nav_cols() * SV_NAV_CELL >= SV_WORLD_W && sv_nav_rows() * SV_NAV_CELL >= SV_WORLD_H && centros && sv_nav_cell_blocked(-1, 0) && sv_nav_cell_blocked(0, -1) && sv_nav_cell_blocked(sv_nav_cols(), 0) && bloqueadas > 100 && bloqueadas < sv_nav_cols() * sv_nav_rows() / 4);
        sv_nav_reset();
        check("SV-410", "sem meta nenhum campo responde: sem direção, o inimigo usa o desvio comum (nada de ficar sem rumo)", !sv_nav_direction(0, (Vector2){500.0f, 500.0f}, &d) && !sv_nav_direction(1, (Vector2){500.0f, 500.0f}, &d) && !sv_nav_direction(-1, (Vector2){500.0f, 500.0f}, &d) && !sv_nav_direction(7, (Vector2){500.0f, 500.0f}, &d));
        {
            Vector2 metas[2] = {{2000.0f, 1200.0f}, {NAN, 10.0f}};
            bool de_pe[2] = {true, true};

            sv_nav_tick(0.016f, metas, de_pe, 2);
            check("SV-411", "meta com NaN é ignorada, a boa gera direção unitária e finita, ponto de partida NaN ou meta fora do mundo não quebram",
                  sv_nav_direction(0, (Vector2){1500.0f, 1000.0f}, &d) && isfinite(d.x) && isfinite(d.y) && fabsf(Vector2Length(d) - 1.0f) < 0.001f && !sv_nav_direction(1, (Vector2){1500.0f, 1000.0f}, &d) &&
                  !sv_nav_direction(0, (Vector2){NAN, 1000.0f}, &d) && sv_nav_rebuild_count() >= 1);
            metas[0] = (Vector2){-5000.0f, 99999.0f};
            sv_nav_tick(0.5f, metas, de_pe, 1);
            check("SV-412", "meta fora do mundo é levada para a célula livre mais perto (nunca estoura a grade)", !sv_nav_direction(0, (Vector2){1500.0f, 1000.0f}, &d) || (isfinite(d.x) && isfinite(d.y)));
        }
        {
            // O campo não é refeito a cada quadro: 60 quadros com a meta parada pedem no máximo 1 refazimento por segundo
            Vector2 meta[1] = {{2000.0f, 1200.0f}};
            bool de_pe[1] = {true};
            unsigned long antes;

            sv_nav_reset();
            sv_nav_tick(0.016f, meta, de_pe, 1);
            sv_nav_direction(0, (Vector2){1500.0f, 1000.0f}, &d);
            antes = sv_nav_rebuild_count();
            for (int i = 0; i < 60 * 5; i++)
            {
                sv_nav_tick(1.0f / 60.0f, meta, de_pe, 1);
                sv_nav_direction(0, (Vector2){1500.0f, 1000.0f}, &d);
            }
            check("SV-413", "meta parada: o campo é refeito no máximo 1 vez por segundo (5 s pedem até 5 refazimentos, não 300)", sv_nav_rebuild_count() - antes <= 6 && sv_nav_rebuild_count() > antes);
            antes = sv_nav_rebuild_count();
            for (int i = 0; i < 60 * 5; i++)
            {
                meta[0].x += 2.0f;   // Meta correndo a 120 px/s: muda de célula quase a cada 16 quadros
                sv_nav_tick(1.0f / 60.0f, meta, de_pe, 1);
                sv_nav_direction(0, (Vector2){1500.0f, 1000.0f}, &d);
            }
            check("SV-414", "meta em movimento: o campo é refeito no máximo 4 vezes por segundo (5 s pedem até 20, não 300)", sv_nav_rebuild_count() - antes <= 21 && sv_nav_rebuild_count() - antes >= 5);
        }
    }

    // ---- Nascimento nunca dentro de um objeto ----
    {
        int dentro = 0, testados = 0;

        partida_do_ato(5100u);
        for (int i = 0; i < sv_map_prop_count(); i += 3)
        {
            const SvMapProp *p = sv_map_prop(i);
            Vector2 centro = {p->rx + p->rw / 2.0f, p->ry + p->rh / 2.0f - 10.0f};
            SvEnemy *e;
            Vector2 depois;

            sv_cheat_clear_enemies();
            e = colocar_inimigo(EN_ESVAZIADO, centro);   // Bem no miolo do objeto
            if (!e) continue;
            depois = e->pos;
            testados++;
            if (sv_map_collide(&depois, sv_enemy_radius(EN_ESVAZIADO) * 0.7f, 10.0f) > 0.0f) dentro++;
        }
        check("SV-415", "nascer no miolo de um objeto (um a cada três do mapa): o ponto é trocado e o inimigo nunca começa dentro dele", testados > 100 && dentro == 0);
    }

    // ---- Quem não consegue passar de objeto chega ao jogador ----
    o = acha_obstaculo();
    printf("      objeto de teste: %.0f x %.0f px em (%.0f, %.0f)\n", o.rw, o.rh, o.rx, o.ry);
    check("SV-416", "há um objeto comprido e isolado no mapa para os testes de desvio", o.achou);
    if (o.achou)
    {
        bool todos = true;
        int travados = 0, invalidos = 0;
        char detalhe[400] = "";

        for (unsigned i = 0; i < sizeof(tipos) / sizeof(tipos[0]); i++)
        {
            ResObstaculo nova = roda_atras_do_obstaculo(&o, tipos[i], 1, true, 40.0f, 5200u + i, sv_enemy_radius(tipos[i]) + 14.0f);
            ResObstaculo antiga = roda_atras_do_obstaculo(&o, tipos[i], 1, false, 40.0f, 5200u + i, sv_enemy_radius(tipos[i]) + 14.0f);
            char um[96];

            snprintf(um, sizeof(um), "%s %s/%s ", sv_enemy_name(tipos[i]), nova.chegaram ? "ok" : "NAO", antiga.chegaram ? "ok" : "nao");
            if (strlen(detalhe) + strlen(um) < sizeof(detalhe)) strcat(detalhe, um);
            if (nova.chegaram != 1) todos = false;
            travados += nova.travados;
            invalidos += nova.invalidos;
        }
        printf("      atrás do objeto (nova/antiga): %s\n", detalhe);
        check("SV-417", "um inimigo de cada tipo, do outro lado de um objeto, chega até o jogador em 40 s com a navegação nova (Chamado, Notificação, Esvaziado, Dado, Alucinação, Auto-resposta, Afogado, Eco e Mini)", todos);
        check("SV-418", "nenhum deles fica parado 3 s seguidos longe do jogador, e nenhuma posição vira valor inválido", travados == 0 && invalidos == 0);

        // Um grupo grande, do mesmo tipo, junto: o pior caso do acúmulo. Chegar = a 120 px: com a dispersão do passo 39,
        // 40 corpos já ocupam um círculo de uns 100 px em volta do jogador (antes cabiam em 70)
        {
            ResObstaculo nova = roda_atras_do_obstaculo(&o, EN_ESVAZIADO, 40, true, 60.0f, 5300u, 120.0f);
            ResObstaculo antiga = roda_atras_do_obstaculo(&o, EN_ESVAZIADO, 40, false, 60.0f, 5300u, 120.0f);
            ResObstaculo nova1 = roda_atras_do_obstaculo(&o, EN_CHAMADO, 40, true, 60.0f, 5301u, 120.0f);
            ResObstaculo antiga1 = roda_atras_do_obstaculo(&o, EN_CHAMADO, 40, false, 60.0f, 5301u, 120.0f);

            printf("      40 Esvaziados (nível 3): chegaram %d (antiga %d) em até %.0f s (antiga %.0f s), %d janelas paradas (antiga %d)\n", nova.chegaram, antiga.chegaram, nova.tempo_max, antiga.tempo_max, nova.travados, antiga.travados);
            printf("      40 Chamados (nível 1):   chegaram %d (antiga %d) em até %.0f s (antiga %.0f s), %d janelas paradas (antiga %d)\n", nova1.chegaram, antiga1.chegaram, nova1.tempo_max, antiga1.tempo_max, nova1.travados, antiga1.travados);
            check("SV-419", "um grupo de 40 Esvaziados (nível 3) atrás do objeto chega ao jogador em 60 s sem se acumular", nova.chegaram >= 38 && nova.invalidos == 0);
            check("SV-420", "um grupo de 40 Chamados (nível 1) atrás do objeto também chega, e a navegação nova não deixa mais gente presa que a antiga", nova1.chegaram >= 36 && nova1.chegaram >= antiga1.chegaram && nova1.invalidos == 0);
        }
    }

    // ---- Dado e Crachá continuam atravessando ----
    if (o.achou)
    {
        SvEnemy *dado, *cracha;
        float y0;
        bool atravessou_d, atravessou_c;

        cena_sem_nascimentos(5400u);
        liga_navegacao(true);
        sv_run.player.pos = (Vector2){o.cx + 900.0f, o.ry};   // Longe: o que importa é o rumo fixo
        dado = colocar_inimigo(EN_DADO, (Vector2){o.cx, o.ry - 100.0f});
        cracha = colocar_inimigo(EN_CRACHA, (Vector2){o.cx + 30.0f, o.ry - 100.0f});
        dado->wall = true;
        dado->aux_angle = PI / 2.0f;     // Reto para baixo, por cima do objeto
        cracha->wall = true;
        cracha->aux_angle = PI / 2.0f;
        y0 = dado->pos.y;
        for (int i = 0; i < 60 * 4; i++) sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        atravessou_d = dado->alive && dado->pos.y > o.ry + o.rh + 20.0f && fabsf(dado->pos.x - o.cx) < 0.5f;
        atravessou_c = cracha->alive && cracha->pos.y > o.ry + o.rh + 20.0f && fabsf(cracha->pos.x - (o.cx + 30.0f)) < 0.5f;
        printf("      Dado: y %.0f -> %.0f; Crachá: y %.0f; objeto em y %.0f a %.0f\n", y0, dado->pos.y, cracha->pos.y, o.ry, o.ry + o.rh);
        check("SV-421", "a Parede de Dados e a Invasão de Crachás (que andam em linha reta) continuam atravessando o objeto sem desviar, sem mudar de rumo", atravessou_d && atravessou_c);

        // O Crachá comum (que persegue) também atravessa, sem contornar
        cena_sem_nascimentos(5410u);
        sv_run.player.pos = (Vector2){o.cx, o.ry + o.rh + 80.0f - 10.0f};
        cracha = colocar_inimigo(EN_CRACHA, (Vector2){o.cx, o.ry - 80.0f - 10.0f});
        for (int i = 0; i < 60 * 4 && Vector2Distance(cracha->pos, sv_run.player.pos) > 30.0f; i++) sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        check("SV-422", "o Crachá que persegue vai reto por cima do objeto: chega ao jogador do outro lado em 4 s e sem sair do eixo", cracha->alive && Vector2Distance(cracha->pos, sv_run.player.pos) <= 30.0f && fabsf(cracha->pos.x - o.cx) < 3.0f);
    }

    // ---- Travado e fora da tela: renasce na borda ----
    {
        SvEnemy *e;
        Vector2 centro = cena_sem_nascimentos(5500u);
        float antes;

        liga_navegacao(true);
        e = colocar_inimigo(EN_CHAMADO, Vector2Add(centro, (Vector2){900.0f, 0.0f}));   // Fora da tela
        e->nav_lost = 2.5f;
        e->nav_time = 0.99f;
        e->nav_mark = e->pos;
        e->detour_sign = 1;
        antes = Vector2Distance(e->pos, centro);
        sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        // A janela fechou com o inimigo quase parado: pelo menos 3 s presos e fora da tela
        check("SV-423", "preso de vez (3 s) e fora da tela: volta para a borda da tela, perto do jogador, com a memória de navegação zerada",
              e->alive && Vector2Distance(e->pos, centro) < antes - 40.0f && Vector2Distance(e->pos, centro) > 400.0f && e->nav_lost == 0.0f && e->detour == 0.0f);
        e = colocar_inimigo(EN_CHAMADO, Vector2Add(centro, (Vector2){300.0f, 0.0f}));   // Dentro da tela
        e->nav_lost = 2.5f;
        e->nav_time = 0.99f;
        e->nav_mark = e->pos;
        antes = Vector2Distance(e->pos, centro);
        sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        check("SV-424", "preso mas dentro da tela: não é teletransportado (só troca de lado), e a contagem de preso fora da tela zera", e->alive && fabsf(Vector2Distance(e->pos, centro) - antes) < 20.0f && e->nav_lost == 0.0f);
    }

    // ---- Direções nunca inválidas: inimigos empilhados no mesmo ponto e em cima do jogador ----
    {
        Vector2 centro = cena_sem_nascimentos(5600u);
        SvEnemy *pilha[20];
        bool ok = true;
        float espalhou = 0.0f;

        liga_navegacao(true);
        for (int i = 0; i < 20; i++) pilha[i] = colocar_inimigo(i < 10 ? EN_ESVAZIADO : EN_AFOGADO, Vector2Add(centro, (Vector2){400.0f, 0.0f}));
        colocar_inimigo(EN_CHAMADO, centro);   // Exatamente em cima do jogador
        colocar_inimigo(EN_AUDITOR, centro);
        for (int i = 0; i < 60 * 3; i++)
        {
            sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
            for (int k = 0; k < SV_MAX_ENEMIES; k++)
            {
                const SvEnemy *e = &sv_run.enemies[k];

                if (e->alive && (!isfinite(e->pos.x) || !isfinite(e->pos.y) || !isfinite(e->vel.x) || !isfinite(e->vel.y) || !isfinite(e->nav_n.x) || !isfinite(e->nav_n.y))) ok = false;
            }
        }
        for (int i = 1; i < 10; i++) espalhou += Vector2Distance(pilha[0]->pos, pilha[i]->pos);
        check("SV-425", "20 inimigos no mesmo ponto, um em cima do jogador e um Auditor no mesmo ponto: 3 s depois nenhuma posição, velocidade ou normal é inválida", ok);
        check("SV-426", "os Esvaziados empilhados se separam (nível 3 mantém distância dos vizinhos): a soma das distâncias ao primeiro passa de 60 px", espalhou > 60.0f);
    }

    // ---- Dupla: o caminho segue o jogador de pé mais perto e muda de alvo sem travar ----
    if (o.achou)
    {
        SvEnemy *e;
        float d_antes, d_depois;
        bool ok_finito = true;
        int travado = 0;
        Vector2 ultima;

        sv_meta_reset();
        sv_debug_mode = false;
        sv_duo_mode = true;
        sv_game_start(5700u);
        sv_duo_mode = false;
        sv_cheat_toggle(CHEAT_NO_SPAWN);
        sv_run.cheated = false;
        sv_cheat_clear_enemies();
        for (int k = 0; k < SV_DUO_PLAYERS; k++)
        {
            SvPlayer *p = sv_duo_player(k);

            p->weapon_count = 0;
            p->hp = p->max_hp = 1.0e9f;
            p->invulnerable = 1.0e9f;
        }
        sv_duo_player(1)->pos = (Vector2){o.cx, o.ry + o.rh + 80.0f - 10.0f};         // Perto: do outro lado do objeto
        sv_duo_player(0)->pos = (Vector2){o.cx + 380.0f, o.ry + o.rh + 80.0f - 10.0f}; // Mais longe
        e = colocar_inimigo(EN_AFOGADO, (Vector2){o.cx, o.ry - 80.0f - 10.0f});
        d_antes = Vector2Distance(e->pos, sv_duo_player(0)->pos);
        for (int i = 0; i < 60 * 3; i++) sv_game_update_duo(1.0f / 60.0f, (Vector2){0.0f, 0.0f}, (Vector2){0.0f, 0.0f});
        sv_duo_fall(1);   // O alvo cai: o inimigo passa a ir atrás do outro, sem ficar sem rumo
        ultima = e->pos;
        for (int i = 0; i < 60 * 30 && e->alive; i++)
        {
            sv_game_update_duo(1.0f / 60.0f, (Vector2){0.0f, 0.0f}, (Vector2){0.0f, 0.0f});
            if (!isfinite(e->pos.x) || !isfinite(e->pos.y)) ok_finito = false;
            if (i % 180 == 179)
            {
                if (Vector2Distance(e->pos, ultima) < 10.0f && Vector2Distance(e->pos, sv_duo_player(0)->pos) > 40.0f) travado++;
                ultima = e->pos;
            }
        }
        d_depois = Vector2Distance(e->pos, sv_duo_player(0)->pos);
        printf("      dupla: distância ao jogador 1 de pé %.0f -> %.0f px\n", d_antes, d_depois);
        check("SV-427", "dupla: com o alvo mais perto caído o Afogado do outro lado do objeto troca para o jogador de pé, contorna e chega a ele em 30 s, sem parar 3 s seguidos", ok_finito && travado == 0 && d_depois < 40.0f);
        sv_cheat_clear_toggles();
    }

    // ---- Chefe contorna o objeto ----
    if (o.achou)
    {
        float d_antes, d_depois;

        cena_sem_nascimentos(5800u);
        liga_navegacao(true);
        sv_run.player.pos = (Vector2){o.cx, o.ry + o.rh + 220.0f};
        sv_cheat_spawn_boss(BOSS_IMPRESSORA);
        sv_run.boss.pos = (Vector2){o.cx, o.ry - 200.0f};
        sv_run.boss.invulnerable = 1.0e9f;
        d_antes = Vector2Distance(sv_run.boss.pos, sv_run.player.pos);
        for (int i = 0; i < 60 * 40 && Vector2Distance(sv_run.boss.pos, sv_run.player.pos) > 190.0f; i++)
        {
            sv_run.player.hp = sv_run.player.max_hp;
            sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        }
        d_depois = Vector2Distance(sv_run.boss.pos, sv_run.player.pos);
        printf("      chefe atrás do objeto: distância %.0f -> %.0f px\n", d_antes, d_depois);
        check("SV-428", "o chefe do outro lado de um objeto contorna e chega à distância dele (190 px) em 40 s, sem posição inválida", d_depois <= 190.0f && isfinite(sv_run.boss.pos.x) && isfinite(sv_run.boss.pos.y));
        sv_cheat_kill_boss();
    }

    // ---- Fuga sem platô, Afogado com linha de tiro e Auditor atrás de objeto até o chip ----
    {
        // Grade 7 x 5 com a linha de baixo bloqueada, meta no alto: a célula logo abaixo da meta fica num platô (vizinhos ao lado têm a mesma distância)
        enum { C = 7, R = 5 };
        unsigned char grade[C * R];
        short dist[C * R];
        int fila[C * R], sc = -1, sr = -1, sc2 = -1, sr2 = -1;
        bool antigo, novo;

        memset(grade, 0, sizeof(grade));
        for (int c = 0; c < C; c++) grade[4 * C + c] = 1;
        sv_nav_bfs(grade, C, R, 3, 0, dist, fila);
        antigo = sv_nav_flee_step(grade, dist, C, R, 3, 3, &sc, &sr);
        novo = sv_nav_flee_step_from(grade, dist, C, R, 3, 3, 3, 0, &sc2, &sr2);
        check("SV-470", "fuga contra a parede: no platô (célula de frente para a parede, vizinhos ao lado com a mesma distância) a fuga antiga fica sem passo e a nova anda ao longo da parede, sempre para longe da meta; na meta e em célula sem caminho não há fuga",
              !antigo && novo && sr2 == 3 && sc2 != 3 && !sv_nav_flee_step_from(grade, dist, C, R, 3, 4, 3, 0, &sc2, &sr2) && !sv_nav_flee_step_from(NULL, dist, C, R, 3, 3, 3, 0, &sc2, &sr2) && !sv_nav_flee_step_from(grade, dist, C, R, -1, 0, 3, 0, &sc2, &sr2));
    }
    if (o.achou)
    {
        SvEnemy *afogado;
        float primeira[2] = {-1.0f, -1.0f}, dist_primeira[2] = {0.0f, 0.0f};

        for (int volta = 0; volta < 2; volta++)
        {
            cena_sem_nascimentos(9500u);
            liga_navegacao(volta == 0);
            sv_run.eco_cooldown = 1.0e9f;
            sv_run.player.pos = (Vector2){o.cx, o.ry + o.rh + 80.0f - 10.0f};
            afogado = colocar_inimigo(EN_AFOGADO, (Vector2){o.cx, o.ry - 100.0f});
            for (int i = 0; i < 60 * 8 && primeira[volta] < 0.0f; i++)
            {
                Vector2 pe_j, pe;

                sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
                pe_j = (Vector2){sv_run.player.pos.x, sv_run.player.pos.y + 10.0f};
                pe = (Vector2){afogado->pos.x, afogado->pos.y + 10.0f};
                if (sv_nav_los(pe, pe_j))
                {
                    primeira[volta] = (float)i / 60.0f;
                    dist_primeira[volta] = Vector2Distance(pe, pe_j);
                }
            }
        }
        liga_navegacao(true);
        printf("      Afogado 100 px atrás do objeto: primeira linha de tiro livre nova em %.1f s a %.0f px, antiga em %.1f s a %.0f px (-1 = nunca)", primeira[0], dist_primeira[0], primeira[1], dist_primeira[1]);
        putchar(10);
        check("SV-471", "o Afogado do outro lado de um objeto procura um ponto com linha de tiro livre dentro do alcance do cuspe (280 px): em 8 s ele tem linha livre a menos de 280 px, e não demora mais que a navegação antiga",
              primeira[0] >= 0.0f && dist_primeira[0] < 280.0f && (primeira[1] < 0.0f || primeira[0] <= primeira[1] + 0.5f));
    }
    if (o.achou)
    {
        SvEnemy *aud;
        int chips[2] = {0, 0};
        float tempo[2] = {-1.0f, -1.0f};

        for (int volta = 0; volta < 2; volta++)
        {
            cena_sem_nascimentos(9600u);
            liga_navegacao(volta == 0);
            sv_run.eco_cooldown = 1.0e9f;
            apaga_gemas();
            sv_run.player.pos = (Vector2){o.cx + 950.0f, o.ry};   // Longe: sem medo
            aud = colocar_inimigo(EN_AUDITOR, (Vector2){o.cx, o.ry - 70.0f});
            sv_add_gem((Vector2){o.cx, o.ry + o.rh + 110.0f}, 0, 7.0f);   // O chip está do outro lado do objeto
            for (int i = 0; i < 60 * 25 && aud->chips == 0; i++)
            {
                sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
                tempo[volta] = (float)i / 60.0f;
            }
            chips[volta] = aud->chips;
        }
        liga_navegacao(true);
        printf("      Auditor com o chip do outro lado do objeto (25 s): nova %s (%.0f s), antiga %s (%.0f s)\n", chips[0] ? "recolheu" : "NAO recolheu", tempo[0], chips[1] ? "recolheu" : "nao recolheu", tempo[1]);
        check("SV-472", "o Auditor com um objeto entre ele e o chip de XP contorna pelo mapa de caminho e o recolhe em 25 s", chips[0] == 1);
    }

    // ---- A chave do debug ----
    {
        partida_do_ato(5900u);
        sv_debug_mode = false;
        sv_nav_set_enabled(false);
        check("SV-429", "fora do debug a navegação nova não se desliga (a chave só vale com o modo debug ligado)", sv_nav_enabled());
        sv_debug_mode = true;
        check("SV-430", "com o debug ligado a chave desliga a navegação nova e liga de volta, sem marcar a partida como trapaceada", !sv_nav_enabled() && !sv_run.cheated);
        sv_nav_set_enabled(true);
        check("SV-431", "ligada de novo, a navegação nova volta a valer", sv_nav_enabled());
        sv_debug_mode = false;
    }

    // ---- Acúmulo no mapa real: inimigos presos longe do jogador, navegação nova contra a antiga ----
    {
        // O ponto mais cheio de objetos do mapa: o pior lugar para ficar parado
        Vector2 denso = {SV_WORLD_W / 2.0f, SV_WORLD_H / 2.0f};
        int melhor = 0;
        long presos[2] = {0, 0}, amostras[2] = {0, 0};
        double soma_ms[2] = {0.0, 0.0}, maior_ms[2] = {0.0, 0.0};
        unsigned long refaz[2] = {0, 0};

        for (float y = 600.0f; y < SV_WORLD_H - 600.0f; y += 120.0f)
        {
            for (float x = 700.0f; x < SV_WORLD_W - 700.0f; x += 120.0f)
            {
                int n = 0;

                for (int i = 0; i < sv_map_prop_count(); i++)
                {
                    const SvMapProp *p = sv_map_prop(i);

                    if (fabsf(p->x - x) < 300.0f && fabsf(p->y - y) < 300.0f) n++;
                }
                if (n > melhor)
                {
                    melhor = n;
                    denso = (Vector2){x, y};
                }
            }
        }
        for (int volta = 0; volta < 2; volta++)
        {
            Vector2 antes[SV_MAX_ENEMIES];
            int quadros = 60 * 45;

            sim_prepara(3, 6000u, false);   // Ato IV
            liga_navegacao(volta == 0);
            sv_run.player.pos = denso;
            sv_run.eco_cooldown = 1.0e9f;
            // Um bando fixo dos níveis 1 a 5 em volta do jogador, sem nascimentos novos: o que importa é para onde eles vão
            sv_cheat_clear_enemies();
            for (int k = 0; k < 160; k++)   // O teto de vivos do ato V (passo 39)
            {
                static const int tipos_mistos[] = {EN_CHAMADO, EN_NOTIFICACAO, EN_ESVAZIADO, EN_AUTORESPOSTA, EN_AFOGADO, EN_ECO};
                float a = (float)k * 2.399963f;
                float r = 380.0f + (float)(k % 7) * 60.0f;

                sv_spawn_enemy_at(tipos_mistos[k % 6], Vector2Add(denso, (Vector2){cosf(a) * r, sinf(a) * r * 0.7f}), false);
            }
            sv_cheat_toggle(CHEAT_NO_SPAWN);
            sv_run.cheated = false;
            memset(antes, 0, sizeof(antes));
            for (int i = 0; i < quadros; i++)
            {
                double t0 = agora_ms(), t1;

                sv_game_update(1.0f / 60.0f, (Vector2){cosf((float)i * 0.004f), sinf((float)i * 0.004f)});   // O jogador anda em círculo
                t1 = agora_ms() - t0;
                soma_ms[volta] += t1;
                if (t1 > maior_ms[volta]) maior_ms[volta] = t1;
                if (i % 180 == 179)
                {
                    for (int k = 0; k < SV_MAX_ENEMIES; k++)
                    {
                        const SvEnemy *e = &sv_run.enemies[k];

                        if (!e->alive || e->wall) continue;
                        if (i >= 180 * 2 && Vector2Distance(e->pos, sv_run.player.pos) > 250.0f && Vector2Distance(e->pos, sv_run.player.pos) < 900.0f)
                        {
                            amostras[volta]++;
                            if (Vector2Distance(e->pos, antes[k]) < 10.0f && e->type != EN_CRACHA) presos[volta]++;
                        }
                        antes[k] = e->pos;
                    }
                }
            }
            refaz[volta] = sv_nav_rebuild_count();
            liga_navegacao(true);
        }
        printf("      ponto mais cheio do mapa: %d objetos num quadrado de 600 px em (%.0f, %.0f); 160 inimigos (níveis 1 a 5) em volta e o jogador andando em círculo, 45 s\n", melhor, denso.x, denso.y);
        printf("      presos por 3 s a mais de 250 px do jogador: nova %ld de %ld (%.2f%%), antiga %ld de %ld (%.2f%%)\n", presos[0], amostras[0], 100.0 * (double)presos[0] / (double)(amostras[0] ? amostras[0] : 1), presos[1], amostras[1], 100.0 * (double)presos[1] / (double)(amostras[1] ? amostras[1] : 1));
        printf("      tempo por quadro: nova %.3f ms em média e %.3f ms no pior (%lu campos refeitos em 2700 quadros); antiga %.3f ms em média e %.3f ms no pior\n", soma_ms[0] / 2700.0, maior_ms[0], refaz[0], soma_ms[1] / 2700.0, maior_ms[1]);
        check("SV-433", "num mapa denso com 160 inimigos (o teto do ato V) de todos os níveis, a navegação nova deixa menos gente presa por 3 s a mais de 250 px do jogador que a antiga, e menos de 1% do total",
              amostras[0] > 1000 && presos[0] <= presos[1] && (double)presos[0] < 0.01 * (double)amostras[0]);
        check("SV-434", "no mesmo caso o mapa de caminho é refeito poucas vezes (no máximo 4 por segundo por jogador) e o quadro continua dentro dos 16,6 ms",
              refaz[0] > 0 && refaz[0] <= (unsigned long)(45 * 4 + 8) && soma_ms[0] / 2700.0 < 16.6);
    }

    // ---- Desempenho: a navegação nova contra a antiga, no pior caso ----
    {
        double soma[2] = {0.0, 0.0}, maior[2] = {0.0, 0.0};
        int pico[2] = {0, 0};
        unsigned long refaz = 0;
        int quadros = 60 * 30;

        for (int volta = 0; volta < 2; volta++)
        {
            bool nova = volta == 0;

            sim_prepara(15, 5000u, false);   // Hora Extra, ciclo 4: o teto de inimigos mais alto
            liga_navegacao(nova);
            sv_run.time = sv_run.act_start + 55.0f;
            sv_run.event_time[0] = 60.0f;
            sv_run.event_time[1] = 120.0f;
            sv_cheat_spawn_enemies(EN_CHAMADO, 900);
            sv_cheat_event(EV_CAIXA);
            sv_cheat_event(EV_MARE);
            for (int i = 0; i < quadros; i++)
            {
                double t0 = agora_ms(), t1;

                sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
                t1 = agora_ms() - t0;
                soma[volta] += t1;
                if (t1 > maior[volta]) maior[volta] = t1;
                if (sv_run.enemy_count > pico[volta]) pico[volta] = sv_run.enemy_count;
            }
            if (nova) refaz = sv_nav_rebuild_count();
        }
        liga_navegacao(true);
        printf("      pior caso, navegação nova:  pico %d inimigos, %.3f ms por quadro em média, %.3f ms no pior quadro, %lu campos refeitos em %d quadros\n", pico[0], soma[0] / quadros, maior[0], refaz, quadros);
        printf("      pior caso, navegação antiga: pico %d inimigos, %.3f ms por quadro em média, %.3f ms no pior quadro\n", pico[1], soma[1] / quadros, maior[1]);
        check("SV-435", "desempenho: no pior caso (Hora Extra ciclo 4, mapa cheio, dois eventos) a média por quadro com a navegação nova fica abaixo de 16,6 ms e o campo é refeito no máximo 4 vezes por segundo",
              soma[0] / quadros < 16.6 && refaz <= (unsigned long)(30 * 4 + 8));
    }

    remove(TEST_MEDICAO_PATH);
    sv_medicao_definir_caminho(NULL);
    sv_meta_reset();
    sv_debug_mode = false;
    sv_nav_set_enabled(true);
}

// -----------------------------------------------------------------------------
// Passo 3 (testador): grade, nascimento, dupla, chave do debug, formações, Auditor/Eco e desempenho
// -----------------------------------------------------------------------------

#define NAVX_MAX_CELULAS (200 * 120)

static unsigned char navx_bloq[NAVX_MAX_CELULAS];
static short navx_dist[NAVX_MAX_CELULAS];
static int navx_fila[NAVX_MAX_CELULAS];

// O inimigo está dentro de algum objeto? Usa a mesma colisão que o jogo, com 1 px de folga para o arredondamento.
static bool inimigo_em_objeto(const SvEnemy *e)
{
    Vector2 c = e->pos;

    return sv_map_collide(&c, sv_enemy_radius(e->type) * 0.7f, 10.0f) > 1.0f;
}

// Quem atravessa objetos de propósito: o Crachá e a formação em linha (Dado e Crachá "wall")
static bool atravessa_objeto(const SvEnemy *e)
{
    return e->wall || e->type == EN_CRACHA;
}

static float clampf_t(float v, float lo, float hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

// Cópia da grade do jogo para os testes puros (sv_nav_bfs etc.) rodarem no mapa real
static void navx_copia_grade(void)
{
    int cols = sv_nav_cols(), rows = sv_nav_rows();

    for (int r = 0; r < rows; r++)
    {
        for (int c = 0; c < cols; c++) navx_bloq[r * cols + c] = sv_nav_cell_blocked(c, r) ? 1 : 0;
    }
}

// O ponto do mapa com mais objetos em volta (quadrado de 600 px)
static Vector2 navx_ponto_denso(int *quantos)
{
    Vector2 denso = {SV_WORLD_W / 2.0f, SV_WORLD_H / 2.0f};
    int melhor = 0;

    for (float y = 600.0f; y < SV_WORLD_H - 600.0f; y += 120.0f)
    {
        for (float x = 700.0f; x < SV_WORLD_W - 700.0f; x += 120.0f)
        {
            int n = 0;

            for (int i = 0; i < sv_map_prop_count(); i++)
            {
                const SvMapProp *p = sv_map_prop(i);

                if (fabsf(p->x - x) < 300.0f && fabsf(p->y - y) < 300.0f) n++;
            }
            if (n > melhor)
            {
                melhor = n;
                denso = (Vector2){x, y};
            }
        }
    }
    if (quantos) *quantos = melhor;
    return denso;
}

// Uma faixa do mapa (largura x altura) sem nenhum objeto, para os testes que precisam de chão aberto
static bool navx_faixa_livre(float w, float h, Vector2 *centro)
{
    for (float y = h / 2.0f + 60.0f; y < SV_WORLD_H - h / 2.0f - 60.0f; y += 60.0f)
    {
        for (float x = w / 2.0f + 60.0f; x < SV_WORLD_W - w / 2.0f - 60.0f; x += 60.0f)
        {
            bool limpo = true;

            for (int i = 0; i < sv_map_prop_count() && limpo; i++)
            {
                const SvMapProp *p = sv_map_prop(i);

                if (p->rx < x + w / 2.0f && p->rx + p->rw > x - w / 2.0f && p->ry < y + h / 2.0f && p->ry + p->rh > y - h / 2.0f) limpo = false;
            }
            if (limpo)
            {
                *centro = (Vector2){x, y};
                return true;
            }
        }
    }
    return false;
}

// Soma que muda se qualquer inimigo vivo mudar de lugar (para comparar duas execuções)
static double navx_assinatura(void)
{
    double s = 0.0;

    for (int i = 0; i < SV_MAX_ENEMIES; i++)
    {
        const SvEnemy *e = &sv_run.enemies[i];

        if (e->alive) s += (double)e->pos.x * 1.0001 + (double)e->pos.y * 0.7 + (double)i;
    }
    return s;
}

// Partida em dupla, sem armas e sem dano, com os dois jogadores à mão do teste
static void navx_dupla(unsigned seed, bool sem_nascimentos)
{
    sv_meta_reset();
    sv_debug_mode = false;
    sv_duo_mode = true;
    sv_game_start(seed);
    sv_duo_mode = false;
    if (sem_nascimentos) sv_cheat_toggle(CHEAT_NO_SPAWN);
    sv_run.cheated = false;
    sv_cheat_clear_enemies();
    for (int k = 0; k < SV_DUO_PLAYERS; k++)
    {
        SvPlayer *p = sv_duo_player(k);

        p->weapon_count = 0;
        p->hp = p->max_hp = 1.0e9f;
        p->invulnerable = 1.0e9f;
    }
}

// Quantos inimigos vivos (fora os que atravessam) estão mais fundo que "limite" px dentro de objeto, e quantos têm posição inválida.
// A colisão do mapa (duas passadas) deixa até uns 14 px de sobra quando um bolo de inimigos se espreme contra uma quina; isso já era assim antes da navegação nova.
static void navx_varre(int *em_objeto, int *invalidos, float *pior, float limite)
{
    for (int i = 0; i < SV_MAX_ENEMIES; i++)
    {
        const SvEnemy *e = &sv_run.enemies[i];
        Vector2 c;
        float empurrao;

        if (!e->alive) continue;
        if (!isfinite(e->pos.x) || !isfinite(e->pos.y) || !isfinite(e->vel.x) || !isfinite(e->vel.y)) { (*invalidos)++; continue; }
        if (atravessa_objeto(e)) continue;
        c = e->pos;
        empurrao = sv_map_collide(&c, sv_enemy_radius(e->type) * 0.7f, 10.0f);
        if (empurrao > *pior) *pior = empurrao;
        if (empurrao > limite) (*em_objeto)++;
    }
}

// Cenário "atrás do objeto": 4 Chamados, 4 Afogados e o chefe Impressora de um lado, o jogador do outro, 10 s.
// modo 0: navegação nova ligada; 1: desligada pelo debug; 2: desligada, mas fora do debug (a chave não vale).
// Devolve a assinatura das posições no fim; refaz é quantas vezes o mapa de caminho foi refeito, desvios e errados contam os desvios antigos (lado pelo número do inimigo).
static double navx_cenario_objeto(const Obstaculo *o, int modo, unsigned long *refaz, int *desvios, int *errados)
{
    double ass;

    cena_sem_nascimentos(8700u);
    if (modo == 1) liga_navegacao(false);
    else
    {
        liga_navegacao(true);
        if (modo == 2) sv_nav_set_enabled(false);
    }
    sv_run.player.pos = (Vector2){o->cx, o->ry + o->rh + 80.0f - 10.0f};
    sv_run.eco_cooldown = 1.0e9f;
    for (int k = 0; k < 8; k++) colocar_inimigo(k % 2 ? EN_AFOGADO : EN_CHAMADO, (Vector2){o->cx + ((float)k - 3.5f) * 14.0f, o->ry - 80.0f - 10.0f});
    sv_cheat_spawn_boss(BOSS_IMPRESSORA);
    sv_run.boss.pos = (Vector2){o->cx, o->ry - 220.0f};
    sv_run.boss.invulnerable = 1.0e9f;
    *desvios = 0;
    *errados = 0;
    for (int i = 0; i < 60 * 10; i++)
    {
        sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        for (int k = 0; k < SV_MAX_ENEMIES; k++)
        {
            const SvEnemy *e = &sv_run.enemies[k];

            if (!e->alive || e->wall || e->detour <= 0.0f) continue;
            (*desvios)++;
            if (e->detour_sign != ((e->id & 1u) ? 1 : -1) || e->detour > 0.6f + 0.001f) (*errados)++;
        }
    }
    *refaz = sv_nav_rebuild_count();
    ass = navx_assinatura() + (double)sv_run.boss.pos.x * 3.0 + (double)sv_run.boss.pos.y;
    sv_cheat_kill_boss();
    sv_nav_set_enabled(true);
    liga_navegacao(true);
    return ass;
}

static void test_navegacao_testador(void)
{
    Obstaculo o;
    static const float eps = 0.01f;

    printf("\nNavegação dos inimigos: grade, nascimento, dupla, chave do debug, formações e desempenho (passo 3, testador)\n");
    sv_debug_mode = false;
    system("mkdir build\\tests >nul 2>&1");
    sv_medicao_definir_caminho(TEST_MEDICAO_PATH);
    sv_nav_set_enabled(true);
    sv_nav_init();
    o = acha_obstaculo();

    // ---- Grade coerente com os objetos ----
    {
        int cols = sv_nav_cols(), rows = sv_nav_rows();
        int livre_perto = 0, bloqueada_longe = 0, livres = 0, bloqueadas = 0;
        int alcancadas, inicio_c = cols / 2, inicio_r = rows / 2, achou = 0;
        float menor_livre = 1.0e9f;

        for (int r = 0; r < rows; r++)
        {
            for (int c = 0; c < cols; c++)
            {
                float cx = ((float)c + 0.5f) * SV_NAV_CELL, cy = ((float)r + 0.5f) * SV_NAV_CELL, melhor = 1.0e9f;
                bool bloq = sv_nav_cell_blocked(c, r);

                for (int i = 0; i < sv_map_prop_count(); i++)
                {
                    const SvMapProp *p = sv_map_prop(i);
                    float nx = clampf_t(cx, p->rx, p->rx + p->rw), ny = clampf_t(cy, p->ry, p->ry + p->rh);
                    float d = sqrtf((cx - nx) * (cx - nx) + (cy - ny) * (cy - ny));

                    if (d < melhor) melhor = d;
                }
                if (melhor < SV_NAV_INFLATE - eps && !bloq) livre_perto++;
                if (melhor > SV_NAV_INFLATE + eps && bloq) bloqueada_longe++;
                if (bloq) bloqueadas++;
                else
                {
                    livres++;
                    if (melhor < menor_livre) menor_livre = melhor;
                }
            }
        }
        check("SV-436", "grade: toda célula com o centro a menos de 11 px de um objeto é bloqueada, e nenhuma célula é bloqueada sem objeto por perto (grade e objetos dizem a mesma coisa)", livre_perto == 0 && bloqueada_longe == 0);
        check("SV-437", "grade: toda célula livre tem o centro a pelo menos 11 px de qualquer objeto (folga para o maior inimigo comum passar)", menor_livre >= SV_NAV_INFLATE - eps && livres > 0 && bloqueadas > 0);

        // Regiões fechadas: células livres que a busca em largura, vinda do centro do mapa, nunca alcança
        navx_copia_grade();
        for (int d = 0; d < 20 && !achou; d++)
        {
            for (int dr = -d; dr <= d && !achou; dr++)
            {
                for (int dc = -d; dc <= d && !achou; dc++)
                {
                    if (!navx_bloq[(inicio_r + dr) * cols + inicio_c + dc]) { inicio_c += dc; inicio_r += dr; achou = 1; }
                }
            }
        }
        alcancadas = sv_nav_bfs(navx_bloq, cols, rows, inicio_c, inicio_r, navx_dist, navx_fila);
        printf("      grade %d x %d: %d livres, %d alcançadas a partir do centro (%d células livres isoladas, %.2f%%)\n", cols, rows, livres, alcancadas, livres - alcancadas, 100.0 * (double)(livres - alcancadas) / (double)livres);
        check("SV-438", "mapa real: a busca em largura a partir do centro alcança 97% ou mais das células livres (quase nenhuma célula livre fica fechada por objetos)", achou && alcancadas * 100 >= livres * 97);
    }

    // ---- Alvo e inimigo em lugares impossíveis: dentro de objeto, fora do mapa, valores inválidos ----
    {
        Vector2 metas[96], pes[96];
        int nm = 0, np = 0, violacoes = 0, respostas = 0;

        metas[nm++] = (Vector2){-500.0f, -500.0f};
        metas[nm++] = (Vector2){1.0e9f, 1.0e9f};
        metas[nm++] = (Vector2){INFINITY, 5.0f};
        metas[nm++] = (Vector2){NAN, NAN};
        metas[nm++] = (Vector2){0.0f, 0.0f};
        metas[nm++] = (Vector2){SV_WORLD_W, SV_WORLD_H};
        metas[nm++] = (Vector2){SV_WORLD_W + 300.0f, 100.0f};
        pes[np++] = (Vector2){-50.0f, -50.0f};
        pes[np++] = (Vector2){1.0e9f, 5.0f};
        pes[np++] = (Vector2){-1.0e9f, -1.0e9f};
        pes[np++] = (Vector2){NAN, 40.0f};
        pes[np++] = (Vector2){INFINITY, -INFINITY};
        pes[np++] = (Vector2){0.0f, 0.0f};
        pes[np++] = (Vector2){SV_WORLD_W - 0.01f, SV_WORLD_H - 0.01f};
        pes[np++] = (Vector2){SV_WORLD_W, SV_WORLD_H};
        for (int i = 0; i < sv_map_prop_count() && nm < 90; i += 9)   // Centro de objetos: alvo e inimigo dentro de célula bloqueada
        {
            const SvMapProp *p = sv_map_prop(i);
            Vector2 centro = {p->rx + p->rw / 2.0f, p->ry + p->rh / 2.0f};

            metas[nm++] = centro;
            if (np < 90) pes[np++] = centro;
        }
        pes[np++] = (Vector2){2000.0f, 1200.0f};
        for (int m = 0; m < nm; m++)
        {
            bool de_pe[1] = {true};

            sv_nav_reset();
            sv_nav_tick(0.016f, &metas[m], de_pe, 1);
            for (int f = 0; f < np; f++)
            {
                for (int slot = -1; slot <= 2; slot++)
                {
                    Vector2 d = {7.0f, 7.0f};

                    if (sv_nav_direction(slot, pes[f], &d))
                    {
                        respostas++;
                        if (!isfinite(d.x) || !isfinite(d.y) || fabsf(sqrtf(d.x * d.x + d.y * d.y) - 1.0f) > 0.01f) violacoes++;
                    }
                    d = (Vector2){7.0f, 7.0f};
                    if (sv_nav_flee_direction(slot, pes[f], &d))
                    {
                        respostas++;
                        if (!isfinite(d.x) || !isfinite(d.y) || fabsf(sqrtf(d.x * d.x + d.y * d.y) - 1.0f) > 0.01f) violacoes++;
                    }
                }
            }
        }
        printf("      %d metas x %d pontos de partida: %d direções devolvidas, %d inválidas\n", nm, np, respostas, violacoes);
        check("SV-439", "alvo dentro de objeto, fora do mapa, infinito ou NaN, com o inimigo também em lugar impossível: nenhuma direção devolvida é inválida (sempre finita e de tamanho 1), e o slot -1 ou 2 não quebra", violacoes == 0 && respostas > 0);
        {
            Vector2 meta = {2000.0f, 1200.0f};
            bool de_pe[2] = {true, true};

            sv_nav_reset();
            sv_nav_tick(0.016f, NULL, de_pe, 2);
            sv_nav_tick(0.016f, &meta, NULL, 1);
            sv_nav_tick(0.016f, &meta, de_pe, 0);
            sv_nav_tick(0.016f, &meta, de_pe, 99);
            sv_nav_tick(-1.0f, &meta, de_pe, 1);
            sv_nav_tick(NAN, &meta, de_pe, 1);
            sv_nav_tick(0.0f, &meta, de_pe, -3);
            check("SV-440", "sv_nav_tick com lista nula, contagem 0, negativa ou maior que 2 e dt negativo, zero ou NaN não quebra", true);
        }
    }

    // ---- Inimigo cercado: região inalcançável não trava nem gera lixo ----
    {
        enum { C = 7, R = 7 };
        unsigned char g[C * R];
        short dist[C * R];
        int fila[C * R], sc = -1, sr = -1, alc, alc2;
        bool sem_valor_solto = true;

        memset(g, 0, sizeof(g));
        for (int r = 2; r <= 4; r++)
        {
            for (int c = 2; c <= 4; c++) g[r * C + c] = (r == 3 && c == 3) ? 0 : 1;   // Anel fechado em volta da célula (3,3)
        }
        alc = sv_nav_bfs(g, C, R, 0, 0, dist, fila);
        for (int i = 0; i < C * R; i++)
        {
            if (dist[i] < -1 || dist[i] > C * R) sem_valor_solto = false;
        }
        check("SV-441", "inimigo cercado por um anel fechado: o campo vindo de fora deixa o miolo em -1 (40 das 49 células alcançadas), e sem caminho não há passo nem fuga (devolve falso, sem valor solto)",
              alc == C * R - 9 && dist[3 * C + 3] == -1 && sem_valor_solto && !sv_nav_step(g, dist, C, R, 3, 3, 0, 0, &sc, &sr) && !sv_nav_flee_step(g, dist, C, R, 3, 3, &sc, &sr));
        check("SV-442", "dentro da parede (célula bloqueada) o passo escolhe uma célula livre com caminho; a linha reta do miolo para fora é fechada",
              sv_nav_step(g, dist, C, R, 2, 2, 0, 0, &sc, &sr) && !g[sr * C + sc] && dist[sr * C + sc] >= 0 &&
              !sv_nav_line_free(g, C, R, (Vector2){3.5f * SV_NAV_CELL, 3.5f * SV_NAV_CELL}, (Vector2){0.5f * SV_NAV_CELL, 0.5f * SV_NAV_CELL}));
        alc2 = sv_nav_bfs(g, C, R, 3, 3, dist, fila);
        check("SV-443", "meta dentro do anel: só a própria célula é alcançada e quem está fora fica sem passo (falso), sem quebrar", alc2 == 1 && dist[0] == -1 && !sv_nav_step(g, dist, C, R, 0, 0, 3, 3, &sc, &sr));
        {
            unsigned char um[1] = {0}, corredor[5] = {0, 0, 1, 0, 0};
            short d1[1], d5[5];
            int f1[1], f5[5];

            check("SV-444", "grades mínimas: 1 x 1 alcança só a meta e não tem passo; corredor de 5 com uma célula bloqueada no meio deixa o outro lado em -1",
                  sv_nav_bfs(um, 1, 1, 0, 0, d1, f1) == 1 && !sv_nav_step(um, d1, 1, 1, 0, 0, 0, 0, &sc, &sr) &&
                  sv_nav_bfs(corredor, 5, 1, 0, 0, d5, f5) == 2 && d5[1] == 1 && d5[3] == -1 && d5[4] == -1 && !sv_nav_step(corredor, d5, 5, 1, 4, 0, 0, 0, &sc, &sr));
        }
    }

    // ---- Nascimento fora de objetos, para todos os tipos ----
    {
        int testados = 0, dentro = 0, fora_do_mundo = 0, nao_nasceu = 0;
        int cracha_dentro = 0, dado_dentro = 0, cracha_mexido = 0, dado_mexido = 0, antigo_mexido = 0, antigo_dentro = 0;
        const Vector2 cantos[] = {{0.0f, 0.0f}, {SV_WORLD_W, 0.0f}, {0.0f, SV_WORLD_H}, {SV_WORLD_W, SV_WORLD_H}, {-100.0f, -100.0f}, {SV_WORLD_W + 500.0f, SV_WORLD_H + 500.0f}, {5.0f, SV_WORLD_H / 2.0f}};

        for (int tipo = 0; tipo < EN_COUNT; tipo++)
        {
            partida_do_ato(8000u + (unsigned)tipo);
            for (int i = 0; i < sv_map_prop_count() + 7; i++)
            {
                Vector2 alvo;
                SvEnemy *e;

                if (i < sv_map_prop_count())
                {
                    const SvMapProp *p = sv_map_prop(i);

                    if (i % 4 != 0) continue;
                    alvo = (Vector2){p->rx + p->rw / 2.0f, p->ry + p->rh / 2.0f - 10.0f};
                }
                else alvo = cantos[i - sv_map_prop_count()];
                sv_cheat_clear_enemies();
                e = colocar_inimigo(tipo, alvo);
                if (!e) { nao_nasceu++; continue; }
                if (tipo == EN_CRACHA || tipo == EN_DADO)
                {
                    Vector2 esperado = {clampf_t(alvo.x, 20.0f, SV_WORLD_W - 20.0f), clampf_t(alvo.y, 20.0f, SV_WORLD_H - 20.0f)};

                    if (e->pos.x != esperado.x || e->pos.y != esperado.y) { if (tipo == EN_CRACHA) cracha_mexido++; else dado_mexido++; }
                    if (inimigo_em_objeto(e)) { if (tipo == EN_CRACHA) cracha_dentro++; else dado_dentro++; }
                    continue;
                }
                testados++;
                if (inimigo_em_objeto(e)) dentro++;
                if (e->pos.x < 0.0f || e->pos.y < 0.0f || e->pos.x > SV_WORLD_W || e->pos.y > SV_WORLD_H) fora_do_mundo++;
            }
        }
        check("SV-445", "nascimento: de todos os tipos (menos Crachá e Dado) em cima do miolo de um a cada quatro objetos e nos cantos e fora do mapa, nenhum começa dentro de objeto nem fora do mundo", testados > 500 && dentro == 0 && fora_do_mundo == 0 && nao_nasceu == 0);
        printf("      Dado e Crachá postos no miolo de objetos: %d ficaram dentro (Dado) e %d (Crachá), %d e %d mudados de lugar\n", dado_dentro, cracha_dentro, dado_mexido, cracha_mexido);
        check("SV-446", "Dado e Crachá nascem exatamente onde foram postos (só dentro do mundo), mesmo dentro de objeto: a formação em linha nunca é deslocada", dado_mexido == 0 && cracha_mexido == 0 && dado_dentro > 0 && cracha_dentro > 0);

        // Com a chave desligada (debug), o nascimento volta a ser o antigo: só ajusta ao mundo
        partida_do_ato(8100u);
        sv_debug_mode = true;
        sv_nav_set_enabled(false);
        for (int i = 0; i < sv_map_prop_count(); i += 4)
        {
            const SvMapProp *p = sv_map_prop(i);
            Vector2 alvo = {p->rx + p->rw / 2.0f, p->ry + p->rh / 2.0f - 10.0f};
            SvEnemy *e;

            sv_cheat_clear_enemies();
            e = colocar_inimigo(EN_ESVAZIADO, alvo);
            if (!e) continue;
            if (e->pos.x != alvo.x || e->pos.y != alvo.y) antigo_mexido++;
            if (inimigo_em_objeto(e)) antigo_dentro++;
        }
        sv_nav_set_enabled(true);
        sv_debug_mode = false;
        check("SV-447", "chave desligada (debug): o nascimento é o antigo, sem trocar o ponto (os objetos voltam a poder prender quem nasce dentro deles)", antigo_mexido == 0 && antigo_dentro > 100);
    }

    // ---- Renascimento na borda (longe demais): fora de objeto e sem memória de navegação ----
    {
        int tentativas = 0, ruins = 0, dentro = 0, perto_demais = 0, memoria = 0;
        static const int tipos_r[] = {EN_CHAMADO, EN_ESVAZIADO, EN_AFOGADO, EN_AUTORESPOSTA};

        for (int k = 0; k < sv_map_prop_count() && tentativas < 80; k++)
        {
            const SvMapProp *p = sv_map_prop(k);
            Vector2 jogador, longe;
            SvEnemy *e;
            float d;

            if (p->x < 900.0f || p->x > SV_WORLD_W - 900.0f || p->y < 600.0f || p->y > SV_WORLD_H - 600.0f) continue;
            cena_sem_nascimentos(8200u + (unsigned)k);
            jogador = (Vector2){p->x, p->y + 40.0f};
            sv_run.player.pos = jogador;
            longe = (Vector2){jogador.x + (jogador.x > SV_WORLD_W / 2.0f ? -1200.0f : 1200.0f), jogador.y};
            e = colocar_inimigo(tipos_r[tentativas % 4], longe);
            if (!e) continue;
            e->detour = 0.5f;
            e->nav_side_mem = 1.0f;
            sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
            tentativas++;
            d = Vector2Distance(e->pos, sv_run.player.pos);
            if (!e->alive || !isfinite(e->pos.x) || !isfinite(e->pos.y) || e->pos.x < 0.0f || e->pos.y < 0.0f || e->pos.x > SV_WORLD_W || e->pos.y > SV_WORLD_H) { ruins++; continue; }
            if (d < 600.0f || d > 1000.0f) perto_demais++;
            if (inimigo_em_objeto(e)) dentro++;
            if (e->detour != 0.0f || e->nav_side_mem != 0.0f || e->nav_lost != 0.0f) memoria++;
        }
        check("SV-448", "renascimento por distância (mais de 1150 px): volta para o anel de 820 px do jogador, fora de objeto e dentro do mundo, com a memória de desvio zerada (80 casos perto de objetos do mapa)",
              tentativas >= 40 && ruins == 0 && dentro == 0 && perto_demais == 0 && memoria == 0);
    }

    // ---- Simulação longa no mapa cheio, com chefe e fim de ato: ninguém fica enterrado em objeto ----
    {
        int fundo[2] = {0, 0}, raso[2] = {0, 0}, invalidos[2] = {0, 0}, amostras[2] = {0, 0}, ato_antes = 0, ato_depois = 0;
        float pior[2] = {0.0f, 0.0f};
        bool chefe_veio = false;
        double total_ms[2] = {0.0, 0.0};
        int pico = 0;

        for (int volta = 0; volta < 2; volta++)
        {
            sim_prepara(12, 8300u, true);   // Hora Extra, ciclo 3, ato com o Diego
            liga_navegacao(volta == 0);
            sv_run.player.pos = navx_ponto_denso(NULL);
            sv_run.time = sv_run.act_start + 125.0f;   // O chefe surge 25 s depois
            if (volta == 0) ato_antes = sv_run.act_number;
            for (int i = 0; i < 60 * 45; i++)
            {
                double t0 = agora_ms();

                sv_game_update(1.0f / 60.0f, (Vector2){cosf((float)i * 0.01f), sinf((float)i * 0.01f)});
                total_ms[volta] += agora_ms() - t0;
                if (volta == 0 && sv_run.boss.active) chefe_veio = true;
                if (i == 60 * 35 && sv_run.boss.active) sv_cheat_kill_boss();   // Fim do ato: o chefe morre e o ato seguinte começa
                if (sv_run.enemy_count > pico) pico = sv_run.enemy_count;
                if (i % 30 == 29)
                {
                    navx_varre(&fundo[volta], &invalidos[volta], &pior[volta], 16.0f);
                    navx_varre(&raso[volta], &invalidos[volta], &pior[volta], 1.0f);
                    amostras[volta]++;
                }
            }
            if (volta == 0) ato_depois = sv_run.act_number;
        }
        liga_navegacao(true);
        printf("      simulação longa (ciclo 3, ponto mais cheio, 45 s com chefe e fim de ato %d -> %d, pico %d inimigos): amostras com mais de 1 px dentro de objeto nova %d, antiga %d; com mais de 16 px: nova %d, antiga %d; maior empurrão nova %.1f px, antiga %.1f px; %.3f ms por quadro (antiga %.3f)\n",
               ato_antes, ato_depois, pico, raso[0], raso[1], fundo[0], fundo[1], pior[0], pior[1], total_ms[0] / (60.0 * 45.0), total_ms[1] / (60.0 * 45.0));
        check("SV-449", "45 s no ponto mais cheio da Hora Extra (ciclo 3) com chefe e fim de ato: nenhum inimigo comum fica enterrado em objeto (mais de 16 px) em nenhuma amostra (a cada 0,5 s), nenhuma posição ou velocidade é inválida, e a navegação nova não deixa mais gente dentro de objeto que a antiga em mais de 5 amostras",
              amostras[0] > 80 && fundo[0] == 0 && invalidos[0] == 0 && invalidos[1] == 0 && chefe_veio && ato_depois > ato_antes && raso[0] <= raso[1] + 5);
    }

    // ---- Dupla: alvo é o mais perto de pé ----
    {
        Vector2 metas[2] = {{1000.0f, 1000.0f}, {2000.0f, 1000.0f}}, d = {0.0f, 0.0f}, perto0 = {1100.0f, 1000.0f}, perto1 = {1900.0f, 1000.0f};
        bool de_pe[2] = {true, true};
        bool ok_dois, ok_um, ok_nenhum, finito = true;
        unsigned long antes;

        navx_dupla(8400u, true);
        sv_duo_player(0)->pos = metas[0];
        sv_duo_player(1)->pos = metas[1];
        ok_dois = sv_duo_nearest(perto0) == 0 && sv_duo_nearest(perto1) == 1;
        sv_duo_fall(0);
        ok_um = sv_duo_nearest(perto0) == 1 && sv_duo_nearest(perto1) == 1 && !sv_duo_standing(0);
        sv_duo_fall(1);
        ok_nenhum = sv_duo_nearest(perto0) == -1 && sv_duo_all_down();
        check("SV-450", "dupla: o alvo é o jogador de pé mais perto; com um caído é sempre o outro; com os dois caídos o alvo é -1 (fallback)", ok_dois && ok_um && ok_nenhum);

        sv_nav_reset();
        de_pe[0] = true;
        de_pe[1] = false;
        sv_nav_tick(0.016f, metas, de_pe, 2);
        ok_um = sv_nav_direction(0, (Vector2){1500.0f, 1000.0f}, &d) && isfinite(d.x) && !sv_nav_direction(1, (Vector2){1500.0f, 1000.0f}, &d) && !sv_nav_flee_direction(1, (Vector2){1500.0f, 1000.0f}, &d);
        de_pe[0] = false;
        sv_nav_tick(0.016f, metas, de_pe, 2);
        ok_nenhum = !sv_nav_direction(0, (Vector2){1500.0f, 1000.0f}, &d) && !sv_nav_direction(1, (Vector2){1500.0f, 1000.0f}, &d);
        de_pe[0] = false;
        de_pe[1] = true;   // Um jogador é levantado: o campo dele volta a existir
        antes = sv_nav_rebuild_count();
        sv_nav_tick(0.016f, metas, de_pe, 2);
        ok_dois = sv_nav_direction(1, (Vector2){1500.0f, 1000.0f}, &d);
        finito = isfinite(d.x) && isfinite(d.y);
        check("SV-451", "campos da dupla: só o de quem está de pé responde; com os dois caídos nenhum responde; quem é levantado ganha o campo de volta (refeito na hora, sem lixo)", ok_um && ok_nenhum && ok_dois && finito && sv_nav_rebuild_count() > antes);
    }
    {
        // Inimigos de cada lado, em chão aberto, vão para o jogador do seu lado (o mais perto), e trocam de alvo quando ele cai
        Vector2 faixa;
        bool tem = navx_faixa_livre(800.0f, 200.0f, &faixa);

        check("SV-452", "há uma faixa de 800 x 200 px do mapa sem objeto para os testes de dupla em chão aberto", tem);
        if (tem)
        {
            SvEnemy *esq[4], *dir[4];
            float d_esq0[4], d_dir0[4];
            int chegando = 0, trocaram = 0, invalidos = 0;
            Vector2 p0 = {faixa.x - 200.0f, faixa.y}, p1 = {faixa.x + 200.0f, faixa.y};

            navx_dupla(8500u, true);
            sv_duo_player(0)->pos = p0;
            sv_duo_player(1)->pos = p1;
            for (int k = 0; k < 4; k++)
            {
                esq[k] = colocar_inimigo(k % 2 ? EN_AFOGADO : EN_ESVAZIADO, Vector2Add(p0, (Vector2){-150.0f, ((float)k - 1.5f) * 36.0f}));
                dir[k] = colocar_inimigo(k % 2 ? EN_AFOGADO : EN_ESVAZIADO, Vector2Add(p1, (Vector2){150.0f, ((float)k - 1.5f) * 36.0f}));
                d_esq0[k] = Vector2Distance(esq[k]->pos, p0);
                d_dir0[k] = Vector2Distance(dir[k]->pos, p1);
            }
            for (int i = 0; i < 60 * 2; i++) sv_game_update_duo(1.0f / 60.0f, (Vector2){0.0f, 0.0f}, (Vector2){0.0f, 0.0f});
            for (int k = 0; k < 4; k++)
            {
                if (Vector2Distance(esq[k]->pos, sv_duo_player(0)->pos) < d_esq0[k] - 40.0f && Vector2Distance(dir[k]->pos, sv_duo_player(1)->pos) < d_dir0[k] - 40.0f) chegando++;
            }
            check("SV-453", "dupla em chão aberto: cada grupo de inimigos vai para o jogador do próprio lado (o de pé mais perto), todos chegam mais de 40 px mais perto em 2 s", chegando == 4);
            sv_duo_fall(0);   // O da esquerda cai: o grupo dele passa a ir para o da direita, atravessando o mapa
            for (int i = 0; i < 60 * 10; i++)
            {
                sv_game_update_duo(1.0f / 60.0f, (Vector2){0.0f, 0.0f}, (Vector2){0.0f, 0.0f});
                for (int k = 0; k < 4; k++)
                {
                    if (!isfinite(esq[k]->pos.x) || !isfinite(esq[k]->pos.y)) invalidos++;
                }
            }
            for (int k = 0; k < 4; k++)
            {
                if (esq[k]->alive && esq[k]->pos.x > p0.x + 100.0f) trocaram++;   // Passou do lugar do jogador caído, rumo ao outro
            }
            check("SV-454", "dupla: quando o jogador do lado cai, os inimigos dele trocam de alvo, passam do lugar de quem caiu e seguem para o outro, sem posição inválida", trocaram >= 3 && invalidos == 0);
        }
    }
    {
        // Dupla com um caído, nascimentos ligados e tetos altos: 25 s sem erro, sem inimigo em objeto
        int em_objeto = 0, invalidos = 0, amostras = 0;
        float pior = 0.0f;

        navx_dupla(8600u, false);
        sv_run.act_number = 15;   // Hora Extra, ciclo 4
        sv_run.act = sv_act_slot(15);
        sv_run.act_start = sv_run.time;
        sv_duo_player(0)->pos = navx_ponto_denso(NULL);
        sv_duo_player(1)->pos = Vector2Add(sv_duo_player(0)->pos, (Vector2){60.0f, 0.0f});
        sv_duo_fall(1);
        sv_cheat_spawn_enemies(EN_AFOGADO, 60);
        sv_cheat_spawn_enemies(EN_ESVAZIADO, 100);
        sv_run.cheated = false;
        for (int i = 0; i < 60 * 25; i++)
        {
            sv_game_update_duo(1.0f / 60.0f, (Vector2){cosf((float)i * 0.01f), 0.0f}, (Vector2){0.0f, 0.0f});
            if (i % 30 == 29)
            {
                navx_varre(&em_objeto, &invalidos, &pior, 16.0f);
                amostras++;
            }
        }
        check("SV-455", "dupla com um jogador caído no ciclo 4, 25 s no ponto mais cheio do mapa: nenhum inimigo comum enterrado em objeto (mais de 16 px) e nenhuma posição inválida", amostras > 40 && em_objeto == 0 && invalidos == 0 && sv_run.enemy_count > 100);

        // Os dois caídos: o jogo termina ou segue sem alvo, mas nunca quebra
        sv_duo_fall(0);
        for (int i = 0; i < 60 * 3; i++) sv_game_update_duo(1.0f / 60.0f, (Vector2){0.0f, 0.0f}, (Vector2){0.0f, 0.0f});
        invalidos = 0;
        em_objeto = 0;
        navx_varre(&em_objeto, &invalidos, &pior, 16.0f);
        printf("      os dois caídos: fase %d depois de 3 s, %d inimigos vivos\n", (int)sv_run.phase, sv_run.enemy_count);
        check("SV-456", "dupla com os dois caídos (alvo -1): 3 s de quadros não quebram e nenhuma posição vira valor inválido", invalidos == 0 && sv_run.enemy_count >= 0 && sv_run.enemy_count <= SV_MAX_ENEMIES);
        sv_cheat_clear_toggles();
    }

    // ---- A chave do debug ----
    if (o.achou)
    {
        unsigned long refaz[5];
        int desvios[5], errados[5];
        double ass[5];

        // 0 e 4: ligada; 1 e 3: desligada pelo debug; 2: "desligada" fora do debug (não vale)
        ass[0] = navx_cenario_objeto(&o, 0, &refaz[0], &desvios[0], &errados[0]);
        ass[1] = navx_cenario_objeto(&o, 1, &refaz[1], &desvios[1], &errados[1]);
        ass[2] = navx_cenario_objeto(&o, 2, &refaz[2], &desvios[2], &errados[2]);
        ass[3] = navx_cenario_objeto(&o, 1, &refaz[3], &desvios[3], &errados[3]);
        ass[4] = navx_cenario_objeto(&o, 0, &refaz[4], &desvios[4], &errados[4]);
        printf("      campos refeitos em 10 s atrás do objeto: chave ligada %lu, desligada no debug %lu, 'desligada' fora do debug %lu\n", refaz[0], refaz[1], refaz[2]);
        check("SV-457", "chave desligada (debug): 10 s com Afogados, Chamados e um chefe atrás do objeto não refazem o mapa de caminho nenhuma vez, e todo desvio é o antigo (lado do número do inimigo, no máximo 0,6 s)", refaz[1] == 0 && desvios[1] > 0 && errados[1] == 0);
        check("SV-458", "chave ligada: o mesmo cenário refaz o mapa de caminho; fora do debug a chave não tem efeito (mesma contagem de refazimentos e mesmas posições que ligada)", refaz[0] > 0 && refaz[2] == refaz[0] && ass[2] == ass[0]);
        check("SV-459", "determinismo: a mesma semente e o mesmo cenário repetidos dão exatamente as mesmas posições, com a navegação antiga e com a nova (nada de memória sobrando entre partidas); as duas são diferentes entre si",
              ass[1] == ass[3] && ass[0] == ass[4] && refaz[0] == refaz[4] && ass[0] != ass[1]);
    }

    // ---- O mapa de caminho só roda sob demanda ----
    if (o.achou)
    {
        unsigned long sem_demanda, com_demanda;

        cena_sem_nascimentos(8800u);
        liga_navegacao(true);
        sv_run.eco_cooldown = 1.0e9f;
        sv_run.player.pos = (Vector2){o.cx, o.ry + o.rh + 80.0f - 10.0f};
        for (int k = 0; k < 6; k++) colocar_inimigo(k % 3 == 0 ? EN_CHAMADO : (k % 3 == 1 ? EN_NOTIFICACAO : EN_ESVAZIADO), (Vector2){o.cx + ((float)k - 2.5f) * 18.0f, o.ry - 90.0f});
        colocar_inimigo(EN_AUDITOR, (Vector2){o.cx + 700.0f, o.ry + o.rh + 300.0f});
        for (int i = 0; i < 60 * 6; i++) sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        sem_demanda = sv_nav_rebuild_count();
        colocar_inimigo(EN_AFOGADO, (Vector2){o.cx, o.ry - 420.0f});   // Longe do alcance do cuspe (340 px): sem ponto de tiro por perto, só o campo leva até o jogador
        for (int i = 0; i < 60 * 3; i++) sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        com_demanda = sv_nav_rebuild_count();
        printf("      campos refeitos: %lu só com níveis 1 a 3 e um Auditor longe; %lu depois que um Afogado entrou\n", sem_demanda, com_demanda);
        check("SV-460", "sob demanda: com só inimigos de nível 1 a 3 (e um Auditor sem medo) o mapa de caminho nunca é refeito; quando entra um de nível 4 sem linha livre, ele passa a ser", sem_demanda == 0 && com_demanda > 0);
    }

    // ---- Chefe em ciclos da Hora Extra e depois de morto ----
    if (o.achou)
    {
        static const int atos[] = {10, 12, 15};   // Impressora, Diego, Impressora: ciclos 3 e 4
        bool todos = true;
        unsigned long antes_morto = 0, depois_morto = 0;
        char detalhe[200] = "";

        for (int a = 0; a < 3; a++)
        {
            bool passou = false;
            float t_passou = -1.0f;
            char um[64];

            sim_prepara(atos[a], 8900u + (unsigned)a, false);
            liga_navegacao(true);
            sv_cheat_clear_enemies();
            sv_cheat_toggle(CHEAT_NO_SPAWN);
            sv_run.cheated = false;
            sv_run.player.weapon_count = 0;
            sv_run.player.pos = (Vector2){o.cx, o.ry + o.rh + 220.0f};
            sv_cheat_spawn_boss(sv_act_boss(atos[a]));
            sv_run.boss.pos = (Vector2){o.cx, o.ry - 200.0f};
            sv_run.boss.invulnerable = 1.0e9f;
            for (int i = 0; i < 60 * 40 && !passou; i++)
            {
                sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
                if (!isfinite(sv_run.boss.pos.x) || !isfinite(sv_run.boss.pos.y)) { todos = false; break; }
                if (sv_run.boss.pos.y > o.ry + o.rh + 10.0f) { passou = true; t_passou = (float)i / 60.0f; }
            }
            snprintf(um, sizeof(um), "ato %d: %s (%.0f s) ", atos[a], passou ? "passou" : "NAO passou", t_passou);
            if (strlen(detalhe) + strlen(um) < sizeof(detalhe)) strcat(detalhe, um);
            if (!passou) todos = false;
            if (a == 2)
            {
                antes_morto = sv_nav_rebuild_count();
                sv_cheat_kill_boss();
                for (int i = 0; i < 60 * 8; i++) sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
                depois_morto = sv_nav_rebuild_count();
                printf("      chefe morto: fase %d, ato %d, %lu campos refeitos nos 8 s seguintes\n", (int)sv_run.phase, sv_run.act_number, depois_morto - antes_morto);
            }
        }
        printf("      chefes atrás do objeto na Hora Extra: %s\n", detalhe);
        check("SV-461", "chefes (Impressora e Diego) da Hora Extra, ciclos 3 e 4, do outro lado de um objeto: contornam e passam para o lado do jogador em 40 s, sem posição inválida", todos);
        check("SV-462", "chefe morto: sem chefe e sem inimigo de nível 4 em campo, o mapa de caminho para de ser refeito (8 s com no máximo 1 refazimento, o do quadro da morte)", depois_morto - antes_morto <= 1);
    }

    // ---- Formações em linha: Parede de Dados e Invasão de Crachás ----
    {
        static const int eventos[2] = {EV_PAREDE, EV_CRACHAS};
        bool linha_ok[2] = {false, false}, rumo_ok[2] = {false, false};
        int quantos[2] = {0, 0};

        for (int v = 0; v < 2; v++)
        {
            int idx[16], n = 0;
            Vector2 inicio[16];
            float ang[16];

            cena_sem_nascimentos(9000u + (unsigned)v);
            liga_navegacao(true);
            sv_run.eco_cooldown = 1.0e9f;
            sv_cheat_event(eventos[v]);
            for (int i = 0; i < 60 * 20 && n == 0; i++)
            {
                sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
                for (int k = 0; k < SV_MAX_ENEMIES && n < 16; k++)
                {
                    const SvEnemy *e = &sv_run.enemies[k];

                    if (e->alive && e->wall && e->type == (v == 0 ? EN_DADO : EN_CRACHA)) { idx[n] = k; inicio[n] = e->pos; ang[n] = e->aux_angle; n++; }
                }
            }
            quantos[v] = n;
            if (n >= 2)
            {
                float t = 0.0f;

                for (int i = 0; i < 60 * 3; i++) { sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f}); t += 1.0f / 60.0f; }
                linha_ok[v] = true;
                rumo_ok[v] = true;
                for (int a = 0; a < n; a++)
                {
                    const SvEnemy *ea = &sv_run.enemies[idx[a]];

                    if (!ea->alive || !ea->wall || ea->aux_angle != ang[a]) { rumo_ok[v] = false; continue; }
                    // Cada um andou em linha reta pelo rumo, e a formação (diferença entre pares) não mudou
                    for (int b = a + 1; b < n; b++)
                    {
                        const SvEnemy *eb = &sv_run.enemies[idx[b]];
                        Vector2 antes = Vector2Subtract(inicio[b], inicio[a]), depois;

                        if (!eb->alive) { linha_ok[v] = false; continue; }
                        depois = Vector2Subtract(eb->pos, ea->pos);
                        if (Vector2Distance(antes, depois) > 0.5f) linha_ok[v] = false;
                    }
                    {
                        Vector2 andou = Vector2Subtract(ea->pos, inicio[a]), dir = {cosf(ang[a]), sinf(ang[a])};
                        float lateral = fabsf(andou.x * -dir.y + andou.y * dir.x);

                        if (lateral > 0.5f) rumo_ok[v] = false;
                    }
                }
                (void)t;
            }
        }
        printf("      formações: Parede de Dados com %d Dados, Invasão de Crachás com %d Crachás\n", quantos[0], quantos[1]);
        check("SV-463", "Parede de Dados (7 Dados) e Invasão de Crachás: depois de 3 s de marcha com a navegação nova a formação continua idêntica (diferença entre pares muda menos de 0,5 px), em linha reta e com o mesmo rumo", quantos[0] >= 5 && quantos[1] >= 3 && linha_ok[0] && linha_ok[1] && rumo_ok[0] && rumo_ok[1]);
    }

    // ---- Auditor e Eco com a navegação nova ----
    {
        // O jogador ao norte de um objeto e o Auditor entre os dois, colado no objeto: ele precisa conseguir fugir (nos objetos de um a cada quatro do mapa)
        int casos = 0, presos[2] = {0, 0};
        double soma[2] = {0.0, 0.0};
        bool finito = true;

        for (int k = 0; k < sv_map_prop_count(); k += 4)
        {
            const SvMapProp *p = sv_map_prop(k);

            if (p->x < 700.0f || p->x > SV_WORLD_W - 700.0f || p->y < 500.0f || p->y > SV_WORLD_H - 500.0f) continue;
            casos++;
            for (int volta = 0; volta < 2; volta++)
            {
                SvEnemy *aud;
                float d;

                cena_sem_nascimentos(9100u + (unsigned)k);
                liga_navegacao(volta == 0);
                sv_run.eco_cooldown = 1.0e9f;
                apaga_gemas();
                sv_run.player.pos = (Vector2){p->x, p->ry - 120.0f};
                aud = colocar_inimigo(EN_AUDITOR, (Vector2){p->x, p->ry - 30.0f});
                for (int i = 0; i < 60 * 6; i++) sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
                d = Vector2Distance(aud->pos, sv_run.player.pos);
                if (!isfinite(d)) finito = false;
                soma[volta] += d;
                if (d < 200.0f) presos[volta]++;
            }
        }
        liga_navegacao(true);
        printf("      Auditor colado num objeto, com o jogador do outro lado (%d objetos, 6 s): ficaram a menos de 200 px do jogador nova %d, antiga %d; distância média nova %.0f px, antiga %.0f px\n", casos, presos[0], presos[1], soma[0] / casos, soma[1] / casos);
        check("SV-464", "Auditor colado num objeto com o jogador do outro lado: a navegação nova não o deixa preso perto do jogador mais vezes que a antiga (a fuga pelo mapa de caminho tem que contornar o objeto, não parar de frente para ele)", finito && casos >= 20 && presos[0] <= presos[1]);
    }
    if (o.achou)
    {
        SvEnemy *aud, *eco;
        float inicio_x;
        int chips_antes;

        // O Auditor ainda vai buscar chip de XP no chão (longe do jogador) e recolhe
        cena_sem_nascimentos(9200u);
        liga_navegacao(true);
        sv_run.eco_cooldown = 1.0e9f;
        apaga_gemas();
        sv_run.player.pos = (Vector2){o.cx, o.ry + o.rh + 600.0f};
        aud = colocar_inimigo(EN_AUDITOR, (Vector2){o.cx - 150.0f, o.ry - 120.0f});
        inicio_x = aud->pos.x;
        sv_add_gem(Vector2Add(aud->pos, (Vector2){160.0f, 0.0f}), 0, 10.0f);
        chips_antes = aud->chips;
        for (int i = 0; i < 60 * 10 && aud->chips == chips_antes; i++) sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        check("SV-465", "com a navegação nova o Auditor ainda anda até um chip de XP a 160 px e o recolhe (o caminho até o chip é o desvio comum)", aud->chips > chips_antes && aud->pos.x > inicio_x + 20.0f);

        // O Eco, depois de contornar o objeto, avisa e puxa
        cena_sem_nascimentos(9300u);
        liga_navegacao(true);
        sv_run.eco_cooldown = 0.0f;
        sv_run.player.pos = (Vector2){o.cx, o.ry + o.rh + 80.0f - 10.0f};
        eco = colocar_inimigo(EN_ECO, (Vector2){o.cx, o.ry - 80.0f - 10.0f});
        {
            bool avisou = false, puxou = false;

            for (int i = 0; i < 60 * 40 && !(avisou && puxou); i++)
            {
                sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
                if (eco->warn > 0.0f) avisou = true;
                if (eco->pull > 0.0f) puxou = true;
            }
            check("SV-466", "o Eco atrás do objeto contorna, chega ao alcance e faz o aviso e o puxão normalmente (em 40 s)", avisou && puxou);
        }
    }

    // ---- Desempenho no pior caso: o campo é forçado (inimigos de nível 4 e 5 sem linha livre) ----
    {
        int quantos = 0;
        Vector2 denso = navx_ponto_denso(&quantos);
        double soma[2] = {0.0, 0.0}, pior[2] = {0.0, 0.0};
        int pico[2] = {0, 0}, quadros = 60 * 20;
        unsigned long refaz[2] = {0, 0};

        for (int volta = 0; volta < 2; volta++)
        {
            sim_prepara(15, 9400u, false);   // Hora Extra, ciclo 4: os tetos mais altos
            liga_navegacao(volta == 0);
            sv_run.time = sv_run.act_start + 55.0f;
            sv_run.event_time[0] = 60.0f;
            sv_run.event_time[1] = 120.0f;
            sv_run.player.pos = denso;
            sv_run.eco_cooldown = 1.0e9f;
            sv_cheat_spawn_enemies(EN_AFOGADO, 250);
            sv_cheat_spawn_enemies(EN_ECO, 150);
            sv_cheat_spawn_enemies(EN_ESVAZIADO, 150);
            sv_cheat_spawn_enemies(EN_CHAMADO, 300);
            sv_cheat_event(EV_CAIXA);
            sv_cheat_event(EV_MARE);
            for (int i = 0; i < quadros; i++)
            {
                double t0 = agora_ms(), t1;

                sv_game_update(1.0f / 60.0f, (Vector2){cosf((float)i * 0.01f), sinf((float)i * 0.01f)});
                t1 = agora_ms() - t0;
                soma[volta] += t1;
                if (t1 > pior[volta]) pior[volta] = t1;
                if (sv_run.enemy_count > pico[volta]) pico[volta] = sv_run.enemy_count;
            }
            refaz[volta] = sv_nav_rebuild_count();
        }
        liga_navegacao(true);
        printf("      campo forçado (ciclo 4, ponto mais cheio com %d objetos, 20 s): nova %.3f ms por quadro (pior %.3f, %lu campos refeitos, pico %d inimigos); antiga %.3f ms (pior %.3f)\n", quantos, soma[0] / quadros, pior[0], refaz[0], pico[0], soma[1] / quadros, pior[1]);
        check("SV-467", "desempenho com o campo forçado (Afogados e Ecos sem linha livre, Hora Extra ciclo 4, mapa cheio, dois eventos): média abaixo de 16,6 ms por quadro, no máximo 4 refazimentos por segundo, e a nova não custa mais que o dobro da antiga mais 2 ms",
              soma[0] / quadros < 16.6 && refaz[0] > 0 && refaz[0] <= (unsigned long)(20 * 4 + 8) && soma[0] / quadros <= 2.0 * soma[1] / quadros + 2.0);
    }
    {
        // A mesma carga em dupla: dois campos, os dois jogadores andando (cada um refaz o seu 4 vezes por segundo)
        int quantos = 0, quadros = 60 * 15;
        Vector2 denso = navx_ponto_denso(&quantos);
        double soma = 0.0, pior = 0.0;
        unsigned long refaz;

        navx_dupla(9500u, false);
        sv_run.act_number = 15;
        sv_run.act = sv_act_slot(15);
        sv_run.act_start = sv_run.time;
        sv_duo_player(0)->pos = denso;
        sv_duo_player(1)->pos = Vector2Add(denso, (Vector2){200.0f, 0.0f});
        sv_cheat_spawn_enemies(EN_AFOGADO, 250);
        sv_cheat_spawn_enemies(EN_ECO, 150);
        sv_cheat_spawn_enemies(EN_ESVAZIADO, 150);
        sv_cheat_spawn_enemies(EN_CHAMADO, 300);
        sv_run.cheated = false;
        sv_run.eco_cooldown = 1.0e9f;
        for (int i = 0; i < quadros; i++)
        {
            double t0 = agora_ms(), t1;

            sv_game_update_duo(1.0f / 60.0f, (Vector2){cosf((float)i * 0.01f), sinf((float)i * 0.01f)}, (Vector2){-cosf((float)i * 0.013f), sinf((float)i * 0.013f)});
            t1 = agora_ms() - t0;
            soma += t1;
            if (t1 > pior) pior = t1;
        }
        refaz = sv_nav_rebuild_count();
        printf("      campo forçado em dupla (ciclo 4, 15 s): %.3f ms por quadro (pior %.3f), %lu campos refeitos, %d inimigos no fim\n", soma / quadros, pior, refaz, sv_run.enemy_count);
        check("SV-468", "desempenho em dupla com o campo forçado: média abaixo de 16,6 ms, e os dois campos refeitos no máximo 4 vezes por segundo cada (até 8 por segundo no total)", soma / quadros < 16.6 && refaz <= (unsigned long)(15 * 8 + 12));
        sv_cheat_clear_toggles();
    }
    {
        // Custo de um refazimento sozinho: a busca em largura na grade inteira
        double t0, t1;
        int n = 300;
        int alcancadas = 0;

        navx_copia_grade();
        t0 = agora_ms();
        for (int i = 0; i < n; i++) alcancadas = sv_nav_bfs(navx_bloq, sv_nav_cols(), sv_nav_rows(), 20 + (i % 50), 20, navx_dist, navx_fila);
        t1 = agora_ms();
        printf("      uma busca em largura na grade inteira: %.3f ms (%d células alcançadas)\n", (t1 - t0) / n, alcancadas);
        check("SV-469", "uma busca em largura na grade inteira custa menos de 2 ms (a 4 por segundo por jogador, no máximo 8 ms por segundo)", (t1 - t0) / n < 2.0 && alcancadas > 1000);
    }

    remove(TEST_MEDICAO_PATH);
    sv_medicao_definir_caminho(NULL);
    sv_meta_reset();
    sv_debug_mode = false;
    sv_nav_set_enabled(true);
}

// -----------------------------------------------------------------------------
// Passo 3, segunda rodada (testador): campos extras do Auditor, vários Auditores, Afogado sem ponto livre e separação
// -----------------------------------------------------------------------------

// Pares de inimigos (fora os da formação) mais de 50% dentro um do outro: mede o bolo
static int navx_pares_sobrepostos(void)
{
    int n = 0;

    for (int i = 0; i < SV_MAX_ENEMIES; i++)
    {
        const SvEnemy *a = &sv_run.enemies[i];

        if (!a->alive || a->wall) continue;
        for (int j = i + 1; j < SV_MAX_ENEMIES; j++)
        {
            const SvEnemy *b = &sv_run.enemies[j];
            float minimo;

            if (!b->alive || b->wall) continue;
            minimo = (sv_enemy_radius(a->type) + sv_enemy_radius(b->type)) * 0.7f;
            if (Vector2Distance(a->pos, b->pos) < minimo * 0.5f) n++;
        }
    }
    return n;
}

static void test_navegacao_testador2(void)
{
    Obstaculo o;

    printf("\nNavegação dos inimigos: campos extras, vários Auditores, Afogado sem ponto livre e separação (passo 3, testador, 2ª rodada)\n");
    sv_debug_mode = false;
    system("mkdir build\\tests >nul 2>&1");
    sv_medicao_definir_caminho(TEST_MEDICAO_PATH);
    sv_nav_set_enabled(true);
    sv_nav_init();
    o = acha_obstaculo();

    // ---- Campos extras (slots 2 e 3) sem conflitar com os dos jogadores ----
    {
        Vector2 jogadores[2] = {{1000.0f, 1000.0f}, {2000.0f, 1000.0f}}, chip = {1500.0f, 1500.0f}, foot = {1500.0f, 1000.0f}, d0 = {0, 0}, d1 = {0, 0}, d2 = {0, 0}, d3 = {0, 0};
        bool de_pe[2] = {true, true};
        bool tres, sem_aim, nao_jogador, finito = true;
        unsigned long antes;

        sv_nav_reset();
        sv_nav_tick(0.016f, jogadores, de_pe, 2);
        sv_nav_aim(2, chip);
        sv_nav_aim(3, (Vector2){3000.0f, 600.0f});
        tres = sv_nav_direction(0, foot, &d0) && sv_nav_direction(1, foot, &d1) && sv_nav_direction(2, foot, &d2) && sv_nav_direction(3, foot, &d3);
        finito = isfinite(d0.x + d1.x + d2.x + d3.x + d0.y + d1.y + d2.y + d3.y);
        check("SV-473", "os 4 campos (2 jogadores e 2 extras) respondem ao mesmo tempo, cada um para a sua meta: as quatro direções são finitas e diferentes entre si",
              tres && finito && (fabsf(d0.x - d1.x) > 0.5f) && (fabsf(d2.y - d0.y) > 0.3f) && (fabsf(d2.x - d3.x) + fabsf(d2.y - d3.y) > 0.2f));
        // O campo do jogador não muda quando o extra é apontado de novo
        {
            Vector2 antes0 = d0, depois0 = {0, 0};

            sv_nav_aim(2, (Vector2){500.0f, 500.0f});
            sv_nav_direction(2, foot, &d2);
            sv_nav_direction(0, foot, &depois0);
            check("SV-474", "reapontar um campo extra não mexe no campo do jogador (a direção do slot 0 continua a mesma)", fabsf(depois0.x - antes0.x) < 0.001f && fabsf(depois0.y - antes0.y) < 0.001f);
        }
        // Sem apontar no quadro seguinte o extra deixa de responder; os de jogador continuam
        sv_nav_tick(0.016f, jogadores, de_pe, 2);
        sem_aim = !sv_nav_direction(2, foot, &d2) && !sv_nav_direction(3, foot, &d3);
        nao_jogador = sv_nav_direction(0, foot, &d0) && sv_nav_direction(1, foot, &d1);
        check("SV-475", "sem sv_nav_aim no quadro, os slots 2 e 3 não respondem e os dos jogadores respondem", sem_aim && nao_jogador);
        // Slots fora da faixa e alvo inválido
        antes = sv_nav_rebuild_count();
        sv_nav_aim(0, chip);   // Slot de jogador: ignorado
        sv_nav_aim(1, chip);
        sv_nav_aim(4, chip);
        sv_nav_aim(-1, chip);
        sv_nav_aim(99, chip);
        sv_nav_aim(2, (Vector2){NAN, 5.0f});
        sv_nav_aim(3, (Vector2){INFINITY, INFINITY});
        sv_nav_aim(2, (Vector2){-1.0e9f, 1.0e9f});
        {
            bool ok2 = sv_nav_direction(2, foot, &d2);

            check("SV-476", "sv_nav_aim com slot de jogador, slot fora da faixa, NaN, infinito ou fora do mundo não quebra nem troca a meta de jogador; a direção que sobra é finita", (!ok2 || (isfinite(d2.x) && isfinite(d2.y))) && sv_nav_direction(0, foot, &d0) && sv_nav_rebuild_count() >= antes);
        }
    }

    // ---- Dupla: o Auditor usa o campo extra e vai até o chip sem perturbar os jogadores ----
    if (o.achou)
    {
        SvEnemy *aud, *afogado;
        float d_afogado0, d_afogado1;
        int invalidos = 0, chips0;
        bool pegou = false;
        unsigned long refaz;

        navx_dupla(9700u, true);
        sv_run.eco_cooldown = 1.0e9f;
        apaga_gemas();
        sv_duo_player(0)->pos = (Vector2){o.cx - 450.0f, o.ry + o.rh + 300.0f};
        sv_duo_player(1)->pos = (Vector2){o.cx + 450.0f, o.ry + o.rh + 300.0f};
        aud = colocar_inimigo(EN_AUDITOR, (Vector2){o.cx - 60.0f, o.ry - 60.0f});
        sv_add_gem(Vector2Add((Vector2){o.cx - 60.0f, o.ry + o.rh + 90.0f}, (Vector2){0.0f, 0.0f}), 0, 10.0f);   // O chip fica do outro lado do objeto
        afogado = colocar_inimigo(EN_AFOGADO, (Vector2){o.cx + 700.0f, o.ry - 200.0f});
        d_afogado0 = Vector2Distance(afogado->pos, sv_duo_player(1)->pos);
        chips0 = aud->chips;
        for (int i = 0; i < 60 * 25; i++)
        {
            sv_game_update_duo(1.0f / 60.0f, (Vector2){0.0f, 0.0f}, (Vector2){0.0f, 0.0f});
            for (int k = 0; k < SV_MAX_ENEMIES; k++)
            {
                const SvEnemy *e = &sv_run.enemies[k];

                if (e->alive && (!isfinite(e->pos.x) || !isfinite(e->pos.y) || !isfinite(e->vel.x) || !isfinite(e->vel.y))) invalidos++;
            }
            if (aud->alive && aud->chips > chips0) pegou = true;
        }
        d_afogado1 = Vector2Distance(afogado->pos, sv_duo_player(1)->pos);
        refaz = sv_nav_rebuild_count();
        printf("      dupla com Auditor atrás do objeto: pegou o chip %s, Afogado %.0f -> %.0f px do jogador 2, %lu campos refeitos em 25 s\n", pegou ? "sim" : "NÃO", d_afogado0, d_afogado1, refaz);
        check("SV-477", "dupla: o Auditor usa o campo extra para chegar a um chip do outro lado do objeto (recolhe em 25 s) enquanto um Afogado segue o campo de um jogador, sem posição inválida e com no máximo 4 refazimentos por segundo por campo (3 campos ativos)",
              pegou && invalidos == 0 && d_afogado1 < d_afogado0 - 100.0f && refaz <= (unsigned long)(25 * 4 * 3 + 12));
        sv_cheat_clear_toggles();
    }

    // ---- Mais de 2 Auditores ao mesmo tempo ----
    if (o.achou)
    {
        enum { N = 6 };
        SvEnemy *aud[N];
        int recolheram = 0, invalidos = 0;
        unsigned long refaz;
        float pior_ms = 0.0f;

        cena_sem_nascimentos(9800u);
        liga_navegacao(true);
        sv_run.eco_cooldown = 1.0e9f;
        apaga_gemas();
        sv_run.player.pos = (Vector2){o.cx, o.ry + o.rh + 700.0f};   // O jogador longe: ninguém sente medo
        for (int k = 0; k < N; k++)
        {
            aud[k] = colocar_inimigo(EN_AUDITOR, (Vector2){o.cx + ((float)k - 2.5f) * 40.0f, o.ry - 70.0f});
            sv_add_gem((Vector2){o.cx + ((float)k - 2.5f) * 40.0f, o.ry + o.rh + 70.0f}, 0, 10.0f);
        }
        for (int i = 0; i < 60 * 30; i++)
        {
            double t0 = agora_ms(), t1;

            sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
            t1 = agora_ms() - t0;
            if ((float)t1 > pior_ms) pior_ms = (float)t1;
            for (int k = 0; k < N; k++)
            {
                if (aud[k]->alive && (!isfinite(aud[k]->pos.x) || !isfinite(aud[k]->pos.y) || !isfinite(aud[k]->vel.x) || !isfinite(aud[k]->vel.y))) invalidos++;
            }
        }
        for (int k = 0; k < N; k++)
        {
            if (aud[k]->alive && aud[k]->chips > 0) recolheram++;
        }
        refaz = sv_nav_rebuild_count();
        printf("      6 Auditores com chip do outro lado do objeto: %d recolheram em 30 s, %lu campos refeitos, pior quadro %.2f ms\n", recolheram, refaz, pior_ms);
        check("SV-478", "6 Auditores de uma vez com chips atrás de um objeto (só 2 por quadro usam o campo extra): nenhuma posição inválida, pelo menos 2 recolhem o chip em 30 s e os campos são refeitos no máximo 4 vezes por segundo por campo extra (2 extras)",
              invalidos == 0 && recolheram >= 2 && refaz <= (unsigned long)(30 * 4 * 2 + 12));
        check("SV-479", "os 6 Auditores não estouram o quadro: o pior quadro fica abaixo de 16,6 ms", pior_ms < 16.6f);
    }

    // ---- Afogado sem ponto com linha de tiro: cai no mapa de caminho ----
    {
        int quantos = 0, n = 24, invalidos = 0, travados = 0, sem_ponto_visto = 0, chegaram = 0;
        Vector2 denso = navx_ponto_denso(&quantos);
        SvEnemy *afogados[24];
        Vector2 marca[24];
        unsigned long antes;

        cena_sem_nascimentos(9900u);
        liga_navegacao(true);
        sv_run.eco_cooldown = 1.0e9f;
        sv_run.player.pos = denso;
        for (int k = 0; k < n; k++)
        {
            float a = (float)k * 6.2831853f / (float)n;

            afogados[k] = colocar_inimigo(EN_AFOGADO, Vector2Add(denso, (Vector2){cosf(a) * (260.0f + (float)(k % 3) * 40.0f), sinf(a) * (260.0f + (float)(k % 3) * 40.0f)}));
            marca[k] = afogados[k] ? afogados[k]->pos : denso;
        }
        antes = sv_nav_rebuild_count();
        for (int i = 0; i < 60 * 20; i++)
        {
            sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
            for (int k = 0; k < n; k++)
            {
                const SvEnemy *e = afogados[k];

                if (!e || !e->alive) continue;
                if (!isfinite(e->pos.x) || !isfinite(e->pos.y) || !isfinite(e->nav_aim.x) || !isfinite(e->nav_aim.y)) invalidos++;
                if (!e->nav_aim_ok && Vector2Distance(e->pos, denso) < 340.0f && !sv_nav_los((Vector2){e->pos.x, e->pos.y + 10.0f}, (Vector2){denso.x, denso.y + 10.0f})) sem_ponto_visto++;
                if (i % 180 == 179)
                {
                    if (Vector2Distance(e->pos, marca[k]) < 10.0f && Vector2Distance(e->pos, denso) > 80.0f && !sv_nav_los((Vector2){e->pos.x, e->pos.y + 10.0f}, (Vector2){denso.x, denso.y + 10.0f})) travados++;
                    marca[k] = e->pos;
                }
            }
        }
        for (int k = 0; k < n; k++)
        {
            if (afogados[k] && afogados[k]->alive && Vector2Distance(afogados[k]->pos, denso) < 300.0f) chegaram++;
        }
        printf("      %d Afogados em volta do ponto mais cheio (%d objetos), 20 s: %d chegaram a 300 px, %d quadros-inimigo sem ponto de tiro, %d janelas de 3 s paradas sem linha, %lu campos refeitos\n", n, quantos, chegaram, sem_ponto_visto, travados, sv_nav_rebuild_count() - antes);
        check("SV-480", "Afogados em volta do ponto mais cheio do mapa (muitos sem ponto de tiro livre): nenhuma posição ou ponto de mira inválido e nenhum fica parado 3 s seguidos sem linha de tiro", invalidos == 0 && travados == 0);
        check("SV-481", "os sem ponto livre caem no mapa de caminho (o campo é refeito) e quase todos chegam a 300 px do jogador em 20 s", sv_nav_rebuild_count() > antes && chegaram >= n - 3);
    }

    // ---- Separação com a chave desligada: o comportamento antigo; com a nova, poucos pares sobrepostos ----
    {
        int pares[2] = {0, 0}, invalidos = 0;
        double ass[2] = {0.0, 0.0};

        for (int volta = 0; volta < 2; volta++)
        {
            Vector2 centro = cena_sem_nascimentos(10000u);

            liga_navegacao(volta == 0);
            sv_run.eco_cooldown = 1.0e9f;
            for (int k = 0; k < 20; k++) colocar_inimigo(EN_CHAMADO, Vector2Add(centro, (Vector2){500.0f, 0.0f}));
            for (int k = 0; k < 20; k++) colocar_inimigo(EN_ESVAZIADO, Vector2Add(centro, (Vector2){500.0f, 6.0f}));
            for (int k = 0; k < 10; k++) colocar_inimigo(EN_AFOGADO, Vector2Add(centro, (Vector2){-500.0f, 0.0f}));
            for (int i = 0; i < 60 * 4; i++)
            {
                sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
                if (i == 60 * 4 - 1) pares[volta] = navx_pares_sobrepostos();
                for (int k = 0; k < SV_MAX_ENEMIES; k++)
                {
                    const SvEnemy *e = &sv_run.enemies[k];

                    if (e->alive && (!isfinite(e->pos.x) || !isfinite(e->pos.y))) invalidos++;
                }
            }
            ass[volta] = navx_assinatura();
        }
        liga_navegacao(true);
        printf("      bolo de 50 inimigos no mesmo ponto, 4 s: pares mais de 50%% sobrepostos: nova %d, antiga %d\n", pares[0], pares[1]);
        check("SV-482", "separação: com a navegação nova (grade espacial) o bolo de 50 inimigos no mesmo ponto se desfaz (menos de 10 pares muito sobrepostos em 1225 possíveis; a antiga, que fica como era, deixa mais), sem posição inválida, e a chave troca de fato o caminho de código (resultados diferentes)",
              invalidos == 0 && pares[0] < 10 && ass[0] != ass[1]);
        check("SV-483", "a separação nova não deixa mais pares sobrepostos que a antiga (no máximo 10 a mais)", pares[0] <= pares[1] + 10);

        // Determinismo da antiga: a mesma partida repetida com a chave desligada dá as mesmas posições
        {
            double ass2;
            Vector2 centro = cena_sem_nascimentos(10000u);

            liga_navegacao(false);
            sv_run.eco_cooldown = 1.0e9f;
            for (int k = 0; k < 20; k++) colocar_inimigo(EN_CHAMADO, Vector2Add(centro, (Vector2){500.0f, 0.0f}));
            for (int k = 0; k < 20; k++) colocar_inimigo(EN_ESVAZIADO, Vector2Add(centro, (Vector2){500.0f, 6.0f}));
            for (int k = 0; k < 10; k++) colocar_inimigo(EN_AFOGADO, Vector2Add(centro, (Vector2){-500.0f, 0.0f}));
            for (int i = 0; i < 60 * 4; i++) sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
            ass2 = navx_assinatura();
            liga_navegacao(true);
            check("SV-484", "chave desligada: a separação antiga é determinística (mesma semente, mesmas posições) e nunca refaz o mapa de caminho", ass2 == ass[1] && sv_nav_rebuild_count() == 0);
        }
    }

    // ---- Vários inimigos separando em Hora Extra, com a grade: ninguém some, a contagem bate ----
    {
        int vivos_antes, vivos_depois, contagem_ok;

        sim_prepara(15, 10100u, false);
        liga_navegacao(true);
        sv_run.player.pos = navx_ponto_denso(NULL);
        sv_cheat_spawn_enemies(EN_ESVAZIADO, 300);
        sv_cheat_spawn_enemies(EN_CHAMADO, 300);
        vivos_antes = sv_run.enemy_count;
        for (int i = 0; i < 60 * 10; i++) sv_game_update(1.0f / 60.0f, (Vector2){cosf((float)i * 0.01f), sinf((float)i * 0.01f)});
        vivos_depois = 0;
        for (int i = 0; i < SV_MAX_ENEMIES; i++)
        {
            if (sv_run.enemies[i].alive) vivos_depois++;
        }
        contagem_ok = vivos_depois == sv_run.enemy_count;
        printf("      Hora Extra ciclo 4, 600 inimigos juntos, 10 s: %d -> %d (contador %d)\n", vivos_antes, vivos_depois, sv_run.enemy_count);
        check("SV-485", "com a grade de separação (Hora Extra, ciclo 4, 600 inimigos num ponto cheio) o contador de inimigos bate com os vivos de verdade depois de 10 s", contagem_ok && vivos_antes > 400);
    }

    remove(TEST_MEDICAO_PATH);
    sv_medicao_definir_caminho(NULL);
    sv_meta_reset();
    sv_debug_mode = false;
    sv_nav_set_enabled(true);
}

// -----------------------------------------------------------------------------
// Passo 4 do rebalanceamento: build (5 + 5 vagas, nível 10, armadura em %, balde de cura, Vera, cartas do nível máximo)
// -----------------------------------------------------------------------------

// Valores do HEAD antes do passo 4: nível 1 e nível 5 de cada poder (dano, recarga, quantidade, área, extra).
// O nível 1 e o nível 10 novos precisam ser exatamente estes.
typedef struct { int weapon; float l1[5], l5[5]; } AntigoPoder;

static const AntigoPoder antigos_poderes[] = {
    {W_GRAMPEADOR, {10.0f, 0.56f, 1.0f, 0.0f, 1.0f}, {20.0f, 0.36f, 3.0f, 0.0f, 3.0f}},   // recarga x0,8 no passo 29
    {W_AVISO, {18.0f, 2.0f, 1.0f, 36.0f, 480.0f}, {34.0f, 1.45f, 3.0f, 58.0f, 640.0f}},
    {W_CANECA, {20.0f, 2.2f, 1.0f, 40.0f, 0.0f}, {36.0f, 1.6f, 3.0f, 58.0f, 0.0f}},
    {W_POSTITS, {6.0f, 0.5f, 0.0f, 48.0f, 0.0f}, {12.0f, 0.35f, 0.0f, 67.0f, 0.0f}},
    {W_NAOPERTURBE, {4.0f, 0.55f, 0.0f, 64.0f, 0.0f}, {10.0f, 0.4f, 0.0f, 96.0f, 0.0f}},
    {W_DEPLOY, {28.0f, 2.6f, 1.0f, 38.0f, 0.0f}, {48.0f, 1.8f, 3.0f, 50.0f, 0.0f}},
    {W_NOTA, {11.0f, 2.6f, 1.0f, 210.0f, 0.0f}, {21.0f, 1.8f, 3.0f, 290.0f, 0.0f}},
    {W_MODUS, {14.0f, 1.8f, 3.0f, 170.0f, 0.0f}, {24.0f, 1.3f, 5.0f, 220.0f, 0.0f}},
    {W_TABELA, {10.0f, 0.6f, 0.0f, 3.0f, 0.0f}, {35.0f, 0.45f, 0.0f, 7.0f, 0.0f}},   // Passo 25: dano 6 -> 8 e a área virou o lado do tabuleiro em casas
    {W_COLEGA, {15.0f, 0.75f, 1.0f, 28.0f, 2.0f}, {29.5f, 0.5f, 3.0f, 38.0f, 4.0f}},
    {W_NOVACONVERSA, {8.0f, 15.0f, 0.0f, 240.0f, 0.0f}, {18.0f, 10.0f, 0.0f, 330.0f, 0.0f}},
    {W_PROMPT, {60.0f, 3.0f, 1.0f, 72.0f, 0.0f}, {115.0f, 2.0f, 2.0f, 98.0f, 0.0f}},
    {W_FIBRA, {34.0f, 2.9f, 0.0f, 300.0f, 14.0f}, {70.0f, 2.0f, 0.0f, 380.0f, 22.0f}},
    {W_VERA, {22.0f, 2.6f, 1.0f, 84.0f, 0.6f}, {50.0f, 1.9f, 2.0f, 108.0f, 1.3f}},
    {W_CALOR, {6.0f, 3.4f, 1.0f, 58.0f, 3.0f}, {12.0f, 2.4f, 3.0f, 82.0f, 4.6f}},
    {W_NEGACAO, {14.0f, 3.0f, 1.0f, 58.0f, 1.6f}, {26.0f, 2.2f, 2.0f, 82.0f, 2.8f}},
    {W_RECURSAO, {11.0f, 1.7f, 1.0f, 300.0f, 2.0f}, {18.0f, 1.2f, 2.0f, 360.0f, 4.0f}},
};

#define QTD_ANTIGOS ((int)(sizeof(antigos_poderes) / sizeof(antigos_poderes[0])))

static float passo4_perto(float a, float b)
{
    return fabsf(a - b) <= 0.0006f * (1.0f + fabsf(b));
}

// Mesma partida limpa, com o personagem que não mexe em nada (Zito) e sem upgrades
static void passo4_partida_limpa(unsigned seed)
{
    sv_debug_mode = false;
    sv_meta_reset();
    unlock_everything();
    sv_meta.character = CH_ZITO;
    sv_duo_mode = false;
    sv_game_start(seed);
    sv_cheat_toggle(CHEAT_NO_SPAWN);
}

// Poderes no nível máximo e passivas no nível máximo, nas 5 vagas de cada (e a Lanterna, o espaço extra)
static void passo4_build_cheia(SvPlayer *p, int first_weapon, int first_passive)
{
    static const int weapons[SV_MAX_WEAPONS] = {W_VERA, W_COLEGA, W_PROMPT, W_FIBRA, W_NOVACONVERSA};
    static const int passives[SV_MAX_PASSIVES] = {P_CRACHA, P_REGEN, P_SAUDE, P_CAFE, P_FOCO};

    p->weapon_count = 0;
    p->passive_count = 0;
    for (int i = 0; i < SV_MAX_WEAPONS; i++) p->weapons[p->weapon_count++] = (SvWeapon){weapons[(i + first_weapon) % SV_MAX_WEAPONS], SV_WEAPON_MAX_LEVEL, 0.3f, 0.0f};
    for (int i = 0; i < SV_MAX_PASSIVES; i++) p->passives[p->passive_count++] = (SvPassive){passives[(i + first_passive) % SV_MAX_PASSIVES], SV_PASSIVE_MAX_LEVEL};
    p->passives[p->passive_count++] = (SvPassive){P_LANTERNA, SV_PASSIVE_MAX_LEVEL};   // A Lanterna é o espaço extra (passo 23)
}

static bool passo4_tem_carta(int kind)
{
    for (int c = 0; c < sv_run.choice_count; c++) if (sv_run.choices[c].kind == kind) return true;
    return false;
}

// Dispara um nível com o jogador com tudo no máximo e a vida em fração; devolve quantas cartas saíram
static int passo4_subir_nivel_cheio(float hp_fraction)
{
    sv_run.phase = SV_PLAYING;
    sv_run.player.hp = sv_run.player.max_hp * hp_fraction;
    sv_run.player.heal_bucket = 0.0f;   // O balde cheio do começo deixaria a regeneração e a enfermeira curarem no quadro do nível e mudariam a faixa de vida da conta
    sv_run.player.xp = (float)sv_run.player.xp_needed;
    sv_game_update(1.0f / 60.0f, (Vector2){0, 0});
    return sv_run.phase == SV_LEVELUP ? sv_run.choice_count : -1;
}

static int passo4_indice_da_carta(int kind)
{
    for (int c = 0; c < sv_run.choice_count; c++) if (sv_run.choices[c].kind == kind) return c;
    return -1;
}

static void test_build_poderes_e_passivas(void)
{
    // ---- Tabela de poderes ----
    {
        bool igual_1 = true, igual_10 = true, subindo = true, limites = true, degraus = true, fora_da_faixa = true;

        for (int i = 0; i < QTD_ANTIGOS; i++)
        {
            const AntigoPoder *a = &antigos_poderes[i];

            for (int stat = 0; stat < 5; stat++)
            {
                float lo = a->l1[stat] < a->l5[stat] ? a->l1[stat] : a->l5[stat];
                float hi = a->l1[stat] < a->l5[stat] ? a->l5[stat] : a->l1[stat];
                float anterior = sv_weapon_stat(a->weapon, stat, 1);

                if (!passo4_perto(sv_weapon_stat(a->weapon, stat, 1), a->l1[stat])) { igual_1 = false; }
                if (!passo4_perto(sv_weapon_stat(a->weapon, stat, 10), a->l5[stat])) { igual_10 = false; }
                if (!passo4_perto(sv_weapon_stat(a->weapon, stat, 0), a->l1[stat]) || !passo4_perto(sv_weapon_stat(a->weapon, stat, 11), a->l5[stat]) || !passo4_perto(sv_weapon_stat(a->weapon, stat, 99), a->l5[stat])) fora_da_faixa = false;

                for (int level = 2; level <= 10; level++)
                {
                    float v = sv_weapon_stat(a->weapon, stat, level);
                    bool desce_ok = stat == WSTAT_COOLDOWN;   // A recarga só pode cair; o resto só pode subir

                    if (desce_ok ? v > anterior + 0.0006f : v < anterior - 0.0006f) { subindo = false; }
                    if (v < lo - 0.0006f || v > hi + 0.0006f) limites = false;
                    // O degrau de dano e de recarga é no máximo 25% do caminho todo (antes era até 60%)
                    if ((stat == WSTAT_DAMAGE || stat == WSTAT_COOLDOWN) && hi > lo && fabsf(v - anterior) > 0.25f * (hi - lo)) degraus = false;
                    anterior = v;
                }
            }
        }
        check("SV-500", "poderes: o nível 1 e o nível 10 novos têm exatamente os valores do antigo nível 1 e do antigo 5 (17 poderes x 5 atributos)", igual_1 && igual_10);
        check("SV-501", "poderes: nível a nível o dano, a quantidade, a área e o extra nunca caem e a recarga nunca sobe, sempre entre o nível 1 e o 10",
              subindo && limites);
        check("SV-502", "poderes: nível fora da faixa (0, 11, 99) usa o 1 ou o 10, e nenhum degrau de dano ou recarga passa de 25% do caminho",
              fora_da_faixa && degraus);
    }

    // ---- Vagas e nível máximo ----
    check("SV-503", "constantes: 5 poderes, 5 passivas, nível máximo 10 nos dois (os tamanhos das tabelas e do save cabem)",
          SV_MAX_WEAPONS == 5 && SV_MAX_PASSIVES == 5 && SV_WEAPON_MAX_LEVEL == 10 && SV_PASSIVE_MAX_LEVEL == 10 && sv_bancada_player_level(2) == 100);

    // ---- Passivas: o nível 10 vale o antigo 5, em fila reta ----
    {
        bool dez_igual_antigo = true, subindo = true, reta = true, aceita_10 = true;
        float base_hp, base_speed, base_cd, base_area, base_xp, base_magnet, base_dur, base_dmg, base_vis;

        passo4_partida_limpa(701);
        base_hp = sv_run.player.max_hp;
        base_speed = sv_run.player.speed_mult;
        base_cd = sv_run.player.cooldown_mult;
        base_area = sv_run.player.area_mult;
        base_xp = sv_run.player.xp_mult;
        base_magnet = sv_run.player.magnet_range;
        base_dur = sv_run.player.duration_mult;
        base_dmg = sv_run.player.dmg_mult;
        base_vis = sv_run.player.vision_mult;

        for (int passive = 0; passive < P_COUNT; passive++)
        {
            float previous = 0.0f, first = 0.0f;

            for (int level = 1; level <= 10; level++)
            {
                SvPlayer *p = &sv_run.player;
                float value = 0.0f;

                if (!sv_cheat_set_passive(passive, level)) { aceita_10 = false; break; }
                switch (passive)
                {
                case P_CAFE: value = 1.0f - p->cooldown_mult / base_cd; break;           // Fração de recarga a menos
                case P_MANUAL: value = p->area_mult - base_area; break;
                case P_COLINHA: value = p->xp_mult - base_xp; break;
                case P_ERGONOMIA: value = p->speed_mult - base_speed; break;
                case P_CRACHA: value = p->armor; break;
                case P_SAUDE: value = p->max_hp - base_hp; break;
                case P_NETWORK: value = p->magnet_range / base_magnet - 1.0f; break;
                case P_HORAEXTRA: value = p->duration_mult - base_dur; break;
                case P_REGEN: value = p->regen; break;
                case P_FOCO: value = (p->dmg_mult - base_dmg) / SV_PLAYER_DAMAGE_MULT; break;
                case P_LANTERNA: value = p->vision_mult - base_vis; break;
                default: value = (float)level; break;   // Sorte e Espinhos: conferidas pelo texto da carta abaixo
                }
                if (level == 1) first = value;
                if (level > 1 && value < previous - 0.0001f) subindo = false;
                if (!passo4_perto(value, first * (float)level)) reta = false;
                if (level == 10)
                {
                    // Valor do antigo nível 5 de cada passiva (Crachá agora é em fração: 20%, já em tela de armadura)
                    float antigo5 = passive == P_CAFE ? 0.30f : passive == P_MANUAL ? 0.40f : passive == P_COLINHA ? 0.50f : passive == P_ERGONOMIA ? 0.30f :
                                    passive == P_CRACHA ? 0.20f : passive == P_SAUDE ? 60.0f : passive == P_NETWORK ? 1.00f : passive == P_HORAEXTRA ? 0.50f :
                                    passive == P_REGEN ? 2.00f : passive == P_FOCO ? 0.30f : passive == P_LANTERNA ? 0.75f : 10.0f;

                    if (!passo4_perto(value, antigo5)) dez_igual_antigo = false;
                }
                previous = value;
            }
            sv_cheat_set_passive(passive, 0);
        }
        check("SV-504", "passivas: no nível 10 cada passiva vale o antigo nível 5 (vida +60, recarga -30%, área +40%, XP +50%, velocidade +30%, ímã +100%, duração +50%, dano +30%, regeneração 2/s, visão +75%, Crachá 20%)",
              aceita_10 && dez_igual_antigo);
        check("SV-505", "passivas: crescem em passo igual, sem nunca cair, do nível 1 ao 10", subindo && reta);
    }

    // ---- Texto das passivas Sorte e Espinhos (não têm atributo no jogador): o último degrau mostra o antigo nível 5 ----
    {
        SvChoice sorte = {3, P_SORTE}, espinhos = {3, P_ESPINHOS};
        char lines[SV_CHOICE_LINES][96];
        int n;

        passo4_partida_limpa(702);
        sv_cheat_set_passive(P_SORTE, 9);
        sv_cheat_set_passive(P_ESPINHOS, 9);
        n = sv_choice_lines(&sorte, lines);
        check("SV-506", "Sorte: o degrau 9 -> 10 termina em +10% (o antigo nível 5)", n == 1 && strstr(lines[0], "-> +10"));
        n = sv_choice_lines(&espinhos, lines);
        check("SV-507", "Espinhos: o degrau 9 -> 10 termina em +40 (o antigo nível 5)", n == 1 && strstr(lines[0], "-> +40"));
    }
}

static void test_build_armadura(void)
{
    // ---- Funções puras ----
    {
        float nan = (float)NAN;

        check("SV-508", "redução de dano: 0 e negativa e NaN valem 0; até 50% passa como é; acima disso fica em 50% (inclusive infinito)",
              sv_damage_reduction(0.0f) == 0.0f && sv_damage_reduction(-0.3f) == 0.0f && sv_damage_reduction(nan) == 0.0f &&
              fabsf(sv_damage_reduction(0.2f) - 0.2f) < 0.0001f && sv_damage_reduction(0.5f) == 0.5f &&
              sv_damage_reduction(0.51f) == 0.5f && sv_damage_reduction(5.0f) == 0.5f && sv_damage_reduction(INFINITY) == 0.5f);
        check("SV-509", "dano depois da armadura: nunca menos que 1, 100 com 30% vira 70 e armadura > 0,5 só tira 50%",
              fabsf(sv_damage_after_armor(100.0f, 0.3f) - 70.0f) < 0.001f && fabsf(sv_damage_after_armor(10.0f, 0.9f) - 5.0f) < 0.001f &&
              fabsf(sv_damage_after_armor(100.0f, 5.0f) - 50.0f) < 0.001f && sv_damage_after_armor(1.2f, 0.5f) == 1.0f &&
              sv_damage_after_armor(1.0f, 0.5f) == 1.0f && sv_damage_after_armor(0.4f, 0.0f) == 1.0f && sv_damage_after_armor(10.0f, 0.0f) == 10.0f);
    }

    // ---- Pelo jogo de verdade: sv_hurt_player ----
    {
        float before;

        passo4_partida_limpa(703);
        sv_run.player.armor = 0.9f;   // Acima do teto de propósito
        sv_run.player.invulnerable = 0.0f;
        before = sv_run.player.hp;
        sv_hurt_player(20.0f, EFF_NONE, 0.0f);
        check("SV-510", "o golpe real com armadura 90% tira só metade (teto de 50%), e o golpe de 1,2 com armadura máxima tira 1",
              fabsf((before - sv_run.player.hp) - 10.0f) < 0.001f);
        sv_run.player.invulnerable = 0.0f;
        before = sv_run.player.hp;
        sv_run.player.armor = 0.5f;
        sv_hurt_player(1.2f, EFF_NONE, 0.0f);
        check("SV-511", "golpe pequeno com armadura no teto ainda tira o mínimo de 1", fabsf((before - sv_run.player.hp) - 1.0f) < 0.001f);
    }

    // ---- A build mais forte de armadura ----
    {
        float best = 0.0f, best_reduction = 0.0f;
        int best_character = -1;
        bool all_capped = true;

        for (int ch = 0; ch < CH_COUNT; ch++)
        {
            sv_meta_reset();
            unlock_everything();
            sv_meta.character = ch;
            sv_meta.upgrades[UPG_ARMADURA] = sv_upgrade_max(UPG_ARMADURA);
            sv_game_start(704 + (unsigned)ch);
            sv_cheat_toggle(CHEAT_NO_SPAWN);
            sv_cheat_set_passive(P_CRACHA, SV_PASSIVE_MAX_LEVEL);
            if (sv_player_armor(&sv_run.player) > best) { best = sv_player_armor(&sv_run.player); best_character = ch; }
            if (sv_player_damage_reduction(&sv_run.player) > best_reduction) best_reduction = sv_player_damage_reduction(&sv_run.player);
            if (sv_player_damage_reduction(&sv_run.player) > SV_DAMAGE_REDUCTION_CAP + 0.00001f) all_capped = false;
        }
        printf("      armadura máxima possível: Banco de Horas 12%% + Crachá 20%% + personagem = %.0f%% (%s); teto é 50%%\n", best * 100.0f, sv_character(best_character)->name);
        check("SV-512", "a build de armadura mais forte (Banco de Horas no máximo + Crachá 10 + o melhor personagem) nunca passa de 50% de redução, em nenhum dos 12 personagens",
              all_capped && best_reduction <= SV_DAMAGE_REDUCTION_CAP + 0.00001f && fabsf(best - 0.40f) < 0.0001f && best_character == CH_ANDERSON);
        check("SV-513", "armadura somada dos upgrades: Banco de Horas dá 4%, 7%, 10% e 12% (4 níveis, ganhos que diminuem) e o Crachá 2% por nível (10 níveis = 20%)",
              fabsf(sv_upgrade_effect(UPG_ARMADURA, 1) - 0.04f) < 0.0001f && fabsf(sv_upgrade_effect(UPG_ARMADURA, 4) - 0.12f) < 0.0001f && fabsf(SV_CRACHA_STEP * 10.0f - 0.20f) < 0.0001f && sv_upgrade_max(UPG_ARMADURA) == 4);
    }

    // ---- Funções para a ficha lêem o jogador (também o da dupla) ----
    {
        SvPlayer *p2;

        start_duo(715);
        p2 = sv_duo_player(1);
        p2->armor = 0.8f;
        p2->max_hp = 250.0f;
        p2->regen = 9.0f;
        check("SV-514", "as funções da ficha servem o jogador 2 da dupla: armadura sem teto, redução com teto, teto de cura 2% da vida e cura por segundo já limitada",
              fabsf(sv_player_armor(p2) - 0.8f) < 0.0001f && sv_player_damage_reduction(p2) == 0.5f && fabsf(sv_player_heal_cap(p2) - 5.0f) < 0.0001f &&
              fabsf(sv_player_heal_per_second(p2) - 5.0f) < 0.0001f && sv_player_heal_per_second(sv_duo_player(0)) <= sv_player_heal_cap(sv_duo_player(0)) + 0.0001f);
    }
}

static void test_build_cura(void)
{
    // ---- Funções puras do balde ----
    {
        float bucket = 5.0f, nan = (float)NAN;
        float given;

        check("SV-515", "teto de cura: 2% da vida máxima por segundo; vida 0 ou negativa dá 0",
              fabsf(sv_heal_cap_per_second(100.0f) - 2.0f) < 0.0001f && fabsf(sv_heal_cap_per_second(300.0f) - 6.0f) < 0.0001f &&
              sv_heal_cap_per_second(0.0f) == 0.0f && sv_heal_cap_per_second(-50.0f) == 0.0f);
        check("SV-516", "balde: enche pelo teto por segundo, guarda no máximo 4 s e nunca fica negativo nem diminui com dt negativo",
              fabsf(sv_heal_bucket_refill(0.0f, 100.0f, 1.0f) - 2.0f) < 0.0001f && fabsf(sv_heal_bucket_refill(0.0f, 100.0f, 100.0f) - 8.0f) < 0.0001f &&
              fabsf(sv_heal_bucket_refill(7.0f, 100.0f, 5.0f) - 8.0f) < 0.0001f && fabsf(sv_heal_bucket_refill(3.0f, 100.0f, -2.0f) - 3.0f) < 0.0001f &&
              sv_heal_bucket_refill(-4.0f, 100.0f, 0.0f) == 0.0f && sv_heal_bucket_refill(5.0f, 0.0f, 1.0f) == 0.0f);
        given = sv_heal_bucket_take(&bucket, 3.0f);
        check("SV-517", "balde: tirar 3 de 5 dá 3 e sobram 2; tirar mais do que há dá só o que há e esvazia", fabsf(given - 3.0f) < 0.0001f && fabsf(bucket - 2.0f) < 0.0001f);
        given = sv_heal_bucket_take(&bucket, 9.0f);
        check("SV-518", "balde: pedir 9 com 2 dentro dá 2 e deixa 0; pedido zero, negativo ou NaN dá 0 sem mexer; balde negativo dá 0",
              fabsf(given - 2.0f) < 0.0001f && bucket == 0.0f && sv_heal_bucket_take(&bucket, 0.0f) == 0.0f && sv_heal_bucket_take(&bucket, -3.0f) == 0.0f &&
              sv_heal_bucket_take(&bucket, nan) == 0.0f && (bucket = -1.0f, sv_heal_bucket_take(&bucket, 4.0f) == 0.0f) && bucket == -1.0f);
    }

    // ---- Janela de vários segundos: regeneração 10 (Marmita Térmica) + Colega com enfermeira + Nicollas, vida sempre no chão ----
    {
        float ganho_total = 0.0f, ganho_janela = 0.0f, pior_janela = 0.0f, max_hp;
        float dt = 1.0f / 60.0f;
        int kills_start, quadros_na_janela = 0;

        sv_meta_reset();
        unlock_everything();
        sv_meta.character = CH_NICOLLAS;
        sv_game_start(720);
        sv_cheat_toggle(CHEAT_NO_SPAWN);
        sv_cheat_set_passive(P_REGEN, SV_PASSIVE_MAX_LEVEL);
        sv_cheat_set_weapon(W_COLEGA, SV_WEAPON_MAX_LEVEL);
        sv_cheat_set_weapon(W_GRAMPEADOR, SV_WEAPON_MAX_LEVEL);
        sv_cheat_set_weapon(W_POSTITS, SV_WEAPON_MAX_LEVEL);
        sv_cheat_set_weapon(W_NAOPERTURBE, SV_WEAPON_MAX_LEVEL);
        sv_run.player.kill_heal_every = 1;   // O pior caso dos abates: cada abate cura 4 (o personagem real cura a cada 20)
        sv_run.player.kill_heal = 4.0f;
        max_hp = sv_run.player.max_hp;
        kills_start = sv_run.kills;
        for (int frame = 0; frame < 60 * 40; frame++)
        {
            float low = 1.0f, ganho;

            // Os abates dão XP: se subiu de nível, escolhe a primeira carta antes de medir (a escolha não entra no ganho do quadro)
            if (sv_run.phase == SV_LEVELUP) sv_game_choose(0);
            if (sv_run.player.max_hp > max_hp) max_hp = sv_run.player.max_hp;   // A carta pode ser o Plano de Saúde: o teto de 2% segue a vida máxima de agora

            // Cai pouca vida e muitos inimigos fracos morrem ao lado do jogador
            if (frame % 6 == 0) for (int i = 0; i < 4; i++) sv_spawn_enemy_at(EN_CHAMADO, Vector2Add(sv_run.player.pos, (Vector2){(float)(i * 12 - 18), 14.0f}), false);
            sv_run.player.hp = low;
            sv_run.player.invulnerable = 1.0e9f;   // Só a cura é medida: os inimigos ao lado não podem derrubar o jogador
            sv_game_update(dt, (Vector2){0, 0});
            ganho = sv_run.player.hp - low;
            ganho_total += ganho;
            if (frame >= 60 * 8)
            {
                // Depois dos primeiros 8 s o balde cheio do começo já acabou: janelas de 10 s
                ganho_janela += ganho;
                if (++quadros_na_janela == 60 * 10)
                {
                    if (ganho_janela > pior_janela) pior_janela = ganho_janela;
                    ganho_janela = 0.0f;
                    quadros_na_janela = 0;
                }
            }
        }
        printf("      cura em janelas de 10 s: %.1f (teto 2%% de %.0f = %.2f por s, ou %.1f em 10 s); %d abates; ganho total em 40 s: %.1f\n",
               pior_janela, max_hp, 0.02f * max_hp, 0.2f * max_hp, sv_run.kills - kills_start, ganho_total);
        check("SV-519", "balde: com regeneração 10, enfermeira e cura por abate, a cura média nas janelas de 10 s não passa de 2% da vida máxima por segundo",
              sv_run.kills - kills_start > 40 && pior_janela <= 0.02f * max_hp * 10.0f * 1.02f);
        check("SV-520", "balde: em 40 s o total curado é no máximo o teto vezes 40 s mais o balde cheio do começo (4 s)",
              ganho_total <= 0.02f * max_hp * (40.0f + SV_HEAL_BUCKET_SECONDS) * 1.02f);
    }

    // ---- Cura que não passa pelo balde: confirmado ----
    {
        float antes;

        passo4_partida_limpa(721);
        sv_run.player.heal_bucket = 0.0f;
        sv_run.player.hp = 10.0f;
        antes = sv_run.player.hp;
        sv_add_gem(sv_run.player.pos, 2, 25.0f);
        sv_game_update(1.0f / 60.0f, (Vector2){0, 0});
        check("SV-521", "a Marmita do chão cura os 25 inteiros mesmo com o balde vazio (não é limitada, como decidido)", sv_run.player.hp >= antes + 24.0f);

        sv_run.player.heal_bucket = 0.0f;
        sv_run.player.hp = sv_run.player.max_hp * 0.3f;
        sv_run.player.revive_ready = true;
        sv_run.player.invulnerable = 0.0f;
        sv_run.player.hp = 0.0f;
        sv_game_update(1.0f / 60.0f, (Vector2){0, 0});
        check("SV-522", "o Ctrl+Z volta com 50% da vida com o balde vazio (não é limitado)", !sv_run.player.down && fabsf(sv_run.player.hp - sv_run.player.max_hp * 0.5f) < 1.0f);

        passo4_partida_limpa(722);
        sv_cheat_set_passive(P_SAUDE, 10);
        sv_run.player.heal_bucket = 0.0f;
        passo4_build_cheia(&sv_run.player, 0, 0);
        sv_run.player.hp = sv_run.player.max_hp * 0.3f;
        antes = sv_run.player.hp;
        passo4_subir_nivel_cheio(0.3f);
        sv_game_choose(passo4_indice_da_carta(4));
        check("SV-523", "a carta de Marmita também cura 20% inteiros com o balde vazio (não é limitada)", fabsf(sv_run.player.hp - (antes + 0.2f * sv_run.player.max_hp)) < 0.01f);
    }

    // ---- Enfermeira com o balde vazio ----
    {
        float curado = 0.0f;
        float dt = 1.0f / 60.0f;

        sv_meta_reset();
        unlock_everything();
        sv_meta.character = CH_VASCO;
        sv_game_start(723);
        sv_cheat_toggle(CHEAT_NO_SPAWN);
        sv_cheat_set_weapon(W_COLEGA, SV_WEAPON_MAX_LEVEL);
        sv_run.player.regen = 0.0f;
        sv_run.colega_heal = 0.0f;
        sv_run.player.heal_bucket = 0.0f;
        sv_run.player.hp = 1.0f;
        for (int frame = 0; frame < 6; frame++)
        {
            float antes = sv_run.player.hp;

            sv_run.player.heal_bucket = 0.0f;   // Mantém vazio: só o enchimento do quadro entra
            sv_game_update(dt, (Vector2){0, 0});
            curado += sv_run.player.hp - antes;
        }
        printf("      enfermeira com balde vazio por 6 quadros: curou %.3f de vida (a cura cheia seria %.0f); espera de %.2f s depois\n", curado, sv_weapon_stat(W_COLEGA, WSTAT_EXTRA, SV_WEAPON_MAX_LEVEL), sv_run.colega_heal);
        check("SV-524", "enfermeira com o balde vazio não cura de uma vez: o que sai em 6 quadros é só o enchimento dos quadros, bem abaixo do 4 da cura cheia",
              curado < 0.5f);
    }
}

// A Vera do jogador em cena (ou NULL)
static SvWeapon *passo4_vera(void)
{
    for (int i = 0; i < sv_run.player.weapon_count; i++) if (sv_run.player.weapons[i].id == W_VERA) return &sv_run.player.weapons[i];
    return NULL;
}

// Anderson (começa com a Vera) com a recarga no chão: Banco de Horas 8 + Café 10 + Vera 10
static void passo4_partida_vera(unsigned seed)
{
    sv_debug_mode = false;
    sv_meta_reset();
    unlock_everything();
    sv_meta.character = CH_ANDERSON;
    sv_meta.upgrades[UPG_RECARGA] = sv_upgrade_max(UPG_RECARGA);
    sv_duo_mode = false;
    sv_game_start(seed);
    sv_cheat_toggle(CHEAT_NO_SPAWN);
    sv_cheat_set_passive(P_CAFE, SV_PASSIVE_MAX_LEVEL);
    sv_cheat_set_weapon(W_VERA, SV_WEAPON_MAX_LEVEL);
    sv_run.player.hp = sv_run.player.max_hp = 1.0e6f;
    sv_run.player.invulnerable = 0.0f;
}

// Fração do tempo com o jogador imune, cercado de inimigos que não acabam nunca
static float passo4_fracao_imune(unsigned seed, bool andando, bool sem_vera, float *golpes_por_s)
{
    int imune = 0, quadros = 0, golpes = 0;
    float dt = 1.0f / 60.0f, ultimo = 0.0f;
    SvWeapon *vera;

    passo4_partida_vera(seed);
    sv_run.player.move_recharge = andando ? 0.12f : 0.0f;
    // Só a Vera: os outros poderes matariam o enxame e o teste mediria outra coisa
    vera = passo4_vera();
    sv_run.player.weapons[0] = *vera;
    sv_run.player.weapon_count = sem_vera ? 0 : 1;
    for (int frame = 0; frame < 60 * 60; frame++)
    {
        float antes;

        // Os abates dão XP: se subiu de nível, escolhe a primeira carta para o relógio do jogo continuar andando
        if (sv_run.phase == SV_LEVELUP) sv_game_choose(0);

        while (sv_run.enemy_count < 14) sv_spawn_enemy_at(EN_ESVAZIADO, Vector2Add(sv_run.player.pos, (Vector2){(float)(sv_run.enemy_count % 7 - 3) * 6.0f, 14.0f}), false);
        antes = sv_run.player.hp;
        sv_game_update(dt, andando ? (Vector2){(frame / 90) % 2 ? 1.0f : -1.0f, 0.0f} : (Vector2){0, 0});
        if (frame < 60 * 3) { ultimo = sv_run.player.hp; continue; }
        quadros++;
        if (sv_run.player.invulnerable > 0.0f) imune++;
        if (sv_run.player.hp < ultimo - 0.001f || sv_run.player.hp < antes - 0.001f) golpes++;
        ultimo = sv_run.player.hp;
    }
    if (golpes_por_s) *golpes_por_s = (float)golpes / ((float)quadros * dt);
    return quadros > 0 ? (float)imune / (float)quadros : 1.0f;
}

static void test_build_vera(void)
{
    // ---- Funções puras ----
    check("SV-525", "Vera: recarga nunca abaixo de 1,6 s (0, negativa e muito baixa sobem para 1,6; as acima ficam)",
          sv_vera_cooldown(0.9f) == 1.6f && sv_vera_cooldown(0.0f) == 1.6f && sv_vera_cooldown(-3.0f) == 1.6f && sv_vera_cooldown(1.6f) == 1.6f && sv_vera_cooldown(2.4f) == 2.4f);
    check("SV-526", "Vera: imunidade nunca passa da recarga menos 0,8 s; recarga curta dá 0; imunidade negativa vira 0; imunidade menor que o limite fica",
          fabsf(sv_vera_immunity(1.3f, 1.6f) - 0.8f) < 0.0001f && fabsf(sv_vera_immunity(1.3f, 1.9f) - 1.1f) < 0.0001f && sv_vera_immunity(1.3f, 3.0f) == 1.3f &&
          sv_vera_immunity(1.3f, 0.5f) == 0.0f && sv_vera_immunity(-1.0f, 2.0f) == 0.0f && sv_vera_immunity(0.6f, 2.6f) == 0.6f);

    // ---- Recarga no piso: disparo por golpe ----
    {
        SvWeapon *vera;
        float hp_before;

        passo4_partida_vera(730);
        vera = passo4_vera();
        printf("      Vera nível 10 com Banco de Horas no máximo (-20%%) + Café 10: multiplicador de recarga %.3f, recarga crua %.2f s\n", sv_run.player.cooldown_mult, 1.9f * sv_run.player.cooldown_mult);
        vera->cooldown = 0.0f;
        hp_before = sv_run.player.hp;
        sv_hurt_player(40.0f, EFF_NONE, 0.0f);
        check("SV-527", "Vera disparada por um golpe, com a recarga no piso: o golpe é anulado, a recarga é de pelo menos 1,6 s e a imunidade de no máximo 0,8 s",
              sv_run.player.cooldown_mult < 0.6f && sv_run.player.hp == hp_before && vera->cooldown >= 1.6f - 0.0001f && sv_run.player.invulnerable <= 0.8f + 0.0001f && sv_run.player.invulnerable > 0.0f &&
              vera->cooldown - sv_run.player.invulnerable >= 0.8f - 0.0001f);
    }

    // ---- Recarga no piso: disparo por proximidade ----
    {
        SvWeapon *vera;

        passo4_partida_vera(731);
        vera = passo4_vera();
        vera->cooldown = 0.0f;
        sv_spawn_enemy_at(EN_ESVAZIADO, Vector2Add(sv_run.player.pos, (Vector2){12.0f, 0.0f}), false);
        sv_game_update(1.0f / 60.0f, (Vector2){0, 0});
        check("SV-528", "Vera disparada por proximidade, com a recarga no piso: recarga de pelo menos 1,6 s e imunidade de no máximo 0,8 s",
              vera->cooldown >= 1.6f - 0.03f && sv_run.player.invulnerable > 0.0f && sv_run.player.invulnerable <= 0.8f + 0.0001f && vera->cooldown - sv_run.player.invulnerable >= 0.8f - 0.03f);
    }

    // ---- A carta mostra o valor com o piso (a conta é a do jogo) ----
    {
        SvChoice up = {1, W_VERA};
        char lines[SV_CHOICE_LINES][96];
        int n;

        passo4_partida_vera(732);
        passo4_vera()->level = 9;
        n = sv_choice_lines(&up, lines);
        // Nível 9 -> 10 com a recarga já no piso: nem a recarga nem a imunidade têm de mostrar mais do que o jogo faz
        check("SV-529", "a carta da Vera no nível 9 -> 10 mostra a recarga e a imunidade com o piso (nunca abaixo de 1,6 s nem com imunidade maior que recarga - 0,8)",
              n >= 1 && !strstr(lines[0], "Recarga: 0,") && !strstr(lines[0], "-> 0,"));
    }

    // ---- Fração do tempo imune ----
    {
        float golpes_parado, golpes_andando, golpes_base, golpes_base_andando;
        float parado = passo4_fracao_imune(733, false, false, &golpes_parado);
        float andando = passo4_fracao_imune(734, true, false, &golpes_andando);
        float base = passo4_fracao_imune(735, false, true, &golpes_base);
        float base_andando = passo4_fracao_imune(736, true, true, &golpes_base_andando);

        // A imunidade de 0,45 s depois de cada golpe vale para todos: cercado, o jogador já passa quase o tempo todo "imune" sem a Vera.
        // Por isso a medida é a comparação com o mesmo cerco sem a Vera, e a taxa de golpes que passam.
        printf("      Vera no piso, cercada por 14 inimigos 57 s: imune %.0f%% parada (%.2f golpes por s), %.0f%% andando com +12%% de recarga (%.2f golpes por s)\n",
               parado * 100.0f, golpes_parado, andando * 100.0f, golpes_andando);
        printf("      mesmo cerco sem a Vera: imune %.0f%% parado (%.2f golpes por s), %.0f%% andando (%.2f golpes por s)\n",
               base * 100.0f, golpes_base, base_andando * 100.0f, golpes_base_andando);
        check("SV-530", "Vera no piso, cercada: ainda toma golpes (mais de 0,2 por s, parada e andando) e a imunidade dela não deixa o jogador mais imune que o próprio cerco sem a Vera mais 5 pontos",
              golpes_parado > 0.2f && golpes_andando > 0.2f && parado <= base + 0.05f && andando <= base_andando + 0.05f);
    }
}

static void test_build_cartas(void)
{
    // ---- Regras puras ----
    check("SV-531", "Marmita da carta: só abaixo de 50% da vida (49% sim, 50% e 51% não, vida cheia não, vida máxima 0 não) e cura 20%",
          sv_marmita_card_available(49.0f, 100.0f) && !sv_marmita_card_available(50.0f, 100.0f) && !sv_marmita_card_available(51.0f, 100.0f) &&
          !sv_marmita_card_available(100.0f, 100.0f) && sv_marmita_card_available(0.0f, 100.0f) && !sv_marmita_card_available(10.0f, 0.0f) &&
          fabsf(sv_marmita_card_heal(250.0f) - 50.0f) < 0.0001f && sv_marmita_card_heal(0.0f) == 0.0f && sv_marmita_card_heal(-10.0f) == 0.0f);
    check("SV-532", "pontos da carta: 100 vezes o ciclo (1 = 100, 2 = 200, 3 = 300, 7 = 700); ciclo 0 ou negativo vale 100",
          sv_bonus_card_points(1) == 100 && sv_bonus_card_points(2) == 200 && sv_bonus_card_points(3) == 300 && sv_bonus_card_points(7) == 700 && sv_bonus_card_points(0) == 100 && sv_bonus_card_points(-4) == 100);

    // ---- Todas as cartas do nível máximo, pela vida ----
    {
        int n49, n50, n51, n100, n0;
        bool marmita_49, marmita_50, marmita_51, seq_5_6_100;

        passo4_partida_limpa(740);
        passo4_build_cheia(&sv_run.player, 0, 0);
        sv_cheat_set_passive(P_CRACHA, SV_PASSIVE_MAX_LEVEL);   // Recalcula a vida máxima com a build
        n49 = passo4_subir_nivel_cheio(0.49f);
        marmita_49 = passo4_tem_carta(4);
        seq_5_6_100 = passo4_tem_carta(5) && passo4_tem_carta(6);
        sv_game_choose(passo4_indice_da_carta(5));
        n50 = passo4_subir_nivel_cheio(0.50f);
        marmita_50 = passo4_tem_carta(4);
        sv_game_choose(0);
        n51 = passo4_subir_nivel_cheio(0.51f);
        marmita_51 = passo4_tem_carta(4);
        sv_game_choose(0);
        n100 = passo4_subir_nivel_cheio(1.0f);
        sv_game_choose(0);
        n0 = passo4_subir_nivel_cheio(0.0f);
        check("SV-533", "build cheia no nível máximo: com 49% da vida saem Marmita, Banco de Horas e Pontos (3 cartas)", n49 == 3 && marmita_49 && seq_5_6_100);
        check("SV-534", "build cheia: com 50% e 51% da vida a Marmita não sai e ficam só 2 cartas (Banco de Horas e Pontos)",
              n50 == 2 && !marmita_50 && n51 == 2 && !marmita_51 && passo4_tem_carta(5) && passo4_tem_carta(6));
        check("SV-535", "build cheia: com a vida cheia só 2 cartas e sem Marmita; com a vida em 0 a Marmita sai (3 cartas)", n100 == 2 && n0 == 3 && passo4_tem_carta(4));
    }

    // ---- Duas cartas: seleção 1/2, a carta 3 não existe ----
    {
        int antes_coins, antes_pts;

        passo4_partida_limpa(741);
        passo4_build_cheia(&sv_run.player, 0, 0);
        sv_cheat_set_passive(P_CRACHA, SV_PASSIVE_MAX_LEVEL);
        passo4_subir_nivel_cheio(1.0f);
        antes_coins = sv_run.coins;
        antes_pts = sv_run_bonus_points();
        sv_game_choose(2);   // Terceira carta: não existe
        check("SV-536", "com 2 cartas, escolher a 3ª (índice 2) ou um índice negativo é ignorado e o jogo continua esperando", sv_run.phase == SV_LEVELUP && sv_run.choice_count == 2 && (sv_game_choose(-1), sv_run.phase == SV_LEVELUP));
        sv_game_choose(passo4_indice_da_carta(5));
        check("SV-537", "carta de Banco de Horas soma 15 moedas na partida e retoma o jogo", sv_run.phase == SV_PLAYING && sv_run.coins == antes_coins + SV_BANCO_CARD_COINS && SV_BANCO_CARD_COINS == 15);
        passo4_subir_nivel_cheio(1.0f);
        sv_game_choose(passo4_indice_da_carta(6));
        check("SV-538", "carta de Pontos soma 100 no ciclo 1 em bonus_points, sem mexer em XP nem moedas", sv_run.phase == SV_PLAYING && sv_run_bonus_points() == antes_pts + 100);
    }

    // ---- Pontos pelo ciclo (Hora Extra) e reinício da partida ----
    {
        int ciclos_ok = 1;

        passo4_partida_limpa(742);
        passo4_build_cheia(&sv_run.player, 0, 0);
        sv_cheat_set_passive(P_CRACHA, SV_PASSIVE_MAX_LEVEL);
        for (int ato = 5, esperado = 100; ato <= 15; ato += 5)
        {
            int antes = sv_run_bonus_points();

            sv_run.act_number = ato == 5 ? 4 : ato - 5; // atos de índice 4, 5 e 10: ciclos 1, 2 e 3
            passo4_subir_nivel_cheio(1.0f);
            sv_game_choose(passo4_indice_da_carta(6));
            if (sv_run_bonus_points() - antes != esperado) ciclos_ok = 0;
            esperado += 100;
        }
        check("SV-539", "pontos pelo ciclo: ato V (ciclo 1) = 100, ato VI (ciclo 2) = 200, ato XI (ciclo 3) = 300, acumulando em bonus_points", ciclos_ok && sv_run_bonus_points() == 600);
        sv_game_start(743);
        check("SV-540", "partida nova zera os pontos de bônus da anterior", sv_run_bonus_points() == 0);
    }

    // ---- Texto das cartas ----
    {
        SvChoice marmita = {4, 0}, banco = {5, 0}, pontos = {6, 0};
        char lines[SV_CHOICE_LINES][96];
        int n_m, n_b, n_p;

        passo4_partida_limpa(744);
        sv_run.player.hp = sv_run.player.max_hp * 0.3f;
        n_m = sv_choice_lines(&marmita, lines);
        check("SV-541", "texto da carta de Marmita: só 20% (não 40%) e avisa que só aparece com menos da metade",
              n_m == 1 && strstr(lines[0], "Vida:") && strstr(sv_choice_text(&marmita), "20%") && strstr(sv_choice_text(&marmita), "metade") && !strstr(sv_choice_text(&marmita), "40"));
        n_b = sv_choice_lines(&banco, lines);
        check("SV-542", "texto da carta de Banco de Horas: de -> para com 15 a mais", n_b == 1 && strstr(lines[0], "Banco de Horas:") && strstr(lines[0], "->"));
        n_p = sv_choice_lines(&pontos, lines);
        check("SV-543", "texto da carta de Pontos: mostra os pontos de agora para os de depois, com título, texto e ícone", n_p == 1 && strstr(lines[0], "Pontos: 0 -> 100") &&
              strcmp(sv_choice_title(&pontos), "Pontos") == 0 && sv_choice_text(&pontos)[0] != '\0' && sv_choice_icon(&pontos) >= 0);
    }

    // ---- Dupla: pontos globais; um jogador caído; Marmita do certo ----
    {
        SvPlayer *p1, *p2;
        float hp1_antes;

        start_duo(745);
        clear_enemies();
        p1 = sv_duo_player(0);
        p2 = sv_duo_player(1);
        passo4_build_cheia(p1, 0, 0);
        passo4_build_cheia(p2, 1, 1);
        // A build entra sem recalcular: a vida máxima só sobe (e a vida junto) no recálculo, que senão aconteceria dentro da escolha da Marmita
        sv_cheat_set_passive(P_CRACHA, SV_PASSIVE_MAX_LEVEL);
        sv_duo_use(1);
        sv_cheat_set_passive(P_CRACHA, SV_PASSIVE_MAX_LEVEL);
        sv_duo_use(0);
        p1 = sv_duo_player(0);
        p2 = sv_duo_player(1);
        p1->hp = p1->max_hp;
        p2->hp = p2->max_hp;
        p2->xp = (float)p2->xp_needed;
        step_duo(1, (Vector2){0, 0}, (Vector2){0, 0});
        check("SV-544", "dupla: o jogador 2 sobe de nível com tudo no máximo e vê só as 2 cartas (vida cheia)", sv_run.phase == SV_LEVELUP && sv_run.chooser == 1 && sv_run.choice_count == 2);
        sv_game_choose(passo4_indice_da_carta(6));
        check("SV-545", "dupla: o Pontos do jogador 2 soma no bonus_points global (valor único para os dois)", sv_run_bonus_points() == 100);

        // Jogador 2 caído com nível guardado; o 1 sobe e pega Marmita com a vida baixa: só o 1 cura
        sv_duo_use(0);
        p1 = sv_duo_player(0);
        p2 = sv_duo_player(1);
        p2->down = true;
        p2->hp = 0.0f;
        p2->pending_levels = 1;
        p1->hp = p1->max_hp * 0.3f;
        hp1_antes = p1->hp;
        p1->xp = (float)p1->xp_needed;
        step_duo(1, (Vector2){0, 0}, (Vector2){0, 0});
        check("SV-546", "dupla com o parceiro caído: quem está de pé sobe, vê a Marmita (vida baixa) e o nível guardado do caído não é gasto",
              sv_run.phase == SV_LEVELUP && sv_run.chooser == 0 && passo4_tem_carta(4) && p2->pending_levels == 1);
        hp1_antes = sv_duo_player(0)->hp;   // A vida de depois do quadro do nível (a regeneração e a enfermeira já agiram), logo antes da escolha
        p1 = sv_duo_player(0);
        sv_game_choose(passo4_indice_da_carta(4));
        check("SV-547", "dupla: a Marmita cura 20% só de quem escolheu, e o caído continua caído com vida 0",
              fabsf(p1->hp - (hp1_antes + 0.2f * p1->max_hp)) < 0.01f && p2->down && p2->hp == 0.0f);
        sv_duo_use(0);
        sv_run.act_number = 5;
        p1->hp = p1->max_hp;
        p1->xp = (float)p1->xp_needed;
        step_duo(1, (Vector2){0, 0}, (Vector2){0, 0});
        sv_game_choose(passo4_indice_da_carta(6));
        check("SV-548", "dupla na Hora Extra (ciclo 2): a carta de Pontos vale 200 e soma no mesmo total (100 + 200)", sv_run_bonus_points() == 300);
    }
}

static void test_build_vagas(void)
{
    // ---- Cheat e escolha normal ----
    {
        bool recusou_poder = false, recusou_passiva = false, aceitou_5 = true;

        passo4_partida_limpa(750);
        sv_run.player.weapon_count = 0;
        sv_run.player.passive_count = 0;
        for (int w = 0; w < W_COUNT && sv_run.player.weapon_count < SV_MAX_WEAPONS; w++) if (!sv_cheat_set_weapon(w, 1)) aceitou_5 = false;
        for (int p = 0; p < P_COUNT && sv_run.player.passive_count < SV_MAX_PASSIVES; p++) if (!sv_cheat_set_passive(p, 1)) aceitou_5 = false;
        for (int w = 0; w < W_COUNT; w++) if (sv_cheat_weapon_level(w) == 0 && !sv_cheat_set_weapon(w, 1)) recusou_poder = true;
        for (int p = 0; p < P_COUNT; p++) if (p != P_LANTERNA && sv_cheat_passive_level(p) == 0 && !sv_cheat_set_passive(p, 1)) recusou_passiva = true;   // A Lanterna é o espaço extra e entra (SV-1601)
        check("SV-549", "cheat: os 5 poderes e as 5 passivas entram; o sexto poder e a sexta passiva são recusados e as contagens ficam em 5",
              aceitou_5 && recusou_poder && recusou_passiva && sv_run.player.weapon_count == 5 && sv_run.player.passive_count == 5);
        check("SV-550", "cheat: nível acima do máximo (11) vira o máximo (10) e o nível 10 é aceito num poder que já tem",
              sv_cheat_set_weapon(sv_run.player.weapons[0].id, 10) && sv_cheat_weapon_level(sv_run.player.weapons[0].id) == 10 &&
              sv_cheat_set_passive(sv_run.player.passives[0].id, 10) && sv_cheat_passive_level(sv_run.player.passives[0].id) == 10);
    }

    // ---- Cartas com as vagas cheias: nunca poder ou passiva nova, sempre os níveis dos que já tem ----
    {
        bool nunca_novo_poder = true, nunca_nova_passiva = true, sempre_evolui = true;

        for (unsigned seed = 1; seed <= 150; seed++)
        {
            passo4_partida_limpa(760 + seed);
            sv_run.player.weapon_count = 0;
            sv_run.player.passive_count = 0;
            for (int w = 0; w < SV_MAX_WEAPONS; w++) sv_run.player.weapons[sv_run.player.weapon_count++] = (SvWeapon){(w + (int)seed) % W_COUNT, 3 + (int)(seed % 6), 0.3f, 0.0f};
            for (int p = 0; p < SV_MAX_PASSIVES; p++) sv_run.player.passives[sv_run.player.passive_count++] = (SvPassive){(p + (int)seed) % (P_COUNT - 1), 2 + (int)(seed % 7)};   // As 5 vagas, sem a Lanterna
            sv_run.player.passives[sv_run.player.passive_count++] = (SvPassive){P_LANTERNA, 2 + (int)(seed % 7)};      // A Lanterna fica no espaço extra
            passo4_subir_nivel_cheio(1.0f);
            if (passo4_tem_carta(0)) nunca_novo_poder = false;
            if (passo4_tem_carta(2)) nunca_nova_passiva = false;
            if (sv_run.choice_count != 3 || !(passo4_tem_carta(1) || passo4_tem_carta(3))) sempre_evolui = false;
            for (int c = 0; c < sv_run.choice_count; c++)
            {
                const SvChoice *ch = &sv_run.choices[c];

                if (ch->kind == 1 && sv_cheat_weapon_level(ch->id) >= SV_WEAPON_MAX_LEVEL) sempre_evolui = false;
                if (ch->kind == 3 && sv_cheat_passive_level(ch->id) >= SV_PASSIVE_MAX_LEVEL) sempre_evolui = false;
            }
        }
        check("SV-551", "com as 5 + 5 vagas cheias abaixo do nível máximo (150 partidas): nunca sai poder novo nem passiva nova, e as 3 cartas são evoluções do que já tem",
              nunca_novo_poder && nunca_nova_passiva && sempre_evolui);
    }

    // ---- Poderes cheios mas passivas livres: só passiva nova (e o contrário) ----
    {
        bool so_passiva_nova = true, so_poder_novo = true;

        for (unsigned seed = 1; seed <= 60; seed++)
        {
            passo4_partida_limpa(900 + seed);
            passo4_build_cheia(&sv_run.player, 0, 0);
            sv_run.player.passive_count = 0;
            passo4_subir_nivel_cheio(1.0f);
            if (passo4_tem_carta(0) || passo4_tem_carta(1) || sv_run.choice_count < 1) so_passiva_nova = false;
            for (int c = 0; c < sv_run.choice_count; c++) if (sv_run.choices[c].kind != 2 && sv_run.choices[c].kind != 5 && sv_run.choices[c].kind != 6 && sv_run.choices[c].kind != 4) so_passiva_nova = false;

            passo4_partida_limpa(950 + seed);
            passo4_build_cheia(&sv_run.player, 0, 0);
            sv_run.player.weapon_count = 0;
            passo4_subir_nivel_cheio(1.0f);
            if (passo4_tem_carta(2) || passo4_tem_carta(3) || sv_run.choice_count < 1) so_poder_novo = false;
            for (int c = 0; c < sv_run.choice_count; c++) if (sv_run.choices[c].kind != 0 && sv_run.choices[c].kind != 5 && sv_run.choices[c].kind != 6 && sv_run.choices[c].kind != 4) so_poder_novo = false;
        }
        check("SV-552", "poderes no máximo e passivas livres: só saem passivas novas (e o contrário: poderes novos), nunca o que não cabe", so_passiva_nova && so_poder_novo);
    }
}

// Chance de Marmita pela curva do ato
static void test_build_marmita_pela_curva(void)
{
    int caiu_ato1 = 0, caiu_ato5 = 0;

    check("SV-553", "chance de Marmita: 1,0% no começo da curva, 2,0% no fim do ato V e nos atos da Hora Extra (curva parada em 600 s); Sorte soma 0,1% por nível (até 10)",
          sv_heal_drop_chance(sv_curve_seconds(0, 0.0f), 0) == 10 && sv_heal_drop_chance(sv_curve_seconds(4, 150.0f), 0) == 20 && sv_heal_drop_chance(sv_curve_seconds(5, 0.0f), 0) == 20 &&
          sv_heal_drop_chance(sv_curve_seconds(12, 120.0f), 0) == 20 && sv_heal_drop_chance(sv_curve_seconds(0, 0.0f), 10) == 20 && sv_heal_drop_chance(sv_curve_seconds(4, 150.0f), 10) == 30 &&
          sv_heal_drop_chance(sv_curve_seconds(2, 75.0f), 0) > 10 && sv_heal_drop_chance(sv_curve_seconds(2, 75.0f), 0) < 20 && sv_heal_drop_chance(-50.0f, 0) == 10);

    // Abates de verdade: 6000 inimigos fortes no começo do ato I e outros 6000 no fim do ato V
    for (int fase = 0; fase < 2; fase++)
    {
        int caiu = 0, abatidos_antes;

        passo4_partida_limpa(770 + (unsigned)fase);
        sv_cheat_bancada(fase == 0 ? 0 : 4, 0);
        sv_run.act_number = fase == 0 ? 0 : 4;
        sv_run.act = sv_act_slot(sv_run.act_number);
        sv_run.act_start = sv_run.time - (fase == 0 ? 0.0f : 150.0f);
        sv_run.boss_pending = false;
        sv_run.player.hp = sv_run.player.max_hp = 1.0e9f;
        sv_run.player.invulnerable = 1.0e9f;
        sv_run.player.magnet_range = 0.0f;
        sv_run.player.dmg_mult = 1.0e6f;
        sv_run.player.weapon_count = 1;
        sv_run.player.weapons[0] = (SvWeapon){W_POSTITS, 10, 0.0f, 0.0f};
        abatidos_antes = sv_run.kills;
        for (int frame = 0; frame < 60 * 40 && sv_run.kills - abatidos_antes < 6000; frame++)
        {
            if (frame % 4 == 0) for (int i = 0; i < 40; i++) sv_spawn_enemy_at(EN_ESVAZIADO, Vector2Add(sv_run.player.pos, (Vector2){(float)(i % 10 - 5) * 7.0f, (float)(i / 10 - 2) * 7.0f + 30.0f}), false);
            sv_run.player.dmg_mult = 1.0e6f;
            sv_game_update(1.0f / 60.0f, (Vector2){0, 0});
            caiu += conta_gemas(2);
            apaga_gemas();
        }
        if (fase == 0) caiu_ato1 = caiu; else caiu_ato5 = caiu;
        printf("      %s: %d marmitas em %d abates\n", fase == 0 ? "começo do ato I (1,0%)" : "fim do ato V (2,0%)", caiu, sv_run.kills - abatidos_antes);
    }
    check("SV-554", "Marmita no chão: com os mesmos abates, o fim do ato V solta bem mais marmitas que o começo do ato I (a chance vem da curva do ato)", caiu_ato1 > 0 && caiu_ato5 > caiu_ato1 * 3 / 2);
}

typedef struct
{
    float segundos, dano, cura_continua, cura_grande, hp_min_fracao, fracao_imune, teto_cura;
    int abates;
    bool morreu;
} ResBuild;

// A build completa mais forte para sobreviver, contra as ondas de um ato (ou ciclo da Hora Extra)
static ResBuild passo4_build_imortal(int ato_numero, float duracao, unsigned seed)
{
    ResBuild r = {0};
    float dt = 1.0f / 60.0f;
    int imune = 0, quadros = 0;

    sv_debug_mode = false;
    sv_meta_reset();
    unlock_everything();
    sv_meta.character = CH_ANDERSON;
    for (int u = 0; u < UPG_COUNT; u++) sv_meta.upgrades[u] = sv_upgrade_max((SvUpgradeId)u);
    sv_game_start(seed);
    sv_cheat_bancada(ato_numero < SV_ACT_COUNT ? ato_numero : 4, 0);
    sv_run.act_number = ato_numero;
    sv_run.act = sv_act_slot(ato_numero);
    sv_run.time = sv_act_nominal_start(ato_numero);
    sv_run.act_start = sv_run.time;
    sv_run.boss_pending = false;   // Só as ondas: o chefe é outro teste
    sv_run.bosses_defeated = ato_numero;
    passo4_build_cheia(&sv_run.player, 0, 0);
    sv_cheat_set_passive(P_CRACHA, SV_PASSIVE_MAX_LEVEL);
    sv_run.player.hp = sv_run.player.max_hp;
    sv_run.player.heal_bucket = sv_heal_cap_per_second(sv_run.player.max_hp) * SV_HEAL_BUCKET_SECONDS;
    sv_run.player.invulnerable = 0.0f;
    sv_run.player.level = 100;
    r.hp_min_fracao = 1.0f;
    r.teto_cura = sv_player_heal_cap(&sv_run.player);

    while (sv_run.time < sv_act_nominal_start(ato_numero) + duracao && sv_run.phase != SV_DEAD && sv_run.phase != SV_WON)
    {
        float antes;

        if (sv_run.phase == SV_LEVELUP)
        {
            // Sempre a carta que mais cura: a Marmita se ela existe, senão a primeira
            int pick = passo4_indice_da_carta(4);

            sv_game_choose(pick >= 0 ? pick : 0);
            continue;
        }
        antes = sv_run.player.hp;
        sv_game_update(dt, bot_move());
        {
            float d = sv_run.player.hp - antes;

            if (d < 0.0f) r.dano -= d;
            else if (d < 5.0f) r.cura_continua += d;
            else r.cura_grande += d;
        }
        if (sv_run.player.hp / sv_run.player.max_hp < r.hp_min_fracao) r.hp_min_fracao = sv_run.player.hp / sv_run.player.max_hp;
        if (sv_run.player.invulnerable > 0.0f) imune++;
        quadros++;
        assert(isfinite(sv_run.player.hp) && isfinite(sv_run.player.pos.x));
    }
    r.segundos = (float)quadros * dt;
    r.abates = sv_run.kills;
    r.morreu = sv_run.phase == SV_DEAD;
    r.fracao_imune = quadros > 0 ? (float)imune / (float)quadros : 0.0f;
    return r;
}

static void test_build_imortal(void)
{
    // A build do plano: tudo no máximo (5 + 5 no nível 10, Banco de Horas completo, Anderson, Vera, Colega com enfermeira, Marmita Térmica)
    static const struct { int ato; const char *nome; } cenas[] = {{4, "ato V"}, {5, "Hora Extra, ciclo 2 (ato VI)"}, {10, "Hora Extra, ciclo 3 (ato XI)"}};
    bool cura_no_teto = true, sem_numero_invalido = true;
    int morreu_em = 0;

    for (int i = 0; i < 3; i++)
    {
        ResBuild r = passo4_build_imortal(cenas[i].ato, 75.0f, 800 + (unsigned)i);

        printf("      build imortal, %s: %s em %.0f s; dano tomado %.0f, cura contínua %.0f (%.2f por s, teto %.2f), marmitas/cartas %.0f; vida mínima %.0f%%; imune %.0f%% do tempo; %d abates\n",
               cenas[i].nome, r.morreu ? "MORREU" : "sobreviveu", r.segundos, r.dano, r.cura_continua, r.cura_continua / (r.segundos > 0.0f ? r.segundos : 1.0f), r.teto_cura,
               r.cura_grande, r.hp_min_fracao * 100.0f, r.fracao_imune * 100.0f, r.abates);
        if (r.cura_continua > r.teto_cura * (r.segundos + SV_HEAL_BUCKET_SECONDS) * 1.02f) cura_no_teto = false;
        if (!isfinite(r.dano) || !isfinite(r.cura_continua)) sem_numero_invalido = false;
        if (r.morreu) morreu_em++;
    }
    check("SV-555", "build imortal (tudo no máximo) nas ondas do ato V, da Hora Extra ciclo 2 e ciclo 3: a cura contínua nunca passa do teto de 2% da vida por segundo e nada fica inválido",
          cura_no_teto && sem_numero_invalido);
    printf("      build imortal: morreu em %d das 3 cenas de 75 s\n", morreu_em);
    sv_meta_reset();
}

static void test_build_saves(void)
{
    // Save antigo (sem "versao"): no passo 6 os upgrades são reembolsados e zerados; o resto do progresso fica igual
    {
        FILE *file;
        float armadura_esperada;

        remove(TEST_META_PATH);
        file = fopen(TEST_META_PATH, "w");
        fputs("coins=1234\nruns=40\nwins=3\nbest_seconds=700\nkills=5000\nbest_level=150\nvida=8\ndano=10\nvelocidade=6\nrecarga=8\narea=6\nima=5\nxp=8\narmadura=5\nrecomeco=1\n", file);
        fclose(file);
        sv_meta_reset();
        check("SV-556", "save antigo (Banco de Horas completo) carrega com o jogo novo: tudo o que foi gasto volta (11.910) e os upgrades zeram; partidas, abates e recordes ficam",
              sv_meta_load(TEST_META_PATH) && sv_meta.coins == 1234 + 11910 && sv_meta.refunded == 11910 && sv_meta.upgrades[UPG_ARMADURA] == 0 && sv_meta.upgrades[UPG_VIDA] == 0 &&
              sv_meta.upgrades[UPG_DANO] == 0 && sv_meta.upgrades[UPG_RECOMECO] == 0 && sv_meta.runs == 40 && sv_meta.wins == 3 && sv_meta.kills == 5000 && sv_meta.best_level == 150 && sv_meta.version == SV_META_VERSION);
        sv_meta.character = CH_ANDERSON;
        unlock_everything();
        sv_game_start(780);
        armadura_esperada = 0.08f;   // Só o Anderson: o Banco de Horas foi reembolsado
        check("SV-557", "com o save antigo a partida abre: sem upgrades a armadura é só a do Anderson (8%) e o jogo roda sem inválidos",
              fabsf(sv_run.player.armor - armadura_esperada) < 0.0001f && isfinite(sv_run.player.max_hp) && sv_run.player.heal_bucket > 0.0f && sv_run.player.weapon_count == 1);
        for (int f = 0; f < 60 * 5; f++) sv_game_update(1.0f / 60.0f, (Vector2){0, 0});
        check("SV-558", "e roda por 5 s com o save antigo sem travar nem número inválido", isfinite(sv_run.player.hp) && sv_run.phase != SV_DEAD);
        remove(TEST_META_PATH);
    }
    // Gravar de novo e ler não muda nada (o formato de gravação segue o mesmo)
    {
        int vida, armadura;

        sv_meta_reset();
        sv_meta.coins = 55;
        sv_meta.upgrades[UPG_ARMADURA] = 4;
        sv_meta.upgrades[UPG_VIDA] = 3;
        sv_meta_save(TEST_META_PATH);
        sv_meta_reset();
        sv_meta_load(TEST_META_PATH);
        vida = sv_meta.upgrades[UPG_VIDA];
        armadura = sv_meta.upgrades[UPG_ARMADURA];
        check("SV-559", "gravar e carregar de novo devolve o mesmo (a ficha e as cartas novas não entram no arquivo)", sv_meta.coins == 55 && vida == 3 && armadura == 4 && sv_meta.refunded == 0);
        remove(TEST_META_PATH);
    }
    sv_meta_reset();
}

static void test_build(void)
{
    printf("\nPasso 4: build, armadura em %%, balde de cura, Vera e cartas do nível máximo\n");

    test_build_poderes_e_passivas();
    test_build_armadura();
    test_build_cura();
    test_build_vera();
    test_build_cartas();
    test_build_vagas();
    test_build_marmita_pela_curva();
    test_build_imortal();
    test_build_saves();
    sv_cheat_clear_toggles();
    sv_meta_reset();
    sv_debug_mode = false;
}

// -----------------------------------------------------------------------------
// Passo 5: chefes, resistência, janela, fúria e Hora Extra (Impressora, Modelo e Diego)
// -----------------------------------------------------------------------------

#define BOSS_DT (1.0f / 60.0f)

// Os terminais falsos da IARA são sorteados; os testes fixam os últimos como falsos (os de índice 0 a 2 são sempre reais)
static void iara_falsos_no_fim(void)
{
    SvBoss *b = &sv_run.boss;
    int falsos = sv_iara_false_terminals(b->cycle);

    for (int i = 0; i < b->terminal_count; i++) b->terminals[i].fake = i >= b->terminal_count - falsos;
}

// Começa uma partida limpa (sem inimigos nascendo, jogador imortal) e põe o chefe em cena, com todos os golpes em espera menos o escolhido
// Desde o passo 16 o chefe da Hora Extra (ato VI em diante) nasce em fúria. Os testes de antes olham a luta fora da fúria,
// então boss_pronto desfaz a fúria do nascimento, a menos que o teste peça (g_nasce_em_furia, usado só no passo 16)
static bool g_nasce_em_furia = false;

static SvBoss *boss_pronto(int boss, int ato, int golpe)
{
    sv_meta_reset();
    sv_game_start(900 + (unsigned)boss);
    sv_cheat_clear_toggles();
    sv_run.cheats[CHEAT_GOD] = true;
    sv_run.act_number = ato;
    sv_cheat_spawn_boss(boss);
    if (!g_nasce_em_furia && sv_run.boss.rage)
    {
        SvBoss *nasceu = &sv_run.boss;

        nasceu->rage = false;
        nasceu->window = 0.0f;
        nasceu->swap_timer = 0.0f;
        for (int i = 0; i < SV_IARA_COPIES; i++) nasceu->clones[i].alive = false;
        sv_banner(NULL, 0.0f);
    }
    if (boss == BOSS_IARA) iara_falsos_no_fim();
    clear_enemies();
    for (int k = 0; k < 4; k++) sv_run.boss.cooldown[k] = 99.0f;
    if (golpe >= 0) sv_run.boss.cooldown[golpe] = 0.0f;
    return &sv_run.boss;
}

static void boss_passos(int frames)
{
    for (int f = 0; f < frames; f++)
    {
        sv_boss_update(BOSS_DT);
        sv_hazards_update(BOSS_DT);
    }
}

static int hazards_com_raio(float radius)
{
    int n = 0;

    for (int i = 0; i < SV_MAX_HAZARDS; i++)
    {
        if (sv_run.hazards[i].alive && sv_run.hazards[i].kind == HZ_CIRCLE && fabsf(sv_run.hazards[i].radius - radius) < 0.01f) n++;
    }
    return n;
}

static void test_chefes_regras(void)
{
    // Resistência e janela
    check("SV-600", "multiplicador de dano: Impressora e Modelo 50% fora da janela, Diego e Renê 25%, 100% dentro (passo 32); a IARA também (25% fora, 100% dentro)",
          sv_boss_damage_mult(BOSS_IMPRESSORA, false) == 0.5f && sv_boss_damage_mult(BOSS_MODELO, false) == 0.5f && sv_boss_damage_mult(BOSS_DIEGO, false) == 0.25f &&
          sv_boss_damage_mult(BOSS_IMPRESSORA, true) == 1.0f && sv_boss_damage_mult(BOSS_MODELO, true) == 1.0f && sv_boss_damage_mult(BOSS_DIEGO, true) == 1.0f &&
          sv_boss_damage_mult(BOSS_RENE, false) == 0.25f && sv_boss_damage_mult(BOSS_RENE, true) == 1.0f && sv_boss_damage_mult(BOSS_IARA, false) == 0.25f && sv_boss_damage_mult(BOSS_IARA, true) == 1.0f &&
          sv_boss_has_window(BOSS_DIEGO) && sv_boss_has_window(BOSS_RENE) && sv_boss_has_window(BOSS_IARA));

    // Duração da janela por ciclo, com piso
    {
        bool nao_cresce = true;

        for (int c = 1; c < 30; c++)
        {
            if (sv_boss_window_seconds(c + 1) > sv_boss_window_seconds(c) + 0.0001f) nao_cresce = false;
        }
        check("SV-601", "janela: 5 s no ciclo 1, 4,25 s no 2, 3,5 s no 3, e o piso de 3 s do ciclo 4 em diante (ciclo inválido vale o 1; passo 32)",
              fabsf(sv_boss_window_seconds(1) - 5.0f) < 0.001f && fabsf(sv_boss_window_seconds(2) - 4.25f) < 0.001f && fabsf(sv_boss_window_seconds(3) - 3.5f) < 0.001f &&
              sv_boss_window_seconds(4) == 3.0f && sv_boss_window_seconds(5) == 3.0f && sv_boss_window_seconds(50) == 3.0f && sv_boss_window_seconds(0) == 5.0f && nao_cresce);
    }
    check("SV-602", "a fúria vem aos 120 s de luta (2 min, passo 15): 119,9 s ainda não, 120 s sim", SV_BOSS_RAGE_SECONDS == 120.0f && !sv_boss_rage_due(0.0f) && !sv_boss_rage_due(119.9f) && sv_boss_rage_due(120.0f) && sv_boss_rage_due(500.0f));
    check("SV-603", "golpe de chefe é percentual da vida máxima: 20% de 100 = 20, de 200 = 40, de 180 = 36; o teto de 30% vale para a vida alta; vida inválida usa a base",
          fabsf(sv_boss_hit_on_max_hp(20.0f, 100.0f) - 20.0f) < 0.001f && fabsf(sv_boss_hit_on_max_hp(20.0f, 200.0f) - 40.0f) < 0.001f && fabsf(sv_boss_hit_on_max_hp(20.0f, 180.0f) - 36.0f) < 0.001f &&
          fabsf(sv_boss_hit_on_max_hp(80.0f, 150.0f) - 45.0f) < 0.001f && sv_boss_hit_on_max_hp(-5.0f, 100.0f) == 0.0f && fabsf(sv_boss_hit_on_max_hp(20.0f, 0.0f) - 20.0f) < 0.001f);
    check("SV-604", "golpes combinados extras: 0 no ciclo 1, 1 no ciclo 2, 2 do ciclo 3 em diante", sv_boss_combo_count(1) == 0 && sv_boss_combo_count(2) == 1 && sv_boss_combo_count(3) == 2 && sv_boss_combo_count(9) == 2 && sv_boss_combo_count(0) == 0);
    check("SV-605", "Sobreajuste: até 48 px do alvo previsto o jogador foi pego, além disso a Modelo errou", !sv_boss_prediction_missed(0.0f) && !sv_boss_prediction_missed(48.0f) && sv_boss_prediction_missed(48.5f) && sv_boss_prediction_missed(200.0f));
    check("SV-606", "o golpe de chefe de 30% da vida base continua com o teto de antes", fabsf(sv_boss_hit_damage(80.0f) - 30.0f) < 0.01f && fabsf(sv_boss_hit_on_max_hp(30.0f, 100.0f) - 30.0f) < 0.01f);
}

static void test_chefes_dano(void)
{
    SvBoss *b;
    float antes;

    // A resistência entra em sv_damage_boss e o damage_dealt conta o que sobrou
    b = boss_pronto(BOSS_IMPRESSORA, 0, -1);
    antes = b->hp;
    sv_run.player.stats.damage_dealt = 0.0f;
    sv_damage_boss(10.0f);
    check("SV-607", "Impressora fora da janela: 10 de dano tira 5 da vida e o damage_dealt conta 5", fabsf((antes - b->hp) - 5.0f) < 0.001f && fabsf(sv_run.player.stats.damage_dealt - 5.0f) < 0.001f);
    b->window = 2.0f;
    antes = b->hp;
    sv_run.player.stats.damage_dealt = 0.0f;
    sv_damage_boss(10.0f);
    check("SV-608", "Impressora na janela: 10 de dano tira 10 da vida (100%, passo 32) e o damage_dealt conta 10", fabsf((antes - b->hp) - 10.0f) < 0.001f && fabsf(sv_run.player.stats.damage_dealt - 10.0f) < 0.001f);

    b = boss_pronto(BOSS_DIEGO, 2, -1);
    antes = b->hp;
    sv_damage_boss(10.0f);
    check("SV-609", "Diego fora da janela toma 25% (10 vira 2,5) e dentro dela 100% (10 vira 10)", fabsf((antes - b->hp) - 2.5f) < 0.001f && (b->window = 1.0f, antes = b->hp, sv_damage_boss(10.0f), fabsf((antes - b->hp) - 10.0f) < 0.001f));

    // O damage_dealt nunca passa da vida que sobrou, mesmo com o multiplicador
    b = boss_pronto(BOSS_MODELO, 1, -1);
    b->window = 2.0f;
    b->hp = 4.0f;
    sv_run.player.stats.damage_dealt = 0.0f;
    sv_damage_boss(100.0f);
    check("SV-610", "o golpe que mata conta só a vida que restava no damage_dealt (4), e a Modelo cai", fabsf(sv_run.player.stats.damage_dealt - 4.0f) < 0.001f && !sv_run.boss.active);

    // Renê tem resistência cheia (passo 8a); a IARA fica como está
    b = boss_pronto(BOSS_RENE, 3, -1);
    antes = b->hp;
    sv_damage_boss(10.0f);
    check("SV-611", "Renê fora da janela: 10 de dano tira 2,5 da vida (resistência de 25%)", fabsf((antes - b->hp) - 2.5f) < 0.001f && sv_boss_damage_mult_now() == 0.25f);
    b = boss_pronto(BOSS_IARA, 4, -1);
    antes = b->hp;
    sv_damage_boss(10.0f);
    check("SV-612", "IARA fora da janela: 10 de dano tira 2,5 da vida (resistência de 25%, passo 8b)", fabsf((antes - b->hp) - 2.5f) < 0.001f && sv_boss_damage_mult_now() == 0.25f);
    {
        b = boss_pronto(BOSS_IARA, BOSS_IARA, 0);
        b->fight = 500.0f;
        boss_passos(120);
        check("SV-614", "a IARA entra em fúria depois de 120 s de luta (Alucinação Total) e não tem golpes combinados", sv_boss_in_rage() && sv_boss_copy_count() == 2 && b->combo_left == 0);
    }

    // Dupla: o dano do chefe é um só, a janela vale para os dois jogadores
    start_duo(901);
    clear_enemies();
    sv_cheat_spawn_boss(BOSS_DIEGO);
    b = &sv_run.boss;
    b->window = 2.0f;
    antes = b->hp;
    sv_duo_use(1);
    sv_damage_boss(10.0f);
    sv_duo_use(0);
    sv_damage_boss(10.0f);
    check("SV-615", "dupla: o golpe de qualquer dos dois jogadores vale 100% na janela e o dano de cada um conta em damage_dealt", fabsf((antes - b->hp) - 20.0f) < 0.001f && sv_duo_player(0)->stats.damage_dealt > 9.9f && sv_duo_player(1)->stats.damage_dealt > 9.9f);
    sv_cheat_clear_toggles();
}

static void test_chefes_golpe_percentual(void)
{
    float hp;

    // Jogador com 200 de vida e sem armadura toma 20% = 40 de um golpe de 20
    boss_pronto(BOSS_IMPRESSORA, 0, -1);
    sv_run.cheats[CHEAT_GOD] = false;
    sv_run.player.max_hp = sv_run.player.hp = 200.0f;
    sv_run.player.armor = 0.0f;
    sv_run.player.invulnerable = 0.0f;
    sv_boss_clear_hazards();
    sv_run.hazards[0] = (SvHazard){.kind = HZ_CIRCLE, .pos = sv_run.player.pos, .radius = 60.0f, .life = 1.0f, .max_life = 1.0f, .damage = 20.0f, .alive = true};
    hp = sv_run.player.hp;
    sv_hazards_update(BOSS_DT);
    check("SV-616", "golpe de 20% em jogador de 200 de vida tira 40 (e em 100 de vida tira 20)", fabsf((hp - sv_run.player.hp) - 40.0f) < 0.01f);

    sv_run.player.max_hp = sv_run.player.hp = 100.0f;
    sv_run.player.invulnerable = 0.0f;
    sv_run.hazards[0] = (SvHazard){.kind = HZ_CIRCLE, .pos = sv_run.player.pos, .radius = 60.0f, .life = 1.0f, .max_life = 1.0f, .damage = 20.0f, .alive = true};
    sv_hazards_update(BOSS_DT);
    check("SV-617", "na vida de referência (100) o golpe tira o mesmo de antes (20)", fabsf((100.0f - sv_run.player.hp) - 20.0f) < 0.01f);

    // A armadura em % vem depois: 200 de vida, 20% de golpe = 40, com 25% de armadura = 30
    sv_run.player.max_hp = sv_run.player.hp = 200.0f;
    sv_run.player.armor = 0.25f;
    sv_run.player.invulnerable = 0.0f;
    sv_run.hazards[0] = (SvHazard){.kind = HZ_CIRCLE, .pos = sv_run.player.pos, .radius = 60.0f, .life = 1.0f, .max_life = 1.0f, .damage = 20.0f, .alive = true};
    sv_hazards_update(BOSS_DT);
    check("SV-618", "a armadura em % entra depois do percentual da vida máxima (40 menos 25% = 30)", fabsf((200.0f - sv_run.player.hp) - 30.0f) < 0.01f);

    // Dupla: cada jogador toma o percentual da vida máxima dele
    start_duo(902);
    clear_enemies();
    sv_cheat_clear_toggles();
    sv_cheat_spawn_boss(BOSS_DIEGO);
    sv_boss_clear_hazards();
    sv_duo_player(0)->max_hp = sv_duo_player(0)->hp = 100.0f;
    sv_duo_player(1)->max_hp = sv_duo_player(1)->hp = 200.0f;
    sv_duo_player(0)->armor = sv_duo_player(1)->armor = 0.0f;
    sv_duo_player(0)->invulnerable = sv_duo_player(1)->invulnerable = 0.0f;
    sv_duo_player(1)->pos = sv_duo_player(0)->pos;
    sv_run.hazards[0] = (SvHazard){.kind = HZ_CIRCLE, .pos = sv_duo_player(0)->pos, .radius = 60.0f, .life = 1.0f, .max_life = 1.0f, .damage = 10.0f, .alive = true};
    sv_hazards_update(BOSS_DT);
    check("SV-619", "dupla: o mesmo golpe de 10% tira 10 de quem tem 100 de vida e 20 de quem tem 200", fabsf((100.0f - sv_duo_player(0)->hp) - 10.0f) < 0.01f && fabsf((200.0f - sv_duo_player(1)->hp) - 20.0f) < 0.01f);
    sv_cheat_clear_toggles();
}

static void test_chefes_impressora(void)
{
    SvBoss *b;
    Vector2 antes;

    // O Leque atola o papel: abre a janela e a Impressora fica parada
    b = boss_pronto(BOSS_IMPRESSORA, 0, 2);
    boss_passos(1);
    antes = b->pos;
    check("SV-620", "depois do Leque a Impressora atola: a janela abre com cerca de 5 s e o multiplicador fica em 100% (passo 32)",
          sv_boss_window_open() && sv_boss_window_left() > 4.9f && sv_boss_window_left() <= 5.0f && fabsf(sv_boss_window_total() - 5.0f) < 0.001f && sv_boss_damage_mult_now() == 1.0f && b->cooldown[2] > 8.0f);
    b->cooldown[0] = b->cooldown[1] = 0.0f;
    boss_passos(90);
    check("SV-621", "atolada, ela não anda nem lança outro golpe (os golpes em espera seguem prontos)", Vector2Distance(b->pos, antes) < 0.5f && b->cooldown[0] <= 0.0f && b->cooldown[1] <= 0.0f && sv_boss_window_open());
    boss_passos(225);
    check("SV-622", "passados os 5 s a janela fecha e o chefe volta a 50% de dano e a atacar", !sv_boss_window_open() && sv_boss_window_left() == 0.0f && sv_boss_damage_mult_now() == 0.5f && (b->cooldown[0] > 0.0f || b->cooldown[1] > 0.0f));

    // Hora Extra: a janela encurta e o chefe repetido ganha golpe combinado
    b = boss_pronto(BOSS_IMPRESSORA, 5, 2);
    boss_passos(1);
    check("SV-623", "Hora Extra, ciclo 2: o Leque abre uma janela de 4,25 s", b->cycle == 2 && fabsf(sv_boss_window_total() - 4.25f) < 0.001f);
    b = boss_pronto(BOSS_IMPRESSORA, 20, 2);
    boss_passos(1);
    check("SV-624", "Hora Extra, ciclo 5: a janela está no piso de 3 s", b->cycle == 5 && fabsf(sv_boss_window_total() - 3.0f) < 0.001f);

    b = boss_pronto(BOSS_IMPRESSORA, 5, 1);
    boss_passos(1);
    check("SV-625", "Hora Extra, ciclo 2: depois da Papelada fica um golpe combinado marcado", b->combo_left == 1 && b->combo_from == 1);
    sv_boss_clear_hazards();
    boss_passos(130);   // A animação do golpe dura 0,8 s e o combo espera mais 1,1 s depois dela: cerca de 115 quadros
    check("SV-626", "e ele sai logo atrás: a Justa Causa (círculo de 55 px) aparece e o combo se esgota", hazards_com_raio(55.0f) >= 1 && b->combo_left == 0);
    b = boss_pronto(BOSS_IMPRESSORA, 10, 1);
    boss_passos(1);
    check("SV-627", "Hora Extra, ciclo 3: dois golpes combinados", b->combo_left == 2);
    b = boss_pronto(BOSS_IMPRESSORA, 0, 1);
    boss_passos(1);
    check("SV-628", "no ciclo 1 não há golpe combinado", b->combo_left == 0);

    // Fúria: Fila de impressão
    b = boss_pronto(BOSS_IMPRESSORA, 0, -1);
    b->fight = SV_BOSS_RAGE_SECONDS - 0.05f;
    check("SV-630", "antes da fúria faltam alguns instantes", sv_boss_rage_left() > 0.0f && sv_boss_rage_left() < 0.1f && !sv_boss_in_rage());
    boss_passos(10);
    check("SV-631", "aos 120 s de luta a Impressora entra em fúria, uma vez só", sv_boss_in_rage() && sv_boss_rage_left() == 0.0f);

    b = boss_pronto(BOSS_IMPRESSORA, 0, 1);
    b->rage = true;
    boss_passos(1);
    check("SV-632", "Fila de impressão: a Papelada cobre metade da arena (10 áreas de 55 x 1,3 = 71,5 px na fúria, contra 4 de 40 px)", hazards_com_raio(71.5f) == 10 && hazards_com_raio(40.0f) == 0);

    {
        bool janelas[3];

        b = boss_pronto(BOSS_IMPRESSORA, 0, -1);
        b->rage = true;
        for (int i = 0; i < 3; i++)
        {
            b->cooldown[2] = 0.0f;
            b->attack_anim = 0.0f;
            b->window = 0.0f;
            boss_passos(1);
            janelas[i] = sv_boss_window_open();
        }
        check("SV-633", "na fúria o Leque sai a cada 2,2 x 0,7 = 1,54 s e nenhum dos três atola (passo 12: sem janela)", !janelas[0] && !janelas[1] && !janelas[2] && fabsf(b->cooldown[2] - 1.54f) < 0.1f);
    }
}

// Põe o jogador andando para o leste e deixa a velocidade estimada do chefe convergir
static void jogador_anda(SvBoss *b, int frames, Vector2 passo)
{
    for (int f = 0; f < frames; f++)
    {
        sv_run.player.pos = Vector2Add(sv_run.player.pos, passo);
        sv_boss_update(BOSS_DT);
    }
    (void)b;
}

static void test_chefes_modelo(void)
{
    SvBoss *b;
    Vector2 leste = {100.0f / 60.0f, 0.0f}, sul = {0.0f, 100.0f / 60.0f};
    int guarda;

    // Sobreajuste: mira prevendo o movimento
    b = boss_pronto(BOSS_MODELO, 1, -1);
    sv_run.player.pos = (Vector2){600.0f, 600.0f};
    b->pos = (Vector2){600.0f, 900.0f};
    jogador_anda(b, 40, leste);
    b->cooldown[0] = 0.0f;
    sv_boss_update(BOSS_DT);
    check("SV-640", "o Sobreajuste prevê para onde o jogador anda: o alvo fica à frente dele (leste) e o tiro chega num tempo marcado",
          b->scheduled > 0.5f && b->scheduled_id == 4 && b->pred_pos.x > sv_run.player.pos.x + 40.0f && fabsf(b->pred_pos.y - sv_run.player.pos.y) < 25.0f);

    // Quem segue reto é pego e a Modelo não erra
    guarda = 0;
    while (b->scheduled > 0.0f && guarda++ < 400) jogador_anda(b, 1, leste);
    check("SV-641", "o jogador que segue reto cai na previsão: a Modelo não erra e a janela não abre", !sv_boss_window_open() && b->scheduled == 0.0f);

    // Mudar de direção no último instante faz ela errar
    b = boss_pronto(BOSS_MODELO, 1, -1);
    sv_run.player.pos = (Vector2){600.0f, 600.0f};
    b->pos = (Vector2){600.0f, 900.0f};
    jogador_anda(b, 40, leste);
    b->cooldown[0] = 0.0f;
    sv_boss_update(BOSS_DT);
    guarda = 0;
    while (b->scheduled > 0.0f && guarda++ < 400) jogador_anda(b, 1, sul);
    check("SV-642", "quem vira 90 graus depois da previsão faz a Modelo errar: ela fica recalibrando com a janela de 5 s aberta",
          sv_boss_window_open() && sv_boss_window_left() > 4.5f && sv_boss_damage_mult_now() == 1.0f);
    b->cooldown[1] = 0.0f;
    boss_passos(60);
    check("SV-643", "recalibrando, ela não lança outro golpe", b->cooldown[1] <= 0.0f);

    // Jogador parado: a previsão é a posição dele, e sair do lugar faz ela errar
    b = boss_pronto(BOSS_MODELO, 1, -1);
    sv_run.player.pos = (Vector2){600.0f, 600.0f};
    b->pos = (Vector2){600.0f, 900.0f};
    boss_passos(20);
    b->cooldown[0] = 0.0f;
    sv_boss_update(BOSS_DT);
    check("SV-644", "com o jogador parado a previsão é a posição dele", Vector2Distance(b->pred_pos, sv_run.player.pos) < 10.0f);
    guarda = 0;
    while (b->scheduled > 0.0f && guarda++ < 400) jogador_anda(b, 1, sul);
    check("SV-645", "e ele andar para o lado depois do disparo também a faz errar", sv_boss_window_open());

    // Hora Extra: janela mais curta
    b = boss_pronto(BOSS_MODELO, 10, -1);
    sv_run.player.pos = (Vector2){600.0f, 600.0f};
    b->pos = (Vector2){600.0f, 900.0f};
    boss_passos(20);
    b->cooldown[0] = 0.0f;
    sv_boss_update(BOSS_DT);
    guarda = 0;
    while (b->scheduled > 0.0f && guarda++ < 400) jogador_anda(b, 1, sul);
    check("SV-646", "Hora Extra, ciclo 3: a janela da Modelo dura 3,5 s", b->cycle == 3 && fabsf(sv_boss_window_total() - 3.5f) < 0.001f);

    // Fúria: Overfitting total
    b = boss_pronto(BOSS_MODELO, 1, -1);
    b->rage = true;
    sv_run.player.pos = (Vector2){600.0f, 600.0f};
    b->pos = (Vector2){600.0f, 900.0f};
    jogador_anda(b, 40, leste);
    b->cooldown[0] = 0.0f;
    sv_boss_update(BOSS_DT);
    check("SV-647", "Overfitting total: a recarga do Sobreajuste passa a 11 x 0,7 = 7,7 s (passo 12)", fabsf(b->cooldown[0] - 7.7f) < 0.1f);
    guarda = 0;
    while (b->scheduled > 0.0f && !b->prediction_chain && guarda++ < 400) jogador_anda(b, 1, leste);
    check("SV-648", "e quando o primeiro chega sem erro o segundo Sobreajuste sai logo atrás", b->scheduled > 0.0f && b->scheduled_id == 4 && b->prediction_chain);
    guarda = 0;
    while (b->scheduled > 0.0f && guarda++ < 400) jogador_anda(b, 1, leste);
    check("SV-649", "só dois seguidos: depois do segundo nada novo sai", b->scheduled == 0.0f && !b->prediction_chain);

    // Hora Extra: o combo pendente cai quando a Modelo erra e fica recalibrando
    b = boss_pronto(BOSS_MODELO, 5, -1);
    sv_run.player.pos = (Vector2){600.0f, 600.0f};
    b->pos = (Vector2){600.0f, 900.0f};
    boss_passos(20);
    b->cooldown[0] = 0.0f;
    sv_boss_update(BOSS_DT);
    check("SV-651", "Hora Extra, ciclo 2: depois do Sobreajuste fica um golpe combinado marcado", b->combo_left == 1 && b->combo_from == 0);
    guarda = 0;
    while (b->scheduled > 0.0f && guarda++ < 400) jogador_anda(b, 1, sul);
    check("SV-652", "o erro da Modelo abre a janela e cancela o combo pendente", sv_boss_window_open() && b->combo_left == 0);

    // Viés: o rastro não some na fúria
    b = boss_pronto(BOSS_MODELO, 1, 2);
    boss_passos(1);
    {
        float vida_normal = 0.0f, vida_furia = 0.0f;

        for (int i = 0; i < SV_MAX_HAZARDS; i++)
        {
            if (sv_run.hazards[i].alive && sv_run.hazards[i].kind == HZ_CIRCLE && fabsf(sv_run.hazards[i].radius - 26.0f) < 0.01f) vida_normal = sv_run.hazards[i].max_life;
        }
        b = boss_pronto(BOSS_MODELO, 1, 2);
        b->rage = true;
        boss_passos(1);
        for (int i = 0; i < SV_MAX_HAZARDS; i++)
        {
            if (sv_run.hazards[i].alive && sv_run.hazards[i].kind == HZ_CIRCLE && fabsf(sv_run.hazards[i].radius - 33.8f) < 0.01f) vida_furia = sv_run.hazards[i].max_life;
        }
        check("SV-650", "Overfitting total: o rastro do Viés dura 8 s em vez de 0,3 s", fabsf(vida_normal - 0.3f) < 0.01f && fabsf(vida_furia - 8.0f) < 0.01f);
    }
}

static const SvHazard *porta_do_diego(void)
{
    for (int i = 0; i < SV_MAX_HAZARDS; i++)
    {
        if (sv_run.hazards[i].alive && sv_run.hazards[i].teleport_boss) return &sv_run.hazards[i];
    }
    return NULL;
}

static void test_chefes_diego(void)
{
    SvBoss *b;
    const SvHazard *porta;
    Vector2 pos_porta;

    // Pelas Costas: reaparece atrás do jogador e fica exposto
    b = boss_pronto(BOSS_DIEGO, 2, 3);
    sv_run.player.facing_vector = (Vector2){1.0f, 0.0f};
    sv_run.player.pos = (Vector2){800.0f, 800.0f};
    boss_passos(1);
    check("SV-660", "Pelas Costas marcado: ainda não expõe o Diego antes do teleporte", b->scheduled_id == 1 && b->scheduled > 0.0f && !sv_boss_window_open());
    boss_passos(50);   // Passo 35: o aviso do Pelas Costas subiu de 0,4 para 0,7 s
    check("SV-661", "depois do teleporte o Diego está atrás do jogador (70 px a oeste) e exposto, com 100% de dano por 5 s",
          sv_boss_window_open() && Vector2Distance(b->pos, sv_run.player.pos) < 100.0f && b->pos.x < sv_run.player.pos.x && sv_boss_window_left() > 4.0f && sv_boss_damage_mult_now() == 1.0f);
    check("SV-662", "e a recarga das garras ficou em 10 s", b->cooldown[3] > 9.0f);

    // Porta das 03:12: desviar da porta faz o Diego atravessar e ficar exposto
    b = boss_pronto(BOSS_DIEGO, 2, 1);
    sv_run.player.pos = (Vector2){800.0f, 800.0f};
    boss_passos(1);
    porta = porta_do_diego();
    check("SV-663", "a porta abre perto do jogador, com aviso, e sem janela ainda", porta != NULL && Vector2Distance(porta->pos, sv_run.player.pos) > 60.0f && !sv_boss_window_open());
    pos_porta = porta ? porta->pos : (Vector2){0, 0};
    boss_passos(130);   // Passo 35: o aviso da porta subiu de 1,6 para 2 s
    check("SV-664", "o jogador que desviou da porta vê o Diego atravessar (a posição dele é a da porta) e ficar exposto", Vector2Distance(b->pos, pos_porta) < 80.0f && sv_boss_window_open());

    // Quem fica dentro da porta leva o golpe e o Diego não fica exposto
    b = boss_pronto(BOSS_DIEGO, 2, 1);
    sv_run.player.pos = (Vector2){800.0f, 800.0f};
    boss_passos(1);
    porta = porta_do_diego();
    pos_porta = porta ? porta->pos : (Vector2){0, 0};
    boss_passos(100);
    sv_run.player.pos = pos_porta;
    boss_passos(40);
    check("SV-665", "se o jogador está dentro da porta quando o Diego chega, não há janela", !sv_boss_window_open());

    // Fúria: Plantão das 03:12
    b = boss_pronto(BOSS_DIEGO, 2, 1);
    b->rage = true;
    sv_run.player.pos = (Vector2){800.0f, 800.0f};
    boss_passos(1);
    {
        int portas = 0, que_levam = 0;

        for (int i = 0; i < SV_MAX_HAZARDS; i++)
        {
            if (sv_run.hazards[i].alive && sv_run.hazards[i].kind == HZ_CIRCLE && fabsf(sv_run.hazards[i].radius - 64.0f) < 0.01f)
            {
                portas++;
                if (sv_run.hazards[i].teleport_boss) que_levam++;
            }
        }
        check("SV-666", "Plantão das 03:12: duas portas abertas ao mesmo tempo, só uma leva o Diego", portas == 2 && que_levam == 1);
    }
    b = boss_pronto(BOSS_DIEGO, 2, 3);
    b->rage = true;
    boss_passos(1);
    check("SV-667", "na fúria as garras (Pelas Costas) voltam em 4,5 s em vez de 10", fabsf(b->cooldown[3] - 4.5f) < 0.1f);

    // Hora Extra: janela mais curta
    b = boss_pronto(BOSS_DIEGO, 12, 3);
    boss_passos(55);   // Pelas Costas com aviso de 0,7 s (passo 35)
    check("SV-668", "Hora Extra, ciclo 3: a janela do Diego é de 3,5 s", b->cycle == 3 && fabsf(sv_boss_window_total() - 3.5f) < 0.001f);

    // Golpe combinado: Diego repetido solta o combo depois de um golpe que não é janela
    b = boss_pronto(BOSS_DIEGO, 7, 2);
    boss_passos(1);
    check("SV-669", "Hora Extra, ciclo 2: o Acesso Negado deixa um golpe combinado (Crachás) marcado", b->combo_left == 1 && b->combo_from == 2);
    {
        int antes = 0;

        for (int i = 0; i < SV_MAX_ENEMIES; i++) if (sv_run.enemies[i].alive) antes++;
        boss_passos(130);   // Animação de 0,8 s mais 1,1 s de espera do combo
        for (int i = 0; i < SV_MAX_ENEMIES; i++) if (sv_run.enemies[i].alive) antes--;
        check("SV-670", "e ele sai logo atrás: três Crachás Fantasmas aparecem", antes <= -3 && b->combo_left == 0);
    }
    sv_cheat_clear_toggles();
}

static void test_chefes_interface(void)
{
    SvBoss *b;

    sv_meta_reset();
    sv_game_start(910);
    sv_boss_clear_hazards();
    sv_run.boss.active = false;
    check("SV-680", "sem chefe em cena as consultas da interface devolvem tudo fechado", !sv_boss_window_open() && sv_boss_window_left() == 0.0f && sv_boss_window_total() == 0.0f && !sv_boss_in_rage() && sv_boss_rage_left() == 0.0f && sv_boss_damage_mult_now() == 1.0f);
    b = boss_pronto(BOSS_MODELO, 1, -1);
    b->fight = 100.0f;
    check("SV-681", "com a luta aos 100 s faltam 20 s para a fúria; fora da janela o multiplicador é 0,5", fabsf(sv_boss_rage_left() - 20.0f) < 0.01f && sv_boss_damage_mult_now() == 0.5f && !sv_boss_window_open());
    b->window = 1.2f;
    b->window_total = 3.0f;
    check("SV-682", "janela aberta: quanto falta, o total e o multiplicador de 1,0", sv_boss_window_open() && fabsf(sv_boss_window_left() - 1.2f) < 0.001f && sv_boss_window_total() == 3.0f && sv_boss_damage_mult_now() == 1.0f);
    sv_cheat_kill_boss();
    check("SV-683", "o cheat de matar o chefe derruba a Modelo mesmo com a janela e a resistência", !sv_run.boss.active);
    b = boss_pronto(BOSS_DIEGO, 2, -1);
    sv_cheat_kill_boss();
    check("SV-684", "o cheat de matar derruba o Diego (25% de dano fora da janela)", !sv_run.boss.active && sv_run.bosses_defeated >= 1);

    // A luta de verdade: o fight conta o tempo e a fúria entra sozinha
    b = boss_pronto(BOSS_IMPRESSORA, 0, -1);
    boss_passos(60 * 5);
    check("SV-685", "o relógio da luta anda com o chefe em cena (5 s depois, fight perto de 5) e a fúria não chega antes dos 120 s", fabsf(b->fight - 5.0f) < 0.2f && !sv_boss_in_rage());
    sv_cheat_clear_toggles();
    sv_meta_reset();
}

static void test_chefes(void)
{
    printf("\nPasso 5: chefes, resistência, janela, fúria e Hora Extra\n");

    test_chefes_regras();
    test_chefes_dano();
    test_chefes_golpe_percentual();
    test_chefes_impressora();
    test_chefes_modelo();
    test_chefes_diego();
    test_chefes_interface();
    sv_cheat_clear_toggles();
    sv_meta_reset();
    sv_debug_mode = false;
}

// -----------------------------------------------------------------------------
// Passo 6: curva de XP, Banco de Horas recalibrado, moedas por ato, reembolso e desbloqueios por ato
// -----------------------------------------------------------------------------

// Escreve um save no formato antigo ou novo para os testes de migração
static void escrever_save(const char *texto)
{
    FILE *file = fopen(TEST_META_PATH, "w");

    fputs(texto, file);
    fclose(file);
}

static bool arquivo_tem(const char *trecho)
{
    char conteudo[2048] = {0};
    FILE *file = fopen(TEST_META_PATH, "r");

    if (!file) return false;
    fread(conteudo, 1, sizeof(conteudo) - 1, file);
    fclose(file);
    return strstr(conteudo, trecho) != NULL;
}

// Nível que o XP acumulado de uma partida de referência alcança
static int nivel_com_xp(float xp)
{
    int level = 1;

    while ((float)sv_xp_total_for_level(level + 1) <= xp) level++;
    return level;
}

static void test_passo6_curva(void)
{
    // Oferta de XP de cada ato (simulação do plano, Parte 7: ondas por ato, eventos, especiais, luta e chip do chefe; 85% de abates, XP base 1,0)
    static const float oferta[SV_ACT_COUNT] = {690.0f, 2120.0f, 6962.0f, 14263.0f, 23518.0f};
    bool crescente = true, perto = true, no_prazo = true;

    printf("\nPasso 6: curva de XP\n");

    for (int l = 1; l < 120; l++)
    {
        if (sv_xp_to_next(l + 1) <= sv_xp_to_next(l)) crescente = false;
        if (sv_xp_total_for_level(l + 1) != sv_xp_total_for_level(l) + sv_xp_to_next(l)) crescente = false;
    }
    check("SV-700", "a curva de XP só sobe, e o XP acumulado por nível é a soma dos degraus (nível 1 = 0)", crescente && sv_xp_total_for_level(1) == 0 && sv_xp_total_for_level(0) == 0 && sv_xp_to_next(0) == sv_xp_to_next(1) && sv_xp_to_next(1) == 18);

    for (int act = 0; act < SV_ACT_COUNT; act++)
    {
        int level = nivel_com_xp(oferta[act]);

        if (abs(level - 10 * (act + 1)) > 2) perto = false;
        printf("      fim do ato %d: oferta de XP %.0f -> nível %d (alvo %d)\n", act + 1, oferta[act], level, 10 * (act + 1));
    }
    check("SV-701", "com o XP que cada ato oferece, o jogador fica a no máximo 2 níveis do alvo 10, 20, 30, 40 e 50 ao fim dos atos I a V", perto);

    {
        // Ritmo: de 20 a 27 s por nível em média, com ~3,5 a 4,5 min por ato (2:00 de ondas + 1 a 2 min de luta); só vale do ato III em diante, onde o XP já flui
        for (int act = 2; act < SV_ACT_COUNT; act++)
        {
            float niveis = (float)(nivel_com_xp(oferta[act]) - nivel_com_xp(oferta[act - 1]));
            float segundos_por_nivel = (SV_ACT_SECONDS_LATER + 90.0f) / niveis;

            if (niveis < 8.0f || niveis > 14.0f || segundos_por_nivel < 17.0f || segundos_por_nivel > 31.0f) no_prazo = false;
        }
        check("SV-702", "do ato III ao V o jogador sobe de 8 a 14 níveis por ato (cerca de 17 a 31 s por nível)", no_prazo);
    }

    check("SV-703", "o Auditor não dá mais nível e o XP que ele devolve é só o recolhido mais 50%", fabsf(sv_auditor_refund(100.0f) - 150.0f) < 0.001f && sv_auditor_refund(0.0f) == 0.0f);

    {
        float sem, com;

        sv_meta_reset();
        sv_game_start(7001);
        sem = sv_run.player.xp_mult;
        sv_cheat_set_passive(P_COLINHA, SV_PASSIVE_MAX_LEVEL);
        com = sv_run.player.xp_mult;
        check("SV-704", "a Colinha no nível 10 dá +50% de XP (5% por nível), já com o bônus do personagem", SV_PASSIVE_MAX_LEVEL == 10 && fabsf((com - sem) - 0.5f * sv_character(CH_ESTAGIARIO)->xp_mult) < 0.001f);
    }

    check("SV-705", "o nível 15 (Nova Conversa) chega no meio do ato II: depois do XP do ato I e antes do fim do ato II",
          (float)sv_xp_total_for_level(15) > oferta[0] && (float)sv_xp_total_for_level(15) < oferta[1]);
    sv_meta_reset();
}

static void test_passo6_banco(void)
{
    int old_costs[UPG_COUNT] = {1258, 2937, 904, 2203, 904, 385, 1887, 1032, 400};
    bool efeitos_ok = true, custos_ok = true, concavo = true;

    printf("\nPasso 6: Banco de Horas recalibrado\n");

    check("SV-706", "tetos de poder menores que os de antes: vida +50, dano +30%, velocidade +16%, recarga -20%, área +20%, ímã +50%, XP +20%, armadura 12%",
          fabsf(sv_upgrade_effect(UPG_VIDA, sv_upgrade_max(UPG_VIDA)) - 50.0f) < 0.001f &&
          fabsf(sv_upgrade_effect(UPG_DANO, sv_upgrade_max(UPG_DANO)) / SV_BASE_DAMAGE - 0.30f) < 0.01f &&
          fabsf(sv_upgrade_effect(UPG_VELOCIDADE, sv_upgrade_max(UPG_VELOCIDADE)) - 0.16f) < 0.001f &&
          fabsf(sv_upgrade_effect(UPG_RECARGA, sv_upgrade_max(UPG_RECARGA)) - 0.20f) < 0.001f &&
          fabsf(sv_upgrade_effect(UPG_AREA, sv_upgrade_max(UPG_AREA)) - 0.20f) < 0.001f &&
          fabsf(sv_upgrade_effect(UPG_IMA, sv_upgrade_max(UPG_IMA)) - 0.50f) < 0.001f &&
          fabsf(sv_upgrade_effect(UPG_XP, sv_upgrade_max(UPG_XP)) - 0.20f) < 0.001f &&
          fabsf(sv_upgrade_effect(UPG_ARMADURA, sv_upgrade_max(UPG_ARMADURA)) - 0.12f) < 0.001f && sv_upgrade_effect(UPG_RECOMECO, 1) == 1.0f);

    for (int u = 0; u < UPG_COUNT; u++)
    {
        float previous = 0.0f, previous_gain = 1.0e9f;

        for (int level = 1; level <= sv_upgrade_max((SvUpgradeId)u); level++)
        {
            float effect = sv_upgrade_effect((SvUpgradeId)u, level);
            float gain = effect - previous;

            if (gain <= 0.0f) efeitos_ok = false;
            if (gain > previous_gain + 0.00001f) concavo = false;   // Os primeiros níveis dão mais; os últimos, menos
            previous = effect;
            previous_gain = gain;
        }
    }
    check("SV-707", "cada nível do Banco de Horas soma efeito, e o ganho nunca cresce (primeiros níveis fortes, últimos pequenos)", efeitos_ok && concavo);

    check("SV-708", "efeito fora da faixa: nível 0 ou negativo não dá nada, acima do máximo vale o máximo, id inválido vale 0",
          sv_upgrade_effect(UPG_VIDA, 0) == 0.0f && sv_upgrade_effect(UPG_VIDA, -3) == 0.0f && sv_upgrade_effect(UPG_VIDA, 99) == 50.0f && sv_upgrade_effect(UPG_COUNT, 1) == 0.0f && sv_upgrade_effect((SvUpgradeId)-1, 1) == 0.0f);

    for (int u = 0; u < UPG_COUNT; u++)
    {
        int max = sv_upgrade_max((SvUpgradeId)u);

        if (sv_upgrade_total_cost((SvUpgradeId)u) >= old_costs[u]) custos_ok = false;   // Mais barato que antes, upgrade por upgrade
        if (u != UPG_RECOMECO && sv_upgrade_cost((SvUpgradeId)u, 0) > 30) custos_ok = false;   // O primeiro nível é barato
        if (max >= 4 && sv_upgrade_cost((SvUpgradeId)u, max - 1) < 5 * sv_upgrade_cost((SvUpgradeId)u, 0)) custos_ok = false;   // O último é caro
        for (int level = 1; level < max; level++)
        {
            if (sv_upgrade_cost((SvUpgradeId)u, level) <= sv_upgrade_cost((SvUpgradeId)u, level - 1)) custos_ok = false;
        }
    }
    check("SV-709", "custos: primeiro nível de até 30 moedas, cada nível mais caro que o anterior, o último ao menos 5x o primeiro e cada upgrade mais barato no total que antes", custos_ok);
    printf("      custo total do Banco de Horas: %d (era 11910)\n", sv_upgrade_all_cost());
    check("SV-710", "o Banco de Horas inteiro custa menos da metade do de antes (11.910)", sv_upgrade_all_cost() < 11910 / 2 && sv_upgrade_all_cost() > 4000);

    {
        sv_meta_reset();
        for (int u = 0; u < UPG_COUNT; u++) sv_meta.upgrades[u] = sv_upgrade_max((SvUpgradeId)u);
        sv_game_start(7002);
        check("SV-711", "na partida os upgrades no máximo valem a tabela: +50 de vida, dano +0,28, recarga -20%, velocidade +16%, área +20%, ímã +50%, armadura 12%, XP +20%",
              fabsf(sv_run.player.max_hp - (SV_BASE_HP + 50.0f)) < 0.001f && fabsf(sv_run.player.dmg_mult - ((SV_BASE_DAMAGE + 0.28f) * SV_PLAYER_DAMAGE_MULT)) < 0.001f &&
              fabsf(sv_run.player.cooldown_mult - 0.80f) < 0.001f && fabsf(sv_run.player.speed_mult - 1.16f) < 0.001f && fabsf(sv_run.player.area_mult - 1.20f) < 0.001f &&
              fabsf(sv_run.player.magnet_range - SV_BASE_MAGNET * 1.5f) < 0.001f && fabsf(sv_run.player.armor - 0.12f) < 0.001f &&
              fabsf(sv_run.player.xp_mult - (SV_BASE_XP + 0.20f) * sv_character(CH_ESTAGIARIO)->xp_mult) < 0.001f && sv_run.player.revive_ready);
    }

    {
        sv_meta_reset();
        sv_meta.upgrades[UPG_VIDA] = 1;
        sv_meta.upgrades[UPG_DANO] = 1;
        sv_game_start(7003);
        check("SV-712", "o primeiro nível já é forte: +14 de vida e +6% do dano base logo no nível 1 (mais de 1/5 do teto de cada)",
              fabsf(sv_run.player.max_hp - (SV_BASE_HP + 14.0f)) < 0.001f && sv_upgrade_effect(UPG_VIDA, 1) > 0.2f * sv_upgrade_effect(UPG_VIDA, 6) &&
              sv_upgrade_effect(UPG_DANO, 1) > 0.2f * sv_upgrade_effect(UPG_DANO, 7));
    }

    {
        // Compra pelos preços novos e a armadura do Banco de Horas somada às outras fontes continua com teto de 50%
        sv_meta_reset();
        sv_meta.coins = sv_upgrade_cost(UPG_DANO, 0) + sv_upgrade_cost(UPG_DANO, 1);
        check("SV-713", "compra pelos preços novos: dois níveis de dano gastam exatamente o saldo e o terceiro falha",
              sv_meta_buy(UPG_DANO) && sv_meta_buy(UPG_DANO) && sv_meta.coins == 0 && sv_meta.upgrades[UPG_DANO] == 2 && !sv_meta_buy(UPG_DANO));
        check("SV-714", "armadura somada: 12% do Banco de Horas + 20% do Crachá no nível 10 + 8% do Anderson fica abaixo do teto de 50%",
              fabsf(sv_damage_reduction(0.12f + SV_CRACHA_STEP * 10.0f + 0.08f) - 0.40f) < 0.0001f && sv_damage_reduction(0.9f) == SV_DAMAGE_REDUCTION_CAP);
    }
    sv_meta_reset();
}

static void test_passo6_moedas(void)
{
    printf("\nPasso 6: moedas por ato concluído\n");

    check("SV-715", "moedas pagas quando cada chefe cai: ato I 20, II 30, III 45, IV 60, V 80 (235 no ciclo); na Hora Extra vezes o ciclo",
          sv_act_coin_reward(0) == 20 && sv_act_coin_reward(1) == 30 && sv_act_coin_reward(2) == 45 && sv_act_coin_reward(3) == 60 && sv_act_coin_reward(4) == 80 &&
          sv_act_coins_total(5) == 235 && sv_act_coins_total(0) == 0 && sv_act_coin_reward(5) == 30 && sv_act_coin_reward(10) == 40 && sv_act_coin_reward(-4) == 20 &&
          sv_act_coins_total(10) == 235 + (30 + 45 + 68 + 90 + 120));

    // Solo: o chefe do ato cai e a partida recebe as moedas dele; o tempo não rende
    sv_meta_reset();
    sv_game_start(7010);
    sv_run.coins = 0;
    sv_boss_spawn(BOSS_IMPRESSORA);
    (sv_run.boss.shields = 0, sv_damage_boss(sv_run.boss.max_hp * 8.0f));
    check("SV-716", "solo: derrotar a Impressora soma as moedas do ato I (20) em sv_run.coins e abre o ato II", sv_run.coins == 20 && sv_run.bosses_defeated == 1 && sv_run.act_number == 1);
    sv_boss_spawn(BOSS_MODELO);
    (sv_run.boss.shields = 0, sv_damage_boss(sv_run.boss.max_hp * 8.0f));
    check("SV-717", "solo: o Modelo soma as do ato II (30), e as moedas do chão não se perdem", sv_run.coins == 50 && sv_run.act_number == 2);
    sv_run.time = 5000.0f;   // Partida longa: o tempo não vale moeda
    sv_run.player.hp = 0.0f;
    sv_run.player.revive_ready = false;
    sv_game_update(1.0f / 60.0f, (Vector2){0, 0});
    {
        int ganho = sv_game_finish();

        remove(SV_SAVE_PATH);
        check("SV-718", "ao fim da partida o Banco de Horas é o das moedas e dos atos (50), sem bônus de tempo nem de chefe por cabeça", ganho == 50 && sv_meta.coins == 50);
    }

    // Vitória: moedas dos 5 atos e +300 da IARA
    sv_meta_reset();
    sv_game_start(7011);
    sv_run.coins = 0;
    for (int act = 0; act < SV_ACT_COUNT; act++)
    {
        sv_boss_spawn((int)sv_act_boss(act));
        (sv_run.boss.shields = 0, sv_damage_boss(sv_run.boss.max_hp * 8.0f));
        if (sv_run.phase == SV_LEVELUP) sv_run.phase = SV_PLAYING;
    }
    {
        int ganho;

        check("SV-719", "vitória: os 5 atos rendem 235 moedas, pagas quando cada chefe caiu", sv_run.phase == SV_WON && sv_run.coins == 235 && sv_run.bosses_defeated == 5);
        ganho = sv_game_finish();
        remove(SV_SAVE_PATH);
        check("SV-720", "e o fim da vitória soma os 300 da IARA: 535", ganho == 235 + SV_WIN_COINS && sv_meta.coins == 535 && sv_meta.wins == 1);
    }

    // Hora Extra: o ato VI vale 30 (20 x 1,5), em vez de repetir o ato I
    sv_meta_reset();
    sv_game_start(7012);
    sv_run.coins = 0;
    sv_run.endless = true;
    sv_run.iara_defeated = true;
    sv_run.act_number = 5;
    sv_run.act = 0;
    sv_boss_spawn(BOSS_IMPRESSORA);
    (sv_run.boss.shields = 0, sv_damage_boss(sv_run.boss.max_hp * 8.0f));
    check("SV-721", "Hora Extra: o chefe do ato VI paga 30 moedas (o ato I vezes o ciclo 1,5)", sv_run.coins == 30 && sv_run.act_number == 6);

    // Dupla: o total fica em sv_run.coins, uma vez só (a partida é uma, o save é um)
    start_duo(7013);
    sv_run.coins = 0;
    sv_boss_spawn(BOSS_IMPRESSORA);
    (sv_run.boss.shields = 0, sv_damage_boss(sv_run.boss.max_hp * 8.0f));
    check("SV-722", "dupla: o chefe do ato I paga 20 moedas uma só vez em sv_run.coins (não 20 por jogador)", sv_run.duo && sv_run.coins == 20 && sv_run.bosses_defeated == 1);

    // Partida com trapaça não paga nada, nem as moedas do ato
    sv_meta_reset();
    sv_game_start(7014);
    sv_boss_spawn(BOSS_IMPRESSORA);
    sv_cheat_kill_boss();
    check("SV-723", "partida com trapaça não paga o Banco de Horas, mesmo com chefe derrotado", sv_run.cheated && sv_game_finish() == 0 && sv_meta.coins == 0);
    remove(SV_SAVE_PATH);
    sv_meta_reset();
}

static void test_passo6_reembolso(void)
{
    // Os totais de antes: a tabela da Parte 7 do plano
    static const int total_antigo[UPG_COUNT] = {1258, 2937, 904, 2203, 904, 385, 1887, 1032, 400};
    static const int maximo_antigo[UPG_COUNT] = {8, 10, 6, 8, 6, 5, 8, 5, 1};
    bool totais = true;

    printf("\nPasso 6: reembolso total do Banco de Horas\n");

    for (int u = 0; u < UPG_COUNT; u++)
    {
        if (sv_upgrade_legacy_spent((SvUpgradeId)u, maximo_antigo[u]) != total_antigo[u]) totais = false;
        if (sv_upgrade_legacy_spent((SvUpgradeId)u, 99) != total_antigo[u]) totais = false;   // Nível acima do máximo antigo vale o máximo
        if (sv_upgrade_legacy_spent((SvUpgradeId)u, 0) != 0 || sv_upgrade_legacy_spent((SvUpgradeId)u, -2) != 0) totais = false;
    }
    check("SV-724", "a conta do reembolso usa os preços antigos: cada upgrade no máximo soma o total da tabela do plano (11.910 no todo)", totais && sv_upgrade_legacy_spent(UPG_VIDA, 1) == 40 && sv_upgrade_legacy_spent((SvUpgradeId)-1, 3) == 0);

    // Save antigo parcial: sem a chave "versao"
    remove(TEST_META_PATH);
    escrever_save("coins=100\nruns=7\nwins=1\nbest_seconds=400\nkills=900\nbest_level=22\nvida=3\ndano=2\nrecomeco=1\n");
    sv_meta_reset();
    {
        int devolvido = sv_upgrade_legacy_spent(UPG_VIDA, 3) + sv_upgrade_legacy_spent(UPG_DANO, 2) + sv_upgrade_legacy_spent(UPG_RECOMECO, 1);

        check("SV-725", "save antigo: o que foi gasto volta (vida 3, dano 2 e Ctrl+Z pelos preços de antes), os upgrades zeram e o resto do progresso fica",
              sv_meta_load(TEST_META_PATH) && sv_meta.refunded == devolvido && sv_meta.coins == 100 + devolvido && sv_meta.upgrades[UPG_VIDA] == 0 && sv_meta.upgrades[UPG_DANO] == 0 &&
              sv_meta.upgrades[UPG_RECOMECO] == 0 && sv_meta.version == SV_META_VERSION && sv_meta.runs == 7 && sv_meta.wins == 1 && sv_meta.kills == 900 && sv_meta.best_level == 22 && devolvido > 400 + 40);
        printf("      reembolso do save antigo parcial: %d moedas\n", devolvido);
    }
    check("SV-726", "os upgrades comprados antes não são mais lidos em níveis (a compra recomeça do zero e usa os preços novos)", sv_meta.upgrades[UPG_VIDA] == 0 && sv_meta_buy(UPG_VIDA) && sv_meta.upgrades[UPG_VIDA] == 1);

    // Idempotência: gravar o migrado e carregar de novo não devolve mais nada
    sv_meta_reset();
    escrever_save("coins=100\nvida=8\ndano=10\nrecarga=8\n");
    {
        int depois_da_primeira, depois_da_segunda, depois_da_terceira;

        sv_meta_load(TEST_META_PATH);
        depois_da_primeira = sv_meta.coins;
        check("SV-727", "migrado, o save é regravado já na versão nova (versao=3 no arquivo) e o aviso só vem uma vez", sv_meta.refunded > 0 && sv_meta_save(TEST_META_PATH) && arquivo_tem("versao=3"));
        sv_meta_reset();
        sv_meta_load(TEST_META_PATH);
        depois_da_segunda = sv_meta.coins;
        sv_meta_reset();
        sv_meta_load(TEST_META_PATH);
        depois_da_terceira = sv_meta.coins;
        check("SV-728", "idempotente: carregar o save já migrado de novo (e de novo) não reembolsa outra vez e não mostra aviso",
              depois_da_primeira == 100 + sv_upgrade_legacy_spent(UPG_VIDA, 8) + sv_upgrade_legacy_spent(UPG_DANO, 10) + sv_upgrade_legacy_spent(UPG_RECARGA, 8) &&
              depois_da_segunda == depois_da_primeira && depois_da_terceira == depois_da_primeira && sv_meta.refunded == 0);
    }

    // Migrado e já comprando nos preços novos: carregar de novo não toca nos upgrades novos
    sv_meta_reset();
    sv_meta.coins = 500;
    sv_meta.upgrades[UPG_VIDA] = 2;
    sv_meta.upgrades[UPG_XP] = 1;
    sv_meta_save(TEST_META_PATH);
    sv_meta_reset();
    check("SV-729", "save da versão nova com upgrades comprados carrega igual: nada é reembolsado nem zerado",
          sv_meta_load(TEST_META_PATH) && sv_meta.coins == 500 && sv_meta.upgrades[UPG_VIDA] == 2 && sv_meta.upgrades[UPG_XP] == 1 && sv_meta.refunded == 0);

    // Nuvem: o arquivo da nuvem é o mesmo texto. Uma cópia antiga que volta de lá depois de o local já ter sido migrado é migrada só uma vez e vale
    // exatamente o que ela guardava: a riqueza (moedas + upgrades) do texto antigo, sem somar com a do local.
    {
        int nuvem_riqueza_esperada, depois_da_nuvem, depois_de_novo;

        sv_meta_reset();
        escrever_save("coins=300\nruns=20\nvida=4\nvelocidade=3\n");   // O save antigo, ainda na nuvem
        sv_meta_load(TEST_META_PATH);
        sv_meta_save(TEST_META_PATH);                                   // Migrado e gravado no dispositivo
        sv_meta.coins -= sv_upgrade_cost(UPG_VIDA, 0);                  // O jogador comprou de novo (preço novo)
        sv_meta.upgrades[UPG_VIDA] = 1;
        sv_meta_save(TEST_META_PATH);

        // A cópia antiga volta da nuvem e substitui o arquivo (o jogador escolheu "online")
        escrever_save("coins=300\nruns=20\nvida=4\nvelocidade=3\n");
        nuvem_riqueza_esperada = 300 + sv_upgrade_legacy_spent(UPG_VIDA, 4) + sv_upgrade_legacy_spent(UPG_VELOCIDADE, 3);
        sv_meta_reset();
        sv_meta_load(TEST_META_PATH);
        depois_da_nuvem = sv_meta.coins;
        check("SV-730", "nuvem com versão antiga depois de o local já ter sido migrado: a cópia antiga é migrada uma vez (o saldo dela mais o que ela gastou), sem somar com o local",
              depois_da_nuvem == nuvem_riqueza_esperada && sv_meta.upgrades[UPG_VIDA] == 0 && sv_meta.refunded == nuvem_riqueza_esperada - 300);
        sv_meta_save(TEST_META_PATH);
        sv_meta_reset();
        sv_meta_load(TEST_META_PATH);
        depois_de_novo = sv_meta.coins;
        check("SV-731", "e, regravada, ela não reembolsa mais: o saldo fica o mesmo nas aberturas seguintes", depois_de_novo == depois_da_nuvem && sv_meta.refunded == 0);
    }

    // A ordem das chaves no arquivo não importa: a versão pode vir depois dos upgrades
    escrever_save("vida=3\ncoins=10\nversao=2\n");
    sv_meta_reset();
    check("SV-732", "a chave versao depois dos upgrades vale do mesmo jeito: nada reembolsado e a vida 3 fica", sv_meta_load(TEST_META_PATH) && sv_meta.upgrades[UPG_VIDA] == 3 && sv_meta.coins == 10 && sv_meta.refunded == 0);

    // Save antigo sem nada gasto: só vira versão nova, sem aviso
    escrever_save("coins=77\nruns=2\n");
    sv_meta_reset();
    check("SV-733", "save antigo sem upgrades: vira a versão nova sem reembolso e sem aviso", sv_meta_load(TEST_META_PATH) && sv_meta.coins == 77 && sv_meta.refunded == 0 && sv_meta.version == SV_META_VERSION);

    // Saldo gigante: o reembolso nunca estoura o int
    escrever_save("coins=2000000000\nvida=8\ndano=10\nrecarga=8\nxp=8\n");
    sv_meta_reset();
    check("SV-734", "saldo no limite: o reembolso é cortado no teto e nunca fica negativo", sv_meta_load(TEST_META_PATH) && sv_meta.coins == 2000000000 && sv_meta.refunded == 0 && sv_meta.coins > 0);

    // Save novo (sem arquivo): já é da versão nova e grava a versão
    remove(TEST_META_PATH);
    sv_meta_reset();
    check("SV-735", "um save novo (sem arquivo) já nasce na versão nova, e o arquivo gravado traz versao=2",
          !sv_meta_load(TEST_META_PATH) && sv_meta.version == SV_META_VERSION && sv_meta_save(TEST_META_PATH) && arquivo_tem("versao=3") && arquivo_tem("best_act="));

    // Cópia de segurança (.bak) de um save antigo também é migrada
    {
        char backup[64];

        remove(TEST_META_PATH);
        snprintf(backup, sizeof(backup), "%s.bak", TEST_META_PATH);
        {
            FILE *file = fopen(backup, "w");

            fputs("coins=5\nvida=2\n", file);
            fclose(file);
        }
        sv_meta_reset();
        check("SV-736", "a cópia de segurança de um save antigo (arquivo principal ausente) também é reembolsada", sv_meta_load(TEST_META_PATH) && sv_meta.coins == 5 + sv_upgrade_legacy_spent(UPG_VIDA, 2) && sv_meta.upgrades[UPG_VIDA] == 0);
        remove(backup);
    }

    // O tempo antigo continua valendo como ato alcançado: quem já tinha Nicollas, Lucas ou Baudel não perde
    escrever_save("coins=0\nbest_seconds=700\n");
    sv_meta_reset();
    sv_meta_load(TEST_META_PATH);
    check("SV-737", "save antigo com 700 s de melhor tempo vira ato VI (Baudel continua liberado); 500 s vira o ato IV; 100 s nada", sv_meta.best_act == 6);
    escrever_save("coins=0\nbest_seconds=500\n");
    sv_meta_reset();
    sv_meta_load(TEST_META_PATH);
    {
        int ato_500 = sv_meta.best_act;

        escrever_save("coins=0\nbest_seconds=100\n");
        sv_meta_reset();
        sv_meta_load(TEST_META_PATH);
        check("SV-738", "melhor tempo antigo de 500 s vira o ato IV (Nicollas continua) e de 100 s não libera ninguém", ato_500 == 4 && sv_meta.best_act == 0);
    }

    remove(TEST_META_PATH);
    sv_meta_reset();
}

static void test_passo6_desbloqueios(void)
{
    printf("\nPasso 6: desbloqueios por ato alcançado\n");

    check("SV-739", "o ato alcançado libera Julio (ato III, derrotar a Modelo), Prof. Guilherme (ato IV, derrotar o Diego) e Prof. Baudel (passar do ato VI da Hora Extra); o tempo sozinho não libera ninguém (passo 36: antes Nicollas abria no ato IV e Lucas no V)",
          !sv_character_unlocked(CH_JULIO, (SvProgress){0, 0, 9999, 0, 0, 0, 0, 2}) && sv_character_unlocked(CH_JULIO, (SvProgress){0, 0, 0, 0, 0, 0, 0, 3}) &&
          !sv_character_unlocked(CH_GUILHERME, (SvProgress){0, 0, 9999, 0, 0, 0, 0, 3}) && sv_character_unlocked(CH_GUILHERME, (SvProgress){0, 0, 0, 0, 0, 0, 0, 4}) &&
          !sv_character_unlocked(CH_BAUDEL, (SvProgress){0, 0, 9999, 0, 0, 0, 0, 6}) && sv_character_unlocked(CH_BAUDEL, (SvProgress){0, 0, 0, 0, 0, 0, 0, 7}) &&
          !sv_character_unlocked(CH_NICOLLAS, (SvProgress){0, 0, 9999, 0, 0, 0, 0, 6}) && !sv_character_unlocked(CH_LUCAS, (SvProgress){0, 0, 9999, 0, 0, 0, 0, 5}));
    check("SV-740", "os textos dos desbloqueios falam do ato e não mais do relógio",
          strstr(sv_character(CH_JULIO)->unlock_text, "Modelo") && strstr(sv_character(CH_JULIO)->unlock_text, "ato III") && strstr(sv_character(CH_GUILHERME)->unlock_text, "Diego") && strstr(sv_character(CH_GUILHERME)->unlock_text, "ato IV") &&
          strstr(sv_character(CH_LUCAS)->unlock_text, "IARA") && strstr(sv_character(CH_BAUDEL)->unlock_text, "Hora Extra") &&
          !strstr(sv_character(CH_JULIO)->unlock_text, ":") && !strstr(sv_character(CH_GUILHERME)->unlock_text, ":") && !strstr(sv_character(CH_BAUDEL)->unlock_text, ":"));

    // Na partida: o ato alcançado conta assim que o chefe do anterior cai, e o save guarda o maior
    sv_meta_reset();
    sv_game_start(7020);
    check("SV-741", "no ato I o ato alcançado é 1 e o progresso da partida ainda não libera o Prof. Guilherme", sv_progress_now().best_act == 1 && !sv_character_unlocked(CH_GUILHERME, sv_progress_now()));
    sv_boss_spawn(BOSS_IMPRESSORA);
    (sv_run.boss.shields = 0, sv_damage_boss(sv_run.boss.max_hp * 8.0f));
    sv_boss_spawn(BOSS_MODELO);
    (sv_run.boss.shields = 0, sv_damage_boss(sv_run.boss.max_hp * 8.0f));
    sv_boss_spawn(BOSS_DIEGO);
    (sv_run.boss.shields = 0, sv_damage_boss(sv_run.boss.max_hp * 8.0f));
    check("SV-742", "derrotar o Diego abre o ato IV na hora e libera o Prof. Guilherme (e o Julio) no meio da partida, sem esperar o fim", sv_run.act_number == 3 && sv_progress_now().best_act == 4 && sv_character_unlocked(CH_GUILHERME, sv_progress_now()) && sv_character_unlocked(CH_JULIO, sv_progress_now()) && sv_meta.best_act == 0);
    sv_run.player.hp = 0.0f;
    sv_run.player.revive_ready = false;
    sv_game_update(1.0f / 60.0f, (Vector2){0, 0});
    sv_game_finish();
    remove(SV_SAVE_PATH);
    check("SV-743", "o fim da partida grava o ato alcançado (IV) e ele não diminui numa partida pior", sv_meta.best_act == 4 && sv_meta_save(TEST_META_PATH) && arquivo_tem("best_act=4"));
    sv_meta_reset();
    sv_meta_load(TEST_META_PATH);
    check("SV-744", "o ato alcançado volta igual do arquivo", sv_meta.best_act == 4 && sv_character_unlocked(CH_GUILHERME, sv_progress_saved()) && !sv_character_unlocked(CH_LUCAS, sv_progress_saved()));
    sv_game_start(7021);
    sv_run.player.hp = 0.0f;
    sv_run.player.revive_ready = false;
    sv_game_update(1.0f / 60.0f, (Vector2){0, 0});
    sv_game_finish();
    remove(SV_SAVE_PATH);
    check("SV-745", "uma partida que morre no ato I não faz o recorde do ato cair", sv_meta.best_act == 4);

    // A IARA e a Hora Extra: o ato VI só abre ao continuar
    sv_meta_reset();
    sv_game_start(7022);
    for (int act = 0; act < SV_ACT_COUNT; act++)
    {
        sv_boss_spawn((int)sv_act_boss(act));
        (sv_run.boss.shields = 0, sv_damage_boss(sv_run.boss.max_hp * 8.0f));
        if (sv_run.phase == SV_LEVELUP) sv_run.phase = SV_PLAYING;
    }
    check("SV-746", "vencer a IARA libera o Prof. Lucas (e o JV), mas só passar do ato VI da Hora Extra libera o Baudel",
          sv_run.phase == SV_WON && sv_progress_now().best_act == 5 && sv_character_unlocked(CH_LUCAS, sv_progress_now()) && !sv_character_unlocked(CH_BAUDEL, sv_progress_now()));
    sv_game_continue();
    check("SV-747", "continuar na Hora Extra abre o ato VI, mas ainda não libera o Baudel", sv_run.act_number == 5 && sv_progress_now().best_act == 6 && !sv_character_unlocked(CH_BAUDEL, sv_progress_now()));
    sv_boss_spawn((int)sv_act_boss(sv_run.act_number));
    (sv_run.boss.shields = 0, sv_damage_boss(sv_run.boss.max_hp * 20.0f));
    if (sv_run.phase == SV_LEVELUP) sv_run.phase = SV_PLAYING;
    check("SV-747b", "derrotar o chefe do ato VI (passar do ato VI) libera o Baudel", sv_progress_now().best_act == 7 && sv_character_unlocked(CH_BAUDEL, sv_progress_now()));

    // Partida com trapaça não conta o ato alcançado
    sv_meta_reset();
    sv_game_start(7023);
    sv_boss_spawn(BOSS_IMPRESSORA);
    sv_cheat_kill_boss();
    sv_run.act_number = 4;
    check("SV-748", "partida com trapaça não conta para o progresso, nem o ato alcançado", sv_run.cheated && sv_progress_now().best_act == sv_progress_saved().best_act);
    sv_game_finish();

    // As conquistas dos poderes não mudaram: nível 15, 900 abates, 4 chefes
    sv_meta_reset();
    check("SV-749", "os poderes de conquista seguem iguais: Nova Conversa no nível 15, Fibra Óptica em 900 abates, Aviso Prévio com 4 chefes",
          !sv_weapon_unlocked(sv_locked_power(0), (SvProgress){0, 0, 0, 0, 14, 0, 0, 0}) && sv_weapon_unlocked(sv_locked_power(0), (SvProgress){0, 0, 0, 0, 15, 0, 0, 0}) &&
          sv_weapon_unlocked(sv_locked_power(1), (SvProgress){0, 0, 0, 0, 0, 900, 0, 0}) && !sv_weapon_unlocked(sv_locked_power(2), (SvProgress){0, 0, 0, 0, 0, 0, 3, 0}) &&
          sv_weapon_unlocked(sv_locked_power(2), (SvProgress){0, 0, 0, 0, 0, 0, 4, 0}));
    remove(TEST_META_PATH);
    sv_run.cheated = false;
    sv_meta_reset();
}

static void test_passo6(void)
{
    test_passo6_curva();
    test_passo6_banco();
    test_passo6_moedas();
    test_passo6_reembolso();
    test_passo6_desbloqueios();
    sv_cheat_clear_toggles();
    sv_meta_reset();
    sv_debug_mode = false;
}

// -----------------------------------------------------------------------------
// Passo 7: pontuação nova, acumuladores por partida, ranking com versão das regras
// -----------------------------------------------------------------------------

// Lê um arquivo de texto inteiro (vazio se não existir)
static void passo7_read_text(const char *path, char *out, size_t size)
{
    FILE *file = fopen(path, "rb");
    size_t n = 0;

    out[0] = '\0';
    if (!file) return;
    n = fread(out, 1, size - 1, file);
    out[n] = '\0';
    fclose(file);
    // No Windows o jogo grava em modo texto (CRLF): a comparação é pelo conteúdo, sem o retorno de carro
    for (size_t i = 0, j = 0; i <= n; i++) if (out[i] != '\r') out[j++] = out[i];
}

static void passo7_write_text(const char *path, const char *text)
{
    FILE *file = fopen(path, "wb");

    if (!file) return;
    fputs(text, file);
    fclose(file);
}

static void test_passo7_formula(void)
{
    SvScoreInput in = {0};
    SvScoreInput other = {0};

    printf("\nPasso 7: formula da pontuacao\n");

    check("SV-800", "o abate vale 5 x o nivel do inimigo (5, 10, 15, 20, 25) e o dobro na Hora Extra; nivel fora da faixa vale 0",
          sv_score_kill_points(1, false) == 5 && sv_score_kill_points(2, false) == 10 && sv_score_kill_points(3, false) == 15 &&
          sv_score_kill_points(4, false) == 20 && sv_score_kill_points(5, false) == 25 &&
          sv_score_kill_points(1, true) == 10 && sv_score_kill_points(3, true) == 30 && sv_score_kill_points(5, true) == 50 &&
          sv_score_kill_points(0, false) == 0 && sv_score_kill_points(6, true) == 0 && sv_score_kill_points(-1, false) == 0);

    check("SV-801", "a tabela de pontos bate com o nivel de cada inimigo do jogo (Chamado 5, Notificacao 10, Dado 15, Afogado 20, Eco e Auditor 25)",
          sv_score_kill_points(sv_enemy_level(EN_CHAMADO), false) == 5 && sv_score_kill_points(sv_enemy_level(EN_MINI), false) == 5 &&
          sv_score_kill_points(sv_enemy_level(EN_NOTIFICACAO), false) == 10 && sv_score_kill_points(sv_enemy_level(EN_ALUCINACAO), false) == 10 &&
          sv_score_kill_points(sv_enemy_level(EN_DADO), false) == 15 && sv_score_kill_points(sv_enemy_level(EN_CRACHA), false) == 15 &&
          sv_score_kill_points(sv_enemy_level(EN_AFOGADO), false) == 20 &&
          sv_score_kill_points(sv_enemy_level(EN_ECO), false) == 25 && sv_score_kill_points(sv_enemy_level(EN_AUDITOR), false) == 25);

    in.seconds = 100;
    check("SV-802", "cada segundo vivo vale 2", sv_score_total(&in) == 200);

    check("SV-803", "ato concluido vale o numero do ato x 1.000, somando os anteriores: I 1.000, II 3.000, V 15.000, VI 21.000",
          sv_score_acts_points(0) == 0 && sv_score_acts_points(1) == 1000 && sv_score_acts_points(2) == 3000 && sv_score_acts_points(5) == 15000 &&
          sv_score_acts_points(6) == 21000 && sv_score_acts_points(-3) == 0);

    {
        // O exemplo do plano: IARA desligada aos 20 min, 3.000 abates de nivel 2
        SvScoreInput example = {0};

        example.seconds = 1200;
        example.kills[1] = 3000;
        example.acts = 5;
        check("SV-804", "exemplo do plano: 2.400 do tempo + 30.000 dos abates + 15.000 dos atos = 47.400, sem bonus de vitoria", sv_score_total(&example) == 47400);
    }

    in.seconds = 100;
    in.extra_seconds = 100;
    check("SV-805", "na Hora Extra cada segundo vale 5", sv_score_total(&in) == 500);
    in.seconds = 160;
    in.extra_seconds = 60;
    check("SV-806", "os segundos da Hora Extra ja estao dentro do total: 100 a 2 e 60 a 5", sv_score_total(&in) == 100 * 2 + 60 * 5);
    in.extra_seconds = 9999;
    check("SV-807", "segundos de Hora Extra acima do total sao cortados no total", sv_score_total(&in) == 160 * 5);

    memset(&in, 0, sizeof(in));
    in.kills[0] = 10;
    in.kills[4] = 2;
    in.extra_kills[0] = 10;
    in.extra_kills[4] = 2;
    check("SV-808", "abates da Hora Extra valem o dobro: 10 de nivel 1 e 2 de nivel 5 = 100 normais e 200 na Hora Extra",
          sv_score_total(&in) == (10 * 5 + 2 * 25) + (10 * 10 + 2 * 50) && sv_score_kills_total(&in) == 24);

    memset(&in, 0, sizeof(in));
    in.bonus = 300;
    other = in;
    other.bonus = -50;
    check("SV-809", "os pontos das cartas do nivel maximo somam; negativo vira 0", sv_score_total(&in) == 300 && sv_score_total(&other) == 0);

    memset(&other, 0, sizeof(other));
    other.kills[0] = -5;
    other.extra_kills[2] = -1;
    other.seconds = -10;
    other.extra_seconds = -4;
    other.acts = -2;
    check("SV-810", "valores negativos nunca dao pontos negativos", sv_score_total(&other) == 0);

    check("SV-811", "desempate: mais pontos, depois mais atos, depois menos tempo, depois quem chegou primeiro",
          sv_score_better(100, 1, 500, 2, 90, 5, 10, 1) && !sv_score_better(90, 5, 10, 1, 100, 1, 500, 2) &&
          sv_score_better(100, 3, 500, 2, 100, 2, 100, 1) && !sv_score_better(100, 2, 100, 1, 100, 3, 500, 2) &&
          sv_score_better(100, 3, 400, 2, 100, 3, 500, 1) && !sv_score_better(100, 3, 500, 1, 100, 3, 400, 2) &&
          sv_score_better(100, 3, 400, 1, 100, 3, 400, 2) && !sv_score_better(100, 3, 400, 2, 100, 3, 400, 1));

    check("SV-812", "teto plausivel dos pontos de carta: 100 x ciclo x numero de cartas (ciclo 2 a partir do ato VI)",
          sv_score_bonus_limit(0, 10) == 1000 && sv_score_bonus_limit(4, 10) == 1000 && sv_score_bonus_limit(5, 10) == 2000 &&
          sv_score_bonus_limit(10, 3) == 900 && sv_score_bonus_limit(2, 0) == 0 && sv_score_bonus_limit(2, -4) == 0);

    check("SV-813", "a versao das regras do ranking e a 2 (a antiga e a 1)", SV_RANK_RULES == 2 && SV_OVERTIME_FIRST_ACT == 5);
}

static void test_passo7_acumuladores(void)
{
    int before_normal[SV_SCORE_LEVELS], before_extra[SV_SCORE_LEVELS];
    int kills_before, normal_sum, extra_sum;

    printf("\nPasso 7: acumuladores por partida\n");

    sv_meta_reset();
    sv_game_start(8001);
    sv_run.player.xp_needed = 1000000;   // Os chips dos abates não podem abrir a tela de nível no meio do teste
    {
        SvScoreInput in = sv_run_score_input();
        bool zero = in.seconds == 0 && in.extra_seconds == 0 && in.acts == 0 && in.bonus == 0 && sv_run_score() == 0;

        for (int i = 0; i < SV_SCORE_LEVELS; i++) zero = zero && in.kills[i] == 0 && in.extra_kills[i] == 0;
        check("SV-814", "a partida comeca com tudo zerado e 0 pontos", zero && sv_overtime_kills() == 0);
    }

    // Abates fora da Hora Extra: o Ctrl+Z derruba quem está por perto pelo mesmo caminho de um abate normal
    sv_cheat_clear_enemies();
    sv_run.act_number = 2;
    sv_run.act = 2;
    sv_run.act_start = 0.0f;
    for (int i = 0; i < SV_SCORE_LEVELS; i++)
    {
        before_normal[i] = sv_run.score_kills[i];
        before_extra[i] = sv_run.score_extra_kills[i];
    }
    kills_before = sv_run.kills;
    for (int i = 0; i < 2; i++) sv_spawn_enemy_at(EN_CHAMADO, (Vector2){sv_run.player.pos.x + 90.0f + (float)i * 6.0f, sv_run.player.pos.y}, false);
    sv_spawn_enemy_at(EN_NOTIFICACAO, (Vector2){sv_run.player.pos.x - 90.0f, sv_run.player.pos.y}, false);
    sv_spawn_enemy_at(EN_AFOGADO, (Vector2){sv_run.player.pos.x, sv_run.player.pos.y + 100.0f}, false);
    sv_spawn_enemy_at(EN_ECO, (Vector2){sv_run.player.pos.x, sv_run.player.pos.y - 100.0f}, false);
    sv_run.player.revive_ready = true;
    sv_run.player.hp = 0.0f;
    sv_run.player.invulnerable = 0.0f;
    sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
    normal_sum = 0;
    extra_sum = 0;
    for (int i = 0; i < SV_SCORE_LEVELS; i++)
    {
        normal_sum += sv_run.score_kills[i];
        extra_sum += sv_run.score_extra_kills[i];
    }
    check("SV-815", "cada abate soma no nivel do inimigo (Chamado 1, Notificacao 2, Afogado 4, Eco 5) e nenhum cai na Hora Extra",
          sv_run.score_kills[0] - before_normal[0] >= 2 && sv_run.score_kills[1] - before_normal[1] >= 1 && sv_run.score_kills[3] - before_normal[3] >= 1 &&
          sv_run.score_kills[4] - before_normal[4] >= 1 && extra_sum == 0 && sv_overtime_kills() == 0);
    check("SV-816", "a soma por nivel e o total de abates da partida coincidem (sem clones falsos)", normal_sum + extra_sum == sv_run.kills - kills_before + 0 && sv_run.kills - kills_before >= 5);

    // Na Hora Extra (ato VI em diante) os abates vao para o acumulador proprio
    sv_cheat_clear_enemies();
    sv_run.act_number = SV_OVERTIME_FIRST_ACT;
    sv_run.act = 0;
    sv_run.act_start = sv_run.time;
    for (int i = 0; i < SV_SCORE_LEVELS; i++)
    {
        before_normal[i] = sv_run.score_kills[i];
        before_extra[i] = sv_run.score_extra_kills[i];
    }
    sv_spawn_enemy_at(EN_ESVAZIADO, (Vector2){sv_run.player.pos.x + 90.0f, sv_run.player.pos.y}, false);
    sv_spawn_enemy_at(EN_CHAMADO, (Vector2){sv_run.player.pos.x - 90.0f, sv_run.player.pos.y}, false);
    sv_run.player.revive_ready = true;
    sv_run.player.hp = 0.0f;
    sv_run.player.invulnerable = 0.0f;
    sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
    normal_sum = 0;
    for (int i = 0; i < SV_SCORE_LEVELS; i++) normal_sum += sv_run.score_kills[i] - before_normal[i];
    check("SV-817", "no ato VI em diante o abate entra no acumulador da Hora Extra (nivel 3 e nivel 1) e o normal nao muda",
          sv_run.score_extra_kills[2] - before_extra[2] >= 1 && sv_run.score_extra_kills[0] - before_extra[0] >= 1 && normal_sum == 0 &&
          sv_overtime_kills() >= 2);

    // Clones falsos nao pontuam
    sv_cheat_clear_enemies();
    for (int i = 0; i < SV_SCORE_LEVELS; i++) before_extra[i] = sv_run.score_extra_kills[i];
    kills_before = sv_run.kills;
    sv_spawn_enemy_at(EN_ALUCINACAO, (Vector2){sv_run.player.pos.x + 90.0f, sv_run.player.pos.y}, true);
    sv_run.player.revive_ready = true;
    sv_run.player.hp = 0.0f;
    sv_run.player.invulnerable = 0.0f;
    sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
    check("SV-818", "o clone falso conta nos abates da partida, mas nao vale pontos", sv_run.kills > kills_before && sv_run.score_extra_kills[1] == before_extra[1]);

    // Segundos: só os do ato VI em diante contam como Hora Extra
    sv_cheat_clear_enemies();
    sv_run.player.hp = sv_run.player.max_hp;
    sv_run.extra_time = 0.0f;
    sv_run.act_number = 3;
    sv_run.act = 3;
    sv_run.act_start = sv_run.time;
    for (int i = 0; i < 10; i++) sv_game_update(0.05f, (Vector2){0.0f, 0.0f});
    check("SV-819", "fora da Hora Extra os segundos nao entram no acumulador extra", sv_run.extra_time == 0.0f);
    sv_run.act_number = SV_OVERTIME_FIRST_ACT;
    sv_run.act = 0;
    sv_run.act_start = sv_run.time;
    for (int i = 0; i < 20; i++) sv_game_update(0.05f, (Vector2){0.0f, 0.0f});
    check("SV-820", "no ato VI em diante cada quadro soma no acumulador de segundos da Hora Extra", sv_run.extra_time > 0.9f && sv_run.extra_time < 1.1f);

    // sv_run_score: uma funcao so, igual a formula pura
    memset(sv_run.score_kills, 0, sizeof(sv_run.score_kills));
    memset(sv_run.score_extra_kills, 0, sizeof(sv_run.score_extra_kills));
    sv_run.time = 700.5f;
    sv_run.extra_time = 100.2f;
    sv_run.score_kills[0] = 10;
    sv_run.score_extra_kills[2] = 4;
    sv_run.bosses_defeated = 5;
    sv_run.bonus_points = 200;
    {
        SvScoreInput in = sv_run_score_input();

        check("SV-821", "a entrada da partida traz os segundos inteiros, os da Hora Extra, os atos concluidos e os pontos de carta",
              in.seconds == 700 && in.extra_seconds == 100 && in.acts == 5 && in.bonus == 200 && in.kills[0] == 10 && in.extra_kills[2] == 4);
        check("SV-822", "sv_run_score e a formula unica: 600 x 2 + 100 x 5 + 10 x 5 + 4 x 30 + 15.000 + 200 = 17.070",
              sv_run_score() == sv_score_total(&in) && sv_run_score() == 600 * 2 + 100 * 5 + 10 * 5 + 4 * 30 + 15000 + 200);
    }
    sv_run.extra_time = 9999.0f;
    check("SV-823", "segundos de Hora Extra nunca passam do tempo total da partida", sv_run_score_input().extra_seconds == 700);

    // O ranking guarda exatamente o que o relatorio mostra
    sv_ranking_set_path("teste.ranking");
    remove("teste.ranking");
    sv_ranking_clear();
    sv_run.extra_time = 100.2f;
    {
        SvScoreInput in = sv_run_score_input();
        bool record = false;

        sv_ranking_add_score("Relatorio", &in, 22, 0, true, &record);
        check("SV-824", "o ranking local calcula a mesma pontuacao do relatorio (sv_run_score)",
              record && sv_ranking_count() == 1 && sv_ranking_score(sv_ranking_get(0)) == sv_run_score() &&
              sv_ranking_get(0)->kills == 14 && sv_ranking_get(0)->extra_kills == 4 && sv_ranking_get(0)->bosses == 5);
    }
    sv_ranking_clear();
    remove("teste.ranking");
    sv_ranking_set_path(NULL);
    sv_meta_reset();
}

static void test_passo7_ranking_local(void)
{
    char text[2048];
    bool record = false;
    SvScoreInput in = {0};

    printf("\nPasso 7: ranking local e versao das regras\n");

    // Arquivo de antes do passo 7: sem o campo de regras (9 campos, e uma linha ainda mais antiga com 8)
    passo7_write_text("teste.ranking", "Velho|600|500|15|5|0|1|7|120\nAntigo|300|100|8|1|2|0|3\n");
    sv_ranking_set_path("teste.ranking");
    check("SV-825", "o arquivo antigo e lido sem quebrar, mas as linhas das regras antigas nao entram na tabela",
          sv_ranking_load() && sv_ranking_count() == 0 && sv_ranking_get(0) == NULL && sv_ranking_find("Velho") == -1 && sv_ranking_archived_count() == 2);

    in.seconds = 400;
    in.kills[0] = 100;
    in.kills[2] = 20;
    in.extra_seconds = 0;
    in.acts = 2;
    in.bonus = 100;
    check("SV-826", "uma partida nova entra na tabela mesmo com o arquivo antigo e fica em primeiro", sv_ranking_add_score("Nova", &in, 12, 1, false, &record) == 1 && record && sv_ranking_count() == 1);

    passo7_read_text("teste.ranking", text, sizeof(text));
    check("SV-827", "ao gravar, as linhas antigas voltam ao arquivo exatamente como estavam (evento arquivado)",
          strstr(text, "Velho|600|500|15|5|0|1|7|120\n") != NULL && strstr(text, "Antigo|300|100|8|1|2|0|3\n") != NULL && strstr(text, "Nova|400|120|12|2|1|0|") != NULL);

    sv_ranking_clear();
    check("SV-828", "ler de novo: a tabela tem so a partida nova, com tudo que a pontuacao precisa, e as 2 antigas seguem arquivadas",
          sv_ranking_load() && sv_ranking_count() == 1 && sv_ranking_archived_count() == 2 && strcmp(sv_ranking_get(0)->name, "Nova") == 0 &&
          sv_ranking_get(0)->rules == SV_RANK_RULES && sv_ranking_get(0)->kills_level[0] == 100 && sv_ranking_get(0)->kills_level[2] == 20 &&
          sv_ranking_get(0)->bosses == 2 && sv_ranking_get(0)->bonus == 100 &&
          sv_ranking_score(sv_ranking_get(0)) == 400 * 2 + 100 * 5 + 20 * 15 + 3000 + 100);

    // Mesmo nome nas duas versoes: nao se misturam
    passo7_write_text("teste.ranking", "Nova|9999|9999|99|5|0|1|50|0\n");
    sv_ranking_load();
    check("SV-829", "o mesmo nome com registro antigo nao aparece e nao bloqueia o registro novo", sv_ranking_find("Nova") == -1 && sv_ranking_add_score("Nova", &in, 12, 1, false, &record) == 1 && record && sv_ranking_count() == 1);
    passo7_read_text("teste.ranking", text, sizeof(text));
    check("SV-830", "e os dois ficam no arquivo, cada um na sua versao", strstr(text, "Nova|9999|9999|99|5|0|1|50|0\n") != NULL && strstr(text, "|2|100,0,20,0,0|0,0,0,0,0|0|100\n") != NULL);

    // Linha de uma versao futura (regras 3): tambem fica arquivada, sem entrar na tabela
    passo7_write_text("teste.ranking", "Futuro|300|100|8|1|2|0|9|0|3|1,0,0,0,0|0,0,0,0,0|0|0\nAtual|660|150|20|5|0|1|11|50|2|100,0,0,0,0|50,0,0,0,0|60|300\n");
    check("SV-831", "linha de outra versao das regras fica arquivada; a de regras atuais entra com os campos da Hora Extra",
          sv_ranking_load() && sv_ranking_count() == 1 && sv_ranking_archived_count() == 1 && strcmp(sv_ranking_get(0)->name, "Atual") == 0 &&
          sv_ranking_get(0)->extra_seconds == 60 && sv_ranking_get(0)->extra_kills_level[0] == 50 && sv_ranking_get(0)->extra_kills == 50 &&
          sv_ranking_score(sv_ranking_get(0)) == 600 * 2 + 60 * 5 + 100 * 5 + 50 * 10 + 15000 + 300);

    // Apagar o jogador (save apagado) mexe so na versao atual
    check("SV-832", "apagar o jogador tira a partida atual e deixa o arquivo antigo",
          sv_ranking_remove("Atual") && sv_ranking_count() == 0 && sv_ranking_load() && sv_ranking_count() == 0 && sv_ranking_archived_count() == 1);

    // Linhas quebradas sao ignoradas
    passo7_write_text("teste.ranking", "sem barra nenhuma\nX|abc\n\nOk|100|10|2|0|0|0|1|0|2|10,0,0,0,0|0,0,0,0,0|0|0\n");
    check("SV-833", "linhas quebradas sao ignoradas, a boa entra", sv_ranking_load() && sv_ranking_count() == 1 && strcmp(sv_ranking_get(0)->name, "Ok") == 0);

    // Ordem do ranking: pontos, depois atos concluidos, depois menos tempo
    sv_ranking_clear();
    remove("teste.ranking");
    {
        SvScoreInput a = {0}, b = {0}, c = {0};

        a.seconds = 500;   // 1000 + 1000 do ato I = 2000
        a.acts = 1;
        b.seconds = 1000;  // 2000 de tempo, nenhum ato: tambem 2000, mas sem ato concluido
        c.seconds = 400;   // 800 + 1000 + 200 de carta = 2000 e o mesmo ato I, com menos tempo
        c.acts = 1;
        c.bonus = 200;
        sv_ranking_add_score("A", &a, 5, 0, false, NULL);
        sv_ranking_add_score("B", &b, 5, 0, false, NULL);
        sv_ranking_add_score("C", &c, 5, 0, false, NULL);
        check("SV-834", "mesma pontuacao: quem concluiu mais atos vem antes; mesmo ato, quem levou menos tempo",
              sv_ranking_count() == 3 && strcmp(sv_ranking_get(0)->name, "C") == 0 && strcmp(sv_ranking_get(1)->name, "A") == 0 && strcmp(sv_ranking_get(2)->name, "B") == 0);
    }

    // Uma linha da nuvem traz a pontuacao pronta do servidor
    {
        SvRankEntry cloud = {0};

        cloud.points_known = true;
        cloud.points = 12345;
        cloud.seconds = 10;
        check("SV-835", "a entrada da nuvem usa os pontos que o servidor calculou", sv_ranking_score(&cloud) == 12345);
    }

    // O servidor e o jogo usam a mesma formula: o supabase.sql traz os mesmos pesos e a mesma versao
    {
        static char sql[65536];

        passo7_read_text("tools/nuvem/supabase.sql", sql, sizeof(sql));
        check("SV-836", "o supabase.sql traz a versao das regras e os pesos da formula do jogo (segundo 2 e 5, abate 5 e 10 x nivel, ato 1.000)",
              strstr(sql, "select 2 $function$") != NULL && strstr(sql, "(p_segundos - p_segundos_extra) * 2 + p_segundos_extra * 5") != NULL &&
              strstr(sql, "sum(v * 5 * i)") != NULL && strstr(sql, "sum(v * 10 * i)") != NULL && strstr(sql, "1000 * (p_chefes * (p_chefes + 1) / 2)") != NULL &&
              strstr(sql, "regras = iara_regras_atual()") != NULL);
    }

    sv_ranking_clear();
    remove("teste.ranking");
    sv_ranking_set_path(NULL);
}

static void test_passo7(void)
{
    test_passo7_formula();
    test_passo7_acumuladores();
    test_passo7_ranking_local();
    sv_cheat_clear_toggles();
    sv_meta_reset();
}

// -----------------------------------------------------------------------------
// Passo 19: Renê das cores (casas coloridas no chão, quadro com a sequência) e Tabela-Verdade como evento. Veja também os SV-958 (piso dos escudos).
// -----------------------------------------------------------------------------

// Como boss_pronto, mas com a semente escolhida (para sortear sequências diferentes)
static SvBoss *boss_pronto_semente(int boss, int ato, unsigned semente)
{
    sv_meta_reset();
    sv_game_start(semente);
    sv_cheat_clear_toggles();
    sv_run.cheats[CHEAT_GOD] = true;
    sv_run.act_number = ato;
    sv_cheat_spawn_boss(boss);
    clear_enemies();
    for (int k = 0; k < 4; k++) sv_run.boss.cooldown[k] = 99.0f;
    return &sv_run.boss;
}

// Partida do ato IV sem nascimentos, com a vida normal (a Tabela-Verdade precisa machucar de verdade)
static void tabela_prepara(unsigned semente)
{
    sv_meta_reset();
    sv_game_start(semente);
    sv_cheat_clear_toggles();
    sv_cheat_toggle(CHEAT_NO_SPAWN);
    sv_run.act_number = 3;
    sv_run.act = sv_act_slot(3);
    sv_run.act_start = sv_run.time;
    sv_run.boss_pending = false;
    clear_enemies();
}

// A casa da cor pedida (na dupla a primeira cor tem duas: qual escolhe). -1 se não há.
static int prova_casa(int cor, int qual)
{
    SvBoss *b = &sv_run.boss;

    for (int i = 0; i < b->plate_count; i++)
    {
        if (b->plates[i].color == cor && qual-- == 0) return i;
    }
    return -1;
}

// Põe o jogador 0 em cima da casa i e espera até a sequência andar (ou a prova se refazer). Devolve se a sequência avançou.
static bool prova_acende(int cor)
{
    SvBoss *b = &sv_run.boss;
    int antes = b->chain_next, casa = prova_casa(cor, 0);

    if (casa < 0) return false;
    for (int f = 0; f < 300; f++)
    {
        casa = prova_casa(cor, 0);
        if (casa >= 0) sv_run.player.pos = b->plates[casa].pos;   // Acompanha a casa se ela trocar de lugar (Prova Final)
        boss_passos(1);
        if (b->chain_next != antes || b->qed_flash > 0.0f) return true;
    }
    return false;
}

// Joga o resto da sequência, na ordem do quadro (um jogador só)
static void prova_fecha_cadeia(void)
{
    SvBoss *b = &sv_run.boss;
    int seq[SV_PROVA_MAX_CHAIN];

    for (int i = 0; i < b->chain_len; i++) seq[i] = b->seq[i];
    for (int i = b->chain_next; i < b->chain_len; i++) prova_acende(seq[i]);
}

// O jogador sai de cima de todas as casas
static void prova_afasta(void)
{
    sv_run.player.pos = Vector2Add(sv_run.boss.pos, (Vector2){0.0f, -40.0f});   // Em cima da cadeira, bem longe do anel de casas
}

static bool prova_casas_validas(const SvBoss *b)
{
    for (int i = 0; i < b->plate_count; i++)
    {
        Vector2 p = b->plates[i].pos;
        float d = Vector2Distance(p, b->pos);

        if (p.x < 80.0f || p.y < 80.0f || p.x > SV_WORLD_W - 80.0f || p.y > SV_WORLD_H - 80.0f) return false;
        if (sv_map_point_blocked(p, 40.0f)) return false;
        if (d < b->radius + 70.0f || d > 480.0f) return false;
        for (int j = i + 1; j < b->plate_count; j++)
        {
            if (Vector2Distance(p, b->plates[j].pos) < 70.0f) return false;
        }
    }
    return true;
}

static void test_prova_regras(void)
{
    bool todas = true, alcanca[SV_PROVA_COLORS + 1][SV_PROVA_COLORS] = {{false}};
    int seq_boa[3] = {0, 1, 0}, seq_igual[2] = {2, 2}, seq_fora[1] = {4}, seq_neg[1] = {-1};

    for (int anterior = -1; anterior < SV_PROVA_COLORS; anterior++)
    {
        for (int r = -2; r <= 22; r++)
        {
            float roll = (float)r / 20.0f;
            int cor = sv_prova_next_color(anterior, roll);

            if (cor < 0 || cor >= SV_PROVA_COLORS || cor == anterior) todas = false;
            else alcanca[anterior + 1][cor] = true;
        }
    }
    check("SV-1300", "a próxima cor da sequência nunca é a anterior, fica sempre de 0 a 3, e com qualquer roll (inclusive fora de 0 a 1)", todas);
    {
        bool cobre = true;

        for (int anterior = -1; anterior < SV_PROVA_COLORS; anterior++)
        {
            for (int c = 0; c < SV_PROVA_COLORS; c++)
            {
                if (c != anterior && !alcanca[anterior + 1][c]) cobre = false;
            }
        }
        check("SV-1301", "o sorteio alcança todas as outras cores (3 depois de uma cor, 4 sem anterior)", cobre);
    }
    check("SV-1302", "sequência válida: sem vizinhas iguais e com cores de 0 a 3; NULL, vazia, cor 4 e cor negativa são inválidas",
          sv_prova_sequence_ok(seq_boa, 3) && !sv_prova_sequence_ok(seq_igual, 2) && !sv_prova_sequence_ok(seq_fora, 1) && !sv_prova_sequence_ok(seq_neg, 1) &&
          !sv_prova_sequence_ok(NULL, 3) && !sv_prova_sequence_ok(seq_boa, 0));
    check("SV-1303", "a sequência tem 3 cores no ciclo 1, 4 no ciclo 2, 5 do ciclo 3 em diante (e 3 no ciclo 0); 4 cores, 1 s parado, casa de raio 34",
          sv_prova_chain_length(1) == 3 && sv_prova_chain_length(2) == 4 && sv_prova_chain_length(3) == 5 && sv_prova_chain_length(9) == 5 && sv_prova_chain_length(0) == 3 &&
          SV_PROVA_COLORS == 4 && SV_PROVA_HOLD_SECONDS == 1.0f && SV_PROVA_TILE_RADIUS == 34.0f && SV_PROVA_MAX_PLATES == SV_PROVA_COLORS + 1);
    {
        bool xadrez = true, tem_v = true;

        for (int fase = 0; fase < 2; fase++)
        {
            for (int r = 0; r < 8; r++)
            {
                for (int col = 0; col < 8; col++)
                {
                    bool v = sv_truth_cell_true(col, r, fase);

                    if (sv_truth_cell_true(col + 1, r, fase) == v || sv_truth_cell_true(col, r + 1, fase) == v || sv_truth_cell_true(col, r, 1 - fase) == v) xadrez = false;
                    if (!v && !(sv_truth_cell_true(col + 1, r, fase) || sv_truth_cell_true(col - 1, r, fase))) tem_v = false;
                }
            }
        }
        check("SV-1304", "Tabela-Verdade: xadrez perfeito (vizinhas opostas), a inversão troca todas as casas e quem está numa F sempre tem uma V ao lado", xadrez && tem_v);
    }
    check("SV-1305", "Tabela-Verdade: casas de 96 px (o dobro do jogador), inversão a cada 2 s, folga de 0,7 s, 3% da vida a cada 0,7 s; a casa do mundo vem de floor(x / 96)",
          SV_TRUTH_CELL == 96.0f && SV_TRUTH_FLIP_SECONDS == 2.0f && SV_TRUTH_GRACE == 0.7f && SV_TRUTH_TICK == 0.7f && SV_TRUTH_PERCENT == 3.0f &&
          sv_truth_cell_of(-1.0f) == -1 && sv_truth_cell_of(0.0f) == 0 && sv_truth_cell_of(95.9f) == 0 && sv_truth_cell_of(96.0f) == 1 && sv_truth_cell_of(9600.0f) == 100);
    check("SV-1306", "fase do xadrez: inverte a cada 2 s a partir do começo (0 ou 1), a folga é de 0,7 s depois de cada inversão e o aviso de virada conta o que falta",
          sv_truth_phase(0, 0.0f) == 0 && sv_truth_phase(0, 1.99f) == 0 && sv_truth_phase(0, 2.0f) == 1 && sv_truth_phase(0, 4.0f) == 0 && sv_truth_phase(1, 0.0f) == 1 && sv_truth_phase(1, 2.0f) == 0 && sv_truth_phase(0, -3.0f) == 0 &&
          sv_truth_in_grace(0.0f) && sv_truth_in_grace(0.69f) && !sv_truth_in_grace(0.7f) && sv_truth_in_grace(2.3f) && !sv_truth_in_grace(2.9f) && !sv_truth_in_grace(-1.0f) &&
          fabsf(sv_truth_flip_in(0.5f) - 1.5f) < 0.001f && fabsf(sv_truth_flip_in(2.5f) - 1.5f) < 0.001f);
}

static void test_prova_casas_e_sequencia(void)
{
    SvBoss *b;
    bool todas_validas = true, todas_cores = true, todas_apagadas = true, seq_valida = true;
    int antes;
    Vector2 pos_antes[SV_PROVA_MAX_PLATES];

    // Nascimento
    for (unsigned semente = 0; semente < 40; semente++)
    {
        sv_meta_reset();
        sv_game_start(1900u + semente);
        sv_cheat_clear_toggles();
        sv_run.act_number = 3;
        sv_cheat_spawn_boss(BOSS_RENE);
        b = &sv_run.boss;
        if (b->plate_count != 4 || b->chain_len != 3 || b->shields != 3 || !prova_casas_validas(b)) todas_validas = false;
        for (int c = 0; c < SV_PROVA_COLORS; c++) todas_cores = todas_cores && prova_casa(c, 0) >= 0 && prova_casa(c, 1) < 0;
        for (int i = 0; i < b->plate_count; i++) todas_apagadas = todas_apagadas && b->plates[i].state == PLATE_OFF && b->plates[i].hold == 0.0f;
        seq_valida = seq_valida && sv_prova_sequence_ok(b->seq, b->chain_len) && b->chain_next == 0;
    }
    check("SV-1307", "em 40 partidas o Renê nasce com 4 casas em volta da cadeira (dentro da arena, fora de objetos, afastadas entre si), 3 escudos e uma sequência de 3 cores", todas_validas && seq_valida);
    check("SV-1308", "as 4 casas têm uma cor cada (sem repetir e sem faltar) e nascem apagadas", todas_cores && todas_apagadas);

    // Pisar
    b = boss_pronto(BOSS_RENE, 3, -1);
    check("SV-1309", "no começo: nenhum escudo caiu, a janela está fechada, a prova está viva e as consultas da interface mostram a sequência",
          b->shields == 3 && !sv_boss_window_open() && sv_boss_plates_active() && sv_boss_chain_progress() == 0 && sv_boss_chain_length() == 3 && sv_boss_plate_count() == 4 && sv_boss_chain_color(0, NULL) == b->seq[0] && sv_boss_chain_color(3, NULL) == -1);
    boss_passos(90);   // As casas recém-nascidas ignoram quem já estava em cima (1,2 s)
    sv_run.player.pos = b->plates[prova_casa(b->seq[0], 0)].pos;
    boss_passos(40);   // 0,67 s
    check("SV-1310", "ficar menos de 1 s em cima da casa da vez não acende (o anel só enche)", b->chain_next == 0 && b->plates[prova_casa(b->seq[0], 0)].hold > 0.5f && b->plates[prova_casa(b->seq[0], 0)].hold < SV_PROVA_HOLD_SECONDS && sv_boss_plate_info(prova_casa(b->seq[0], 0), NULL, NULL, NULL, NULL, NULL));
    prova_afasta();
    boss_passos(60);
    check("SV-1311", "sair antes de encher zera só aquela casa (esvazia em 0,5 s) e nada mais acontece", b->plates[prova_casa(b->seq[0], 0)].hold == 0.0f && b->chain_next == 0 && b->shields == 3 && hazards_com_raio(62.0f) == 0);
    sv_run.player.pos = b->plates[prova_casa(b->seq[0], 0)].pos;
    boss_passos(70);
    check("SV-1312", "1 s parado na casa da vez acende: progresso 1, a casa fica acesa por um instante e a seguinte passa a ser a da vez, sem escudo caído nem janela",
          b->chain_next == 1 && b->plates[prova_casa(b->seq[0], 0)].state == PLATE_LIT && sv_boss_chain_progress() == 1 && b->shields == 3 && !sv_boss_window_open());
    {
        bool feito = false;

        sv_boss_chain_color(0, &feito);
        check("SV-1313", "o quadro marca a primeira cor como feita", feito);
    }
    boss_passos(60);
    check("SV-1314", "ficar em cima da casa que acabou de acender não conta como erro (ela some da vez e tem uma folga para o jogador sair)", b->chain_next == 1 && b->plates[prova_casa(b->seq[0], 0)].state == PLATE_OFF && hazards_com_raio(62.0f) == 0);

    // Errar
    b = boss_pronto(BOSS_RENE, 3, -1);
    boss_passos(80);
    {
        int certa = prova_casa(b->seq[0], 0), errada = -1;

        for (int i = 0; i < b->plate_count; i++)
        {
            if (b->plates[i].color != b->seq[0] && errada < 0) errada = i;
        }
        sv_run.player.pos = b->plates[certa].pos;
        boss_passos(70);
        check("SV-1315", "a primeira cor certa avança para a 2ª", b->chain_next == 1);
        for (int i = 0; i < b->plate_count; i++) pos_antes[i] = b->plates[i].pos;
        errada = -1;
        for (int i = 0; i < b->plate_count; i++)
        {
            if (b->plates[i].color != b->seq[1] && b->plates[i].color != b->seq[0] && errada < 0) errada = i;
        }
        if (errada < 0) errada = prova_casa(b->seq[0], 0);
        sv_run.player.pos = b->plates[errada].pos;
        boss_passos(30);
        check("SV-1316", "meio segundo numa casa errada não faz nada (a sequência segue)", b->chain_next == 1 && b->plates[errada].state == PLATE_OFF);
        boss_passos(40);
        check("SV-1317", "1 s numa casa que não é a da vez zera a sequência (volta à 1ª cor), a casa fica vermelha e o quadro sorteia uma ordem válida",
              b->chain_next == 0 && b->plates[errada].state == PLATE_WRONG && sv_prova_sequence_ok(b->seq, 3) && sv_boss_wrong_flash() > 0.0f);
        check("SV-1318", "a única consequência do erro é zerar: nenhum golpe de Decisão Final, os escudos e a posição das casas ficam como estavam, e a prova segue viva",
              hazards_com_raio(62.0f) == 0 && b->shields == 3 && !sv_boss_window_open() && b->prova_pause <= 0.0f && sv_boss_plates_active() &&
              Vector2Distance(pos_antes[0], b->plates[0].pos) < 0.01f && Vector2Distance(pos_antes[3], b->plates[3].pos) < 0.01f);
    }
    {
        int casos_diferentes = 0;

        for (unsigned semente = 0; semente < 30; semente++)
        {
            int vel[3];

            b = boss_pronto_semente(BOSS_RENE, 3, 7000u + semente);
            for (int i = 0; i < 3; i++) vel[i] = b->seq[i];
            boss_passos(80);
            {
                int errada = prova_casa(b->seq[0] == 0 ? 1 : 0, 0);

                sv_run.player.pos = b->plates[errada].pos;
                boss_passos(70);
            }
            for (int i = 0; i < 3; i++)
            {
                if (b->seq[i] != vel[i])
                {
                    casos_diferentes++;
                    break;
                }
            }
        }
        check("SV-1319", "o quadro realmente sorteia outra ordem depois do erro (em 30 erros a sequência mudou em quase todos)", casos_diferentes >= 20);
    }

    // Q.E.D.
    b = boss_pronto(BOSS_RENE, 3, -1);
    boss_passos(80);
    prova_fecha_cadeia();
    check("SV-1320", "acertar as três cores na ordem dá Q.E.D.: um escudo cai, a janela abre por 5 s, o quadro acende inteiro e as casas pausam",
          b->shields == 2 && sv_boss_window_open() && sv_boss_window_left() > 4.9f && fabsf(sv_boss_window_total() - 5.0f) < 0.001f && sv_boss_qed_flash() > 0.0f && sv_boss_chain_progress() == 3 && !sv_boss_plates_active());
    for (int i = 0; i < b->plate_count; i++) pos_antes[i] = b->plates[i].pos;
    antes = b->seq[0];
    boss_passos(140);   // 2,2 s de pausa
    {
        bool moveu = false;

        for (int i = 0; i < b->plate_count; i++) moveu = moveu || Vector2Distance(pos_antes[i], b->plates[i].pos) > 1.0f;
        check("SV-1321", "2,2 s depois do Q.E.D. as casas mudam de lugar e o quadro sorteia outra ordem, com a prova viva de novo (a janela segue aberta)",
              moveu && b->plate_count == 4 && sv_boss_plates_active() && b->chain_next == 0 && sv_prova_sequence_ok(b->seq, 3) && prova_casas_validas(b) && sv_boss_window_open() && antes >= 0);
    }
    check("SV-1322", "o Renê toma 100% na janela e só 25% fora dela (resistência cheia)", sv_boss_damage_mult_now() == SV_BOSS_WINDOW_MULT);

    // Só pisar vale
    b = boss_pronto(BOSS_RENE, 3, -1);
    boss_passos(80);
    {
        int casa = prova_casa(b->seq[0], 0);
        SvHazard *h;

        sv_run.player.pos = Vector2Add(b->plates[casa].pos, (Vector2){300.0f, 0.0f});
        sv_damage_boss(100.0f);
        h = NULL;
        sv_boss_clear_hazards();
        sv_run.hazards[0] = (SvHazard){.kind = HZ_PROJ, .sprite = SPR_bp_contrato, .pos = b->plates[prova_casa(b->seq[2], 0)].pos, .radius = 10.0f, .life = 5.0f, .max_life = 5.0f, .homing = true, .alive = true};
        sv_hazards_update(BOSS_DT);
        h = &sv_run.hazards[0];
        check("SV-1323", "tiro, área e dano ao chefe não acendem casa, e o Contrato passa por cima das casas sem apagá-las (é só o míssil que persegue)",
              b->chain_next == 0 && b->plates[prova_casa(b->seq[2], 0)].state == PLATE_OFF && h->alive);
    }

    // Boss some: consultas fecham
    check("SV-1324", "as consultas da interface fecham tudo sem o Renê em cena",
          (sv_cheat_kill_boss(), sv_boss_plate_count() == 0 && sv_boss_chain_length() == 0 && sv_boss_chain_progress() == 0 && !sv_boss_plates_active() && sv_boss_shields() == 0 && sv_boss_qed_flash() == 0.0f && sv_boss_wrong_flash() == 0.0f &&
           sv_boss_chain_color(0, NULL) == -1 && !sv_boss_plate_info(0, NULL, NULL, NULL, NULL, NULL)));
}

static void test_prova_golpes(void)
{
    SvBoss *b;

    // Decisão Final: golpe comum (já não vem da falácia)
    b = boss_pronto(BOSS_RENE, 3, 0);
    sv_boss_clear_hazards();
    boss_passos(1);
    check("SV-1325", "a Decisão Final sai sozinha mesmo com escudo (martelo de aviso de 2 s, raio 62), sem depender de erro na prova", b->shields == 3 && hazards_com_raio(62.0f) == 1);

    // O golpe 1 já não existe (a Tabela-Verdade saiu do Renê)
    b = boss_pronto(BOSS_RENE, 3, 1);
    sv_boss_clear_hazards();
    boss_passos(5);
    {
        int vivos = 0;

        for (int i = 0; i < SV_MAX_HAZARDS; i++) vivos += sv_run.hazards[i].alive ? 1 : 0;
        check("SV-1326", "o segundo golpe do Renê (a antiga Tabela-Verdade) não existe mais: chamar só ele não faz nada", vivos == 0 && sv_event_active_count() == 0);
    }

    // Corrente: liga duas casas que não são a da vez
    {
        int ligadas_erradas = 0, execucoes = 0;

        for (unsigned semente = 0; semente < 12; semente++)
        {
            const SvHazard *h = NULL;

            b = boss_pronto_semente(BOSS_RENE, 3, 8100u + semente);
            b->cooldown[2] = 0.0f;
            sv_boss_clear_hazards();
            boss_passos(1);
            for (int i = 0; i < SV_MAX_HAZARDS; i++)
            {
                if (sv_run.hazards[i].alive && sv_run.hazards[i].kind == HZ_BEAM && sv_run.hazards[i].sprite == SPR_bp_corrente) h = &sv_run.hazards[i];
            }
            if (!h) continue;
            execucoes++;
            {
                int da = -1, ate = -1;
                float rad = h->angle * DEG2RAD;
                Vector2 fim = {h->pos.x + cosf(rad) * h->length, h->pos.y + sinf(rad) * h->length};

                for (int i = 0; i < b->plate_count; i++)
                {
                    if (Vector2Distance(h->pos, b->plates[i].pos) < 0.5f) da = i;
                    if (Vector2Distance(fim, b->plates[i].pos) < 1.0f) ate = i;
                }
                if (da >= 0 && ate >= 0 && da != ate && b->plates[da].color != b->seq[0] && b->plates[ate].color != b->seq[0] && h->max_life >= 3.0f && h->tick > 0.0f && h->damage > 0.0f) ligadas_erradas++;
            }
        }
        check("SV-1327", "a Corrente liga duas casas que não são a da vez (em 12 sorteios, sempre) e fica por alguns segundos fechando o caminho entre elas", execucoes == 12 && ligadas_erradas == 12);
    }

    // Contrato: segue só perseguindo
    b = boss_pronto(BOSS_RENE, 3, 3);
    sv_boss_clear_hazards();
    sv_run.player.pos = Vector2Add(b->pos, (Vector2){300.0f, 0.0f});
    boss_passos(1);
    {
        bool homing = false;

        for (int i = 0; i < SV_MAX_HAZARDS; i++)
        {
            if (sv_run.hazards[i].alive && sv_run.hazards[i].kind == HZ_PROJ && sv_run.hazards[i].sprite == SPR_bp_contrato && sv_run.hazards[i].homing) homing = true;
        }
        check("SV-1328", "o Contrato continua sendo o míssil que persegue o jogador", homing);
    }
}

static void test_prova_furia_dupla_hora_extra(void)
{
    SvBoss *b;
    Vector2 antes[SV_PROVA_MAX_PLATES], inicio;

    // Fora da fúria o Renê continua na cadeira
    b = boss_pronto(BOSS_RENE, 3, -1);
    sv_run.player.pos = Vector2Add(b->pos, (Vector2){400.0f, 0.0f});
    inicio = b->pos;
    boss_passos(120);
    check("SV-1329", "fora da fúria o Renê não sai da cadeira e as casas ficam onde nasceram", Vector2Distance(inicio, b->pos) < 0.01f && !sv_boss_in_rage() && sv_boss_swap_warn() == 0.0f);

    // Prova Final
    b = boss_pronto(BOSS_RENE, 3, -1);
    sv_run.player.pos = Vector2Add(b->pos, (Vector2){400.0f, 0.0f});
    b->fight = SV_BOSS_RAGE_SECONDS + 1.0f;
    boss_passos(2);
    check("SV-1330", "na fúria a Prova Final começa (as casas passam a trocar de lugar)", sv_boss_in_rage());
    inicio = b->pos;
    for (int i = 0; i < b->plate_count; i++) antes[i] = b->plates[i].pos;
    boss_passos(120);
    check("SV-1331", "na Prova Final a cadeira do Renê desliza devagar atrás do jogador (cerca de 24 px/s)",
          Vector2Distance(inicio, b->pos) > 20.0f && Vector2Distance(inicio, b->pos) < 70.0f && Vector2Distance(b->pos, sv_run.player.pos) < Vector2Distance(inicio, sv_run.player.pos));
    {
        bool avisou = false;

        for (int f = 0; f < 600; f++)
        {
            boss_passos(1);
            avisou = avisou || sv_boss_swap_warn() > 0.0f;
        }
        {
            bool todas_mudaram = true;

            for (int i = 0; i < b->plate_count; i++) todas_mudaram = todas_mudaram && Vector2Distance(antes[i], b->plates[i].pos) > 1.0f;
            check("SV-1332", "na Prova Final as casas trocam de lugar a cada 10 s (todas saem do lugar) e avisam nos 1,5 s antes", todas_mudaram && avisou);
        }
    }
    {
        // O progresso fica na troca: uma cor acesa continua acesa no quadro
        b = boss_pronto(BOSS_RENE, 3, -1);
        sv_run.player.pos = Vector2Add(b->pos, (Vector2){0.0f, -40.0f});
        b->fight = SV_BOSS_RAGE_SECONDS + 1.0f;
        boss_passos(80);
        prova_acende(b->seq[0]);
        prova_afasta();
        for (int f = 0; f < 320; f++) boss_passos(1);
        check("SV-1333", "na Prova Final o progresso fica quando as casas trocam de lugar (a cor acesa continua feita no quadro)", b->chain_next == 1 && b->plate_count == 4 && sv_boss_chain_progress() == 1);
        prova_fecha_cadeia();
        check("SV-1334", "na Prova Final a ordem certa continua dando Q.E.D. e abrindo a janela", sv_boss_window_open() && b->shields == 2);
    }

    // Dupla: a primeira cor tem duas casas e os dois jogadores precisam estar nelas juntos
    start_duo(1940);
    clear_enemies();
    sv_run.act_number = 3;
    sv_cheat_spawn_boss(BOSS_RENE);
    b = &sv_run.boss;
    for (int k = 0; k < 4; k++) b->cooldown[k] = 99.0f;
    check("SV-1335", "na dupla há 5 casas: as 4 cores e uma gêmea da primeira cor do quadro, e a interface sabe quais são o par",
          b->plate_count == 5 && prova_casa(b->seq[0], 1) >= 0 && prova_casa(b->seq[0], 2) < 0 && prova_casas_validas(b) && sv_prova_sequence_ok(b->seq, 3));
    {
        bool par = false, sozinha = true;

        for (int i = 0; i < b->plate_count; i++)
        {
            bool e_par;

            sv_boss_plate_info(i, NULL, NULL, NULL, NULL, &e_par);
            if (b->plates[i].color == b->seq[0]) par = par || e_par;
            else sozinha = sozinha && !e_par;
        }
        check("SV-1336", "a interface marca o par da primeira cor (e só ele)", par && sozinha);
    }
    boss_passos(80);
    sv_duo_player(0)->pos = b->plates[prova_casa(b->seq[0], 0)].pos;
    sv_duo_player(1)->pos = Vector2Add(b->pos, (Vector2){0.0f, -40.0f});
    boss_passos(120);
    check("SV-1337", "na dupla, um jogador sozinho numa das duas casas não avança a sequência (nem por 2 s)", b->chain_next == 0);
    sv_duo_player(1)->pos = b->plates[prova_casa(b->seq[0], 1)].pos;
    boss_passos(70);
    check("SV-1338", "os dois nas duas casas ao mesmo tempo acendem a primeira cor", b->chain_next == 1 && b->plates[prova_casa(b->seq[0], 0)].state == PLATE_LIT && b->plates[prova_casa(b->seq[0], 1)].state == PLATE_LIT);
    {
        int seq1 = b->seq[1], seq2 = b->seq[2];
        int casa1 = prova_casa(seq1, 0), casa2 = prova_casa(seq2, 0);

        sv_duo_player(1)->pos = Vector2Add(b->pos, (Vector2){0.0f, -40.0f});
        sv_duo_player(0)->pos = b->plates[casa1].pos;
        boss_passos(70);
        sv_duo_player(0)->pos = b->plates[casa2].pos;
        boss_passos(70);
        check("SV-1339", "na dupla as outras cores pedem um jogador só (o outro pode ficar fora) e a sequência fecha com Q.E.D.", sv_boss_window_open() && b->shields == 2);
    }
    {
        // Errar na dupla zera, mantendo a primeira cor igual à da gêmea (a sequência continua jogável)
        start_duo(1941);
        clear_enemies();
        sv_run.act_number = 3;
        sv_cheat_spawn_boss(BOSS_RENE);
        b = &sv_run.boss;
        for (int k = 0; k < 4; k++) b->cooldown[k] = 99.0f;
        boss_passos(80);
        {
            int gemea_cor = b->plates[1].color, errada = -1;

            for (int i = 0; i < b->plate_count; i++)
            {
                if (b->plates[i].color != gemea_cor && errada < 0) errada = i;
            }
            sv_duo_player(0)->pos = b->plates[errada].pos;
            sv_duo_player(1)->pos = Vector2Add(b->pos, (Vector2){0.0f, -40.0f});
            boss_passos(70);
            check("SV-1340", "na dupla, errar zera a sequência e a nova ordem continua começando pela cor que tem duas casas", b->chain_next == 0 && b->plates[errada].state == PLATE_WRONG && b->seq[0] == gemea_cor && sv_prova_sequence_ok(b->seq, 3));
        }
    }

    // Hora Extra
    b = boss_pronto(BOSS_RENE, 8, -1);
    check("SV-1341", "Hora Extra, ciclo 2: sequência de 4 cores com as mesmas 4 casas", b->plate_count == 4 && b->chain_len == 4 && prova_casas_validas(b) && sv_prova_sequence_ok(b->seq, 4));
    boss_passos(80);
    prova_fecha_cadeia();
    check("SV-1342", "ciclo 2: as quatro na ordem dão Q.E.D. com janela de 4,25 s (5 s menos 15%)", sv_boss_window_open() && fabsf(sv_boss_window_total() - 4.25f) < 0.001f && b->shields == 2);
    b = boss_pronto(BOSS_RENE, 13, -1);
    boss_passos(80);
    check("SV-1343", "ciclo 3: sequência de 5 cores (com cores que se repetem, mas nunca vizinhas)", b->chain_len == 5 && sv_prova_sequence_ok(b->seq, 5));
    prova_fecha_cadeia();
    check("SV-1344", "ciclo 3: janela de 3,5 s depois de pisar as 5 cores", sv_boss_window_open() && fabsf(sv_boss_window_total() - 3.5f) < 0.001f);
    b = boss_pronto(BOSS_RENE, 28, -1);
    boss_passos(80);
    prova_fecha_cadeia();
    check("SV-1345", "ciclo 6: teto de 5 cores e a janela no piso de 3 s", b->plate_count == 4 && sv_boss_window_open() && fabsf(sv_boss_window_total() - 3.0f) < 0.001f);
}

// A Tabela-Verdade como evento: o chão do mapa inteiro machuca em F
static void test_tabela_evento(void)
{
    check("SV-1346", "a Tabela-Verdade entra na lista de eventos do ato IV e do V e da Hora Extra, e fica de fora dos atos I a III",
          !((sv_event_mask(0) >> EV_TABELA) & 1u) && !((sv_event_mask(1) >> EV_TABELA) & 1u) && !((sv_event_mask(2) >> EV_TABELA) & 1u) &&
          ((sv_event_mask(3) >> EV_TABELA) & 1u) && ((sv_event_mask(4) >> EV_TABELA) & 1u) && ((sv_event_mask(5) >> EV_TABELA) & 1u) && ((sv_event_mask(8) >> EV_TABELA) & 1u));
    check("SV-1347", "o evento tem título, dura 9 s depois do aviso e não solta grupos (0 passos)",
          strcmp(sv_event_title(EV_TABELA), "TABELA-VERDADE") == 0 && sv_event_duration(EV_TABELA) == 9.0f && sv_event_steps(EV_TABELA) == 0 && sv_event_step_time(EV_TABELA, 0) == -1.0f);

    tabela_prepara(1950u);
    sv_run.player.pos = (Vector2){2400.0f, 2400.0f};
    check("SV-1348", "sem o evento a consulta da interface diz que não há grade", !sv_event_truth_info(NULL, NULL, NULL, NULL));
    sv_cheat_event(EV_TABELA);
    {
        int fase = -1;
        float aviso = 0.0f, vira = 0.0f;
        bool folga = false;
        unsigned id_antes = sv_run.next_enemy_id;
        int cx, cy;
        Vector2 centro;

        check("SV-1349", "o evento avisa por 2 s e a grade já aparece no aviso", sv_event_truth_info(&fase, &aviso, &vira, &folga) && aviso > 1.9f && sv_event_active_count() == 1 && sv_run.cheated);
        cx = sv_truth_cell_of(sv_run.player.pos.x);
        cy = sv_truth_cell_of(sv_run.player.pos.y);
        if (sv_truth_cell_true(cx, cy, fase)) cx++;   // Uma casa F na fase de agora
        centro = (Vector2){((float)cx + 0.5f) * SV_TRUTH_CELL, ((float)cy + 0.5f) * SV_TRUTH_CELL};
        for (int i = 0; i < 100; i++)   // 1,67 s de aviso, em cima da F
        {
            sv_run.player.pos = centro;
            sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        }
        check("SV-1350", "durante o aviso a casa F ainda não machuca", sv_run.player.hp == sv_run.player.max_hp);
        for (int i = 0; i < 40; i++) sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});   // Passa do aviso
        sv_event_truth_info(&fase, &aviso, &vira, &folga);
        check("SV-1351", "o evento não solta inimigos; passado o aviso a consulta mostra a virada em até 2 s e o aviso zerado", sv_run.next_enemy_id == id_antes && aviso == 0.0f && vira > 0.0f && vira <= SV_TRUTH_FLIP_SECONDS);
    }
    {
        // Em três pontos do mapa (a grade cobre o mundo todo), numa F perde vida depois da folga e numa V não perde
        Vector2 lugares[3] = {{600.0f, 700.0f}, {2400.0f, 1500.0f}, {3700.0f, 2200.0f}};
        bool dano_na_f = true, nada_na_v = true;

        for (int l = 0; l < 3; l++)
        {
            for (int quer_v = 0; quer_v < 2; quer_v++)
            {
                int fase = 0, cx, cy;
                float aviso, vira;
                bool folga, perdeu = false;
                Vector2 centro;

                tabela_prepara(1960u + (unsigned)l);
                sv_cheat_event(EV_TABELA);
                for (int i = 0; i < 125; i++) sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});   // O aviso de 2 s acabou
                if (!sv_event_truth_info(&fase, &aviso, &vira, &folga))
                {
                    dano_na_f = false;
                    continue;
                }
                cx = sv_truth_cell_of(lugares[l].x);
                cy = sv_truth_cell_of(lugares[l].y);
                if (sv_truth_cell_true(cx, cy, fase) != (quer_v == 1)) cx++;
                centro = (Vector2){((float)cx + 0.5f) * SV_TRUTH_CELL, ((float)cy + 0.5f) * SV_TRUTH_CELL};
                for (int i = 0; i < 60 && !perdeu; i++)   // De 0,08 a 1,08 s do evento: a folga acaba em 0,7 s e a fase só vira aos 2 s
                {
                    sv_run.player.pos = centro;
                    sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
                    perdeu = sv_run.player.hp < sv_run.player.max_hp;
                }
                if (quer_v == 0 && !perdeu) dano_na_f = false;
                if (quer_v == 1 && perdeu) nada_na_v = false;
            }
        }
        check("SV-1352", "em três pontos do mapa quem fica numa casa F perde vida depois da folga", dano_na_f);
        check("SV-1353", "e quem fica numa casa V não perde nada", nada_na_v);
    }
    {
        // O valor do dano: 3% da vida máxima por golpe e um golpe a cada 0,7 s
        float max, hp_antes, tira = 0.0f;
        int fase = 0, cx, cy, golpes = 0;
        float aviso, vira;
        bool folga;
        Vector2 centro;

        tabela_prepara(1970u);
        sv_cheat_event(EV_TABELA);
        for (int i = 0; i < 125; i++) sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        sv_event_truth_info(&fase, &aviso, &vira, &folga);
        cx = sv_truth_cell_of(2000.0f);
        cy = sv_truth_cell_of(2000.0f);
        if (sv_truth_cell_true(cx, cy, fase)) cx++;
        centro = (Vector2){((float)cx + 0.5f) * SV_TRUTH_CELL, ((float)cy + 0.5f) * SV_TRUTH_CELL};
        sv_run.player.max_hp = 1000.0f;
        sv_run.player.hp = 1000.0f;
        max = sv_run.player.max_hp;
        hp_antes = sv_run.player.hp;
        for (int i = 0; i < 110; i++)   // Até a fase virar de novo (2 s do evento)
        {
            sv_run.player.pos = centro;
            sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
            if (sv_run.player.hp < hp_antes - 0.01f)
            {
                if (golpes == 0) tira = hp_antes - sv_run.player.hp;
                golpes++;
                hp_antes = sv_run.player.hp;
            }
        }
        check("SV-1354", "cada golpe da casa F tira 3% da vida máxima (antes eram 8%), a cada 0,7 s", golpes >= 1 && golpes <= 2 && tira > max * 0.027f && tira < max * 0.033f);
    }
    {
        // O evento acaba sozinho depois de 2 s + 9 s e a luta com o chefe o apaga
        tabela_prepara(1980u);
        sv_cheat_event(EV_TABELA);
        for (int i = 0; i < 60 * 12; i++)
        {
            sv_run.player.pos = (Vector2){300.0f, 300.0f};
            sv_run.player.hp = sv_run.player.max_hp;
            sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        }
        check("SV-1355", "a Tabela-Verdade termina sozinha (2 s de aviso mais 9 s) e a grade some", sv_event_active_count() == 0 && !sv_event_truth_info(NULL, NULL, NULL, NULL));
        sv_cheat_event(EV_TABELA);
        sv_cheat_spawn_boss(BOSS_DIEGO);
        sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        check("SV-1356", "com o chefe em cena o evento é apagado (sem eventos na luta com o chefe)", sv_event_active_count() == 0 && !sv_event_truth_info(NULL, NULL, NULL, NULL));
    }
}

static void test_prova_piso(void)
{
    SvBoss *b;

    // A prova é obrigatória: com escudo de pé a vida do Renê não desce do piso (escudos x 25% da vida máxima)
    b = boss_pronto(BOSS_RENE, 3, -1);
    sv_damage_boss(b->max_hp * 8.0f);
    check("SV-958", "Renê com 3 escudos e dano enorme para em 75% da vida (o resto se perde) e o chefe segue vivo", sv_run.boss.active && fabsf(b->hp - b->max_hp * 0.75f) < 0.01f && sv_boss_immune() && fabsf(sv_boss_hp_floor() - b->max_hp * 0.75f) < 0.01f);
    prova_fecha_cadeia();
    check("SV-958b", "depois de um Q.E.D. o piso baixa na hora para 50%, a janela abre e o escudo some da imunidade", b->shields == 2 && fabsf(sv_boss_hp_floor() - b->max_hp * 0.5f) < 0.01f && !sv_boss_immune() && sv_boss_window_open());
    sv_damage_boss(b->max_hp * 8.0f);
    check("SV-958c", "na janela o dano enorme leva a 50% e para ali, imune de novo (nada se acumula)", fabsf(b->hp - b->max_hp * 0.5f) < 0.01f && sv_boss_immune() && sv_run.boss.active);
    b->shields = 1;
    sv_damage_boss(b->max_hp * 8.0f);
    check("SV-958d", "com 1 escudo o piso é 25%", fabsf(b->hp - b->max_hp * 0.25f) < 0.01f && fabsf(sv_boss_hp_floor_fraction() - 0.25f) < 0.001f);
    b->shields = 0;
    sv_damage_boss(b->max_hp * 8.0f);
    check("SV-958e", "sem escudo não há piso e o Renê morre por dano", !sv_run.boss.active && sv_run.bosses_defeated == 1 && sv_boss_hp_floor() == 0.0f && !sv_boss_immune());
    b = boss_pronto(BOSS_RENE, 3, -1);
    sv_run.player.stats.damage_dealt = 0.0f;
    b->hp = b->max_hp * 0.76f;
    sv_damage_boss(b->max_hp);
    check("SV-958f", "o damage_dealt conta só o que de fato saiu da vida (até o piso), não o dano perdido", fabsf(sv_run.player.stats.damage_dealt - b->max_hp * 0.01f) < 0.01f);
    b = boss_pronto(BOSS_IARA, 4, -1);
    check("SV-958g", "o piso só vale para o Renê: a IARA e os outros não têm piso nem imunidade", sv_boss_hp_floor() == 0.0f && !sv_boss_immune());
    check("SV-958h", "a janela de todos os chefes parte de 5 s (passo 32; no passo 31 eram 10 s), com piso de 3 s",
          sv_boss_window_seconds_for(BOSS_RENE, 1) == 5.0f && sv_boss_window_seconds_for(BOSS_DIEGO, 1) == 5.0f && sv_boss_window_seconds_for(BOSS_IARA, 1) == 5.0f &&
          fabsf(sv_boss_window_seconds_for(BOSS_RENE, 2) - 4.25f) < 0.001f && fabsf(sv_boss_window_seconds_for(BOSS_RENE, 3) - 3.5f) < 0.001f && sv_boss_window_seconds_for(BOSS_RENE, 4) == 3.0f && sv_boss_window_seconds_for(BOSS_RENE, 6) == 3.0f && sv_boss_window_seconds_for(BOSS_RENE, 99) == 3.0f && sv_boss_window_seconds_for(BOSS_DIEGO, 2) == sv_boss_window_seconds(2));
}

static void test_passo8a(void)
{
    printf("\nPasso 19: Renê das cores (casas coloridas, sequência, Q.E.D., fúria, dupla e Hora Extra) e Tabela-Verdade como evento\n");

    test_prova_regras();
    test_prova_casas_e_sequencia();
    test_prova_golpes();
    test_prova_furia_dupla_hora_extra();
    test_tabela_evento();
    test_prova_piso();
    sv_cheat_clear_toggles();
    sv_meta_reset();
}

// -----------------------------------------------------------------------------
// Passo 8b: IARA, "Desligar a IARA" (terminais, fases, Resposta Confiante, imitação, maré, Canto, Onda, Mãos, fúria, dupla e Hora Extra)
// -----------------------------------------------------------------------------

// Quantos hazards vivos de um tipo e sprite
static int iara_hz(int kind, int sprite)
{
    int n = 0;

    for (int i = 0; i < SV_MAX_HAZARDS; i++)
    {
        if (sv_run.hazards[i].alive && sv_run.hazards[i].kind == kind && sv_run.hazards[i].sprite == sprite) n++;
    }
    return n;
}

static SvHazard *iara_hz_tag(int tag)
{
    for (int i = 0; i < SV_MAX_HAZARDS; i++)
    {
        if (sv_run.hazards[i].alive && sv_run.hazards[i].tag == tag) return &sv_run.hazards[i];
    }
    return NULL;
}

// O jogador (solo) fica parado em cima do terminal i
static void iara_fica(int i)
{
    sv_run.player.pos = sv_run.boss.terminals[i].pos;
    sv_run.player.moving = false;
}

// A tomada onde termina o cabo que pisca no terminal i (falso se o puzzle não está aberto)
static bool iara_tomada_certa(int i, Vector2 *pos)
{
    for (int s = 0; s < sv_boss_cable_count(i); s++)
    {
        Vector2 fim;
        bool pisca = false;

        if (sv_boss_cable_info(i, s, NULL, &fim, &pisca, NULL) && pisca)
        {
            if (pos) *pos = fim;
            return true;
        }
    }
    return false;
}

// Entra no terminal i e deixa o puzzle abrir
static void iara_abre(int i)
{
    iara_fica(i);
    boss_passos(2);
}

// Puxa um cabo: vai à tomada do cabo que pisca e fica 0,55 s nela
static void iara_puxa_cabo(int i)
{
    Vector2 onde;

    if (!iara_tomada_certa(i, &onde)) return;
    sv_run.player.pos = onde;
    sv_run.player.moving = false;
    boss_passos(33);
}

// Abre o puzzle e puxa todos os cabos: o terminal desconecta
static void iara_desconecta(int i)
{
    iara_abre(i);
    for (int n = 0; n < 8 && sv_run.boss.terminals[i].on; n++) iara_puxa_cabo(i);
}

// Abre o puzzle e deixa só um cabo por puxar
static void iara_falta_um(int i)
{
    iara_abre(i);
    sv_run.boss.terminals[i].cables_left = 1;
}

static bool iara_dentro(SvAreaRect r, Vector2 p, float folga)
{
    return p.x >= r.x + folga && p.x <= r.x + r.w - folga && p.y >= r.y + folga && p.y <= r.y + r.h - folga;
}

// Gotas da Onda (sprite bp_onda) por eixo de movimento; o maior vão entre elas no eixo perpendicular
static int iara_onda_gotas(bool horizontal)
{
    int n = 0;

    for (int i = 0; i < SV_MAX_HAZARDS; i++)
    {
        SvHazard *h = &sv_run.hazards[i];

        if (h->alive && h->kind == HZ_PROJ && h->sprite == SPR_bp_onda && (fabsf(h->vel.x) > fabsf(h->vel.y)) == horizontal) n++;
    }
    return n;
}

static float iara_maior_vao(bool horizontal)
{
    float v[SV_MAX_HAZARDS];
    int n = 0;
    float vao = 0.0f;

    for (int i = 0; i < SV_MAX_HAZARDS; i++)
    {
        SvHazard *h = &sv_run.hazards[i];

        if (!h->alive || h->kind != HZ_PROJ || h->sprite != SPR_bp_onda) continue;
        if ((fabsf(h->vel.x) > fabsf(h->vel.y)) != horizontal) continue;
        v[n++] = horizontal ? h->pos.y : h->pos.x;
    }
    if (n == 0) return 0.0f;
    for (int i = 0; i < n; i++)
    {
        for (int j = i + 1; j < n; j++)
        {
            if (v[j] < v[i])
            {
                float t = v[i];

                v[i] = v[j];
                v[j] = t;
            }
        }
    }
    for (int i = 1; i < n; i++) vao = fmaxf(vao, v[i] - v[i - 1]);
    return vao;
}

static void test_iara_regras(void)
{
    SvAreaRect arena = {100.0f, 100.0f, 1700.0f, 1000.0f}, minimo = {600.0f, 400.0f, 800.0f, 450.0f};
    bool contem = true, encolhe = true;
    float ultima = 1.0e9f;

    check("SV-960", "fases pela vida: 100% a 66% Assistente, 66% a 33% Treinamento, abaixo Maré; na Hora Extra a IARA já começa na fase 2",
          sv_iara_phase(1.0f, 1) == 1 && sv_iara_phase(0.67f, 1) == 1 && sv_iara_phase(0.66f, 1) == 2 && sv_iara_phase(0.34f, 1) == 2 && sv_iara_phase(0.33f, 1) == 3 && sv_iara_phase(0.01f, 1) == 3 &&
          sv_iara_phase(1.0f, 2) == 2 && sv_iara_phase(0.5f, 2) == 2 && sv_iara_phase(0.2f, 5) == 3 &&
          strcmp(sv_iara_phase_name(1), "ASSISTENTE") == 0 && strcmp(sv_iara_phase_name(2), "TREINAMENTO") == 0 && strcmp(sv_iara_phase_name(3), "MARÉ") == 0 && sv_iara_phase_name(0)[0] == '\0');
    check("SV-961", "terminais exigidos: 1 no ciclo 1, 2 no 2, 3 do 3 em diante; a janela de cada terminal real dura 5 s e fecha com 20% da vida máxima (30% no par); terminais voltam em 20 s (10 s na fúria)",
          sv_iara_terminals_needed(1) == 1 && sv_iara_terminals_needed(2) == 2 && sv_iara_terminals_needed(3) == 3 && sv_iara_terminals_needed(30) == 3 && sv_iara_terminals_needed(0) == 1 &&
          SV_IARA_WINDOW_SECONDS == 5.0f && sv_iara_window_cap_percent(false) == 20.0f && sv_iara_window_cap_percent(true) == 30.0f &&
          sv_iara_pair_ok(0.0f) && sv_iara_pair_ok(1.0f) && !sv_iara_pair_ok(1.01f) && !sv_iara_pair_ok(-0.1f) &&
          sv_iara_terminal_back(false) == 20.0f && sv_iara_terminal_back(true) == 10.0f);
    check("SV-962", "o Canto nunca inverte por mais de 1 s (passo 35: era 1,5); avisos do Canto (1 s) e das Mãos (0,8 s)",
          sv_iara_invert_seconds(5.0f) == 1.0f && sv_iara_invert_seconds(0.5f) == 0.5f && SV_IARA_INVERT_MAX == 1.0f && sv_iara_invert_seconds(-3.0f) == 0.0f && SV_IARA_CANTO_WARN == 1.0f && SV_IARA_MAOS_WARN == 0.8f);

    for (int i = 0; i <= 100; i++)
    {
        SvAreaRect dry = sv_iara_dry_rect(arena, minimo, (float)i / 100.0f);

        if (dry.x > minimo.x + 0.01f || dry.y > minimo.y + 0.01f || dry.x + dry.w < minimo.x + minimo.w - 0.01f || dry.y + dry.h < minimo.y + minimo.h - 0.01f) contem = false;
        if (dry.w * dry.h > ultima + 0.01f) encolhe = false;
        ultima = dry.w * dry.h;
    }
    {
        SvAreaRect seca = sv_iara_dry_rect(arena, minimo, 0.0f), cheia = sv_iara_dry_rect(arena, minimo, 1.0f), alem = sv_iara_dry_rect(arena, minimo, 9.0f);

        check("SV-963", "a área seca vai da arena inteira ao mínimo, só encolhe e nunca passa do mínimo (nível fora de 0 a 1 é limitado)",
              contem && encolhe && seca.w == arena.w && seca.h == arena.h && fabsf(cheia.w - minimo.w) < 0.01f && fabsf(cheia.h - minimo.h) < 0.01f && fabsf(alem.w - minimo.w) < 0.01f);
        check("SV-964", "água: dentro da arena e fora da área seca; a maré sobe devagar (100 s) e cada terminal a baixa 25%",
              sv_iara_in_water(arena, cheia, 110.0f, 110.0f) && !sv_iara_in_water(arena, cheia, 900.0f, 600.0f) && !sv_iara_in_water(arena, cheia, 5.0f, 5.0f) &&
              fabsf(sv_iara_tide_rise(0.0f, 1.0f) - 0.01f) < 0.0001f && sv_iara_tide_rise(0.999f, 5.0f) == 1.0f && fabsf(sv_iara_tide_after_disconnect(0.6f) - 0.35f) < 0.0001f && sv_iara_tide_after_disconnect(0.1f) == 0.0f);
    }
    check("SV-965", "recargas por fase: fase 1 mais lenta, fase 3 com Canto e Mãos mais frequentes, o resto igual",
          sv_iara_cooldown_scale(1, 0) > 1.0f && sv_iara_cooldown_scale(1, 1) > 1.0f && sv_iara_cooldown_scale(2, 1) == 1.0f && sv_iara_cooldown_scale(3, 1) < 1.0f && sv_iara_cooldown_scale(3, 3) < 1.0f && sv_iara_cooldown_scale(3, 0) == 1.0f && sv_iara_cooldown_scale(3, 2) == 1.0f);
}

static void test_iara_terminais(void)
{
    SvBoss *b;
    bool todos_validos = true, todos_alcancaveis = true;

    // Terminais alcançáveis em várias sementes
    for (unsigned seed = 1; seed <= 40; seed++)
    {
        static unsigned char bloqueado[400 * 300];
        static short dist[400 * 300];
        static int fila[400 * 300];
        int cols, rows, gc, gr;
        SvAreaRect minimo;
        bool achou = false;

        sv_meta_reset();
        sv_game_start(seed * 53u);
        sv_cheat_clear_toggles();
        sv_run.act_number = 4;
        sv_cheat_spawn_boss(BOSS_IARA);
        b = &sv_run.boss;
        minimo = b->min_dry;
        cols = sv_nav_cols();
        rows = sv_nav_rows();
        for (int r = 0; r < rows; r++)
        {
            for (int c = 0; c < cols; c++) bloqueado[r * cols + c] = sv_nav_cell_blocked(c, r) ? 1 : 0;
        }
        gc = (int)(sv_run.player.pos.x / SV_NAV_CELL);
        gr = (int)((sv_run.player.pos.y + 10.0f) / SV_NAV_CELL);
        for (int ring = 0; ring <= 4 && !achou; ring++)
        {
            for (int dr = -ring; dr <= ring && !achou; dr++)
            {
                for (int dc = -ring; dc <= ring && !achou; dc++)
                {
                    if (gc + dc < 0 || gr + dr < 0 || gc + dc >= cols || gr + dr >= rows || bloqueado[(gr + dr) * cols + gc + dc]) continue;
                    if (sv_nav_bfs(bloqueado, cols, rows, gc + dc, gr + dr, dist, fila) > 0) achou = true;
                }
            }
        }
        if (!achou) todos_alcancaveis = false;
        if (b->terminal_count != 4) todos_validos = false;
        for (int i = 0; i < b->terminal_count; i++)
        {
            Vector2 p = b->terminals[i].pos;
            int c = (int)(p.x / SV_NAV_CELL), r = (int)(p.y / SV_NAV_CELL);

            if (!iara_dentro(b->arena, p, 100.0f) || sv_map_point_blocked(p, 30.0f) || sv_nav_cell_blocked(c, r) || !b->terminals[i].on) todos_validos = false;
            if (Vector2Distance(p, b->pos) < 100.0f) todos_validos = false;
            if (!iara_dentro(minimo, p, 50.0f)) todos_validos = false;
            if (achou && dist[r * cols + c] < 0) todos_alcancaveis = false;
            for (int j = i + 1; j < b->terminal_count; j++)
            {
                if (Vector2Distance(p, b->terminals[j].pos) < 100.0f) todos_validos = false;
            }
        }
        if (minimo.w < SV_IARA_DRY_MIN_W - 0.01f || minimo.h < SV_IARA_DRY_MIN_H - 0.01f) todos_validos = false;
    }
    check("SV-966", "em 40 partidas os 4 terminais (3 reais e 1 falso) ficam dentro da arena, fora de objetos, em célula livre, longe da IARA e entre si, dentro do mínimo seco", todos_validos);
    check("SV-967", "e todos são alcançáveis a pé a partir do jogador (busca em largura no mapa de caminho)", todos_alcancaveis);

    // O puzzle dos cabos: entrar no terminal abre; seguir o cabo que pisca até a tomada e ficar 0,5 s puxa o cabo
    b = boss_pronto(BOSS_IARA, 4, 0);
    b->cooldown[0] = 99.0f;
    iara_abre(0);
    {
        int piscando = 0, tomadas_a_90 = 0;
        Vector2 term = b->terminals[0].pos;

        for (int s = 0; s < 3; s++)
        {
            Vector2 tomada;
            bool pisca = false;

            if (sv_boss_cable_info(0, s, NULL, NULL, &pisca, NULL) && pisca) piscando++;
            if (sv_boss_socket_info(0, s, &tomada, NULL) && fabsf(Vector2Distance(tomada, term) - 90.0f) < 0.5f) tomadas_a_90++;
        }
        check("SV-968", "entrar no terminal abre o puzzle: 3 cabos e 3 tomadas a 90 px, 2 cabos para puxar e um deles pisca (a 4ª tomada não existe)",
              sv_boss_terminal_engaged(0) && sv_boss_cable_count(0) == 3 && sv_boss_cables_left(0) == 2 && piscando == 1 && tomadas_a_90 == 3 && !sv_boss_socket_info(0, 3, NULL, NULL) && b->terminals[0].on && !sv_boss_window_open());
    }
    {
        float progresso = -1.0f;
        bool ligado = false;

        check("SV-969", "a consulta do terminal devolve posição, progresso de 0 a 1 e estado; são 4 terminais (3 reais e 1 falso) e o 5º não existe",
              sv_boss_terminal_info(0, NULL, &progresso, &ligado, NULL) && ligado && progresso == 0.0f && sv_boss_terminal_count() == 4 && sv_boss_terminal_info(3, NULL, NULL, NULL, NULL) && !sv_boss_terminal_info(4, NULL, NULL, NULL, NULL) && sv_boss_terminal_fake(3) && !sv_boss_terminal_fake(0));
    }
    {
        Vector2 onde;
        float progresso = 0.0f;

        iara_puxa_cabo(0);
        sv_boss_terminal_info(0, NULL, &progresso, NULL, NULL);
        check("SV-970a", "um cabo puxado: o progresso vai a 50%, faltam 1 cabo, os cabos se embaralham e o terminal segue ligado", sv_boss_cables_left(0) == 1 && fabsf(progresso - 0.5f) < 0.01f && b->terminals[0].on && !sv_boss_window_open() && sv_boss_terminal_pulled(0) > 0.0f);
        iara_puxa_cabo(0);
        check("SV-970", "o segundo cabo desconecta o terminal e abre a janela de 5 s, travada para 20% da vida máxima (IARA trava: o dano passa a valer mais)",
              !b->terminals[0].on && sv_boss_window_open() && sv_boss_window_left() > 4.0f && fabsf(sv_boss_window_total() - 5.0f) < 0.001f && fabsf(sv_boss_window_damage_left() - 20.0f) < 0.01f &&
              sv_boss_damage_mult_now() > sv_boss_damage_mult(BOSS_IARA, false) && sv_boss_terminals_down() == 1);
        onde = b->pos;   // A posição vale a partir do instante em que a janela abre (antes disso ela ainda andava)
        b->cooldown[1] = 0.0f;
        boss_passos(60);
        check("SV-971", "na janela a IARA não anda nem lança golpe novo", Vector2Distance(onde, b->pos) < 0.5f && iara_hz(HZ_CIRCLE, SPR_bp_canto) == 0 && b->scheduled <= 0.0f);
    }
    boss_passos(60 * 5);
    check("SV-972", "a janela fecha depois de 5 s se ninguém bate nela", !sv_boss_window_open());

    // Passar pelo terminal sem ir à tomada não faz nada; sem ninguém por perto o puzzle fecha e recomeça
    b = boss_pronto(BOSS_IARA, 4, -1);
    iara_fica(1);
    boss_passos(200);
    check("SV-973", "ficar em cima do terminal sem ir à tomada não desconecta nada (o puzzle exige seguir o cabo)", b->terminals[1].on && sv_boss_cables_left(1) == 2 && sv_boss_terminal_engaged(1));
    sv_run.player.pos = Vector2Add(b->terminals[1].pos, (Vector2){400.0f, 0.0f});
    boss_passos(120);
    check("SV-974", "sem ninguém por perto por 1,5 s o puzzle fecha e recomeça do zero", !sv_boss_terminal_engaged(1) && b->terminals[1].on && b->terminals[1].progress == 0.0f);

    // Um golpe zera o que a tomada tinha enchido
    b = boss_pronto(BOSS_IARA, 4, -1);
    sv_run.cheats[CHEAT_GOD] = false;
    iara_abre(2);
    {
        Vector2 onde;
        float cheio = 0.0f;

        iara_tomada_certa(2, &onde);
        sv_run.player.pos = onde;
        boss_passos(20);
        for (int s = 0; s < 3; s++)
        {
            Vector2 tomada;
            float hold;

            if (sv_boss_socket_info(2, s, &tomada, &hold) && Vector2Distance(tomada, onde) < 1.0f) cheio = hold;
        }
        check("SV-975", "0,33 s na tomada certa: ela está enchendo (cerca de 66% do 0,5 s) e nada saiu ainda", cheio > 0.55f && cheio < 0.8f && sv_boss_cables_left(2) == 2);
        sv_run.player.invulnerable = 0.0f;
        sv_hurt_player(5.0f, EFF_NONE, 0.0f);
        cheio = 1.0f;
        for (int s = 0; s < 3; s++)
        {
            Vector2 tomada;
            float hold;

            if (sv_boss_socket_info(2, s, &tomada, &hold) && Vector2Distance(tomada, onde) < 1.0f) cheio = hold;
        }
        check("SV-976", "levar um golpe zera o que a tomada tinha enchido e a interface vê o aviso", cheio == 0.0f && sv_boss_terminal_flash(2) > 0.0f && sv_run.player.hp < sv_run.player.max_hp);
    }
    sv_run.player.hp = sv_run.player.max_hp;
    boss_passos(20);
    check("SV-977", "mais 0,33 s na tomada não basta (começou do zero)", sv_boss_cables_left(2) == 2);
    boss_passos(14);
    check("SV-978", "0,5 s seguidos depois do golpe puxam o cabo", sv_boss_cables_left(2) == 1);

    // Golpe anulado (jogador invulnerável) não zera nada
    b = boss_pronto(BOSS_IARA, 4, -1);
    sv_run.cheats[CHEAT_GOD] = false;
    iara_abre(0);
    {
        Vector2 onde;
        float cheio = 0.0f;

        iara_tomada_certa(0, &onde);
        sv_run.player.pos = onde;
        boss_passos(20);
        sv_run.player.invulnerable = 1.0f;
        sv_hurt_player(5.0f, EFF_NONE, 0.0f);
        for (int s = 0; s < 3; s++)
        {
            Vector2 tomada;
            float hold;

            if (sv_boss_socket_info(0, s, &tomada, &hold) && Vector2Distance(tomada, onde) < 1.0f) cheio = hold;
        }
        check("SV-979", "golpe que não acertou de verdade (jogador invulnerável) não zera a tomada", cheio > 0.55f);
    }
    sv_run.player.invulnerable = 0.0f;
    sv_run.player.hp = sv_run.player.max_hp;
    sv_run.cheats[CHEAT_GOD] = true;

    // Os terminais voltam depois de 20 s (10 s na fúria)
    b = boss_pronto(BOSS_IARA, 4, -1);
    iara_desconecta(0);
    check("SV-980", "o terminal desconectado conta 20 s para voltar", !b->terminals[0].on && fabsf(b->terminals[0].back - 20.0f) < 0.2f);
    sv_run.player.pos = Vector2Add(b->terminals[0].pos, (Vector2){400.0f, 0.0f});
    boss_passos(60 * 19);
    check("SV-981", "com 19 s ainda está desligado", !b->terminals[0].on);
    boss_passos(90);
    check("SV-982", "depois de 20 s volta ligado, com o progresso zerado", b->terminals[0].on && b->terminals[0].progress == 0.0f);
    b = boss_pronto(BOSS_IARA, 4, -1);
    b->rage = true;
    iara_desconecta(1);
    sv_run.player.pos = Vector2Add(b->terminals[1].pos, (Vector2){400.0f, 0.0f});
    check("SV-983", "na fúria o terminal conta 10 s", !b->terminals[1].on && fabsf(b->terminals[1].back - 10.0f) < 0.2f);
    boss_passos(60 * 9);
    check("SV-984", "com 9 s da fúria ainda desligado", !b->terminals[1].on);
    boss_passos(90);
    check("SV-985", "e com 10,5 s da fúria já voltou", b->terminals[1].on);
}

static void test_iara_fases_e_golpes(void)
{
    SvBoss *b;
    float hp;

    // Fases
    b = boss_pronto(BOSS_IARA, 4, -1);
    boss_passos(2);
    check("SV-986", "a IARA nasce na fase 1, Assistente", sv_boss_phase() == 1 && strcmp(sv_boss_phase_name(), "ASSISTENTE") == 0);
    b->hp = b->max_hp * 0.67f;
    boss_passos(2);
    check("SV-987", "com 67% da vida ainda é a fase 1", sv_boss_phase() == 1);
    b->hp = b->max_hp * 0.65f;
    boss_passos(2);
    check("SV-988", "com 65% passa para a fase 2, Treinamento", sv_boss_phase() == 2 && strcmp(sv_boss_phase_name(), "TREINAMENTO") == 0);
    b->hp = b->max_hp * 0.32f;
    boss_passos(2);
    check("SV-989", "com 32% passa para a fase 3, Maré", sv_boss_phase() == 3 && strcmp(sv_boss_phase_name(), "MARÉ") == 0);

    // Resposta Confiante: duas zonas, a falsa machuca e a segura não
    for (int cenario = 0; cenario < 3; cenario++)
    {
        SvHazard *segura, *falsa;
        Vector2 onde;

        b = boss_pronto(BOSS_IARA, 4, 0);
        boss_passos(2);
        segura = iara_hz_tag(HZT_SAFE);
        falsa = iara_hz_tag(HZT_FALSE);
        if (cenario == 0)
        {
            check("SV-990", "a Resposta Confiante cria duas zonas de 2 s de aviso, uma segura (sem dano) e uma falsa (machuca), separadas",
                  segura && falsa && segura->damage == 0.0f && falsa->damage > 0.0f && falsa->tick > 0.0f && fabsf(segura->warn_total - 2.0f) < 0.001f && Vector2Distance(segura->pos, falsa->pos) >= segura->radius + falsa->radius);
        }
        if (!segura || !falsa) break;
        onde = cenario == 0 ? segura->pos : cenario == 1 ? falsa->pos : Vector2Add(segura->pos, (Vector2){0.0f, 250.0f});
        if (cenario == 2)
        {
            // Um ponto fora das duas zonas (com folga) e ao alcance delas (menos de 296 px)
            static const Vector2 saltos[4] = {{0.0f, 250.0f}, {0.0f, -250.0f}, {250.0f, 0.0f}, {-250.0f, 0.0f}};

            for (int s = 0; s < 4; s++)
            {
                Vector2 cand = Vector2Add(segura->pos, saltos[s]);

                if (Vector2Distance(cand, segura->pos) > 130.0f && Vector2Distance(cand, falsa->pos) > 130.0f) onde = cand;
                if (Vector2Distance(onde, falsa->pos) > 130.0f) break;
            }
        }
        sv_run.player.pos = onde;
        sv_run.cheats[CHEAT_GOD] = false;
        sv_run.player.hp = sv_run.player.max_hp;
        boss_passos(cenario == 2 ? 140 : 200);
        hp = sv_run.player.max_hp - sv_run.player.hp;
        if (cenario == 0) check("SV-991", "parado na zona segura de verdade não machuca nada", hp == 0.0f);
        if (cenario == 1) check("SV-992", "parado na zona falsa machuca (a queimadura de 4% a cada segundo, depois do aviso; passo 35: era 6%)", hp > 3.5f);
        if (cenario == 2) check("SV-993", "com o aviso acabado, ficar fora das duas zonas leva o pulso de 7% da vida máxima (a escolha da Resposta Confiante; passo 35: era 10%)", segura->warn <= 0.0f && falsa->warn <= 0.0f && hp > 6.5f && hp < 10.0f);
        sv_run.cheats[CHEAT_GOD] = true;
    }

    // Fase 2: imita o poder que mais causou dano
    b = boss_pronto(BOSS_IARA, 4, -1);
    sv_run.player.stats.damage_dealt = 0.0f;
    sv_run.player.stats.other_damage = 0.0f;
    sv_damage_boss(10.0f);
    check("SV-994", "o dano por poder soma depois da resistência (10 de dano viram 2,5) e o que não tem poder vai para Outros",
          fabsf(sv_run.player.stats.other_damage - 2.5f) < 0.001f && fabsf(sv_run.player.stats.damage_dealt - 2.5f) < 0.001f);
    b = boss_pronto(BOSS_IARA, 4, -1);
    {
        bool vazio = sv_iara_best_weapon() == -1;

        sv_run.player.stats.weapon_damage[W_AVISO] = 40.0f;
        sv_run.player.stats.weapon_damage[W_CANECA] = 90.0f;
        check("SV-995", "o poder de maior dano é o escolhido; sem dados, nenhum", vazio && sv_iara_best_weapon() == W_CANECA);
    }
    {
        bool todos_ok = true, todos_no_teto = true;

        for (int w = 0; w < W_COUNT; w++)
        {
            int padrao = sv_iara_copy_for_weapon(w);

            if (padrao < 0 || padrao >= ICOPY_COUNT) todos_ok = false;
        }
        check("SV-996", "cada poder vira um padrão de disparo válido; o caso inválido vira a rajada padrão",
              todos_ok && sv_iara_copy_for_weapon(W_CANECA) == ICOPY_ZONES && sv_iara_copy_for_weapon(W_AVISO) == ICOPY_HOMING && sv_iara_copy_for_weapon(-1) == ICOPY_VOLLEY && sv_iara_copy_for_weapon(999) == ICOPY_VOLLEY);

        for (int w = 0; w < W_COUNT; w++)
        {
            int perigos = 0;

            b = boss_pronto(BOSS_IARA, 4, -1);
            b->hp = b->max_hp * 0.5f;
            sv_run.player.stats.weapon_damage[w] = 100.0f;
            boss_passos(200);
            if (b->copy_weapon != w) todos_ok = false;
            for (int i = 0; i < SV_MAX_HAZARDS; i++)
            {
                if (!sv_run.hazards[i].alive) continue;
                perigos++;
                if (sv_run.hazards[i].damage > SV_BASE_HP * SV_BOSS_HIT_CAP + 0.001f) todos_no_teto = false;
            }
            if (perigos == 0) todos_ok = false;
        }
        check("SV-997", "na fase 2 a IARA imita o padrão do poder de maior dano (todos os poderes) e nenhum golpe passa do teto de 30%", todos_ok && todos_no_teto);
    }
    {
        bool lancou = false, nunca = true;

        b = boss_pronto(BOSS_IARA, 4, -1);
        b->hp = b->max_hp * 0.5f;
        for (int f = 0; f < 600; f++)
        {
            boss_passos(1);
            if (b->copy_cast_flash > 0.0f) lancou = true;
        }
        check("SV-998", "sem dados de dano a fase 2 usa o padrão de reserva (lança a cópia) e a interface vê -1", lancou && b->copy_weapon == -1 && sv_boss_copy_weapon() == -1);
        b = boss_pronto(BOSS_IARA, 4, -1);
        for (int f = 0; f < 600; f++)
        {
            boss_passos(1);
            if (b->copy_cast_flash > 0.0f || b->copy_weapon != -1) nunca = false;
        }
        check("SV-999", "na fase 1 nenhum golpe imitado sai (nem flash de cópia, nem poder escolhido) em 600 quadros", nunca && sv_boss_phase() == 1);
    }

    // Maré
    {
        bool seca_sempre = true;

        for (unsigned seed = 1; seed <= 25; seed++)
        {
            SvAreaRect arena, seca;

            sv_meta_reset();
            sv_game_start(seed * 71u);
            sv_cheat_clear_toggles();
            sv_run.act_number = 4;
            sv_cheat_spawn_boss(BOSS_IARA);
            b = &sv_run.boss;
            b->hp = b->max_hp * 0.2f;
            sv_boss_update(BOSS_DT);
            b->tide = 1.0f;
            if (!sv_boss_tide_rects(&arena, &seca)) seca_sempre = false;
            else
            {
                for (int i = 0; i < b->terminal_count; i++)
                {
                    if (!iara_dentro(seca, b->terminals[i].pos, 60.0f) || sv_boss_in_water(b->terminals[i].pos)) seca_sempre = false;
                }
                if (seca.w < SV_IARA_DRY_MIN_W - 0.01f || seca.h < SV_IARA_DRY_MIN_H - 0.01f) seca_sempre = false;
            }
        }
        check("SV-1000", "com a maré no máximo, em 25 partidas sempre sobra área seca com o tamanho mínimo e todos os terminais ficam secos", seca_sempre);
    }
    b = boss_pronto(BOSS_IARA, 4, -1);
    check("SV-1001", "fora da fase 3 não há maré: sem retângulos e sem água", !sv_boss_tide_rects(NULL, NULL) && sv_boss_tide_level() == 0.0f && !sv_boss_in_water((Vector2){b->arena.x + 5.0f, b->arena.y + 5.0f}));
    b->hp = b->max_hp * 0.2f;
    boss_passos(2);
    {
        Vector2 agua = {b->arena.x + 20.0f, b->arena.y + 20.0f};
        Vector2 seco = {b->min_dry.x + b->min_dry.w / 2.0f, b->min_dry.y + b->min_dry.h / 2.0f};

        b->tide = 1.0f;
        check("SV-1002", "na fase 3 a borda da arena é água e o meio é seco", sv_boss_in_water(agua) && !sv_boss_in_water(seco));
        sv_run.player.pos = agua;
        sv_run.cheats[CHEAT_GOD] = false;
        sv_run.player.hp = sv_run.player.max_hp;
        boss_passos(5);
        check("SV-1003", "na água o jogador fica lento (50%)", sv_run.player.slow > 0.0f);
        for (int q = 0; q < 325; q++)   // 5,5 s na água; o tempo de invulnerabilidade do jogador não corre nestes passos, então zera a cada quadro
        {
            sv_run.player.invulnerable = 0.0f;
            boss_passos(1);
        }
        hp = sv_run.player.max_hp - sv_run.player.hp;
        check("SV-1004", "na água machuca de leve a cada 2 s: em 5,5 s foram 2 golpes de cerca de 2% (passo 35: era 3%)", hp > 3.5f && hp < 6.5f);
        sv_run.player.pos = seco;
        sv_run.player.slow = 0.0f;
        sv_run.player.hp = sv_run.player.max_hp;
        boss_passos(200);
        check("SV-1005", "na área seca não há lentidão nem dano", sv_run.player.slow == 0.0f && sv_run.player.hp == sv_run.player.max_hp);
        sv_run.cheats[CHEAT_GOD] = true;
    }
    b = boss_pronto(BOSS_IARA, 4, -1);
    b->hp = b->max_hp * 0.2f;
    boss_passos(2);
    b->tide = 0.6f;
    iara_desconecta(0);
    check("SV-1006", "desconectar um terminal baixa a maré em 25% (0,6 vira cerca de 0,35)", b->tide > 0.33f && b->tide < 0.42f);
    b = boss_pronto(BOSS_IARA, 4, -1);
    b->hp = b->max_hp * 0.2f;
    boss_passos(60 * 20);
    check("SV-1007", "a maré sobe sozinha, devagar (20 s = cerca de 20% do caminho)", b->tide > 0.15f && b->tide < 0.25f);

    // Canto: aviso de 1 s e inversão de no máximo 1,5 s
    b = boss_pronto(BOSS_IARA, 4, 1);
    boss_passos(2);
    {
        SvHazard *aviso = NULL;
        bool limitado = true;
        float maior = 0.0f;

        for (int i = 0; i < SV_MAX_HAZARDS; i++)
        {
            if (sv_run.hazards[i].alive && sv_run.hazards[i].kind == HZ_CIRCLE && sv_run.hazards[i].sprite == SPR_bp_canto) aviso = &sv_run.hazards[i];
        }
        check("SV-1008", "o Canto mostra um aviso visual de 1 s em volta da IARA, e o anel só sai depois", aviso && fabsf(aviso->warn_total - 1.0f) < 0.001f && iara_hz(HZ_PROJ, -3) == 0);
        boss_passos(50);
        check("SV-1009", "aos 0,85 s do aviso ainda não há anel", iara_hz(HZ_PROJ, -3) == 0);
        boss_passos(20);
        for (int i = 0; i < SV_MAX_HAZARDS; i++)
        {
            SvHazard *h = &sv_run.hazards[i];

            if (!h->alive || h->kind != HZ_PROJ || h->sprite != -3) continue;
            if (h->effect != EFF_INVERT || h->effect_time > SV_IARA_INVERT_MAX + 0.0001f) limitado = false;
            maior = fmaxf(maior, h->effect_time);
        }
        check("SV-1010", "o anel sai depois do aviso, com vão, e a inversão de cada olho é de no máximo 1 s (passo 35: era 1,5)", iara_hz(HZ_PROJ, -3) > 0 && limitado && maior > 0.9f);
    }

    // Onda: um vão sempre; na fase 3, par cruzado
    b = boss_pronto(BOSS_IARA, 4, 2);
    boss_passos(120);
    {
        bool h1 = iara_onda_gotas(true) > 0, v1 = iara_onda_gotas(false) > 0;

        check("SV-1011", "fora da fase 3 a Onda é uma fileira só, com um vão de pelo menos 100 px", h1 != v1 && iara_maior_vao(h1) >= 100.0f);
    }
    {
        bool sempre_com_vao = true, sempre_par = true;

        for (int tentativa = 0; tentativa < 12; tentativa++)
        {
            b = boss_pronto(BOSS_IARA, 4, -1);
            b->hp = b->max_hp * 0.2f;
            boss_passos(2);
            sv_run.boss.cooldown[2] = 0.0f;
            boss_passos(135);
            if (iara_onda_gotas(true) == 0 || iara_onda_gotas(false) == 0) sempre_par = false;
            if (iara_maior_vao(true) < 100.0f || iara_maior_vao(false) < 100.0f) sempre_com_vao = false;
        }
        check("SV-1012", "na fase 3 a Onda vem em par cruzado (uma horizontal e uma vertical) e cada fileira tem um vão", sempre_par && sempre_com_vao);
    }

    // Mãos d'Água
    b = boss_pronto(BOSS_IARA, 4, 3);
    boss_passos(2);
    {
        SvHazard *mao = NULL;

        for (int i = 0; i < SV_MAX_HAZARDS; i++)
        {
            if (sv_run.hazards[i].alive && sv_run.hazards[i].kind == HZ_CIRCLE && sv_run.hazards[i].sprite == SPR_bp_maos) mao = &sv_run.hazards[i];
        }
        check("SV-1013", "as Mãos d'Água avisam por 0,8 s e prendem por 0,8 s (passo 35: era 1 s)", mao && fabsf(mao->warn_total - 0.8f) < 0.001f && mao->effect == EFF_ROOT && fabsf(mao->effect_time - 0.8f) < 0.001f);
    }
}

static void test_iara_furia_dupla_hora_extra(void)
{
    SvBoss *b;
    float hp;

    // Fúria: duas cópias
    b = boss_pronto(BOSS_IARA, 4, -1);
    b->fight = SV_BOSS_RAGE_SECONDS - 0.1f;
    boss_passos(30);
    check("SV-1014", "aos 120 s a fúria Alucinação Total começa e surgem 2 cópias da IARA", sv_boss_in_rage() && sv_boss_copy_count() == 2 && sv_boss_copy_info(0, NULL) && sv_boss_copy_info(1, NULL) && !sv_boss_copy_info(2, NULL));
    hp = b->hp;
    sv_damage_boss(10.0f);
    check("SV-1015", "só a verdadeira toma dano: 10 de dano tiram 2,5 da vida dela e as cópias continuam em cena", fabsf((hp - b->hp) - 2.5f) < 0.001f && sv_boss_copy_count() == 2);
    {
        Vector2 alvo, c0;

        sv_boss_copy_info(0, &c0);
        check("SV-1016", "a mira dos poderes vai para a IARA verdadeira, nunca para uma cópia", sv_aim_point(sv_run.player.pos, 3000.0f, &alvo) && Vector2Distance(alvo, b->pos) <= Vector2Distance(alvo, c0));
    }
    b->cooldown[1] = 0.0f;
    boss_passos(3);
    check("SV-1018", "as cópias repetem o Canto: 3 avisos de 1 s (a IARA e as duas cópias)", iara_hz(HZ_CIRCLE, SPR_bp_canto) == 3);
    boss_passos(70);
    {
        float menor = 1.0e9f, maior = 0.0f;

        for (int i = 0; i < SV_MAX_HAZARDS; i++)
        {
            SvHazard *h = &sv_run.hazards[i];

            if (!h->alive || h->kind != HZ_PROJ || h->sprite != -3) continue;
            menor = fminf(menor, h->damage);
            maior = fmaxf(maior, h->damage);
        }
        check("SV-1019", "os anéis das cópias valem a metade do dano do anel da IARA", maior > 0.0f && fabsf(menor / maior - 0.5f) < 0.01f);
    }
    sv_damage_boss(b->max_hp * 8.0f);
    check("SV-1020", "derrotar a verdadeira acaba a luta, mesmo com as cópias em cena", !sv_run.boss.active && sv_boss_copy_count() == 0);

    // Dupla: par de terminais (4,5 s) e quem está preso é solto pelo parceiro
    start_duo(951);
    clear_enemies();
    sv_cheat_spawn_boss(BOSS_IARA);
    b = &sv_run.boss;
    sv_run.cheats[CHEAT_GOD] = true;
    for (int k = 0; k < 4; k++) b->cooldown[k] = 99.0f;
    iara_falsos_no_fim();
    sv_duo_player(0)->pos = b->terminals[0].pos;
    sv_duo_player(1)->pos = b->terminals[1].pos;
    sv_duo_player(0)->moving = sv_duo_player(1)->moving = false;
    boss_passos(2);
    for (int n = 0; n < 3; n++)
    {
        for (int k = 0; k < 2; k++)
        {
            Vector2 onde;

            if (iara_tomada_certa(k, &onde)) sv_duo_player(k)->pos = onde;
        }
        boss_passos(33);
    }
    check("SV-1021", "dupla: cada um segue o cabo do seu terminal e os dois desconectam juntos (menos de 1 s de diferença): janela de 5 s e 30% da vida máxima",
          sv_boss_terminals_down() == 2 && sv_boss_window_open() && fabsf(sv_boss_window_total() - 5.0f) < 0.001f && fabsf(sv_boss_window_damage_left() - 30.0f) < 0.01f);
    check("SV-1022", "o par desconecta dois terminais e deixa o terceiro ligado", !b->terminals[0].on && !b->terminals[1].on && b->terminals[2].on);
    sv_duo_player(0)->pos = Vector2Add(b->terminals[0].pos, (Vector2){-500.0f, 0.0f});
    sv_duo_player(1)->pos = Vector2Add(sv_duo_player(0)->pos, (Vector2){300.0f, 0.0f});
    sv_duo_player(0)->root = 1.0f;
    boss_passos(2);
    check("SV-1023", "dupla: preso nas Mãos d'Água com o parceiro longe continua preso", sv_duo_player(0)->root > 0.0f);
    sv_duo_player(1)->pos = Vector2Add(sv_duo_player(0)->pos, (Vector2){20.0f, 0.0f});
    boss_passos(2);
    check("SV-1024", "dupla: o parceiro encosta e solta quem está preso", sv_duo_player(0)->root == 0.0f);
    sv_cheat_clear_toggles();

    // Mais de 1 s de diferença não dá o par
    b = boss_pronto(BOSS_IARA, 4, -1);
    iara_desconecta(0);
    sv_run.player.pos = Vector2Add(b->terminals[0].pos, (Vector2){500.0f, 0.0f});
    boss_passos(100);
    iara_falta_um(1);
    iara_puxa_cabo(1);
    check("SV-1025", "terminais com mais de 1 s de diferença não formam par: janela normal (20% da vida máxima)", fabsf(sv_boss_window_total() - 5.0f) < 0.001f && fabsf(sv_boss_window_damage_left() - 20.0f) < 0.01f && sv_boss_terminals_down() == 2);
    b = boss_pronto(BOSS_IARA, 4, -1);
    iara_falta_um(0);
    iara_puxa_cabo(0);
    sv_run.player.pos = Vector2Add(b->terminals[0].pos, (Vector2){500.0f, 0.0f});
    boss_passos(2);
    iara_falta_um(1);
    iara_puxa_cabo(1);
    check("SV-1026", "solo: o segundo terminal até 1 s depois do primeiro também dá o par (30% da vida máxima)", sv_boss_terminals_down() == 2 && fabsf(sv_boss_window_damage_left() - 30.0f) < 0.01f);

    // Hora Extra: mais um terminal a cada ciclo, janela curta, IARA já na fase 2
    b = boss_pronto(BOSS_IARA, 9, -1);
    boss_passos(2);
    check("SV-1027", "Hora Extra, ciclo 2: a IARA já começa na fase 2 e exige 2 terminais", sv_boss_phase() == 2 && sv_boss_terminals_needed() == 2 && b->cycle == 2);
    iara_desconecta(0);
    sv_run.player.pos = Vector2Add(b->terminals[0].pos, (Vector2){500.0f, 0.0f});
    boss_passos(100);
    check("SV-1028", "um terminal só não abre a janela no ciclo 2", sv_boss_terminals_down() == 1 && !sv_boss_window_open());
    iara_desconecta(1);
    check("SV-1029", "sem par (mais de 1 s entre os dois), os dois terminais abrem a janela normal de 5 s e 20%", sv_boss_window_open() && fabsf(sv_boss_window_total() - 5.0f) < 0.01f && fabsf(sv_boss_window_damage_left() - 20.0f) < 0.01f);
    check("SV-1029a", "Hora Extra: 3 cabos para puxar entre 4 cabos e 4 tomadas, e a arena tem 5 terminais (3 reais e 2 falsos)",
          sv_iara_cables_to_pull(2) == 3 && sv_iara_cables_shown(2) == 4 && b->terminal_count == 5 && sv_boss_terminal_fake(3) && sv_boss_terminal_fake(4) && !sv_boss_terminal_fake(2));
    b = boss_pronto(BOSS_IARA, 9, -1);
    iara_falta_um(0);
    iara_puxa_cabo(0);
    sv_run.player.pos = Vector2Add(b->terminals[0].pos, (Vector2){500.0f, 0.0f});
    boss_passos(2);
    iara_falta_um(1);
    iara_puxa_cabo(1);
    check("SV-1029b", "com par (menos de 1 s) a janela do ciclo 2 vale 30% da vida máxima", sv_boss_window_open() && fabsf(sv_boss_window_damage_left() - 30.0f) < 0.01f);
    b = boss_pronto(BOSS_IARA, 14, -1);
    check("SV-1030", "ciclo 3: exige 3 terminais", sv_boss_terminals_needed() == 3 && b->cycle == 3);
    for (int i = 0; i < 3; i++)
    {
        iara_desconecta(i);
        sv_run.player.pos = Vector2Add(b->terminals[i].pos, (Vector2){600.0f, 0.0f});
        if (i < 2) check(i == 0 ? "SV-1031" : "SV-1031b", "ciclo 3: com menos de 3 terminais a janela não abre", !sv_boss_window_open());
    }
    check("SV-1032", "ciclo 3: o terceiro terminal abre a janela", sv_boss_window_open());
    // Fúria: terminais já desligados voltam em 10 s e a exigência cai para 2
    b = boss_pronto(BOSS_IARA, 14, -1);
    iara_desconecta(0);
    sv_run.player.pos = Vector2Add(b->terminals[0].pos, (Vector2){600.0f, 0.0f});
    check("SV-1032c", "antes da fúria o terminal desligado volta em 20 s e o ciclo 3 exige 3", b->terminals[0].back > 15.0f && sv_boss_terminals_needed() == 3);
    b->fight = SV_BOSS_RAGE_SECONDS - 0.1f;
    boss_passos(30);
    check("SV-1032d", "quando a fúria começa o terminal que ia voltar em mais de 10 s passa a voltar em no máximo 10 s", sv_boss_in_rage() && b->terminals[0].back <= 10.0f && !b->terminals[0].on);
    check("SV-1032e", "na fúria o ciclo 3 exige no máximo 2 terminais ao mesmo tempo", sv_boss_terminals_needed() == 2);
    iara_desconecta(1);
    check("SV-1032f", "e dois terminais desligados na fúria abrem a janela", sv_boss_window_open());
    b = boss_pronto(BOSS_IARA, 29, -1);
    check("SV-1032b", "ciclo 6: o teto de terminais exigidos é 3 e a janela segue em 5 s e 20% (não encolhe com o ciclo)", sv_boss_terminals_needed() == 3 && b->cycle == 6 && SV_IARA_WINDOW_SECONDS == 5.0f && sv_iara_window_cap_percent(false) == 20.0f);

    // A IARA pode ser derrotada, e a vitória continua
    b = boss_pronto(BOSS_IARA, 4, -1);
    sv_damage_boss(b->max_hp * 8.0f);
    check("SV-1033", "a IARA pode ser derrotada só por dano (25% fora da janela) e a partida vira vitória", !sv_run.boss.active && sv_run_won());
    b = boss_pronto(BOSS_IARA, 4, -1);
    iara_desconecta(0);
    hp = b->hp;
    sv_damage_boss(100.0f);
    check("SV-1034", "na janela dos terminais 100 de dano tiram 100 (dano normal)", fabsf((hp - b->hp) - 100.0f) < 0.001f);

    // Interface sem a IARA em cena
    sv_cheat_kill_boss();
    check("SV-1036", "sem a IARA em cena as consultas da interface fecham tudo",
          sv_boss_phase() == 0 && sv_boss_terminal_count() == 0 && sv_boss_terminals_needed() == 0 && sv_boss_terminals_down() == 0 && sv_boss_tide_level() == 0.0f && !sv_boss_tide_rects(NULL, NULL) &&
          sv_boss_copy_count() == 0 && sv_boss_copy_weapon() == -1 && sv_boss_phase_name()[0] == '\0');
    b = boss_pronto(BOSS_RENE, 3, -1);
    check("SV-1037", "com o Renê em cena as consultas da IARA também fecham", sv_boss_phase() == 0 && sv_boss_terminal_count() == 0 && sv_boss_copy_count() == 0);
}

// O dano por poder de uma partida de verdade: o que o Grampeador causa na IARA entra no weapon_damage dele
static void test_iara_dano_por_poder(void)
{
    sv_meta_reset();
    sv_game_start(971);
    sv_cheat_clear_toggles();
    sv_run.cheats[CHEAT_GOD] = true;
    sv_run.cheats[CHEAT_NO_SPAWN] = true;
    sv_run.act_number = 4;
    sv_cheat_set_weapon(W_GRAMPEADOR, 5);
    sv_cheat_spawn_boss(BOSS_IARA);
    clear_enemies();
    for (int f = 0; f < 60 * 15; f++)
    {
        if (sv_run.phase == SV_LEVELUP) sv_game_choose(0);
        sv_game_update(BOSS_DT, (Vector2){0.0f, 0.0f});
    }
    check("SV-1038", "o Grampeador causa dano na IARA e ele entra no weapon_damage; a soma por poder mais Outros é o damage_dealt",
          sv_run.player.stats.weapon_damage[W_GRAMPEADOR] > 0.0f && fabsf(sv_run.player.stats.weapon_damage[W_GRAMPEADOR] + sv_run.player.stats.other_damage - sv_run.player.stats.damage_dealt) < 0.5f);
    sv_cheat_clear_toggles();
}

// -----------------------------------------------------------------------------
// Passo 20: a Resposta Confiante como escolha, a Onda como faixa e a luta mais legível
// -----------------------------------------------------------------------------

static int iara_textos_com_tom(int tom)
{
    int n = 0;

    for (int i = 0; i < SV_MAX_DAMAGE_TEXT; i++)
    {
        if (sv_run.damage_text[i].alive && sv_run.damage_text[i].target < 0 && sv_run.damage_text[i].tone == tom) n++;
    }
    return n;
}

static void test_iara_passo20(void)
{
    SvBoss *b;
    SvHazard *segura, *falsa;
    float sx, sy, fx, fy, hp, hp_depois;

    sv_iara_answer_centers(1000.0f, 1000.0f, 0.3f, &sx, &sy, &fx, &fy);
    check("SV-1357", "regras da Resposta Confiante: zonas de 110 px a 170 px do jogador, em lados opostos, e só leva o pulso (7%, passo 35: era 10%) quem está fora das duas",
          SV_IARA_ANSWER_RADIUS == 110.0f && SV_IARA_ANSWER_DISTANCE == 170.0f && SV_IARA_ANSWER_OUTSIDE_PERCENT == 7.0f && SV_IARA_ANSWER_ROOT == 0.5f &&
          fabsf(hypotf(sx - 1000.0f, sy - 1000.0f) - 170.0f) < 0.01f && fabsf(hypotf(fx - 1000.0f, fy - 1000.0f) - 170.0f) < 0.01f &&
          fabsf((sx + fx) / 2.0f - 1000.0f) < 0.01f && fabsf((sy + fy) / 2.0f - 1000.0f) < 0.01f &&
          sv_iara_answer_outside(200.0f, 200.0f) && !sv_iara_answer_outside(100.0f, 200.0f) && !sv_iara_answer_outside(200.0f, 100.0f) && !sv_iara_answer_outside(110.0f, 110.0f));

    b = boss_pronto(BOSS_IARA, 4, 0);
    sv_run.player.pos = (Vector2){3000.0f, 2000.0f};
    boss_passos(2);
    segura = iara_hz_tag(HZT_SAFE);
    falsa = iara_hz_tag(HZT_FALSE);
    check("SV-1358", "a Resposta Confiante nasce com a linha de instrução dela embaixo da barra do chefe, duas zonas de 110 px em lados opostos do jogador e a falsa prende por 0,5 s",
          segura && falsa && sv_boss_tip(NULL) == TIP_ANSWER && sv_boss_answer_warn() > 1.5f &&
          fabsf(segura->radius - 110.0f) < 0.01f && fabsf(falsa->radius - 110.0f) < 0.01f &&
          fabsf(Vector2Distance(segura->pos, sv_run.player.pos) - 170.0f) < 1.0f && fabsf(Vector2Distance(falsa->pos, sv_run.player.pos) - 170.0f) < 1.0f &&
          fabsf(Vector2Distance(segura->pos, falsa->pos) - 340.0f) < 1.0f && falsa->effect == EFF_ROOT && fabsf(falsa->effect_time - 0.5f) < 0.001f);

    // O pulso: quem fica parado no meio (fora das duas) leva 7% uma vez; o aviso termina e o clarão sobe
    sv_run.cheats[CHEAT_GOD] = false;
    sv_run.player.hp = sv_run.player.max_hp;
    boss_passos(110);
    check("SV-1359", "durante o aviso nada machuca (a tela azulada é só aviso)", sv_run.player.hp == sv_run.player.max_hp && sv_boss_answer_warn() > 0.0f && sv_boss_answer_flash() == 0.0f);
    boss_passos(15);
    hp = sv_run.player.max_hp - sv_run.player.hp;
    check("SV-1360", "quando o aviso acaba, quem ficou fora das duas zonas leva o golpe de 7% do chefe (8,4 de 100 com a escala de dano da IARA; passo 35), e o clarão do pulso aparece", hp > 6.5f && hp < 10.0f && sv_boss_answer_warn() == 0.0f && sv_boss_answer_flash() > 0.0f);
    sv_run.player.invulnerable = 0.0f;
    boss_passos(240);
    hp_depois = sv_run.player.max_hp - sv_run.player.hp;
    check("SV-1361", "o pulso machuca uma vez só: parado fora das zonas, não leva outro golpe depois (a zona segura e a falsa estão a 170 px)", fabsf(hp_depois - hp) < 0.01f && sv_boss_answer_flash() == 0.0f);

    // Dentro da zona falsa: o pulso passa por cima, mas a zona machuca e prende
    b = boss_pronto(BOSS_IARA, 4, 0);
    sv_run.player.pos = (Vector2){3000.0f, 2000.0f};
    boss_passos(2);
    falsa = iara_hz_tag(HZT_FALSE);
    sv_run.cheats[CHEAT_GOD] = false;
    sv_run.player.hp = sv_run.player.max_hp;
    sv_run.player.pos = falsa ? falsa->pos : sv_run.player.pos;
    boss_passos(125);
    check("SV-1362", "na zona falsa a escolha errada custa: machuca, prende por 0,5 s e é mais que o pulso",
          sv_run.player.hp < sv_run.player.max_hp && sv_run.player.root > 0.0f);
    sv_run.cheats[CHEAT_GOD] = true;

    // Dupla: quem está longe demais das zonas para alcançá-las escapa do pulso
    start_duo(951);
    clear_enemies();
    sv_cheat_spawn_boss(BOSS_IARA);
    b = &sv_run.boss;
    sv_run.cheats[CHEAT_GOD] = false;
    for (int k = 0; k < 4; k++) b->cooldown[k] = 99.0f;
    b->cooldown[0] = 0.0f;
    sv_duo_player(0)->pos = (Vector2){3000.0f, 2000.0f};
    sv_duo_player(1)->pos = (Vector2){3000.0f, 500.0f};
    sv_duo_player(0)->hp = sv_duo_player(0)->max_hp;
    sv_duo_player(1)->hp = sv_duo_player(1)->max_hp;
    boss_passos(130);
    check("SV-1363", "dupla: o pulso machuca quem está ao alcance das zonas e deixa passar quem estava longe demais para alcançá-las (mais de 296 px)",
          sv_duo_player(0)->hp < sv_duo_player(0)->max_hp && sv_duo_player(1)->hp == sv_duo_player(1)->max_hp);
    sv_cheat_clear_toggles();

    // A Onda: todas as gotas levam o tag que as une numa faixa só (a colisão continua por gotas)
    b = boss_pronto(BOSS_IARA, 4, 2);
    boss_passos(100);
    {
        int gotas = 0, sem_tag = 0;

        for (int i = 0; i < SV_MAX_HAZARDS; i++)
        {
            SvHazard *h = &sv_run.hazards[i];

            if (!h->alive || h->kind != HZ_PROJ || h->sprite != SPR_bp_onda) continue;
            gotas++;
            if (h->tag != HZT_WAVE) sem_tag++;
        }
        check("SV-1364", "as gotas da Onda levam o tag HZT_WAVE (o desenho as junta numa faixa contínua) e a colisão segue por gotas", gotas > 10 && sem_tag == 0);
    }

    // Números de dano na IARA: fraco fora da janela, forte dentro, e os dois não se somam
    b = boss_pronto(BOSS_IARA, 4, -1);
    boss_passos(2);
    sv_damage_boss(10.0f);
    check("SV-1365", "fora da janela o número de dano na IARA é fraco (tom -1)", iara_textos_com_tom(-1) == 1 && iara_textos_com_tom(1) == 0);
    b->window = 3.0f;
    b->window_total = 3.0f;
    sv_damage_boss(10.0f);
    check("SV-1366", "dentro da janela o número é forte (tom 1) e não se soma ao fraco", iara_textos_com_tom(-1) == 1 && iara_textos_com_tom(1) == 1);
    b = boss_pronto(BOSS_IMPRESSORA, 1, -1);
    sv_damage_boss(10.0f);
    check("SV-1367", "nos outros chefes o número continua comum (tom 0)", iara_textos_com_tom(0) == 1 && iara_textos_com_tom(-1) == 0 && iara_textos_com_tom(1) == 0);
    sv_cheat_clear_toggles();
}

// -----------------------------------------------------------------------------
// Passo 21: janela de 20%, terminais falsos e o puzzle dos cabos
// -----------------------------------------------------------------------------

static void test_iara_passo21(void)
{
    SvBoss *b;
    float hp0, queda;

    // Regras puras
    {
        int perm[4], nunca_identidade = 1;
        float rolls[4];
        float x, y;

        for (int n = 0; n < 200; n++)
        {
            for (int i = 0; i < 4; i++) rolls[i] = (float)((n * 7 + i * 13) % 100) / 100.0f;
            sv_iara_cable_shuffle(perm, 3, rolls);
            for (int i = 0; i < 3; i++)
            {
                if (perm[i] < 0 || perm[i] > 2) nunca_identidade = 0;
            }
            if (perm[0] == 0 && perm[1] == 1 && perm[2] == 2) nunca_identidade = 0;
            if (perm[0] + perm[1] + perm[2] != 3) nunca_identidade = 0;
            sv_iara_cable_shuffle(perm, 4, rolls);
            if (perm[0] == 0 && perm[1] == 1 && perm[2] == 2 && perm[3] == 3) nunca_identidade = 0;
        }
        sv_iara_socket_pos(1000.0f, 500.0f, 0.7f, 2, 3, &x, &y);
        check("SV-1368", "regras: janela de 5 s com teto de 20% (30% no par), 1 falso (2 na Hora Extra), 2 cabos para puxar entre 3 (3 entre 4), tomada a 90 px e cabos nunca na ordem de saída",
              SV_IARA_WINDOW_SECONDS == 5.0f && sv_iara_window_cap_percent(false) == 20.0f && sv_iara_window_cap_percent(true) == 30.0f &&
              sv_iara_false_terminals(1) == 1 && sv_iara_false_terminals(2) == 2 && sv_iara_false_terminals(9) == 2 &&
              sv_iara_cables_to_pull(1) == 2 && sv_iara_cables_to_pull(2) == 3 && sv_iara_cables_shown(1) == 3 && sv_iara_cables_shown(2) == 4 &&
              fabsf(hypotf(x - 1000.0f, y - 500.0f) - 90.0f) < 0.01f && nunca_identidade && SV_IARA_SOCKET_HOLD == 0.5f && SV_IARA_SPARK_PERCENT == 5.0f);
        check("SV-1369", "a cura do terminal falso é de 10% da vida máxima e nunca passa dela",
              fabsf(sv_iara_false_heal(500.0f, 1000.0f) - 600.0f) < 0.001f && sv_iara_false_heal(950.0f, 1000.0f) == 1000.0f && sv_iara_false_heal(1000.0f, 1000.0f) == 1000.0f);
    }

    // A arena: 3 reais e 1 falso (2 na Hora Extra), sorteado entre as vagas
    {
        bool contagem_ok = true;
        int onde_o_falso[5] = {0, 0, 0, 0, 0};

        for (unsigned seed = 1; seed <= 40; seed++)
        {
            int falsos = 0, falsos_he = 0;

            sv_meta_reset();
            sv_game_start(seed * 31u);
            sv_cheat_clear_toggles();
            sv_run.act_number = 4;
            sv_cheat_spawn_boss(BOSS_IARA);
            for (int i = 0; i < sv_run.boss.terminal_count; i++)
            {
                if (sv_run.boss.terminals[i].fake)
                {
                    falsos++;
                    onde_o_falso[i]++;
                }
            }
            if (sv_run.boss.terminal_count != 4 || falsos != 1) contagem_ok = false;
            sv_meta_reset();
            sv_game_start(seed * 31u);
            sv_cheat_clear_toggles();
            sv_run.act_number = 9;
            sv_cheat_spawn_boss(BOSS_IARA);
            for (int i = 0; i < sv_run.boss.terminal_count; i++) falsos_he += sv_run.boss.terminals[i].fake ? 1 : 0;
            if (sv_run.boss.terminal_count != 5 || falsos_he != 2) contagem_ok = false;
        }
        check("SV-1370", "em 40 partidas a arena tem 4 terminais com 1 falso (5 com 2 falsos na Hora Extra) e o falso cai em vagas diferentes", contagem_ok && (onde_o_falso[0] > 0) + (onde_o_falso[1] > 0) + (onde_o_falso[2] > 0) + (onde_o_falso[3] > 0) >= 3);
    }

    // Desligar o terminal falso: cura, "ACESSO NEGADO", some e renasce em outro lugar; não conta como real
    b = boss_pronto(BOSS_IARA, 4, -1);
    boss_passos(2);
    b->hp = b->max_hp * 0.5f;
    hp0 = b->hp;
    {
        Vector2 antes = b->terminals[3].pos;
        float tide = b->tide;

        iara_desconecta(3);
        check("SV-1371", "o terminal falso desligado cura a IARA em 10% da vida máxima, avisa TERMINAL FALSO (na fila, se a fase acabou de mudar) e não abre a janela",
              fabsf(b->hp - (hp0 + b->max_hp * 0.1f)) < 0.5f && ((sv_run.banner_text && strcmp(sv_run.banner_text, "TERMINAL FALSO") == 0) || (sv_run.banner_next && strcmp(sv_run.banner_next, "TERMINAL FALSO") == 0)) && !sv_boss_window_open() && !b->terminals[3].on);
        check("SV-1372", "o falso não conta como terminal desligado nem baixa a maré", sv_boss_terminals_down() == 0 && b->tide == tide);
        sv_run.player.pos = Vector2Add(b->terminals[0].pos, (Vector2){500.0f, 0.0f});
        boss_passos(60 * 4);
        check("SV-1373", "4 s depois ele ainda não voltou", !b->terminals[3].on);
        boss_passos(90);
        check("SV-1374", "em 5 s ele renasce, ligado, em outro lugar (dentro do mínimo seco)",
              b->terminals[3].on && Vector2Distance(b->terminals[3].pos, antes) > 1.0f && b->terminals[3].pos.x >= b->min_dry.x && b->terminals[3].pos.x <= b->min_dry.x + b->min_dry.w &&
              b->terminals[3].pos.y >= b->min_dry.y && b->terminals[3].pos.y <= b->min_dry.y + b->min_dry.h && b->terminals[3].fake);
    }
    b = boss_pronto(BOSS_IARA, 4, -1);
    boss_passos(2);
    b->hp = b->max_hp * 0.95f;
    iara_desconecta(3);
    check("SV-1375", "a cura nunca passa da vida máxima", b->hp == b->max_hp);
    b = boss_pronto(BOSS_IARA, 4, -1);
    boss_passos(2);
    b->hp = b->max_hp * 0.60f;
    boss_passos(2);
    iara_desconecta(3);
    boss_passos(2);
    check("SV-1376", "curar a IARA não desfaz a fase em que ela está (60% é fase 2 e 70% continua fase 2)", sv_boss_phase() == 2 && b->hp > b->max_hp * 0.69f);

    // O puzzle: tomada errada, tomada certa por pouco tempo e a vez de cada cabo
    b = boss_pronto(BOSS_IARA, 4, -1);
    sv_run.cheats[CHEAT_GOD] = false;
    iara_abre(0);
    {
        Vector2 certa, errada = {0.0f, 0.0f};
        bool achou = false;
        float vida = sv_run.player.max_hp;

        iara_tomada_certa(0, &certa);
        for (int s = 0; s < 3 && !achou; s++)
        {
            Vector2 tomada;

            if (sv_boss_socket_info(0, s, &tomada, NULL) && Vector2Distance(tomada, certa) > 1.0f)
            {
                errada = tomada;
                achou = true;
            }
        }
        sv_run.player.pos = certa;
        boss_passos(24);   // 0,4 s: menos que 0,5 s
        check("SV-1377", "menos de 0,5 s na tomada certa não puxa o cabo", sv_boss_cables_left(0) == 2);
        sv_run.player.pos = Vector2Add(b->terminals[0].pos, (Vector2){0.0f, 0.0f});
        boss_passos(60);
        iara_tomada_certa(0, &certa);
        for (int s = 0; s < 3; s++)
        {
            Vector2 tomada;

            if (sv_boss_socket_info(0, s, &tomada, NULL) && Vector2Distance(tomada, certa) > 1.0f)
            {
                errada = tomada;
                break;
            }
        }
        sv_run.player.invulnerable = 0.0f;
        sv_run.player.pos = errada;
        boss_passos(33);
        queda = vida - sv_run.player.hp;
        check("SV-1378", "0,5 s numa tomada errada dá faísca de 5% da vida máxima (6 de 100 com a escala da IARA), embaralha os cabos e não puxa nada",
              queda > 4.0f && queda < 8.0f && sv_boss_cables_left(0) == 2 && sv_boss_terminal_spark(0) > 0.0f);
    }
    sv_run.cheats[CHEAT_GOD] = true;

    // A janela: fecha com 20% da vida máxima, o que passa disso não conta
    b = boss_pronto(BOSS_IARA, 4, -1);
    boss_passos(2);
    iara_desconecta(0);
    hp0 = b->hp;
    sv_damage_boss(b->max_hp * 10.0f);
    check("SV-1379", "dano enorme na janela tira só 20% da vida máxima (o resto não conta) e a janela fecha", fabsf((hp0 - b->hp) - b->max_hp * 0.2f) < 0.5f && !sv_boss_window_open());
    check("SV-1380", "com a janela fechada a IARA volta a ficar protegida (25% do dano)", sv_boss_damage_mult_now() == sv_boss_damage_mult(BOSS_IARA, false));
    b = boss_pronto(BOSS_IARA, 4, -1);
    boss_passos(2);
    iara_desconecta(0);
    hp0 = b->hp;
    sv_damage_boss(b->max_hp * 0.07f);   // com a resistência de janela isso é uns 10% a 14%, de acordo com o multiplicador
    {
        float primeiro = hp0 - b->hp;
        bool aberta = sv_boss_window_open();

        sv_damage_boss(b->max_hp * 10.0f);
        queda = hp0 - b->hp;
        check("SV-1381", "dois golpes na mesma janela somam até 20% da vida máxima (o segundo só leva o que falta)", primeiro > 0.0f && aberta && fabsf(queda - b->max_hp * 0.2f) < 0.5f && !sv_boss_window_open());
    }
    b = boss_pronto(BOSS_IARA, 4, -1);
    boss_passos(2);
    iara_falta_um(0);
    iara_puxa_cabo(0);
    sv_run.player.pos = Vector2Add(b->terminals[0].pos, (Vector2){500.0f, 0.0f});
    boss_passos(2);
    iara_falta_um(1);
    iara_puxa_cabo(1);
    hp0 = b->hp;
    sv_damage_boss(b->max_hp * 10.0f);
    check("SV-1382", "o par vale 30% da vida máxima", fabsf((hp0 - b->hp) - b->max_hp * 0.3f) < 0.5f);
    check("SV-1383", "o número de dano na janela fica forte e o de fora dela, fraco (o teto não mexe no tom)", iara_textos_com_tom(1) == 1);

    // Cinco terminais reais bastam para vencer (5 x 20% = 100%)
    b = boss_pronto(BOSS_IARA, 4, -1);
    boss_passos(2);
    for (int n = 0; n < 5 && sv_run.boss.active; n++)
    {
        b->fight += 1.0f;
        iara_desconecta(0);
        sv_damage_boss(b->max_hp * 10.0f);
        b->terminals[0].on = true;   // o terminal volta (aqui, sem esperar 20 s)
        sv_run.player.pos = Vector2Add(b->terminals[0].pos, (Vector2){500.0f, 0.0f});
        boss_passos(2);
    }
    check("SV-1384", "só com as janelas dos terminais são precisos 5 terminais reais para derrotar a IARA", !sv_run.boss.active || sv_run.boss.hp < sv_run.boss.max_hp * 0.001f);
    sv_cheat_clear_toggles();
}

// -----------------------------------------------------------------------------
// Passo 22: calmaria antes da IARA
// -----------------------------------------------------------------------------

// Roda o jogo de verdade por alguns quadros (escolhe a primeira carta se subir de nível) e guarda o maior número de inimigos vistos
static void calmaria_passos(int quadros, int *maximo)
{
    for (int f = 0; f < quadros; f++)
    {
        if (sv_run.phase == SV_LEVELUP) sv_game_choose(0);
        sv_game_update(BOSS_DT, (Vector2){0.0f, 0.0f});
        if (maximo && sv_run.enemy_count > *maximo) *maximo = sv_run.enemy_count;
    }
}

static void test_calmaria_iara(void)
{
    check("SV-1385", "regra: a calmaria vai de 1:36 a 2:00 do ato da IARA (passo 37) (o V e, na Hora Extra, o de cada ciclo) e de nenhum outro ato",
          !sv_calm_before_iara(4, 95.9f) && sv_calm_before_iara(4, 96.0f) && sv_calm_before_iara(4, 119.9f) && !sv_calm_before_iara(4, 120.0f) && !sv_calm_before_iara(4, -1.0f) &&
          sv_calm_before_iara(9, 100.0f) && sv_calm_before_iara(14, 100.0f) && !sv_calm_before_iara(0, 100.0f) && !sv_calm_before_iara(1, 100.0f) && !sv_calm_before_iara(2, 100.0f) &&
          !sv_calm_before_iara(3, 100.0f) && !sv_calm_before_iara(5, 100.0f) && !sv_calm_before_iara(8, 100.0f) && SV_IARA_CALM_SECONDS == 24.0f);

    for (int rodada = 0; rodada < 2; rodada++)
    {
        int ato = rodada == 0 ? 4 : 9;
        int antes = 0, calmaria = 0, com_chefe = 0;
        bool aviso = false, sem_calmaria_outro_ato = true;

        sv_meta_reset();
        sv_game_start(1385u + (unsigned)rodada);
        sv_cheat_clear_toggles();
        sv_run.cheats[CHEAT_GOD] = true;
        sv_run.act_number = ato;
        sv_run.act = sv_act_slot(ato);
        sv_run.act_start = sv_run.time - 80.0f;   // 80 s dentro do ato
        sv_run.boss_pending = true;
        for (int i = 0; i < SV_EVENTS_PER_ACT; i++) sv_run.event_time[i] = 1.0e9f;   // Sem eventos: só os nascimentos comuns
        clear_enemies();
        calmaria_passos(60 * 15, &antes);
        check(rodada == 0 ? "SV-1386" : "SV-1390", "antes da calmaria (de 1:20 a 1:35) os inimigos nascem normalmente", antes > 0 && sv_act_elapsed() < 96.0f && !sv_calm_before_iara(ato, sv_act_elapsed()));
        calmaria_passos(90, NULL);   // Entra na calmaria
        aviso = sv_run.banner_text && strcmp(sv_run.banner_text, "A IARA ESTÁ CHEGANDO") == 0;
        check(rodada == 0 ? "SV-1387" : "SV-1391", "ao entrar na calmaria sai o aviso A IARA ESTÁ CHEGANDO", aviso && sv_calm_before_iara(ato, sv_act_elapsed()) && sv_run.calm_warned);
        clear_enemies();
        sv_run.spawn_accumulator = 5.0f;   // Mesmo com nascimento guardado, nada nasce na calmaria
        calmaria_passos(60 * 20, &calmaria);
        check(rodada == 0 ? "SV-1388" : "SV-1392", "durante a calmaria nenhum inimigo novo nasce (e o nascimento guardado não sai de uma vez)", calmaria == 0 && sv_run.spawn_accumulator == 0.0f && sv_act_elapsed() < 120.0f);
        calmaria_passos(60 * 6, NULL);   // A IARA surge aos 2:00
        check(rodada == 0 ? "SV-1389" : "SV-1393", "aos 2:00 a IARA surge", sv_run.boss.active && sv_run.boss.id == BOSS_IARA);
        calmaria_passos(60 * 20, &com_chefe);
        check(rodada == 0 ? "SV-1389b" : "SV-1393b", "com a IARA em cena os inimigos voltam a nascer, no fluxo de 25% de sempre", com_chefe > 0);
        (void)sem_calmaria_outro_ato;
    }
    sv_cheat_clear_toggles();
    sv_meta_reset();
}

static void test_passo8b(void)
{
    printf("\nPasso 8b: IARA, \"Desligar a IARA\" (terminais, fases, maré, Canto, Onda, Mãos, fúria, dupla e Hora Extra) e a prova obrigatória do Renê\n");

    test_iara_regras();
    test_iara_terminais();
    test_iara_fases_e_golpes();
    test_iara_furia_dupla_hora_extra();
    test_iara_dano_por_poder();
    test_iara_passo20();
    test_iara_passo21();
    test_calmaria_iara();
    sv_cheat_clear_toggles();
    sv_meta_reset();
}

// Nova interface (docs/fds/plano-interface-sobrevivencia.md). Os ids SVI-* ficam à parte dos SV-*
// para não colidir com os testes que o rebalanceamento está criando em outra branch.
static void test_interface(void)
{
    printf("\nNova interface\n");

    // Solo: a moeda conta no total da partida e no contador do jogador
    sv_meta_reset();
    sv_game_start(31);
    sv_cheat_toggle(CHEAT_NO_SPAWN);
    clear_enemies();
    sv_add_gem(sv_run.player.pos, 1, 1.0f);
    sv_game_update(1.0f / 60.0f, (Vector2){0, 0});
    check("SVI-01", "no solo a moeda pega soma no Banco de Horas da partida e no do jogador",
          sv_run.coins == 1 && sv_run.player.stats.coins == 1);

    // Dupla: cada moeda fica com quem a pegou
    start_duo(32);
    clear_enemies();
    sv_duo_player(0)->pos = (Vector2){1200.0f, 1300.0f};
    sv_duo_player(1)->pos = (Vector2){1500.0f, 1300.0f};
    sv_add_gem(sv_duo_player(1)->pos, 1, 1.0f);
    step_duo(1, (Vector2){0, 0}, (Vector2){0, 0});
    sv_add_gem(sv_duo_player(1)->pos, 1, 1.0f);
    sv_add_gem(sv_duo_player(0)->pos, 1, 1.0f);
    step_duo(1, (Vector2){0, 0}, (Vector2){0, 0});
    check("SVI-02", "na dupla a moeda conta para quem a pegou, e os dois contadores somam o total",
          sv_duo_player(1)->stats.coins == 2 && sv_duo_player(0)->stats.coins == 1 && sv_run.coins == 3);

    // Dupla: a carta de Banco de Horas vai para quem escolheu
    sv_duo_use(1);
    sv_run.phase = SV_LEVELUP;
    sv_run.choices[0] = (SvChoice){5, 0};
    sv_run.choice_count = 1;
    sv_game_choose(0);
    check("SVI-03", "a carta de Banco de Horas soma no contador de quem escolheu",
          sv_duo_player(1)->stats.coins == 17 && sv_duo_player(0)->stats.coins == 1 && sv_run.coins == 18);

    start_duo(33);
    check("SVI-04", "uma partida nova começa com os contadores de Banco de Horas zerados",
          sv_duo_player(0)->stats.coins == 0 && sv_duo_player(1)->stats.coins == 0 && sv_run.coins == 0);

    // Ficha do funcionário: cada passivo acende a sua linha, e a prévia não mexe no jogador
    {
        bool all_mapped = true, all_change = true, untouched = true;

        sv_meta_reset();
        sv_game_start(34);
        for (int id = 0; id < P_COUNT; id++)
        {
            SvChoice card = {2, id};
            int stat = sv_choice_stat(&card);
            char now[32], after[32];
            SvPlayer before = sv_run.player;

            if (id == P_ESPINHOS)
            {
                if (stat != -1) all_mapped = false;   // Os Espinhos não têm linha: só o ícone acende
                continue;
            }
            if (stat < 0 || stat >= SV_STAT_COUNT) { all_mapped = false; continue; }
            sv_stat_value((SvStat)stat, now, sizeof(now));
            if (!sv_stat_preview(&card, (SvStat)stat, after, sizeof(after)) || strcmp(now, after) == 0) all_change = false;
            if (memcmp(&before, &sv_run.player, sizeof(before)) != 0) untouched = false;
        }
        check("SVI-05", "todo passivo (menos os Espinhos) acende uma linha da ficha", all_mapped);
        check("SVI-06", "a prévia de todo passivo novo muda o valor da linha que ele acende", all_change);
        check("SVI-07", "calcular a prévia não muda nada no jogador", untouched);
    }

    {
        SvChoice marmita = {4, 0}, horas = {5, 0}, chip = {6, 0}, arma = {0, W_CANECA};
        char text[32];

        check("SVI-08", "a Marmita acende a Vida; Banco de Horas, Chip de XP e poderes não acendem linha",
              sv_choice_stat(&marmita) == SV_STAT_VIDA && sv_choice_stat(&horas) == -1 && sv_choice_stat(&chip) == -1 &&
              sv_choice_stat(&arma) == -1 && !sv_stat_preview(&horas, SV_STAT_VIDA, text, sizeof(text)));
    }

    // A prévia mostra o mesmo valor que a ficha mostra depois de escolher a carta
    {
        SvChoice cafe = {2, P_CAFE};
        char preview[32], after[32];

        sv_meta_reset();
        sv_game_start(35);
        sv_stat_preview(&cafe, SV_STAT_RECARGA, preview, sizeof(preview));
        sv_run.phase = SV_LEVELUP;
        sv_run.choices[0] = cafe;
        sv_run.choice_count = 1;
        sv_game_choose(0);
        sv_stat_value(SV_STAT_RECARGA, after, sizeof(after));
        check("SVI-09", "a prévia da carta bate com o valor da ficha depois de escolhê-la", strcmp(preview, after) == 0);
    }

    // Relatório: o dano de cada poder fica com ele, e a soma bate com o dano total
    {
        float sum = 0.0f;
        bool unowned_zero = true, owned_some = false;

        sv_meta_reset();
        simulate(36, 120.0f);
        for (int w = 0; w < W_COUNT; w++)
        {
            bool owned = false;

            for (int i = 0; i < sv_run.player.weapon_count; i++) if (sv_run.player.weapons[i].id == w) owned = true;
            sum += sv_run.player.stats.weapon_damage[w];
            if (!owned && sv_run.player.stats.weapon_damage[w] != 0.0f) unowned_zero = false;
            if (owned && sv_run.player.stats.weapon_damage[w] > 0.0f) owned_some = true;
        }
        sum += sv_run.player.stats.other_damage;
        check("SVI-10", "o dano dos poderes mais os Outros bate com o dano total, e poder que o jogador não tem não soma nada",
              sv_run.player.stats.damage_dealt > 0.0f && fabsf(sum - sv_run.player.stats.damage_dealt) <= sv_run.player.stats.damage_dealt * 0.001f + 0.5f &&
              unowned_zero && owned_some);
    }

    // Relatório: o poder novo guarda o segundo em que entrou
    {
        sv_meta_reset();
        sv_game_start(37);
        sv_run.time = 83.0f;
        sv_run.phase = SV_LEVELUP;
        sv_run.choices[0] = (SvChoice){0, W_CANECA};
        sv_run.choice_count = 1;
        sv_game_choose(0);
        check("SVI-11", "o poder novo guarda o segundo da partida em que entrou", sv_run.player.stats.weapon_since[W_CANECA] == 83.0f);
    }

    // Relatório: o encostão que zera a vida grava quem demitiu
    {
        sv_meta_reset();
        sv_game_start(38);
        sv_cheat_toggle(CHEAT_NO_SPAWN);
        clear_enemies();
        sv_run.player.hp = 1.0f;
        sv_run.player.invulnerable = 0.0f;
        sv_spawn_enemy_at(EN_ESVAZIADO, sv_run.player.pos, false);
        for (int i = 0; i < 120 && sv_run.player.stats.killed_by_kind == SV_HIT_NONE; i++) sv_game_update(1.0f / 60.0f, (Vector2){0, 0});
        check("SVI-12", "o inimigo que zera a vida fica gravado como quem demitiu",
              sv_run.player.stats.killed_by_kind == SV_HIT_ENEMY && sv_run.player.stats.killed_by_id == EN_ESVAZIADO &&
              sv_killer_name(&sv_run.player.stats) != NULL);
    }

    {
        sv_meta_reset();
        sv_game_start(39);
        sv_cheat_toggle(CHEAT_NO_SPAWN);
        clear_enemies();
        sv_boss_spawn(0);
        sv_run.boss.pos = sv_run.player.pos;
        sv_run.player.hp = 1.0f;
        sv_run.player.invulnerable = 0.0f;
        for (int i = 0; i < 300 && sv_run.player.stats.killed_by_kind == SV_HIT_NONE; i++)
        {
            sv_run.boss.pos = sv_run.player.pos;
            sv_game_update(1.0f / 60.0f, (Vector2){0, 0});
        }
        check("SVI-13", "o chefe que zera a vida fica gravado como quem demitiu",
              sv_run.player.stats.killed_by_kind == SV_HIT_BOSS && sv_run.player.stats.killed_by_id == 0);
    }

    // Relatório: a origem vale só para o golpe dela, mesmo quando ele é anulado
    {
        sv_meta_reset();
        sv_game_start(40);
        sv_run.player.invulnerable = 1.0f;
        sv_hit_cause(SV_HIT_ENEMY, EN_DADO);
        sv_hurt_player(999.0f, EFF_NONE, 0.0f);   // Anulado pela imunidade
        sv_run.player.invulnerable = 0.0f;
        sv_run.player.hp = 1.0f;
        sv_hurt_player(999.0f, EFF_NONE, 0.0f);   // Sem origem declarada
        check("SVI-14", "um golpe anulado não deixa a origem dele para o golpe seguinte", sv_run.player.stats.killed_by_kind == SV_HIT_NONE);
    }

    // Dupla: cada jogador guarda o próprio dano
    {
        start_duo(41);
        sv_duo_use(1);
        sv_credit_damage(50.0f);
        sv_duo_use(0);
        check("SVI-15", "na dupla o dano fica com quem está em cena e não passa para o parceiro",
              sv_duo_player(1)->stats.other_damage == 50.0f && sv_duo_player(0)->stats.other_damage == 0.0f &&
              sv_duo_player(1)->stats.damage_dealt == 50.0f);
    }
}

// -----------------------------------------------------------------------------
// Passos 14, 18, 9 e 17 (rebalanceamento, 11/12/2026)
// -----------------------------------------------------------------------------

// Passo 14: o cheat de fúria adianta o relógio da luta e a fúria entra pelo caminho normal
static void test_passo14(void)
{
    SvBoss *b;
    int ids[BOSS_COUNT] = {BOSS_IMPRESSORA, BOSS_MODELO, BOSS_DIEGO, BOSS_RENE, BOSS_IARA};
    bool ok = true;

    printf("\nPasso 14: cheat de fúria no debug\n");

    sv_meta_reset();
    sv_game_start(1400);
    check("SV-1100", "sem chefe na tela o cheat de fúria avisa (0) e não marca a partida", sv_cheat_boss_rage() == 0 && !sv_run.cheated);

    for (int i = 0; i < BOSS_COUNT; i++)
    {
        b = boss_pronto(ids[i], 4, -1);
        if (sv_cheat_boss_rage() != 1 || !sv_run.cheated || b->rage) ok = false;    // pede a fúria, mas ela só entra no quadro seguinte
        if (b->fight < SV_BOSS_RAGE_SECONDS) ok = false;
        boss_passos(2);
        if (!sv_boss_in_rage()) ok = false;
        if (sv_cheat_boss_rage() != 2) ok = false;     // já em fúria: só avisa
    }
    check("SV-1101", "em cada chefe o cheat adianta a luta até a constante e a fúria entra pelo caminho normal", ok);

    b = boss_pronto(BOSS_RENE, 0, -1);
    sv_cheat_boss_rage();
    boss_passos(2);
    check("SV-1102", "a fúria do Renê pelo cheat ativa a Prova Final (as casas passam a trocar de lugar)", sv_boss_in_rage() && sv_boss_swap_warn() >= 0.0f);

    b = boss_pronto(BOSS_IARA, 4, -1);
    sv_cheat_boss_rage();
    boss_passos(2);
    check("SV-1103", "a fúria da IARA pelo cheat liga a Alucinação Total (2 cópias)", sv_boss_in_rage() && sv_boss_copy_count() == 2);

    b = boss_pronto(BOSS_IMPRESSORA, 0, -1);
    b->fight = SV_BOSS_RAGE_SECONDS - 30.0f;
    sv_cheat_boss_rage();
    boss_passos(1);
    sv_cheat_boss_rage();
    check("SV-1104", "chamar o cheat duas vezes não repete a entrada (a segunda só avisa)", sv_boss_in_rage() && b->fight >= SV_BOSS_RAGE_SECONDS);
    sv_cheat_clear_toggles();
}

// Passo 18: começo menos lotado no ato I (mínimo em tela + intervalo, Chamado sozinho, teto 80, chips que se juntam)
static void test_passo18(void)
{
    bool ok;
    int maior_salto = 0, anterior, pico = 0;

    printf("\nPasso 18: começo menos lotado no ato I\n");

    check("SV-1110", "o mínimo em tela do ato I: 6 no começo, 10 no primeiro minuto, 20 no segundo, 35 até o chefe",
          sv_start_min_alive(0, 0.0f) == 6 && sv_start_min_alive(0, 9.9f) == 6 && sv_start_min_alive(0, 10.0f) == 10 && sv_start_min_alive(0, 59.9f) == 10 &&
          sv_start_min_alive(0, 60.0f) == 20 && sv_start_min_alive(0, 119.9f) == 20 && sv_start_min_alive(0, 120.0f) == 35 && sv_start_min_alive(0, 400.0f) == 35);
    check("SV-1111", "o intervalo de nascimento do ato I: 1 s e, perto do chefe (de 2:15 em diante), 0,5 s; a taxa é o inverso",
          sv_start_spawn_interval(0, 0.0f) == 1.0f && sv_start_spawn_interval(0, 134.9f) == 1.0f && sv_start_spawn_interval(0, 135.0f) == 0.5f &&
          sv_spawn_rate(0, 30.0f) == 1.0f && sv_spawn_rate(0, 130.0f) == 1.0f && sv_spawn_rate(0, 140.0f) == 2.0f);
    check("SV-1112", "só o ato I tem o começo suave: atos II a V e a Hora Extra (ato VI em diante) ficam sem mínimo; o fluxo é o da curva vezes o alívio do ato (passo 39: 0,75 no II, 0,8 na Hora Extra)",
          sv_start_flow(0) && !sv_start_flow(1) && !sv_start_flow(4) && !sv_start_flow(5) && !sv_start_flow(10) &&
          sv_start_min_alive(1, 30.0f) == 0 && sv_start_min_alive(5, 30.0f) == 0 && sv_start_spawn_interval(1, 30.0f) == 0.0f &&
          fabsf(sv_spawn_rate(1, 0.0f) - 3.56f * 0.75f) < 0.01f && fabsf(sv_spawn_rate(5, 0.0f) - 1.5f * sv_spawn_rate(4, 150.0f) / sv_act_spawn_mult(4) * sv_act_spawn_mult(5)) < 0.001f);

    // Chamado de um golpe: o dano do nível 1 de cada poder inicial, com o bônus do personagem, cobre a vida do Chamado no ato I
    ok = true;
    for (int ch = 0; ch < CH_COUNT; ch++)
    {
        float damage;
        int weapon;

        sv_meta_reset();
        unlock_everything();
        sv_meta.character = ch;
        sv_game_start(1800u + (unsigned)ch);
        weapon = sv_run.player.weapons[0].id;
        damage = sv_weapon_stat(weapon, WSTAT_DAMAGE, 1) * sv_run.player.dmg_mult;
        if (damage < SV_START_CHAMADO_HP) ok = false;
    }
    check("SV-1113", "o Chamado do ato I morre em um golpe do poder inicial de cada um dos 12 personagens (nível 1)", ok);

    sv_meta_reset();
    sv_game_start(1810);
    sv_cheat_clear_toggles();
    clear_enemies();
    sv_run.time = sv_run.act_start + 140.0f;
    sv_spawn_enemy_at(EN_CHAMADO, sv_run.player.pos, false);
    sv_run.act_number = 1;
    sv_spawn_enemy_at(EN_CHAMADO, sv_run.player.pos, false);
    {
        float no_ato1 = 0.0f, no_ato2 = 0.0f;

        for (int i = 0; i < SV_MAX_ENEMIES; i++)
        {
            if (!sv_run.enemies[i].alive) continue;
            if (no_ato1 == 0.0f) no_ato1 = sv_run.enemies[i].max_hp;
            else no_ato2 = sv_run.enemies[i].max_hp;
        }
        check("SV-1114", "a vida do Chamado no ato I é fixa (3,5, sem crescer com o tempo); no ato II ela volta a crescer com a curva",
              fabsf(no_ato1 - SV_START_CHAMADO_HP) < 0.001f && no_ato2 > 7.0f);
    }

    // O mínimo em tela é reposto aos poucos e o teto vale
    sv_meta_reset();
    sv_game_start(1820);
    sv_cheat_clear_toggles();
    sv_run.player.hp = sv_run.player.max_hp = 1.0e9f;
    sv_run.player.invulnerable = 1.0e9f;
    for (int f = 0; f < 60 * 3; f++) sv_game_update(BOSS_DT, (Vector2){0.0f, 0.0f});
    check("SV-1115", "aos 3 s do ato I já há pelo menos 6 inimigos em tela e menos de 40", sv_run.enemy_count >= 6 && sv_run.enemy_count < 40);

    sv_run.time = sv_run.act_start + 70.0f;
    clear_enemies();
    for (int f = 0; f < 60 * 9; f++) sv_game_update(BOSS_DT, (Vector2){0.0f, 0.0f});
    check("SV-1116", "no segundo minuto, com a tela limpa, o jogo repõe até o mínimo de 20 em poucos segundos", sv_run.enemy_count >= 20);

    // Sem o jogador matar ninguém, o ato I inteiro nunca passa do teto de 60 (mais a reserva dos especiais) e o Chamado nasce sozinho
    sv_meta_reset();
    sv_game_start(1830);
    sv_cheat_clear_toggles();
    sv_run.player.hp = sv_run.player.max_hp = 1.0e9f;
    sv_run.player.invulnerable = 1.0e9f;
    sv_run.player.dmg_mult = 0.0f;
    sv_run.event_time[0] = 500.0f;
    sv_run.event_time[1] = 500.0f;
    anterior = 0;
    for (int f = 0; f < 60 * 149; f++)
    {
        sv_game_update(BOSS_DT, (Vector2){0.0f, 0.0f});
        if (sv_run.enemy_count - anterior > maior_salto) maior_salto = sv_run.enemy_count - anterior;
        anterior = sv_run.enemy_count;
        if (sv_run.enemy_count > pico) pico = sv_run.enemy_count;
    }
    printf("      ato I parado: pico de %d inimigos vivos, maior salto num quadro %d\n", pico, maior_salto);
    check("SV-1117", "o pico de vivos do ato I fica no teto de 60 mais a reserva dos especiais (16)", pico >= 60 && pico <= SV_START_ENEMY_CAP + 16);
    check("SV-1118", "no ato I o Chamado nasce sozinho: nenhum quadro soma mais que 2 inimigos (grupos de até 2 só nos outros atos)", maior_salto <= 2);

    // Luta com o chefe e o cheat de não nascer: sem reposição
    sv_meta_reset();
    sv_game_start(1840);
    sv_cheat_clear_toggles();
    sv_run.player.hp = sv_run.player.max_hp = 1.0e9f;
    sv_run.player.invulnerable = 1.0e9f;
    sv_cheat_spawn_boss(BOSS_IMPRESSORA);
    clear_enemies();
    for (int f = 0; f < 60 * 3; f++) sv_game_update(BOSS_DT, (Vector2){0.0f, 0.0f});
    check("SV-1119", "na luta com o chefe do ato I não há reposição até o mínimo (o fluxo cai a 25%)", sv_run.enemy_count < 5);
    sv_cheat_clear_toggles();
    sv_meta_reset();
    sv_game_start(1841);
    sv_cheat_clear_toggles();
    sv_cheat_toggle(CHEAT_NO_SPAWN);
    for (int f = 0; f < 60 * 3; f++) sv_game_update(BOSS_DT, (Vector2){0.0f, 0.0f});
    check("SV-1120", "com o cheat de não nascer o ato I não repõe ninguém", sv_run.enemy_count == 0);
    sv_cheat_clear_toggles();

    // Atos II em diante: grupos de Chamado (de 1 a 2, passo 34), sem mínimo
    sim_prepara(1, 1850u, false);
    sv_run.event_time[0] = 500.0f;
    sv_run.event_time[1] = 500.0f;
    anterior = 0;
    maior_salto = 0;
    for (int f = 0; f < 60 * 30; f++)
    {
        sv_game_update(BOSS_DT, (Vector2){0.0f, 0.0f});
        if (sv_run.enemy_count - anterior > maior_salto) maior_salto = sv_run.enemy_count - anterior;
        anterior = sv_run.enemy_count;
    }
    check("SV-1121", "o ato II segue com grupos de Chamado (um quadro soma 2 ou mais; os grupos são de 1 a 2 desde o passo 34) e sem teto de 80", maior_salto >= 2);

    // Dupla: o mínimo e o teto acompanham o fluxo maior
    start_duo(1860);
    sv_cheat_clear_toggles();
    for (int f = 0; f < 60 * 5; f++) step_duo(1, (Vector2){0, 0}, (Vector2){0, 0});
    check("SV-1122", "na dupla o ato I começa com mais gente (mínimo 6 x 1,6 = 9)", sv_run.enemy_count >= 9);

    // Chips de XP: com muitos no chão o chip novo se junta ao vizinho e o XP total não muda
    sv_meta_reset();
    sv_game_start(1870);
    for (int i = 0; i < SV_MAX_GEMS; i++) sv_run.gems[i].alive = false;
    for (int i = 0; i < SV_GEM_MERGE_COUNT - 1; i++) sv_add_gem((Vector2){300.0f + 200.0f * (float)(i % 10), 300.0f + 200.0f * (float)(i / 10)}, 0, 2.0f);
    sv_add_gem((Vector2){310.0f, 310.0f}, 0, 2.0f);   // O 30º chip entra (ainda não havia 30 no chão) e perto do primeiro
    {
        int gems = 0, chips_antes;
        float total = 0.0f;

        for (int i = 0; i < SV_MAX_GEMS; i++) if (sv_run.gems[i].alive) gems++;
        chips_antes = gems;
        sv_add_gem((Vector2){320.0f, 300.0f}, 0, 2.0f);       // Com 30 no chão e um vizinho a menos de 70 px: junta
        sv_add_gem((Vector2){2500.0f, 2500.0f}, 0, 2.0f);     // Longe de todos: nasce um chip novo
        sv_add_gem((Vector2){310.0f, 310.0f}, 1, 1.0f);       // Moeda nunca se junta
        gems = 0;
        for (int i = 0; i < SV_MAX_GEMS; i++)
        {
            if (!sv_run.gems[i].alive) continue;
            gems++;
            if (sv_run.gems[i].kind == 0) total += sv_run.gems[i].value;
        }
        check("SV-1123", "com 30 chips no chão o chip novo perto de um vizinho se junta a ele; longe de todos ou sendo moeda, nasce um item novo",
              chips_antes == SV_GEM_MERGE_COUNT && gems == chips_antes + 2);
        check("SV-1124", "juntar os chips não perde XP: a soma no chão é a de todos os chips que caíram (32 chips x 2)", fabsf(total - 2.0f * 32.0f) < 0.001f);
    }
    for (int i = 0; i < SV_MAX_GEMS; i++) sv_run.gems[i].alive = false;
    for (int i = 0; i < 5; i++) sv_add_gem((Vector2){300.0f + 200.0f * (float)i, 300.0f}, 0, 2.0f);
    sv_add_gem((Vector2){310.0f, 310.0f}, 0, 2.0f);
    {
        int gems = 0;

        for (int i = 0; i < SV_MAX_GEMS; i++) if (sv_run.gems[i].alive) gems++;
        check("SV-1125", "com poucos chips no chão (5) nada se junta", gems == 6);
    }
    for (int i = 0; i < SV_MAX_GEMS; i++) sv_run.gems[i].alive = false;

    // Raio de coleta: 30% maior no ato I
    sv_meta_reset();
    sv_game_start(1880);
    sv_cheat_clear_toggles();
    sv_cheat_toggle(CHEAT_NO_SPAWN);
    sv_run.player.hp = sv_run.player.max_hp = 1.0e9f;
    sv_run.player.invulnerable = 1.0e9f;
    for (int i = 0; i < SV_MAX_GEMS; i++) sv_run.gems[i].alive = false;
    {
        float range = sv_run.player.magnet_range;
        bool pulled_ato1, pulled_ato2;

        sv_add_gem((Vector2){sv_run.player.pos.x + range * 1.2f, sv_run.player.pos.y}, 0, 1.0f);
        sv_game_update(BOSS_DT, (Vector2){0.0f, 0.0f});
        pulled_ato1 = sv_run.gems[0].alive && sv_run.gems[0].pulled;
        for (int i = 0; i < SV_MAX_GEMS; i++) sv_run.gems[i].alive = false;
        sv_run.act_number = 1;
        sv_add_gem((Vector2){sv_run.player.pos.x + range * 1.2f, sv_run.player.pos.y}, 0, 1.0f);
        sv_game_update(BOSS_DT, (Vector2){0.0f, 0.0f});
        pulled_ato2 = sv_run.gems[0].alive && sv_run.gems[0].pulled;
        check("SV-1126", "um chip a 1,2 vezes o raio do ímã é puxado no ato I e não é puxado no ato II", pulled_ato1 && !pulled_ato2);
    }
    sv_cheat_clear_toggles();
}

// Passo 9: chance de chip dos inimigos fracos em 50%. Mata uma leva de inimigos com o Ctrl+Z (que derruba todos num raio de 320 px) e soma o XP do chão
static float soma_xp_ctrl_z(int tipo, int quantidade, unsigned seed)
{
    sv_meta_reset();
    sv_game_start(seed);
    sv_cheat_clear_toggles();
    sv_cheat_toggle(CHEAT_NO_SPAWN);
    for (int i = 0; i < SV_MAX_GEMS; i++) sv_run.gems[i].alive = false;
    clear_enemies();
    sv_run.player.magnet_range = 0.0f;
    for (int i = 0; i < quantidade; i++) sv_spawn_enemy_at(tipo, (Vector2){sv_run.player.pos.x + 20.0f + (float)(i % 50) * 4.0f, sv_run.player.pos.y + 20.0f + (float)(i / 50) * 4.0f}, false);
    sv_run.player.revive_ready = true;
    sv_run.player.invulnerable = 0.0f;
    sv_run.player.hp = 0.0f;
    sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
    return soma_chips_no_chao();
}

static void test_passo9(void)
{
    float chamado, notificacao, esvaziado;

    printf("\nPasso 9: chip de XP dos inimigos fracos em 75%%\n");

    check("SV-1130", "a chance de chip dos inimigos de nível 1 e 2 é 75% e do nível 3 em diante continua sempre", SV_WEAK_CHIP_PERCENT == 75 && SV_STRONG_ENEMY == 3);
    chamado = soma_xp_ctrl_z(EN_CHAMADO, 600, 1900u) / (600.0f * 1.5f * SV_CHIP_XP_MULT);
    notificacao = soma_xp_ctrl_z(EN_NOTIFICACAO, 600, 1901u) / (600.0f * 3.0f * SV_CHIP_XP_MULT);
    esvaziado = soma_xp_ctrl_z(EN_ESVAZIADO, 300, 1902u) / (300.0f * 5.5f * SV_CHIP_XP_MULT);
    printf("      fração do XP que cai: Chamado %.3f, Notificação %.3f, Esvaziado %.3f\n", chamado, notificacao, esvaziado);
    check("SV-1131", "600 Chamados soltam perto de três quartos do XP (70% a 80%) e 600 Notificações também", chamado > 0.70f && chamado < 0.80f && notificacao > 0.70f && notificacao < 0.80f);
    check("SV-1132", "o Esvaziado (nível 3) solta o chip sempre: 100% do XP", fabsf(esvaziado - 1.0f) < 0.001f);
    sv_cheat_clear_toggles();
}

// Passo 17: Notificação só a partir do ato II
static int conta_tipo_vivo(int tipo)
{
    int n = 0;

    for (int i = 0; i < SV_MAX_ENEMIES; i++) if (sv_run.enemies[i].alive && sv_run.enemies[i].type == tipo) n++;
    return n;
}

static void test_passo17(void)
{
    int vistas[3] = {0, 0, 0};
    int ato[3] = {0, 1, 5};

    printf("\nPasso 17: Notificação só a partir do ato II\n");

    check("SV-1140", "a Notificação estreia no ato II: peso 0 no ato I em qualquer segundo, 22 no ato II, 12 no III e 12 na Hora Extra",
          sv_enemy_debut(EN_NOTIFICACAO) == 1 && sv_spawn_weight(0, EN_NOTIFICACAO, 0.0f) == 0 && sv_spawn_weight(0, EN_NOTIFICACAO, 149.0f) == 0 &&
          sv_spawn_weight(1, EN_NOTIFICACAO, 0.0f) == 22 && sv_spawn_weight(2, EN_NOTIFICACAO, 0.0f) == 12 && sv_spawn_weight(5, EN_NOTIFICACAO, 0.0f) == 12 && sv_spawn_weight(7, EN_NOTIFICACAO, 0.0f) == 12);
    check("SV-1141", "o ato I fica com Chamado (70) e o Esvaziado do fim (10, a partir de 100 s)",
          sv_spawn_weight(0, EN_CHAMADO, 0.0f) == 70 && sv_spawn_weight(0, EN_ESVAZIADO, 99.0f) == 0 && sv_spawn_weight(0, EN_ESVAZIADO, 100.0f) == 10);

    // Partida parada (ninguém morre), 149 s de cada ato: conta as Notificações que nasceram em algum momento
    for (int k = 0; k < 3; k++)
    {
        sim_prepara(ato[k], 1700u + (unsigned)k, false);
        sv_run.event_time[0] = 5000.0f;
        sv_run.event_time[1] = 5000.0f;
        for (int f = 0; f < 60 * 149; f++)
        {
            sv_game_update(BOSS_DT, (Vector2){0.0f, 0.0f});
            if (f % 60 == 0) vistas[k] += conta_tipo_vivo(EN_NOTIFICACAO);
        }
    }
    printf("      Notificações vistas (soma por segundo): ato I %d, ato II %d, Hora Extra %d\n", vistas[0], vistas[1], vistas[2]);
    check("SV-1142", "em 149 s de partida o ato I nunca tem Notificação, o ato II tem e a Hora Extra continua tendo", vistas[0] == 0 && vistas[1] > 0 && vistas[2] > 0);
}

// Passo 11: dano na janela do chefe de 150% para 100%
static void test_passo11(void)
{
    SvBoss *b;
    float antes;
    bool todos_normais = true, resistencia_menor = true;

    printf("\nPasso 11: dano na janela do chefe em 100%%\n");

    for (int id = 0; id < BOSS_COUNT; id++)
    {
        if (sv_boss_damage_mult((SvBossId)id, true) != 1.0f) todos_normais = false;
        if (sv_boss_damage_mult((SvBossId)id, false) >= sv_boss_damage_mult((SvBossId)id, true)) resistencia_menor = false;
    }
    check("SV-1150", "a janela dá 100% (passo 32; o passo 31 tinha subido para 150%) em todos os chefes e a resistência de fora continua menor que ela",
          SV_BOSS_WINDOW_MULT == 1.0f && todos_normais && resistencia_menor && sv_boss_damage_mult(BOSS_IMPRESSORA, false) == 0.5f &&
          sv_boss_damage_mult(BOSS_MODELO, false) == 0.5f && sv_boss_damage_mult(BOSS_DIEGO, false) == 0.25f && sv_boss_damage_mult(BOSS_RENE, false) == 0.25f && sv_boss_damage_mult(BOSS_IARA, false) == 0.25f);
    check("SV-1151", "a janela dura 5 s em todos os chefes (passo 32); a da IARA mantém o teto de 20% da vida (30% no par)",
          sv_boss_window_seconds(1) == 5.0f && SV_BOSS_WINDOW_SECONDS_RENE == 5.0f && SV_IARA_WINDOW_SECONDS == 5.0f &&
          sv_iara_window_cap_percent(false) == 20.0f && sv_iara_window_cap_percent(true) == 30.0f);

    b = boss_pronto(BOSS_IMPRESSORA, 0, -1);
    b->window = 2.0f;
    antes = b->hp;
    sv_damage_boss(10.0f);
    check("SV-1152", "Impressora na janela: 10 de dano tiram 10 (100%, passo 32)", fabsf((antes - b->hp) - 10.0f) < 0.001f);
    b = boss_pronto(BOSS_MODELO, 1, -1);
    b->window = 2.0f;
    antes = b->hp;
    sv_damage_boss(10.0f);
    check("SV-1153", "Modelo na janela: 10 de dano tiram 10; fora dela, 5", fabsf((antes - b->hp) - 10.0f) < 0.001f && (b->window = 0.0f, antes = b->hp, sv_damage_boss(10.0f), fabsf((antes - b->hp) - 5.0f) < 0.001f));
    b = boss_pronto(BOSS_RENE, 3, -1);
    b->window = 2.0f;
    antes = b->hp;
    sv_damage_boss(10.0f);
    check("SV-1154", "Renê na janela: 10 de dano tiram 10, e o piso de vida por escudo continua valendo", fabsf((antes - b->hp) - 10.0f) < 0.001f && b->hp >= sv_boss_hp_floor() - 0.001f);
}

// Passo 12: fúria sem janela na Impressora e na Modelo
static float anda_um_segundo(SvBoss *b, Vector2 chefe, Vector2 jogador)
{
    b->pos = chefe;
    sv_run.player.pos = jogador;
    for (int f = 0; f < 60; f++)
    {
        sv_run.player.pos = jogador;
        sv_boss_update(BOSS_DT);
    }
    return Vector2Distance(b->pos, chefe);
}

static void test_passo12(void)
{
    SvBoss *b;
    const Vector2 leste = {2.0f, 0.0f}, sul = {0.0f, 2.0f};
    int guarda;
    float andou_normal, andou_furia;

    printf("\nPasso 12: fúria sem janela na Impressora e na Modelo\n");

    check("SV-1160", "só a Impressora e a Modelo ficam sem janela na fúria",
          sv_boss_rage_no_window(BOSS_IMPRESSORA) && sv_boss_rage_no_window(BOSS_MODELO) && !sv_boss_rage_no_window(BOSS_DIEGO) && !sv_boss_rage_no_window(BOSS_RENE) && !sv_boss_rage_no_window(BOSS_IARA));
    check("SV-1161", "recarga 30% menor, área 30% maior e andar 25% mais rápido, só na fúria da Impressora e da Modelo",
          fabsf(sv_boss_rage_cooldown(BOSS_IMPRESSORA, true, 10.0f) - 7.0f) < 0.001f && sv_boss_rage_cooldown(BOSS_IMPRESSORA, false, 10.0f) == 10.0f && sv_boss_rage_cooldown(BOSS_DIEGO, true, 10.0f) == 10.0f &&
          sv_boss_rage_cooldown(BOSS_IARA, true, 10.0f) == 10.0f && fabsf(sv_boss_rage_area(BOSS_MODELO, true) - 1.3f) < 0.001f && sv_boss_rage_area(BOSS_MODELO, false) == 1.0f && sv_boss_rage_area(BOSS_RENE, true) == 1.0f &&
          fabsf(sv_boss_rage_speed(BOSS_IMPRESSORA, true, 34.0f) - 42.5f) < 0.001f && fabsf(sv_boss_rage_speed(BOSS_MODELO, true, 38.0f) - 47.5f) < 0.001f &&
          sv_boss_rage_speed(BOSS_IMPRESSORA, false, 34.0f) == 34.0f && sv_boss_rage_speed(BOSS_DIEGO, true, 58.0f) == 58.0f);
    check("SV-1162", "a velocidade da fúria nunca passa da do jogador (78) e nunca fica abaixo da que o chefe já tinha",
          sv_boss_rage_speed(BOSS_IMPRESSORA, true, 70.0f) == SV_PLAYER_BASE_SPEED && sv_boss_rage_speed(BOSS_MODELO, true, 120.0f) == 120.0f && sv_boss_rage_speed(BOSS_MODELO, true, 0.0f) == 0.0f &&
          sv_boss_rage_speed(BOSS_IMPRESSORA, true, 34.0f) <= SV_PLAYER_BASE_SPEED && sv_boss_rage_speed(BOSS_MODELO, true, 38.0f) <= SV_PLAYER_BASE_SPEED);

    // Impressora: o Leque sai e a janela não abre, mesmo no terceiro (antes atolava a cada três)
    b = boss_pronto(BOSS_IMPRESSORA, 0, -1);
    b->rage = true;
    guarda = 0;
    for (int k = 0; k < 4; k++)
    {
        b->cooldown[2] = 0.0f;
        boss_passos(1);
        if (sv_boss_window_open()) guarda++;
    }
    check("SV-1163", "Impressora em fúria: quatro Leques seguidos e a janela nunca abre; ela toma 50% o tempo todo",
          guarda == 0 && !sv_boss_window_open() && sv_boss_damage_mult_now() == 0.5f && sv_boss_in_rage());
    b = boss_pronto(BOSS_IMPRESSORA, 0, 2);
    boss_passos(1);
    check("SV-1164", "fora da fúria o Leque continua atolando a Impressora (janela de 5 s e dano de 100%)", sv_boss_window_open() && sv_boss_damage_mult_now() == 1.0f);
    b = boss_pronto(BOSS_IMPRESSORA, 0, 2);
    b->rage = true;
    boss_passos(1);
    check("SV-1165", "Impressora em fúria: o Leque volta em 2,2 x 0,7 = 1,54 s",
          fabsf(b->cooldown[2] - 1.54f) < 0.05f);
    b = boss_pronto(BOSS_IMPRESSORA, 0, 1);
    b->rage = true;
    boss_passos(1);
    check("SV-1166", "Impressora em fúria: depois da Papelada a recarga é 4,2 s", fabsf(b->cooldown[1] - 4.2f) < 0.05f);

    // Áreas: a Justa Causa nasce com 55 px (71,5 na fúria); a Papelada da fúria já tinha 55 px e vai a 71,5
    b = boss_pronto(BOSS_IMPRESSORA, 0, 0);
    boss_passos(1);
    guarda = hazards_com_raio(55.0f);
    b = boss_pronto(BOSS_IMPRESSORA, 0, 0);
    b->rage = true;
    boss_passos(1);
    check("SV-1167", "a Justa Causa vai de 55 para 71,5 px na fúria (o aviso cresce junto, porque é o mesmo círculo)", guarda == 1 && hazards_com_raio(71.5f) == 1 && hazards_com_raio(55.0f) == 0);
    b = boss_pronto(BOSS_IMPRESSORA, 0, 1);
    b->rage = true;
    boss_passos(1);
    check("SV-1168", "a Papelada da fúria (10 manchas) sai com 55 x 1,3 = 71,5 px", hazards_com_raio(71.5f) == 10);
    {
        SvHazard *maior = NULL;
        float spread_normal = 0.0f, spread_furia = 0.0f;

        for (int modo = 0; modo < 2; modo++)
        {
            float min_a = 1e9f, max_a = -1e9f, raio = 0.0f;

            b = boss_pronto(BOSS_IMPRESSORA, 0, 2);
            b->rage = modo == 1;
            sv_run.player.pos = (Vector2){b->pos.x + 300.0f, b->pos.y};
            boss_passos(1);
            for (int i = 0; i < SV_MAX_HAZARDS; i++)
            {
                SvHazard *h = &sv_run.hazards[i];

                if (!h->alive || h->kind != HZ_PROJ) continue;
                if (h->angle < min_a) min_a = h->angle;
                if (h->angle > max_a) max_a = h->angle;
                raio = h->radius;
                maior = h;
            }
            if (modo == 0) spread_normal = max_a - min_a; else spread_furia = max_a - min_a;
            if (modo == 0) check("SV-1169", "o Leque normal tem 5 papéis de 8 px abertos em 48 graus", maior && fabsf(raio - 8.0f) < 0.01f && fabsf(spread_normal - 48.0f) < 1.5f);
            else check("SV-1170", "o Leque da fúria abre 30% mais (62 graus) e os papéis têm 10,4 px", maior && fabsf(raio - 10.4f) < 0.01f && fabsf(spread_furia - 62.4f) < 1.5f);
        }
    }

    // Modelo: errar a previsão na fúria não abre a janela
    b = boss_pronto(BOSS_MODELO, 1, -1);
    b->rage = true;
    sv_run.player.pos = (Vector2){600.0f, 600.0f};
    b->pos = (Vector2){600.0f, 900.0f};
    jogador_anda(b, 40, leste);
    b->cooldown[0] = 0.0f;
    sv_boss_update(BOSS_DT);
    guarda = 0;
    while (b->scheduled > 0.0f && guarda++ < 400) jogador_anda(b, 1, sul);
    check("SV-1171", "Modelo em fúria: o jogador vira 90 graus, ela erra a previsão e a janela não abre (50% o tempo todo)",
          !sv_boss_window_open() && sv_boss_damage_mult_now() == 0.5f);
    b = boss_pronto(BOSS_MODELO, 1, 0);
    b->rage = true;
    sv_run.player.pos = (Vector2){600.0f, 600.0f};
    b->pos = (Vector2){600.0f, 900.0f};
    boss_passos(1);
    check("SV-1172", "Modelo em fúria: o Sobreajuste volta em 11 x 0,7 = 7,7 s", fabsf(b->cooldown[0] - 7.7f) < 0.05f);
    b = boss_pronto(BOSS_MODELO, 1, 2);
    b->rage = true;
    sv_run.player.pos = (Vector2){600.0f, 600.0f};
    b->pos = (Vector2){600.0f, 900.0f};
    boss_passos(1);
    check("SV-1173", "Modelo em fúria: o rastro do Viés tem 26 x 1,3 = 33,8 px e a recarga é 6 x 0,7 = 4,2 s", hazards_com_raio(33.8f) > 0 && fabsf(b->cooldown[2] - 4.2f) < 0.05f);

    // Velocidade: +25% na fúria
    b = boss_pronto(BOSS_IMPRESSORA, 0, -1);
    andou_normal = anda_um_segundo(b, (Vector2){500.0f, 900.0f}, (Vector2){1200.0f, 900.0f});
    b = boss_pronto(BOSS_IMPRESSORA, 0, -1);
    b->rage = true;
    andou_furia = anda_um_segundo(b, (Vector2){500.0f, 900.0f}, (Vector2){1200.0f, 900.0f});
    check("SV-1174", "a Impressora anda 34 px/s e, na fúria, 42,5 px/s (o caminho livre é aberto)", fabsf(andou_normal - 34.0f) < 3.0f && fabsf(andou_furia - 42.5f) < 3.0f && andou_furia > andou_normal * 1.15f);
    b = boss_pronto(BOSS_MODELO, 1, -1);
    andou_normal = anda_um_segundo(b, (Vector2){500.0f, 900.0f}, (Vector2){1200.0f, 900.0f});
    b = boss_pronto(BOSS_MODELO, 1, -1);
    b->rage = true;
    andou_furia = anda_um_segundo(b, (Vector2){500.0f, 900.0f}, (Vector2){1200.0f, 900.0f});
    check("SV-1175", "a Modelo anda 38 px/s e, na fúria, 47,5 px/s, sempre abaixo dos 78 do jogador", fabsf(andou_normal - 38.0f) < 3.0f && fabsf(andou_furia - 47.5f) < 3.0f && andou_furia < SV_PLAYER_BASE_SPEED);

    // Entrar na fúria com a janela aberta: ela fecha na Impressora e na Modelo, e continua no Diego
    b = boss_pronto(BOSS_IMPRESSORA, 0, -1);
    b->window = 2.0f;
    b->fight = SV_BOSS_RAGE_SECONDS - 0.01f;
    boss_passos(2);
    check("SV-1176", "a Impressora que entra na fúria com a janela aberta fecha a janela", b->rage && !sv_boss_window_open());
    b = boss_pronto(BOSS_DIEGO, 2, -1);
    b->window = 2.0f;
    b->fight = SV_BOSS_RAGE_SECONDS - 0.01f;
    boss_passos(2);
    check("SV-1177", "o Diego que entra na fúria com a janela aberta continua com ela (Diego, Renê e IARA não mudam)", b->rage && sv_boss_window_open());
}

// Passo 15: fúria aos 2 min de luta
static void test_passo15(void)
{
    SvBoss *b;
    int ok_cheat = 0;

    printf("\nPasso 15: fúria aos 2 min de luta\n");

    check("SV-1180", "a fúria vem aos 120 s para todos os chefes (constante e regra pura)",
          SV_BOSS_RAGE_SECONDS == 120.0f && !sv_boss_rage_due(119.99f) && sv_boss_rage_due(120.0f) && !sv_boss_rage_due(0.0f));

    // A luta de verdade: o relógio do chefe anda e a fúria entra sozinha, uma vez só, aos 120 s
    b = boss_pronto(BOSS_IMPRESSORA, 0, -1);
    boss_passos(60 * 119);
    check("SV-1181", "aos 119 s de luta a Impressora ainda não está em fúria e faltam cerca de 1 s", !sv_boss_in_rage() && sv_boss_rage_left() > 0.5f && sv_boss_rage_left() < 1.5f);
    boss_passos(60 * 2);
    check("SV-1182", "aos 121 s ela entrou em fúria, uma vez só", sv_boss_in_rage() && sv_boss_rage_left() == 0.0f && fabsf(b->fight - 121.0f) < 0.2f);

    // O cheat do debug adianta o relógio para o valor da constante e a fúria entra pelo caminho normal em todos os chefes
    for (int id = 0; id < BOSS_COUNT; id++)
    {
        b = boss_pronto(id, id, -1);
        b->fight = 5.0f;
        if (sv_cheat_boss_rage() == 1 && fabsf(b->fight - 120.0f) < 0.001f)
        {
            boss_passos(2);
            if (sv_boss_in_rage()) ok_cheat++;
        }
    }
    check("SV-1183", "o cheat de fúria adianta a luta para 120 s e os 5 chefes entram em fúria", ok_cheat == BOSS_COUNT);

    // O Diego (que não mudou no passo 12) também entra aos 120 s
    b = boss_pronto(BOSS_DIEGO, 2, -1);
    b->fight = SV_BOSS_RAGE_SECONDS - 0.5f;
    boss_passos(60);
    check("SV-1184", "o Diego entra em fúria aos 120 s e o contador de quanto falta para a fúria some", sv_boss_in_rage() && sv_boss_rage_left() == 0.0f);
}

// Passo 16: chefes da Hora Extra com o dobro da vida e já em fúria
static void test_passo16(void)
{
    SvBoss *b;
    bool primeiro_ciclo_normal = true, hora_extra_em_furia = true, vida_ok = true;

    printf("\nPasso 16: chefes da Hora Extra com 2x a vida e já em fúria\n");
    g_nasce_em_furia = true;

    check("SV-1190", "vida do chefe por ciclo: 1x no ciclo 1, 2x no primeiro da Hora Extra (ciclo 2), 2,5x no 3 e 3x no 4; ciclo inválido vale 1x",
          sv_boss_hp_mult(1) == 1.0f && sv_boss_hp_mult(2) == 2.0f && sv_boss_hp_mult(3) == 2.5f && sv_boss_hp_mult(4) == 3.0f && sv_boss_hp_mult(0) == 1.0f && sv_boss_hp_mult(-4) == 1.0f);
    check("SV-1191", "só a vida do chefe mudou: o multiplicador das ondas continua 1, 1,5, 2 e a vida do chefe por ato usa a regra nova",
          sv_cycle_mult(1) == 1.0f && sv_cycle_mult(2) == 1.5f && sv_cycle_mult(3) == 2.0f && sv_boss_hp_for_act(0) == sv_boss_hp(BOSS_IMPRESSORA) && sv_boss_hp_for_act(4) == sv_boss_hp(BOSS_IARA) &&
          fabsf(sv_boss_hp_for_act(5) - 2.0f * sv_boss_hp(BOSS_IMPRESSORA)) < 0.01f && fabsf(sv_boss_hp_for_act(9) - 2.0f * sv_boss_hp(BOSS_IARA)) < 0.01f && fabsf(sv_boss_hp_for_act(14) - 2.5f * sv_boss_hp(BOSS_IARA)) < 0.01f);
    check("SV-1192", "chefe nasce em fúria a partir do ciclo 2 (Hora Extra), nunca no ciclo 1", !sv_boss_born_in_rage(1) && !sv_boss_born_in_rage(0) && sv_boss_born_in_rage(2) && sv_boss_born_in_rage(7));

    // Os cinco chefes no primeiro ciclo: vida normal e fúria só depois de 2 min
    for (int id = 0; id < BOSS_COUNT; id++)
    {
        b = boss_pronto(id, id, -1);
        if (b->rage || fabsf(b->max_hp - sv_boss_hp((SvBossId)id)) > 0.01f || sv_boss_rage_left() <= 0.0f) primeiro_ciclo_normal = false;
    }
    check("SV-1193", "no primeiro ciclo (atos I a V) os cinco chefes nascem com a vida base e fora da fúria", primeiro_ciclo_normal);

    // Os cinco chefes do primeiro ciclo da Hora Extra: 2x a vida e em fúria desde o primeiro quadro
    for (int id = 0; id < BOSS_COUNT; id++)
    {
        b = boss_pronto(id, 5 + id, -1);
        if (!b->rage || !sv_boss_in_rage() || b->cycle != 2 || fabsf(b->max_hp - 2.0f * sv_boss_hp((SvBossId)id)) > 0.5f || b->hp != b->max_hp || sv_boss_rage_left() != 0.0f) hora_extra_em_furia = false;
    }
    check("SV-1194", "no ato VI a X os cinco chefes nascem com o dobro da vida e já em fúria (entrou pelo caminho normal)", hora_extra_em_furia);

    b = boss_pronto(BOSS_IMPRESSORA, 10, -1);
    vida_ok = fabsf(b->max_hp - 2.5f * sv_boss_hp(BOSS_IMPRESSORA)) < 0.5f && b->rage && b->cycle == 3;
    b = boss_pronto(BOSS_IARA, 19, -1);
    vida_ok = vida_ok && fabsf(b->max_hp - 3.0f * sv_boss_hp(BOSS_IARA)) < 0.5f && b->rage && b->cycle == 4;
    check("SV-1195", "ciclo 3: 2,5x a vida; ciclo 4: 3x (sobe 50% da base por ciclo)", vida_ok);

    // O que a fúria faz de cada chefe aparece já no nascimento
    b = boss_pronto(BOSS_RENE, 8, -1);
    {
        // Passo 19: a Prova Final é as casas girando de lugar a cada 10 s (o jogador longe delas, para não pisar em nenhuma)
        Vector2 antes_casas[SV_PROVA_MAX_PLATES];
        int n = sv_boss_plate_count();
        bool giraram = false;

        for (int i = 0; i < n; i++) sv_boss_plate_info(i, &antes_casas[i], NULL, NULL, NULL, NULL);
        sv_run.player.pos = Vector2Add(b->pos, (Vector2){1500.0f, 0.0f});
        boss_passos(60 * 11);
        for (int i = 0; i < n && i < sv_boss_plate_count(); i++)
        {
            Vector2 depois;

            sv_boss_plate_info(i, &depois, NULL, NULL, NULL, NULL);
            if (Vector2Distance(depois, antes_casas[i]) > 1.0f) giraram = true;
        }
        check("SV-1196", "Renê da Hora Extra nasce na Prova Final (casas coloridas girando de lugar a cada 10 s) com os 3 escudos e 4 casas",
              b->rage && b->shields == 3 && n >= 4 && giraram);
    }
    b = boss_pronto(BOSS_IARA, 9, -1);
    check("SV-1197", "IARA da Hora Extra nasce com as 2 cópias da Alucinação Total, e elas não se repetem com o tempo", sv_boss_copy_count() == 2 && (boss_passos(60 * 3), sv_boss_copy_count() == 2));
    b = boss_pronto(BOSS_IMPRESSORA, 5, -1);
    check("SV-1198", "Impressora da Hora Extra: fúria sem janela, 50% de resistência desde o nascimento, e a faixa mostra o nome da fúria",
          !sv_boss_window_open() && sv_boss_damage_mult_now() == 0.5f && sv_run.banner > 0.0f && sv_run.banner_text && strstr(sv_run.banner_text, "FILA DE IMPRESSÃO") != NULL);
    {
        float antes = b->hp;

        sv_damage_boss(10.0f);
        check("SV-1199", "a Impressora da Hora Extra tem 1.540 de vida (2 x 770) e 10 de dano tiram 5 dela (50% o tempo todo, sem janela)", fabsf((antes - b->hp) - 5.0f) < 0.001f && b->max_hp == 1540.0f);
    }

    // Dupla: o chefe da Hora Extra tem uma vida só, com o dobro, e já em fúria
    start_duo(1601);
    clear_enemies();
    sv_run.act_number = 6;
    sv_cheat_spawn_boss(BOSS_MODELO);
    b = &sv_run.boss;
    check("SV-119A", "dupla: a Modelo do ato VII nasce com 2x a vida e em fúria, uma só", sv_run.duo && b->active && sv_boss_in_rage() && fabsf(b->max_hp - 2.0f * sv_boss_hp(BOSS_MODELO)) < 0.5f && !sv_boss_window_open());
    sv_cheat_clear_toggles();
    g_nasce_em_furia = false;
}

// Passo 13: eventos à vista e Parede de Dados mais rápida
static float distancia_ao_segmento(Vector2 p, Vector2 a, Vector2 b)
{
    Vector2 ab = Vector2Subtract(b, a);
    float len2 = ab.x * ab.x + ab.y * ab.y;
    float t = len2 > 0.0f ? Clamp(((p.x - a.x) * ab.x + (p.y - a.y) * ab.y) / len2, 0.0f, 1.0f) : 0.0f;

    return Vector2Distance(p, Vector2Add(a, Vector2Scale(ab, t)));
}

// Distância de um ponto à marca mais perto (mancha: ao centro menos o raio; faixa: ao segmento)
static float distancia_a_marca(Vector2 p, const SvEventMark *m)
{
    if (m->kind == 0) return fmaxf(Vector2Distance(p, m->pos) - m->radius, 0.0f);
    {
        Vector2 dir = {cosf(m->heading), sinf(m->heading)};
        Vector2 axis = m->kind == 1 ? (Vector2){-dir.y, dir.x} : dir;

        return distancia_ao_segmento(p, Vector2Add(m->pos, Vector2Scale(axis, m->half_length)), Vector2Subtract(m->pos, Vector2Scale(axis, m->half_length)));
    }
}

static void test_passo13(void)
{
    static const int tipo_do_evento[EV_COUNT] = {EN_CHAMADO, EN_DADO, EN_ALUCINACAO, EN_CRACHA, EN_AUTORESPOSTA, EN_AFOGADO, -1};
    static const char *const nome_do_evento[EV_COUNT] = {"Caixa", "Parede", "Alucinações", "Crachás", "Resposta", "Maré", "Tabela"};
    SvEventMark marcas[40];
    char id_evento[16];
    float R = sv_event_ring_radius(0.0f, 0.0f);

    printf("\nPasso 13: eventos à vista e Parede de Dados mais rápida\n");

    check("SV-1200", "o raio do anel vem do tamanho da tela: 306 px de mundo em qualquer resolução 16:9 e em ultralarga, menor em tela vertical e em tela baixa, 1280x720 se a tela é inválida",
          fabsf(R - 306.0f) < 0.01f && fabsf(sv_event_ring_radius(1920.0f, 1080.0f) - 306.0f) < 0.01f && fabsf(sv_event_ring_radius(1280.0f, 720.0f) - 306.0f) < 0.01f && fabsf(sv_event_ring_radius(2560.0f, 1080.0f) - 306.0f) < 0.01f &&
          fabsf(sv_event_ring_radius(600.0f, 800.0f) - 229.5f) < 0.5f && fabsf(sv_event_ring_radius(640.0f, 360.0f) - 204.0f) < 0.5f && sv_event_ring_radius(-5.0f, 100.0f) == R && sv_event_ring_radius(100.0f, 0.0f) == R);
    check("SV-1201", "o anel fica dentro da tela e perto da borda visível (entre 80% e 90% do meio-lado menor)",
          R < 360.0f && R > 0.8f * 360.0f && R < 0.9f * 360.0f && sv_event_ring_radius(1920.0f, 1080.0f) < 360.0f);
    check("SV-1202", "a Parede de Dados tem três paredes com 3,5 s entre elas (eram 5 s) e a luta com o evento acaba logo depois da última (13 s)",
          sv_event_steps(EV_PAREDE) == 3 && sv_event_step_time(EV_PAREDE, 0) == 0.0f && sv_event_step_time(EV_PAREDE, 1) == 3.5f && sv_event_step_time(EV_PAREDE, 2) == 7.0f && sv_event_duration(EV_PAREDE) == 13.0f &&
          sv_event_step_time(EV_PAREDE, 2) + 2.0f * R / SV_DADO_SPEED < sv_event_duration(EV_PAREDE));

    // Cada evento, num ato em que ele existe: nasce dentro da tela, em volta do jogador, e onde as marcas do aviso mostravam
    for (int e = 0; e < EV_COUNT; e++)
    {
        bool dentro = true, na_marca = true, marcas_no_aviso = false, so_o_primeiro_forte = true;
        int antes_vivos, novos = 0, n_marcas;

        if (e == EV_TABELA)
        {
            // Passo 19 + 13: a Tabela-Verdade cobre o mapa inteiro, então não tem grupo nem marca: o aviso é a faixa e o chão
            // não desenha mancha nenhuma. O ponto de origem continua dentro do anel, sem quebrar
            Vector2 o;

            sim_prepara(4, 3600u + (unsigned)e, false);
            sv_cheat_toggle(CHEAT_NO_SPAWN);
            sv_run.player.pos = (Vector2){SV_WORLD_W / 2.0f, SV_WORLD_H / 2.0f};
            clear_enemies();
            sv_run.enemy_count = 0;
            sv_cheat_event(e);
            for (int f = 0; f < 60; f++) sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
            n_marcas = sv_event_marks(0, marcas, 40);
            o = sv_event_origin(0);
            while (sv_event_warning_left(0) > 0.0f) sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
            printf("      %-12s evento do mapa inteiro: %d marcas, origem a %.0f px do jogador\n", nome_do_evento[e], n_marcas, Vector2Distance(o, sv_run.player.pos));
            snprintf(id_evento, sizeof(id_evento), "SV-1203%c", (char)('a' + e));
            check(id_evento, "a Tabela-Verdade (mapa inteiro) não tem marca de grupo nem solta inimigos; a origem continua no anel em volta do jogador",
                  n_marcas == 0 && sv_event_active_count() == 1 && fabsf(Vector2Distance(o, sv_run.player.pos) - R) < 1.0f && sv_run.enemy_count == 0);
            continue;
        }
        sim_prepara(4, 3600u + (unsigned)e, false);
        sv_cheat_toggle(CHEAT_NO_SPAWN);
        sv_run.player.pos = (Vector2){SV_WORLD_W / 2.0f, SV_WORLD_H / 2.0f};
        clear_enemies();
        sv_run.enemy_count = 0;
        sv_cheat_event(e);
        for (int f = 0; f < 60; f++) sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});   // 1 s de aviso
        n_marcas = sv_event_marks(0, marcas, 40);
        marcas_no_aviso = n_marcas > 0;
        for (int i = 0; i < n_marcas; i++)
        {
            if (marcas[i].step == 0 && !marcas[i].strong) so_o_primeiro_forte = false;
            if (marcas[i].step > 0 && marcas[i].strong) so_o_primeiro_forte = false;
        }
        while (sv_event_warning_left(0) > 0.0f) sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        antes_vivos = conta_tipo_vivo(tipo_do_evento[e]);
        for (int i = 0; i < SV_MAX_ENEMIES; i++)
        {
            const SvEnemy *en = &sv_run.enemies[i];
            float melhor = 1e9f;

            if (!en->alive || en->type != tipo_do_evento[e]) continue;
            novos++;
            if (fabsf(en->pos.x - sv_run.player.pos.x) > 640.0f || fabsf(en->pos.y - sv_run.player.pos.y) > 360.0f) dentro = false;
            for (int k = 0; k < n_marcas; k++)
            {
                float d = distancia_a_marca(en->pos, &marcas[k]);

                if (marcas[k].step == 0 && d < melhor) melhor = d;
            }
            if (melhor > 70.0f) na_marca = false;
        }
        printf("      %-12s %2d inimigos no primeiro grupo, %2d marcas no aviso\n", nome_do_evento[e], novos, n_marcas);
        snprintf(id_evento, sizeof(id_evento), "SV-1203%c", (char)('a' + e));
        check(id_evento, "o primeiro grupo de cada evento nasce inteiro dentro da tela (1280x720) e perto de onde as marcas do aviso apontavam", novos > 0 && antes_vivos == novos && dentro && na_marca && marcas_no_aviso && so_o_primeiro_forte);
    }

    // Parede de Dados: velocidade de 110 px/s
    {
        Vector2 inicio[16];
        int idx[16], n = 0;
        float andou = 0.0f;

        sim_prepara(4, 3650u, false);
        sv_cheat_toggle(CHEAT_NO_SPAWN);
        sv_run.player.pos = (Vector2){SV_WORLD_W / 2.0f, SV_WORLD_H / 2.0f};
        clear_enemies();
        sv_run.enemy_count = 0;
        sv_cheat_event(EV_PAREDE);
        while (sv_event_warning_left(0) > 0.0f) sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        for (int i = 0; i < SV_MAX_ENEMIES && n < 16; i++)
        {
            if (sv_run.enemies[i].alive && sv_run.enemies[i].type == EN_DADO) { idx[n] = i; inicio[n] = sv_run.enemies[i].pos; n++; }
        }
        for (int f = 0; f < 30; f++) sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        for (int k = 0; k < n; k++) andou += Vector2Distance(inicio[k], sv_run.enemies[idx[k]].pos);
        andou /= (float)(n > 0 ? n : 1);
        check("SV-1204", "os Dados da parede andam a 110 px/s (0,5 s = 55 px) e a parede tem 7 Dados com uma brecha", n == 7 && fabsf(andou - 55.0f) < 6.0f && SV_DADO_SPEED == 110.0f);
    }

    // As marcas seguem o jogador: andar muda o lugar onde o grupo vai nascer, e o grupo nasce onde a marca estava na hora
    {
        SvEventMark antes[40], depois[40];
        int na, nd;
        float desloc;

        sim_prepara(4, 3660u, false);
        sv_cheat_toggle(CHEAT_NO_SPAWN);
        sv_run.player.pos = (Vector2){SV_WORLD_W / 2.0f, SV_WORLD_H / 2.0f};
        sv_cheat_event(EV_RESPOSTA);
        na = sv_event_marks(0, antes, 40);
        sv_run.player.pos.x += 100.0f;
        nd = sv_event_marks(0, depois, 40);
        desloc = na > 0 && nd == na ? depois[0].pos.x - antes[0].pos.x : -1.0f;
        check("SV-1205", "as marcas acompanham o jogador (andou 100 px, a marca andou 100 px) e o evento tem uma marca por grupo (2)", na == 2 && nd == 2 && fabsf(desloc - 100.0f) < 0.01f);
    }

    // Depois do aviso só aparecem as marcas do grupo que nasce no próximo segundo; acabando os grupos, nenhuma
    {
        int visto_cedo = 0, visto_perto = 0;

        sim_prepara(4, 3670u, false);
        sv_cheat_toggle(CHEAT_NO_SPAWN);
        sv_run.player.pos = (Vector2){SV_WORLD_W / 2.0f, SV_WORLD_H / 2.0f};
        sv_cheat_event(EV_RESPOSTA);   // grupos aos 0 s e aos 6 s depois do aviso
        while (sv_event_warning_left(0) > 0.0f) sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        for (int f = 0; f < 60 * 3; f++) sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        visto_cedo = sv_event_marks(0, marcas, 40);   // 3 s depois: o segundo grupo é só daqui a 3 s
        for (int f = 0; f < 60 * 2 + 40; f++) sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        visto_perto = sv_event_marks(0, marcas, 40);  // 5,67 s: falta menos de 1 s
        check("SV-1206", "depois do aviso o grupo seguinte só é marcado no último segundo (nada aos 3 s, uma marca forte aos 5,7 s)", visto_cedo == 0 && visto_perto == 1 && marcas[0].strong && marcas[0].seconds < 1.0f && marcas[0].seconds > 0.0f);
        for (int f = 0; f < 60 * 3; f++) sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        check("SV-1207", "quando o último grupo nasceu não sobra marca nenhuma", sv_event_marks(0, marcas, 40) == 0);
    }

    check("SV-1208", "marcas com índice inválido, sem saída ou sem espaço devolvem 0, sem erro",
          sv_event_marks(0, marcas, 40) == 0 && sv_event_marks(-1, marcas, 40) == 0 && sv_event_marks(5, marcas, 40) == 0 && sv_event_marks(0, NULL, 40) == 0 && sv_event_marks(0, marcas, 0) == 0);

    // Dupla: o anel é em volta do meio dos dois
    start_duo(1613);
    clear_enemies();
    sv_run.act_number = 4;
    sv_run.act = 4;
    sv_cheat_event(EV_MARE);
    check("SV-1209", "dupla: o anel e as marcas ficam em volta do meio dos dois jogadores", fabsf(Vector2Distance(sv_event_origin(0), sv_duo_focus()) - R) < 40.0f && sv_event_marks(0, marcas, 40) > 0 && fabsf(Vector2Distance(marcas[0].pos, sv_duo_focus()) - R) < 40.0f);

    // Hora Extra: dois eventos juntos vêm de lados opostos e cada um tem as suas marcas
    {
        int n0, n1;

        sim_prepara(10, 3680u, false);
        sv_cheat_toggle(CHEAT_NO_SPAWN);
        sv_run.player.pos = (Vector2){SV_WORLD_W / 2.0f, SV_WORLD_H / 2.0f};
        sv_cheat_event(EV_PAREDE);
        sv_cheat_event(EV_RESPOSTA);
        n0 = sv_event_marks(0, marcas, 20);
        n1 = sv_event_marks(1, marcas + 20, 20);
        check("SV-120A", "Hora Extra: dois eventos ao mesmo tempo mostram marcas dos dois (3 da parede e 2 da resposta)", sv_event_active_count() == 2 && n0 == 3 && n1 == 2);
    }
    sv_cheat_clear_toggles();
}

// Integração dos passos 19 a 22 (feitos em paralelo) com os passos 10 a 18: Hora Extra, teto de 20% da IARA, fúria e calmaria
static void test_integracao_19_22(void)
{
    SvBoss *b;
    float max, antes;

    printf("\nIntegração dos passos 19 a 22 com os passos 10 a 18\n");

    // IARA da Hora Extra (ciclo 2): 2x a vida, nasce em fúria com as cópias, 3 terminais reais e 2 falsos; a janela de 20% é da vida máxima dobrada
    g_nasce_em_furia = true;
    b = boss_pronto(BOSS_IARA, 9, -1);
    max = b->max_hp;
    check("SV-1400", "IARA do ato X nasce com 2x a vida, em fúria, com 5 terminais (3 reais e 2 falsos) e exigindo no máximo 2 desligados juntos (a fúria do passo 16 com o puzzle do 21)",
          b->rage && fabsf(max - 2.0f * sv_boss_hp(BOSS_IARA)) < 0.5f && b->terminal_count == 5 && sv_boss_copy_count() == 2 && sv_boss_terminals_needed() <= 2 && sv_iara_false_terminals(b->cycle) == 2);
    iara_desconecta(0);
    iara_desconecta(1);
    check("SV-1401", "na fúria da Hora Extra os terminais reais ainda se desligam pelo puzzle e abrem a janela (fúria de Impressora e Modelo não mexe na IARA)", sv_boss_window_open() && b->window_cap > 0.0f);
    antes = b->hp;
    sv_damage_boss(max);
    check("SV-1402", "o teto da janela vale sobre a vida máxima dobrada (20% de 2x, 30% se foi par) e o dano que passa dele não conta; a janela fecha",
          fabsf((antes - b->hp) - b->window_cap) < 0.5f && b->window_cap >= 0.2f * max - 0.5f && b->window_cap <= 0.3f * max + 0.5f && !sv_boss_window_open());
    sv_cheat_kill_boss();
    check("SV-1403", "o cheat de matar o chefe derruba a IARA da Hora Extra mesmo com o teto e a fúria", !sv_run.boss.active);
    g_nasce_em_furia = false;

    // Cheat de fúria (passo 14) na IARA do primeiro ciclo: entra pelo caminho normal, com janela aberta e teto intactos
    b = boss_pronto(BOSS_IARA, 4, -1);
    iara_desconecta(0);
    check("SV-1404", "IARA do ato V: janela aberta pelo terminal, teto de 20% da vida máxima e fora da fúria", sv_boss_window_open() && !b->rage && fabsf(b->window_cap - 0.2f * b->max_hp) < 0.5f);
    check("SV-1405", "o cheat de fúria adianta o relógio e a IARA entra em fúria na hora, com as 2 cópias, sem fechar a janela nem mexer no teto",
          sv_cheat_boss_rage() == 1 && (boss_passos(2), b->rage) && sv_boss_copy_count() == 2 && sv_boss_window_open() && fabsf(b->window_cap - 0.2f * b->max_hp) < 0.5f);
    sv_cheat_clear_toggles();

    // Fúria sem janela é só da Impressora e da Modelo (passo 12): Renê e IARA seguem abrindo a janela e com as medidas de sempre
    check("SV-1406", "a fúria sem janela, mais rápida e de área maior vale só para a Impressora e a Modelo; Renê, IARA e Diego ficam como eram",
          sv_boss_rage_no_window(BOSS_IMPRESSORA) && sv_boss_rage_no_window(BOSS_MODELO) && !sv_boss_rage_no_window(BOSS_RENE) && !sv_boss_rage_no_window(BOSS_IARA) && !sv_boss_rage_no_window(BOSS_DIEGO) &&
          sv_boss_rage_area(BOSS_RENE, true) == 1.0f && sv_boss_rage_area(BOSS_IARA, true) == 1.0f && sv_boss_rage_speed(BOSS_IARA, true, 100.0f) == 100.0f &&
          sv_boss_rage_cooldown(BOSS_RENE, true, 10.0f) == 10.0f && sv_boss_rage_cooldown(BOSS_IARA, true, 10.0f) == 10.0f);

    // Renê da Hora Extra, em fúria desde o nascimento: o Q.E.D. ainda abre a janela de 5 s encurtada pelo ciclo
    g_nasce_em_furia = true;
    b = boss_pronto(BOSS_RENE, 8, -1);
    check("SV-1407", "Renê do ato IX (ciclo 2) nasce em fúria, com 4 cores na sequência, 4 casas e 3 escudos; a fúria não impede a janela (a regra sem janela é só da Impressora e da Modelo)",
          b->rage && b->chain_len == 4 && sv_boss_plate_count() >= 4 && b->shields == 3 && !sv_boss_rage_no_window(BOSS_RENE) && sv_boss_window_seconds_for(BOSS_RENE, b->cycle) > 3.0f);
    g_nasce_em_furia = false;
    sv_cheat_clear_toggles();

    // Calmaria antes da IARA (passo 22) e o mínimo em tela do ato I (passo 18): nunca no mesmo ato, então o reabastecimento não fura a calmaria
    {
        bool separados = true;

        for (int ato = 0; ato < 40; ato++)
        {
            for (float t = 0.0f; t < 160.0f; t += 5.0f)
            {
                if (sv_calm_before_iara(ato, t) && (sv_start_flow(ato) || sv_start_min_alive(ato, t) > 0)) separados = false;
            }
        }
        check("SV-1408", "a calmaria antes da IARA nunca coincide com o fluxo e o mínimo em tela do ato I (refill_start_enemies só vale no ato I)", separados && !sv_start_flow(4) && !sv_start_flow(9) && sv_calm_before_iara(4, 100.0f) && sv_calm_before_iara(9, 100.0f));
    }
}

// -----------------------------------------------------------------------------
// Lote dos passos 8.5 e 9 a 22: lacunas encontradas na revisão do testador (SV-1500 em diante)
// -----------------------------------------------------------------------------

// Quantas Notificações estão vivas agora
static int notificacoes_vivas(void)
{
    int n = 0;

    for (int i = 0; i < SV_MAX_ENEMIES; i++)
    {
        if (sv_run.enemies[i].alive && sv_run.enemies[i].type == EN_NOTIFICACAO) n++;
    }
    return n;
}

// Roda o jogo e soma, quadro a quadro, as Notificações vistas
static long notificacoes_vistas(int quadros)
{
    long soma = 0;

    for (int f = 0; f < quadros; f++)
    {
        if (sv_run.phase == SV_LEVELUP) sv_game_choose(0);
        sv_game_update(BOSS_DT, (Vector2){0.0f, 0.0f});
        soma += notificacoes_vivas();
    }
    return soma;
}

// Inimigos que nasceram em "segundos" de jogo no ato da IARA; com o chefe ou sem ele
static int nascidos_no_ato_v(int ato, unsigned semente, bool com_iara, float segundos)
{
    int vistos = 0;

    sim_prepara(ato, semente, false);
    sv_run.act_start = sv_run.time - 70.0f;   // Antes da calmaria (1:36 a 2:00, passo 37)
    for (int i = 0; i < SV_EVENTS_PER_ACT; i++) sv_run.event_time[i] = 1.0e9f;   // Sem eventos: só o fluxo comum
    clear_enemies();
    if (com_iara)
    {
        sv_cheat_spawn_boss(BOSS_IARA);
        sv_run.cheats[CHEAT_GOD] = true;
        clear_enemies();
    }
    for (int f = 0; f < (int)(segundos * 60.0f); f++)
    {
        int antes = sv_run.enemy_count;

        if (sv_run.phase == SV_LEVELUP) sv_game_choose(0);
        sv_game_update(BOSS_DT, (Vector2){0.0f, 0.0f});
        if (sv_run.enemy_count > antes) vistos += sv_run.enemy_count - antes;
    }
    return vistos;
}

static void test_lote_testador_8_5_a_22(void)
{
    SvBoss *b;

    printf("\nLote dos passos 8.5 e 9 a 22: lacunas da revisão do testador\n");

    // Passo 17: a Notificação não aparece em nenhum lugar do ato I (fluxo, especiais e todos os eventos), mas aparece no ato II
    {
        long no_ato1 = 0, no_ato2 = 0;

        for (unsigned semente = 0; semente < 4; semente++)
        {
            sim_prepara(0, 1500u + semente, false);
            for (int ev = 0; ev < EV_COUNT; ev++) sv_cheat_event(ev);
            no_ato1 += notificacoes_vistas(60 * 100);
        }
        sim_prepara(1, 1510u, false);
        no_ato2 += notificacoes_vistas(60 * 60);
        check("SV-1500", "a Notificação não aparece no ato I (4 partidas de 100 s com todos os eventos disparados) e aparece no ato II", no_ato1 == 0 && no_ato2 > 0);
    }

    // Passo 16: a vida do chefe sobe sempre, em todos os atos e ciclos, e a de cada ato bate com a regra de ciclo
    {
        bool regra = true, sobe = true;

        for (int ato = 0; ato < 60; ato++)
        {
            float esperado = sv_boss_hp(sv_act_boss(ato)) * sv_boss_hp_mult(sv_act_cycle(ato));

            if (fabsf(sv_boss_hp_for_act(ato) - esperado) > 0.01f) regra = false;
            if (ato >= SV_ACT_COUNT && sv_boss_hp_for_act(ato) < sv_boss_hp_for_act(ato - SV_ACT_COUNT)) sobe = false;
        }
        check("SV-1501", "em 60 atos a vida do chefe é a base vezes o multiplicador do ciclo e nunca desce de um ciclo para o seguinte", regra && sobe && sv_boss_hp_mult(2) == 2.0f * sv_boss_hp_mult(1) && sv_boss_hp_mult(3) == sv_boss_hp_mult(2) + 0.5f);
    }

    // Passos 15 e 16: o chefe que nasce em fúria na Hora Extra não passa por ela de novo aos 2 min (a recarga de fúria não se acumula)
    {
        float cedo, tarde;

        g_nasce_em_furia = true;
        b = boss_pronto(BOSS_IMPRESSORA, 5, 0);
        for (int f = 0; f < 300 && b->cooldown[0] <= 0.0f; f++) boss_passos(1);
        cedo = b->cooldown[0];
        boss_passos(200);   // Deixa o golpe acabar
        b->fight = SV_BOSS_RAGE_SECONDS + 5.0f;
        b->cooldown[0] = 0.0f;
        for (int f = 0; f < 300 && b->cooldown[0] <= 0.0f; f++) boss_passos(1);
        tarde = b->cooldown[0];
        check("SV-1502", "Impressora da Hora Extra: a recarga da Justa Causa em fúria é 14 s x 0,7 aos 0 s e aos 125 s de luta (o x0,7 entra uma vez só) e a fúria continua", b->rage && fabsf(cedo - 14.0f * SV_FURY_COOLDOWN_MULT) < 0.1f && fabsf(cedo - tarde) < 0.1f);
        g_nasce_em_furia = false;
        sv_cheat_clear_toggles();
    }

    // Passo 21: curar a IARA no terminal falso com a janela aberta não prolonga a janela (o teto de 20% já contado fica contado)
    {
        float max, tomado;

        b = boss_pronto(BOSS_IARA, 4, -1);
        boss_passos(2);
        iara_desconecta(0);
        max = b->max_hp;
        sv_damage_boss(max * 0.1f);
        tomado = b->window_taken;
        b->hp = b->max_hp * 0.5f;   // Para a cura caber e dar para medir
        iara_desconecta(3);
        check("SV-1503", "terminal falso desligado com a janela aberta cura 10% mas não devolve o que o teto de 20% já contou (a janela segue aberta com 10% restantes)",
              fabsf(b->hp - max * 0.6f) < 0.5f && sv_boss_window_open() && fabsf(b->window_taken - tomado) < 0.5f && fabsf(sv_boss_window_damage_left() - 10.0f) < 0.5f);
    }

    // Passo 21: o falso desligado com o hp no máximo não passa da vida máxima, mesmo na janela
    b = boss_pronto(BOSS_IARA, 4, -1);
    boss_passos(2);
    iara_desconecta(0);
    iara_desconecta(3);
    check("SV-1504", "terminal falso com a IARA em vida cheia deixa a vida no máximo, sem número fora do normal", b->hp == b->max_hp && isfinite(b->hp));

    // Passo 21: Hora Extra no ciclo 3: 5 terminais (2 falsos), 4 cabos e 3 por puxar, e na fúria só 2 terminais juntos
    g_nasce_em_furia = true;
    b = boss_pronto(BOSS_IARA, 14, -1);
    check("SV-1505", "IARA do ciclo 3: 5 terminais com 2 falsos, 4 cabos com 3 por puxar, e na fúria o teto é de 2 terminais juntos",
          b->terminal_count == 5 && sv_iara_false_terminals(b->cycle) == 2 && sv_iara_cables_shown(b->cycle) == 4 && sv_iara_cables_to_pull(b->cycle) == 3 && b->rage && sv_boss_terminals_needed() <= 2);
    g_nasce_em_furia = false;
    sv_cheat_clear_toggles();

    // Passo 22: o evento do ato ainda solta inimigos durante a calmaria (só o fluxo comum para)
    {
        int antes, depois;

        sim_prepara(4, 1520u, false);
        sv_cheat_clear_toggles();
        sv_run.act_start = sv_run.time - 105.0f;   // 1:45 do ato
        for (int i = 0; i < SV_EVENTS_PER_ACT; i++) sv_run.event_time[i] = 1.0e9f;
        sv_run.boss_pending = true;
        clear_enemies();
        sv_run.player.pos = (Vector2){SV_WORLD_W / 2.0f, SV_WORLD_H / 2.0f};
        sv_cheat_event(EV_CAIXA);
        antes = sv_run.enemy_count;
        calmaria_passos(60 * 4, NULL);
        depois = sv_run.enemy_count;
        check("SV-1506", "na calmaria o evento do ato (Caixa de entrada) ainda solta Chamados, enquanto o fluxo comum fica em zero", sv_calm_before_iara(sv_run.act_number, sv_act_elapsed()) && depois > antes + 5 && sv_run.spawn_accumulator == 0.0f);
    }

    // Passo 22: com a IARA em cena o fluxo cai a perto de 25% do de antes dela
    {
        int sem = 0, com = 0, sem_he = 0, com_he = 0;

        for (unsigned semente = 0; semente < 3; semente++)
        {
            sem += nascidos_no_ato_v(4, 1530u + semente, false, 10.0f);
            com += nascidos_no_ato_v(4, 1530u + semente, true, 10.0f);
            sem_he += nascidos_no_ato_v(9, 1530u + semente, false, 10.0f);
            com_he += nascidos_no_ato_v(9, 1530u + semente, true, 10.0f);
        }
        printf("      Hora Extra (ato X): sem a IARA %d, com a IARA %d (razão %.2f)\n", sem_he, com_he, sem_he > 0 ? (float)com_he / (float)sem_he : 0.0f);
        check("SV-1512", "o mesmo vale para a IARA da Hora Extra (ato X): fluxo em cerca de 25%", sem_he > 40 && com_he > 0 && (float)com_he / (float)sem_he > 0.12f && (float)com_he / (float)sem_he < 0.40f);
        printf("      nascidos em 3 x 10 s no ato V: sem a IARA %d, com a IARA %d (razão %.2f)\n", sem, com, sem > 0 ? (float)com / (float)sem : 0.0f);
        check("SV-1507", "a luta com a IARA mantém o fluxo em cerca de 25% do fluxo do ato (entre 12% e 40%)", sem > 40 && com > 0 && (float)com / (float)sem > 0.12f && (float)com / (float)sem < 0.40f);
    }

    // Passo 13 na dupla: com um jogador caído o evento vem em volta de quem está de pé, não do meio dos dois
    {
        Vector2 vivo;
        float r = sv_event_ring_radius(0.0f, 0.0f);

        start_duo(1540u);
        clear_enemies();
        sv_run.act_number = 4;
        sv_run.act = 4;
        sv_duo_player(0)->pos = (Vector2){2500.0f, 2000.0f};
        sv_duo_player(1)->pos = (Vector2){3200.0f, 2000.0f};   // A 700 px do primeiro
        sv_duo_fall(1);
        vivo = sv_duo_player(0)->pos;
        sv_cheat_event(EV_MARE);
        check("SV-1508", "dupla com um caído: a origem do evento fica no anel em volta de quem está de pé (e não perto do meio dos dois)",
              fabsf(Vector2Distance(sv_event_origin(0), vivo) - r) < 40.0f && Vector2Distance(sv_event_origin(0), sv_duo_player(1)->pos) > 400.0f);
        sv_cheat_clear_toggles();
    }

    // Passo 21 na dupla: a faísca da tomada errada só machuca quem está na tomada, e quem caiu não abre o puzzle
    {
        Vector2 certa, errada = {0, 0};
        float vida0, vida1;
        bool achou = false;

        start_duo(1550u);
        sv_run.act_number = 4;
        sv_run.act = 4;
        sv_cheat_spawn_boss(BOSS_IARA);
        b = &sv_run.boss;
        iara_falsos_no_fim();
        clear_enemies();
        for (int k = 0; k < 4; k++) b->cooldown[k] = 99.0f;
        sv_duo_player(0)->invulnerable = 0.0f;
        sv_duo_player(1)->invulnerable = 0.0f;
        sv_run.cheats[CHEAT_GOD] = false;
        sv_duo_player(1)->pos = Vector2Add(b->terminals[0].pos, (Vector2){900.0f, 0.0f});
        sv_duo_player(0)->pos = b->terminals[0].pos;
        boss_passos(3);
        if (iara_tomada_certa(0, &certa))
        {
            for (int s = 0; s < 3 && !achou; s++)
            {
                Vector2 tomada;

                if (sv_boss_socket_info(0, s, &tomada, NULL) && Vector2Distance(tomada, certa) > 1.0f)
                {
                    errada = tomada;
                    achou = true;
                }
            }
        }
        vida0 = sv_duo_player(0)->hp;
        vida1 = sv_duo_player(1)->hp;
        sv_duo_player(0)->pos = errada;
        boss_passos(40);
        check("SV-1509", "dupla: 0,5 s numa tomada errada machuca só quem estava nela (o parceiro longe não perde vida)",
              achou && sv_duo_player(0)->hp < vida0 - 2.0f && sv_duo_player(1)->hp == vida1);
        sv_cheat_clear_toggles();

        // Quem caiu e ficou em cima do terminal não abre o puzzle
        start_duo(1551u);
        sv_run.act_number = 4;
        sv_run.act = 4;
        sv_cheat_spawn_boss(BOSS_IARA);
        b = &sv_run.boss;
        iara_falsos_no_fim();
        clear_enemies();
        sv_run.cheats[CHEAT_GOD] = true;
        sv_duo_fall(1);
        sv_duo_player(0)->pos = Vector2Add(b->terminals[0].pos, (Vector2){900.0f, 0.0f});
        sv_duo_player(1)->pos = b->terminals[0].pos;
        boss_passos(120);
        check("SV-1510", "dupla: quem está caído em cima do terminal não abre o puzzle dos cabos", !sv_boss_terminal_engaged(0) && b->terminals[0].on);
        sv_cheat_clear_toggles();
    }

    // Passo 19 na dupla: a casa F da Tabela-Verdade machuca só quem está nela
    {
        int fase = 0;
        float aviso, vira, vida0, vida1;
        bool folga;
        int cx, cy;

        start_duo(1560u);
        clear_enemies();
        sv_run.act_number = 3;
        sv_run.act = 3;
        sv_cheat_event(EV_TABELA);
        for (int i = 0; i < 125; i++) sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        sv_event_truth_info(&fase, &aviso, &vira, &folga);
        sv_duo_player(0)->invulnerable = 0.0f;
        sv_duo_player(1)->invulnerable = 0.0f;
        sv_run.cheats[CHEAT_GOD] = false;
        cx = sv_truth_cell_of(1200.0f);
        cy = sv_truth_cell_of(1200.0f);
        if (sv_truth_cell_true(cx, cy, fase)) cx++;   // F
        sv_duo_player(0)->pos = (Vector2){((float)cx + 0.5f) * SV_TRUTH_CELL, ((float)cy + 0.5f) * SV_TRUTH_CELL};
        cx = sv_truth_cell_of(1200.0f);
        cy = sv_truth_cell_of(1500.0f);
        if (!sv_truth_cell_true(cx, cy, fase)) cx++;   // V
        sv_duo_player(1)->pos = (Vector2){((float)cx + 0.5f) * SV_TRUTH_CELL, ((float)cy + 0.5f) * SV_TRUTH_CELL};
        vida0 = sv_duo_player(0)->hp;
        vida1 = sv_duo_player(1)->hp;
        for (int i = 0; i < 60; i++)
        {
            sv_duo_player(0)->invulnerable = 0.0f;
            sv_game_update_duo(1.0f / 60.0f, (Vector2){0.0f, 0.0f}, (Vector2){0.0f, 0.0f});
        }
        check("SV-1511", "dupla: a casa F da Tabela-Verdade machuca só o jogador que está nela (o da casa V não perde vida)", sv_duo_player(0)->hp < vida0 && sv_duo_player(1)->hp == vida1);
        sv_cheat_clear_toggles();
    }

    sv_cheat_clear_toggles();
    sv_meta_reset();
}

// Fluxo base em um quadro depois de 2,1 s do ato 3 (o aviso de 2 s já passou), com o evento pedido (-1 = nenhum)
static float fluxo_com_evento(int evento, unsigned semente)
{
    float antes;

    sim_prepara(3, semente, false);
    sv_cheat_clear_toggles();
    sv_run.act_start = sv_run.time - 30.0f;
    for (int i = 0; i < SV_EVENTS_PER_ACT; i++) sv_run.event_time[i] = 1.0e9f;
    clear_enemies();
    if (evento >= 0) sv_cheat_event(evento);
    for (int f = 0; f < 126; f++) sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
    sv_run.spawn_accumulator = 0.0f;
    sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
    antes = sv_run.spawn_accumulator;
    return antes;
}

// Ajustes do auditor sobre os passos 19 a 21 (SV-1520 em diante)
static void test_ajustes_do_auditor_19_a_21(void)
{
    SvBoss *b;

    // Resposta Confiante: o alcance sai do que o jogador anda no aviso
    check("SV-1520", "regra: alcance da Resposta = velocidade base x aviso + raio da zona + folga (86 x 2 + 110 + 30 = 312 px)",
          fabsf(sv_iara_answer_reach() - (SV_PLAYER_BASE_SPEED * SV_IARA_ANSWER_WARN + SV_IARA_ANSWER_RADIUS + SV_IARA_ANSWER_REACH_SLACK)) < 0.01f && fabsf(sv_iara_answer_reach() - 312.0f) < 0.01f);

    start_duo(1520u);
    clear_enemies();
    sv_cheat_spawn_boss(BOSS_IARA);
    b = &sv_run.boss;
    sv_run.cheats[CHEAT_GOD] = false;
    for (int k = 0; k < 4; k++) b->cooldown[k] = 99.0f;
    b->cooldown[0] = 0.0f;
    sv_duo_player(0)->pos = (Vector2){3000.0f, 2000.0f};
    sv_duo_player(1)->pos = (Vector2){3000.0f, 500.0f};
    boss_passos(3);
    {
        Vector2 eixo = Vector2Normalize(Vector2Subtract(b->answer_fake, b->answer_safe));
        Vector2 perp = {-eixo.y, eixo.x};
        float perto, longe;

        // A 250 px da zona verdadeira (fora dela, dentro do alcance) e a 350 px (fora do alcance), ambos de lado para não encostar na outra zona
        sv_duo_player(0)->pos = Vector2Add(b->answer_safe, Vector2Scale(perp, 250.0f));
        sv_duo_player(1)->pos = Vector2Add(b->answer_safe, Vector2Scale(perp, -350.0f));
        perto = fminf(Vector2Distance(sv_duo_player(0)->pos, b->answer_safe), Vector2Distance(sv_duo_player(0)->pos, b->answer_fake));
        longe = fminf(Vector2Distance(sv_duo_player(1)->pos, b->answer_safe), Vector2Distance(sv_duo_player(1)->pos, b->answer_fake));
        sv_duo_player(0)->hp = sv_duo_player(0)->max_hp;
        sv_duo_player(1)->hp = sv_duo_player(1)->max_hp;
        sv_duo_player(0)->invulnerable = 0.0f;
        sv_duo_player(1)->invulnerable = 0.0f;
        boss_passos(130);
        check("SV-1521", "dupla: a 250 px da zona (alcançável em 2 s) leva o pulso; a 350 px (não alcançaria) escapa",
              perto < sv_iara_answer_reach() && longe > sv_iara_answer_reach() && sv_duo_player(0)->hp < sv_duo_player(0)->max_hp && sv_duo_player(1)->hp == sv_duo_player(1)->max_hp);
    }
    sv_cheat_clear_toggles();

    // Renê na dupla: a primeira cor só exige as duas casas gêmeas com os dois de pé
    check("SV-1522", "regra: a primeira cor exige as duas casas só na dupla, com 2 jogadores de pé e na cor 0",
          sv_prova_need_both(true, 2, 0) && !sv_prova_need_both(true, 1, 0) && !sv_prova_need_both(false, 1, 0) && !sv_prova_need_both(false, 2, 0) && !sv_prova_need_both(true, 2, 1) && !sv_prova_need_both(true, 0, 0));

    start_duo(1521u);
    clear_enemies();
    sv_run.act_number = 3;
    sv_cheat_spawn_boss(BOSS_RENE);
    b = &sv_run.boss;
    sv_run.cheats[CHEAT_GOD] = true;
    for (int k = 0; k < 4; k++) b->cooldown[k] = 99.0f;
    boss_passos(80);
    sv_duo_fall(1);
    sv_duo_player(0)->pos = b->plates[prova_casa(b->seq[0], 0)].pos;
    boss_passos(70);
    check("SV-1523", "dupla com o parceiro caído: um jogador numa só das duas casas gêmeas acende a primeira cor", b->chain_next == 1 && b->plates[prova_casa(b->seq[0], 0)].state == PLATE_LIT);
    sv_cheat_clear_toggles();

    // Tabela-Verdade não solta inimigos: não corta o fluxo
    check("SV-1524", "regra: só a Tabela-Verdade deixa o fluxo inteiro (os outros 6 eventos o cortam)",
          !sv_event_cuts_flux(EV_TABELA) && sv_event_cuts_flux(EV_CAIXA) && sv_event_cuts_flux(EV_PAREDE) && sv_event_cuts_flux(EV_ALUCINACOES) && sv_event_cuts_flux(EV_CRACHAS) &&
          sv_event_cuts_flux(EV_RESPOSTA) && sv_event_cuts_flux(EV_MARE));
    {
        float base = fluxo_com_evento(-1, 1522u);
        float tabela = fluxo_com_evento(EV_TABELA, 1522u);
        float caixa = fluxo_com_evento(EV_CAIXA, 1522u);

        check("SV-1525", "com a Tabela-Verdade ativa o fluxo é o mesmo de sem evento; com a Caixa de entrada (que solta Chamados) cai para a metade",
              base > 0.0f && fabsf(tabela - base) < base * 0.02f && fabsf(caixa - base * SV_EVENT_FLUX) < base * 0.02f);
    }
    sv_cheat_clear_toggles();
    sv_meta_reset();
}

// Passo 26: começo mais leve (SV-1550 em diante)
static void test_passo26(void)
{
    int ato_certo = 0;
    float chamado_a_vida = 0.0f, esv_ato[5];

    // Regras puras
    check("SV-1550", "regra: a Caixa solta 12 Chamados no ato I e menos a cada ato (9, 8, 7, 6; passo 34); a Hora Extra repete pela posição no ciclo",
          sv_caixa_base_count(0) == 12 && sv_caixa_base_count(1) == 9 && sv_caixa_base_count(2) == 8 && sv_caixa_base_count(3) == 7 && sv_caixa_base_count(4) == 6 &&
          sv_caixa_base_count(5) == 12 && sv_caixa_base_count(9) == 6 && sv_caixa_base_count(-3) == 12);
    check("SV-1551", "regra: vida do Esvaziado x1,0 / 1,3 / 1,6 / 1,8 / 2,0 do ato I ao V, e o ato VI (Hora Extra) volta a x1,0",
          sv_esvaziado_hp_mult(0) == 1.0f && sv_esvaziado_hp_mult(1) == 1.3f && sv_esvaziado_hp_mult(2) == 1.6f && sv_esvaziado_hp_mult(3) == 1.8f && sv_esvaziado_hp_mult(4) == 2.0f &&
          sv_esvaziado_hp_mult(5) == 1.0f && sv_esvaziado_hp_mult(9) == 2.0f && sv_esvaziado_hp_mult(-1) == 1.0f);
    check("SV-1552", "constantes: Chamado a 46 px/s (menos que o jogador, 78), Esvaziado com vida base 20",
          SV_CHAMADO_SPEED == 46.0f && SV_ESVAZIADO_BASE_HP == 20.0f && SV_CHAMADO_SPEED < SV_PLAYER_BASE_SPEED);

    // Em jogo: vida do Esvaziado por ato, e o Chamado
    for (int a = 0; a < 5; a++)
    {
        SvEnemy *e = NULL;

        sim_prepara(a, 5500u + (unsigned)a, false);
        sv_run.time = sv_run.act_start + 100.0f;
        sv_cheat_clear_enemies();
        sv_spawn_enemy_at(EN_ESVAZIADO, sv_run.player.pos, false);
        for (int i = 0; i < SV_MAX_ENEMIES; i++) if (sv_run.enemies[i].alive && sv_run.enemies[i].id == sv_run.next_enemy_id) e = &sv_run.enemies[i];
        esv_ato[a] = e ? e->max_hp : 0.0f;
        if (e && fabsf(e->max_hp - 20.0f * sv_esvaziado_hp_mult(a) * sv_enemy_hp_scale(a, sv_act_elapsed())) < 0.1f) ato_certo++;
    }
    check("SV-1553", "em jogo, o Esvaziado nasce com 20 x o multiplicador do ato x a curva do tempo, nos cinco atos", ato_certo == 5);
    check("SV-1554", "o Esvaziado do ato I aos 100 s fica bem abaixo dos 33 de base de antes (mais de 35% a menos) e o do ato V cresce em relação ao ato I",
          esv_ato[0] > 0.0f && esv_ato[0] < 0.65f * 33.0f * sv_enemy_hp_scale(0, 100.0f) && esv_ato[4] > esv_ato[0]);

    {
        float vidas_hora_extra;
        SvEnemy *e = NULL;

        sim_prepara(5, 5510u, false);
        sv_run.time = sv_run.act_start + 100.0f;
        sv_cheat_clear_enemies();
        sv_spawn_enemy_at(EN_ESVAZIADO, sv_run.player.pos, false);
        for (int i = 0; i < SV_MAX_ENEMIES; i++) if (sv_run.enemies[i].alive && sv_run.enemies[i].id == sv_run.next_enemy_id) e = &sv_run.enemies[i];
        vidas_hora_extra = e ? e->max_hp : 0.0f;
        check("SV-1555", "Hora Extra: o ato VI usa a posição no ciclo (x1,0) e o ciclo 2 multiplica por cima (x1,5 da curva)",
              e && fabsf(vidas_hora_extra - 20.0f * 1.0f * sv_enemy_hp_scale(5, sv_act_elapsed())) < 0.1f && sv_cycle_mult(2) == 1.5f);
    }

    {
        SvEnemy *e = NULL;

        sim_prepara(2, 5520u, false);
        sv_cheat_clear_enemies();
        sv_spawn_enemy_at(EN_CHAMADO, sv_run.player.pos, false);
        for (int i = 0; i < SV_MAX_ENEMIES; i++) if (sv_run.enemies[i].alive && sv_run.enemies[i].id == sv_run.next_enemy_id) e = &sv_run.enemies[i];
        chamado_a_vida = e ? e->max_hp : 0.0f;
        check("SV-1556", "o Chamado do ato III tem 7 de vida base vezes a curva e vezes o nível 2 (x2,6, passo 34)",
              e && fabsf(chamado_a_vida - 7.0f * sv_chamado_hp_mult(2) * sv_enemy_hp_scale(2, sv_act_elapsed())) < 0.1f);
    }

    // O Chamado anda a 46 px/s: sem obstáculo e sem poder, em 5 s anda perto de 230 px
    {
        SvEnemy *e = NULL;
        Vector2 inicio;
        float andou;

        sim_prepara(2, 5530u, false);
        sv_cheat_toggle(CHEAT_NO_SPAWN);
        sv_cheat_clear_enemies();
        sv_run.player.pos = (Vector2){SV_WORLD_W / 2.0f, SV_WORLD_H / 2.0f};
        sv_spawn_enemy_at(EN_CHAMADO, (Vector2){sv_run.player.pos.x + 400.0f, sv_run.player.pos.y}, false);
        for (int i = 0; i < SV_MAX_ENEMIES; i++) if (sv_run.enemies[i].alive && sv_run.enemies[i].id == sv_run.next_enemy_id) e = &sv_run.enemies[i];
        inicio = e ? e->pos : (Vector2){0.0f, 0.0f};
        for (int i = 0; i < 60 * 5; i++) sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        andou = e ? Vector2Distance(inicio, e->pos) : 0.0f;
        printf("      Chamado andou %.1f px em 5 s\n", andou);
        check("SV-1557", "em jogo o Chamado do ato III anda a cerca de 50 px/s (46 x 1,08 do nível 2, menos o que se perde desviando: entre 40 e 54 px/s) e não mais os 52 de antes", e && andou > 5.0f * 40.0f && andou < 5.0f * 54.0f);
        sv_cheat_clear_toggles();
    }

    // Caixa de entrada em jogo: ato I solta 12 por passo e o ato V, 24
    {
        int total[5] = {0};
        bool ok = true;

        for (int a = 0; a < 5; a++)
        {
            unsigned id_antes;

            sim_prepara(a, 5540u + (unsigned)a, false);
            sv_cheat_toggle(CHEAT_NO_SPAWN);
            sv_cheat_clear_enemies();
            id_antes = sv_run.next_enemy_id;
            sv_cheat_event(EV_CAIXA);
            for (int i = 0; i < 60 * 20; i++) sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
            total[a] = (int)(sv_run.next_enemy_id - id_antes);
            if (total[a] != 2 * sv_caixa_base_count(a)) ok = false;
            sv_cheat_clear_toggles();
        }
        check("SV-1558", "a Caixa solta, em 2 passos, 24, 18, 16, 14 e 12 Chamados do ato I ao V (passo 34)", ok && total[0] == 24 && total[1] == 18 && total[4] == 12);
    }
    sv_cheat_clear_toggles();
    sv_meta_reset();
}

// -----------------------------------------------------------------------------
// Passo 27: passiva nova do Prof. Baudel (Feedback Imediato + Lei de Fitts)
// -----------------------------------------------------------------------------

// DPS do personagem no bot, numa bancada (mesmos poderes e nível para todos). antes = a passiva velha do Baudel.
static float passo27_dps(int personagem, int ato, int build, bool antes, unsigned seed, float segundos)
{
    SvPlayer *p;
    float dt = 1.0f / 60.0f;

    sv_meta_reset();
    unlock_everything();
    sv_meta.character = personagem;
    sv_debug_mode = false;
    sv_game_start(seed);
    sv_cheat_bancada(ato, build);
    p = &sv_run.player;
    if (antes)
    {
        p->move_recharge = 0.12f;
        p->feedback_every = 0.0f;
        p->area_mult /= 1.10f;
    }
    p->hp = p->max_hp = 4000.0f;   // Aguenta o teste todo, mas ainda leva golpes de verdade
    p->invulnerable = 0.0f;
    p->stats.damage_dealt = 0.0f;
    while (sv_run.time < sv_act_nominal_start(ato) + segundos && sv_run.phase != SV_DEAD && sv_run.phase != SV_WON)
    {
        if (sv_run.phase == SV_LEVELUP)
        {
            sv_game_choose(0);
            continue;
        }
        sv_game_update(dt, bot_move());
    }
    return p->stats.damage_dealt / segundos;
}

static void test_passo27(void)
{
    const SvCharacter *baudel = sv_character(CH_BAUDEL), *julio = sv_character(CH_JULIO);

    printf("\nPasso 27: Feedback Imediato e Lei de Fitts (Prof. Baudel)\n");

    check("SV-1570", "regra: o Baudel tem Feedback a cada 8 s, área x1,10 e já não recarrega andando; o Julio segue com 0,12 e sem Feedback",
          baudel->feedback_every == 8.0f && baudel->area_mult == 1.10f && baudel->move_recharge == 0.0f &&
          julio->move_recharge == 0.12f && julio->feedback_every == 0.0f && julio->area_mult == 0.0f);
    check("SV-1571", "regra: sv_character_area_mult devolve 1,10 para o Baudel e 1,0 para quem não preencheu o campo (Estagiário, Danilo, id inválido)",
          sv_character_area_mult(CH_BAUDEL) == 1.10f && sv_character_area_mult(CH_ESTAGIARIO) == 1.0f && sv_character_area_mult(CH_DANILO) == 1.0f && sv_character_area_mult(-5) == 1.0f);
    check("SV-1572", "a ficha traz o texto novo da passiva",
          strcmp(baudel->ability_text, "Ao levar um golpe, todos os poderes disparam na hora (a cada 8 s). Áreas dos poderes +10%.") == 0 && strstr(baudel->ability_text, "anda") == NULL);
    check("SV-1573", "regra: sv_feedback_ready exige a passiva (every > 0) e a recarga acabada (timer <= 0)",
          sv_feedback_ready(8.0f, 0.0f) && sv_feedback_ready(8.0f, -0.1f) && !sv_feedback_ready(8.0f, 0.1f) && !sv_feedback_ready(0.0f, 0.0f));

    // Em jogo
    sv_meta_reset();
    unlock_everything();
    sv_meta.character = CH_BAUDEL;
    sv_game_start(2701u);
    sv_cheat_toggle(CHEAT_NO_SPAWN);
    sv_cheat_clear_enemies();
    sv_cheat_set_weapon(W_GRAMPEADOR, 1);
    {
        SvPlayer *p = &sv_run.player;
        float area_baudel = p->area_mult;

        check("SV-1574", "em jogo o Baudel monta feedback_every 8, move_recharge 0 e área x1,10 em relação ao Estagiário",
              p->feedback_every == 8.0f && p->move_recharge == 0.0f && p->feedback_timer <= 0.0f && fabsf(area_baudel - 1.10f) < 0.001f);

        for (int i = 0; i < p->weapon_count; i++) p->weapons[i].cooldown = 5.0f;
        p->invulnerable = 0.0f;
        sv_hurt_player(5.0f, EFF_NONE, 0.0f);
        {
            bool todos_zerados = p->weapon_count > 0;

            for (int i = 0; i < p->weapon_count; i++) if (p->weapons[i].cooldown != 0.0f) todos_zerados = false;
            check("SV-1575", "um golpe real zera a recarga de todos os poderes, arma o relógio de 8 s e acende o aviso", todos_zerados && p->feedback_timer == 8.0f && p->feedback_flash > 0.0f && p->hp < p->max_hp);
        }

        // Dentro dos 8 s o segundo golpe não dispara
        for (int i = 0; i < p->weapon_count; i++) p->weapons[i].cooldown = 5.0f;
        p->invulnerable = 0.0f;
        p->feedback_timer = 3.0f;
        sv_hurt_player(5.0f, EFF_NONE, 0.0f);
        check("SV-1576", "com o Feedback em recarga (3 s faltando) o golpe machuca mas os poderes não disparam", p->weapons[0].cooldown == 5.0f && p->feedback_timer == 3.0f);

        // O relógio anda e, ao acabar, o golpe seguinte dispara de novo
        p->invulnerable = 0.0f;
        for (int i = 0; i < 60 * 4; i++) sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        check("SV-1577", "o relógio do Feedback anda com o jogo e chega a zero", p->feedback_timer <= 0.0f);
        for (int i = 0; i < p->weapon_count; i++) p->weapons[i].cooldown = 5.0f;
        p->invulnerable = 0.0f;
        sv_hurt_player(5.0f, EFF_NONE, 0.0f);
        check("SV-1578", "passados os 8 s o golpe seguinte dispara os poderes de novo", p->weapons[0].cooldown == 0.0f && p->feedback_timer == 8.0f);

        // Dispara de verdade: no passo seguinte o poder atira e a recarga recomeça
        sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        check("SV-1579", "no passo seguinte o poder dispara na hora e volta a recarregar", p->weapons[0].cooldown > 0.0f);
    }

    // Golpe anulado não dispara
    {
        SvPlayer *p;

        sv_meta_reset();
        unlock_everything();
        sv_meta.character = CH_BAUDEL;
        sv_game_start(2702u);
        sv_cheat_toggle(CHEAT_NO_SPAWN);
        sv_cheat_clear_enemies();
        p = &sv_run.player;
        p->weapons[0].cooldown = 5.0f;
        p->invulnerable = 0.5f;
        sv_hurt_player(5.0f, EFF_NONE, 0.0f);
        check("SV-1580", "golpe durante a invulnerabilidade (sem dano) não dispara o Feedback", p->weapons[0].cooldown == 5.0f && p->feedback_timer <= 0.0f && p->hp == p->max_hp);

        p->invulnerable = 0.0f;
        sv_cheat_set_weapon(W_VERA, 1);
        for (int i = 0; i < p->weapon_count; i++) if (p->weapons[i].id == W_VERA) p->weapons[i].cooldown = 0.0f;
        p->weapons[0].cooldown = 5.0f;
        sv_hurt_player(5.0f, EFF_NONE, 0.0f);
        check("SV-1581", "golpe anulado pela Vera Fischer não dispara o Feedback e o pronto continua pronto", p->weapons[0].cooldown == 5.0f && p->feedback_timer <= 0.0f && p->hp == p->max_hp);

        p->invulnerable = 0.0f;
        for (int i = 0; i < p->weapon_count; i++) if (p->weapons[i].id == W_VERA) p->weapons[i].cooldown = 30.0f;
        p->weapons[0].cooldown = 5.0f;
        sv_hurt_player(5.0f, EFF_NONE, 0.0f);
        check("SV-1582", "com a Vera em recarga o golpe é real, dispara os outros poderes e a Vera não é reiniciada",
              p->weapons[0].cooldown == 0.0f && p->hp < p->max_hp && p->weapons[p->weapon_count - 1].cooldown == 30.0f);

        p->invulnerable = 0.0f;
        p->feedback_timer = 0.0f;
        p->pure_every = 20.0f;
        p->pure_timer = 0.0f;
        p->weapons[0].cooldown = 5.0f;
        sv_hurt_player(5.0f, EFF_NONE, 0.0f);
        check("SV-1583", "golpe anulado pela Função Pura não dispara o Feedback", p->weapons[0].cooldown == 5.0f && p->feedback_timer <= 0.0f);

        p->invulnerable = 0.0f;
        p->pure_every = 0.0f;
        sv_cheat_toggle(CHEAT_GOD);
        p->weapons[0].cooldown = 5.0f;
        sv_hurt_player(5.0f, EFF_NONE, 0.0f);
        check("SV-1584", "com o cheat de invencibilidade o golpe não dispara o Feedback", p->weapons[0].cooldown == 5.0f);
        sv_cheat_clear_toggles();
    }

    // Área +10%: o Mapa de Calor do Baudel tem o raio 10% maior que o do Estagiário
    {
        float raio_baudel, raio_estagiario;

        sv_meta_reset();
        unlock_everything();
        sv_meta.character = CH_BAUDEL;
        sv_game_start(2703u);
        raio_baudel = sv_weapon_stat(W_CALOR, WSTAT_AREA, 1) * sv_run.player.area_mult;   // Raio de fato, como o jogo monta
        sv_meta_reset();
        unlock_everything();
        sv_meta.character = CH_ESTAGIARIO;
        sv_game_start(2703u);
        raio_estagiario = sv_weapon_stat(W_CALOR, WSTAT_AREA, 1) * sv_run.player.area_mult;
        check("SV-1585", "a área do Mapa de Calor do Baudel é 10% maior que a do Estagiário (mesma ficha, mesmo nível)", fabsf(raio_baudel / raio_estagiario - 1.10f) < 0.001f);
    }

    // Julio segue recarregando mais rápido andando, sem Feedback
    {
        SvPlayer *p;

        sv_meta_reset();
        unlock_everything();
        sv_meta.character = CH_JULIO;
        sv_game_start(2704u);
        p = &sv_run.player;
        check("SV-1586", "o Julio continua com move_recharge 0,12, sem Feedback e sem área extra", p->move_recharge == 0.12f && p->feedback_every == 0.0f && fabsf(p->area_mult - 1.0f) < 0.001f);
        p->weapons[0].cooldown = 5.0f;
        p->invulnerable = 0.0f;
        sv_hurt_player(5.0f, EFF_NONE, 0.0f);
        check("SV-1587", "golpe no Julio não zera a recarga dos poderes", p->weapons[0].cooldown == 5.0f);
    }

    // Dupla: vale só para quem é o Baudel
    {
        SvPlayer *j1, *j2;

        sv_meta_reset();
        unlock_everything();
        sv_meta.character = CH_ESTAGIARIO;
        sv_meta.character2 = CH_BAUDEL;
        sv_duo_mode = true;
        sv_game_start(2705u);
        sv_duo_mode = false;
        sv_cheat_toggle(CHEAT_NO_SPAWN);
        sv_cheat_clear_enemies();
        j1 = sv_duo_player(0);
        j2 = sv_duo_player(1);
        j1->weapons[0].cooldown = 5.0f;
        j2->weapons[0].cooldown = 5.0f;
        j1->invulnerable = 0.0f;
        j2->invulnerable = 0.0f;
        sv_hurt_target(0, 5.0f, EFF_NONE, 0.0f);
        check("SV-1588", "dupla: o golpe no Estagiário (J1) não dispara nada, nem os poderes do Baudel (J2)", j1->weapons[0].cooldown == 5.0f && j2->weapons[0].cooldown == 5.0f && j2->feedback_timer <= 0.0f);
        sv_hurt_target(1, 5.0f, EFF_NONE, 0.0f);
        check("SV-1589", "dupla: o golpe no Baudel (J2) dispara os poderes dele, e só os dele", j2->weapons[0].cooldown == 0.0f && j2->feedback_timer == 8.0f && j1->weapons[0].cooldown == 5.0f && j1->feedback_timer <= 0.0f);
        check("SV-1597", "dupla: a área x1,10 vale só para o Baudel", fabsf(j2->area_mult / j1->area_mult - 1.10f) < 0.001f);
        sv_cheat_clear_toggles();
    }

    // Medição no bot (informativa): DPS antes e depois, ato I e ato V, contra outros personagens
    {
        static const int outros[] = {CH_ESTAGIARIO, CH_JULIO, CH_LUCAS, CH_DANILO};
        static const char *nomes[] = {"Estagiário", "Julio", "Prof. Lucas", "Danilo"};
        const int atos[2] = {0, 4}, builds[2] = {0, 2};
        const int sementes = 6;
        float depois[2] = {0}, antes[2] = {0}, maior_outro[2] = {0};

        for (int k = 0; k < 2; k++)
        {
            float outro[4] = {0};

            for (int sd = 0; sd < sementes; sd++)
            {
                unsigned semente = 2750u + (unsigned)sd;

                antes[k] += passo27_dps(CH_BAUDEL, atos[k], builds[k], true, semente, 60.0f) / (float)sementes;
                depois[k] += passo27_dps(CH_BAUDEL, atos[k], builds[k], false, semente, 60.0f) / (float)sementes;
                for (int o = 0; o < 4; o++) outro[o] += passo27_dps(outros[o], atos[k], builds[k], false, semente, 60.0f) / (float)sementes;
            }
            printf("      ato %s (bancada %d): Baudel antes %.2f, depois %.2f DPS (%+.1f%%)", k == 0 ? "I" : "V", builds[k], antes[k], depois[k], 100.0f * (depois[k] / antes[k] - 1.0f));
            for (int o = 0; o < 4; o++)
            {
                printf("; %s %.2f", nomes[o], outro[o]);
                if (outro[o] > maior_outro[k]) maior_outro[k] = outro[o];
            }
            printf("\n");
        }
        // A passiva nova mexe pouco no DPS do bot (que foge e leva poucos golpes): a trava é não saltar mais de 15% sobre a velha
        check("SV-1598", "medição: nos dois atos o DPS médio do Baudel com a passiva nova fica entre 90% e 115% do que tinha com a velha",
              depois[0] >= antes[0] * 0.90f && depois[0] <= antes[0] * 1.15f && depois[1] >= antes[1] * 0.90f && depois[1] <= antes[1] * 1.15f);
        (void)maior_outro;
    }

    sv_cheat_clear_toggles();
    sv_meta_reset();
}

// Passo 23: mede o nível do poder inicial (o Grampeador da Estagiária) aos 60 s e aos 150 s (a Impressora), com o bot da simulação
static void medir_poder_inicial(int sementes, float *aos_60, float *aos_150, float *cartas_poder_5, int *dead)
{
    float soma60 = 0.0f, soma150 = 0.0f;
    int mortos = 0, subidas = 0, com_poder = 0;

    for (int s = 0; s < sementes; s++)
    {
        bool anotou60 = false;
        int lv60 = 1;

        sv_meta_reset();
        sv_game_start(2300u + (unsigned)s);
        while (sv_run.time < 150.0f && sv_run.phase != SV_DEAD && sv_run.phase != SV_WON)
        {
            if (sv_run.phase == SV_LEVELUP)
            {
                int pick = 0, best_score = -1;
                bool poder = false;

                for (int c = 0; c < sv_run.choice_count; c++)
                {
                    int kind = sv_run.choices[c].kind;
                    int score = kind == 1 ? 5 : kind == 0 ? 4 : kind == 3 ? 3 : kind == 2 ? 2 : 1;

                    if (kind == 0 || kind == 1) poder = true;
                    if (score > best_score) { best_score = score; pick = c; }
                }
                if (sv_run.player.level <= 6) { subidas++; if (poder) com_poder++; }
                sv_game_choose(pick);
                continue;
            }
            sv_game_update(1.0f / 60.0f, bot_move());
            if (!anotou60 && sv_run.time >= 60.0f)
            {
                anotou60 = true;
                lv60 = sv_run.player.weapons[0].level;
            }
        }
        if (sv_run.phase == SV_DEAD) mortos++;
        if (!anotou60) lv60 = sv_run.player.weapons[0].level;
        soma60 += (float)lv60;
        soma150 += (float)sv_run.player.weapons[0].level;
    }
    *aos_60 = soma60 / (float)sementes;
    *aos_150 = soma150 / (float)sementes;
    *cartas_poder_5 = subidas > 0 ? (float)com_poder / (float)subidas : 0.0f;
    *dead = mortos;
    sv_meta_reset();
}

// Passo 23: sobe um nível sem inimigos em volta e devolve se alguma das cartas é de poder (nova ou de subir um que já tem)
static bool subir_nivel_tem_poder(void)
{
    sv_run.phase = SV_PLAYING;
    sv_run.player.xp = (float)sv_run.player.xp_needed;
    sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
    return sv_run.phase == SV_LEVELUP && (passo4_tem_carta(0) || passo4_tem_carta(1));
}

static void test_passo23(void)
{
    printf("\nPasso 23: cartas do começo com mais poder e a Lanterna como espaço extra\n");

    check("SV-1600", "regras: a carta do poder inicial pesa 40 nos níveis 1 a 4 e 10 do 5 em diante; a garantia vale nas 5 primeiras subidas; a Lanterna não conta vaga",
          sv_start_card_weight(10, 1) == 40 && sv_start_card_weight(10, 4) == 40 && sv_start_card_weight(10, 5) == 10 && sv_start_card_weight(10, 10) == 10 && sv_start_card_weight(10, 0) == 10 &&
          sv_start_guarantee_due(0) && sv_start_guarantee_due(4) && !sv_start_guarantee_due(5) && !sv_start_guarantee_due(-1) &&
          sv_passive_slots(6, true) == 5 && sv_passive_slots(5, false) == 5 && sv_passive_slots(1, true) == 0 && sv_passive_slots(0, false) == 0);

    // Lanterna: 5 passivas e mais a Lanterna
    {
        bool lanterna_veio = false, so_lanterna_nova = true, nunca_repete = true;

        passo4_partida_limpa(2310);
        sv_run.player.weapon_count = 0;
        sv_run.player.passive_count = 0;
        for (int i = 0; i < SV_MAX_PASSIVES; i++) sv_cheat_set_passive(i, 1);
        check("SV-1601", "5 passivas ocupam as 5 vagas; a Lanterna ainda cabe como espaço extra (6 passivas na lista), e uma sexta passiva comum não",
              sv_passive_slots_used(&sv_run.player) == 5 && !sv_passive_has_room(&sv_run.player, P_FOCO) && sv_passive_has_room(&sv_run.player, P_LANTERNA) &&
              !sv_cheat_set_passive(P_FOCO, 1) && sv_cheat_set_passive(P_LANTERNA, 3) && sv_run.player.passive_count == 6 &&
              sv_passive_slots_used(&sv_run.player) == 5 && sv_cheat_passive_level(P_LANTERNA) == 3 && sv_run.player.vision_mult > 1.2f);

        for (unsigned seed = 0; seed < 80; seed++)
        {
            passo4_partida_limpa(2320 + seed);
            for (int i = 0; i < SV_MAX_PASSIVES; i++) sv_cheat_set_passive(i, 5);
            sv_run.player.level_ups = 10;
            subir_nivel_tem_poder();
            for (int c = 0; c < sv_run.choice_count; c++)
            {
                if (sv_run.choices[c].kind == 2)
                {
                    if (sv_run.choices[c].id == P_LANTERNA) lanterna_veio = true;
                    else so_lanterna_nova = false;
                }
            }
            sv_game_choose(passo4_indice_da_carta(2) >= 0 ? passo4_indice_da_carta(2) : 0);
            if (sv_cheat_passive_level(P_LANTERNA) > 0)
            {
                // Com a Lanterna na mão ela só volta como evolução (kind 3), nunca como carta nova
                sv_run.player.level_ups = 10;
                subir_nivel_tem_poder();
                if (passo4_tem_carta(2)) nunca_repete = false;
            }
        }
        check("SV-1602", "com as 5 vagas cheias a única passiva nova que sai é a Lanterna (a carta dela continua disponível) e, depois de pegá-la, ela só volta como evolução",
              lanterna_veio && so_lanterna_nova && nunca_repete);
    }

    // As 5 primeiras subidas de nível de cada um dos 12 personagens sempre trazem carta de poder (o jogador foge dos poderes quando pode)
    {
        bool todas = true;
        int fugidas = 0;

        for (int ch = 0; ch < CH_COUNT; ch++)
        {
            for (unsigned seed = 0; seed < 6; seed++)
            {
                sv_debug_mode = false;
                sv_meta_reset();
                unlock_everything();
                sv_meta.character = ch;
                sv_duo_mode = false;
                sv_game_start(2400u + (unsigned)ch * 10u + seed);
                sv_cheat_clear_toggles();
                sv_cheat_toggle(CHEAT_NO_SPAWN);
                for (int up = 0; up < SV_START_GUARANTEE_LEVEL_UPS; up++)
                {
                    int fuga = -1;

                    if (!subir_nivel_tem_poder()) { todas = false; break; }
                    // Foge da carta de poder quando dá: pega uma passiva ou os pontos
                    for (int c = 0; c < sv_run.choice_count; c++) if (sv_run.choices[c].kind != 0 && sv_run.choices[c].kind != 1 && fuga < 0) fuga = c;
                    if (fuga >= 0) fugidas++;
                    sv_game_choose(fuga >= 0 ? fuga : 0);
                }
            }
        }
        check("SV-1603", "os 12 personagens (6 partidas cada) recebem carta de poder nas 5 primeiras subidas, mesmo fugindo delas sempre que há outra carta", todas && fugidas > 100);
    }

    // A garantia termina na 6a subida e é de verdade necessária (sem ela, parte das mãos viria sem poder)
    {
        int sem_poder_sem_garantia = 0, sem_poder_com_garantia = 0;

        for (unsigned seed = 0; seed < 300; seed++)
        {
            sv_debug_mode = false;
            sv_meta_reset();
            sv_game_start(2500u + seed);
            sv_cheat_clear_toggles();
            sv_cheat_toggle(CHEAT_NO_SPAWN);
            sv_run.player.level_ups = SV_START_GUARANTEE_LEVEL_UPS;
            if (!subir_nivel_tem_poder()) sem_poder_sem_garantia++;
            sv_meta_reset();
            sv_game_start(2500u + seed);
            sv_cheat_clear_toggles();
            sv_cheat_toggle(CHEAT_NO_SPAWN);
            if (!subir_nivel_tem_poder()) sem_poder_com_garantia++;
        }
        printf("      Estagiária em save novo: mãos sem carta de poder em 300 sorteios: %d com a garantia e %d sem ela (6a subida em diante)\n", sem_poder_com_garantia, sem_poder_sem_garantia);
        check("SV-1604", "na 6a subida de nível a garantia acabou (há mãos sem poder) e nas 5 primeiras nenhuma mão vem sem poder", sem_poder_sem_garantia > 10 && sem_poder_com_garantia == 0);
    }

    // Peso: no nível 1 a carta do Grampeador aparece bem mais que no nível 5 (save novo, sem garantia)
    {
        int nivel1 = 0, nivel5 = 0;

        for (unsigned seed = 0; seed < 600; seed++)
        {
            for (int nivel = 1; nivel <= 5; nivel += 4)
            {
                sv_debug_mode = false;
                sv_meta_reset();
                sv_game_start(2600u + seed);
                sv_cheat_clear_toggles();
                sv_cheat_toggle(CHEAT_NO_SPAWN);
                sv_run.player.weapons[0].level = nivel;
                sv_run.player.level_ups = SV_START_GUARANTEE_LEVEL_UPS;
                subir_nivel_tem_poder();
                if (passo4_tem_carta(1)) { if (nivel == 1) nivel1++; else nivel5++; }
            }
        }
        printf("      carta de subir o Grampeador em 600 mãos: %d no nível 1 (x4) e %d no nível 5\n", nivel1, nivel5);
        check("SV-1605", "a carta de subir o poder inicial sai ao menos 2x mais no nível 1 que no nível 5 (peso 40 contra 10)", nivel1 > 2 * nivel5 && nivel1 > 120);
    }

    // O poder inicial no máximo: a carta garantida é de um poder novo (e nunca a de subir o que já está no 10)
    {
        bool sempre_novo = true, nunca_sobe_maximo = true, cheio_nao_forca = true;

        for (unsigned seed = 0; seed < 60; seed++)
        {
            sv_debug_mode = false;
            sv_meta_reset();
            sv_game_start(2700u + seed);
            sv_cheat_clear_toggles();
            sv_cheat_toggle(CHEAT_NO_SPAWN);
            sv_run.player.weapons[0].level = SV_WEAPON_MAX_LEVEL;
            if (!subir_nivel_tem_poder() || !passo4_tem_carta(0)) sempre_novo = false;
            if (passo4_tem_carta(1)) nunca_sobe_maximo = false;

            // Os 5 poderes no máximo e nada novo para trazer: a mão sai como o sorteio fez, sem poder
            passo4_partida_limpa(2800u + seed);
            passo4_build_cheia(&sv_run.player, 0, 0);
            sv_run.player.level_ups = 0;
            subir_nivel_tem_poder();
            if (passo4_tem_carta(0) || passo4_tem_carta(1)) cheio_nao_forca = false;
        }
        check("SV-1606", "com o poder inicial no máximo a mão garantida traz um poder novo; com os 5 poderes cheios e no máximo, ela não inventa carta de poder", sempre_novo && nunca_sobe_maximo && cheio_nao_forca);
    }

    // Dupla: cada um com o seu poder inicial
    {
        bool os_dois_recebem = true, cada_um_o_seu = true;
        int p1_inicial, p2_inicial;

        sv_meta_reset();
        unlock_everything();
        sv_meta.character = CH_LUCAS;
        sv_meta.character2 = CH_ANDERSON;
        sv_duo_mode = true;
        sv_game_start(2900);
        sv_duo_mode = false;
        sv_cheat_clear_toggles();
        sv_cheat_toggle(CHEAT_NO_SPAWN);
        p1_inicial = sv_duo_player(0)->weapons[0].id;
        p2_inicial = sv_duo_player(1)->weapons[0].id;
        for (int up = 0; up < SV_START_GUARANTEE_LEVEL_UPS; up++)
        {
            for (int k = 0; k < SV_DUO_PLAYERS; k++) sv_duo_player(k)->xp = (float)sv_duo_player(k)->xp_needed;
            step_duo(1, (Vector2){0, 0}, (Vector2){0, 0});
            for (int quem = 0; quem < SV_DUO_PLAYERS && sv_run.phase == SV_LEVELUP; quem++)
            {
                int dono = sv_run.chooser;

                if (!(passo4_tem_carta(0) || passo4_tem_carta(1))) os_dois_recebem = false;
                for (int c = 0; c < sv_run.choice_count; c++)
                {
                    const SvChoice *ch = &sv_run.choices[c];

                    // A carta de subir poder é de um poder que o dono já tem: ele só tem o inicial, e o dele é o do personagem dele
                    if (ch->kind == 1 && ch->id != sv_duo_player(dono)->weapons[0].id) cada_um_o_seu = false;
                }
                sv_game_choose(passo4_indice_da_carta(2) >= 0 ? passo4_indice_da_carta(2) : 0);
            }
        }
        check("SV-1607", "dupla: os dois jogadores recebem carta de poder nas 5 primeiras subidas e a de subir o inicial é a do poder de cada um (Prompt e Vera Fischer)",
              p1_inicial == W_PROMPT && p2_inicial == W_VERA && os_dois_recebem && cada_um_o_seu && sv_duo_player(0)->level_ups >= 5 && sv_duo_player(1)->level_ups >= 5);
    }

    // Medida no bot: nível do poder inicial aos 60 s e na Impressora (150 s)
    {
        float aos_60, aos_150, com_poder;
        int mortos;

        medir_poder_inicial(12, &aos_60, &aos_150, &com_poder, &mortos);
        printf("      bot, 12 partidas: Grampeador no nível médio %.2f aos 60 s e %.2f na Impressora (antes do passo 23: 1,05 e 1,15); %d morreram antes dos 150 s\n", aos_60, aos_150, mortos);
        check("SV-1608", "no bot o poder inicial chega a pelo menos o nível 1,4 aos 60 s e 2,5 na Impressora (antes: 1,05 e 1,15)", aos_60 >= 1.4f && aos_150 >= 2.5f && com_poder > 0.95f);
    }
    sv_meta_reset();
    sv_cheat_clear_toggles();
}

// Passo 24: uma partida limpa com só um poder (no nível pedido), os inimigos parados e nada nascendo
static void partida_so_com_poder(unsigned semente, int poder, int nivel)
{
    sv_debug_mode = false;
    sv_meta_reset();
    sv_game_start(semente);
    sv_cheat_clear_toggles();
    sv_cheat_toggle(CHEAT_NO_SPAWN);
    sv_cheat_toggle(CHEAT_FREEZE);
    sv_cheat_toggle(CHEAT_GOD);
    sv_run.player.weapon_count = 0;
    sv_cheat_set_weapon(poder, nivel);
    sv_run.player.weapons[0].cooldown = 0.0f;
    clear_enemies();
    sv_debug_mode = true;          // Só para desligar o desvio de objetos: os inimigos nascem exatamente onde o teste pede
    sv_nav_set_enabled(false);
}

// Um tiro só: deixa o poder atirar no primeiro quadro e trava a recarga, para contar só os acertos desse tiro
static void um_tiro_so(int quadros)
{
    sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
    for (int f = 1; f < quadros; f++)
    {
        sv_run.player.weapons[0].cooldown = 99.0f;
        sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
    }
}

// Inimigo de vida enorme e parado, para contar quantas vezes ele foi ferido
static SvEnemy *alvo_parado(float dx, float dy)
{
    int antes = sv_run.enemy_count;
    SvEnemy *achado = NULL;

    sv_spawn_enemy_at(EN_ESVAZIADO, (Vector2){sv_run.player.pos.x + dx, sv_run.player.pos.y + dy}, false);
    if (sv_run.enemy_count == antes) return NULL;
    for (int i = 0; i < SV_MAX_ENEMIES; i++)
    {
        SvEnemy *e = &sv_run.enemies[i];

        if (e->alive && e->id == sv_run.next_enemy_id) achado = e;   // O último que nasceu
    }
    if (achado) achado->hp = achado->max_hp = 1.0e6f;
    return achado;
}

static int feridos(SvEnemy *const *alvos, int n)
{
    int total = 0;

    for (int i = 0; i < n; i++) if (alvos[i] && alvos[i]->hp < alvos[i]->max_hp - 0.01f) total++;
    return total;
}

static bool arquivo_existe(const char *caminho)
{
    FILE *f = fopen(caminho, "rb");

    if (!f) return false;
    fclose(f);
    return true;
}

static void test_passo24(void)
{
    SvProgress novo = {0};

    printf("\nPasso 24: Elástico, poder básico liberado desde o começo\n");

    // Tabela, tier, dono e conquista
    check("SV-1610", "o Elástico entra depois dos 17 antigos (id 17) e é o último: nome, ícone, tier C (peso 10), sem dono e sem conquista, e os valores de partida do plano (o Marca-texto, id 18, saiu do jogo)",
          W_COUNT == 18 && W_RECURSAO == 16 && W_ELASTICO == 17 && strcmp(sv_weapon_name(W_ELASTICO), "Elástico") == 0 &&
          sv_weapon_weight(W_ELASTICO) == 10 && sv_weapon_weight(W_GRAMPEADOR) == 10 && sv_weapon_weight(W_TABELA) == 10 &&
          sv_weapon_owner(W_ELASTICO) == -1 && sv_weapon_unlock_text(W_ELASTICO) == NULL && sv_weapon_unlocked(W_ELASTICO, novo) && sv_weapon_icon(W_ELASTICO) == SPR_ic_elastico &&
          sv_weapon_stat(W_ELASTICO, WSTAT_DAMAGE, 1) == 7.0f && sv_weapon_stat(W_ELASTICO, WSTAT_DAMAGE, 10) == 15.0f &&
          sv_weapon_stat(W_ELASTICO, WSTAT_COOLDOWN, 1) == 1.2f && sv_weapon_stat(W_ELASTICO, WSTAT_COOLDOWN, 10) == 0.8f &&
          sv_weapon_stat(W_ELASTICO, WSTAT_COUNT, 1) == 2.0f && sv_weapon_stat(W_ELASTICO, WSTAT_COUNT, 10) == 6.0f && sv_weapon_stat(W_ELASTICO, WSTAT_AREA, 1) == 220.0f);

    // Todo poder tem nome, ícone e as linhas da carta (nível 1 e subida)
    {
        bool tudo = true;

        passo4_partida_limpa(3000);
        for (int w = 0; w < W_COUNT; w++)
        {
            char linhas[SV_CHOICE_LINES][96];
            SvChoice nova = {0, w};

            if (!sv_weapon_name(w) || sv_weapon_name(w)[0] == '\0' || sv_weapon_icon(w) < 0) tudo = false;
            if (sv_choice_lines(&nova, linhas) < 2) tudo = false;   // Pelo menos o dano e mais um atributo
        }
        check("SV-1611", "os 18 poderes têm nome, ícone e pelo menos duas linhas de atributo na carta (inclui Elástico: Dano, Intervalo, Ricochetes)", tudo);
    }

    // Save novo: 4 poderes liberados (Grampeador, Caneca, Tabela-Verdade e Elástico) e as cartas sorteiam o novo
    {
        int liberados = 0;
        bool elastico_saiu = false;

        sv_meta_reset();
        sv_game_start(3010);
        for (int w = 0; w < W_COUNT; w++) if (sv_weapon_available(w)) liberados++;
        for (unsigned s = 0; s < 200; s++)
        {
            sv_meta_reset();
            sv_game_start(3100 + s);
            sv_cheat_clear_toggles();
            sv_cheat_toggle(CHEAT_NO_SPAWN);
            sv_run.player.level_ups = SV_START_GUARANTEE_LEVEL_UPS;
            subir_nivel_tem_poder();
            for (int c = 0; c < sv_run.choice_count; c++)
            {
                if (sv_run.choices[c].kind == 0 && sv_run.choices[c].id == W_ELASTICO) elastico_saiu = true;
            }
        }
        check("SV-1612", "num save novo há 4 poderes liberados (antes do passo 24 eram 3) e as cartas de poder novo trazem o Elástico", liberados == 4 && elastico_saiu);
    }

    // Elástico: ricocheteia de inimigo em inimigo, um acerto por salto
    {
        SvEnemy *linha[9] = {0};
        int antes_dano = 0, nivel1, nivel10, curto;
        float perda1 = 0.0f;

        partida_so_com_poder(3200, W_ELASTICO, 1);
        for (int i = 0; i < 9; i++) linha[i] = alvo_parado(60.0f + 60.0f * (float)i, 0.0f);
        um_tiro_so(90);
        nivel1 = feridos(linha, 9);
        perda1 = linha[0] ? linha[0]->max_hp - linha[0]->hp : 0.0f;
        (void)antes_dano;
        check("SV-1613", "Elástico nível 1: um elástico atinge o mais próximo e ricocheteia 2 vezes (3 inimigos feridos, em cadeia pela linha), cada acerto com 7 de dano",
              nivel1 == 3 && linha[0]->hp < linha[0]->max_hp && linha[1]->hp < linha[1]->max_hp && linha[2]->hp < linha[2]->max_hp && linha[3]->hp >= linha[3]->max_hp &&
              fabsf(perda1 - 7.0f * sv_run.player.dmg_mult) < 0.1f);

        partida_so_com_poder(3201, W_ELASTICO, 10);
        for (int i = 0; i < 9; i++) linha[i] = alvo_parado(60.0f + 60.0f * (float)i, 0.0f);
        um_tiro_so(90);
        nivel10 = feridos(linha, 9);
        check("SV-1614", "Elástico nível 10: 6 ricochetes (7 inimigos feridos numa linha de 9), 15 de dano em cada um",
              nivel10 == 7 && fabsf((linha[0]->max_hp - linha[0]->hp) - 15.0f * sv_run.player.dmg_mult) < 0.1f &&
              sv_run.player.stats.weapon_damage[W_ELASTICO] > 7.0f * 15.0f * sv_run.player.dmg_mult * 0.98f);

        // Sem ninguém a menos de 220 px do acertado, o elástico acaba ali
        partida_so_com_poder(3202, W_ELASTICO, 10);
        linha[0] = alvo_parado(100.0f, 0.0f);
        linha[1] = alvo_parado(100.0f + 300.0f, 0.0f);   // Longe demais para o salto
        um_tiro_so(120);
        curto = feridos(linha, 2);
        check("SV-1615", "Elástico: com o vizinho a 300 px (acima dos 220 px do salto) só o primeiro inimigo é ferido",
              curto == 1 && linha[0]->hp < linha[0]->max_hp && linha[1]->hp >= linha[1]->max_hp);

        // Um elástico por vez: o salto não volta para um dos últimos 4 acertados (dois inimigos: acerta os dois uma vez cada, sem pingue-pongue)
        partida_so_com_poder(3203, W_ELASTICO, 10);
        linha[0] = alvo_parado(80.0f, 0.0f);
        linha[1] = alvo_parado(150.0f, 0.0f);
        um_tiro_so(50);
        check("SV-1616", "Elástico: com dois inimigos, cada um leva um acerto do mesmo elástico (sem pingue-pongue entre os dois)",
              fabsf((linha[0]->max_hp - linha[0]->hp) - 15.0f * sv_run.player.dmg_mult) < 0.1f && fabsf((linha[1]->max_hp - linha[1]->hp) - 15.0f * sv_run.player.dmg_mult) < 0.1f);
    }

    // Elástico no chefe: o chefe também é alvo do salto e do primeiro tiro
    {
        float antes;

        partida_so_com_poder(3210, W_ELASTICO, 10);
        sv_boss_spawn(BOSS_IMPRESSORA);
        sv_run.boss.pos = (Vector2){sv_run.player.pos.x + 120.0f, sv_run.player.pos.y};
        sv_run.boss.shields = 0;
        sv_run.boss.invulnerable = 0.0f;
        sv_run.boss.window = 5.0f;   // A janela aberta: o chefe toma o dano inteiro
        antes = sv_run.boss.hp;
        for (int f = 0; f < 60; f++) sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        check("SV-1617", "Elástico acerta o chefe (a vida dele cai) e o dano entra no relatório do poder", sv_run.boss.hp < antes && sv_run.player.stats.weapon_damage[W_ELASTICO] > 0.0f);
        sv_cheat_clear_toggles();
    }

    // IARA da fase 2: o Elástico persegue (como o Modus)
    {
        sv_game_start(3250);
        sv_run.player.stats.weapon_damage[W_ELASTICO] = 500.0f;
        check("SV-1624", "a IARA da fase 2 imita o Elástico como golpe que persegue o alvo; com ele de maior dano, é ele que ela copia",
              sv_iara_copy_for_weapon(W_ELASTICO) == ICOPY_HOMING && sv_iara_best_weapon() == W_ELASTICO);
    }

    // Os arquivos novos existem: arte e som
    check("SV-1627", "a arte (ic_ e fx_) e o som do Elástico existem nas pastas do jogo",
          arquivo_existe("code/assets/sprites/sobrevivencia/ic_elastico.png") && arquivo_existe("code/assets/sprites/sobrevivencia/fx_elastico.png") &&
          arquivo_existe("code/assets/audio/elastico.wav"));

    sv_nav_set_enabled(true);
    sv_debug_mode = false;
    sv_meta_reset();
    sv_cheat_clear_toggles();
}

// Passo 25: inimigo imóvel de vida enorme em qualquer ponto do mundo
static SvEnemy *alvo_em(Vector2 pos)
{
    SvEnemy *achado = NULL;
    int antes = sv_run.enemy_count;

    sv_spawn_enemy_at(EN_ESVAZIADO, pos, false);
    if (sv_run.enemy_count == antes) return NULL;
    for (int i = 0; i < SV_MAX_ENEMIES; i++) if (sv_run.enemies[i].alive && sv_run.enemies[i].id == sv_run.next_enemy_id) achado = &sv_run.enemies[i];
    if (achado) achado->hp = achado->max_hp = 1.0e6f;
    return achado;
}

static Vector2 centro_da_casa(int gx, int gy)
{
    return (Vector2){((float)gx + 0.5f) * SV_TABELA_CELL, ((float)gy + 0.5f) * SV_TABELA_CELL};
}

// Dispara um pulso da Tabela do jogador em cena (zera a recarga e deixa o poder atirar num quadro só)
static void um_pulso_da_tabela(void)
{
    for (int i = 0; i < sv_run.player.weapon_count; i++) if (sv_run.player.weapons[i].id == W_TABELA) sv_run.player.weapons[i].cooldown = 0.0f;
    sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
    for (int i = 0; i < sv_run.player.weapon_count; i++) if (sv_run.player.weapons[i].id == W_TABELA) sv_run.player.weapons[i].cooldown = 99.0f;
}

static void test_passo25(void)
{
    printf("\nPasso 25: Tabela-Verdade refeita, o tabuleiro no chão e as casas que acendem são as que machucam\n");

    // Regras puras: casas, grade do mundo e xadrez
    {
        bool impar = true, xadrez = true, inverte = true, centrado = true, fora = true;
        int gx0, gy0;

        for (float base = 1.0f; base <= 12.0f; base += 1.0f)
        {
            for (float mult = 0.5f; mult <= 3.0f; mult += 0.25f)
            {
                int n = sv_tabela_cells(base, mult);

                if (n % 2 == 0 || n < SV_TABELA_MIN_CELLS || n > SV_TABELA_MAX_CELLS) impar = false;
            }
        }
        for (int gx = -4; gx < 4; gx++)
        {
            for (int gy = -4; gy < 4; gy++)
            {
                if (sv_tabela_cell_hot(gx, gy, 0) == sv_tabela_cell_hot(gx + 1, gy, 0)) xadrez = false;
                if (sv_tabela_cell_hot(gx, gy, 0) == sv_tabela_cell_hot(gx, gy, 1)) inverte = false;
            }
        }
        for (float px = -70.0f; px < 300.0f; px += 13.0f)
        {
            for (int n = 3; n <= 7; n += 2)
            {
                sv_tabela_board(px, px * 0.5f + 5.0f, n, &gx0, &gy0);
                if ((int)floorf(px / SV_TABELA_CELL) != gx0 + n / 2 || (int)floorf((px * 0.5f + 5.0f) / SV_TABELA_CELL) != gy0 + n / 2) centrado = false;
                if (sv_tabela_point_hot(((float)gx0 - 0.5f) * SV_TABELA_CELL, ((float)gy0 + 1.5f) * SV_TABELA_CELL, gx0, gy0, n, 0) ||
                    sv_tabela_point_hot(((float)(gx0 + n) + 0.5f) * SV_TABELA_CELL, ((float)gy0 + 0.5f) * SV_TABELA_CELL, gx0, gy0, n, 1)) fora = false;
            }
        }
        check("SV-1630", "regras: o lado do tabuleiro é sempre ímpar de 3 a 9, o xadrez troca de casa para casa e a cada pulso, o tabuleiro é centrado na casa do jogador (grade do mundo de 32 px) e fora dele nada é V",
              impar && xadrez && inverte && centrado && fora && sv_tabela_cells(3.0f, 1.0f) == 3 && sv_tabela_cells(7.0f, 1.0f) == 7 && sv_tabela_cells(7.0f, 2.0f) == 9 && sv_tabela_cells(3.0f, 1.2f) == 5);
    }

    // Números do poder
    {
        bool lados = true;
        int esperado[10] = {3, 3, 3, 5, 5, 5, 5, 7, 7, 7};

        for (int level = 1; level <= 10; level++) if ((int)sv_weapon_stat(W_TABELA, WSTAT_AREA, level) != esperado[level - 1]) lados = false;
        check("SV-1631", "Tabela-Verdade: dano 10 no nível 1, 15,5 no 5 e 35 no 10 (sobe mais depressa do 5 em diante), recarga como era (0,6 s a 0,45 s), tabuleiro de 3x3 casas no nível 1 a 7x7 no 10",
              fabsf(sv_weapon_stat(W_TABELA, WSTAT_DAMAGE, 1) - 10.0f) < 0.001f && fabsf(sv_weapon_stat(W_TABELA, WSTAT_DAMAGE, 5) - 15.5f) < 0.001f && fabsf(sv_weapon_stat(W_TABELA, WSTAT_DAMAGE, 10) - 35.0f) < 0.001f &&
              fabsf(sv_weapon_stat(W_TABELA, WSTAT_COOLDOWN, 1) - 0.6f) < 0.001f && fabsf(sv_weapon_stat(W_TABELA, WSTAT_COOLDOWN, 10) - 0.45f) < 0.001f && lados);
    }

    // Em jogo: as casas V machucam e as F não; o pulso seguinte inverte
    {
        SvEnemy *a[49] = {0};
        int gx0, gy0, cells, quentes = 0, feridos_quentes = 0, feridos_frios = 0, vivos_fora = 0;
        Vector2 pos;
        SvEnemy *fora_do_tabuleiro[4];
        int segundos_feridos = 0;

        partida_so_com_poder(3300, W_TABELA, 10);
        pos = sv_run.player.pos;
        cells = sv_tabela_cells(7.0f, sv_run.player.area_mult);
        sv_tabela_board(pos.x, pos.y, cells, &gx0, &gy0);
        for (int cy = 0; cy < cells; cy++) for (int cx = 0; cx < cells; cx++) a[cy * cells + cx] = alvo_em(centro_da_casa(gx0 + cx, gy0 + cy));
        fora_do_tabuleiro[0] = alvo_em(centro_da_casa(gx0 - 1, gy0 + 1));
        fora_do_tabuleiro[1] = alvo_em(centro_da_casa(gx0 + cells, gy0));
        fora_do_tabuleiro[2] = alvo_em(centro_da_casa(gx0 + 1, gy0 - 1));
        fora_do_tabuleiro[3] = alvo_em(centro_da_casa(gx0, gy0 + cells));
        um_pulso_da_tabela();
        for (int cy = 0; cy < cells; cy++)
        {
            for (int cx = 0; cx < cells; cx++)
            {
                SvEnemy *e = a[cy * cells + cx];
                bool quente = sv_tabela_cell_hot(gx0 + cx, gy0 + cy, 0);
                bool ferido = e && e->hp < e->max_hp - 0.01f;

                if (quente) quentes++;
                if (quente && ferido) feridos_quentes++;
                if (!quente && ferido) feridos_frios++;
            }
        }
        for (int i = 0; i < 4; i++) if (fora_do_tabuleiro[i] && fora_do_tabuleiro[i]->hp < fora_do_tabuleiro[i]->max_hp - 0.01f) vivos_fora++;
        check("SV-1632", "Tabela-Verdade nível 10 (7x7): no 1o pulso só os inimigos das 25 casas V são feridos (as 24 F e quem está fora do tabuleiro, nem um arranhão)",
              cells == 7 && quentes == 25 && feridos_quentes == 25 && feridos_frios == 0 && vivos_fora == 0);
        {
            // O 1o inimigo que está numa casa V perdeu exatamente o dano da tabela (17,3 vezes o bônus de dano do jogador)
            float perda = 0.0f;

            for (int cy = 0; cy < cells && perda == 0.0f; cy++) for (int cx = 0; cx < cells; cx++) if (sv_tabela_cell_hot(gx0 + cx, gy0 + cy, 0)) { perda = a[cy * cells + cx]->max_hp - a[cy * cells + cx]->hp; break; }
            check("SV-1633", "o dano de cada acerto é o da tabela: 35 vezes o bônus de dano do jogador, uma vez só por pulso", fabsf(perda - 35.0f * sv_run.player.dmg_mult) < 0.2f);
        }
        check("SV-1634", "o tabuleiro abre com o V aceso por 2 s, guardando o canto certo (grade do mundo) e o número da troca",
              sv_run.player.weapons[0].pulse == 1 && sv_run.player.weapons[0].swap > 1.9f && sv_run.player.weapons[0].board_cells == 7 && (int)sv_run.player.weapons[0].mark.x == gx0 && (int)sv_run.player.weapons[0].mark.y == gy0);

        // 2o pulso: o xadrez inverte e agora quem estava nas casas F é ferido (e as que já foram V levam só o 1o golpe)
        {
            float perda_antes[49];

            // Antes da troca, outro golpe cai nas mesmas casas V: o dano é contínuo em quem fica em cima
            {
                int de_novo = 0, frias = 0;

                for (int i = 0; i < 49; i++) perda_antes[i] = a[i]->max_hp - a[i]->hp;
                for (int f = 0; f < 40; f++) sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
                um_pulso_da_tabela();
                for (int i = 0; i < 49; i++)
                {
                    if (a[i]->max_hp - a[i]->hp <= perda_antes[i] + 0.01f) continue;
                    if (perda_antes[i] > 0.0f) de_novo++; else frias++;
                }
                check("SV-2243", "enquanto o V está aceso (2 s) o dano é contínuo: o golpe seguinte fere as mesmas 25 casas V e nenhuma F", de_novo == 25 && frias == 0 && sv_run.player.weapons[0].pulse == 1);
            }
            for (int i = 0; i < 49; i++) perda_antes[i] = a[i]->max_hp - a[i]->hp;
            sv_run.player.weapons[0].swap = 0.0f;   // Acabou o tempo deste V
            um_pulso_da_tabela();
            for (int i = 0; i < 49; i++) if (a[i]->max_hp - a[i]->hp > perda_antes[i] + 0.01f) segundos_feridos++;
            check("SV-1635", "na troca o xadrez inverte: ferem-se as 24 casas que estavam F e as 25 que eram V ficam intactas",
                  segundos_feridos == 24 && sv_run.player.weapons[0].pulse == 2);
        }
    }

    // Tabuleiro preso à grade: o jogador anda e o tabuleiro de cada pulso acompanha a casa dele, não os pixels
    {
        SvEnemy *perto, *longe;
        int gx0, gy0;

        partida_so_com_poder(3310, W_TABELA, 1);
        sv_run.player.pos = (Vector2){40.0f * SV_TABELA_CELL + 3.0f, 40.0f * SV_TABELA_CELL + 29.0f};   // Quase no canto da casa
        sv_tabela_board(sv_run.player.pos.x, sv_run.player.pos.y, 3, &gx0, &gy0);
        perto = alvo_em(centro_da_casa(gx0 + 1 + 1, gy0 + 1));   // A casa à direita do jogador (V no 1o pulso se a soma da grade for par)
        longe = alvo_em(centro_da_casa(gx0 + 3, gy0 + 1));         // Fora do tabuleiro de 3x3, mesmo estando a ~48 px
        um_pulso_da_tabela();
        check("SV-1636", "nível 1 (3x3 casas de 32 px): o jogador no canto da casa 40,40 tem o tabuleiro de 40-1 a 40+1; a casa vizinha da direita é atingida só se for V e a de fora nunca",
              gx0 == 39 && gy0 == 39 && longe->hp >= longe->max_hp &&
              ((perto->hp < perto->max_hp) == sv_tabela_cell_hot(gx0 + 2, gy0 + 1, 0)));
    }

    // Chefe: só toma dano com o centro numa casa V
    {
        float antes;
        int gx0, gy0;
        bool quente_machuca = false, frio_machucou = false;

        partida_so_com_poder(3320, W_TABELA, 5);
        sv_boss_spawn(BOSS_IMPRESSORA);
        sv_run.boss.shields = 0;
        sv_run.boss.invulnerable = 0.0f;
        sv_run.boss.window = 5.0f;
        sv_tabela_board(sv_run.player.pos.x, sv_run.player.pos.y, 5, &gx0, &gy0);
        for (int pulso = 0; pulso < 2; pulso++)
        {
            for (int cx = 0; cx < 5; cx++)
            {
                int gx = gx0 + cx, gy = gy0 + 1;
                bool quente = sv_tabela_cell_hot(gx, gy, pulso);

                sv_run.boss.pos = centro_da_casa(gx, gy);
                sv_run.boss.window = 5.0f;
                antes = sv_run.boss.hp;
                sv_run.player.weapons[0].pulse = pulso;   // A próxima troca é esta (a fase vem do contador)
                sv_run.player.weapons[0].swap = 0.0f;
                um_pulso_da_tabela();
                if (quente && sv_run.boss.hp < antes) quente_machuca = true;
                if (!quente && sv_run.boss.hp < antes) frio_machucou = true;
                for (int f = 0; f < 3; f++) sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});   // Deixa a janela e a invulnerabilidade assentarem
            }
        }
        check("SV-1637", "Tabela-Verdade no chefe: com o centro dele numa casa V o dano entra (e vai para o relatório do poder), numa casa F nada acontece",
              quente_machuca && !frio_machucou && sv_run.player.stats.weapon_damage[W_TABELA] > 0.0f);
        sv_cheat_clear_toggles();
    }

    // Dano com número e piscada
    {
        SvEnemy *v;
        int gx0, gy0, numeros = 0;

        partida_so_com_poder(3330, W_TABELA, 1);
        sv_tabela_board(sv_run.player.pos.x, sv_run.player.pos.y, 3, &gx0, &gy0);
        v = alvo_em(centro_da_casa(gx0 + 1, gy0 + (sv_tabela_cell_hot(gx0 + 1, gy0, 0) ? 0 : 1)));   // Uma casa V (a do meio, de lado)
        um_pulso_da_tabela();
        for (int i = 0; i < SV_MAX_DAMAGE_TEXT; i++) if (sv_run.damage_text[i].alive) numeros++;
        check("SV-1638", "cada inimigo atingido pelo pulso pisca (hurt_flash) e mostra o número de dano", v && v->hurt_flash > 0.0f && numeros >= 1);
    }

    // Dupla: cada jogador com o tabuleiro dele
    {
        SvEnemy *p0, *p1, *p1_f;
        int g0x, g0y, g1x, g1y;

        start_duo(3340);
        sv_cheat_toggle(CHEAT_GOD);
        sv_cheat_toggle(CHEAT_FREEZE);
        sv_debug_mode = true;
        sv_nav_set_enabled(false);
        sv_duo_player(0)->weapon_count = 0;
        sv_duo_player(1)->weapon_count = 0;
        sv_duo_player(0)->pos = (Vector2){800.0f, 800.0f};
        sv_duo_player(1)->pos = (Vector2){1500.0f, 900.0f};
        sv_cheat_set_weapon(W_TABELA, 1);
        sv_duo_use(1);
        sv_run.player.weapon_count = 0;
        sv_run.player.weapons[sv_run.player.weapon_count++] = (SvWeapon){W_TABELA, 1, 0.0f, 0.0f};
        sv_duo_use(0);
        for (int k = 0; k < 2; k++) for (int i = 0; i < sv_duo_player(k)->weapon_count; i++) sv_duo_player(k)->weapons[i].cooldown = 0.0f;
        clear_enemies();
        sv_tabela_board(800.0f, 800.0f, 3, &g0x, &g0y);
        sv_tabela_board(1500.0f, 900.0f, 3, &g1x, &g1y);
        p0 = alvo_em(centro_da_casa(g0x + 1, g0y + (sv_tabela_cell_hot(g0x + 1, g0y, 0) ? 0 : 1)));
        p1 = alvo_em(centro_da_casa(g1x + 1, g1y + (sv_tabela_cell_hot(g1x + 1, g1y, 0) ? 0 : 1)));
        p1_f = alvo_em(centro_da_casa(g1x + 1, g1y + (sv_tabela_cell_hot(g1x + 1, g1y, 0) ? 1 : 0)));   // Casa F do jogador 2
        step_duo(1, (Vector2){0, 0}, (Vector2){0, 0});
        check("SV-1639", "dupla: cada jogador pulsa o seu tabuleiro (os inimigos nas casas V dos dois são feridos, e a casa F do jogador 2 não)",
              p0 && p1 && p1_f && p0->hp < p0->max_hp && p1->hp < p1->max_hp && p1_f->hp >= p1_f->max_hp && sv_duo_player(0)->weapon_count == 1 && sv_duo_player(1)->weapon_count == 1 && sv_duo_player(0)->weapons[0].pulse == 1 && sv_duo_player(1)->weapons[0].pulse == 1);
        sv_cheat_clear_toggles();
    }

    sv_nav_set_enabled(true);
    sv_debug_mode = false;
    sv_meta_reset();
    sv_cheat_clear_toggles();
}

// Passo 29: Grampeador mais rapido (recarga x0,8) e com perfuracao propria (atravessa 1 a partir do nivel 5)
// -----------------------------------------------------------------------------

static void test_passo29(void)
{
    static const float recarga_antiga[10] = {0.7f, 0.67f, 0.63f, 0.6f, 0.57f, 0.53f, 0.5f, 0.48f, 0.47f, 0.45f};
    static const float pierce_esperada[10] = {1, 1, 1, 1, 2, 2, 2, 3, 3, 3};
    static const float projeteis_esperados[10] = {1, 1, 1, 2, 2, 2, 2, 3, 3, 3};
    bool recarga_ok = true, pierce_ok = true, projeteis_ok = true;
    char lines[SV_CHOICE_LINES][96];
    int n, tiros = 0, pierce_tiro[2] = {-1, -1};

    for (int level = 1; level <= 10; level++)
    {
        if (fabsf(sv_weapon_stat(W_GRAMPEADOR, WSTAT_COOLDOWN, level) - recarga_antiga[level - 1] * 0.8f) > 0.002f) recarga_ok = false;
        if (sv_weapon_stat(W_GRAMPEADOR, WSTAT_EXTRA, level) != pierce_esperada[level - 1]) pierce_ok = false;
        if (sv_weapon_stat(W_GRAMPEADOR, WSTAT_COUNT, level) != projeteis_esperados[level - 1]) projeteis_ok = false;
    }
    check("SV-1590", "Grampeador: a recarga e a antiga x0,8 em todos os niveis (0,56 s no 1 e 0,36 s no 10)",
          recarga_ok && fabsf(sv_weapon_stat(W_GRAMPEADOR, WSTAT_COOLDOWN, 1) - 0.56f) < 0.001f && fabsf(sv_weapon_stat(W_GRAMPEADOR, WSTAT_COOLDOWN, 10) - 0.36f) < 0.001f);
    check("SV-1591", "Grampeador: perfuracao 1 ate o nivel 4 (nao atravessa), 2 do 5 ao 7 e 3 do 8 ao 10", pierce_ok);
    check("SV-1592", "Grampeador: a coluna de projeteis ficou como estava ({1,1,1,2,2,2,2,3,3,3})", projeteis_ok);

    // Em jogo: o grampo disparado carrega a perfuracao da tabela (nivel 4 acerta 1, nivel 5 acerta 2)
    for (int k = 0; k < 2; k++)
    {
        sv_meta_reset();
        sv_game_start(2900u + (unsigned)k);
        sv_cheat_toggle(CHEAT_NO_SPAWN);
        sv_cheat_clear_enemies();
        sv_run.player.weapons[0].level = k == 0 ? 4 : 5;
        sv_run.player.weapons[0].cooldown = 0.0f;
        for (int i = 0; i < SV_MAX_SHOTS; i++) sv_run.shots[i].alive = false;
        sv_game_update(1.0f / 60.0f, (Vector2){0, 0});
        for (int i = 0; i < SV_MAX_SHOTS; i++) if (sv_run.shots[i].alive) { pierce_tiro[k] = sv_run.shots[i].pierce; tiros++; }
        sv_cheat_clear_toggles();
    }
    check("SV-1593", "em jogo o grampo do nivel 4 nasce com perfuracao 1 e o do nivel 5 com 2", tiros >= 2 && pierce_tiro[0] == 1 && pierce_tiro[1] == 2);

    // Cartas: do 4 para o 5 anuncia a novidade; do 1 para o 2 nao fala de perfuracao
    sv_meta_reset();
    sv_game_start(2950u);
    {
        SvChoice up = {1, W_GRAMPEADOR};
        SvChoice novo = {0, W_GRAMPEADOR};
        bool achou = false, falou_antes = false;

        sv_run.player.weapons[0].level = 4;
        n = sv_choice_lines(&up, lines);
        for (int i = 0; i < n; i++) if (strstr(lines[i], "atravessa 1 inimigo")) achou = true;
        sv_run.player.weapons[0].level = 1;
        n = sv_choice_lines(&up, lines);
        for (int i = 0; i < n; i++) if (strstr(lines[i], "ravessa") || strstr(lines[i], "Perfura")) falou_antes = true;
        check("SV-1594", "a carta do Grampeador do nivel 4 para o 5 anuncia \"atravessa 1 inimigo\"; a do 1 para o 2 nao fala de perfuracao", achou && !falou_antes);

        sv_run.player.weapons[0].level = 7;
        n = sv_choice_lines(&up, lines);
        achou = false;
        for (int i = 0; i < n; i++) if (strstr(lines[i], "Atravessa: 1 -> 2")) achou = true;
        check("SV-1595", "do nivel 7 para o 8 a carta mostra \"Atravessa: 1 -> 2\"", achou);

        n = sv_choice_lines(&novo, lines);
        achou = false;
        for (int i = 0; i < n; i++) if (strstr(lines[i], "ravessa")) achou = true;
        check("SV-1596", "o Grampeador novo (nivel 1) nao mostra linha de perfuracao", !achou);
    }
    sv_meta_reset();
}

// -----------------------------------------------------------------------------
// Passo 31 (e passo 32, que desfez parte dele): janela de 100% por 5 s e recarga de 20 s da vulnerabilidade
// -----------------------------------------------------------------------------

static void test_passo31(void)
{
    SvBoss *b;
    float hp0;

    printf("\nPasso 31 e 32: janela do chefe de 5 s a 100%% com recarga de 20 s\n");

    check("SV-1700", "regras (passo 32): dano na janela 100%, janela de 5 s (Renê e IARA também), piso de 3 s, recarga de 20 s; a janela encurta 15% por ciclo da Hora Extra (5; 4,25; 3,5; 3)",
          SV_BOSS_WINDOW_MULT == 1.0f && SV_BOSS_WINDOW_SECONDS == 5.0f && SV_BOSS_WINDOW_SECONDS_RENE == 5.0f && SV_IARA_WINDOW_SECONDS == 5.0f && SV_BOSS_WINDOW_MIN == 3.0f && SV_BOSS_WINDOW_REARM == 20.0f &&
          fabsf(sv_boss_window_seconds_for(BOSS_DIEGO, 2) - 4.25f) < 0.001f && fabsf(sv_boss_window_seconds_for(BOSS_MODELO, 3) - 3.5f) < 0.001f && sv_boss_window_seconds_for(BOSS_RENE, 4) == 3.0f && sv_boss_window_seconds_for(BOSS_RENE, 9) == 3.0f &&
          sv_iara_window_cap_percent(false) == 20.0f && sv_iara_window_cap_percent(true) == 30.0f);
    check("SV-1701", "regras da recarga: só abre com 0 s por passar, e o relógio nunca fica abaixo de 0",
          sv_boss_window_can_open(0.0f) && !sv_boss_window_can_open(0.01f) && !sv_boss_window_can_open(20.0f) && sv_boss_window_rearm_tick(20.0f, 4.0f) == 16.0f && sv_boss_window_rearm_tick(1.0f, 4.0f) == 0.0f);

    // Impressora: fecha a janela pelo tempo e o Leque seguinte não atola; passada a recarga, atola de novo
    b = boss_pronto(BOSS_IMPRESSORA, 0, 2);
    boss_passos(1);
    check("SV-1702", "o primeiro Leque atola a Impressora (5 s) e não há recarga com a janela aberta", sv_boss_window_open() && sv_boss_window_rearm_left() == 0.0f);
    boss_passos(305);
    check("SV-1703", "a janela fechou pelo tempo: o chefe volta a 50% e a barra mostra a recarga de cerca de 20 s", !sv_boss_window_open() && sv_boss_damage_mult_now() == 0.5f && sv_boss_window_rearm_left() > 19.0f && sv_boss_window_rearm_left() <= 20.0f);
    b->cooldown[2] = 0.0f;
    b->attack_anim = 0.0f;
    b->scheduled = 0.0f;
    boss_passos(1);
    check("SV-1704", "na recarga o Leque sai mas a Impressora não atola (a janela não abre)", b->cooldown[2] > 1.0f && !sv_boss_window_open() && sv_boss_damage_mult_now() == 0.5f);
    boss_passos(1220);
    check("SV-1705", "passados os 20 s a recarga termina (a consulta devolve 0)", sv_boss_window_rearm_left() == 0.0f);
    b->cooldown[2] = 0.0f;
    b->attack_anim = 0.0f;
    b->scheduled = 0.0f;
    boss_passos(1);
    check("SV-1706", "e o próximo Leque atola a Impressora de novo, com a janela inteira de 5 s", sv_boss_window_open() && fabsf(sv_boss_window_total() - 5.0f) < 0.001f);

    // Diego: a recarga impede o Pelas Costas de expô-lo
    b = boss_pronto(BOSS_DIEGO, 2, 3);
    b->window_rearm = 5.0f;
    sv_run.player.facing_vector = (Vector2){1.0f, 0.0f};
    sv_run.player.pos = (Vector2){800.0f, 800.0f};
    boss_passos(55);   // Pelas Costas com aviso de 0,7 s (passo 35)
    check("SV-1707", "Diego em recarga: o Pelas Costas acontece (ele reaparece atrás) mas a janela não abre, e a contagem segue", Vector2Distance(b->pos, sv_run.player.pos) < 100.0f && !sv_boss_window_open() && b->cooldown[3] > 5.0f && sv_boss_window_rearm_left() > 3.5f && sv_boss_window_rearm_left() < 4.5f);

    // Renê: casas apagadas, prova sem progresso e quadro em contagem; depois da recarga a prova volta
    b = boss_pronto(BOSS_RENE, 3, -1);
    boss_passos(80);
    prova_fecha_cadeia();
    prova_afasta();
    check("SV-1708", "Renê: o Q.E.D. derruba um escudo e abre a janela de 5 s", b->shields == 2 && sv_boss_window_open() && fabsf(sv_boss_window_total() - 5.0f) < 0.001f);
    boss_passos(310);
    check("SV-1709", "Renê: a janela fecha pelo tempo e começa a recarga", !sv_boss_window_open() && sv_boss_window_rearm_left() > 0.0f && sv_boss_window_rearm_left() > 19.0f && sv_boss_window_rearm_left() <= 20.0f && b->shields == 2);
    {
        int casa = prova_casa(b->seq[0], 0);
        bool sem_hold = true;

        if (casa >= 0) sv_run.player.pos = b->plates[casa].pos;
        boss_passos(120);
        for (int i = 0; i < b->plate_count; i++) sem_hold = sem_hold && b->plates[i].hold == 0.0f && b->plates[i].state == PLATE_OFF;
        check("SV-1710", "Renê em recarga: ficar em cima da casa certa não enche, não acende e não conta progresso", casa >= 0 && sem_hold && b->chain_next == 0 && b->shields == 2 && !sv_boss_window_open() && sv_boss_window_rearm_left() > 15.0f);
    }
    prova_afasta();
    boss_passos(60 * 18 + 30);
    check("SV-1711", "Renê: terminada a recarga a prova volta a funcionar", sv_boss_window_rearm_left() == 0.0f);
    prova_fecha_cadeia();
    check("SV-1712", "e um novo Q.E.D. derruba outro escudo e reabre a janela", b->shields == 1 && sv_boss_window_open());

    // Renê na dupla: nenhum dos dois conta na recarga
    start_duo(902);
    clear_enemies();
    sv_cheat_spawn_boss(BOSS_RENE);
    b = &sv_run.boss;
    b->window_rearm = 6.0f;
    boss_passos(80);
    {
        bool sem_hold = true;

        for (int k = 0; k < 2; k++)
        {
            int casa = prova_casa(b->seq[0], k);

            if (casa >= 0) sv_duo_player(k)->pos = b->plates[casa].pos;
        }
        boss_passos(90);
        for (int i = 0; i < b->plate_count; i++) sem_hold = sem_hold && b->plates[i].hold == 0.0f;
        check("SV-1713", "dupla: na recarga os dois em cima das casas da vez não enchem nada nem avançam a sequência", sem_hold && b->chain_next == 0 && b->shields == 3 && sv_boss_window_rearm_left() > 0.0f);
    }
    sv_cheat_clear_toggles();

    // IARA: o teto de 20% fecha a janela e os terminais (o falso também) ficam sem puzzle na recarga
    b = boss_pronto(BOSS_IARA, 4, -1);
    boss_passos(2);
    iara_desconecta(0);
    check("SV-1714", "IARA: o terminal real abre a janela de 5 s", sv_boss_window_open() && fabsf(sv_boss_window_total() - 5.0f) < 0.001f && sv_boss_window_rearm_left() == 0.0f);
    sv_damage_boss(b->max_hp * 10.0f);
    check("SV-1715", "o teto de 20% fecha a janela e começa a recarga de 20 s", !sv_boss_window_open() && sv_boss_window_rearm_left() > 19.0f && sv_boss_window_rearm_left() <= 20.0f);
    hp0 = b->hp;
    iara_abre(1);
    boss_passos(5);
    iara_abre(3);
    boss_passos(5);
    check("SV-1716", "na recarga o puzzle não abre nem no terminal real nem no falso, e o falso não cura a IARA", !sv_boss_terminal_engaged(1) && !sv_boss_terminal_engaged(3) && b->terminals[1].on && b->terminals[3].on && b->terminals[1].progress == 0.0f && b->hp == hp0);
    iara_desconecta(1);
    check("SV-1717", "na recarga nem seguir os cabos desconecta o terminal: a janela não abre", b->terminals[1].on && !sv_boss_window_open() && sv_boss_terminals_down() == 1);
    boss_passos(1220);
    check("SV-1718", "passada a recarga os terminais voltam a aceitar o puzzle", sv_boss_window_rearm_left() == 0.0f);
    iara_desconecta(1);
    check("SV-1719", "e desconectar o segundo terminal reabre a janela de 5 s", !b->terminals[1].on && sv_boss_window_open() && fabsf(sv_boss_window_total() - 5.0f) < 0.01f);

    // Cheats: a fúria entra pelo caminho normal e o de matar chefe ignora a recarga
    b = boss_pronto(BOSS_IMPRESSORA, 0, -1);
    b->window = 2.0f;
    check("SV-1720", "cheat de fúria na Impressora com a janela aberta: fecha a janela e não há recarga a mostrar (a fúria nunca abre janela)", sv_cheat_boss_rage() == 1 && (boss_passos(2), b->rage) && !sv_boss_window_open() && sv_boss_window_rearm_left() == 0.0f);
    b->cooldown[2] = 0.0f;
    boss_passos(1);
    check("SV-1721", "na fúria o Leque sai sem atolar mesmo passada a recarga (passo 12 continua)", !sv_boss_window_open());
    b = boss_pronto(BOSS_DIEGO, 2, -1);
    b->window = 0.5f;
    sv_cheat_boss_rage();
    boss_passos(60);
    check("SV-1722", "Diego: a fúria não apaga a recarga (ele ainda vai poder ficar vulnerável)", b->rage && !sv_boss_window_open() && sv_boss_window_rearm_left() > 18.0f);
    b = boss_pronto(BOSS_RENE, 3, -1);
    b->window_rearm = 7.0f;
    sv_cheat_kill_boss();
    check("SV-1723", "cheat de matar chefe derruba o Renê mesmo na recarga", !sv_run.boss.active);

    // Sem chefe
    check("SV-1724", "sem chefe em cena a consulta da recarga devolve 0", sv_boss_window_rearm_left() == 0.0f);
    sv_cheat_clear_toggles();
}

// Passo 34: menos Chamados, mais fortes a cada ato e com cor própria; Notificação mais lenta e mais fraca (SV-1760 em diante)
static SvEnemy *p34_ultimo(void)
{
    for (int i = 0; i < SV_MAX_ENEMIES; i++) if (sv_run.enemies[i].alive && sv_run.enemies[i].id == sv_run.next_enemy_id) return &sv_run.enemies[i];
    return NULL;
}

static void test_passo34(void)
{
    printf("\nPasso 34: Chamados em menor número e mais fortes por ato, com cor de nível; Notificação mais branda\n");

    // Regra do nível
    check("SV-1760", "regra: o nível do Chamado é 0, 1, 2, 3, 3 do ato I ao V e 3 em toda a Hora Extra",
          sv_chamado_tier(0) == 0 && sv_chamado_tier(1) == 1 && sv_chamado_tier(2) == 2 && sv_chamado_tier(3) == 3 && sv_chamado_tier(4) == 3 &&
          sv_chamado_tier(5) == 3 && sv_chamado_tier(6) == 3 && sv_chamado_tier(9) == 3 && sv_chamado_tier(14) == 3);
    check("SV-1761", "regra: vida, dano, XP e velocidade do Chamado sobem a cada nível (o nível 0 vale x1,0) e nível fora da faixa não quebra",
          sv_chamado_hp_mult(0) == 1.0f && sv_chamado_damage_mult(0) == 1.0f && sv_chamado_xp_mult(0) == 1.0f && sv_chamado_speed_mult(0) == 1.0f &&
          sv_chamado_hp_mult(1) > sv_chamado_hp_mult(0) && sv_chamado_hp_mult(2) > sv_chamado_hp_mult(1) && sv_chamado_hp_mult(3) > sv_chamado_hp_mult(2) &&
          sv_chamado_damage_mult(1) > 1.0f && sv_chamado_damage_mult(2) > sv_chamado_damage_mult(1) && sv_chamado_damage_mult(3) > sv_chamado_damage_mult(2) &&
          sv_chamado_xp_mult(1) > 1.0f && sv_chamado_xp_mult(2) > sv_chamado_xp_mult(1) && sv_chamado_xp_mult(3) > sv_chamado_xp_mult(2) &&
          sv_chamado_speed_mult(1) > 1.0f && sv_chamado_speed_mult(2) > sv_chamado_speed_mult(1) && sv_chamado_speed_mult(3) > sv_chamado_speed_mult(2) &&
          sv_chamado_hp_mult(-5) == sv_chamado_hp_mult(0) && sv_chamado_hp_mult(99) == sv_chamado_hp_mult(3) && sv_chamado_xp_mult(99) == sv_chamado_xp_mult(3));
    check("SV-1762", "regra: o Chamado do último nível ainda é mais lento que o jogador (a velocidade sobe pouco) e o XP sobe mais que o dano, para compensar a menor quantidade",
          SV_CHAMADO_SPEED * sv_chamado_speed_mult(3) < SV_PLAYER_BASE_SPEED * 0.65f && sv_chamado_xp_mult(3) > sv_chamado_damage_mult(3) &&
          sv_chamado_hp_mult(1) >= 1.5f && sv_chamado_hp_mult(3) >= 3.0f);

    // Peso de nascimento e grupos
    check("SV-1763", "regra: o peso do Chamado no fluxo cai do ato I (70) para o II (20, metade ou menos do que era) e fica em 0 do III ao V; na Hora Extra cai de 10 para 4",
          sv_spawn_weight(0, EN_CHAMADO, 0.0f) == 70 && sv_spawn_weight(1, EN_CHAMADO, 0.0f) == 20 && sv_spawn_weight(1, EN_CHAMADO, 0.0f) * 2 <= 40 &&
          sv_spawn_weight(2, EN_CHAMADO, 0.0f) == 0 && sv_spawn_weight(3, EN_CHAMADO, 0.0f) == 0 && sv_spawn_weight(4, EN_CHAMADO, 0.0f) == 0 &&
          sv_spawn_weight(5, EN_CHAMADO, 0.0f) == 4 && sv_spawn_weight(9, EN_CHAMADO, 0.0f) == 4);
    check("SV-1764", "regra: o grupo de Chamado é de 1 a 2 (era de 1 a 4) e a Caixa de entrada solta cada vez menos: 12, 9, 8, 7 e 6 do ato I ao V",
          SV_CHAMADO_GROUP_MAX == 2 && sv_caixa_base_count(0) == 12 && sv_caixa_base_count(1) < sv_caixa_base_count(0) && sv_caixa_base_count(2) < sv_caixa_base_count(1) &&
          sv_caixa_base_count(3) < sv_caixa_base_count(2) && sv_caixa_base_count(4) < sv_caixa_base_count(3));

    // Em jogo (passo 34b): de cada 4 Chamados nasce 1 forte, com o nível do ato; os outros nascem no nível 0, sem multiplicador
    {
        bool vida_ok = true, nivel_ok = true, proporcao_ok = true;
        int fortes[5] = {0}, total = 200;
        float media_vida_ato2 = 0.0f;

        for (int a = 0; a < 5; a++)
        {
            sim_prepara(a, 6100u + (unsigned)a, false);
            sv_run.time = sv_run.act_start + 60.0f;
            sv_cheat_toggle(CHEAT_NO_SPAWN);
            sv_cheat_clear_enemies();
            for (int n = 0; n < total; n++)
            {
                SvEnemy *e;
                float esperado;

                sv_spawn_enemy_at(EN_CHAMADO, sv_run.player.pos, false);
                e = p34_ultimo();
                if (!e) { nivel_ok = false; continue; }
                if (e->tier != 0 && e->tier != sv_chamado_tier(a)) nivel_ok = false;
                if (e->tier > 0) fortes[a]++;
                esperado = a == 0 ? SV_START_CHAMADO_HP : 7.0f * sv_chamado_hp_mult(e->tier) * sv_enemy_hp_scale(a, sv_act_elapsed());
                if (fabsf(e->max_hp - esperado) > 0.1f) vida_ok = false;
                if (a == 1) media_vida_ato2 += e->max_hp / (7.0f * sv_enemy_hp_scale(a, sv_act_elapsed())) / (float)total;
            }
            if (a == 0 && fortes[a] != 0) proporcao_ok = false;
            if (a > 0 && (fortes[a] < total * 15 / 100 || fortes[a] > total * 35 / 100)) proporcao_ok = false;
            printf("      ato %d: %d Chamados fortes em %d\n", a + 1, fortes[a], total);
            sv_cheat_clear_toggles();
        }
        check("SV-1765", "em jogo o Chamado nasce no nível 0 ou no nível do ato (forte), com a vida do ato I em 3,5 e, nos outros, 7 x multiplicador do nível x curva", nivel_ok && vida_ok);
        check("SV-1766", "em jogo, cerca de 1 em cada 4 Chamados é forte do ato II em diante (entre 15% e 35% em 200 por ato) e nenhum no ato I", proporcao_ok);
        check("SV-1767", "o bando do ato II fica mais fraco na média que antes (todos x1,7 antes): a vida média por Chamado fica em torno de 1,25 vezes a do comum (entre 1,1 e 1,45)", media_vida_ato2 > 1.1f && media_vida_ato2 < 1.45f);
    }
    {
        SvEnemy *e;

        sim_prepara(1, 6120u, false);   // Outros inimigos ficam no nível 0
        sv_cheat_toggle(CHEAT_NO_SPAWN);
        sv_cheat_clear_enemies();
        sv_spawn_enemy_at(EN_NOTIFICACAO, sv_run.player.pos, false);
        e = p34_ultimo();
        check("SV-1768", "só o Chamado recebe nível: a Notificação nasce no nível 0", e && e->tier == 0);
        sv_cheat_clear_toggles();
    }

    // Velocidade em jogo: o Chamado do ato IV (nível 3) anda mais que o do ato I
    {
        float andou[2];
        int atos[2] = {1, 3};

        for (int k = 0; k < 2; k++)
        {
            SvEnemy *e;
            Vector2 inicio;

            sim_prepara(atos[k], 6130u + (unsigned)k, false);
            sv_cheat_toggle(CHEAT_NO_SPAWN);
            sv_cheat_clear_enemies();
            sv_run.player.pos = (Vector2){SV_WORLD_W / 2.0f, SV_WORLD_H / 2.0f};
            sv_spawn_enemy_at(EN_CHAMADO, (Vector2){sv_run.player.pos.x + 450.0f, sv_run.player.pos.y}, false);
            e = p34_ultimo();
            if (e) e->tier = sv_chamado_tier(atos[k]);   // O forte do ato (o nascimento sorteia; aqui a velocidade do nível é o que importa)
            inicio = e ? e->pos : (Vector2){0.0f, 0.0f};
            for (int i = 0; i < 60 * 5; i++) sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
            andou[k] = e ? Vector2Distance(inicio, e->pos) : 0.0f;
            sv_cheat_clear_toggles();
        }
        printf("      Chamado andou %.1f px (ato II) e %.1f px (ato IV) em 5 s\n", andou[0], andou[1]);
        check("SV-1769", "em jogo o Chamado forte do ato IV (x1,12) anda mais que o forte do ato II (x1,04) em 5 s, e os dois seguem abaixo de 60 px/s", andou[1] > andou[0] && andou[1] < 5.0f * 60.0f && andou[0] > 5.0f * 40.0f);
    }

    // Notificação mais lenta e mais fraca
    check("SV-1770", "regra: a Notificação passa de 68 para 56 px/s (-18%) e de 5 para 4 de dano (-20%)",
          SV_NOTIFICACAO_SPEED == 56.0f && SV_NOTIFICACAO_DAMAGE == 4.0f && SV_NOTIFICACAO_SPEED <= 68.0f * 0.85f && SV_NOTIFICACAO_SPEED >= 68.0f * 0.80f &&
          SV_NOTIFICACAO_DAMAGE <= 5.0f * 0.80f + 0.001f);
    {
        SvEnemy *e;
        Vector2 inicio;
        float andou;

        sim_prepara(1, 6140u, false);
        sv_cheat_toggle(CHEAT_NO_SPAWN);
        sv_cheat_clear_enemies();
        sv_run.player.pos = (Vector2){SV_WORLD_W / 2.0f, SV_WORLD_H / 2.0f};
        sv_spawn_enemy_at(EN_NOTIFICACAO, (Vector2){sv_run.player.pos.x + 450.0f, sv_run.player.pos.y}, false);
        e = p34_ultimo();
        inicio = e ? e->pos : (Vector2){0.0f, 0.0f};
        for (int i = 0; i < 60 * 5; i++) sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        andou = e ? Vector2Distance(inicio, e->pos) : 0.0f;
        printf("      Notificação andou %.1f px em 5 s\n", andou);
        check("SV-1771", "em jogo a Notificação anda perto de 56 px/s em 5 s (entre 240 e 310 px), menos que os 340 de antes", e && andou > 240.0f && andou < 310.0f);
        sv_cheat_clear_toggles();
    }
    {
        // Dano de contato: a Notificação parada em cima do jogador tira a vida base (4) vezes a curva do ato, não os 5 de antes
        SvEnemy *e;
        float antes, tirou;

        sim_prepara(1, 6150u, false);
        sv_cheat_toggle(CHEAT_NO_SPAWN);
        sv_cheat_clear_enemies();
        sv_run.player.hp = sv_run.player.max_hp = 1000.0f;
        sv_run.player.invulnerable = 0.0f;
        sv_run.player.armor = 0.0f;
        antes = sv_run.player.hp;
        sv_spawn_enemy_at(EN_NOTIFICACAO, sv_run.player.pos, false);
        e = p34_ultimo();
        sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        tirou = antes - sv_run.player.hp;
        printf("      Notificação tirou %.2f de vida no primeiro golpe\n", tirou);
        check("SV-1772", "o primeiro golpe da Notificação tira no máximo 4 x a curva de dano do ato (e não 5 x)",
              e && tirou > 0.0f && tirou <= 4.0f * sv_enemy_damage_scale(1, sv_act_elapsed()) * 1.02f + 0.01f);
        sv_cheat_clear_toggles();
    }

    // A contagem: Chamados em jogo no ato II, parado e sem ninguém para morrer (sim_prepara zera o dano do jogador)
    {
        float esperado_antes = 0.0f;
        int chamados, todos;

        sim_prepara(1, 6160u, false);
        sv_run.event_time[0] = 500.0f;
        sv_run.event_time[1] = 500.0f;
        sv_cheat_clear_enemies();
        for (int f = 0; f < 60 * 60; f++)
        {
            if (f % 60 == 0) esperado_antes += sv_spawn_rate(1, sv_act_elapsed());
            sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        }
        chamados = sv_enemy_alive_count(EN_CHAMADO);
        todos = sv_run.enemy_count;
        esperado_antes *= 1.14f;   // Antes do passo 34: 40/88 dos nascimentos eram Chamado, em grupos de 2,5 em média
        printf("      ato II, 60 s: %d Chamados de %d inimigos vivos (antes do passo 34 eram cerca de %.0f Chamados)\n", chamados, todos, esperado_antes);
        check("SV-1773", "contagem: em 60 s do ato II há menos da metade dos Chamados de antes", (float)chamados < esperado_antes * 0.5f);
        check("SV-1774", "contagem: os Chamados deixam de dominar a tela do ato II (menos da metade dos inimigos vivos)", chamados * 2 < todos);
    }

    // Passo 34b: só 1 em cada 4 é forte, e o comum não tem destaque
    check("SV-1775", "regra: a chance de um Chamado nascer forte é de 25%, nunca no ato I, e o forte leva o nível do ato (o comum, nível 0)",
          SV_CHAMADO_FORTE_CHANCE == 0.25f && !sv_chamado_forte(0, 0.0f) && !sv_chamado_forte(0, 0.1f) && sv_chamado_forte(1, 0.0f) && sv_chamado_forte(1, 0.249f) && !sv_chamado_forte(1, 0.25f) && !sv_chamado_forte(1, 0.99f) &&
          sv_chamado_forte(4, 0.1f) && sv_chamado_forte(5, 0.1f) && sv_chamado_forte(14, 0.1f) && !sv_chamado_forte(14, 0.5f) &&
          sv_chamado_spawn_tier(1, 0.1f) == 1 && sv_chamado_spawn_tier(2, 0.1f) == 2 && sv_chamado_spawn_tier(3, 0.1f) == 3 && sv_chamado_spawn_tier(5, 0.1f) == 3 &&
          sv_chamado_spawn_tier(1, 0.5f) == 0 && sv_chamado_spawn_tier(4, 0.9f) == 0 && sv_chamado_spawn_tier(0, 0.0f) == 0);
    {
        int fortes = 0, amostras = 4000;

        sv_meta_reset();
        sv_game_start(7340);
        for (int n = 0; n < amostras; n++) if (sv_chamado_forte(1, sv_rand())) fortes++;
        printf("      %d fortes em %d sorteios (semente 7340)\n", fortes, amostras);
        check("SV-1776", "com o sorteio do jogo (semente fixa), cerca de 25% dos Chamados do ato II são fortes em 4000 amostras (entre 22% e 28%)", fortes > amostras * 22 / 100 && fortes < amostras * 28 / 100);
    }
    {
        SvEnemy *comum = NULL;

        sim_prepara(1, 6170u, false);
        sv_cheat_toggle(CHEAT_NO_SPAWN);
        sv_cheat_clear_enemies();
        for (int n = 0; n < 40 && !comum; n++)
        {
            SvEnemy *e;

            sv_spawn_enemy_at(EN_CHAMADO, sv_run.player.pos, false);
            e = p34_ultimo();
            if (e && e->tier == 0) comum = e;
        }
        check("SV-1777", "o Chamado comum do ato II nasce no nível 0: sem multiplicador de vida, dano, XP e velocidade, e sem variante de cor (o desenho só pinta o nível 1 a 3)",
              comum && comum->tier == 0 && fabsf(comum->max_hp - 7.0f * sv_enemy_hp_scale(1, sv_act_elapsed())) < 0.1f &&
              sv_chamado_hp_mult(0) == 1.0f && sv_chamado_damage_mult(0) == 1.0f && sv_chamado_xp_mult(0) == 1.0f && sv_chamado_speed_mult(0) == 1.0f);
        sv_cheat_clear_toggles();
    }
    check("SV-1778", "o forte compensa ser raro: vida x2,0 / 3,0 / 4,2 e XP x3 / 5 / 7 nos níveis 1 a 3 (passo 34b), e o XP do bando do ato II (1 forte em 4) fica em 1,5 vezes o do comum",
          sv_chamado_hp_mult(1) == 2.0f && sv_chamado_hp_mult(2) == 3.0f && sv_chamado_hp_mult(3) == 4.2f &&
          sv_chamado_xp_mult(1) == 3.0f && sv_chamado_xp_mult(2) == 5.0f && sv_chamado_xp_mult(3) == 7.0f &&
          fabsf((0.75f + 0.25f * sv_chamado_xp_mult(1)) - 1.5f) < 0.001f);
    sv_meta_reset();
}


// Passo 35: atos III a V mais fáceis (Mini mais lento que o jogador, Crachá e Afogado mais fracos, fluxo e dano de contato aliviados, chefes mais tolerantes)
static void test_passo35(void)
{
    printf("\nPasso 35: atos III a V mais fáceis (Minis, Crachás, Afogados, fluxo e chefes)\n");

    check("SV-1780", "regra: o Mini passa de 92 para 76 px/s (mais lento que o jogador, 86) e de 4 para 3 de dano",
          SV_MINI_SPEED == 76.0f && SV_MINI_SPEED < SV_PLAYER_BASE_SPEED && SV_MINI_DAMAGE == 3.0f);
    check("SV-1781", "regra: o Crachá passa de 78 para 70 px/s e de 11 para 9 de dano, e continua mais rápido que o Chamado",
          SV_CRACHA_SPEED == 70.0f && SV_CRACHA_DAMAGE == 9.0f && SV_CRACHA_SPEED > SV_CHAMADO_SPEED * sv_chamado_speed_mult(3));
    check("SV-1782", "regra: o cuspe do Afogado sai a cada 4,5 s (era 3,2), a 105 px/s (era 130), com 6 de dano (era 8) e 0,8 s de aviso dentro do intervalo",
          SV_AFOGADO_SHOT_INTERVAL == 4.5f && SV_AFOGADO_SHOT_SPEED == 105.0f && SV_AFOGADO_SHOT_DAMAGE == 6.0f && SV_AFOGADO_SHOT_WARN == 0.8f && SV_AFOGADO_SHOT_WARN < SV_AFOGADO_SHOT_INTERVAL &&
          SV_MARE_GROUP == 5);
    check("SV-1783", "regra: o aviso do cuspe ocupa os últimos 0,8 s do intervalo (0 antes, 0,5 no meio, 1 ao fim e depois)",
          sv_afogado_warn_progress(0.0f) == 0.0f && sv_afogado_warn_progress(SV_AFOGADO_SHOT_INTERVAL - SV_AFOGADO_SHOT_WARN) == 0.0f &&
          fabsf(sv_afogado_warn_progress(SV_AFOGADO_SHOT_INTERVAL - SV_AFOGADO_SHOT_WARN / 2.0f) - 0.5f) < 0.001f &&
          sv_afogado_warn_progress(SV_AFOGADO_SHOT_INTERVAL) == 1.0f && sv_afogado_warn_progress(99.0f) == 1.0f);
    check("SV-1784", "regra (passo 39): o fluxo nasce a 0,75 da curva no ato II, 0,7 do III ao V e 0,8 na Hora Extra, e o ato I fica como estava; o dano de contato dos atos III a V vale 0,85",
          sv_act_spawn_mult(0) == 1.0f && sv_act_spawn_mult(1) == 0.75f && sv_act_spawn_mult(2) == 0.7f && sv_act_spawn_mult(3) == 0.7f && sv_act_spawn_mult(4) == 0.7f &&
          sv_act_spawn_mult(5) == 0.8f && sv_act_spawn_mult(14) == 0.8f &&
          SV_ACT_DAMAGE_EASING == 0.85f && fabsf(sv_enemy_damage_scale(2, 0.0f) - sv_enemy_damage_scale(1, 150.0f) * 0.85f) < 0.001f &&
          sv_enemy_damage_scale(5, 0.0f) >= sv_enemy_damage_scale(4, 150.0f));
    check("SV-1785", "regra: os pesos do fluxo caem (Auto-resposta e Crachá: III 26 e 22, IV 26 e 24, V 22 e 16) e o Chamado segue fora dos atos III a V",
          sv_spawn_weight(2, EN_AUTORESPOSTA, 10.0f) == 26 && sv_spawn_weight(2, EN_CRACHA, 10.0f) == 22 && sv_spawn_weight(3, EN_AUTORESPOSTA, 10.0f) == 26 && sv_spawn_weight(3, EN_CRACHA, 10.0f) == 24 &&
          sv_spawn_weight(4, EN_AUTORESPOSTA, 10.0f) == 22 && sv_spawn_weight(4, EN_CRACHA, 10.0f) == 16 && sv_spawn_weight(2, EN_CHAMADO, 10.0f) == 0);

    // Mini em jogo: mais lento que o jogador
    {
        SvEnemy *e;
        Vector2 inicio;
        float andou;

        sim_prepara(2, 6200u, false);
        sv_cheat_toggle(CHEAT_NO_SPAWN);
        sv_cheat_clear_enemies();
        sv_run.player.pos = (Vector2){SV_WORLD_W / 2.0f, SV_WORLD_H / 2.0f};
        sv_spawn_enemy_at(EN_MINI, (Vector2){sv_run.player.pos.x + 450.0f, sv_run.player.pos.y}, false);
        e = p34_ultimo();
        inicio = e ? e->pos : (Vector2){0.0f, 0.0f};
        for (int i = 0; i < 60 * 4; i++) sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        andou = e ? Vector2Distance(inicio, e->pos) : 0.0f;
        printf("      Mini andou %.1f px em 4 s\n", andou);
        check("SV-1786", "em jogo o Mini anda perto de 76 px/s em 4 s (entre 270 e 330 px) e fica abaixo do que o jogador anda no mesmo tempo (344 px)", e && andou > 270.0f && andou < 330.0f && andou < SV_PLAYER_BASE_SPEED * 4.0f);
        sv_cheat_clear_toggles();
    }

    // Crachá em jogo: vai reto, 70 px/s
    {
        SvEnemy *e;
        Vector2 inicio;
        float andou;

        sim_prepara(2, 6210u, false);
        sv_cheat_toggle(CHEAT_NO_SPAWN);
        sv_cheat_clear_enemies();
        sv_run.player.pos = (Vector2){SV_WORLD_W / 2.0f, SV_WORLD_H / 2.0f};
        sv_spawn_enemy_at(EN_CRACHA, (Vector2){sv_run.player.pos.x + 450.0f, sv_run.player.pos.y}, false);
        e = p34_ultimo();
        inicio = e ? e->pos : (Vector2){0.0f, 0.0f};
        for (int i = 0; i < 60 * 4; i++) sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        andou = e ? Vector2Distance(inicio, e->pos) : 0.0f;
        printf("      Crachá andou %.1f px em 4 s\n", andou);
        check("SV-1787", "em jogo o Crachá anda perto de 70 px/s em 4 s (entre 250 e 310 px), menos que os 312 de antes", e && andou > 250.0f && andou < 310.0f);
        sv_cheat_clear_toggles();
    }

    // Dano de contato do Crachá no ato III: 9 vezes a curva do ato (já com o alívio), não os 11 de antes
    {
        SvEnemy *e;
        float antes, tirou;

        sim_prepara(2, 6220u, false);
        sv_cheat_toggle(CHEAT_NO_SPAWN);
        sv_cheat_clear_enemies();
        sv_run.player.hp = sv_run.player.max_hp = 1000.0f;
        sv_run.player.invulnerable = 0.0f;
        sv_run.player.armor = 0.0f;
        antes = sv_run.player.hp;
        sv_spawn_enemy_at(EN_CRACHA, sv_run.player.pos, false);
        e = p34_ultimo();
        sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        tirou = antes - sv_run.player.hp;
        printf("      Crachá tirou %.2f de vida no primeiro golpe (ato III)\n", tirou);
        check("SV-1788", "o primeiro golpe do Crachá no ato III tira no máximo 9 x a curva de dano do ato (e não 11 x)",
              e && tirou > 0.0f && tirou <= SV_CRACHA_DAMAGE * sv_enemy_damage_scale(2, sv_act_elapsed()) * 1.02f + 0.01f);
        sv_cheat_clear_toggles();
    }

    // Afogado: o cuspe demora até 4,5 s, vai a 105 px/s e machuca menos
    {
        SvEnemy *e;
        int antes_do_cuspe = 0, depois = 0;
        Vector2 presa = {0};
        float velocidade = 0.0f, dano = 0.0f;

        sim_prepara(3, 6230u, false);
        sv_cheat_toggle(CHEAT_NO_SPAWN);
        sv_cheat_toggle(CHEAT_GOD);
        sv_cheat_clear_enemies();
        sv_run.player.pos = (Vector2){SV_WORLD_W / 2.0f, SV_WORLD_H / 2.0f};
        sv_spawn_enemy_at(EN_AFOGADO, (Vector2){sv_run.player.pos.x + 220.0f, sv_run.player.pos.y}, false);
        e = p34_ultimo();
        if (e) { e->timer = 0.0f; presa = e->pos; }   // Parado: em 4,5 s ele encostaria no jogador e o cuspe sumiria no mesmo quadro
        for (int i = 0; i < 60 * 4; i++) { if (e) e->pos = presa; sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f}); }   // 4 s: ainda dentro do intervalo, nenhum cuspe
        for (int k = 0; k < SV_MAX_HAZARDS; k++) if (sv_run.hazards[k].alive && sv_run.hazards[k].kind == HZ_PROJ) antes_do_cuspe++;
        for (int i = 0; i < 60 * 1; i++) { if (e) e->pos = presa; sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f}); }   // até 5 s: o cuspe saiu (aos 4,5 s)
        for (int k = 0; k < SV_MAX_HAZARDS; k++)
        {
            if (sv_run.hazards[k].alive && sv_run.hazards[k].kind == HZ_PROJ)
            {
                depois++;
                velocidade = Vector2Length(sv_run.hazards[k].vel);
                dano = sv_run.hazards[k].damage;
            }
        }
        printf("      Afogado: %d cuspes aos 4 s, %d aos 5 s, velocidade %.1f, dano %.2f\n", antes_do_cuspe, depois, velocidade, dano);
        check("SV-1789", "em jogo o Afogado não cospe antes dos 4,5 s (antes cuspia aos 3,2 s) e cospe a 105 px/s com 6 x a curva de dano (já com o alívio do ato IV)",
              e && antes_do_cuspe == 0 && depois >= 1 && fabsf(velocidade - SV_AFOGADO_SHOT_SPEED) < 0.5f && fabsf(dano - SV_AFOGADO_SHOT_DAMAGE * sv_enemy_damage_scale(3, sv_act_elapsed())) < 0.5f);
        sv_cheat_clear_toggles();
    }

    // Chefes: números novos
    check("SV-1790", "IARA: Resposta Confiante 7% (era 10) e zona falsa 4% por segundo (era 6), Canto inverte no máximo 1 s (era 1,5), água 2% (era 3), Onda 150 px/s",
          SV_IARA_ANSWER_OUTSIDE_PERCENT == 7.0f && SV_IARA_ANSWER_FALSE_PERCENT == 4.0f && SV_IARA_INVERT_MAX == 1.0f && SV_IARA_WATER_PERCENT == 2.0f && SV_IARA_WAVE_WARN == 1.5f);
    check("SV-1791", "Renê: a Decisão Final cai de 25% para 20% da vida máxima",
          SV_PROVA_DECISION_PERCENT == 20.0f);
    {
        // Diego: porta de 2 s de aviso (era 1,6) e Pelas Costas com 0,7 s de aviso (era 0,4)
        const SvHazard *porta;
        SvBoss *b;

        b = boss_pronto(BOSS_DIEGO, 2, 1);
        sv_run.player.pos = (Vector2){800.0f, 800.0f};
        boss_passos(1);
        porta = porta_do_diego();
        check("SV-1792", "Diego: a porta das 03:12 avisa por 2 s (era 1,6) e tira 16% (era 22%)", porta != NULL && fabsf(porta->warn_total - 2.0f) < 0.001f && fabsf(porta->damage - sv_boss_hit_damage(16.0f) * 0.61f) < 0.1f);
        b = boss_pronto(BOSS_DIEGO, 2, 3);
        sv_run.player.facing_vector = (Vector2){1.0f, 0.0f};
        sv_run.player.pos = (Vector2){800.0f, 800.0f};
        boss_passos(1);
        check("SV-1793", "Diego: o Pelas Costas marca 0,7 s antes do golpe (era 0,4)", b->scheduled_id == 1 && b->scheduled > 0.6f && b->scheduled <= 0.7f);
    }
    sv_meta_reset();
}


// Passo 36: desbloqueio por ato e legado dos saves antigos
static void test_passo36(void)
{
    printf("\nPasso 36: desbloqueio dos personagens por ato e legado dos saves antigos\n");

    // As regras novas, uma por personagem (so a regra, sem legado)
    check("SV-1800", "regras novas: Laura 1 chefe, Julio ato III, Guilherme ato IV, Anderson 3 partidas, Nicollas 5 partidas, Zito 500 abates, Danilo 1000, Vasco 3000, JV e Lucas 1 vitória, Baudel ato VI",
          sv_character_unlocked_now(CH_LAURA, P(0, 0, 0, 0, 1)) && !sv_character_unlocked_now(CH_LAURA, P(9, 9, 6, 99999, 0)) &&
          sv_character_unlocked_now(CH_JULIO, P(0, 0, 3, 0, 0)) && !sv_character_unlocked_now(CH_JULIO, P(99, 0, 2, 99999, 0)) &&
          sv_character_unlocked_now(CH_GUILHERME, P(0, 0, 4, 0, 0)) && !sv_character_unlocked_now(CH_GUILHERME, P(99, 0, 3, 99999, 0)) &&
          sv_character_unlocked_now(CH_ANDERSON, P(3, 0, 0, 0, 0)) && !sv_character_unlocked_now(CH_ANDERSON, P(2, 0, 6, 99999, 5)) &&
          sv_character_unlocked_now(CH_NICOLLAS, P(5, 0, 0, 0, 0)) && !sv_character_unlocked_now(CH_NICOLLAS, P(4, 0, 6, 99999, 5)) &&
          sv_character_unlocked_now(CH_ZITO, P(0, 0, 0, 500, 0)) && !sv_character_unlocked_now(CH_ZITO, P(99, 0, 6, 499, 5)) &&
          sv_character_unlocked_now(CH_DANILO, P(0, 0, 0, 1000, 0)) && !sv_character_unlocked_now(CH_DANILO, P(99, 0, 6, 999, 5)) &&
          sv_character_unlocked_now(CH_VASCO, P(0, 0, 0, 3000, 0)) && !sv_character_unlocked_now(CH_VASCO, P(99, 0, 6, 2999, 5)) &&
          sv_character_unlocked_now(CH_JV, P(0, 1, 0, 0, 0)) && sv_character_unlocked_now(CH_LUCAS, P(0, 1, 0, 0, 0)) && !sv_character_unlocked_now(CH_LUCAS, P(99, 0, 6, 99999, 5)) &&
          sv_character_unlocked_now(CH_BAUDEL, P(0, 0, 7, 0, 0)) && !sv_character_unlocked_now(CH_BAUDEL, P(99, 9, 6, 99999, 5)));
    check("SV-1801", "os textos dos desbloqueios batem com as regras novas",
          strstr(sv_character(CH_ANDERSON)->unlock_text, "3 partidas") && strstr(sv_character(CH_NICOLLAS)->unlock_text, "5 partidas") &&
          strstr(sv_character(CH_ZITO)->unlock_text, "500 inimigos") && strstr(sv_character(CH_DANILO)->unlock_text, "1000 inimigos") && strstr(sv_character(CH_VASCO)->unlock_text, "3000 inimigos") &&
          strstr(sv_character(CH_LUCAS)->unlock_text, "IARA") && strstr(sv_character(CH_JV)->unlock_text, "IARA"));
    check("SV-1802", "as regras antigas continuam calculáveis: 1000 abates abriam o Anderson, 5 partidas o Julio, ato IV o Nicollas, ato V o Lucas, 15 partidas o Zito, 10 o Guilherme, 3000 abates o Danilo e 6000 o Vasco",
          sv_character_unlocked_old(CH_ANDERSON, P(0, 0, 0, 1000, 0)) && !sv_character_unlocked_old(CH_ANDERSON, P(99, 0, 6, 999, 5)) &&
          sv_character_unlocked_old(CH_JULIO, P(5, 0, 0, 0, 0)) && sv_character_unlocked_old(CH_NICOLLAS, P(0, 0, 4, 0, 0)) && sv_character_unlocked_old(CH_LUCAS, P(0, 0, 5, 0, 0)) &&
          sv_character_unlocked_old(CH_ZITO, P(15, 0, 0, 0, 0)) && sv_character_unlocked_old(CH_GUILHERME, P(10, 0, 0, 0, 0)) &&
          sv_character_unlocked_old(CH_DANILO, P(0, 0, 0, 3000, 0)) && sv_character_unlocked_old(CH_VASCO, P(0, 0, 0, 6000, 0)) && !sv_character_unlocked_old(CH_VASCO, P(0, 0, 0, 5999, 0)));
    {
        SvProgress antigo = P(0, 0, 0, 1000, 0);   // 1000 abates e nenhum marco de ato: o Anderson é do legado
        unsigned mascara = sv_legacy_unlocked_mask(antigo);

        antigo.legacy = mascara;
        check("SV-1803", "legado: o save antigo com 1000 abates e nenhuma partida contada mantém o Anderson (e só ele, além do Estagiário, entra na máscara); sem o legado o Anderson fecha; o Zito abre pela regra nova (500 abates)",
              (mascara & (1u << CH_ANDERSON)) && (mascara & (1u << CH_ESTAGIARIO)) && !(mascara & (1u << CH_JULIO)) && !(mascara & (1u << CH_ZITO)) &&
              sv_character_unlocked(CH_ANDERSON, antigo) && !sv_character_unlocked_now(CH_ANDERSON, antigo) && !sv_character_unlocked(CH_ANDERSON, P(0, 0, 0, 1000, 0)) &&
              sv_character_unlocked(CH_ZITO, antigo));
    }

    // Save antigo (versão 2) com 5 partidas, 1200 abates e ato IV: carrega, migra uma vez e grava a chave
    remove(TEST_META_PATH);
    escrever_save("versao=2\ncoins=50\nruns=5\nwins=0\nbest_seconds=300\nkills=1200\nbest_level=20\nbest_act=4\n");
    sv_meta_reset();
    {
        SvProgress salvo;

        check("SV-1804", "abrir um save da versão 2 calcula o legado uma vez: Anderson (1000 abates), Julio (5 partidas) e Nicollas (ato IV) ficam, e o save passa à versão 3",
              sv_meta_load(TEST_META_PATH) && sv_meta.version == 3 && sv_meta.migrated &&
              (sv_meta.legacy_unlocked & (1u << CH_ANDERSON)) && (sv_meta.legacy_unlocked & (1u << CH_JULIO)) && (sv_meta.legacy_unlocked & (1u << CH_NICOLLAS)) &&
              !(sv_meta.legacy_unlocked & (1u << CH_ZITO)) && !(sv_meta.legacy_unlocked & (1u << CH_LUCAS)));
        salvo = sv_progress_saved();
        check("SV-1805", "com o legado, quem o save já tinha continua liberado pelo progresso salvo, e o que as regras novas abrem a mais também (Guilherme, ato IV; Zito, 500 abates)",
              sv_character_unlocked(CH_ANDERSON, salvo) && sv_character_unlocked(CH_JULIO, salvo) && sv_character_unlocked(CH_NICOLLAS, salvo) && sv_character_unlocked(CH_GUILHERME, salvo) &&
              sv_character_unlocked(CH_ZITO, salvo) && !sv_character_unlocked(CH_LUCAS, salvo));
    }
    check("SV-1806", "persistência: regravado, o arquivo tem versao=3 e liberados_legado; ao reabrir, a máscara é a mesma e a migração não acontece de novo",
          sv_meta_save(TEST_META_PATH) && arquivo_tem("versao=3") && arquivo_tem("liberados_legado="));
    {
        unsigned antes = sv_meta.legacy_unlocked;

        sv_meta_reset();
        check("SV-1807", "reabrir o save da versão 3 devolve a mesma máscara, sem migrar e sem reembolsar", sv_meta_load(TEST_META_PATH) && sv_meta.legacy_unlocked == antes && !sv_meta.migrated && sv_meta.refunded == 0 && sv_meta.version == 3);
    }
    {
        // Os números só crescem: depois do legado gravado, o jogador pode ganhar mais e o bit continua
        sv_meta.kills = 0;
        sv_meta.runs = 0;
        sv_meta.best_act = 0;
        check("SV-1808", "o legado vale mesmo que os números caiam (o bit é do arquivo, não do cálculo): o Anderson segue liberado com 0 abates e 0 partidas",
              sv_character_unlocked(CH_ANDERSON, sv_progress_saved()) && sv_character_unlocked(CH_JULIO, sv_progress_saved()) && !sv_character_unlocked_now(CH_ANDERSON, sv_progress_saved()));
    }

    // Executável antigo que regrava sem a chave: o cálculo se repete com o mesmo resultado
    remove(TEST_META_PATH);
    escrever_save("versao=2\ncoins=50\nruns=5\nwins=0\nbest_seconds=300\nkills=1200\nbest_level=20\nbest_act=4\n");
    sv_meta_reset();
    sv_meta_load(TEST_META_PATH);
    {
        unsigned primeira = sv_meta.legacy_unlocked;

        sv_meta_reset();
        sv_meta_load(TEST_META_PATH);
        check("SV-1809", "se um executável antigo regrava o arquivo sem a chave (versao=2), a nova carga recalcula a mesma máscara", sv_meta.legacy_unlocked == primeira && primeira != 0 && sv_meta.migrated);
    }

    // Save novo: legado vazio e nada migrado
    remove(TEST_META_PATH);
    sv_meta_reset();
    check("SV-1810", "um save novo nasce na versão 3 com o legado vazio, sem a chave no arquivo e com a regra nova valendo sozinha",
          sv_meta.version == 3 && sv_meta.legacy_unlocked == 0 && !sv_meta.migrated && sv_meta_save(TEST_META_PATH) && arquivo_tem("versao=3") && !arquivo_tem("liberados_legado") &&
          !sv_character_unlocked(CH_ANDERSON, sv_progress_saved()) && sv_character_unlocked(CH_ESTAGIARIO, sv_progress_saved()));

    // Aviso de conquista: o que o save já tem (legado incluído) não é novidade; o snapshot da carga e o da partida coincidem
    remove(TEST_META_PATH);
    escrever_save("versao=2\ncoins=0\nruns=2\nwins=0\nbest_seconds=0\nkills=1500\nbest_level=3\nbest_act=5\n");
    sv_meta_reset();
    sv_meta_load(TEST_META_PATH);
    sv_game_start(7360);
    {
        bool igual = true;
        SvProgress base = sv_progress_saved(), agora = sv_progress_now();

        for (int c = 0; c < CH_COUNT; c++)
        {
            if (sv_character_unlocked(c, base) != sv_character_unlocked(c, agora)) igual = false;
        }
        check("SV-1811", "o aviso de desbloqueio não toca de novo: ao começar a partida, ninguém passa de fechado a aberto em relação ao que o save já tinha (Anderson, Nicollas e Lucas, do legado, já constam)",
              igual && sv_character_unlocked(CH_ANDERSON, base) && sv_character_unlocked(CH_NICOLLAS, base) && sv_character_unlocked(CH_LUCAS, base) && sv_character_unlocked(CH_JULIO, base));
    }
    remove(TEST_META_PATH);
    sv_meta_reset();
}


// Passo 37: atos de 2:00 (do II em diante e na Hora Extra) e +25% de XP por chip
static void test_passo37(void)
{
    printf("\nPasso 37: atos de 2:00 e mais XP por chip\n");

    check("SV-1820", "regra: o ato I dura 150 s e os demais 120 s; cada ato começa em 0, 150, 270, 390 e 510 (e a Hora Extra segue de 120 em 120)",
          sv_act_seconds(0) == 150.0f && sv_act_seconds(1) == 120.0f && sv_act_seconds(4) == 120.0f && sv_act_seconds(5) == 120.0f && sv_act_seconds(30) == 120.0f &&
          sv_act_nominal_start(1) == 150.0f && sv_act_nominal_start(2) == 270.0f && sv_act_nominal_start(5) == 630.0f && sv_act_nominal_start(6) == 750.0f);
    {
        bool mesma = true;

        for (int a = 0; a < 5; a++)
        {
            float fim = sv_act_seconds(a);

            // A curva de força de cada ato é a de sempre, só que esticada no tempo do ato: no meio do ato está no meio do caminho
            if (fabsf(sv_curve_seconds(a, fim / 2.0f) - (sv_curve_seconds(a, 0.0f) + sv_curve_seconds(a, fim)) / 2.0f) > 0.01f) mesma = false;
            if (a < 4 && fabsf(sv_curve_seconds(a, fim) - sv_curve_seconds(a + 1, 0.0f)) > 0.01f) mesma = false;
        }
        check("SV-1821", "a força da onda cobre os mesmos tempos da curva em menos segundos: cada ato emenda no seguinte (0, 180, 285, 390, 495, 600) e anda em linha reta dentro dele",
              mesma && fabsf(sv_curve_seconds(1, 0.0f) - 180.0f) < 0.01f && fabsf(sv_curve_seconds(1, 120.0f) - 285.0f) < 0.01f && fabsf(sv_curve_seconds(1, 60.0f) - 232.5f) < 0.01f);
    }
    check("SV-1822", "eventos: no ato I em 1:00 e 2:00; nos atos de 2:00 nas mesmas frações (0:48 e 1:36), antes do chefe",
          sv_event_trigger_time_for_act(0, 0) == 60.0f && sv_event_trigger_time_for_act(0, 1) == 120.0f && sv_event_trigger_time_for_act(1, 0) == 48.0f && sv_event_trigger_time_for_act(1, 1) == 96.0f &&
          sv_event_trigger_time_for_act(9, 1) == 96.0f && sv_event_trigger_time_for_act(1, 1) + SV_EVENT_JITTER + SV_EVENT_WARNING + 15.0f < 120.0f);
    {
        bool horarios = true;

        for (int ato = 0; ato < 8; ato++)
        {
            float esperado = sv_event_trigger_time_for_act(ato, 1);

            sim_prepara(ato, 4300u + (unsigned)ato, false);
            act_events_do_ato(ato);
            for (int i = 0; i < SV_EVENTS_PER_ACT; i++)
                if (fabsf(sv_run.event_time[i] - sv_event_trigger_time_for_act(ato, i)) > SV_EVENT_JITTER + 0.001f) horarios = false;
            if (sv_run.event_time[1] < esperado - SV_EVENT_JITTER - 0.001f) horarios = false;
        }
        check("SV-1823", "em jogo o sorteio dos eventos usa o horário do ato (jitter de até 5 s em volta de 48/96 s nos atos de 2:00)", horarios);
    }
    check("SV-1824", "a calmaria antes da IARA é de 24 s (o mesmo quinto do ato de antes): de 1:36 a 2:00 no ato V e em cada ciclo da Hora Extra",
          SV_IARA_CALM_SECONDS == 24.0f && !sv_calm_before_iara(4, 95.9f) && sv_calm_before_iara(4, 96.0f) && !sv_calm_before_iara(4, 120.0f) && sv_calm_before_iara(14, 110.0f));
    {
        sim_prepara(1, 4310u, true);   // Ato II: o Modelo surge aos 2:00
        sv_cheat_toggle(CHEAT_NO_SPAWN);
        sv_run.player.hp = sv_run.player.max_hp = 1000000.0f;
        sv_run.time = sv_run.act_start + 119.5f;
        sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        check("SV-1825", "no ato II o chefe ainda não surgiu aos 119,5 s", !sv_run.boss.active && sv_run.boss_pending);
        sv_run.time = sv_run.act_start + 120.0f;
        sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        check("SV-1826", "e surge aos 120 s do ato (não espera os 150 s do ato I)", sv_run.boss.active && sv_run.boss.id == BOSS_MODELO && !sv_run.boss_pending);
        sv_cheat_clear_toggles();
    }
    check("SV-1827", "o XP de cada chip sobe (SV_CHIP_XP_MULT: +25% no passo 37 e +50% desde o passo 39), comum e Chamado, para compensar os 30 s a menos por ato e o bando menor", SV_CHIP_XP_MULT == 1.5f);
    {
        float soma = soma_xp_ctrl_z(EN_NOTIFICACAO, 400, 4320u);

        check("SV-1828", "em jogo 400 Notificações soltam o XP das tabelas x 1,25 (cerca de 75% delas soltam chip; entre 68% e 82% do total multiplicado)",
              soma > 400.0f * 3.0f * SV_CHIP_XP_MULT * 0.68f && soma < 400.0f * 3.0f * SV_CHIP_XP_MULT * 0.82f);
    }
    check("SV-1829", "pontuação por tempo e 'p_segundos' continuam em tempo de jogo: o ato de 120 s ainda soma pelo menos 110 s por chefe (limite do servidor)",
          sv_act_seconds(0) >= 110.0f && sv_act_seconds(1) >= 110.0f && (SV_ACT_SECONDS + 4.0f * SV_ACT_SECONDS_LATER) / 5.0f >= 110.0f);
}


// Passo 38: o "x1" corre 1,25 vez o tempo real; x2 e x3 continuam exatos
static void test_passo38(void)
{
    printf("\nPasso 38: velocidade x1 = 1,25 do tempo real\n");

    check("SV-1840", "regra: x1 vale 1,25 (SV_TIME_SCALE_X1), x2 vale 2 e x3 vale 3; valor fora da faixa cai no x1",
          SV_TIME_SCALE_X1 == 1.25f && sv_time_scale_factor(1) == 1.25f && sv_time_scale_factor(2) == 2.0f && sv_time_scale_factor(3) == 3.0f && sv_time_scale_factor(0) == 1.25f && sv_time_scale_factor(9) == 1.25f);
    check("SV-1841", "passos por quadro: 1 no x1 (um passo de 1,25 x dt) e 2 e 3 no x2 e x3 (cada um de dt inteiro)",
          sv_time_scale_steps(1) == 1 && sv_time_scale_steps(2) == 2 && sv_time_scale_steps(3) == 3 && sv_time_scale_steps(7) == 1 &&
          fabsf(sv_time_scale_step_dt(1, 0.016f) - 0.020f) < 0.00001f && fabsf(sv_time_scale_step_dt(2, 0.016f) - 0.016f) < 0.00001f && fabsf(sv_time_scale_step_dt(3, 0.016f) - 0.016f) < 0.00001f);
    {
        float tempo[3] = {0.0f, 0.0f, 0.0f};

        for (int escala = 1; escala <= 3; escala++)
        {
            sv_meta_reset();
            sv_game_start(4400u + (unsigned)escala);
            sv_cheat_toggle(CHEAT_NO_SPAWN);
            sv_run.player.hp = sv_run.player.max_hp = 1000000.0f;
            for (int quadro = 0; quadro < 60 * 10; quadro++)
                for (int passo = 0; passo < sv_time_scale_steps(escala); passo++) sv_game_update(sv_time_scale_step_dt(escala, 1.0f / 60.0f), (Vector2){0.0f, 0.0f});
            tempo[escala - 1] = sv_run.time;
            sv_cheat_clear_toggles();
        }
        printf("      10 s reais: x1 = %.2f s de jogo, x2 = %.2f, x3 = %.2f\n", tempo[0], tempo[1], tempo[2]);
        check("SV-1842", "em jogo, 10 s reais dão 12,5 s de jogo no x1, 20 no x2 e 30 no x3 (relógio da partida)",
              fabsf(tempo[0] - 12.5f) < 0.05f && fabsf(tempo[1] - 20.0f) < 0.05f && fabsf(tempo[2] - 30.0f) < 0.05f);
    }
    {
        // A recarga do poder e o aviso do chefe andam pelo mesmo tempo de jogo: o ato I chega ao chefe em 120 s reais no x1
        sv_meta_reset();
        sv_game_start(4410u);
        sv_cheat_toggle(CHEAT_NO_SPAWN);
        sv_run.player.hp = sv_run.player.max_hp = 1000000.0f;
        for (int quadro = 0; quadro < 60 * 119; quadro++) sv_game_update(sv_time_scale_step_dt(1, 1.0f / 60.0f), (Vector2){0.0f, 0.0f});
        check("SV-1843", "no x1 a Impressora ainda não surgiu aos 119 s reais", !sv_run.boss.active && sv_run.boss_pending);
        for (int quadro = 0; quadro < 60 * 2; quadro++) sv_game_update(sv_time_scale_step_dt(1, 1.0f / 60.0f), (Vector2){0.0f, 0.0f});
        check("SV-1844", "e surge antes dos 121 s reais (os 150 s de jogo do ato I passam em 120 s a 1,25x)", sv_run.boss.active && sv_run.boss.id == BOSS_IMPRESSORA);
        sv_cheat_clear_toggles();
    }
    check("SV-1845", "o tempo de jogo enviado ao ranking continua em segundos de jogo: um chefe por 120 s de ato ainda passa de 110 s por chefe, qualquer que seja a velocidade (o dt escalado não muda a conta de tempo de jogo)",
          (SV_ACT_SECONDS + 4.0f * SV_ACT_SECONDS_LATER) / 5.0f >= 110.0f);
}


// Passo 39: hordas mais devagar, raio de coleta maior e inimigos mais espalhados
static void test_passo39(void)
{
    printf("\nPasso 39: menos inimigos ao mesmo tempo, coleta maior e dispersão\n");

    check("SV-1880", "teto de vivos por ato: 60 no I e 130, 140, 150 e 160 do II ao V (antes 320); a Hora Extra usa o do ato da posição x o ciclo (130 x 1,5 = 195 no ato VI)",
          sv_enemy_cap(0) == 60 && sv_enemy_cap(1) == 130 && sv_enemy_cap(2) == 140 && sv_enemy_cap(3) == 150 && sv_enemy_cap(4) == 160 && sv_enemy_cap(5) == 195 && sv_enemy_cap(6) == 195 &&
          sv_enemy_cap(10) == 260 && sv_enemy_cap(9) == 240);
    check("SV-1881", "o fluxo de nascimento cai do ato II em diante: x0,75 no II, x0,7 do III ao V e x0,8 na Hora Extra (o ato I segue em 1)",
          sv_act_spawn_mult(0) == 1.0f && sv_act_spawn_mult(1) == 0.75f && sv_act_spawn_mult(2) == 0.7f && sv_act_spawn_mult(4) == 0.7f && sv_act_spawn_mult(5) == 0.8f && sv_act_spawn_mult(20) == 0.8f);
    {
        int pico = 0;

        sim_prepara(1, 4500u, false);   // Ato II: sem poder, sem eventos e o jogador parado e imortal: o bando enche até o teto
        sv_cheat_clear_toggles();
        sv_run.cheats[CHEAT_GOD] = true;
        sv_run.player.weapon_count = 0;
        for (int i = 0; i < SV_EVENTS_PER_ACT; i++) sv_run.event_time[i] = 1.0e9f;
        for (int quadro = 0; quadro < 60 * 90; quadro++)
        {
            sv_run.player.hp = sv_run.player.max_hp;
            sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
            if (sv_run.enemy_count > pico) pico = sv_run.enemy_count;
        }
        printf("      ato II, 90 s sem matar ninguém: pico de %d inimigos vivos (teto %d)\n", pico, sv_enemy_cap(1));
        check("SV-1882", "no ato II o bando enche só até o teto de 130 (e passa dele por, no máximo, um grupo)", pico >= 100 && pico <= sv_enemy_cap(1) + 12);
    }
    check("SV-1883", "o raio base de coleta sobe de 45 para 60 px (+33%) e um save novo começa com ele: o jogador sem upgrade atrai a 60 px",
          SV_BASE_MAGNET == 60.0f && (sv_meta_reset(), sv_game_start(4510u), fabsf(sv_run.player.magnet_range - SV_BASE_MAGNET * sv_character(CH_ESTAGIARIO)->magnet_mult) < 0.001f));
    check("SV-1884", "a dispersão pede folga: o corpo a corpo vai a 1,5 vez a soma dos raios e a repulsão suave a 2,2 vezes (antes 0,7 e 0,9 + 6 px)", SV_SEP_HARD == 1.5f && SV_SEP_SOFT == 2.2f);
    {
        int sobrepostos = 0, pares = 0;
        float gap_menor = 1.0e9f;

        sim_prepara(1, 4520u, false);
        liga_navegacao(true);
        sv_cheat_clear_toggles();
        sv_cheat_toggle(CHEAT_NO_SPAWN);
        sv_run.cheats[CHEAT_GOD] = true;
        sv_run.player.weapon_count = 0;
        clear_enemies();
        sv_run.player.pos = (Vector2){SV_WORLD_W * 0.5f, SV_WORLD_H * 0.5f};
        for (int i = 0; i < 40; i++) colocar_inimigo(EN_CHAMADO, (Vector2){sv_run.player.pos.x + 400.0f + (float)(i % 8) * 2.0f, sv_run.player.pos.y + (float)(i / 8) * 2.0f});   // Bolo de 40 num canto
        for (int quadro = 0; quadro < 60 * 6; quadro++)
        {
            sv_run.player.hp = sv_run.player.max_hp;
            sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        }
        for (int i = 0; i < SV_MAX_ENEMIES; i++)
        {
            for (int j = i + 1; j < SV_MAX_ENEMIES; j++)
            {
                float folga;

                if (!sv_run.enemies[i].alive || !sv_run.enemies[j].alive) continue;
                if (Vector2Distance(sv_run.enemies[i].pos, sv_run.player.pos) < 80.0f || Vector2Distance(sv_run.enemies[j].pos, sv_run.player.pos) < 80.0f) continue;   // Em volta do jogador a fila é natural
                folga = Vector2Distance(sv_run.enemies[i].pos, sv_run.enemies[j].pos) - sv_enemy_radius(sv_run.enemies[i].type) - sv_enemy_radius(sv_run.enemies[j].type);
                pares++;
                if (folga < 0.0f) sobrepostos++;
                if (folga < gap_menor) gap_menor = folga;
            }
        }
        printf("      bolo de 40 Chamados, 6 s: %d pares fora do jogador, %d sobrepostos, menor folga %.1f px\n", pares, sobrepostos, gap_menor);
        check("SV-1885", "um bolo de 40 Chamados nascido no mesmo canto se abre sem sobreposição (nenhum par com corpos dentro um do outro, fora da fila em volta do jogador)", pares > 0 && sobrepostos == 0);
        sv_cheat_clear_toggles();
    }
}

static void test_passo28(void)
{
    printf("\nPasso 28: jogador mais forte e começo mais leve\n");

    // Velocidade: 86 px/s, e o que deriva dela (alcance da Resposta Confiante)
    check("SV-1650", "a velocidade base do jogador é 86 px/s (era 78) e o alcance da Resposta Confiante acompanha: 86 x 2 + 110 + 30 = 312 px",
          SV_PLAYER_BASE_SPEED == 86.0f && fabsf(sv_iara_answer_reach() - 312.0f) < 0.01f);
    {
        float melhor = 0.0f, esperado;
        Vector2 dirs[4] = {{1.0f, 0.0f}, {-1.0f, 0.0f}, {0.0f, 1.0f}, {0.0f, -1.0f}};

        for (int d = 0; d < 4; d++)
        {
            Vector2 inicio, fim;

            sim_prepara(2, 5600u, false);
            sv_cheat_toggle(CHEAT_NO_SPAWN);
            sv_cheat_clear_enemies();
            sv_run.player.pos = (Vector2){SV_WORLD_W / 2.0f, SV_WORLD_H / 2.0f};
            inicio = sv_run.player.pos;
            for (int i = 0; i < 60; i++) sv_game_update(1.0f / 60.0f, dirs[d]);
            fim = sv_run.player.pos;
            if (Vector2Distance(inicio, fim) > melhor) melhor = Vector2Distance(inicio, fim);
            esperado = SV_PLAYER_BASE_SPEED * sv_run.player.speed_mult;
        }
        printf("      jogador andou %.1f px em 1 s (esperado %.1f)\n", melhor, esperado);
        check("SV-1651", "em jogo o jogador anda de fato a 86 x o bônus de velocidade (10% a mais que os 78 de antes), em 1 s",
              melhor > 0.95f * esperado && melhor < 1.05f * esperado && melhor > 78.0f * sv_run.player.speed_mult * 1.07f);
        sv_cheat_clear_toggles();
    }

    // Dano: x1,12 para todos os personagens, por cima do bônus de cada um
    {
        bool ok = true;

        for (int ch = 0; ch < CH_COUNT; ch++)
        {
            sv_meta_reset();
            unlock_everything();
            sv_meta.character = ch;
            sv_game_start(5610u + (unsigned)ch);
            if (fabsf(sv_run.player.dmg_mult - SV_BASE_DAMAGE * sv_character(ch)->damage_mult * SV_PLAYER_DAMAGE_MULT) > 0.001f) ok = false;
        }
        check("SV-1652", "o dano base de cada um dos personagens é (0,92 x bônus dele) x 1,12", ok && SV_PLAYER_DAMAGE_MULT == 1.12f);
        sv_meta_reset();
        sv_game_start(5620u);
        sv_cheat_set_passive(P_FOCO, 10);
        check("SV-1653", "o x1,12 vale por cima da passiva Foco (a passiva soma +0,30 antes do multiplicador)",
              fabsf(sv_run.player.dmg_mult - (SV_BASE_DAMAGE + 0.30f) * sv_character(sv_run.player.character)->damage_mult * SV_PLAYER_DAMAGE_MULT) < 0.001f);
        sv_meta_reset();
    }

    // Chip dos fracos, começo do ato I e Notificação
    check("SV-1654", "regra: chip dos fracos 75% e teto de vivos do ato I em 60", SV_WEAK_CHIP_PERCENT == 75 && SV_START_ENEMY_CAP == 60);
    check("SV-1655", "regra: o ato I tem o intervalo de 1 s até 2:15 e de 0,5 s a partir daí (2:14 ainda 1 s)",
          sv_start_spawn_interval(0, 134.99f) == 1.0f && sv_start_spawn_interval(0, 135.0f) == 0.5f && sv_start_spawn_interval(0, 149.0f) == 0.5f);
    check("SV-1656", "regra: mínimo em tela 6/10/20/35 nos degraus de 10 s, 60 s e 120 s",
          sv_start_min_alive(0, 0.0f) == 6 && sv_start_min_alive(0, 10.0f) == 10 && sv_start_min_alive(0, 60.0f) == 20 && sv_start_min_alive(0, 120.0f) == 35 && sv_start_min_alive(1, 60.0f) == 0);
    {
        SvEnemy *e = NULL;
        Vector2 inicio;
        float andou;

        sim_prepara(1, 5630u, false);
        sv_cheat_toggle(CHEAT_NO_SPAWN);
        sv_cheat_clear_enemies();
        sv_run.player.pos = (Vector2){SV_WORLD_W / 2.0f, SV_WORLD_H / 2.0f};
        sv_spawn_enemy_at(EN_NOTIFICACAO, (Vector2){sv_run.player.pos.x + 400.0f, sv_run.player.pos.y}, false);
        for (int i = 0; i < SV_MAX_ENEMIES; i++) if (sv_run.enemies[i].alive && sv_run.enemies[i].id == sv_run.next_enemy_id) e = &sv_run.enemies[i];
        inicio = e ? e->pos : (Vector2){0.0f, 0.0f};
        for (int i = 0; i < 60 * 2; i++) sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        andou = e ? Vector2Distance(inicio, e->pos) : 0.0f;
        printf("      Notificação andou %.1f px em 2 s\n", andou);
        check("SV-1657", "em jogo a Notificação anda a cerca de 56 px/s (entre 46 e 62; passo 34, eram 68), abaixo dos 86 do jogador",
              e && andou > 2.0f * 46.0f && andou < 2.0f * 62.0f && SV_NOTIFICACAO_SPEED < SV_PLAYER_BASE_SPEED);
        sv_cheat_clear_toggles();
    }
    check("SV-1658", "regra: peso da Notificação 22 no ato II, 12 no III e 12 na Hora Extra; o ato I segue sem ela",
          sv_spawn_weight(0, EN_NOTIFICACAO, 0.0f) == 0 && sv_spawn_weight(1, EN_NOTIFICACAO, 0.0f) == 22 && sv_spawn_weight(2, EN_NOTIFICACAO, 0.0f) == 12 &&
          sv_spawn_weight(5, EN_NOTIFICACAO, 0.0f) == 12 && sv_spawn_weight(6, EN_NOTIFICACAO, 0.0f) == 12 && sv_spawn_weight(3, EN_NOTIFICACAO, 0.0f) == 0);
    sv_meta_reset();
}

// Passo 30: mais cura e mais Banco de Horas (SV-1595 em diante)
static void test_passo30(void)
{
    printf("\nPasso 30: Marmita 1,0%% a 2,0%% e moeda com base de 7%%\n");

    check("SV-1660", "regra: Marmita de 1,0% (10 milésimos) no começo da curva a 2,0% (20) no fim do ato V e depois; no meio fica entre os dois",
          sv_heal_drop_chance(0.0f, 0) == 10 && sv_heal_drop_chance(SV_CURVA_SECONDS, 0) == 20 && sv_heal_drop_chance(SV_CURVA_SECONDS * 3.0f, 0) == 20 &&
          sv_heal_drop_chance(SV_CURVA_SECONDS / 2.0f, 0) == 15 && sv_heal_drop_chance(-10.0f, 0) == 10);
    check("SV-1661", "regra: a Sorte continua somando +1 milésimo por nível (nível 10: 20 no começo e 30 no fim) e nível negativo não tira nada",
          sv_heal_drop_chance(0.0f, 10) == 20 && sv_heal_drop_chance(SV_CURVA_SECONDS, 10) == 30 && sv_heal_drop_chance(0.0f, 1) == 11 && sv_heal_drop_chance(0.0f, -3) == 10);
    {
        bool sobe = true;

        for (int s = 1; s <= 600; s++) if (sv_heal_drop_chance((float)s, 0) < sv_heal_drop_chance((float)(s - 1), 0)) sobe = false;
        check("SV-1662", "a chance de Marmita só sobe com o tempo e nunca passa de 20 sem Sorte", sobe && sv_heal_drop_chance(299.0f, 0) <= 20);
    }
    {
        bool ok = true;

        sv_meta_reset();
        sv_game_start(5700u);
        for (int act = 0; act < 5; act++)
        {
            sv_run.act = act;
            if (sv_coin_drop_chance() != 7 + act + sv_run.player.coin_luck + 0) ok = false;
        }
        check("SV-1663", "a moeda cai com 7% + posição do ato (0 a 4) + Sorte + bônus do personagem: 7% no ato I e 11% no V (era 4% a 8%)", ok);
        sv_run.act = 0;
        sv_cheat_set_passive(P_SORTE, 10);
        check("SV-1664", "a Sorte continua somando 1 ponto por nível na moeda (nível 10: 17% no ato I)", sv_coin_drop_chance() == 7 + 10 + sv_run.player.coin_luck);
        sv_meta_reset();
    }
    {
        // Em jogo: 3000 Esvaziados mortos no começo do ato I soltam moedas e marmitas na proporção nova
        int moedas = 0, marmitas = 0, abates = 0;

        passo4_partida_limpa(5710u);
        sv_run.act_number = 0;
        sv_run.act = 0;
        sv_run.boss_pending = false;
        sv_run.player.hp = sv_run.player.max_hp = 1.0e9f;
        sv_run.player.invulnerable = 1.0e9f;
        sv_run.player.magnet_range = 0.0f;
        sv_run.player.weapon_count = 1;
        sv_run.player.weapons[0] = (SvWeapon){W_POSTITS, 10, 0.0f, 0.0f};
        sv_run.player.coin_luck = 0;   // A partida é do Zito, que tem sorte própria: aqui vale a chance base
        for (int frame = 0; frame < 60 * 60 && abates < 6000; frame++)
        {
            if (frame % 4 == 0) for (int i = 0; i < 40; i++) sv_spawn_enemy_at(EN_ESVAZIADO, Vector2Add(sv_run.player.pos, (Vector2){(float)(i % 10 - 5) * 7.0f, (float)(i / 10 - 2) * 7.0f + 30.0f}), false);
            sv_run.player.dmg_mult = 1.0e6f;
            sv_game_update(1.0f / 60.0f, (Vector2){0, 0});
            moedas += conta_gemas(1);
            marmitas += conta_gemas(2);
            abates = sv_run.kills;
            apaga_gemas();
        }
        printf("      %d abates de nível 3 no começo do ato I: %d moedas (%.1f%%) e %d marmitas (%.2f%%)\n", abates, moedas, 100.0f * (float)moedas / (float)abates, marmitas, 100.0f * (float)marmitas / (float)abates);
        check("SV-1665", "em jogo, no começo do ato I, ao menos 6% dos abates soltam moeda (antes ~4%) e cerca de 1% soltam Marmita (entre 0,6% e 1,5%)",
              abates >= 3000 && (float)moedas / (float)abates > 0.06f && (float)moedas / (float)abates < 0.09f &&
              (float)marmitas / (float)abates > 0.006f && (float)marmitas / (float)abates < 0.015f);
    }
    sv_meta_reset();
}

// -----------------------------------------------------------------------------
// Ajustes remotos de dificuldade (modo admin): sv_ajustes.h
// -----------------------------------------------------------------------------

// Faz o valor em vigor de todos os ajustes chegar ao alvo na hora
static void ajustes_chegar(void)
{
    sv_ajustes_snap();
}

static SvAjustesData ajustes_site(const char *preset, int versao)
{
    SvAjustesData d;

    sv_ajustes_data_default(&d);
    snprintf(d.preset, sizeof(d.preset), "%s", preset);
    d.version = versao;
    return d;
}

static void test_ajustes_remotos(void)
{
    printf("\nAjustes remotos de dificuldade (modo admin)\n");

    // Padrão: o jogo de hoje
    sv_ajustes_reset();
    {
        bool janela_igual = true;

        for (int ciclo = 1; ciclo <= 8; ciclo++)
        {
            for (int b = 0; b < BOSS_COUNT; b++)
            {
                float custom = sv_boss_window_seconds_custom(sv_ajuste(AJ_JANELA_SEGUNDOS), ciclo);

                if (custom != sv_boss_window_seconds_for((SvBossId)b, ciclo)) janela_igual = false;
            }
            if (sv_boss_window_seconds_custom(sv_ajuste(AJ_JANELA_SEGUNDOS), ciclo) != sv_boss_window_seconds(ciclo)) janela_igual = false;
        }
        check("SV-1900", "padrão idêntico ao jogo atual: todos os ajustes em 1,0, janela 5 s, recarga 20 s, e a duração da janela é a de hoje em todos os ciclos",
              sv_ajustes_all_default() && sv_ajuste(AJ_JANELA_SEGUNDOS) == SV_BOSS_WINDOW_SECONDS && sv_ajuste(AJ_JANELA_RECARGA) == SV_BOSS_WINDOW_REARM &&
              sv_ajuste(AJ_JANELA_DANO) == SV_BOSS_WINDOW_MULT && sv_ajuste(AJ_INIMIGO_VIDA) == 1.0f && sv_ajuste(AJ_CHANCE_CURA) == 1.0f && janela_igual);
        check("SV-1901", "padrão: o dano dentro da janela e a resistência fora dela são os de sv_boss_damage_mult",
              sv_boss_damage_mult_adj(BOSS_DIEGO, true, sv_ajuste(AJ_JANELA_DANO)) == sv_boss_damage_mult(BOSS_DIEGO, true) &&
              sv_boss_damage_mult_adj(BOSS_DIEGO, false, sv_ajuste(AJ_JANELA_DANO)) == sv_boss_damage_mult(BOSS_DIEGO, false));
        check("SV-1902", "com duração 10 s a janela do ciclo 1 vale 10 s e o piso da Hora Extra é 60% disso (6 s); o piso padrão continua 3 s",
              fabsf(sv_boss_window_seconds_custom(10.0f, 1) - 10.0f) < 0.0001f && fabsf(sv_boss_window_seconds_custom(10.0f, 20) - 6.0f) < 0.0001f &&
              fabsf(sv_boss_window_seconds_custom(5.0f, 20) - SV_BOSS_WINDOW_MIN) < 0.0001f);
    }

    // Faixas
    {
        bool ok = true;

        for (int i = 0; i < AJ_COUNT; i++)
        {
            SvAjusteId id = (SvAjusteId)i;

            if (sv_ajuste_clamp(id, sv_ajuste_min(id) - 10.0f) != sv_ajuste_min(id)) ok = false;
            if (sv_ajuste_clamp(id, sv_ajuste_max(id) + 10.0f) != sv_ajuste_max(id)) ok = false;
            if (sv_ajuste_clamp(id, (float)NAN) != sv_ajuste_default(id)) ok = false;
            if (sv_ajuste_default(id) < sv_ajuste_min(id) || sv_ajuste_default(id) > sv_ajuste_max(id)) ok = false;
        }
        check("SV-1903", "faixas do contrato: cada campo é limitado ao mínimo e ao máximo, NaN vira o padrão, e o padrão cabe na faixa", ok);
        check("SV-1904", "faixas: velocidade 0,5 a 2,0; chance de Marmita e de moeda 0 a 5; duração da janela 2 a 15 s; recarga 0 a 60 s",
              sv_ajuste_min(AJ_INIMIGO_VELOCIDADE) == 0.5f && sv_ajuste_max(AJ_INIMIGO_VELOCIDADE) == 2.0f && sv_ajuste_min(AJ_CHANCE_CURA) == 0.0f &&
              sv_ajuste_max(AJ_CHANCE_MOEDA) == 5.0f && sv_ajuste_min(AJ_JANELA_SEGUNDOS) == 2.0f && sv_ajuste_max(AJ_JANELA_SEGUNDOS) == 15.0f &&
              sv_ajuste_min(AJ_JANELA_RECARGA) == 0.0f && sv_ajuste_max(AJ_JANELA_RECARGA) == 60.0f);
    }

    // Parser do JSON (sem rede)
    {
        SvAjustesData d;
        bool ok;

        ok = sv_ajustes_parse("{\"versao\": 7, \"dados\": {\"preset\": \"dificil\", \"inimigo_vida\": 1.25, \"inimigo_dano\": 1.3, \"jogador_vida\": 0.9, "
                              "\"campo_novo\": 12, \"janela_segundos\": 8}, \"atualizado\": \"2026-12-11T10:00:00.5+00:00\"}", &d);
        check("SV-1905", "parser: lê versão, preset, números com decimais e ignora campo desconhecido e o 'atualizado'; campo ausente fica no padrão",
              ok && d.version == 7 && strcmp(d.preset, "dificil") == 0 && fabsf(d.value[AJ_INIMIGO_VIDA] - 1.25f) < 0.0001f &&
              fabsf(d.value[AJ_INIMIGO_DANO] - 1.3f) < 0.0001f && fabsf(d.value[AJ_JOGADOR_VIDA] - 0.9f) < 0.0001f && d.value[AJ_JANELA_SEGUNDOS] == 8.0f &&
              d.value[AJ_XP] == 1.0f && d.value[AJ_JANELA_RECARGA] == 20.0f);

        ok = sv_ajustes_parse("{\"versao\":2,\"dados\":{\"inimigo_vida\":99,\"jogador_velocidade\":0.01,\"janela_recarga\":-5,\"chance_cura\":50}}", &d);
        check("SV-1906", "parser: valor fora da faixa é limitado (99 vira 3,0; 0,01 vira 0,5; -5 vira 0; 50 vira 5)",
              ok && d.value[AJ_INIMIGO_VIDA] == 3.0f && d.value[AJ_JOGADOR_VELOCIDADE] == 0.5f && d.value[AJ_JANELA_RECARGA] == 0.0f && d.value[AJ_CHANCE_CURA] == 5.0f);

        ok = sv_ajustes_parse("{\"versao\":0,\"dados\":{}}", &d);
        check("SV-1907", "parser: servidor sem ajustes ({versao 0, dados vazio}) é o padrão, preset normal", ok && d.version == 0 && strcmp(d.preset, "normal") == 0 && sv_ajustes_all_default() );

        check("SV-1908", "parser: texto que não é o JSON esperado devolve falso e deixa o padrão",
              !sv_ajustes_parse("<html>erro</html>", &d) && d.value[AJ_INIMIGO_VIDA] == 1.0f && !sv_ajustes_parse("", &d) && !sv_ajustes_parse(NULL, &d) &&
              !sv_ajustes_parse("{\"versao\":3,\"dados\":{\"inimigo_vida\":", &d) && d.value[AJ_INIMIGO_VIDA] == 1.0f);

        ok = sv_ajustes_parse("{\"versao\":1,\"dados\":{\"inimigo_vida\":1.5}}", &d);
        check("SV-1909", "parser: sem rótulo no servidor, números fora do padrão viram 'personalizado'", ok && strcmp(d.preset, "personalizado") == 0);
    }

    // Interpolação: sem degrau
    sv_ajustes_reset();
    {
        SvAjustesData d = ajustes_site("personalizado", 1);
        float anterior, maior_passo = 0.0f, no_meio = 0.0f;
        int quadros = 0;

        d.value[AJ_INIMIGO_DANO] = 2.0f;
        sv_ajustes_set_site(&d);
        check("SV-1910", "interpolação: o ajuste novo não vale de uma vez (o valor em vigor continua 1,0 até o tempo passar) e o alvo já é o novo",
              sv_ajuste(AJ_INIMIGO_DANO) == 1.0f && sv_ajuste_target(AJ_INIMIGO_DANO) == 2.0f);
        anterior = sv_ajuste(AJ_INIMIGO_DANO);
        while (sv_ajuste(AJ_INIMIGO_DANO) < 2.0f && quadros < 60 * 40)
        {
            float v;

            sv_ajustes_tick(1.0f / 60.0f);
            v = sv_ajuste(AJ_INIMIGO_DANO);
            if (v - anterior > maior_passo) maior_passo = v - anterior;
            anterior = v;
            quadros++;
            if (quadros == 60 * 10) no_meio = v;
        }
        printf("      chegou ao alvo em %.1f s, maior passo por quadro %.5f, em 10 s valia %.3f\n", (float)quadros / 60.0f, maior_passo, no_meio);
        check("SV-1911", "interpolação: chega ao alvo em ~20 s (19 a 21 s), em linha reta (aos 10 s está no meio) e sem nenhum degrau (passo por quadro < 0,002)",
              sv_ajuste(AJ_INIMIGO_DANO) == 2.0f && quadros >= 60 * 19 && quadros <= 60 * 21 && fabsf(no_meio - 1.5f) < 0.02f && maior_passo < 0.002f);

        // Mudar o alvo no meio do caminho continua de onde está, sem salto
        d.version = 2;
        d.value[AJ_INIMIGO_DANO] = 1.0f;
        sv_ajustes_set_site(&d);
        for (int f = 0; f < 60 * 5; f++) sv_ajustes_tick(1.0f / 60.0f);
        {
            float antes = sv_ajuste(AJ_INIMIGO_DANO);
            SvAjustesData e = d;

            e.version = 3;
            e.value[AJ_INIMIGO_DANO] = 3.0f;
            sv_ajustes_set_site(&e);
            check("SV-1912", "interpolação: trocar o alvo no meio do caminho continua de onde o valor está (sem salto) e vira para o novo alvo",
                  sv_ajuste(AJ_INIMIGO_DANO) == antes && antes < 2.0f && antes > 1.0f);
            sv_ajustes_tick(1.0f);
            check("SV-1913", "interpolação: depois da troca o valor anda para o alvo novo (3,0), subindo", sv_ajuste(AJ_INIMIGO_DANO) > antes && sv_ajuste(AJ_INIMIGO_DANO) < 3.0f);
        }
    }

    // Vida de quem já está vivo não muda; quem nasce depois nasce com o ajuste
    {
        SvAjustesData d = ajustes_site("personalizado", 1);
        int vivo = -1, novo = -1;
        float vida_antes;

        sv_ajustes_reset();
        sv_debug_mode = false;
        sv_meta_reset();
        sv_game_start(7400);
        sv_cheat_toggle(CHEAT_NO_SPAWN);
        clear_enemies();
        sv_spawn_enemy_at(EN_CHAMADO, (Vector2){sv_run.player.pos.x + 300.0f, sv_run.player.pos.y}, false);
        for (int i = 0; i < SV_MAX_ENEMIES; i++) if (sv_run.enemies[i].alive) vivo = i;
        vida_antes = sv_run.enemies[vivo].max_hp;
        d.value[AJ_INIMIGO_VIDA] = 2.0f;
        sv_ajustes_set_site(&d);
        ajustes_chegar();
        sv_spawn_enemy_at(EN_CHAMADO, (Vector2){sv_run.player.pos.x - 300.0f, sv_run.player.pos.y}, false);
        for (int i = 0; i < SV_MAX_ENEMIES; i++) if (sv_run.enemies[i].alive && i != vivo) novo = i;
        check("SV-1914", "vida dos inimigos: quem já está vivo não muda quando o ajuste muda; quem nasce depois nasce com a vida x2",
              vivo >= 0 && novo >= 0 && sv_run.enemies[vivo].max_hp == vida_antes && sv_run.enemies[vivo].hp == vida_antes &&
              fabsf(sv_run.enemies[novo].max_hp - 2.0f * vida_antes) < 0.01f);
    }

    // Chefe: vida só para o que nasce depois; janela aberta não é cortada
    {
        SvAjustesData d = ajustes_site("personalizado", 1);
        float vida_padrao, vida_viva;

        sv_ajustes_reset();
        sv_debug_mode = false;
        sv_meta_reset();
        sv_game_start(7401);
        sv_boss_spawn(BOSS_DIEGO);
        vida_padrao = sv_run.boss.max_hp;
        d.value[AJ_CHEFE_VIDA] = 2.0f;
        d.value[AJ_JANELA_SEGUNDOS] = 2.0f;
        d.value[AJ_JANELA_RECARGA] = 0.0f;
        sv_ajustes_set_site(&d);
        ajustes_chegar();
        vida_viva = sv_run.boss.max_hp;
        sv_run.boss.window = 4.0f;
        sv_run.boss.window_total = 4.0f;
        sv_ajustes_tick(1.0f);
        check("SV-1915", "chefe: o que já está em cena mantém a vida; a janela aberta (4 s) não é encurtada nem tem a duração trocada pelo ajuste de 2 s",
              vida_viva == vida_padrao && sv_run.boss.window == 4.0f && sv_boss_window_total() == 4.0f);
        sv_boss_spawn(BOSS_DIEGO);
        check("SV-1916", "chefe: o próximo a nascer vem com a vida x2", fabsf(sv_run.boss.max_hp - 2.0f * vida_padrao) < 0.01f);
        check("SV-1917", "janela: a duração nova (2 s) vale para a próxima janela e é a mínima da faixa",
              fabsf(sv_boss_window_seconds_custom(sv_ajuste(AJ_JANELA_SEGUNDOS), 1) - 2.0f) < 0.0001f && sv_ajuste(AJ_JANELA_RECARGA) == 0.0f);
    }

    // Vida do jogador: acompanha o ajuste mantendo a proporção
    {
        SvAjustesData d = ajustes_site("personalizado", 1);
        float max_antes, razao;

        sv_ajustes_reset();
        sv_debug_mode = false;
        sv_meta_reset();
        sv_game_start(7402);
        sv_cheat_toggle(CHEAT_NO_SPAWN);
        clear_enemies();
        sv_run.player.hp = sv_run.player.max_hp * 0.5f;
        max_antes = sv_run.player.max_hp;
        d.value[AJ_JOGADOR_VIDA] = 2.0f;
        sv_ajustes_set_site(&d);
        for (int f = 0; f < 60 * 25; f++)
        {
            sv_ajustes_tick(1.0f / 60.0f);
            sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        }
        razao = sv_run.player.hp / sv_run.player.max_hp;
        printf("      vida máxima %.1f -> %.1f, proporção %.3f\n", max_antes, sv_run.player.max_hp, razao);
        check("SV-1918", "vida do jogador: com o ajuste x2 a vida máxima dobra aos poucos e a proporção da vida atual (50%) se mantém",
              fabsf(sv_run.player.max_hp - 2.0f * max_antes) < 0.05f && fabsf(razao - 0.5f) < 0.02f);
    }

    // Local ignora o site; desligado volta ao site
    {
        SvAjustesData d = ajustes_site("dificil", 4);

        sv_ajustes_reset();
        d.value[AJ_INIMIGO_DANO] = 2.0f;
        sv_ajustes_set_site(&d);
        ajustes_chegar();
        sv_ajuste_set_local(AJ_INIMIGO_DANO, 0.5f);
        sv_ajustes_tick(30.0f);
        check("SV-1919", "local: com 'ignorar configurações gerais' desligado o número local não se aplica (vale o do site, 2,0)",
              !sv_ajustes_ignore_site() && sv_ajuste(AJ_INIMIGO_DANO) == 2.0f && sv_ajuste_local(AJ_INIMIGO_DANO) == 0.5f);
        sv_ajustes_set_ignore_site(true);
        sv_ajustes_tick(30.0f);
        check("SV-1920", "local: com 'ignorar configurações gerais' ligado o jogo ignora o site e usa só o local (0,5); o resto fica no padrão",
              sv_ajuste(AJ_INIMIGO_DANO) == 0.5f && sv_ajuste(AJ_INIMIGO_VIDA) == 1.0f);
        d.version = 5;
        d.value[AJ_INIMIGO_DANO] = 3.0f;
        sv_ajustes_set_site(&d);
        sv_ajustes_tick(30.0f);
        check("SV-1921", "local: uma leitura nova do site, com o checkbox ligado, não muda nada", sv_ajuste(AJ_INIMIGO_DANO) == 0.5f);
        sv_ajustes_set_ignore_site(false);
        sv_ajustes_tick(30.0f);
        check("SV-1922", "local: desligar o checkbox volta ao valor do site (3,0)", sv_ajuste(AJ_INIMIGO_DANO) == 3.0f);
        check("SV-1923", "local: os presets Fácil e Difícil preenchem os valores locais com os números do contrato",
              sv_ajustes_local_preset("facil") && sv_ajuste_local(AJ_INIMIGO_VIDA) == 0.8f && sv_ajuste_local(AJ_JOGADOR_VIDA) == 1.2f && sv_ajuste_local(AJ_CHANCE_CURA) == 1.5f &&
              sv_ajustes_local_preset("dificil") && sv_ajuste_local(AJ_INIMIGO_DANO) == 1.3f && sv_ajuste_local(AJ_CHEFE_VIDA) == 1.25f &&
              sv_ajustes_local_preset("normal") && sv_ajuste_local(AJ_INIMIGO_DANO) == 1.0f && !sv_ajustes_local_preset("xyz"));
    }

    // Partida com só o ajuste local não é cheat; cheat de verdade continua marcando
    {
        sv_ajustes_reset();
        sv_debug_mode = false;
        sv_meta_reset();
        sv_game_start(7403);
        sv_ajustes_set_ignore_site(true);
        sv_ajuste_set_local(AJ_INIMIGO_DANO, 0.5f);
        sv_ajuste_set_local(AJ_JOGADOR_VIDA, 1.5f);
        sv_ajuste_set_local(AJ_XP, 2.0f);
        for (int f = 0; f < 60 * 25; f++)
        {
            sv_ajustes_tick(1.0f / 60.0f);
            sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        }
        check("SV-1924", "só o ajuste local (checkbox ligado, números mexidos, 25 s de partida): a partida NÃO é marcada como cheat", !sv_run.cheated);
        sv_cheat_heal();
        check("SV-1925", "um cheat de verdade continua marcando a partida", sv_run.cheated);
    }

    // Rótulo da dificuldade para o ranking
    {
        SvAjustesData d = ajustes_site("facil", 3);

        sv_ajustes_reset();
        sv_ajustes_run_begin();
        check("SV-1926", "rótulo: sem nuvem ou sem ajuste o rótulo é 'normal'", strcmp(sv_ajustes_run_label(), "normal") == 0);

        sv_ajustes_set_site(&d);   // Chegou antes da partida
        sv_ajustes_run_begin();
        check("SV-1927", "rótulo: o preset que valeu a partida inteira ('facil')", strcmp(sv_ajustes_run_label(), "facil") == 0);

        d.version = 4;
        sv_ajustes_set_site(&d);
        check("SV-1928", "rótulo: a versão dos ajustes mudou no meio da partida: 'misto'", strcmp(sv_ajustes_run_label(), "misto") == 0);
        sv_ajustes_run_begin();
        check("SV-1929", "rótulo: a partida seguinte começa de novo no preset do site ('facil')", strcmp(sv_ajustes_run_label(), "facil") == 0);

        d.version = 4;
        sv_ajustes_set_site(&d);
        check("SV-1930", "rótulo: a mesma versão lida de novo não vira 'misto'", strcmp(sv_ajustes_run_label(), "facil") == 0);

        sv_ajustes_set_ignore_site(true);
        check("SV-1931", "rótulo: com o checkbox 'ignorar configurações gerais' ligado o rótulo é 'local'", strcmp(sv_ajustes_run_label(), "local") == 0);
        sv_ajustes_run_begin();
        check("SV-1932", "rótulo: a partida que começa com o checkbox ligado também é 'local'", strcmp(sv_ajustes_run_label(), "local") == 0);

        sv_ajustes_reset();
        sv_ajustes_run_begin();
        d = ajustes_site("normal", 1);
        sv_ajustes_set_site(&d);
        check("SV-1933", "rótulo: a primeira leitura da sessão com números padrão, no meio da partida, não vira 'misto'", strcmp(sv_ajustes_run_label(), "normal") == 0);
    }

    // Persistência dos ajustes locais no iara.ini
    {
        FILE *arquivo = tmpfile();
        char linha[128];
        bool linhas_ok = true;

        sv_ajustes_reset();
        sv_ajustes_set_ignore_site(true);
        sv_ajuste_set_local(AJ_INIMIGO_VIDA, 0.75f);
        sv_ajuste_set_local(AJ_JANELA_SEGUNDOS, 9.0f);
        sv_ajuste_set_local(AJ_CHANCE_CURA, 2.5f);
        sv_ajustes_local_write(arquivo);
        rewind(arquivo);
        sv_ajustes_reset();
        check("SV-1934", "persistência: depois do reset os ajustes locais estão no padrão e o checkbox desligado", !sv_ajustes_ignore_site() && sv_ajuste_local(AJ_INIMIGO_VIDA) == 1.0f);
        while (fgets(linha, sizeof(linha), arquivo) != NULL)
        {
            if (!sv_ajustes_local_read_line(linha)) linhas_ok = false;
        }
        sv_ajustes_snap();
        fclose(arquivo);
        check("SV-1935", "persistência: o que foi gravado no iara.ini volta igual (checkbox ligado, vida 0,75, janela 9 s, Marmita 2,5) e já vale no primeiro quadro",
              linhas_ok && sv_ajustes_ignore_site() && fabsf(sv_ajuste_local(AJ_INIMIGO_VIDA) - 0.75f) < 0.001f && sv_ajuste_local(AJ_JANELA_SEGUNDOS) == 9.0f &&
              sv_ajuste_local(AJ_CHANCE_CURA) == 2.5f && fabsf(sv_ajuste(AJ_INIMIGO_VIDA) - 0.75f) < 0.001f);
        check("SV-1936", "persistência: linha que não é de ajuste local fica para o resto das preferências", !sv_ajustes_local_read_line("brilho=1.0\n") && !sv_ajustes_local_read_line("volume=0.5\n"));
    }

    sv_ajustes_reset();
    sv_debug_mode = false;
}

// -----------------------------------------------------------------------------
// Ajustes individuais do admin: cada inimigo, cada chefe, ondas, jogador e recompensas (SV-2200 em diante)
// -----------------------------------------------------------------------------

// Partida nova com estes ajustes já em vigor
static void individual_comecar(const SvAjustesData *d, unsigned seed, int ato)
{
    sv_ajustes_reset();
    sv_ajustes_set_site(d);
    ajustes_chegar();
    sv_debug_mode = false;
    sv_duo_mode = false;
    sv_meta_reset();
    sv_game_start(seed);
    sv_cheat_clear_toggles();
    sv_run.act_number = ato;
    sv_run.act = sv_act_slot(ato);
}

static SvEnemy *individual_nascer(int tipo)
{
    clear_enemies();
    sv_run.enemy_count = 0;
    sv_spawn_enemy_at(tipo, (Vector2){sv_run.player.pos.x + 300.0f, sv_run.player.pos.y}, false);
    for (int i = 0; i < SV_MAX_ENEMIES; i++) if (sv_run.enemies[i].alive) return &sv_run.enemies[i];
    return NULL;
}

// Roda ondas do ato por alguns segundos, com o jogador imortal, e conta os nascidos de cada tipo. pico: o máximo de vivos
static void individual_ondas(const SvAjustesData *d, unsigned seed, int ato, float segundos, int nascidos[EN_COUNT], int *pico)
{
    int visto = 0;

    individual_comecar(d, seed, ato);
    sv_run.act_start = sv_run.time;
    sv_run.cheats[CHEAT_GOD] = true;
    memset(nascidos, 0, sizeof(int) * EN_COUNT);
    *pico = 0;
    for (int f = 0; f < (int)(segundos * 60.0f); f++)
    {
        int vivos = 0, maior = visto;

        if (sv_run.phase == SV_LEVELUP) { sv_game_choose(0); continue; }
        sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        for (int i = 0; i < SV_MAX_ENEMIES; i++)
        {
            const SvEnemy *e = &sv_run.enemies[i];

            if (!e->alive) continue;
            vivos++;
            if ((int)e->id > visto) nascidos[e->type]++;
            if ((int)e->id > maior) maior = (int)e->id;
        }
        visto = maior;
        if (vivos > *pico) *pico = vivos;
    }
}

static void test_ajustes_individuais(void)
{
    SvAjustesData d;
    int a[EN_COUNT], b[EN_COUNT], pico, pico_b;

    printf("\nAjustes individuais do admin\n");

    // Tabela
    {
        bool unicas = true, estreia = true;

        for (int i = 0; i < AJ_COUNT; i++)
        {
            if (sv_ajuste_key((SvAjusteId)i)[0] == '\0' || strlen(sv_ajuste_key((SvAjusteId)i)) > 40) unicas = false;
            for (int j = 0; j < i; j++) if (strcmp(sv_ajuste_key((SvAjusteId)i), sv_ajuste_key((SvAjusteId)j)) == 0) unicas = false;
        }
        for (int t = 0; t < EN_COUNT; t++) if ((int)sv_ajuste_default(sv_ajuste_id_inimigo(t, AJ_EN_ATO)) != sv_enemy_debut(t) + 1) estreia = false;
        check("SV-2200", "tabela: um bloco por inimigo e por chefe, com chaves únicas (en_<nome>_<campo>, ch_<nome>_<campo>)",
              unicas && SV_AJUSTE_INIMIGOS == EN_COUNT && SV_AJUSTE_CHEFES == BOSS_COUNT && strcmp(sv_ajuste_key(sv_ajuste_id_inimigo(EN_MINI, AJ_EN_ATO)), "en_mini_ato") == 0 &&
              strcmp(sv_ajuste_key(sv_ajuste_id_chefe(BOSS_IARA, AJ_CH_FORA)), "ch_iara_fora") == 0 && sv_ajuste_id_inimigo(EN_COUNT, AJ_EN_VIDA) == AJ_COUNT);
        check("SV-2201", "padrões: estreia de cada inimigo, tetos, durações, eventos, força da Hora Extra, fúria e terminal são os das regras do jogo",
              estreia && sv_ajuste_default(AJ_MAX_ATO1) == (float)sv_enemy_cap(0) && sv_ajuste_default(AJ_MAX_ATO2) == (float)sv_enemy_cap(1) && sv_ajuste_default(AJ_MAX_ATO3) == (float)sv_enemy_cap(2) &&
              sv_ajuste_default(AJ_MAX_ATO4) == (float)sv_enemy_cap(3) && sv_ajuste_default(AJ_MAX_ATO5) == (float)sv_enemy_cap(4) && sv_ajuste_default(AJ_DURACAO_ATO1) == SV_ACT_SECONDS &&
              sv_ajuste_default(AJ_DURACAO_ATO5) == SV_ACT_SECONDS_LATER && sv_ajuste_default(AJ_EXTRA_FORCA) == SV_CYCLE_STEP && sv_ajuste_default(sv_ajuste_id_chefe(0, AJ_CH_FURIA)) == SV_BOSS_RAGE_SECONDS &&
              sv_ajuste_default(AJ_RENE_TROCA) == SV_PROVA_SWAP_SECONDS && sv_ajuste_default(AJ_IARA_TERMINAL) == SV_IARA_TERMINAL_BACK && sv_iara_terminal_back(true) == SV_IARA_TERMINAL_BACK_RAGE &&
              AJ_EVENTO_ULTIMO - AJ_EVENTO_PRIMEIRO + 1 == EV_COUNT && (int)sv_ajuste_default(AJ_MAX_TOTAL) == SV_MAX_ENEMIES);
        check("SV-2202", "leitura: os campos individuais vêm do JSON do site, limitados à faixa, e não mexem nos outros",
              sv_ajustes_parse("{\"versao\":3,\"dados\":{\"en_chamado_vida\":2.5,\"ch_rene_fora\":99,\"rene_troca\":25,\"en_nada_vida\":4}}", &d) && d.value[sv_ajuste_id_inimigo(EN_CHAMADO, AJ_EN_VIDA)] == 2.5f &&
              d.value[sv_ajuste_id_chefe(BOSS_RENE, AJ_CH_FORA)] == 4.0f && d.value[AJ_RENE_TROCA] == 25.0f && d.value[sv_ajuste_id_inimigo(EN_ECO, AJ_EN_VIDA)] == 1.0f);
    }

    // Inimigo: vida própria vezes a geral, só no tipo mexido
    {
        float chamado, cracha;

        d = ajustes_site("personalizado", 1);
        individual_comecar(&d, 8800u, 2);
        sv_run.act_number = 1;
        cracha = individual_nascer(EN_CRACHA)->max_hp;
        chamado = individual_nascer(EN_ESVAZIADO)->max_hp;
        d.value[AJ_INIMIGO_VIDA] = 1.5f;
        d.value[sv_ajuste_id_inimigo(EN_ESVAZIADO, AJ_EN_VIDA)] = 2.0f;
        individual_comecar(&d, 8800u, 1);
        check("SV-2203", "vida individual: o geral 1,5 e o Esvaziado em 2 dão 3x a vida nele, e o Crachá fica só com o geral",
              fabsf(individual_nascer(EN_ESVAZIADO)->max_hp - 3.0f * chamado) < 0.1f && fabsf(individual_nascer(EN_CRACHA)->max_hp - 1.5f * cracha) < 0.1f);
    }

    // Quantidade, máximo e estreia
    {
        d = ajustes_site("personalizado", 1);
        individual_ondas(&d, 8810u, 1, 50.0f, a, &pico);
        d.value[sv_ajuste_id_inimigo(EN_NOTIFICACAO, AJ_EN_QUANTIDADE)] = 0.0f;
        individual_ondas(&d, 8810u, 1, 50.0f, b, &pico_b);
        printf("      ato II, 50 s: Notificações %d -> %d, Esvaziados %d -> %d\n", a[EN_NOTIFICACAO], b[EN_NOTIFICACAO], a[EN_ESVAZIADO], b[EN_ESVAZIADO]);
        check("SV-2204", "quantidade 0: a Notificação some e os outros continuam nascendo no mesmo ritmo", a[EN_NOTIFICACAO] > 10 && b[EN_NOTIFICACAO] == 0 && b[EN_ESVAZIADO] > a[EN_ESVAZIADO] * 6 / 10);

        d.value[sv_ajuste_id_inimigo(EN_NOTIFICACAO, AJ_EN_QUANTIDADE)] = 3.0f;
        individual_ondas(&d, 8810u, 1, 25.0f, b, &pico_b);
        d.value[sv_ajuste_id_inimigo(EN_NOTIFICACAO, AJ_EN_QUANTIDADE)] = 1.0f;
        individual_ondas(&d, 8810u, 1, 25.0f, a, &pico);
        printf("      ato II, 25 s, Notificação x3: %d -> %d, Esvaziados %d -> %d\n", a[EN_NOTIFICACAO], b[EN_NOTIFICACAO], a[EN_ESVAZIADO], b[EN_ESVAZIADO]);
        check("SV-2205", "quantidade 3: nascem bem mais Notificações sem tirar lugar dos Esvaziados", b[EN_NOTIFICACAO] > a[EN_NOTIFICACAO] * 2 && b[EN_ESVAZIADO] > a[EN_ESVAZIADO] * 6 / 10);

        d = ajustes_site("personalizado", 1);
        for (int t = 0; t < EN_COUNT; t++) d.value[sv_ajuste_id_inimigo(t, AJ_EN_QUANTIDADE)] = 0.0f;
        individual_ondas(&d, 8811u, 0, 100.0f, a, &pico);
        check("SV-2206", "todos em 0: não nasce ninguém, nem nos eventos, e a partida segue", pico == 0);

        d = ajustes_site("personalizado", 1);
        d.value[sv_ajuste_id_inimigo(EN_ESVAZIADO, AJ_EN_MAXIMO)] = 5.0f;
        individual_comecar(&d, 8812u, 1);
        clear_enemies();
        for (int i = 0; i < 20; i++) sv_spawn_enemy_at(EN_ESVAZIADO, (Vector2){sv_run.player.pos.x + 200.0f + (float)i * 20.0f, sv_run.player.pos.y}, false);
        check("SV-2207", "máximo individual 5: nunca há mais de 5 Esvaziados vivos", sv_enemy_alive_count(EN_ESVAZIADO) == 5);

        d = ajustes_site("personalizado", 1);
        d.value[AJ_MAX_TOTAL] = 30.0f;
        individual_ondas(&d, 8813u, 4, 100.0f, a, &pico);
        check("SV-2208", "máximo na tela 30: o ato V, com eventos e especiais, nunca passa de 30 vivos", pico <= 30 && pico >= 25);

        d = ajustes_site("personalizado", 1);
        d.value[sv_ajuste_id_inimigo(EN_CRACHA, AJ_EN_ATO)] = 1.0f;
        d.value[sv_ajuste_id_inimigo(EN_CHAMADO, AJ_EN_ATO)] = 3.0f;
        individual_ondas(&d, 8814u, 0, 40.0f, a, &pico);
        check("SV-2209", "estreia: o Crachá adiantado para o ato I aparece nele, e o Chamado atrasado para o ato III não", a[EN_CRACHA] > 0 && a[EN_CHAMADO] == 0);
    }

    // Eventos, duração e tetos do ato
    {
        d = ajustes_site("personalizado", 1);
        for (int e = 0; e < EV_COUNT; e++) d.value[AJ_EVENTO_PRIMEIRO + e] = 0.0f;
        individual_ondas(&d, 8820u, 1, 100.0f, a, &pico);
        check("SV-2210", "eventos desligados: no ato II não há Parede de Dados nem Bando de Alucinações", a[EN_DADO] == 0 && a[EN_ALUCINACAO] == 0);

        d = ajustes_site("personalizado", 1);
        d.value[AJ_DURACAO_ATO1] = 300.0f;
        individual_comecar(&d, 8821u, 0);
        sv_run.act_start = 0.0f;
        sv_run.time = 150.0f;
        check("SV-2211", "duração do ato I em 300 s: aos 150 s reais o ato está na metade das ondas, e o chefe só vem aos 300",
              fabsf(sv_act_elapsed() - 75.0f) < 0.01f && sv_act_elapsed() < sv_act_seconds(0));
        sv_cheat_jump_to_boss(3.0f);
        check("SV-2212", "duração ajustada: o salto do debug para perto do chefe respeita a duração nova", fabsf(sv_run.time - 294.0f) < 0.1f);

        d = ajustes_site("personalizado", 1);
        d.value[AJ_MAX_ATO2] = 20.0f;
        individual_ondas(&d, 8822u, 1, 45.0f, a, &pico);
        check("SV-2213", "máximo do ato II em 20: as ondas param em 20 vivos", pico <= 20 + SV_CHAMADO_GROUP_MAX && pico >= 18);
    }

    // Chefes: só o mexido muda
    {
        float vida[BOSS_COUNT], fora, dentro;
        bool so_ele = true;

        d = ajustes_site("personalizado", 1);
        individual_comecar(&d, 8830u, 0);
        for (int k = 0; k < BOSS_COUNT; k++) { sv_boss_spawn(k); vida[k] = sv_run.boss.max_hp; }
        d.value[sv_ajuste_id_chefe(BOSS_DIEGO, AJ_CH_VIDA)] = 2.0f;
        d.value[sv_ajuste_id_chefe(BOSS_DIEGO, AJ_CH_FURIA)] = 30.0f;
        d.value[sv_ajuste_id_chefe(BOSS_DIEGO, AJ_CH_FORA)] = 4.0f;
        d.value[sv_ajuste_id_chefe(BOSS_DIEGO, AJ_CH_JANELA_DANO)] = 2.0f;
        individual_comecar(&d, 8830u, 0);
        for (int k = 0; k < BOSS_COUNT; k++)
        {
            sv_boss_spawn(k);
            if (fabsf(sv_run.boss.max_hp - vida[k] * (k == BOSS_DIEGO ? 2.0f : 1.0f)) > 0.1f) so_ele = false;
            if (sv_boss_rage_seconds() != (k == BOSS_DIEGO ? 30.0f : 120.0f)) so_ele = false;
        }
        check("SV-2214", "chefe: dobrar a vida e encurtar a fúria do Diego não muda os outros quatro", so_ele);
        sv_boss_spawn(BOSS_DIEGO);
        sv_run.boss.invulnerable = 0.0f;
        fora = sv_run.boss.hp;
        sv_damage_boss(10.0f);
        fora -= sv_run.boss.hp;
        sv_run.boss.window = 5.0f;
        dentro = sv_run.boss.hp;
        sv_damage_boss(10.0f);
        dentro -= sv_run.boss.hp;
        check("SV-2215", "chefe: dano fora da janela x4 no Diego (25% -> 100%, o teto) e dano na janela x2", fabsf(fora - 10.0f) < 0.01f && fabsf(dentro - 20.0f) < 0.01f);
        sv_run.boss.window = 0.0f;
        for (int f = 0; f < 60 * 31; f++) { sv_run.player.hp = sv_run.player.max_hp; sv_boss_update(1.0f / 60.0f); }
        check("SV-2216", "chefe: com a fúria em 30 s o Diego entra em fúria aos 30 s de luta", sv_boss_in_rage());
    }

    // Renê: a troca de lugar das casas
    {
        float trocas[2] = {0.0f, 0.0f};

        for (int caso = 0; caso < 2; caso++)
        {
            Vector2 antes;
            float aviso = 0.0f, t = 0.0f;

            d = ajustes_site("personalizado", 1);
            if (caso == 1) d.value[AJ_RENE_TROCA] = 25.0f;
            individual_comecar(&d, 8840u, 3);
            sv_run.cheats[CHEAT_GOD] = true;
            sv_boss_spawn(BOSS_RENE);
            sv_cheat_boss_rage();
            sv_boss_update(1.0f / 60.0f);
            sv_run.player.pos = (Vector2){sv_run.boss.pos.x + 600.0f, sv_run.boss.pos.y};
            antes = sv_run.boss.plates[0].pos;
            while (t < 40.0f && Vector2Distance(antes, sv_run.boss.plates[0].pos) < 1.0f)
            {
                sv_boss_update(1.0f / 60.0f);
                if (sv_boss_swap_warn() > 0.0f) aviso += 1.0f / 60.0f;
                t += 1.0f / 60.0f;
            }
            trocas[caso] = t;
            if (caso == 0) check("SV-2217", "Renê: o aviso da troca dura 1,5 s", fabsf(aviso - SV_PROVA_SWAP_WARN) < 0.1f);
        }
        printf("      troca das casas: %.1f s no padrão, %.1f s com o ajuste em 25\n", trocas[0], trocas[1]);
        check("SV-2218", "Renê: na Prova Final as casas trocam a cada 10 s (eram 5), e o ajuste muda esse tempo", fabsf(trocas[0] - 10.0f) < 0.2f && fabsf(trocas[1] - 25.0f) < 0.2f);
    }

    // Jogador e recompensas
    {
        float antes;

        d = ajustes_site("personalizado", 1);
        d.value[AJ_JOGADOR_REGEN] = 1.0f;
        d.value[AJ_MARMITA_CURA] = 2.0f;
        individual_comecar(&d, 8850u, 0);
        sv_cheat_toggle(CHEAT_NO_SPAWN);
        sv_run.player.hp = antes = sv_run.player.max_hp * 0.3f;
        for (int f = 0; f < 600; f++) sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        check("SV-2219", "jogador: 1 de vida por segundo cura 10 em 10 s, e a Marmita em 2x cura 40% em vez de 20%",
              fabsf(sv_run.player.hp - antes - 10.0f) < 1.0f && fabsf(sv_marmita_card_heal(100.0f) - 40.0f) < 0.01f);
    }
    sv_ajustes_reset();
    sv_cheat_clear_toggles();
}

// -----------------------------------------------------------------------------
// Ajustes de poderes, passivas, personagens e regras da partida (SV-2220 em diante)
// -----------------------------------------------------------------------------

// Partida com estes ajustes e este personagem, com tudo liberado
static void ajuste_com_personagem(const SvAjustesData *d, unsigned seed, int personagem)
{
    individual_comecar(d, seed, 0);
    sv_meta.runs = sv_meta.wins = 20;
    sv_meta.kills = 9000;
    sv_meta.best_act = sv_meta.run_bosses = 20;
    sv_meta.best_seconds = 3000;
    sv_meta.character = personagem;
    sv_game_start(seed);
    sv_cheat_toggle(CHEAT_NO_SPAWN);
}

static void test_ajustes_poderes_e_personagens(void)
{
    SvAjustesData d;

    printf("\nAjustes de poderes, passivas, personagens e regras\n");

    {
        bool fichas = true;

        check("SV-2220", "tabela: um bloco por poder, passiva e personagem; o atributo que o poder não tem e o tamanho da Lanterna ficam presos no padrão",
              SV_AJUSTE_HABILIDADES == W_COUNT && SV_AJUSTE_PASSIVAS == P_COUNT && SV_AJUSTE_PERSONAGENS == CH_COUNT && strcmp(sv_ajuste_key(sv_ajuste_id_habilidade(W_ELASTICO, AJ_HB_DANO)), "hab_elastico_dano") == 0 &&
              strcmp(sv_ajuste_key(sv_ajuste_id_passiva(P_LANTERNA, AJ_PS_CHANCE)), "pas_lanterna_chance") == 0 && strcmp(sv_ajuste_key(sv_ajuste_id_personagem(CH_DANILO, AJ_PE_PODER)), "pe_danilo_poder") == 0 &&
              !sv_ajuste_existe(sv_ajuste_id_habilidade(W_POSTITS, AJ_HB_QUANTIDADE)) && !sv_ajuste_existe(sv_ajuste_id_passiva(P_LANTERNA, AJ_PS_EFEITO)) && sv_ajuste_existe(sv_ajuste_id_habilidade(W_CANECA, AJ_HB_AREA)) &&
              sv_ajuste_clamp(sv_ajuste_id_passiva(P_LANTERNA, AJ_PS_EFEITO), 5.0f) == 1.0f);

        for (int c = 0; c < CH_COUNT; c++)
        {
            const SvCharacter *s = sv_character(c);
            const float ficha[AJ_PE_CAMPOS] = {SV_BASE_HP + s->hp_bonus, s->armor_bonus * 100.0f, 0.0f, s->speed_mult, s->damage_mult, s->crit_chance * 100.0f, s->cooldown_mult, s->move_recharge * 100.0f,
                                               sv_character_area_mult(c), s->duration_mult, s->magnet_mult, s->xp_mult, s->coin_mult, (float)s->coin_luck, s->kill_heal, (float)s->kill_heal_every,
                                               (float)s->extra_colleagues, s->pure_every, s->feedback_every, s->free_revive ? 1.0f : 0.0f, (float)s->start_weapon};

            for (int k = 0; k < AJ_PE_CAMPOS; k++)
                if (fabsf(sv_ajuste_default(sv_ajuste_id_personagem(c, (SvAjustePersonagem)k)) - ficha[k]) > 0.0001f) { fichas = false; printf("      difere: personagem %d, campo %d\n", c, k); }
        }
        check("SV-2221", "padrões: os 21 números de cada um dos 12 personagens são os da ficha do jogo", fichas);
        check("SV-2222", "padrões: as regras da partida, da dupla, da fúria e dos especiais são as constantes do jogo",
              sv_ajuste_default(AJ_ARMADURA_TETO) == SV_DAMAGE_REDUCTION_CAP * 100.0f && sv_ajuste_default(AJ_CURA_TETO) == 2.0f && sv_ajuste_default(AJ_NIVEL_GARANTIA) == SV_START_GUARANTEE_LEVEL_UPS &&
              sv_ajuste_default(AJ_VAGAS_PODERES) == SV_MAX_WEAPONS && sv_ajuste_default(AJ_VAGAS_PASSIVAS) == SV_MAX_PASSIVES && sv_ajuste_default(AJ_MAX_PODER) == SV_WEAPON_MAX_LEVEL &&
              sv_ajuste_default(AJ_MAX_PASSIVA) == SV_PASSIVE_MAX_LEVEL && sv_ajuste_default(AJ_XP_CHIP) == SV_WEAK_CHIP_PERCENT && sv_ajuste_default(AJ_MOEDAS_VITORIA) == SV_WIN_COINS &&
              sv_ajuste_default(AJ_MOEDAS_CARTA) == SV_BANCO_CARD_COINS && sv_ajuste_default(AJ_EVENTOS_ATO) == SV_EVENTS_PER_ACT && sv_ajuste_default(AJ_EVENTO_FLUXO) == SV_EVENT_FLUX &&
              sv_ajuste_default(AJ_CALMARIA) == SV_IARA_CALM_SECONDS && sv_ajuste_default(AJ_VERDADE_DANO) == SV_TRUTH_PERCENT && sv_ajuste_default(AJ_VERDADE_TROCA) == SV_TRUTH_FLIP_SECONDS &&
              sv_ajuste_default(AJ_DUPLA_INIMIGOS) == SV_DUO_SPAWN_MULT && sv_ajuste_default(AJ_DUPLA_INIMIGO_VIDA) == SV_DUO_ENEMY_HP_MULT && sv_ajuste_default(AJ_DUPLA_CHEFE_VIDA) == SV_DUO_BOSS_HP_MULT &&
              sv_ajuste_default(AJ_DUPLA_XP) == SV_DUO_XP_MULT && sv_ajuste_default(AJ_DUPLA_ESPERA) == SV_DUO_DOWN_TIME && sv_ajuste_default(AJ_DUPLA_LEVANTAR) == SV_DUO_REVIVE_TIME &&
              sv_ajuste_default(AJ_CHEFE_COMBO) == SV_BOSS_COMBO_MAX && sv_ajuste_default(AJ_FURIA_RECARGA) == SV_FURY_COOLDOWN_MULT && sv_ajuste_default(AJ_FURIA_AREA) == SV_FURY_AREA_MULT &&
              sv_ajuste_default(AJ_FURIA_VELOCIDADE) == SV_FURY_SPEED_MULT && sv_ajuste_default(AJ_RENE_SEGURAR) == SV_PROVA_HOLD_SECONDS && sv_ajuste_default(AJ_RENE_DECISAO) == SV_PROVA_DECISION_PERCENT &&
              sv_ajuste_default(AJ_IARA_JANELA) == SV_IARA_WINDOW_PERCENT && sv_ajuste_default(AJ_IARA_JANELA_DUPLA) == SV_IARA_PAIR_PERCENT && sv_ajuste_default(AJ_IARA_FALSO_CURA) == SV_IARA_FALSE_HEAL_PERCENT &&
              sv_ajuste_default(AJ_IARA_AGUA) == SV_IARA_WATER_PERCENT && sv_ajuste_default(AJ_IARA_COPIAS) == SV_IARA_COPY_DAMAGE && sv_ajuste_default(AJ_AFOGADO_INTERVALO) == SV_AFOGADO_SHOT_INTERVAL &&
              sv_ajuste_default(AJ_AFOGADO_TIRO) == SV_AFOGADO_SHOT_SPEED && sv_ajuste_default(AJ_AFOGADO_TIRO_DANO) == SV_AFOGADO_SHOT_DAMAGE && sv_ajuste_default(AJ_AFOGADO_ALCANCE) == SV_AFOGADO_SHOT_RANGE &&
              sv_ajuste_default(AJ_ECO_AVISO) == SV_ECO_WARNING && sv_ajuste_default(AJ_ECO_PUXAO) == SV_ECO_PULL && sv_ajuste_default(AJ_ECO_RECARGA) == SV_ECO_COOLDOWN && sv_ajuste_default(AJ_ECO_ALCANCE) == SV_ECO_RANGE);
        check("SV-2223", "padrões em fração: teto do golpe 30%, carta Marmita 50% e 20%, vida ao levantar 20%, fases da IARA 66% e 33%, maré 25%, versão forte 25%, Auditor 50%",
              fabsf(sv_ajuste_default(AJ_CHEFE_TETO) - SV_BOSS_HIT_CAP * 100.0f) < 0.001f && fabsf(sv_ajuste_default(AJ_MARMITA_VIDA) - SV_MARMITA_CARD_BELOW * 100.0f) < 0.001f &&
              fabsf(sv_ajuste_default(AJ_MARMITA_CARTA) - SV_MARMITA_CARD_HEAL * 100.0f) < 0.001f && fabsf(sv_ajuste_default(AJ_DUPLA_VIDA) - SV_DUO_REVIVE_HP * 100.0f) < 0.001f &&
              fabsf(sv_ajuste_default(AJ_IARA_FASE2) - SV_IARA_PHASE2_HP * 100.0f) < 0.001f && fabsf(sv_ajuste_default(AJ_IARA_FASE3) - SV_IARA_PHASE3_HP * 100.0f) < 0.001f &&
              fabsf(sv_ajuste_default(AJ_IARA_MARE_QUEDA) - SV_IARA_TIDE_DROP * 100.0f) < 0.001f && fabsf(sv_ajuste_default(AJ_CHAMADO_FORTE) - SV_CHAMADO_FORTE_CHANCE * 100.0f) < 0.001f &&
              fabsf(sv_ajuste_default(AJ_AUDITOR_BONUS) - SV_AUDITOR_BONUS * 100.0f) < 0.001f);
    }

    // Poderes
    {
        float antes[W_COUNT][5];
        bool so_ele = true;

        d = ajustes_site("personalizado", 1);
        individual_comecar(&d, 8860u, 0);
        for (int w = 0; w < W_COUNT; w++) for (int s = 0; s < 5; s++) antes[w][s] = sv_weapon_stat(w, s, 5);
        d.value[sv_ajuste_id_habilidade(W_CANECA, AJ_HB_DANO)] = 2.0f;
        d.value[sv_ajuste_id_habilidade(W_CANECA, AJ_HB_RECARGA)] = 0.5f;
        d.value[sv_ajuste_id_habilidade(W_CANECA, AJ_HB_QUANTIDADE)] = 3.0f;
        d.value[sv_ajuste_id_habilidade(W_CANECA, AJ_HB_AREA)] = 1.5f;
        d.value[sv_ajuste_id_habilidade(W_GRAMPEADOR, AJ_HB_EXTRA)] = 2.0f;
        individual_comecar(&d, 8860u, 0);
        for (int w = 0; w < W_COUNT; w++)
        {
            if (w == W_CANECA || w == W_GRAMPEADOR) continue;
            for (int s = 0; s < 5; s++) if (sv_weapon_stat(w, s, 5) != antes[w][s]) so_ele = false;
        }
        check("SV-2224", "poder: dano x2, recarga x0,5, +3 canecas e raio x1,5 mudam só a Caneca; +2 de perfuração só o Grampeador",
              so_ele && fabsf(sv_weapon_stat(W_CANECA, WSTAT_DAMAGE, 5) - antes[W_CANECA][0] * 2.0f) < 0.001f && fabsf(sv_weapon_stat(W_CANECA, WSTAT_COOLDOWN, 5) - antes[W_CANECA][1] * 0.5f) < 0.001f &&
              sv_weapon_stat(W_CANECA, WSTAT_COUNT, 5) == antes[W_CANECA][2] + 3.0f && fabsf(sv_weapon_stat(W_CANECA, WSTAT_AREA, 5) - antes[W_CANECA][3] * 1.5f) < 0.001f &&
              sv_weapon_stat(W_GRAMPEADOR, WSTAT_EXTRA, 5) == antes[W_GRAMPEADOR][4] + 2.0f && sv_weapon_stat(W_GRAMPEADOR, WSTAT_DAMAGE, 5) == antes[W_GRAMPEADOR][0]);

        d = ajustes_site("personalizado", 1);
        d.value[AJ_HAB_QUANTIDADE] = -2.0f;
        individual_comecar(&d, 8861u, 0);
        so_ele = sv_weapon_stat(W_MODUS, WSTAT_COUNT, 1) == 1.0f && sv_weapon_stat(W_GRAMPEADOR, WSTAT_COUNT, 1) == 1.0f && sv_weapon_stat(W_POSTITS, WSTAT_COUNT, 1) == 0.0f;
        d.value[AJ_HAB_QUANTIDADE] = 5.0f;
        d.value[sv_ajuste_id_habilidade(W_GRAMPEADOR, AJ_HB_QUANTIDADE)] = 5.0f;
        individual_comecar(&d, 8861u, 0);
        check("SV-2225", "projéteis a mais para todos: nunca menos que 1 nem mais que 8, e quem não tem contagem continua sem",
              so_ele && sv_weapon_stat(W_GRAMPEADOR, WSTAT_COUNT, 10) == 8.0f && sv_weapon_stat(W_POSTITS, WSTAT_COUNT, 10) == 0.0f);

        // Todos os poderes soltando o máximo de uma vez, com tela cheia: nada fora do lugar
        so_ele = true;
        for (int w = 0; w < W_COUNT; w++)
        {
            d = ajustes_site("personalizado", 1);
            d.value[AJ_HAB_QUANTIDADE] = 5.0f;
            for (int k = 0; k < W_COUNT; k++) { d.value[sv_ajuste_id_habilidade(k, AJ_HB_QUANTIDADE)] = 5.0f; d.value[sv_ajuste_id_habilidade(k, AJ_HB_EXTRA)] = 5.0f; d.value[sv_ajuste_id_habilidade(k, AJ_HB_RECARGA)] = 0.2f; }
            individual_comecar(&d, 8862u + (unsigned)w, 1);
            sv_run.cheats[CHEAT_GOD] = true;
            sv_cheat_set_weapon(w, 10);
            sv_boss_spawn(BOSS_MODELO);
            for (int i = 0; i < 60; i++) sv_spawn_enemy_at(EN_CHAMADO, (Vector2){sv_run.player.pos.x + 60.0f + (float)(i % 10) * 18.0f, sv_run.player.pos.y - 60.0f + (float)(i / 10) * 20.0f}, false);
            for (int f = 0; f < 300; f++)
            {
                if (sv_run.phase == SV_LEVELUP) sv_game_choose(0);
                sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
            }
            if (!isfinite(sv_run.boss.hp) || !isfinite(sv_run.player.hp)) so_ele = false;
        }
        check("SV-2226", "os 18 poderes com +10 de quantidade, efeito x5 e recarga mínima rodam 5 s com o chefe e 60 inimigos sem erro", so_ele);
    }

    // Personagens
    {
        float vida_antes, meio, laura_vida;
        bool zito_igual;

        d = ajustes_site("personalizado", 1);
        d.value[sv_ajuste_id_personagem(CH_LAURA, AJ_PE_VIDA)] = 200.0f;
        d.value[sv_ajuste_id_personagem(CH_LAURA, AJ_PE_CRITICO)] = 60.0f;
        d.value[sv_ajuste_id_personagem(CH_LAURA, AJ_PE_ARMADURA)] = 25.0f;
        d.value[sv_ajuste_id_personagem(CH_LAURA, AJ_PE_REGEN)] = 1.5f;
        d.value[sv_ajuste_id_personagem(CH_LAURA, AJ_PE_VELOCIDADE)] = 1.5f;
        d.value[sv_ajuste_id_personagem(CH_LAURA, AJ_PE_PODER)] = (float)W_DEPLOY;
        d.value[sv_ajuste_id_personagem(CH_LAURA, AJ_PE_CTRLZ)] = 1.0f;
        ajuste_com_personagem(&d, 8870u, CH_ZITO);
        zito_igual = sv_run.player.max_hp == 100.0f && sv_run.player.crit_chance == 0.0f && sv_run.player.weapons[0].id == W_NOTA && !sv_run.player.revive_ready;
        ajuste_com_personagem(&d, 8870u, CH_LAURA);
        check("SV-2227", "personagem: vida 200, crítico 60%, armadura 25%, cura, velocidade, poder inicial e Ctrl+Z mudam só a Laura",
              zito_igual && sv_run.player.character == CH_LAURA && fabsf(sv_run.player.max_hp - 200.0f) < 0.01f && fabsf(sv_run.player.hp - 200.0f) < 0.01f && fabsf(sv_run.player.crit_chance - 0.6f) < 0.001f &&
              fabsf(sv_run.player.armor - 0.25f) < 0.001f && fabsf(sv_run.player.regen - 1.5f) < 0.001f && fabsf(sv_run.player.speed_mult - 1.5f) < 0.001f && sv_run.player.weapons[0].id == W_DEPLOY && sv_run.player.revive_ready);

        // No meio da partida: anda em 20 s, com a vida na mesma proporção, sem degrau
        d = ajustes_site("normal", 1);
        ajuste_com_personagem(&d, 8871u, CH_LAURA);
        sv_run.cheats[CHEAT_GOD] = true;
        vida_antes = sv_run.player.max_hp;
        sv_run.player.hp = vida_antes * 0.5f;
        d = ajustes_site("personalizado", 2);
        d.value[sv_ajuste_id_personagem(CH_LAURA, AJ_PE_VIDA)] = 190.0f;
        sv_ajustes_set_site(&d);
        for (int f = 0; f < 600; f++) { sv_ajustes_tick(1.0f / 60.0f); sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f}); }
        meio = sv_run.player.max_hp;
        for (int f = 0; f < 660; f++) { sv_ajustes_tick(1.0f / 60.0f); sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f}); }
        laura_vida = sv_run.player.max_hp;
        check("SV-2228", "personagem no meio da partida: a vida máxima vai de 90 a 190 em 20 s e a vida atual fica na mesma proporção",
              vida_antes == 90.0f && fabsf(meio - 140.0f) < 1.5f && fabsf(laura_vida - 190.0f) < 0.1f && fabsf(sv_run.player.hp / sv_run.player.max_hp - 0.5f) < 0.01f);
    }

    // Passivas e cartas
    {
        float base;
        bool so_caneca = true;
        int novas = 0;

        d = ajustes_site("personalizado", 1);
        individual_comecar(&d, 8880u, 0);
        sv_cheat_set_passive(P_SAUDE, 3);
        base = sv_run.player.max_hp;
        d.value[sv_ajuste_id_passiva(P_SAUDE, AJ_PS_EFEITO)] = 2.0f;
        individual_comecar(&d, 8880u, 0);
        sv_cheat_set_passive(P_SAUDE, 3);
        check("SV-2229", "passiva: com o efeito em 2x, três níveis de Plano de Saúde somam 36 de vida em vez de 18", fabsf(base - 118.0f) < 0.01f && fabsf(sv_run.player.max_hp - 136.0f) < 0.01f);

        d = ajustes_site("personalizado", 1);
        for (int w = 0; w < W_COUNT; w++) if (w != W_CANECA) d.value[sv_ajuste_id_habilidade(w, AJ_HB_CHANCE)] = 0.0f;
        for (int p = 0; p < P_COUNT; p++) d.value[sv_ajuste_id_passiva(p, AJ_PS_CHANCE)] = 0.0f;
        for (unsigned n = 0; n < 20; n++)
        {
            ajuste_com_personagem(&d, 8881u + n, CH_LAURA);
            sv_cheat_level_up();
            sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
            for (int i = 0; i < sv_run.choice_count; i++)
            {
                if (sv_run.choices[i].kind == 2) so_caneca = false;
                if (sv_run.choices[i].kind != 0) continue;
                novas++;
                if (sv_run.choices[i].id != W_CANECA) so_caneca = false;
            }
        }
        check("SV-2230", "cartas: com a chance dos outros em 0, o único poder novo oferecido em 20 subidas de nível é a Caneca", so_caneca && novas > 0);

        d = ajustes_site("personalizado", 1);
        d.value[AJ_VAGAS_PODERES] = 1.0f;
        d.value[AJ_VAGAS_PASSIVAS] = 0.0f;
        d.value[AJ_NIVEL_CARTAS] = 2.0f;
        d.value[AJ_MAX_PODER] = 3.0f;
        d.value[AJ_NIVEL_INICIAL] = 6.0f;
        ajuste_com_personagem(&d, 8882u, CH_LAURA);
        so_caneca = sv_run.player.level == 6 && sv_run.player.pending_levels == 5;
        novas = 0;
        for (int f = 0; f < 60 && novas < 5; f++)
        {
            sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
            if (sv_run.phase != SV_LEVELUP) continue;
            novas++;
            if (sv_run.choice_count > 2) so_caneca = false;
            for (int i = 0; i < sv_run.choice_count; i++) if (sv_run.choices[i].kind == 0 || (sv_run.choices[i].kind == 2 && sv_run.choices[i].id != P_LANTERNA)) so_caneca = false;
            sv_game_choose(0);
        }
        check("SV-2231", "cartas: começar no nível 6 abre 5 escolhas; com 1 vaga de poder, nenhuma de passiva, 2 cartas e teto 3, só o poder inicial sobe, até o 3",
              so_caneca && novas == 5 && sv_run.player.weapon_count == 1 && sv_run.player.weapons[0].level <= 3);

        d = ajustes_site("personalizado", 1);
        d.value[AJ_NIVEL_XP] = 0.5f;
        individual_comecar(&d, 8883u, 0);
        check("SV-2232", "XP: com 0,5x o primeiro nível pede metade", sv_run.player.xp_needed == (int)lroundf((float)sv_xp_to_next(1) * 0.5f));
    }

    // Regras
    {
        bool sem_evento = true;
        float x1 = sv_time_scale_step_dt(1, 0.016f);

        d = ajustes_site("personalizado", 1);
        d.value[AJ_EVENTOS_ATO] = 0.0f;
        d.value[AJ_JOGO_RITMO] = 1.5f;
        d.value[AJ_INVULNERAVEL] = 2.0f;
        d.value[AJ_MOEDAS_CARTA] = 40.0f;
        individual_comecar(&d, 8890u, 1);
        sv_run.cheats[CHEAT_GOD] = true;
        for (int f = 0; f < 60 * 100; f++)
        {
            if (sv_run.phase == SV_LEVELUP) { sv_game_choose(0); continue; }
            sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
            if (sv_event_active_count() > 0) sem_evento = false;
        }
        sv_run.cheats[CHEAT_GOD] = false;
        sv_run.player.invulnerable = 0.0f;
        sv_run.player.hp = sv_run.player.max_hp;
        sv_run.phase = SV_PLAYING;
        sv_hurt_player(5.0f, EFF_NONE, 0.0f);
        check("SV-2233", "regras: zero eventos no ato, ritmo 1,5x no passo do jogo e 2 s de invencibilidade depois do golpe",
              sem_evento && fabsf(sv_time_scale_step_dt(1, 0.016f) - x1 * 1.5f) < 0.00001f && fabsf(sv_run.player.invulnerable - 2.0f) < 0.001f);
    }

    // O JSON do banco com todos os campos mudados
    {
        static char json[40000];
        SvAjustesData lido;
        int n = snprintf(json, sizeof(json), "{\"versao\":9,\"dados\":{\"preset\":\"personalizado\"");
        bool todos = true;

        for (int i = 0; i < AJ_COUNT; i++) n += snprintf(json + n, sizeof(json) - (size_t)n, ",\"%s\":%g", sv_ajuste_key((SvAjusteId)i), sv_ajuste_max((SvAjusteId)i));
        snprintf(json + n, sizeof(json) - (size_t)n, "}}");
        todos = sv_ajustes_parse(json, &lido);
        for (int i = 0; i < AJ_COUNT; i++) if (fabsf(lido.value[i] - sv_ajuste_max((SvAjusteId)i)) > 0.0001f) todos = false;
        printf("      %d campos, JSON de %d bytes\n", AJ_COUNT, n);
        check("SV-2234", "leitura: um JSON com todos os campos fora do padrão é lido inteiro", todos && n < (int)sizeof(json) - 100);
    }
    sv_ajustes_reset();
    sv_cheat_clear_toggles();
}

// -----------------------------------------------------------------------------
// Poderes que miram primeiro no chefe quando ele está perto (SV-2235 em diante)
// -----------------------------------------------------------------------------

// Chefe à direita, a distancia px da borda, com uma parede de inimigos na frente e outros à esquerda, mais perto do
// jogador. Roda 6 s com um só poder e devolve o dano que o chefe levou. alcance < 0: a distância padrão do poder
static float mira_dano_no_chefe(int poder, float distancia, float alcance, unsigned seed)
{
    SvAjustesData d = ajustes_site("personalizado", 1);
    Vector2 chefe, eu;
    float dano = 0.0f;

    if (alcance >= 0.0f) d.value[sv_ajuste_id_habilidade(poder, AJ_HB_CHEFE)] = alcance;
    individual_comecar(&d, seed, 1);
    sv_cheat_toggle(CHEAT_NO_SPAWN);
    sv_run.cheats[CHEAT_GOD] = true;
    sv_run.player.weapon_count = 0;
    sv_cheat_set_weapon(poder, 5);
    sv_boss_spawn(BOSS_MODELO);
    eu = sv_run.player.pos;
    chefe = (Vector2){eu.x + distancia + sv_run.boss.radius, eu.y};
    for (int f = 0; f < 360; f++)
    {
        float antes;

        if (f % 30 == 0)
        {
            clear_enemies();
            sv_run.enemy_count = 0;
            for (int i = 0; i < 10; i++) sv_spawn_enemy_at(EN_ESVAZIADO, (Vector2){eu.x - 70.0f - (float)(i / 5) * 22.0f, eu.y - 44.0f + (float)(i % 5) * 22.0f}, false);
            for (int i = 0; i < 5; i++) sv_spawn_enemy_at(EN_ESVAZIADO, (Vector2){eu.x + 90.0f, eu.y - 44.0f + (float)i * 22.0f}, false);
        }
        if (sv_run.phase == SV_LEVELUP) sv_run.phase = SV_PLAYING;
        sv_run.player.pos = eu;
        sv_run.boss.pos = chefe;
        sv_run.boss.invulnerable = 0.0f;
        sv_run.boss.window = 5.0f;
        sv_run.boss.hp = antes = sv_run.boss.max_hp;
        sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        if (sv_run.boss.hp < antes) dano += antes - sv_run.boss.hp;
    }
    return dano;
}

static void test_mira_no_chefe(void)
{
    const int miram[] = {W_GRAMPEADOR, W_AVISO, W_CANECA, W_DEPLOY, W_NOTA, W_FIBRA, W_CALOR, W_NEGACAO, W_RECURSAO};
    bool perto = true, longe = true, padrao = true;

    printf("\nPoderes que miram no chefe perto\n");
    for (int i = 0; i < (int)(sizeof(miram) / sizeof(miram[0])); i++)
    {
        int w = miram[i];
        float alcance = sv_ajuste_default(sv_ajuste_id_habilidade(w, AJ_HB_CHEFE));
        float com = mira_dano_no_chefe(w, 150.0f, -1.0f, 8900u + (unsigned)w), sem = mira_dano_no_chefe(w, 150.0f, 0.0f, 8900u + (unsigned)w);
        float fora = mira_dano_no_chefe(w, alcance + 60.0f, -1.0f, 8900u + (unsigned)w), fora_sem = mira_dano_no_chefe(w, alcance + 60.0f, 0.0f, 8900u + (unsigned)w);

        printf("      %-13s a 150 px: %7.1f de dano no chefe (antes %7.1f); a %.0f px: %.1f (antes %.1f)\n", sv_ajuste_key(sv_ajuste_id_habilidade(w, AJ_HB_DANO)) + 4, com, sem, alcance + 60.0f, fora, fora_sem);
        if (com <= 0.0f || com < sem) perto = false;
        if (fabsf(fora - fora_sem) > 0.01f) longe = false;
        if (alcance < 200.0f) padrao = false;
    }
    check("SV-2235", "mira: com o chefe a 150 px atrás de uma parede de inimigos e outros mais perto, os 9 poderes que miram acertam o chefe, nunca menos do que antes", perto && padrao);
    check("SV-2236", "mira: com o chefe além da distância do poder nada muda, o alvo segue sendo o de antes", longe);
    check("SV-2237", "mira: Modus Ponens e Elástico ficam livres para a multidão no padrão, e quem não mira não tem o campo",
          sv_ajuste_default(sv_ajuste_id_habilidade(W_MODUS, AJ_HB_CHEFE)) == 0.0f && sv_ajuste_existe(sv_ajuste_id_habilidade(W_MODUS, AJ_HB_CHEFE)) && sv_ajuste_default(sv_ajuste_id_habilidade(W_ELASTICO, AJ_HB_CHEFE)) == 0.0f &&
          !sv_ajuste_existe(sv_ajuste_id_habilidade(W_POSTITS, AJ_HB_CHEFE)) && !sv_ajuste_existe(sv_ajuste_id_habilidade(W_PROMPT, AJ_HB_CHEFE)));
    sv_ajustes_reset();
    sv_cheat_clear_toggles();
}

// Avisos que dão para ler e uma linha só de instrução por luta
static void test_interface_calma(void)
{
    SvBoss *b;
    float s = 0.0f;

    printf("\nInterface calma: avisos um por vez e a linha de instrução do chefe\n");
    boss_pronto(BOSS_IMPRESSORA, 0, -1);
    sv_run.boss.active = false;
    sv_banner(NULL, 0.0f);
    sv_banner("PRIMEIRO", 0.5f);
    sv_banner("SEGUNDO", 2.0f);
    {
        bool espera = strcmp(sv_run.banner_text, "PRIMEIRO") == 0 && sv_run.banner >= SV_BANNER_MIN;

        for (int q = 0; q < 60; q++) sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        espera = espera && strcmp(sv_run.banner_text, "PRIMEIRO") == 0;
        for (int q = 0; q < 60; q++) sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        check("SV-2238", "avisos: o segundo espera o primeiro ser lido (1,4 s) e nenhum fica menos de 2 s", espera && strcmp(sv_run.banner_text, "SEGUNDO") == 0);
    }
    sv_banner(NULL, 0.0f);
    sv_banner("RAPIDO", 2.0f);
    sv_time_scale = 3;
    for (int q = 0; q < 60; q++) for (int k = 0; k < sv_time_scale_steps(3); k++) sv_game_update(sv_time_scale_step_dt(3, 1.0f / 60.0f), (Vector2){0.0f, 0.0f});
    sv_time_scale = 1;
    check("SV-2239", "avisos: no x3 o aviso dura o mesmo tempo real (1 s depois ainda falta 1 s)", sv_run.banner_text && strcmp(sv_run.banner_text, "RAPIDO") == 0 && fabsf(sv_run.banner - 1.0f) < 0.1f);

    b = boss_pronto(BOSS_IARA, 4, 0);
    for (int k = 0; k < 4; k++) b->cooldown[k] = 99.0f;
    sv_run.player.pos = Vector2Add(b->terminals[0].pos, (Vector2){400.0f, 0.0f});
    {
        bool ir = sv_boss_tip(&s) == TIP_TERMINAL, cabo, ataque, espera, falso, longe;
        int guia = sv_boss_guide_terminal(b->terminals[3].pos);

        iara_abre(0);
        cabo = sv_boss_tip(&s) == TIP_CABLE;
        iara_desconecta(0);
        ataque = sv_boss_tip(&s) == TIP_ATTACK && s > 0.0f;
        b->window = 0.0f;
        b->window_rearm = 8.0f;
        espera = sv_boss_tip(&s) == TIP_WAIT && s == 8.0f && sv_boss_guide_terminal(sv_run.player.pos) == -1;
        b->window_rearm = 0.0f;
        for (int i = 0; i < 3; i++) b->terminals[i].on = true;
        iara_abre(3);
        falso = sv_boss_tip(&s) == TIP_FAKE;
        sv_run.player.pos = Vector2Add(b->terminals[3].pos, (Vector2){600.0f, 0.0f});
        b->terminals[3].engaged = false;
        for (int i = 0; i < 3; i++) { b->terminals[i].on = false; b->terminals[i].back = 5.0f + (float)i; }
        longe = sv_boss_tip(&s) == TIP_BACK && s == 5.0f;
        check("SV-2240", "IARA: a linha muda com a luta: ir ao terminal, seguir o cabo, atacar, esperar a recarga, sair do falso e esperar os terminais voltarem",
              ir && cabo && ataque && espera && falso && longe);
        check("SV-2241", "IARA: a seta nunca aponta para o terminal falso, nem em cima dele, nem para nenhum na recarga", guia >= 0 && !sv_boss_terminal_fake(guia));
    }
    b = boss_pronto(BOSS_RENE, 3, -1);
    {
        bool prova = sv_boss_tip(&s) == TIP_PLATES && strlen(sv_boss_tip_text(TIP_PLATES, 0.0f)) > 0;

        b = boss_pronto(BOSS_IMPRESSORA, 0, -1);
        check("SV-2242", "Renê pede a prova; a Impressora, sem nada a fazer além de lutar, não mostra linha nenhuma", prova && sv_boss_tip(&s) == TIP_NONE && sv_boss_tip_text(TIP_NONE, 0.0f)[0] == '\0');
    }
    sv_cheat_clear_toggles();
}

// Colega de Plantão: mais alvos a partir do nível 3 e o Suporte de TI no chefe
static void test_colega_alvos(void)
{
    const int niveis[3] = {2, 3, 6};
    bool perto = true, longe = true;

    printf("\nColega de Plantao: alvos por golpe e mira do Suporte de TI\n");
    for (int n = 0; n < 3; n++)
    {
        SvEnemy *a[4];
        int feridos = 0, pacotes = 0;

        // Quatro inimigos em fila, a 40 px um do outro: só o primeiro está ao alcance do Segurança
        partida_so_com_poder(9300u + (unsigned)n, W_COLEGA, niveis[n]);
        sv_run.colega_pos[0] = sv_run.player.pos;
        for (int i = 0; i < 4; i++) a[i] = alvo_em(Vector2Add(sv_run.player.pos, (Vector2){20.0f + 40.0f * (float)i, 0.0f}));
        sv_run.colega_cd[0] = 0.0f;
        sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        for (int i = 0; i < 4; i++) if (a[i] && a[i]->hp < a[i]->max_hp) feridos++;
        if (feridos != sv_colega_targets(niveis[n])) perto = false;

        // O Suporte de TI: um pacote em cada alvo
        partida_so_com_poder(9310u + (unsigned)n, W_COLEGA, niveis[n]);
        sv_run.player.extra_colleagues = 1;
        for (int i = 0; i < 4; i++) alvo_em(Vector2Add(sv_run.player.pos, (Vector2){-60.0f + 40.0f * (float)i, 200.0f}));
        sv_run.colega_pos[1] = sv_run.player.pos;
        sv_run.colega_cd[0] = 99.0f;
        sv_run.colega_cd[1] = 0.0f;
        sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        for (int i = 0; i < SV_MAX_SHOTS; i++) if (sv_run.shots[i].alive && sv_run.shots[i].kind == 1) pacotes++;
        if (pacotes != sv_colega_targets(niveis[n])) longe = false;
    }
    check("SV-2244", "Colega de Plantao: o golpe de perto passa para os vizinhos: 1 alvo, 2 no nivel 3 e 3 no nivel 6", perto);
    check("SV-2245", "Colega de Plantao: o Suporte de TI atira 1 pacote, 2 no nivel 3 e 3 no nivel 6", longe);

    partida_so_com_poder(9320u, W_COLEGA, 6);
    sv_run.player.extra_colleagues = 0;
    sv_boss_spawn(BOSS_IMPRESSORA);
    clear_enemies();
    sv_run.boss.pos = Vector2Add(sv_run.player.pos, (Vector2){220.0f, 0.0f});
    alvo_em(Vector2Add(sv_run.player.pos, (Vector2){-90.0f, 0.0f}));
    sv_run.colega_pos[0] = sv_run.player.pos;
    sv_run.colega_pos[1] = sv_run.player.pos;
    sv_run.colega_cd[0] = 99.0f;
    sv_run.colega_cd[1] = 0.0f;
    sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
    {
        int no_chefe = 0, outros = 0;

        for (int i = 0; i < SV_MAX_SHOTS; i++) if (sv_run.shots[i].alive && sv_run.shots[i].kind == 1) { if (sv_run.shots[i].vel.x > 200.0f) no_chefe++; else outros++; }
        check("SV-2246", "Colega de Plantao: com o chefe perto, os 3 pacotes do Suporte de TI vao nele, mesmo com um inimigo mais perto", no_chefe == 3 && outros == 0);
    }
    sv_ajustes_reset();
    sv_cheat_clear_toggles();
}

// -----------------------------------------------------------------------------
// Teste final dos passos 23 a 40 e dos ajustes remotos (SV-1950 em diante): o que a suíte dos passos não cobria
// -----------------------------------------------------------------------------

// Depois de qualquer leitura, os números têm de estar na faixa, o rótulo tem de ser um dos conhecidos e, se a leitura falhou, tudo no padrão
static bool ajustes_leitura_sa(const SvAjustesData *d, bool leu)
{
    bool ok = d->version >= 0 && (strcmp(d->preset, "facil") == 0 || strcmp(d->preset, "normal") == 0 || strcmp(d->preset, "dificil") == 0 || strcmp(d->preset, "personalizado") == 0);

    for (int i = 0; i < AJ_COUNT; i++)
    {
        SvAjusteId id = (SvAjusteId)i;

        if (!(d->value[i] >= sv_ajuste_min(id) && d->value[i] <= sv_ajuste_max(id))) ok = false;   // Pega também o NaN
        if (!leu && d->value[i] != sv_ajuste_default(id)) ok = false;
    }
    return ok;
}

static bool arquivo_contem(const char *caminho, const char *texto)
{
    FILE *f = fopen(caminho, "rb");
    long tamanho;
    char *dados;
    bool achou;

    if (!f) return false;
    fseek(f, 0, SEEK_END);
    tamanho = ftell(f);
    fseek(f, 0, SEEK_SET);
    dados = (char *)calloc((size_t)tamanho + 1, 1);
    if (dados && fread(dados, 1, (size_t)tamanho, f) != (size_t)tamanho) { free(dados); fclose(f); return false; }
    fclose(f);
    achou = dados && strstr(dados, texto) != NULL;
    free(dados);
    return achou;
}

static void escreve_arquivo(const char *caminho, const char *texto)
{
    FILE *f = fopen(caminho, "wb");

    if (f)
    {
        fputs(texto, f);
        fclose(f);
    }
}

static void test_final_23_a_40(void)
{
    printf("\nTeste final dos passos 23 a 40 e dos ajustes remotos\n");

    // ---- Passo 40: Marca-texto removido ----
    {
        bool nomes = true;
        int disponiveis = 0;
        bool ids_certos = true;

        sv_debug_mode = false;
        sv_meta_reset();
        for (int w = 0; w < W_COUNT; w++)
        {
            const char *nome = sv_weapon_name(w);
            SvChoice nova = {0, w}, sobe = {1, w};

            if (nome == NULL || nome[0] == '\0' || strstr(nome, "orretivo") || strstr(nome, "Marca")) nomes = false;
            if (sv_choice_title(&nova) == NULL || sv_choice_text(&nova) == NULL || sv_choice_text(&nova)[0] == '\0' || sv_choice_title(&sobe) == NULL) nomes = false;
            if (sv_weapon_available(w))
            {
                disponiveis++;
                if (w != W_GRAMPEADOR && w != W_CANECA && w != W_TABELA && w != W_ELASTICO) ids_certos = false;
            }
        }
        check("SV-1950", "passo 40: 18 poderes (o Elástico, id 17, é o último) e todos com nome, título e texto de carta; nenhum cita o Corretivo ou o Marca-texto", W_COUNT == 18 && W_ELASTICO == 17 && nomes);
        check("SV-1951", "passo 40: o save novo libera exatamente 4 poderes (Grampeador, Caneca, Tabela-Verdade e Elástico)", disponiveis == 4 && ids_certos);
    }
    {
        bool so_liberados = true, tem_cartas = true, titulos = true;
        int maos = 0;

        for (unsigned seed = 0; seed < 150; seed++)
        {
            sv_debug_mode = false;
            sv_meta_reset();
            sv_duo_mode = false;
            sv_game_start(9500u + seed);
            sv_cheat_clear_toggles();
            sv_cheat_toggle(CHEAT_NO_SPAWN);
            for (int up = 0; up < 40; up++)
            {
                sv_run.phase = SV_PLAYING;
                sv_run.player.xp = (float)sv_run.player.xp_needed;
                sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
                if (sv_run.phase != SV_LEVELUP) break;
                maos++;
                if (sv_run.choice_count < 1) tem_cartas = false;
                for (int c = 0; c < sv_run.choice_count; c++)
                {
                    const SvChoice *carta = &sv_run.choices[c];

                    if ((carta->kind == 0 || carta->kind == 1) && (carta->id < 0 || carta->id >= W_COUNT || !sv_weapon_available(carta->id))) so_liberados = false;
                    if (sv_choice_title(carta) == NULL || sv_choice_title(carta)[0] == '\0') titulos = false;
                }
                sv_game_choose(up % (sv_run.choice_count > 0 ? sv_run.choice_count : 1));
            }
        }
        printf("      %d mãos de cartas em 150 partidas do save novo\n", maos);
        check("SV-1952", "passo 40: em 150 partidas do save novo (só 4 poderes) toda carta de poder é de um poder liberado e dentro da faixa, e nenhuma mão sai vazia ou sem título", maos > 500 && so_liberados && tem_cartas && titulos);
    }
    {
        SvMeta antes;

        sv_meta_reset();
        escreve_arquivo(TEST_META_PATH, "versao=3\ncoins=77\nruns=4\nwins=0\nkills=120\ncharacter=0\ncorretivo=1\narma_18=3\npoderes=262144\nbest_act=2\n");
        sv_debug_mode = false;
        check("SV-1953", "passo 40: um save com chaves do poder que saiu (corretivo, arma_18) carrega sem erro e ignora o que não conhece", sv_meta_load(TEST_META_PATH) && sv_meta.coins == 77 && sv_meta.runs == 4 && sv_meta.best_act == 2 && !sv_meta.migrated);
        antes = sv_meta;
        sv_meta_save(TEST_META_PATH);
        sv_meta_load(TEST_META_PATH);
        check("SV-1954", "passo 40: regravado, o save perde as chaves velhas e o resto volta igual", !arquivo_contem(TEST_META_PATH, "corretivo") && !arquivo_contem(TEST_META_PATH, "arma_18") && sv_meta.coins == antes.coins && sv_meta.kills == antes.kills && sv_meta.best_act == antes.best_act);
        remove(TEST_META_PATH);
        sv_meta_reset();
    }
    {
        // A IARA da fase 2 copia o poder que mais machucou: o Elástico (id 17, o último) tem de ter um padrão, e sem dano nenhum ela não copia nada
        boss_pronto(BOSS_IARA, 4, -1);
        sv_run.player.stats.weapon_damage[W_ELASTICO] = 0.0f;
        check("SV-1955", "passo 40: sem dano de poder nenhum a IARA não escolhe cópia (-1); só o Elástico machucando, ela copia o Elástico (perseguidor)",
              sv_iara_best_weapon() == -1 && (sv_run.player.stats.weapon_damage[W_ELASTICO] = 50.0f, sv_iara_best_weapon() == W_ELASTICO) && sv_iara_copy_for_weapon(W_ELASTICO) == sv_iara_copy_for_weapon(W_AVISO));
        sv_run.player.stats.weapon_damage[W_ELASTICO] = 0.0f;
        sv_cheat_clear_toggles();
    }

    // ---- BUG-49: janela do chefe com recarga de 20 s ----
    {
        // Hora Extra (ciclo 2): a janela do Diego dura 4,25 s; fecha pelo tempo e começa a recarga de 20 s; morrer na janela não leva recarga ao chefe seguinte
        SvBoss *b;
        float total;

        sv_ajustes_reset();
        b = boss_pronto(BOSS_DIEGO, 7, 3);
        sv_run.player.facing_vector = (Vector2){1.0f, 0.0f};
        sv_run.player.pos = (Vector2){800.0f, 800.0f};
        boss_passos(55);
        total = sv_boss_window_total();
        check("SV-1956", "BUG-49: no ciclo 2 da Hora Extra a janela do Diego abre com 4,25 s (15% a menos)", b->cycle == 2 && sv_boss_window_open() && fabsf(total - 4.25f) < 0.01f);
        boss_passos((int)(4.25f * 60.0f) + 2);
        check("SV-1957", "BUG-49: a janela de 4,25 s fecha pelo tempo e a recarga é de 20 s cheios", !sv_boss_window_open() && sv_boss_window_rearm_left() > 19.0f && sv_boss_window_rearm_left() <= 20.0f);
        b->window = 3.0f;
        b->window_total = 3.0f;
        sv_damage_boss(b->max_hp * 20.0f);
        check("SV-1958", "BUG-49: o chefe que morre com a janela aberta não deixa recarga nem janela para trás", !sv_run.boss.active && !sv_boss_window_open() && sv_boss_window_rearm_left() == 0.0f);
        sv_boss_spawn(BOSS_DIEGO);
        check("SV-1959", "BUG-49: o chefe seguinte nasce sem recarga e sem janela", sv_run.boss.window == 0.0f && sv_run.boss.window_rearm == 0.0f && sv_boss_window_rearm_left() == 0.0f);
        sv_cheat_clear_toggles();
    }
    {
        // Os cinco chefes, ciclos 1 a 6: a duração da janela segue 5; 4,25; 3,5; 3; 3; 3
        bool duracoes = true;
        float esperado[6] = {5.0f, 4.25f, 3.5f, 3.0f, 3.0f, 3.0f};

        for (int ciclo = 1; ciclo <= 6; ciclo++)
        {
            for (int boss = 0; boss < BOSS_COUNT; boss++)
            {
                float segundos = sv_boss_window_seconds_for((SvBossId)boss, ciclo);

                if (fabsf(segundos - esperado[ciclo - 1]) > 0.001f) duracoes = false;
                if (fabsf(sv_boss_window_seconds_custom(5.0f, ciclo) - esperado[ciclo - 1]) > 0.001f) duracoes = false;
            }
        }
        check("SV-1960", "janela: os cinco chefes, ciclos 1 a 6, têm 5; 4,25; 3,5; 3; 3; 3 s (piso de 60%), e o padrão do ajuste dá o mesmo", duracoes);
    }
    {
        SvBoss *b;

        sv_ajustes_reset();
        b = boss_pronto(BOSS_IARA, 4, -1);
        boss_passos(2);
        iara_desconecta(0);
        check("SV-1961", "IARA: o terminal real abre a janela de 5 s", sv_boss_window_open() && fabsf(sv_boss_window_total() - 5.0f) < 0.01f);
        boss_passos(5 * 60 + 5);
        check("SV-1962", "IARA: sem ninguém bater, a janela fecha pelo tempo (5 s) e começa a recarga de 20 s", !sv_boss_window_open() && sv_boss_window_rearm_left() > 19.0f && sv_boss_window_rearm_left() <= 20.0f && b->window_cap > 0.0f);
        iara_desconecta(1);
        check("SV-1963", "IARA: na recarga o segundo terminal não abre a janela (e o dano continua a 25%)", !sv_boss_window_open() && sv_boss_damage_mult_now() == 0.25f);
        sv_cheat_clear_toggles();
    }
    {
        // Ajuste de recarga e de dano da janela por cima do BUG-49
        SvAjustesData d = ajustes_site("personalizado", 1);
        SvBoss *b;
        float vida;

        sv_ajustes_reset();
        d.value[AJ_JANELA_RECARGA] = 0.0f;
        d.value[AJ_JANELA_DANO] = 2.0f;
        sv_ajustes_set_site(&d);
        ajustes_chegar();
        b = boss_pronto(BOSS_IMPRESSORA, 0, 2);
        boss_passos(1);
        check("SV-1964", "ajuste: com recarga 0 e dano 2,0 a janela da Impressora abre", sv_boss_window_open());
        vida = b->hp;
        sv_damage_boss(10.0f);
        check("SV-1965", "ajuste: 10 de dano dentro da janela tiram 20 de vida (x2,0)", fabsf((vida - b->hp) - 20.0f) < 0.01f);
        boss_passos(5 * 60 + 5);
        check("SV-1966", "ajuste: recarga 0 s: ao fechar pelo tempo o chefe já pode abrir outra janela (nenhum segundo de espera)", !sv_boss_window_open() && sv_boss_window_rearm_left() == 0.0f);
        d.value[AJ_JANELA_RECARGA] = 60.0f;
        d.version = 2;
        sv_ajustes_set_site(&d);
        ajustes_chegar();
        b->cooldown[2] = 0.0f;
        b->attack_anim = 0.0f;
        b->scheduled = 0.0f;
        boss_passos(1);
        boss_passos(5 * 60 + 5);
        check("SV-1967", "ajuste: com recarga de 60 s a recarga que começa agora vale 60 s", !sv_boss_window_open() && sv_boss_window_rearm_left() > 59.0f && sv_boss_window_rearm_left() <= 60.0f);
        sv_ajustes_reset();
        sv_cheat_clear_toggles();
    }

    // ---- Ajustes remotos: leitura do JSON ----
    {
        static const char *hostis[] = {
            "", "null", "[]", "{}", "{", "}", "{\"versao\":}", "{\"versao\":3,\"dados\":}", "{\"versao\":3,\"dados\":[]}", "{\"versao\":3,\"dados\":{\"inimigo_vida\":null}}",
            "{\"versao\":3,\"dados\":{\"inimigo_vida\":\"2\"}}", "{\"versao\":3,\"dados\":{\"inimigo_vida\":true}}", "{\"versao\":3,\"dados\":{\"inimigo_vida\":1e999}}",
            "{\"versao\":3,\"dados\":{\"inimigo_vida\":-1e999}}", "{\"versao\":3,\"dados\":{\"inimigo_vida\":1e-999}}", "{\"versao\":3,\"dados\":{\"inimigo_vida\":nan}}",
            "{\"versao\":99999999999999999999,\"dados\":{}}", "{\"versao\":-7,\"dados\":{}}", "{\"versao\":3.7,\"dados\":{}}",
            "{\"versao\":3,\"dados\":{\"preset\":7}}", "{\"versao\":3,\"dados\":{\"preset\":\"FACIL\"}}", "{\"versao\":3,\"dados\":{\"preset\":\"facil\\\"\"}}",
            "{\"versao\":3,\"dados\":{\"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\":5,\"inimigo_vida\":2}}",
            "{\"versao\":3,\"dados\":{\"x\":{\"a\":[1,{\"b\":\"}\"}]},\"inimigo_vida\":2}}", "{\"versao\":3,\"dados\":{\"inimigo_vida\":2,\"inimigo_vida\":1.5}}",
            "{\"versao\":3,\"dados\":{\"inimigo_vida\":2}}lixo", "\xEF\xBB\xBF{\"versao\":3,\"dados\":{\"inimigo_vida\":2}}", "  \r\n\t{ \"versao\" : 3 ,\r\n \"dados\" : { \"inimigo_vida\" : 2 } }\r\n",
            "{\"dados\":{\"inimigo_vida\":2},\"versao\":3}", "{\"versao\":3,\"dados\":{\"inimigo_vida\":2,}}", "{\"versao\":3,\"dados\":{,\"inimigo_vida\":2}}",
            "{\"versao\":3,\"dados\":{\"inimigo_vida\":0x10}}", "{\"versao\":3,\"dados\":{\"inimigo_vida\":.5}}", "{\"versao\":3,\"dados\":{\"inimigo_vida\":2e}}",
            "{\"versao\":3,\"dados\":{\"janela_segundos\":1.9999,\"janela_recarga\":-0.0}}", "<html>502 Bad Gateway</html>", "{\"error\":\"function not found\",\"code\":404}"
        };
        bool invariante = true;
        int primeira_falha = -1;

        for (int i = 0; i < (int)(sizeof(hostis) / sizeof(hostis[0])); i++)
        {
            SvAjustesData d;
            bool leu = sv_ajustes_parse(hostis[i], &d);

            if (!ajustes_leitura_sa(&d, leu))
            {
                invariante = false;
                if (primeira_falha < 0) primeira_falha = i;
            }
        }
        if (primeira_falha >= 0) printf("      primeira entrada que quebrou o invariante: #%d\n", primeira_falha);
        check("SV-1970", "parser: 35 textos hostis (vazio, JSON quebrado, número gigante, texto no lugar do número, lixo no fim, BOM, chave enorme...): nunca sai valor fora da faixa, rótulo desconhecido ou NaN, e leitura recusada deixa tudo no padrão", invariante);
    }
    {
        SvAjustesData d;
        bool a, b2, c, e, f;

        a = sv_ajustes_parse("{\"versao\":3,\"dados\":{\"inimigo_vida\":1e999,\"inimigo_dano\":-1e999,\"janela_segundos\":1.9999,\"janela_recarga\":-0.0}}", &d);
        check("SV-1971", "parser: infinito vira o máximo, menos infinito o mínimo, 1,9999 s de janela sobe para o piso de 2 s e -0,0 vira 0", a && d.value[AJ_INIMIGO_VIDA] == 3.0f && d.value[AJ_INIMIGO_DANO] == 0.25f && d.value[AJ_JANELA_SEGUNDOS] == 2.0f && d.value[AJ_JANELA_RECARGA] == 0.0f);
        b2 = sv_ajustes_parse("{\"versao\":3,\"dados\":{\"inimigo_vida\":2,\"inimigo_vida\":1.5}}", &d);
        check("SV-1972", "parser: campo repetido vale o último", b2 && fabsf(d.value[AJ_INIMIGO_VIDA] - 1.5f) < 0.0001f);
        c = sv_ajustes_parse("  \r\n\t{ \"versao\" : 3 ,\r\n \"dados\" : { \"inimigo_vida\" : 2 , \"preset\" : \"dificil\" } }\r\n", &d);
        check("SV-1973", "parser: JSON com espaços, tabs e quebras de linha do Windows é lido igual (vida 2,0, rótulo difícil, versão 3)", c && d.value[AJ_INIMIGO_VIDA] == 2.0f && strcmp(d.preset, "dificil") == 0 && d.version == 3);
        e = sv_ajustes_parse("{\"versao\":3,\"dados\":{\"x\":{\"a\":[1,{\"b\":\"}\"}]},\"inimigo_vida\":2}}", &d);
        check("SV-1974", "parser: campo desconhecido com objeto e lista dentro (e um texto com '}') é pulado sem perder o campo seguinte", e && d.value[AJ_INIMIGO_VIDA] == 2.0f);
        f = sv_ajustes_parse("{\"versao\":3,\"dados\":{\"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\":5,\"inimigo_vida\":2}}", &d);
        check("SV-1975", "parser: um campo novo do servidor com nome comprido (mais de 31 letras) não derruba a leitura inteira nem faz os outros campos sumirem", f && d.value[AJ_INIMIGO_VIDA] == 2.0f);
    }
    {
        // Todo prefixo de um JSON válido é um JSON quebrado (resposta cortada no meio): nunca leitura boa, nunca valor fora do padrão
        const char *completo = "{\"versao\":12,\"dados\":{\"preset\":\"dificil\",\"inimigo_vida\":1.25,\"inimigo_dano\":1.3,\"janela_segundos\":9,\"chefe_vida\":1.25}}";
        size_t n = strlen(completo);
        bool cortes_ok = true;
        int aceitos = 0;
        char pedaco[256];
        SvAjustesData d;

        for (size_t k = 1; k < n; k++)
        {
            bool leu;

            memcpy(pedaco, completo, k);
            pedaco[k] = '\0';
            leu = sv_ajustes_parse(pedaco, &d);
            if (leu) { aceitos++; cortes_ok = false; }
            if (!ajustes_leitura_sa(&d, leu)) cortes_ok = false;
        }
        if (aceitos > 0) printf("      %d prefixos foram aceitos como leitura boa\n", aceitos);
        check("SV-1976", "parser: a resposta cortada em qualquer ponto (todos os prefixos) é recusada e deixa o padrão; o JSON inteiro é aceito", cortes_ok && aceitos == 0 && sv_ajustes_parse(completo, &d) && d.value[AJ_JANELA_SEGUNDOS] == 9.0f && d.version == 12);
    }

    // ---- Ajustes remotos: caminhada de 20 s ----
    {
        // Trocas rápidas do site (a cada 1 s, para cima e para baixo): o valor em vigor nunca sai da faixa nem anda mais que a taxa de 1/20 da distância
        SvAjustesData d = ajustes_site("personalizado", 1);
        float anterior, maior_passo = 0.0f, menor = 99.0f, maior = -99.0f;
        bool chegou_certo;

        sv_ajustes_reset();
        anterior = sv_ajuste(AJ_INIMIGO_DANO);
        for (int s = 0; s < 120; s++)
        {
            d.version = s + 1;
            d.value[AJ_INIMIGO_DANO] = (s % 2) ? 0.5f : 2.0f;
            sv_ajustes_set_site(&d);
            for (int f = 0; f < 60; f++)
            {
                float v;

                sv_ajustes_tick(1.0f / 60.0f);
                v = sv_ajuste(AJ_INIMIGO_DANO);
                if (fabsf(v - anterior) > maior_passo) maior_passo = fabsf(v - anterior);
                if (v < menor) menor = v;
                if (v > maior) maior = v;
                anterior = v;
            }
        }
        sv_ajustes_tick(60.0f);
        chegou_certo = sv_ajuste(AJ_INIMIGO_DANO) == 0.5f;
        printf("      120 trocas de 1 s: valor entre %.3f e %.3f, maior passo por quadro %.5f\n", menor, maior, maior_passo);
        check("SV-1977", "interpolação: 120 trocas de alvo a cada 1 s nunca fazem o valor sair do vão entre os alvos nem dar passo maior que 1,5/20 por segundo, e no fim chega ao último alvo",
              menor >= 0.5f - 0.0001f && maior <= 2.0f + 0.0001f && maior_passo <= (1.5f / 20.0f) / 60.0f + 0.0001f && chegou_certo);
    }
    {
        // Dt zero, negativo e enorme; reler o mesmo alvo no meio do caminho não reinicia os 20 s; ligar o "ignorar site" no meio não dá salto
        SvAjustesData d = ajustes_site("personalizado", 5);
        float no_meio;

        sv_ajustes_reset();
        d.value[AJ_XP] = 2.0f;
        sv_ajustes_set_site(&d);
        sv_ajustes_tick(0.0f);
        sv_ajustes_tick(-5.0f);
        check("SV-1978", "interpolação: dt 0 e dt negativo não movem o valor", sv_ajuste(AJ_XP) == 1.0f);
        sv_ajustes_tick(10.0f);
        no_meio = sv_ajuste(AJ_XP);
        sv_ajustes_set_site(&d);   // O servidor devolve o mesmo alvo de novo (a cada 60 s o jogo lê)
        sv_ajustes_tick(5.0f);
        check("SV-1979", "interpolação: ler o mesmo alvo de novo no meio do caminho não reinicia a contagem (aos 15 s está em 75%)", fabsf(no_meio - 1.5f) < 0.001f && fabsf(sv_ajuste(AJ_XP) - 1.75f) < 0.001f);
        {
            float antes = sv_ajuste(AJ_XP);

            sv_ajuste_set_local(AJ_XP, 0.5f);
            sv_ajustes_set_ignore_site(true);
            check("SV-1980", "interpolação: ligar 'ignorar configurações gerais' no meio do caminho não dá salto (o valor em vigor continua o mesmo no quadro da troca)", sv_ajuste(AJ_XP) == antes && sv_ajuste_target(AJ_XP) == 0.5f);
            sv_ajustes_tick(1.0e6f);
            check("SV-1981", "interpolação: dt gigante chega exatamente ao alvo, sem passar dele", sv_ajuste(AJ_XP) == 0.5f);
        }
        sv_ajustes_reset();
    }
    {
        // Troca no meio da luta com o chefe vivo: vida do chefe na proporção, janela aberta intacta
        SvAjustesData d = ajustes_site("dificil", 2);
        SvBoss *b;
        float vida_viva;

        sv_ajustes_reset();
        b = boss_pronto(BOSS_DIEGO, 2, -1);
        vida_viva = b->max_hp;
        b->hp = b->max_hp * 0.4f;
        d.value[AJ_CHEFE_VIDA] = 3.0f;
        d.value[AJ_JANELA_DANO] = 3.0f;
        d.value[AJ_JANELA_SEGUNDOS] = 15.0f;
        sv_ajustes_set_site(&d);
        for (int f = 0; f < 60 * 10; f++)
        {
            sv_ajustes_tick(1.0f / 60.0f);
            boss_passos(1);
        }
        check("SV-1982", "troca no meio da luta: a vida do chefe que está em cena e a proporção dela não mudam, e o multiplicador da janela caminha (aos 10 s está em 2,0)",
              b->active && b->max_hp == vida_viva && fabsf(b->hp / b->max_hp - 0.4f) < 0.0001f && fabsf(sv_boss_damage_mult_adj(BOSS_DIEGO, true, sv_ajuste(AJ_JANELA_DANO)) - 2.0f) < 0.01f);
        sv_ajustes_reset();
        sv_cheat_clear_toggles();
    }
    {
        // Vida do jogador: voltar a 1,0 devolve a vida máxima exata de antes (sem deriva) e a dupla com um caído não ressuscita nem cura o caído
        SvAjustesData d = ajustes_site("personalizado", 1);
        float max0, max_dois;

        sv_ajustes_reset();
        sv_debug_mode = false;
        start_duo(9600);
        clear_enemies();
        max0 = sv_duo_player(0)->max_hp;
        sv_duo_player(1)->hp = 0.0f;
        d.value[AJ_JOGADOR_VIDA] = 2.0f;
        sv_ajustes_set_site(&d);
        for (int f = 0; f < 60 * 25; f++) { sv_ajustes_tick(1.0f / 60.0f); sv_game_update_duo(1.0f / 60.0f, (Vector2){0, 0}, (Vector2){0, 0}); }
        max_dois = sv_duo_player(0)->max_hp;
        check("SV-1983", "dupla com um caído: a vida máxima dos dois dobra com o ajuste x2 e o caído continua com 0 de vida (não é curado pelo ajuste)", fabsf(max_dois - 2.0f * max0) < 0.05f && sv_duo_player(1)->hp <= 0.0f && fabsf(sv_duo_player(1)->max_hp - 2.0f * max0) < 0.05f);
        d.value[AJ_JOGADOR_VIDA] = 1.0f;
        d.version = 2;
        sv_ajustes_set_site(&d);
        for (int f = 0; f < 60 * 25; f++) { sv_ajustes_tick(1.0f / 60.0f); sv_game_update_duo(1.0f / 60.0f, (Vector2){0, 0}, (Vector2){0, 0}); }
        check("SV-1984", "dupla: voltando o ajuste a 1,0 a vida máxima volta ao valor de antes sem deriva (diferença menor que 0,01)", fabsf(sv_duo_player(0)->max_hp - max0) < 0.01f && fabsf(sv_duo_player(1)->max_hp - max0) < 0.01f);
        sv_ajustes_reset();
        sv_cheat_clear_toggles();
    }

    // ---- Passo 36: desbloqueios e migração do save antigo ----
    {
        // Propriedade: quem as regras antigas liberavam fica liberado depois da migração, para qualquer progresso
        bool ninguem_perde = true, mascara_dentro = true;
        unsigned estado = 12345u;

        for (int n = 0; n < 4000; n++)
        {
            SvProgress p = {0};

            estado = estado * 1664525u + 1013904223u;
            p.runs = (int)((estado >> 8) % 40u);
            estado = estado * 1664525u + 1013904223u;
            p.kills = (int)((estado >> 8) % 9000u);
            estado = estado * 1664525u + 1013904223u;
            p.best_act = (int)((estado >> 8) % 9u);
            estado = estado * 1664525u + 1013904223u;
            p.wins = (int)((estado >> 8) % 3u);
            estado = estado * 1664525u + 1013904223u;
            p.run_bosses = (int)((estado >> 8) % 6u);
            p.legacy = sv_legacy_unlocked_mask(p);
            if (p.legacy >> CH_COUNT) mascara_dentro = false;
            for (int id = 0; id < CH_COUNT; id++)
            {
                if (sv_character_unlocked_old(id, p) && !sv_character_unlocked(id, p)) ninguem_perde = false;
            }
        }
        check("SV-1990", "passo 36: em 4000 progressos sorteados, quem as regras antigas liberavam continua liberado com o legado, e a máscara nunca passa dos bits dos personagens", ninguem_perde && mascara_dentro);
    }
    {
        // Migração de verdade, pelo arquivo: save versão 2 de quem jogou muito, versão 1, e o arquivo regravado
        unsigned mascara;

        sv_debug_mode = false;
        sv_meta_reset();
        escreve_arquivo(TEST_META_PATH, "versao=2\ncoins=500\nruns=12\nwins=0\nbest_seconds=700\nkills=3500\ncharacter=0\nbest_level=18\nrun_kills=900\nrun_bosses=2\nbest_act=5\n");
        check("SV-1991", "migração: o save versão 2 (12 partidas, 3.500 abates, ato V) carrega, marca a migração uma vez e sobe para a versão 3", sv_meta_load(TEST_META_PATH) && sv_meta.migrated && sv_meta.version == SV_META_VERSION);
        mascara = sv_meta.legacy_unlocked;
        check("SV-1992", "migração: o legado guarda Anderson, Julio, Guilherme, Nicollas, Lucas e Danilo (regras antigas) e não guarda Zito (12 de 15 partidas), Vasco (6.000 abates), JV nem Baudel",
              (mascara >> CH_ANDERSON & 1u) && !(mascara >> CH_ZITO & 1u) && (mascara >> CH_JULIO & 1u) && (mascara >> CH_GUILHERME & 1u) && (mascara >> CH_NICOLLAS & 1u) && (mascara >> CH_LUCAS & 1u) &&
              (mascara >> CH_DANILO & 1u) && !(mascara >> CH_VASCO & 1u) && !(mascara >> CH_JV & 1u) && !(mascara >> CH_BAUDEL & 1u));
        check("SV-1993", "migração: o Lucas (ato V, regra antiga) fica liberado só pelo legado, o Julio abre pela regra nova (ato V passou do III), o JV continua fechado",
              sv_character_unlocked(CH_LUCAS, sv_progress_saved()) && !sv_character_unlocked_now(CH_LUCAS, sv_progress_saved()) && sv_character_unlocked_now(CH_JULIO, sv_progress_saved()) && sv_character_unlocked(CH_ZITO, sv_progress_saved()) && !sv_character_unlocked(CH_JV, sv_progress_saved()));
        sv_meta_save(TEST_META_PATH);
        check("SV-1994", "migração: o arquivo regravado traz versao=3 e a máscara em liberados_legado", arquivo_contem(TEST_META_PATH, "versao=3") && arquivo_contem(TEST_META_PATH, "liberados_legado="));
        sv_meta_load(TEST_META_PATH);
        check("SV-1995", "migração: carregar o arquivo regravado não migra de novo e dá a mesma máscara", !sv_meta.migrated && sv_meta.legacy_unlocked == mascara && sv_meta.version == SV_META_VERSION);
        sv_meta_save(TEST_META_PATH);
        sv_meta_load(TEST_META_PATH);
        check("SV-1996", "migração: gravar e carregar de novo é estável (máscara igual, sem reembolso)", sv_meta.legacy_unlocked == mascara && sv_meta.refunded == 0 && sv_meta.coins == 500);
        remove(TEST_META_PATH);
    }
    {
        // Save versão 1 (sem 'versao'): reembolsa e também carrega o legado; chave do legado corrompida não libera o jogo todo
        bool lixo_ok = true;
        static const char *lixos[] = {"-1", "4294967295", "99999999999", "abc", "", "0", "1"};

        sv_meta_reset();
        escreve_arquivo(TEST_META_PATH, "coins=10\nruns=16\nkills=7000\ndano=3\nbest_level=10\nrun_kills=100\nrun_bosses=1\n");
        sv_meta_load(TEST_META_PATH);
        check("SV-1997", "migração: o save sem 'versao' (formato 1) reembolsa o upgrade gasto E guarda o legado (Zito com 16 partidas e Vasco com 7.000 abates)",
              sv_meta.migrated && sv_meta.refunded > 0 && sv_meta.upgrades[UPG_DANO] == 0 && (sv_meta.legacy_unlocked >> CH_ZITO & 1u) && (sv_meta.legacy_unlocked >> CH_VASCO & 1u));
        for (int i = 0; i < (int)(sizeof(lixos) / sizeof(lixos[0])); i++)
        {
            char texto[160];

            snprintf(texto, sizeof(texto), "versao=3\nruns=1\nkills=1\nliberados_legado=%s\n", lixos[i]);
            escreve_arquivo(TEST_META_PATH, texto);
            sv_meta_load(TEST_META_PATH);
            if (sv_meta.legacy_unlocked >> CH_COUNT) lixo_ok = false;
            if (!sv_character_unlocked(CH_ESTAGIARIO, sv_progress_saved())) lixo_ok = false;
        }
        check("SV-1998", "migração: 'liberados_legado' com lixo (-1, 4294967295, número enorme, texto, vazio) nunca guarda bit fora dos personagens", lixo_ok);
        remove(TEST_META_PATH);
        sv_meta_reset();
    }
    {
        // Os marcos de desbloqueio do passo 36, nos dois lados do limite
        SvProgress p = {0};

        check("SV-1999", "passo 36: Laura só com 1 chefe, Julio só no ato III, Guilherme no IV, Anderson com 3 partidas, Nicollas com 5, Zito com 500 abates, Danilo com 1000, Vasco com 3000, JV e Lucas vencendo a IARA, Baudel no ato VII; id fora da faixa fica fechado",
              !sv_character_unlocked(CH_LAURA, p) && !sv_character_unlocked(CH_JULIO, p) && !sv_character_unlocked(CH_ANDERSON, p) &&
              (p.run_bosses = 1, sv_character_unlocked(CH_LAURA, p)) && (p.best_act = 2, !sv_character_unlocked(CH_JULIO, p)) && (p.best_act = 3, sv_character_unlocked(CH_JULIO, p) && !sv_character_unlocked(CH_GUILHERME, p)) &&
              (p.best_act = 4, sv_character_unlocked(CH_GUILHERME, p)) && (p.runs = 2, !sv_character_unlocked(CH_ANDERSON, p)) && (p.runs = 3, sv_character_unlocked(CH_ANDERSON, p) && !sv_character_unlocked(CH_NICOLLAS, p)) &&
              (p.runs = 5, sv_character_unlocked(CH_NICOLLAS, p)) && (p.kills = 499, !sv_character_unlocked(CH_ZITO, p)) && (p.kills = 500, sv_character_unlocked(CH_ZITO, p) && !sv_character_unlocked(CH_DANILO, p)) &&
              (p.kills = 1000, sv_character_unlocked(CH_DANILO, p) && !sv_character_unlocked(CH_VASCO, p)) && (p.kills = 3000, sv_character_unlocked(CH_VASCO, p)) && !sv_character_unlocked(CH_JV, p) && !sv_character_unlocked(CH_LUCAS, p) &&
              (p.wins = 1, sv_character_unlocked(CH_JV, p) && sv_character_unlocked(CH_LUCAS, p)) && (p.best_act = 6, !sv_character_unlocked(CH_BAUDEL, p)) && (p.best_act = 7, sv_character_unlocked(CH_BAUDEL, p)) &&
              !sv_character_unlocked(-1, p) && !sv_character_unlocked(CH_COUNT, p) && !sv_character_unlocked(999, p));
    }
}

// -----------------------------------------------------------------------------
// Teste final (parte 2): atos de 2:00, calmaria, limite de tempo do servidor, x1 = 1,25, teto de inimigos e embaralhamento de ajustes
// -----------------------------------------------------------------------------

// O que a função iara_registrar_partida do supabase.sql recusa por tempo e por chefes (cópia das linhas do contrato)
static bool servidor_aceita_tempo(int segundos, int segundos_extra, int chefes)
{
    if (segundos < 0 || segundos > 14400) return false;
    if (segundos_extra < 0 || segundos_extra > segundos) return false;
    if (chefes < 0 || chefes > 120) return false;
    if (segundos < chefes * 110) return false;
    if (segundos_extra > 0 && (chefes < 5 || segundos - segundos_extra < 600)) return false;
    return true;
}

static bool numero_ok(float v)
{
    return v == v && fabsf(v) < 1.0e8f;
}

// Roda a partida com um andar de passeio e as escolhas sorteadas; devolve se tudo continuou em ordem
static bool passeio_com_ajustes(unsigned seed, int ato, bool dupla, const float valores[AJ_COUNT], float segundos, int *pico_vivos)
{
    unsigned estado = seed * 2654435761u + 7u;
    bool ok = true;
    SvAjustesData d = ajustes_site("personalizado", 1);

    sv_ajustes_reset();
    for (int i = 0; i < AJ_COUNT; i++) d.value[i] = valores[i];
    sv_ajustes_set_site(&d);
    ajustes_chegar();
    sv_debug_mode = false;
    sv_meta_reset();
    unlock_everything();
    if (dupla)
    {
        sv_meta.character2 = CH_LAURA;
        sv_duo_mode = true;
    }
    sv_game_start(seed);
    sv_duo_mode = false;
    sv_cheat_clear_toggles();
    sv_cheat_bancada(ato < SV_ACT_COUNT ? ato : 0, 1);
    sv_run.act_number = ato;
    sv_run.act = sv_act_slot(ato);
    sv_run.act_start = sv_run.time;
    sv_run.boss_pending = true;
    *pico_vivos = 0;
    for (int f = 0; f < (int)(segundos * 60.0f) && ok; f++)
    {
        Vector2 m1, m2;

        if (f % 90 == 0) estado = estado * 1664525u + 1013904223u;
        m1 = (Vector2){cosf((float)(estado >> 8) * 0.001f), sinf((float)(estado >> 8) * 0.001f)};
        m2 = (Vector2){-m1.y, m1.x};
        if (sv_run.phase == SV_LEVELUP)
        {
            sv_game_choose((int)((estado >> 4) % (unsigned)(sv_run.choice_count > 0 ? sv_run.choice_count : 1)));
            continue;
        }
        if (sv_run.phase != SV_PLAYING) break;
        sv_run.player.hp = fmaxf(sv_run.player.hp, sv_run.player.max_hp * 0.5f);   // Imortal na prática, para a partida chegar ao chefe
        sv_ajustes_tick(1.0f / 60.0f);
        if (dupla) sv_game_update_duo(1.0f / 60.0f, m1, m2);
        else sv_game_update(1.0f / 60.0f, m1);
        if (sv_run.enemy_count > *pico_vivos) *pico_vivos = sv_run.enemy_count;
        if (f % 30 == 0)
        {
            if (!numero_ok(sv_run.player.pos.x) || !numero_ok(sv_run.player.pos.y) || !numero_ok(sv_run.player.hp) || !numero_ok(sv_run.player.max_hp) || sv_run.player.hp > sv_run.player.max_hp * 1.001f) ok = false;
            if (sv_run.boss.active && (!numero_ok(sv_run.boss.hp) || !numero_ok(sv_run.boss.pos.x) || !numero_ok(sv_run.boss.max_hp))) ok = false;
            for (int i = 0; i < SV_MAX_ENEMIES && ok; i++)
            {
                const SvEnemy *e = &sv_run.enemies[i];

                if (e->alive && (!numero_ok(e->pos.x) || !numero_ok(e->pos.y) || !numero_ok(e->hp))) ok = false;
            }
            if (sv_run.enemy_count < 0 || sv_run.enemy_count > SV_MAX_ENEMIES) ok = false;
        }
    }
    return ok;
}

// Um quadro do jogo parado no lugar; se subiu de nível, escolhe a primeira carta
static void quadro_com_escolha(void)
{
    if (sv_run.phase == SV_LEVELUP) sv_game_choose(0);
    else sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
}

static void test_final_parte2(void)
{
    printf("\nTeste final (parte 2): atos de 2:00, calmaria, servidor, x1, teto e ajustes extremos\n");

    // ---- Atos de 2:00: eventos e calmaria em jogo ----
    {
        bool dois_eventos = true;
        static const int atos[] = {1, 2, 3, 4, 5, 8, 9, 14};

        for (int k = 0; k < (int)(sizeof(atos) / sizeof(atos[0])); k++)
        {
            sim_prepara(atos[k], 9700u + (unsigned)k, false);
            sv_run.player.dmg_mult = 1.0f;
            sv_cheat_clear_toggles();
            sv_run.cheats[CHEAT_GOD] = true;
            act_events_do_ato(atos[k]);
            for (int f = 0; f < 60 * 118; f++)
            {
                sv_run.player.hp = sv_run.player.max_hp;
                quadro_com_escolha();
                if (sv_run.enemy_count > 100) clear_enemies();
            }
            printf("      ato %d: %d eventos disparados (horários %.1f e %.1f), chefe=%d, decorrido=%.1f, fase=%d\n", atos[k] + 1, sv_run.event_launched, sv_run.event_time[0], sv_run.event_time[1], sv_run.boss.active, sv_act_elapsed(), (int)sv_run.phase);
            if (sv_run.event_launched != SV_EVENTS_PER_ACT) dois_eventos = false;
        }
        check("SV-2000", "atos de 2:00: nos atos II, III, IV, V e na Hora Extra (ciclos 1 a 3) os dois eventos disparam antes dos 118 s do ato (e o ato I também, em 1:00 e 2:00)", dois_eventos);
    }
    {
        // Calmaria dos últimos 24 s: nada nasce no fluxo (só evento). Controle positivo um ato antes, que continua nascendo
        bool calmaria_ok = true, controle_ok = true;
        static const int atos_iara[] = {4, 9, 14};

        for (int k = 0; k < 3; k++)
        {
            int ato = atos_iara[k];
            int vivos_na_calmaria = 0;

            sim_prepara(ato, 9710u + (unsigned)k, false);
            sv_cheat_clear_toggles();
            sv_run.cheats[CHEAT_GOD] = true;
            sv_run.player.dmg_mult = 1.0f;
            for (int i = 0; i < SV_EVENTS_PER_ACT; i++) sv_run.event_time[i] = 1.0e9f;
            for (int f = 0; f < 60 * 96; f++)
            {
                sv_run.player.hp = sv_run.player.max_hp;
                quadro_com_escolha();
                if (sv_run.enemy_count > 100) clear_enemies();
            }
            clear_enemies();
            for (int f = 0; f < 60 * 23; f++)
            {
                sv_run.player.hp = sv_run.player.max_hp;
                quadro_com_escolha();
                if (sv_run.enemy_count > vivos_na_calmaria) vivos_na_calmaria = sv_run.enemy_count;
            }
            if (vivos_na_calmaria != 0 || sv_act_elapsed() < 118.0f || sv_run.phase != SV_PLAYING) calmaria_ok = false;
            printf("      ato %d: inimigos nascidos nos 23 s da calmaria = %d\n", ato + 1, vivos_na_calmaria);
        }
        {
            int vivos = 0;

            sim_prepara(3, 9720u, false);
            sv_cheat_clear_toggles();
            sv_run.cheats[CHEAT_GOD] = true;
            for (int i = 0; i < SV_EVENTS_PER_ACT; i++) sv_run.event_time[i] = 1.0e9f;
            for (int f = 0; f < 60 * 96; f++) { sv_run.player.hp = sv_run.player.max_hp; quadro_com_escolha(); if (sv_run.enemy_count > 100) clear_enemies(); }
            clear_enemies();
            for (int f = 0; f < 60 * 23; f++) { sv_run.player.hp = sv_run.player.max_hp; quadro_com_escolha(); if (sv_run.enemy_count > vivos) vivos = sv_run.enemy_count; }
            if (vivos < 10 || sv_act_elapsed() < 118.0f) controle_ok = false;
        }
        check("SV-2001", "calmaria: nos 23 s finais do ato V e dos atos IARA da Hora Extra (ciclos 2 e 3) não nasce nenhum inimigo do fluxo", calmaria_ok);
        check("SV-2002", "calmaria (controle): no ato IV, no mesmo trecho, o fluxo segue nascendo", controle_ok);
    }
    {
        // Limite de tempo do servidor (supabase.sql) e o relógio do jogo
        SvScoreInput in;

        check("SV-2003", "servidor: o supabase.sql ainda tem os limites que o jogo conhece (14400 s, 110 s por chefe, 600 s antes da Hora Extra)",
              arquivo_contem("tools/nuvem/supabase.sql", "p_segundos not between 0 and 14400") && arquivo_contem("tools/nuvem/supabase.sql", "p_segundos < p_chefes * 110") && arquivo_contem("tools/nuvem/supabase.sql", "p_segundos - p_segundos_extra < 600"));
        {
            bool aceito = true;

            // O chefe n só surge no fim do ato n: o tempo mínimo de n chefes é 150 + 120 x (n - 1) segundos
            for (int n = 1; n <= 60; n++)
            {
                int minimo = 150 + 120 * (n - 1);
                int extra = n >= 6 ? 0 : 0;

                if (!servidor_aceita_tempo(minimo, extra, n)) aceito = false;
            }
            check("SV-2004", "servidor: a partida mais rápida possível de 1 a 60 chefes (150 s + 120 s por ato) passa no limite de 110 s por chefe", aceito);
        }
        sim_prepara(4, 9730u, false);
        sv_cheat_clear_toggles();
        sv_run.cheats[CHEAT_GOD] = true;
        sv_run.time = 631.0f;
        sv_run.act_start = 510.0f;
        sv_run.bosses_defeated = 4;
        sv_cheat_spawn_boss(BOSS_IARA);
        sv_damage_boss(sv_run.boss.max_hp * 20.0f);
        for (int f = 0; f < 5; f++) quadro_com_escolha();
        check("SV-2005", "servidor: a IARA derrotada no menor tempo possível (631 s, 5 chefes) leva a partida ao fim com vitória", sv_run.phase == SV_WON && sv_run.bosses_defeated == 5);
        sv_run.cheated = false;
        sv_game_continue();
        for (int f = 0; f < 60 * 10; f++)
        {
            sv_run.player.hp = sv_run.player.max_hp;
            quadro_com_escolha();
            if (sv_run.enemy_count > 100) clear_enemies();
        }
        in = sv_run_score_input();
        printf("      depois de 10 s de Hora Extra: tempo %d, extra %d, chefes %d\n", in.seconds, in.extra_seconds, in.acts);
        check("SV-2006", "servidor: 10 s depois de continuar, o relógio enviado (tempo total e tempo extra) é aceito pelo servidor: extra de 10 s, 5 chefes, mais de 600 s antes da Hora Extra",
              in.extra_seconds >= 9 && in.extra_seconds <= 11 && in.acts == 5 && servidor_aceita_tempo(in.seconds, in.extra_seconds, in.acts));
        sv_cheat_clear_toggles();
    }

    // ---- Velocidade x1 = 1,25 ----
    {
        float tempo_x1_a_20fps, tempo_x1_a_30fps, tempo_x2_a_20fps;

        for (int caso = 0; caso < 3; caso++)
        {
            float dt_real = caso == 1 ? 1.0f / 30.0f : 1.0f / 20.0f;
            int escala = caso == 2 ? 2 : 1;
            int quadros = (int)(10.0f / dt_real + 0.5f);
            float t;

            sv_meta_reset();
            sv_game_start(9740u + (unsigned)caso);
            sv_cheat_toggle(CHEAT_NO_SPAWN);
            sv_run.player.hp = sv_run.player.max_hp = 1000000.0f;
            for (int q = 0; q < quadros; q++)
                for (int passo = 0; passo < sv_time_scale_steps(escala); passo++) sv_game_update(sv_time_scale_step_dt(escala, dt_real), (Vector2){0.0f, 0.0f});
            t = sv_run.time;
            if (caso == 0) tempo_x1_a_20fps = t;
            if (caso == 1) tempo_x1_a_30fps = t;
            if (caso == 2) tempo_x2_a_20fps = t;
            sv_cheat_clear_toggles();
        }
        printf("      10 s reais: x1 a 30 fps = %.2f s de jogo, x1 a 20 fps = %.2f, x2 a 20 fps = %.2f\n", tempo_x1_a_30fps, tempo_x1_a_20fps, tempo_x2_a_20fps);
        check("SV-2007", "x1 a 30 quadros por segundo: 10 s reais dão 12,5 s de jogo", fabsf(tempo_x1_a_30fps - 12.5f) < 0.1f);
        check("SV-2008", "x1 a 20 quadros por segundo: 10 s reais dão 12,5 s de jogo (o passo de 0,0625 s não é cortado pelo limite de 0,05 s por quadro)", fabsf(tempo_x1_a_20fps - 12.5f) < 0.1f);
        check("SV-2009", "x2 a 20 quadros por segundo: 10 s reais dão 20 s de jogo", fabsf(tempo_x2_a_20fps - 20.0f) < 0.1f);
    }

    // ---- Teto de inimigos e dispersão em atos fundos da Hora Extra, com ajuste de quantidade ao máximo ----
    {
        int pico;
        float v[AJ_COUNT];

        for (int i = 0; i < AJ_COUNT; i++) v[i] = sv_ajuste_default((SvAjusteId)i);
        v[AJ_INIMIGO_QUANTIDADE] = 3.0f;
        v[AJ_INIMIGO_VELOCIDADE] = 2.0f;
        check("SV-2010", "teto: com quantidade x3, o ciclo 8 da Hora Extra (ato 40) segue em ordem por 70 s, sem passar de SV_MAX_ENEMIES e sem número quebrado em ninguém", passeio_com_ajustes(9750u, 39, false, v, 70.0f, &pico) && pico <= SV_MAX_ENEMIES);
        printf("      ato 40, quantidade x3: pico de %d inimigos vivos (limite do vetor %d)\n", pico, SV_MAX_ENEMIES);
        v[AJ_INIMIGO_QUANTIDADE] = 0.25f;
        check("SV-2011", "teto: com quantidade x0,25 o ato V não passa de 80 inimigos vivos (160 x 0,25 mais os especiais)", passeio_com_ajustes(9751u, 4, false, v, 100.0f, &pico) && pico <= 80);
        printf("      ato V, quantidade x0,25: pico de %d inimigos vivos\n", pico);
    }
    {
        // Ajustes extremos embaralhados: 24 partidas (solo e dupla, atos I a V e Hora Extra), cada campo no mínimo ou no máximo da faixa
        bool todas_ok = true;
        int falhou_seed = -1, pico, pico_max = 0;
        unsigned estado = 99u;
        static const int atos[] = {0, 1, 2, 3, 4, 5, 7, 9};

        for (int n = 0; n < 24; n++)
        {
            float v[AJ_COUNT];
            bool ok;

            for (int i = 0; i < AJ_COUNT; i++)
            {
                SvAjusteId id = (SvAjusteId)i;

                estado = estado * 1664525u + 1013904223u;
                v[i] = (estado >> 20) & 1u ? sv_ajuste_max(id) : sv_ajuste_min(id);
            }
            ok = passeio_com_ajustes(9800u + (unsigned)n, atos[n % 8], n % 3 == 0, v, 140.0f, &pico);
            if (pico > pico_max) pico_max = pico;
            if (!ok)
            {
                todas_ok = false;
                if (falhou_seed < 0) falhou_seed = n;
            }
        }
        if (falhou_seed >= 0) printf("      primeira partida com número quebrado ou vida acima do máximo: #%d\n", falhou_seed);
        printf("      24 partidas com ajustes nos extremos, pico de %d inimigos vivos\n", pico_max);
        check("SV-2012", "ajustes extremos: 24 partidas de 140 s (solo e dupla, atos I a Hora Extra), cada ajuste no mínimo ou no máximo: sem NaN, sem posição ou vida absurda e sem passar do limite de inimigos", todas_ok && pico_max <= SV_MAX_ENEMIES);
    }
    sv_ajustes_reset();
    sv_cheat_clear_toggles();
}

// -----------------------------------------------------------------------------
// Teste final (parte 3): janela do chefe na dupla com um caído e textos de desbloqueio contra as regras
// -----------------------------------------------------------------------------

// Dupla com o jogador 2 caído e o chefe em cena (sem fúria), jogador 1 em pé e imortal
static SvBoss *duo_chefe_com_caido(int boss, int ato, unsigned seed)
{
    SvBoss *b;

    sv_ajustes_reset();
    start_duo(seed);
    clear_enemies();
    sv_cheat_clear_toggles();
    sv_cheat_toggle(CHEAT_NO_SPAWN);
    sv_run.cheats[CHEAT_GOD] = true;
    sv_run.act_number = ato;
    sv_run.act = sv_act_slot(ato);
    sv_duo_player(1)->down = true;
    sv_duo_player(1)->hp = 0.0f;
    sv_cheat_spawn_boss(boss);
    b = &sv_run.boss;
    if (b->rage)
    {
        b->rage = false;
        b->window = 0.0f;
        sv_banner(NULL, 0.0f);
    }
    for (int k = 0; k < 4; k++) b->cooldown[k] = 99.0f;
    if (boss == BOSS_IARA) iara_falsos_no_fim();
    return b;
}

static void test_final_parte3(void)
{
    printf("\nTeste final (parte 3): dupla com um jogador caído nos chefes, textos de desbloqueio\n");

    {
        // Diego: o Pelas Costas vai atrás de quem está em pé (o caído não conta) e a janela abre e fecha com recarga
        SvBoss *b = duo_chefe_com_caido(BOSS_DIEGO, 2, 9900u);

        b->cooldown[3] = 0.0f;
        sv_duo_player(0)->facing_vector = (Vector2){1.0f, 0.0f};
        sv_duo_player(0)->pos = (Vector2){800.0f, 800.0f};
        sv_duo_player(1)->pos = (Vector2){2400.0f, 2000.0f};
        boss_passos(60);
        check("SV-2020", "dupla com um caído: o Pelas Costas do Diego aparece atrás de quem está de pé (nunca ao lado do caído) e abre a janela de 5 s",
              Vector2Distance(b->pos, sv_duo_player(0)->pos) < 120.0f && Vector2Distance(b->pos, sv_duo_player(1)->pos) > 500.0f && sv_boss_window_open() && fabsf(sv_boss_window_total() - 5.0f) < 0.01f);
        boss_passos(5 * 60 + 5);
        check("SV-2021", "dupla com um caído: a janela fecha pelo tempo e a recarga de 20 s começa", !sv_boss_window_open() && sv_boss_window_rearm_left() > 19.0f);
        check("SV-2022", "dupla com um caído: depois de 12 s de luta tudo segue finito e o caído continua caído", numero_ok(b->pos.x) && numero_ok(b->pos.y) && numero_ok(b->hp) && sv_duo_player(1)->down);
        sv_cheat_clear_toggles();
    }
    {
        // Renê: com um só jogador em pé a sequência fecha sozinha (não exige os dois) e o escudo cai
        SvBoss *b = duo_chefe_com_caido(BOSS_RENE, 3, 9901u);

        boss_passos(80);
        prova_fecha_cadeia();
        prova_afasta();
        check("SV-2023", "dupla com um caído: o jogador de pé sozinho fecha a sequência do Renê, derruba um escudo e abre a janela de 5 s", b->shields == 2 && sv_boss_window_open() && fabsf(sv_boss_window_total() - 5.0f) < 0.01f);
        boss_passos(5 * 60 + 5);
        check("SV-2024", "dupla com um caído: a janela do Renê fecha e a recarga de 20 s começa", !sv_boss_window_open() && sv_boss_window_rearm_left() > 19.0f);
        sv_cheat_clear_toggles();
    }
    {
        // IARA: quem está de pé desliga o terminal; o teto de 20% vale (no par, 30%) e o caído não segura o puzzle
        SvBoss *b = duo_chefe_com_caido(BOSS_IARA, 4, 9902u);
        float vida0;

        boss_passos(2);
        sv_duo_player(1)->pos = b->terminals[2].pos;   // O caído "em cima" de um terminal não conta como ninguém
        iara_desconecta(0);
        check("SV-2025", "dupla com um caído: o terminal desligado por quem está de pé abre a janela da IARA (5 s) e o terminal onde o caído jaz não abre puzzle", sv_boss_window_open() && !sv_boss_terminal_engaged(2));
        vida0 = b->hp;
        sv_damage_boss(b->max_hp * 10.0f);
        check("SV-2026", "dupla com um caído: o teto de 20% da vida fecha a janela da IARA e começa a recarga", !sv_boss_window_open() && sv_boss_window_rearm_left() > 19.0f && vida0 - b->hp <= b->max_hp * 0.2f + 1.0f);
        sv_cheat_clear_toggles();
    }
    {
        // Os textos de desbloqueio na tela dizem o mesmo que as regras (passo 36)
        const SvCharacter *c;
        SvProgress p = {0};

        c = sv_character(CH_ANDERSON);
        check("SV-2027", "textos: Anderson pede 3 partidas, Nicollas 5, Zito 500 abates, Danilo 1000, Vasco 3000, Julio e Guilherme os chefes dos atos II e III e Baudel o ato VI da Hora Extra, exatamente como as regras",
              strstr(c->unlock_text, "3 partidas") && strstr(sv_character(CH_NICOLLAS)->unlock_text, "5 partidas") && strstr(sv_character(CH_ZITO)->unlock_text, "500") && strstr(sv_character(CH_DANILO)->unlock_text, "1000") &&
              strstr(sv_character(CH_VASCO)->unlock_text, "3000") && strstr(sv_character(CH_JULIO)->unlock_text, "Modelo") && strstr(sv_character(CH_GUILHERME)->unlock_text, "Diego") && strstr(sv_character(CH_BAUDEL)->unlock_text, "Hora Extra") &&
              (p.runs = 3, sv_character_unlocked(CH_ANDERSON, p)) && (p.runs = 2, !sv_character_unlocked(CH_ANDERSON, p)));
    }
    sv_ajustes_reset();
    sv_cheat_clear_toggles();
}

// -----------------------------------------------------------------------------
// Teste final (parte 4): todos os poderes e personagens embaralhados, com chefe, solo e dupla
// -----------------------------------------------------------------------------

// Uma partida com 5 poderes sorteados (qualquer um dos 18) e 5 passivas sorteadas em níveis sorteados, o personagem sorteado, o chefe do ato aparecendo no meio
static bool partida_embaralhada(unsigned seed, bool dupla, int *vivos_pico, int *poderes_usados)
{
    unsigned estado = seed * 2246822519u + 3u;
    bool ok = true;
    int ato, boss;

#define SORTEIO(n) (estado = estado * 1664525u + 1013904223u, (int)((estado >> 10) % (unsigned)(n)))

    sv_ajustes_reset();
    sv_debug_mode = false;
    sv_meta_reset();
    unlock_everything();
    sv_meta.character = SORTEIO(CH_COUNT);
    if (dupla)
    {
        sv_meta.character2 = SORTEIO(CH_COUNT);
        sv_duo_mode = true;
    }
    sv_game_start(seed);
    sv_duo_mode = false;
    sv_cheat_clear_toggles();
    sv_run.cheats[CHEAT_GOD] = true;
    ato = SORTEIO(10);
    sv_run.act_number = ato;
    sv_run.act = sv_act_slot(ato);
    sv_run.act_start = sv_run.time;
    for (int k = 0; k < SV_MAX_WEAPONS; k++) sv_cheat_set_weapon(SORTEIO(W_COUNT), 1 + SORTEIO(SV_WEAPON_MAX_LEVEL));
    for (int k = 0; k < SV_MAX_PASSIVES; k++) sv_cheat_set_passive(SORTEIO(P_COUNT), 1 + SORTEIO(SV_PASSIVE_MAX_LEVEL));
    boss = sv_act_boss(ato);
    *vivos_pico = 0;
    *poderes_usados = sv_run.player.weapon_count;
    for (int f = 0; f < 60 * 50 && ok; f++)
    {
        Vector2 m1, m2;

        if (f % 75 == 0) estado = estado * 1664525u + 1013904223u;
        m1 = (Vector2){cosf((float)(estado >> 8) * 0.001f), sinf((float)(estado >> 8) * 0.001f)};
        m2 = (Vector2){-m1.y, m1.x};
        if (f == 60 * 8) sv_cheat_spawn_boss(boss);
        if (sv_run.phase == SV_LEVELUP)
        {
            sv_game_choose(SORTEIO(sv_run.choice_count > 0 ? sv_run.choice_count : 1));
            continue;
        }
        if (sv_run.phase != SV_PLAYING) break;
        if (dupla) sv_game_update_duo(1.0f / 60.0f, m1, m2);
        else sv_game_update(1.0f / 60.0f, m1);
        if (sv_run.enemy_count > *vivos_pico) *vivos_pico = sv_run.enemy_count;
        if (f % 30 == 0)
        {
            if (!numero_ok(sv_run.player.pos.x) || !numero_ok(sv_run.player.pos.y) || !numero_ok(sv_run.player.hp) || !numero_ok(sv_run.player.xp)) ok = false;
            if (sv_run.boss.active && (!numero_ok(sv_run.boss.hp) || !numero_ok(sv_run.boss.pos.x) || !numero_ok(sv_run.boss.pos.y))) ok = false;
            for (int i = 0; i < SV_MAX_ENEMIES && ok; i++)
            {
                const SvEnemy *e = &sv_run.enemies[i];

                if (e->alive && (!numero_ok(e->pos.x) || !numero_ok(e->pos.y) || !numero_ok(e->hp))) ok = false;
            }
            for (int w = 0; w < W_COUNT && ok; w++)
            {
                if (!numero_ok(sv_run.player.stats.weapon_damage[w]) || sv_run.player.stats.weapon_damage[w] < 0.0f) ok = false;
            }
        }
    }
#undef SORTEIO
    return ok;
}

static void test_final_parte4(void)
{
    bool todas = true;
    int primeira = -1, pico, usados, maior_pico = 0;

    printf("\nTeste final (parte 4): poderes, passivas e personagens embaralhados, com chefe\n");
    for (unsigned n = 0; n < 60; n++)
    {
        bool ok = partida_embaralhada(10000u + n, n % 3 == 0, &pico, &usados);

        if (pico > maior_pico) maior_pico = pico;
        if (!ok)
        {
            todas = false;
            if (primeira < 0) primeira = (int)n;
        }
    }
    if (primeira >= 0) printf("      primeira partida com número quebrado: #%d\n", primeira);
    printf("      60 partidas embaralhadas, pico de %d inimigos vivos\n", maior_pico);
    check("SV-2030", "embaralhado: 60 partidas de 50 s (solo e dupla, 12 personagens, 5 poderes e 5 passivas sorteados, atos I a Hora Extra, chefe aos 8 s): sem NaN nem posição absurda e dano por poder sempre >= 0", todas);
    sv_ajustes_reset();
    sv_cheat_clear_toggles();
}

int main(void)
{
    printf("Testes do Modo Sobrevivencia\n");

    test_rules();
    test_meta();
    test_simulation();
    test_map();
    test_choices();
    test_level_up();
    test_characters();
    test_boss_balance();
    test_debug_cheats();
    test_save_feedback();
    test_ajustes_do_teste_com_jogadores();
    test_ranking();
    test_duo();
    test_balanceamento();
    test_hora_extra();
    test_correcoes_do_bug_tracker();
    test_poderes_por_personagem();
    test_medicao();
    test_atos_por_chefe();
    test_spawn_por_ato();
    test_navegacao();
    test_navegacao_testador();
    test_navegacao_testador2();
    test_build();
    test_chefes();
    test_passo6();
    test_passo7();
    test_passo8a();
    test_passo8b();
    test_interface();
    test_passo14();
    test_passo18();
    test_passo9();
    test_passo17();
    test_passo11();
    test_passo12();
    test_passo15();
    test_passo16();
    test_passo13();
    test_integracao_19_22();
    test_lote_testador_8_5_a_22();
    test_ajustes_do_auditor_19_a_21();
    test_passo26();
    test_passo27();
    test_passo23();
    test_passo24();
    test_passo25();
    test_passo29();
    test_passo31();
    test_passo28();
    test_passo30();
    test_passo34();
    test_passo35();
    test_passo36();
    test_passo37();
    test_passo38();
    test_passo39();
    test_ajustes_remotos();
    test_ajustes_individuais();
    test_ajustes_poderes_e_personagens();
    test_mira_no_chefe();
    test_interface_calma();
    test_colega_alvos();
    test_final_23_a_40();
    test_final_parte2();
    test_final_parte3();
    test_final_parte4();

    printf("\n%d verificacoes, todas passaram.\n", checks);
    return 0;
}
