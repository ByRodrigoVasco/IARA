// Testes do Modo Sobrevivência: regras puras, progresso salvo e uma partida simulada sem janela.
// Compilar e rodar: tools/tests/run_tests.ps1
//   ou: gcc code/tests/test_survival.c code/src/survival/sv_rules.c code/src/survival/sv_meta.c code/src/survival/sv_game.c code/src/survival/sv_boss.c code/src/survival/sv_audio.c code/src/survival/sv_map.c code/src/survival/sv_ranking.c code/src/survival/sv_duo.c code/src/survival/sv_medicao.c -Icode/src/survival -Icode/src/game -o test_survival.exe -lraylib -lopengl32 -lgdi32 -lwinmm && ./test_survival.exe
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
#include "sv_rules.h"
#include "sv_ranking.h"
#include "sv_duo.h"
#include "sv_medicao.h"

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

    check("SV-01", "cada ato tem 2:30 de ondas e o fim do jogo não é mais um relógio de 10 minutos", SV_ACT_SECONDS == 150.0f && SV_CURVA_SECONDS == 600.0f);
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
            if (a > 0 && sv_spawn_rate(a, 0.0f) < sv_spawn_rate(a - 1, 150.0f) - 0.001f) rising = false;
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

    check("SV-05", "a vida dos chefes só sobe e, na Hora Extra, vale a base vezes o ciclo",
          sv_boss_hp_for_act(0) == sv_boss_hp(BOSS_IMPRESSORA) && fabsf(sv_boss_hp_for_act(5) - 1.5f * sv_boss_hp(BOSS_IMPRESSORA)) < 0.01f &&
          fabsf(sv_boss_hp_for_act(14) - 2.0f * sv_boss_hp(BOSS_IARA)) < 0.01f && fabsf(sv_boss_hp_for_act(19) - 2.5f * sv_boss_hp(BOSS_IARA)) < 0.01f);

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
        check("SV-13", "arquivo com lixo não trava e limita o nível ao máximo", sv_meta_load(TEST_META_PATH) && sv_meta.upgrades[UPG_VIDA] == sv_upgrade_max(UPG_VIDA));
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
    check("SV-15", "os upgrades permanentes valem na partida", sv_run.player.max_hp == SV_BASE_HP + 30.0f && sv_run.player.revive_ready);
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
    check("SV-19", "o chefe perde vida e cai", sv_damage_boss(sv_run.boss.max_hp * 2.0f) && !sv_run.boss.active && sv_run.bosses_defeated == 1);

    // Derrotar a IARA vence a partida
    sv_game_start(5);
    sv_run.player.hp = sv_run.player.max_hp = 100000.0f;
    sv_boss_spawn(BOSS_IARA);
    sv_damage_boss(sv_run.boss.max_hp * 2.0f);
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
        check("SV-22", "o Banco de Horas é pago uma vez (moedas + tempo)", first == 12 + 10 && second == 0 && sv_meta.coins == 22 && sv_meta.runs == 1);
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

    // Evoluir o Grampeador do nível 1 para o 2: dano igual, recarga e perfuração mudam
    {
        SvChoice up = {1, W_GRAMPEADOR};

        n = sv_choice_lines(&up, lines);
        check("SV-35", "evoluir um poder mostra só o que muda, de -> para",
              n == 2 && strstr(lines[0], "Recarga: 0,7 s -> 0,6 s") && strstr(lines[1], "Perfuração: 1 -> 2"));
    }

    {
        SvChoice fresh = {0, W_TABELA};

        n = sv_choice_lines(&fresh, lines);
        check("SV-36", "poder novo mostra os atributos do nível 1", n >= 3 && strstr(lines[0], "Dano: 5,5") && !strstr(lines[0], "->"));
    }

    {
        SvChoice pas = {2, P_SAUDE};
        SvChoice pas_up = {3, P_SAUDE};

        n = sv_choice_lines(&pas, lines);
        check("SV-37", "passivo novo mostra o ganho do nível 1", n == 1 && strstr(lines[0], "Vida máxima: +12"));
        sv_run.player.passives[sv_run.player.passive_count++] = (SvPassive){P_SAUDE, 1};
        n = sv_choice_lines(&pas_up, lines);
        check("SV-38", "evoluir passivo mostra de -> para", n == 1 && strstr(lines[0], "+12 -> +24"));
    }

    // Os números mostrados são os que valem: com 3 níveis de Foco o dano mostrado já inclui o bônus
    {
        SvChoice up = {1, W_GRAMPEADOR};

        sv_run.player.passives[sv_run.player.passive_count++] = (SvPassive){P_FOCO, 3};
        sv_run.player.weapons[0].level = 2;
        sv_run.player.dmg_mult = 1.18f;
        n = sv_choice_lines(&up, lines);
        check("SV-39", "os valores da carta incluem os bônus do jogador", n >= 1 && strstr(lines[0], "Dano: 11,8 -> 16,5"));
    }

    // Cada poder muda atributos diferentes ao longo dos 5 níveis e todos melhoram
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
static SvProgress P(int runs, int wins, int best_seconds, int kills, int bosses)
{
    return (SvProgress){runs, wins, best_seconds, kills, 0, 0, bosses};
}

