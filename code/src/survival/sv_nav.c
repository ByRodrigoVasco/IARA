#include <math.h>
#include <string.h>
#include "sv_nav.h"
#include "sv_map.h"
#include "sv_game.h"

_Static_assert(SV_NAV_PLAYER_SLOTS == SV_DUO_PLAYERS, "um campo de caminho por jogador da dupla");

#define NAV_COLS (((int)SV_WORLD_W + (int)SV_NAV_CELL - 1) / (int)SV_NAV_CELL)
#define NAV_ROWS (((int)SV_WORLD_H + (int)SV_NAV_CELL - 1) / (int)SV_NAV_CELL)
#define NAV_CELLS (NAV_COLS * NAV_ROWS)
#define NAV_LOS_STEP 12.0f   // Passo, em pixels, da amostragem da linha de visão (menor que a célula, então nenhuma célula é pulada)

// -----------------------------------------------------------------------------
// Funções puras
// -----------------------------------------------------------------------------

static const int step_dc[8] = {1, -1, 0, 0, 1, 1, -1, -1};
static const int step_dr[8] = {0, 0, 1, -1, 1, -1, 1, -1};

static bool cell_free(const unsigned char *blocked, int cols, int rows, int c, int r)
{
    return c >= 0 && r >= 0 && c < cols && r < rows && !blocked[r * cols + c];
}

// A diagonal só vale se as duas células vizinhas dela também estão livres (nada de cortar a quina de um objeto)
static bool diagonal_ok(const unsigned char *blocked, int cols, int rows, int c, int r, int dc, int dr)
{
    if (dc == 0 || dr == 0) return true;
    return cell_free(blocked, cols, rows, c + dc, r) && cell_free(blocked, cols, rows, c, r + dr);
}

int sv_nav_bfs(const unsigned char *blocked, int cols, int rows, int goal_c, int goal_r, short *dist, int *queue)
{
    int head = 0, tail = 0;

    if (!blocked || !dist || !queue || cols <= 0 || rows <= 0) return 0;
    for (int i = 0; i < cols * rows; i++) dist[i] = -1;
    if (!cell_free(blocked, cols, rows, goal_c, goal_r)) return 0;

    dist[goal_r * cols + goal_c] = 0;
    queue[tail++] = goal_r * cols + goal_c;
    while (head < tail)
    {
        int at = queue[head++];
        int c = at % cols, r = at / cols;

        for (int k = 0; k < 8; k++)
        {
            int nc = c + step_dc[k], nr = r + step_dr[k];

            if (!cell_free(blocked, cols, rows, nc, nr) || dist[nr * cols + nc] >= 0) continue;
            if (!diagonal_ok(blocked, cols, rows, c, r, step_dc[k], step_dr[k])) continue;
            dist[nr * cols + nc] = (short)(dist[at] + 1);
            queue[tail++] = nr * cols + nc;
        }
    }
    return tail;
}

bool sv_nav_step(const unsigned char *blocked, const short *dist, int cols, int rows, int c, int r, int goal_c, int goal_r, int *step_c, int *step_r)
{
    int own, best = -1;
    long best_score = 0;
    bool own_in_field;

    if (!blocked || !dist || c < 0 || r < 0 || c >= cols || r >= rows) return false;
    own = dist[r * cols + c];
    own_in_field = own >= 0;
    if (own_in_field && own == 0) return false;   // Já está na meta

    for (int k = 0; k < 8; k++)
    {
        int nc = c + step_dc[k], nr = r + step_dr[k];
        int d;
        long dx, dy, score;

        if (!cell_free(blocked, cols, rows, nc, nr)) continue;
        d = dist[nr * cols + nc];
        if (d < 0) continue;
        if (own_in_field)
        {
            if (d >= own) continue;
            if (!diagonal_ok(blocked, cols, rows, c, r, step_dc[k], step_dr[k])) continue;
        }
        dx = nc - goal_c;
        dy = nr - goal_r;
        score = (long)d * 100000L + dx * dx + dy * dy;   // Menor distância primeiro, e entre iguais o mais perto da meta em linha reta
        if (best < 0 || score < best_score)
        {
            best = k;
            best_score = score;
        }
    }
    if (best < 0) return false;
    *step_c = c + step_dc[best];
    *step_r = r + step_dr[best];
    return true;
}