static void unlock_everything(void)
{
    sv_meta.runs = 99;
    sv_meta.wins = 9;
    sv_meta.best_seconds = 660;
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
          sv_character_unlocked(CH_ESTAGIARIO, P(0, 0, 0, 0, 0)) && !sv_character_unlocked(CH_LAURA, P(9, 0, 600, 9999, 0)) &&
          sv_character_unlocked(CH_LAURA, P(0, 0, 0, 0, 1)) &&
          !sv_character_unlocked(CH_ANDERSON, P(0, 0, 0, 999, 0)) && sv_character_unlocked(CH_ANDERSON, P(0, 0, 0, 1000, 0)) && sv_character_unlocked(CH_JULIO, P(5, 0, 0, 0, 0)) &&
          !sv_character_unlocked(CH_NICOLLAS, P(0, 0, 449, 0, 0)) && sv_character_unlocked(CH_NICOLLAS, P(0, 0, 450, 0, 0)) &&
          !sv_character_unlocked(CH_DANILO, P(0, 0, 0, 2999, 0)) && sv_character_unlocked(CH_DANILO, P(0, 0, 0, 3000, 0)) &&
          !sv_character_unlocked(CH_VASCO, P(0, 0, 0, 5999, 0)) && sv_character_unlocked(CH_VASCO, P(0, 0, 0, 6000, 0)) &&
          !sv_character_unlocked(CH_BAUDEL, P(0, 0, 659, 0, 0)) && sv_character_unlocked(CH_BAUDEL, P(0, 0, 660, 0, 0)) &&
          sv_character_unlocked(CH_ZITO, P(15, 0, 0, 0, 0)) && !sv_character_unlocked(CH_JV, P(99, 0, 660, 99999, 5)) && sv_character_unlocked(CH_JV, P(0, 1, 0, 0, 0)));

    {
        bool all_open = true;

        for (int i = 0; i < CH_COUNT; i++) all_open = all_open && sv_character_unlocked(i, P(99, 9, 660, 99999, 5));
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
        check("SV-45", "Anderson: +60 de vida, +2 de armadura, mais lento, poder inicial próprio",
              sv_run.player.max_hp == base_hp + 60.0f && sv_run.player.armor == 2.0f && sv_run.player.speed_mult < base_speed && sv_run.player.weapons[0].id == sv_character(CH_ANDERSON)->start_weapon);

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
        for (int frame = 0; frame < 60 * 6 && sv_run.kills < 20; frame++)
        {
            if (sv_run.phase == SV_LEVELUP) sv_game_choose(0);
            sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        }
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

        // A enfermeira (3º colega) cura quem está ferido e espera 6 s para curar de novo
        sv_meta.character = CH_VASCO;
        sv_game_start(17);
        sv_run.player.weapons[sv_run.player.weapon_count++] = (SvWeapon){W_COLEGA, 3, 0.0f, 0.0f};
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
        check("SV-81", "o limite de 6 poderes vale também para o cheat", sv_run.player.weapon_count == SV_MAX_WEAPONS && refused_a_new_one);
    }
    check("SV-82", "passivo dado pelo cheat vale na hora", sv_cheat_set_passive(P_SAUDE, 2) && sv_cheat_passive_level(P_SAUDE) == 2 && sv_run.player.max_hp == SV_BASE_HP + 24.0f);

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
          fabsf(sv_enemy_hp_scale(1, 0.0f) - sv_enemy_hp_scale(0, 150.0f)) < 0.001f && fabsf(sv_spawn_rate(4, 150.0f) - 10.0f) < 0.001f);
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
              sv_run.phase == SV_PLAYING && sv_run.player.passive_count == 1 && before == 1 && sv_run.player.max_hp == SV_BASE_HP + 12.0f);
    }

    // Todos os poderes no nível máximo: sobra só marmita e Banco de Horas
    for (int w = 0; w < W_COUNT; w++)
    {
        if (w == W_GRAMPEADOR) continue;
        if (sv_run.player.weapon_count < SV_MAX_WEAPONS) sv_run.player.weapons[sv_run.player.weapon_count++] = (SvWeapon){w, SV_WEAPON_MAX_LEVEL, 0.0f, 0.0f};
    }
    sv_run.player.weapons[0].level = SV_WEAPON_MAX_LEVEL;
    for (int i = 0; i < SV_MAX_PASSIVES; i++) sv_run.player.passives[i] = (SvPassive){i, SV_PASSIVE_MAX_LEVEL};
    sv_run.player.passive_count = SV_MAX_PASSIVES;
    sv_run.player.xp = (float)sv_run.player.xp_needed;
    sv_game_update(1.0f / 60.0f, (Vector2){0, 0});
    check("SV-28", "com tudo no máximo, oferece marmita e Banco de Horas", sv_run.phase == SV_LEVELUP && sv_run.choice_count == 3 && sv_run.choices[sv_run.choice_count - 1].kind >= 4);
    sv_meta_reset();

    // Cada poder dispara sem travar e causa dano: todos os 13, em grupos de 6, no nível máximo
    for (int group = 0; group < 3; group++)
    {
        int kills_before;
        bool damaged;

        sv_game_start(60 + (unsigned)group);
        sv_run.player.hp = sv_run.player.max_hp = 1000000.0f;
        sv_run.player.weapon_count = 0;
        for (int i = 0; i < 6 && group * 6 + i < W_COUNT; i++) sv_run.player.weapons[sv_run.player.weapon_count++] = (SvWeapon){group * 6 + i, SV_WEAPON_MAX_LEVEL, 0.0f, 0.0f};
        sv_run.time = 100.0f;
        for (int i = 0; i < 30; i++) sv_spawn_enemy_at(EN_ESVAZIADO, Vector2Add(sv_run.player.pos, (Vector2){(float)(i % 6 - 3) * 25.0f, (float)(i / 6 - 2) * 25.0f}), false);
        kills_before = sv_run.kills;
        for (int frame = 0; frame < 60 * 20; frame++)
        {
            if (sv_run.phase == SV_LEVELUP) sv_game_choose(0);
            sv_game_update(1.0f / 60.0f, (Vector2){0, 0});
        }
        damaged = sv_run.kills > kills_before;
        check(group == 0 ? "SV-29" : group == 1 ? "SV-30" : "SV-64", "o grupo de poderes mata inimigos e não trava", damaged && isfinite(sv_run.player.hp));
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

    check("SV-96", "o começo da partida já tem inimigos de sobra (pelo menos 2 por segundo)", sv_spawn_rate(0, 0.0f) >= 2.0f);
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
        check("SV-99", "Prof. Lucas (Engenharia de Software): abre aos 8:30, começa com o Prompt, recarrega mais rápido e perde 10 de vida",
              !sv_character_unlocked(CH_LUCAS, P(99, 9, 569, 99999, 5)) && sv_character_unlocked(CH_LUCAS, P(0, 0, 570, 0, 0)) &&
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

        e.kills = 100;
        e.seconds = 60;
        e.bosses = 2;
        e.won = true;
        check("SV-143", "a pontuacao soma abates, tempo, chefes e o bonus de vitoria",
              sv_ranking_score(&e) == 100 * SV_SCORE_PER_KILL + 60 * SV_SCORE_PER_SECOND + 2 * SV_SCORE_PER_BOSS + SV_SCORE_WIN_BONUS);
        e.won = false;
        check("SV-144", "sem vitoria nao tem o bonus", sv_ranking_score(&e) == 100 * SV_SCORE_PER_KILL + 60 * SV_SCORE_PER_SECOND + 2 * SV_SCORE_PER_BOSS);
    }

    sv_ranking_add("Ana", 300, 120, 10, 1, 0, false, NULL);     // 3200 pontos
    sv_ranking_add("Bruno", 420, 40, 12, 1, 1, false, NULL);    // 3000: sobreviveu mais, mas quase não lutou
    {
        int pos = sv_ranking_add("Caio", 280, 200, 9, 1, 2, false, NULL);   // 3900

        check("SV-101", "quem derrotou mais inimigos passa na frente de quem so sobreviveu mais tempo",
              pos == 1 && strcmp(sv_ranking_get(0)->name, "Caio") == 0 && strcmp(sv_ranking_get(1)->name, "Ana") == 0 && strcmp(sv_ranking_get(2)->name, "Bruno") == 0);
    }
    check("SV-102", "desligar a IARA da o bonus de vitoria e leva ao topo", sv_ranking_add("Duda", 600, 10, 20, 5, 3, true, NULL) == 1);
    check("SV-145", "empate de pontos: quem derrotou mais inimigos fica na frente",
          sv_ranking_add("Gabi", 200, 170, 8, 1, 0, false, NULL) == 3 && strcmp(sv_ranking_get(3)->name, "Ana") == 0);   // 3200, igual a Ana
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
    sv_meta.best_seconds = 900;   // Tudo liberado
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
        RunResult r = simulate_duo(77, 660.0f);

        printf("      dupla: %.0f s, nível %d, %d abates, %d chefes, pico de %d inimigos\n", r.seconds, r.level, r.kills, r.bosses, r.peak_enemies);
        check("SV-133", "uma partida inteira em dupla roda sem travar e sem ninguém sair do mapa", r.seconds > 60.0f && r.kills > 0);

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
          sv_heal_drop_chance(0.0f, 0) == 4 && sv_heal_drop_chance(300.0f, 0) > 4 && sv_heal_drop_chance(600.0f, 0) == 9 && sv_heal_drop_chance(900.0f, 1) == 11);
    sv_meta_reset();
    sv_game_start(33);
    check("SV-177", "sem upgrades, o jogador começa com o dano e o XP base reduzidos",
          fabsf(sv_run.player.dmg_mult - SV_BASE_DAMAGE) < 0.001f && fabsf(sv_run.player.xp_mult - SV_BASE_XP * sv_character(CH_ESTAGIARIO)->xp_mult) < 0.001f);
    sv_meta_reset();
}