bool sv_nav_flee_step(const unsigned char *blocked, const short *dist, int cols, int rows, int c, int r, int *step_c, int *step_r)
{
    int own, best = -1, best_d = 0;

    if (!blocked || !dist || c < 0 || r < 0 || c >= cols || r >= rows) return false;
    own = dist[r * cols + c];
    if (own < 0) return false;

    for (int k = 0; k < 8; k++)
    {
        int nc = c + step_dc[k], nr = r + step_dr[k];
        int d;

        if (!cell_free(blocked, cols, rows, nc, nr) || !diagonal_ok(blocked, cols, rows, c, r, step_dc[k], step_dr[k])) continue;
        d = dist[nr * cols + nc];
        if (d <= own) continue;
        if (best < 0 || d > best_d)
        {
            best = k;
            best_d = d;
        }
    }
    if (best < 0) return false;
    *step_c = c + step_dc[best];
    *step_r = r + step_dr[best];
    return true;
}

bool sv_nav_flee_step_from(const unsigned char *blocked, const short *dist, int cols, int rows, int c, int r, int goal_c, int goal_r, int *step_c, int *step_r)
{
    int own, best = -1;
    long own_score, best_score = 0;

    if (!blocked || !dist || c < 0 || r < 0 || c >= cols || r >= rows) return false;
    own = dist[r * cols + c];
    if (own < 0) return false;
    own_score = (long)own * 100000L + (long)(c - goal_c) * (c - goal_c) + (long)(r - goal_r) * (r - goal_r);

    for (int k = 0; k < 8; k++)
    {
        int nc = c + step_dc[k], nr = r + step_dr[k];
        int d;
        long score;

        if (!cell_free(blocked, cols, rows, nc, nr) || !diagonal_ok(blocked, cols, rows, c, r, step_dc[k], step_dr[k])) continue;
        d = dist[nr * cols + nc];
        if (d < own) continue;
        score = (long)d * 100000L + (long)(nc - goal_c) * (nc - goal_c) + (long)(nr - goal_r) * (nr - goal_r);
        if (score <= own_score) continue;
        if (best < 0 || score > best_score)
        {
            best = k;
            best_score = score;
        }
    }
    if (best < 0) return false;
    *step_c = c + step_dc[best];
    *step_r = r + step_dr[best];
    return true;
}

bool sv_nav_line_free(const unsigned char *blocked, int cols, int rows, Vector2 a, Vector2 b)
{
    float dx = b.x - a.x, dy = b.y - a.y;
    float length = sqrtf(dx * dx + dy * dy);
    int steps, start_c, start_r, end_c, end_r;

    if (!blocked || !isfinite(length)) return false;
    start_c = (int)floorf(a.x / SV_NAV_CELL);
    start_r = (int)floorf(a.y / SV_NAV_CELL);
    end_c = (int)floorf(b.x / SV_NAV_CELL);
    end_r = (int)floorf(b.y / SV_NAV_CELL);
    steps = (int)(length / NAV_LOS_STEP);

    for (int i = 1; i <= steps; i++)
    {
        float t = (float)i / (float)(steps + 1);
        int c = (int)floorf((a.x + dx * t) / SV_NAV_CELL), r = (int)floorf((a.y + dy * t) / SV_NAV_CELL);

        if (c < 0 || r < 0 || c >= cols || r >= rows) return false;
        if ((c == start_c && r == start_r) || (c == end_c && r == end_r)) continue;
        if (blocked[r * cols + c]) return false;
    }
    return true;
}

// -----------------------------------------------------------------------------
// Mapa do jogo
// -----------------------------------------------------------------------------

typedef struct
{
    bool has_goal;
    bool valid;     // O campo já foi calculado para a meta atual
    bool stale;     // A meta mudou de célula desde o último cálculo
    Vector2 goal;
    int goal_c, goal_r;
    float age;
} NavField;

static unsigned char blocked_cells[NAV_CELLS];
static short field_dist[SV_NAV_SLOTS][NAV_CELLS];
static int work_queue[NAV_CELLS];
static NavField fields[SV_NAV_SLOTS];
static bool ready = false;
static bool enabled = true;
static unsigned long rebuilds = 0;