static void test_hora_extra(void)
{
    printf("\nHora extra depois da IARA\n");
    sv_debug_mode = false;
    sv_meta_reset();
    check("SV-180", "a Hora Extra fica no nível do fim do ato V (curva em 600 s) vezes o ciclo: 1,5x, 2x, 2,5x, sem voltar ao início",
          sv_curve_seconds(5, 0.0f) == SV_CURVA_SECONDS && sv_curve_seconds(12, 99.0f) == SV_CURVA_SECONDS &&
          fabsf(sv_spawn_rate(5, 0.0f) - 1.5f * sv_spawn_rate(4, 150.0f)) < 0.001f && fabsf(sv_enemy_hp_scale(10, 75.0f) - 2.0f * sv_enemy_hp_scale(4, 150.0f)) < 0.001f &&
          fabsf(sv_enemy_damage_scale(15, 150.0f) - 2.5f * sv_enemy_damage_scale(4, 150.0f)) < 0.001f && sv_enemy_damage_scale(0, 0.0f) == 1.0f);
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
        check("SV-185", "no ciclo 2 o inimigo nasce com 50% mais vida (e não o dobro)", sv_run.enemy_count == spawned + 1 && fabsf(hp - 33.0f * sv_enemy_hp_scale(5, sv_act_elapsed())) < 0.1f && sv_cycle_mult(2) == 1.5f);
    }
    sv_run.time = sv_run.act_start + SV_ACT_SECONDS;
    sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
    check("SV-18A", "o ato VI repete a Impressora com 1,5x a vida", sv_run.boss.active && sv_run.boss.id == BOSS_IMPRESSORA && fabsf(sv_run.boss.max_hp - 1.5f * sv_boss_hp(BOSS_IMPRESSORA)) < 0.5f);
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
        normal.kills = 100;
        extra = normal;
        extra.seconds = 660;
        extra.kills = 150;
        extra.extra_kills = 50;
        check("SV-187", "a Hora Extra não vale mais em dobro no ranking: segundos e abates somam uma vez",
              sv_ranking_score(&extra) - sv_ranking_score(&normal) == 60 * SV_SCORE_PER_SECOND + 50 * SV_SCORE_PER_KILL);
    }
    sv_ranking_set_path("teste.ranking");
    sv_ranking_clear();
    {
        bool record = false;

        sv_ranking_add_run("Ana", 660, 150, 20, 5, 0, true, 50, &record);
        check("SV-188", "o ranking guarda os abates da hora extra no arquivo",
              record && sv_ranking_load() && sv_ranking_count() == 1 && sv_ranking_get(0)->extra_kills == 50);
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
          sv_act_nominal_start(0) == 0.0f && sv_act_nominal_start(1) == 150.0f && sv_act_nominal_start(2) == 300.0f && sv_act_nominal_start(3) == 450.0f && sv_act_nominal_start(4) == 600.0f);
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
    check("SV-196", "as três builds: fraca 1 poder e nível 1; média 3 poderes, 3 passivas, nível 3; forte 6 e 6 no nível 5",
          sv_bancada_build(0)->weapons == 1 && sv_bancada_build(0)->passives == 0 && sv_bancada_build(0)->level == 1 &&
          sv_bancada_build(1)->weapons == 3 && sv_bancada_build(1)->passives == 3 && sv_bancada_build(1)->level == 3 &&
          sv_bancada_build(2)->weapons == 6 && sv_bancada_build(2)->passives == 6 && sv_bancada_build(2)->level == 5);
    check("SV-197", "o nível do jogador de cada build é (poderes + passivas) x nível: 1, 18 e 60, sempre crescente",
          sv_bancada_player_level(0) == 1 && sv_bancada_player_level(1) == 18 && sv_bancada_player_level(2) == 60 &&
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
        check("SV-202", "bancada no ato II: nenhum chefe no primeiro quadro, mas ele surge 2:30 depois",
              !sv_run.boss.active && sv_run.act == 1 && sv_act_elapsed() < 1.0f);
        sv_run.time += SV_ACT_SECONDS;
        sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        check("SV-202B", "bancada no ato II: depois de 2:30 surge o Modelo", sv_run.boss.active && sv_run.boss.id == BOSS_MODELO);

        sv_game_start(712);
        sv_cheat_toggle(CHEAT_NO_SPAWN);
        sv_cheat_bancada(0, 0);
        sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        check("SV-203", "bancada no ato I: nenhum chefe no primeiro quadro, relógio ainda no começo", !sv_run.boss.active && sv_run.time < 1.0f && sv_run.act == 0);

        sv_game_start(713);
        sv_cheat_toggle(CHEAT_NO_SPAWN);
        sv_cheat_bancada(4, 1);
        sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        sv_run.time += SV_ACT_SECONDS;
        sv_game_update(1.0f / 60.0f, (Vector2){0.0f, 0.0f});
        check("SV-204", "bancada no ato V: depois de 2:30 surge a IARA e o tempo total já passou dos 600s", sv_run.boss.active && sv_run.boss.id == BOSS_IARA && sv_run.time >= 600.0f);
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
          !sv_duo_player(1)->down && sv_duo_player(1)->hp == sv_duo_player(1)->max_hp && sv_duo_player(1)->weapon_count == 6);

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
        sv_run.player.armor = 10.0f;
        sv_hurt_player(30.0f, EFF_NONE, 0.0f);   // Com armadura: perde 20
        perdida = hp0 - sv_run.player.hp;
        check("SV-224", "a vida perdida do chefe soma só o dano depois que ele surgiu e já com armadura (30 + 20 = 50.0)",
              fabsf(perdida - 50.0f) < 0.01f && med_eh(MED_CHEFE(0, 3), "50.0"));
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
            float no_fim = sv_curve_seconds(a, SV_ACT_SECONDS);

            for (int t = 150; t <= 2000; t += 10)
            {
                if (sv_curve_seconds(a, (float)t) != no_fim) parada = false;
                if (sv_spawn_rate(a, (float)t) != sv_spawn_rate(a, SV_ACT_SECONDS)) parada = false;
                if (sv_enemy_hp_scale(a, (float)t) != sv_enemy_hp_scale(a, SV_ACT_SECONDS)) parada = false;
                if (sv_enemy_damage_scale(a, (float)t) != sv_enemy_damage_scale(a, SV_ACT_SECONDS)) parada = false;
            }
            for (int t = 1; t <= 150; t++)
                if (sv_curve_seconds(a, (float)t) < sv_curve_seconds(a, (float)t - 1.0f)) subindo = false;
            if (a < 4 && fabsf(sv_curve_seconds(a, SV_ACT_SECONDS) - sv_curve_seconds(a + 1, 0.0f)) > 0.001f) continua = false;
        }
        check("SV-260", "quem demora no chefe (400 s no ato) recebe a mesma onda de quem chegou aos 150 s: curva, nascimento, vida e dano, em 20 atos", parada);
        check("SV-261", "dentro do ato a curva só sobe, e o fim de cada ato do ciclo emenda no começo do seguinte (0, 180, 285, 390, 495, 600)",
              subindo && continua && sv_curve_seconds(0, 0.0f) == 0.0f && fabsf(sv_curve_seconds(0, 150.0f) - 180.0f) < 0.01f && fabsf(sv_curve_seconds(1, 150.0f) - 285.0f) < 0.01f &&
              fabsf(sv_curve_seconds(2, 150.0f) - 390.0f) < 0.01f && fabsf(sv_curve_seconds(3, 150.0f) - 495.0f) < 0.01f && fabsf(sv_curve_seconds(4, 150.0f) - 600.0f) < 0.01f);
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

        sv_damage_boss(sv_run.boss.max_hp * 2.0f);
        check("SV-267", "matar o chefe passa ao ato II no segundo da morte: relógio do ato zera, chefe seguinte pendente, ondas voltam ao começo do ato",
              sv_run.act_number == 1 && sv_run.act == 1 && sv_run.act_start == morreu_em && sv_act_elapsed() == 0.0f && sv_run.boss_pending && !sv_run.boss.active &&
              sv_run.bosses_defeated == 1 && sv_spawn_rate(sv_run.act_number, sv_act_elapsed()) == sv_spawn_rate(1, 0.0f));
        quadro_em(morreu_em + 149.0f);
        check("SV-268", "depois da morte do chefe, o seguinte não surge antes de 150 s do ato novo (nem por o relógio total já ser grande)", !sv_run.boss.active && sv_run.boss_pending);
        quadro_em(morreu_em + 150.0f);
        check("SV-269", "aos 150 s do ato II surge o Modelo Enviesado, e uma só vez", sv_run.boss.active && sv_run.boss.id == BOSS_MODELO && !sv_run.boss_pending);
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
        check("SV-271", "a derrota na luta grava o tempo total (233 s, não o do ato) no save e na medição, sem vitória, e o Banco de Horas segue a regra de sempre",
              strcmp(tempo, "233") == 0 && sv_meta.best_seconds == 233 && sv_meta.wins == 0 && sv_meta.runs == 1 && ganho == 0 + 23 + 0 && med_eh(4, "nao"));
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
            quadro_em(1000.0f + SV_ACT_SECONDS);
            esperado = sv_boss_hp(sv_act_boss(ato)) * sv_cycle_mult(sv_act_cycle(ato));
            if (!sv_run.boss.active || sv_run.boss.id != (int)sv_act_boss(ato) || fabsf(sv_run.boss.max_hp - esperado) > 0.5f) ok = false;
        }
        check("SV-272", "solo: a vida do chefe nos atos 0 a 19 é a base dele vezes o ciclo (1,0 / 1,5 / 2,0 / 2,5), e é o chefe certo de cada ato", ok);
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
            sv_run.time = SV_ACT_SECONDS;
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

        sv_damage_boss(sv_run.boss.max_hp * 2.0f);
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
    sv_damage_boss(sv_run.boss.max_hp * 2.0f);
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
    quadro_em(SV_ACT_SECONDS);
    check("SV-279", "ato X: surge a IARA do ciclo 2, com 1,5x a vida", sv_run.boss.active && sv_run.boss.id == BOSS_IARA && fabsf(sv_run.boss.max_hp - 1.5f * sv_boss_hp(BOSS_IARA)) < 0.5f);
    {
        int vitorias = sv_meta.wins;
        float morte = sv_run.time;

        sv_damage_boss(sv_run.boss.max_hp * 2.0f);
        check("SV-280", "ato X: matar a IARA do ciclo 2 passa ao ato XI (ciclo 3) sem tela de vitória, sem nova vitória e no segundo da morte",
              sv_run.phase == SV_PLAYING && sv_run.act_number == 10 && sv_run.act == 0 && sv_run_cycle() == 3 && sv_run.act_start == morte && sv_meta.wins == vitorias && sv_run.endless);
        quadro_em(morte + SV_ACT_SECONDS);
        check("SV-281", "ato XI: volta a Impressora, agora com 2,0x a vida (ciclo 3)", sv_run.boss.active && sv_run.boss.id == BOSS_IMPRESSORA && fabsf(sv_run.boss.max_hp - 2.0f * sv_boss_hp(BOSS_IMPRESSORA)) < 0.5f);
        check("SV-282", "ato XI: ondas no nível do fim do ato V vezes 2,0 (nascimento, vida e dano)",
              fabsf(sv_spawn_rate(10, 0.0f) - 2.0f * sv_spawn_rate(4, 150.0f)) < 0.001f && fabsf(sv_enemy_hp_scale(10, 0.0f) - 2.0f * sv_enemy_hp_scale(4, 150.0f)) < 0.001f &&
              fabsf(sv_enemy_damage_scale(10, 0.0f) - 2.0f * sv_enemy_damage_scale(4, 150.0f)) < 0.001f);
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
        // Limite de nascimentos: 320 x ciclo, nunca passando de 640 (SV_MAX_ENEMIES - 20)
        bool ok = true;
        int esperado[] = {320, 480, 640, 640, 640};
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
        check("SV-286", "o limite de nascimentos fica em 320 x ciclo (320, 480, 640) e nunca passa do teto de inimigos em tela, mesmo no ato 41", ok);
    }

    // ---- Medição: só o primeiro ciclo entra nas colunas dos chefes ----
    partida_do_ato(360);
    sv_run.cheated = false;
    quadro_em(SV_ACT_SECONDS);
    {
        char antes[64];

        sv_damage_boss(sv_run.boss.max_hp * 2.0f);
        snprintf(antes, sizeof(antes), "%s", med_campo(MED_CHEFE(0, 2)));
        sv_run.act_number = 5;
        sv_run.act = 0;
        sv_run.act_start = sv_run.time;
        sv_run.boss_pending = true;
        sv_run.endless = true;
        quadro_em(sv_run.time + SV_ACT_SECONDS);
        sv_run.player.invulnerable = 0.0f;
        sv_hurt_player(10.0f, EFF_NONE, 0.0f);
        sv_damage_boss(sv_run.boss.max_hp * 2.0f);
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
        check("SV-289", "bancada no ato V: começa no segundo 600, ato 4 e ciclo 1, IARA pendente e sem chefe em cena", sv_run.act_number == 4 && sv_run.time == 600.0f && sv_act_elapsed() == 0.0f && sv_run.boss_pending && !sv_run.boss.active && sv_run_cycle() == 1);
        sv_run.player.hp = sv_run.player.max_hp = 1000000.0f;
        sv_cheat_toggle(CHEAT_NO_SPAWN);
        quadro_em(600.0f + SV_ACT_SECONDS);
        sv_damage_boss(sv_run.boss.max_hp * 2.0f);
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

            a.kills = 100;
            a.seconds = 1000;
            a.bosses = 5;
            a.extra_kills = 100;
            a.won = true;
            check("SV-295", "sem dobro: a pontuação soma uma vez só, mesmo com 1000 s e 100 abates de Hora Extra (extra_kills não entra na conta)",
                  sv_ranking_score(&a) == 100 * SV_SCORE_PER_KILL + 1000 * SV_SCORE_PER_SECOND + 5 * SV_SCORE_PER_BOSS + SV_SCORE_WIN_BONUS);
            a.extra_kills = 0;
            check("SV-296", "o campo extra_kills continua no registro e no arquivo, só não pesa na pontuação", sv_ranking_score(&a) == 100 * SV_SCORE_PER_KILL + 1000 * SV_SCORE_PER_SECOND + 5 * SV_SCORE_PER_BOSS + SV_SCORE_WIN_BONUS);
            a.seconds = -5; a.kills = -3; a.bosses = -1; a.won = false;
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
        check("SV-298", "a Hora Extra não paga o bônus de tempo em dobro: moedas 7 + 1000/10 + 5 chefes x 30 + 300 de vitória = 557",
              moedas == 7 + 100 + 150 + 300);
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
        static const int tipo_do_evento[EV_COUNT] = {EN_CHAMADO, EN_DADO, EN_ALUCINACAO, EN_CRACHA, EN_AUTORESPOSTA, EN_AFOGADO};

        // Cada evento do ato só tem inimigos que já estrearam nele
        for (int a = 0; a < SV_ACT_COUNT; a++)
        {
            for (int e = 0; e < EV_COUNT; e++)
            {
                if (((sv_event_mask(a) >> e) & 1u) && sv_enemy_debut(tipo_do_evento[e]) > a) ok = false;
            }
        }
        check("SV-302", "máscara dos eventos: I só a Caixa; II Parede e Bando; III Parede, Crachás e Resposta; IV Parede e Bando; V todos (a Maré só no V); nenhum evento traz inimigo que ainda não estreou",
              sv_event_mask(0) == (1u << EV_CAIXA) && sv_event_mask(1) == ((1u << EV_PAREDE) | (1u << EV_ALUCINACOES)) &&
              sv_event_mask(2) == ((1u << EV_PAREDE) | (1u << EV_CRACHAS) | (1u << EV_RESPOSTA)) && sv_event_mask(3) == ((1u << EV_PAREDE) | (1u << EV_ALUCINACOES)) &&
              sv_event_mask(4) == all && ok && !((sv_event_mask(3) >> EV_MARE) & 1u));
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
    check("SV-308", "estreia dos inimigos: Chamado, Notificação e Esvaziado no I; Dado e Alucinação no II; Auto-resposta, Crachá e Mini no III; Afogado e Auditor no IV; Eco no V; tipo inválido estreia no I",
          sv_enemy_debut(EN_CHAMADO) == 0 && sv_enemy_debut(EN_NOTIFICACAO) == 0 && sv_enemy_debut(EN_ESVAZIADO) == 0 && sv_enemy_debut(EN_DADO) == 1 && sv_enemy_debut(EN_ALUCINACAO) == 1 &&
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
        check("SV-312", "fluxo base por ato: I Chamado e Notificação; II Chamado, Notificação e Esvaziado; III sem Chamado, com Auto-resposta e Crachá; IV e V Esvaziado, Auto-resposta e Crachá",
              sv_spawn_weight(0, EN_CHAMADO, 10) > 0 && sv_spawn_weight(0, EN_NOTIFICACAO, 10) > 0 && sv_spawn_weight(0, EN_AUTORESPOSTA, 10) == 0 && sv_spawn_weight(0, EN_CRACHA, 10) == 0 &&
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
                sim_roda(SV_ACT_SECONDS, &sim);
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
                sim_roda(SV_ACT_SECONDS, &sim);
                if (sim.lancamentos != 2 || sv_run.event_launched != 2) { dois = false; continue; }
                if (sim.lanca_em[0] < 55.0f - 0.05f || sim.lanca_em[0] > 65.0f + 0.05f || sim.lanca_em[1] < 115.0f - 0.05f || sim.lanca_em[1] > 125.0f + 0.05f) horarios = false;
                menor_1 = fminf(menor_1, sim.lanca_em[0]); maior_1 = fmaxf(maior_1, sim.lanca_em[0]);
                menor_2 = fminf(menor_2, sim.lanca_em[1]); maior_2 = fmaxf(maior_2, sim.lanca_em[1]);
                for (int k = 0; k < 2; k++)
                {
                    float dur = sim.aviso_fim_em[k] - sim.lanca_em[k];

                    if (fabsf(dur - SV_EVENT_WARNING) > 0.04f) aviso = false;
                    if (fabsf(dur - SV_EVENT_WARNING) > pior_aviso) pior_aviso = fabsf(dur - SV_EVENT_WARNING);
                    if (sim.fim_em[k] < 0.0f || sim.fim_em[k] > sim.lanca_em[k] + SV_EVENT_WARNING + 15.0f + 0.05f || sim.fim_em[k] < sim.lanca_em[k] + SV_EVENT_WARNING + 10.0f - 0.05f) termina = false;
                    if (sim.lanca_simultaneos[k] != 1) simples = false;
                    if (!((sv_event_mask(ato) >> sim.lanca_ids[k][0]) & 1u)) mascara = false;
                }
                if (sim.lanca_em[1] < sim.fim_em[0]) termina = false;   // O segundo só dispara com o primeiro acabado
                if (ato != 0 && sim.lanca_ids[0][0] == sim.lanca_ids[1][0]) diferentes = false;
                if (sv_event_active_count() != 0) termina = false;
            }
        }
        printf("      horários observados: 1o evento %.1f a %.1f s, 2o %.1f a %.1f s; erro máximo do aviso %.3f s\n", menor_1, maior_1, menor_2, maior_2, pior_aviso);
        check("SV-319", "cada ato dispara exatamente 2 eventos em 150 s, e ao fim dos 150 s nenhum está ativo (5 partidas)", dois && sv_run.event_launched == 2);
        check("SV-320", "o 1o evento dispara entre 55 e 65 s do ato e o 2o entre 115 e 125 s (1:00 e 2:00 com 5 s de variação)", horarios);
        check("SV-321", "o aviso dura 2 s (erro de no máximo um quadro) antes de o evento soltar inimigos", aviso);
        check("SV-322", "cada evento termina entre 12 e 17 s depois de disparar (aviso + duração 10 a 15 s), o ativo volta a 0 e o 2o só começa com o 1o acabado", termina);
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
        sv_run.time = sv_run.act_start + SV_ACT_SECONDS - 0.01f;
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
        check("SV-331", "ao passar de ato os eventos voltam a zero e os horários são marcados de novo perto de 1:00 e 2:00 do ato novo",
              sv_run.event_launched == 0 && sv_event_active_count() == 0 && sv_run.event_time[0] >= 55.0f && sv_run.event_time[0] <= 65.0f && sv_run.event_time[1] >= 115.0f && sv_run.event_time[1] <= 125.0f && sv_run.event_last == -1);
    }

    // ---- Tetos dos especiais em simulações longas ----
    {
        bool dentro = true, bate_afogado = true, bate_eco = true, bate_auditor = true, limpo = true;
        int picos[6][3];
        const int atos[5] = {3, 4, 5, 10, 15};   // IV, V, ciclo 2 (ato 5), ciclo 3 (ato 10) e ciclo 4 (ato 15)
        const float segundos[5] = {120.0f, 120.0f, 200.0f, 300.0f, 400.0f};   // O bastante para o teto de cada um ser alcançado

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
        check("SV-333", "os tetos são alcançados (Afogado, Eco, Auditor chegam ao máximo em 120 a 400 s), então o limite não é só teórico, e o ato IV não tem Eco", bate_afogado && bate_eco && bate_auditor);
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
            {EV_CAIXA, EN_CHAMADO, 0, 48}, {EV_PAREDE, EN_DADO, 1, 14}, {EV_PAREDE, EN_DADO, 2, 21}, {EV_ALUCINACOES, EN_ALUCINACAO, 1, 12},
            {EV_ALUCINACOES, EN_ALUCINACAO, 3, 16}, {EV_CRACHAS, EN_CRACHA, 2, 20}, {EV_RESPOSTA, EN_AUTORESPOSTA, 2, 10}, {EV_CAIXA, EN_CHAMADO, 5, 72}, {EV_RESPOSTA, EN_AUTORESPOSTA, 5, 16},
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
        check("SV-338", "cada formação solta o grupo do plano: Caixa 2x24, Parede 2 (ato II) ou 3 (III em diante) de 7 Dados, Bando 3 ou 4 grupos de 4, Crachás 5x4, Resposta 2x5 (x1,5 no ciclo 2)", ok);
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
              sv_event_active_count() == 0 && sv_run.event_launched == 0 && sv_eco_cooldown() == 0.0f && sv_run.event_time[1] >= 115.0f && sv_run.special_timer[SV_SPECIAL_AFOGADO] > 0.0f && sv_run.act_number == 3);
        check("SV-345", "funções de leitura dos eventos sem evento ativo: contagem 0, nome vazio, tempos 0 e origem válida (sem erro com índice fora da faixa)",
              sv_event_active_count() == 0 && sv_event_name_at(0)[0] == '\0' && sv_event_name_at(-1)[0] == '\0' && sv_event_name_at(5)[0] == '\0' && sv_event_warning_left(0) == 0.0f && sv_event_time_left(0) == 0.0f &&
              sv_event_time_left(-2) == 0.0f && isfinite(sv_event_origin(0).x));
        sv_cheat_event(EV_MARE);
        check("SV-346", "durante o aviso: nome certo (MARÉ), aviso de 2 s, tempo restante igual à duração toda e origem a cerca de 700 px do foco",
              sv_event_active_count() == 1 && strcmp(sv_event_name_at(0), "MARÉ") == 0 && fabsf(sv_event_warning_left(0) - 2.0f) < 0.001f &&
              fabsf(sv_event_time_left(0) - sv_event_duration(EV_MARE)) < 0.001f && fabsf(Vector2Distance(sv_event_origin(0), sv_duo_focus()) - 700.0f) < 400.0f);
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
    test_interface();
    test_atos_por_chefe();
    test_spawn_por_ato();

    printf("\n%d verificacoes, todas passaram.\n", checks);
    return 0;
}