void sv_nav_init(void)
{
    if (ready) return;
    sv_map_init();
    memset(blocked_cells, 0, sizeof(blocked_cells));

    for (int i = 0; i < sv_map_prop_count(); i++)
    {
        const SvMapProp *p = sv_map_prop(i);
        int c0 = (int)floorf((p->rx - SV_NAV_INFLATE) / SV_NAV_CELL), c1 = (int)floorf((p->rx + p->rw + SV_NAV_INFLATE) / SV_NAV_CELL);
        int r0 = (int)floorf((p->ry - SV_NAV_INFLATE) / SV_NAV_CELL), r1 = (int)floorf((p->ry + p->rh + SV_NAV_INFLATE) / SV_NAV_CELL);

        if (c0 < 0) c0 = 0;
        if (r0 < 0) r0 = 0;
        if (c1 >= NAV_COLS) c1 = NAV_COLS - 1;
        if (r1 >= NAV_ROWS) r1 = NAV_ROWS - 1;
        for (int r = r0; r <= r1; r++)
        {
            for (int c = c0; c <= c1; c++)
            {
                float cx = ((float)c + 0.5f) * SV_NAV_CELL, cy = ((float)r + 0.5f) * SV_NAV_CELL;
                float nx = fminf(fmaxf(cx, p->rx), p->rx + p->rw);
                float ny = fminf(fmaxf(cy, p->ry), p->ry + p->rh);
                float ddx = cx - nx, ddy = cy - ny;

                if (ddx * ddx + ddy * ddy < SV_NAV_INFLATE * SV_NAV_INFLATE) blocked_cells[r * NAV_COLS + c] = 1;
            }
        }
    }
    ready = true;
}

int sv_nav_cols(void) { return NAV_COLS; }
int sv_nav_rows(void) { return NAV_ROWS; }

bool sv_nav_cell_blocked(int c, int r)
{
    sv_nav_init();
    return !cell_free(blocked_cells, NAV_COLS, NAV_ROWS, c, r);
}

bool sv_nav_enabled(void)
{
    return !sv_debug_mode || enabled;   // Fora do debug não há como desligar
}

void sv_nav_set_enabled(bool value)
{
    enabled = value;
}

void sv_nav_reset(void)
{
    memset(fields, 0, sizeof(fields));
    rebuilds = 0;
}

unsigned long sv_nav_rebuild_count(void)
{
    return rebuilds;
}

// A célula livre mais perto do ponto (a meta pode estar colada num objeto, dentro da folga dele)
static bool goal_cell(Vector2 goal, int *out_c, int *out_r)
{
    int c = (int)floorf(goal.x / SV_NAV_CELL), r = (int)floorf(goal.y / SV_NAV_CELL);
    float best = 0.0f;
    bool found = false;

    if (!isfinite(goal.x) || !isfinite(goal.y)) return false;
    if (c < 0) c = 0;
    if (r < 0) r = 0;
    if (c >= NAV_COLS) c = NAV_COLS - 1;
    if (r >= NAV_ROWS) r = NAV_ROWS - 1;
    if (cell_free(blocked_cells, NAV_COLS, NAV_ROWS, c, r))
    {
        *out_c = c;
        *out_r = r;
        return true;
    }
    for (int radius = 1; radius <= 4 && !found; radius++)
    {
        for (int dr = -radius; dr <= radius; dr++)
        {
            for (int dc = -radius; dc <= radius; dc++)
            {
                float cx, cy, d;

                if (!cell_free(blocked_cells, NAV_COLS, NAV_ROWS, c + dc, r + dr)) continue;
                cx = ((float)(c + dc) + 0.5f) * SV_NAV_CELL - goal.x;
                cy = ((float)(r + dr) + 0.5f) * SV_NAV_CELL - goal.y;
                d = cx * cx + cy * cy;
                if (!found || d < best)
                {
                    best = d;
                    *out_c = c + dc;
                    *out_r = r + dr;
                    found = true;
                }
            }
        }
    }
    return found;
}

void sv_nav_tick(float dt, const Vector2 *goals, const bool *standing, int count)
{
    sv_nav_init();
    if (count > SV_NAV_PLAYER_SLOTS) count = SV_NAV_PLAYER_SLOTS;
    for (int i = 0; i < SV_NAV_SLOTS; i++)
    {
        NavField *f = &fields[i];
        int c, r;

        if (i >= SV_NAV_PLAYER_SLOTS)   // Campos extras: só respondem se alguém os apontou neste quadro (sv_nav_aim)
        {
            f->has_goal = false;
            if (dt > 0.0f && isfinite(dt)) f->age += dt;
            continue;
        }

        if (i >= count || !goals || !standing || !standing[i] || !goal_cell(goals[i], &c, &r))
        {
            f->has_goal = false;
            f->valid = false;
            continue;
        }
        if (!f->has_goal || c != f->goal_c || r != f->goal_r) f->stale = true;
        f->has_goal = true;
        f->goal = goals[i];
        f->goal_c = c;
        f->goal_r = r;
        f->age += dt;
    }
}

// Devolve o campo atualizado (refeito se a meta mudou de célula há mais de SV_NAV_REFRESH ou se passou SV_NAV_MAX_AGE), ou NULL
static const NavField *field_for(int slot)
{
    NavField *f;

    if (slot < 0 || slot >= SV_NAV_SLOTS) return NULL;
    sv_nav_init();
    f = &fields[slot];
    if (!f->has_goal) return NULL;
    if (!f->valid || (f->stale && f->age >= SV_NAV_REFRESH) || f->age >= SV_NAV_MAX_AGE)
    {
        sv_nav_bfs(blocked_cells, NAV_COLS, NAV_ROWS, f->goal_c, f->goal_r, field_dist[slot], work_queue);
        f->valid = true;
        f->stale = false;
        f->age = 0.0f;
        rebuilds++;
    }
    return f;
}

static bool direction_from_cells(Vector2 foot, int c, int r, int step_c, int step_r, Vector2 *dir)
{
    float vx = ((float)step_c + 0.5f) * SV_NAV_CELL - foot.x;
    float vy = ((float)step_r + 0.5f) * SV_NAV_CELL - foot.y;
    float length = sqrtf(vx * vx + vy * vy);

    if (!(length > 2.0f))   // Já em cima do centro da célula (ou valor inválido): vale a direção entre as células
    {
        vx = (float)(step_c - c);
        vy = (float)(step_r - r);
        length = sqrtf(vx * vx + vy * vy);
    }
    if (!(length > 0.001f) || !isfinite(length)) return false;
    dir->x = vx / length;
    dir->y = vy / length;
    return true;
}

void sv_nav_aim(int slot, Vector2 goal)
{
    NavField *f;
    int c, r;

    if (slot < SV_NAV_PLAYER_SLOTS || slot >= SV_NAV_SLOTS) return;
    sv_nav_init();
    f = &fields[slot];
    if (!goal_cell(goal, &c, &r))
    {
        f->has_goal = false;
        return;
    }
    if (!f->has_goal && !f->valid) f->stale = true;
    if (c != f->goal_c || r != f->goal_r) f->stale = true;
    f->has_goal = true;
    f->goal = goal;
    f->goal_c = c;
    f->goal_r = r;
}

bool sv_nav_direction(int slot, Vector2 foot, Vector2 *dir)
{
    const NavField *f = field_for(slot);
    int c, r, step_c, step_r;

    if (!f || !dir || !isfinite(foot.x) || !isfinite(foot.y)) return false;
    c = (int)floorf(foot.x / SV_NAV_CELL);
    r = (int)floorf(foot.y / SV_NAV_CELL);
    if (!sv_nav_step(blocked_cells, field_dist[slot], NAV_COLS, NAV_ROWS, c, r, f->goal_c, f->goal_r, &step_c, &step_r)) return false;
    return direction_from_cells(foot, c, r, step_c, step_r, dir);
}

bool sv_nav_flee_direction(int slot, Vector2 foot, Vector2 *dir)
{
    const NavField *f = field_for(slot);
    int c, r, step_c, step_r;

    if (!f || !dir || !isfinite(foot.x) || !isfinite(foot.y)) return false;
    c = (int)floorf(foot.x / SV_NAV_CELL);
    r = (int)floorf(foot.y / SV_NAV_CELL);
    if (!sv_nav_flee_step_from(blocked_cells, field_dist[slot], NAV_COLS, NAV_ROWS, c, r, f->goal_c, f->goal_r, &step_c, &step_r)) return false;
    return direction_from_cells(foot, c, r, step_c, step_r, dir);
}

bool sv_nav_los(Vector2 a, Vector2 b)
{
    sv_nav_init();
    return sv_nav_line_free(blocked_cells, NAV_COLS, NAV_ROWS, a, b);
}
