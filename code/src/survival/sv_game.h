#ifndef SV_GAME_H
#define SV_GAME_H

#include <stdbool.h>
#include "raylib.h"
#include "sv_rules.h"
#include "sv_assets.h"

/*
 * Simulação de uma partida do Modo Sobrevivência: jogador, armas, inimigos, chefes e
 * itens. Nada aqui desenha ou lê o teclado; quem chama passa o movimento e o desenho
 * fica em sv_render.c. Assim a partida pode ser simulada sem janela, nos testes.
 */

// Mapa: 8 x 6 áreas, cada uma com o tamanho de uma sala do catálogo.
#define SV_COLS 8
#define SV_ROWS 6
#define SV_CELL_W 531
#define SV_CELL_H 438
#define SV_WORLD_W (SV_COLS * SV_CELL_W)
#define SV_WORLD_H (SV_ROWS * SV_CELL_H)

#define SV_MAX_ENEMIES 660          // Teto de inimigos em tela (a Hora Extra sobe o limite de nascimentos até aqui)
#define SV_ENEMY_LIMIT 320          // Teto antigo de nascimentos (até o passo 38); desde o passo 39 o teto é sv_enemy_cap(ato), de 130 a 160
#define SV_MAX_SHOTS 120
#define SV_MAX_ZONES 80
#define SV_MAX_HAZARDS 140
#define SV_MAX_GEMS 700
#define SV_MAX_FX 160
#define SV_MAX_DAMAGE_TEXT 80       // Números de dano em tela ao mesmo tempo; o mais velho dá lugar ao novo
#define SV_DAMAGE_TEXT_LIFE 0.7f    // Segundos que um número fica subindo até sumir
#define SV_DAMAGE_TEXT_MERGE 0.25f  // Golpes no mesmo alvo dentro desse tempo somam no mesmo número
#define SV_MAX_WEAPONS 5          // Vagas de poderes (eram 6)
#define SV_MAX_PASSIVES 5         // Vagas de passivas (eram 6). A Lanterna não ocupa vaga: é um espaço extra (passo 23)
#define SV_PASSIVE_SLOTS (SV_MAX_PASSIVES + 1)   // Tamanho da lista de passivas: as 5 vagas mais a Lanterna
#define SV_WEAPON_MAX_LEVEL 10    // Nível máximo de cada poder (era 5, com os mesmos valores máximos)
#define SV_PASSIVE_MAX_LEVEL 10   // Nível máximo de cada passiva (era 5, com os mesmos valores máximos)
#define SV_TRAIL 16
#define SV_MAX_COLEGAS 4
#define SV_PROMPT_TYPING 0.8f   // Segundos que o Prompt da IARA leva para digitar o comando

typedef enum { SV_PLAYING, SV_LEVELUP, SV_DEAD, SV_WON } SvPhase;

// Trapaças do modo debug (veja sv_debug.c). Cada uma liga e desliga.
typedef enum { CHEAT_GOD, CHEAT_NO_SPAWN, CHEAT_ONE_HIT, CHEAT_FREEZE, CHEAT_COUNT } SvCheat;

typedef enum
{
    W_GRAMPEADOR, W_AVISO, W_CANECA, W_POSTITS, W_NAOPERTURBE, W_DEPLOY, W_NOTA, W_MODUS,
    W_TABELA, W_COLEGA, W_NOVACONVERSA, W_PROMPT, W_VERA, W_FIBRA, W_CALOR, W_NEGACAO, W_RECURSAO,
    W_ELASTICO, W_COUNT   // O último entra no passo 24: os números dos poderes antigos não mudam
} SvWeaponId;

typedef enum
{
    P_CAFE, P_MANUAL, P_COLINHA, P_ERGONOMIA, P_CRACHA, P_SAUDE, P_NETWORK, P_HORAEXTRA,
    P_REGEN, P_SORTE, P_ESPINHOS, P_FOCO, P_LANTERNA, P_COUNT
} SvPassiveId;

typedef enum
{
    EN_CHAMADO, EN_NOTIFICACAO, EN_ESVAZIADO, EN_DADO, EN_ALUCINACAO, EN_AUTORESPOSTA,
    EN_CRACHA, EN_AFOGADO, EN_AUDITOR, EN_ECO, EN_MINI, EN_COUNT
} SvEnemyType;

typedef struct
{
    Vector2 pos;
    Vector2 vel;
    float hp, max_hp;
    float hurt_flash;
    float anim;
    float timer;          // Relógio próprio (zigue-zague, cuspe, puxão)
    float confused;       // Segundos de confusão (inimigo desorientado, anda sem rumo)
    float wcd[W_COUNT];   // Intervalo de dano de cada arma sobre este inimigo
    float aux_angle;      // Direção fixa (Dado Enviesado)
    float detour;         // Segundos desviando de um objeto
    float warn;           // Eco: segundos que faltam do círculo de aviso do puxão (acertá-lo cancela)
    float pull;           // Eco: segundos que faltam do puxão em andamento
    Vector2 nav_n;        // Navegação: normal (para fora) do último contato com um objeto
    Vector2 nav_mark;     // Navegação: onde estava no começo da janela de travamento
    float nav_time;       // Navegação: tempo da janela de travamento
    float nav_side_mem;   // Navegação: segundos em que o lado do desvio ainda vale (evita ir e voltar na quina)
    Vector2 nav_aim;      // Afogado: ponto com linha de tiro livre até o jogador, escolhido por último
    float nav_aim_time;   // Afogado: segundos até escolher o ponto de novo
    bool nav_aim_ok;      // Afogado: nav_aim vale
    float nav_lost;       // Navegação: segundos seguidos preso e fora da tela (passou de SV_NAV_LOST_SECONDS, renasce na borda)
    float carried;        // Auditor: XP dos chips que recolheu do chão (devolvido com bônus ao morrer)
    int chips;            // Auditor: quantos chips recolheu (ele cresce a cada um)
    int detour_sign;
    int type;
    int tier;             // Chamado: nível de força pelo ato em que nasceu (sv_chamado_tier); 0 nos demais
    int facing;           // 0 frente, 1 lado, 2 costas
    bool flip;
    bool fake;            // Cópia da Alucinação: some ao ser tocada e não dá nada
    bool wall;            // Anda reto, sem perseguir
    unsigned id;
    bool alive;
} SvEnemy;

typedef struct
{
    Vector2 pos, vel;
    float damage, radius, life;
    int pierce;
    int kind;              // 0 grampo, 1 pacote de dados do Suporte de TI, 2 nota fiscal (vai e volta), 3 chamada recursiva, 4 aviso prévio, 5 elástico (ricocheteia)
    float turn_time;       // Nota fiscal: quando a vida chega a este valor ela vira e volta para o jogador
    float speed;           // Nota fiscal: velocidade de ida e de volta
    float spin;            // Nota fiscal: ângulo atual do giro
    bool returning;        // Nota fiscal: já está voltando
    int depth;             // Recursão: quantas vezes ainda se divide ao acertar. Elástico: quantos ricochetes ainda faltam
    unsigned hit_ids[4];
    unsigned target_id;    // Aviso prévio: o inimigo que o avião persegue (0 = nenhum, 0xB055 é o chefe)
    float blast;           // Aviso prévio: raio do carimbo na chegada
    int owner;             // Dupla: quem disparou (0 ou 1). No solo é sempre 0
    int weapon;            // Poder que disparou (-1 = Outros), para o dano por poder do relatório
    bool alive;
} SvShot;

typedef enum { ZONE_CIRCLE, ZONE_RECT } SvZoneShape;
typedef enum { ZK_CANECA, ZK_DEPLOY, ZK_AVISO, ZK_PROMPT, ZK_VERA, ZK_FIBRA, ZK_CALOR, ZK_NEGACAO } SvZoneKind;

typedef struct
{
    Vector2 pos;
    float radius;          // Círculo: raio. Retângulo: meia largura
    float length;          // Retângulo: comprimento a partir de pos
    float angle;           // Graus
    float delay, life, max_life;
    float damage;
    float confuse;
    int shape, kind;
    unsigned target_id;    // Prompt da IARA: o inimigo que recebe o comando (0xB055 é o chefe)
    bool target_boss;
    int text;              // Prompt da IARA: qual comando é digitado
    int owner;             // Dupla: quem criou a área (0 ou 1). No solo é sempre 0
    int weapon;            // Poder que criou a área (-1 = Outros)
    float tick;            // Mapa de Calor: tempo até a próxima queimadura
    bool fired;
    bool alive;
} SvZone;

typedef enum { HZ_CIRCLE, HZ_PROJ, HZ_BEAM } SvHazardKind;
typedef enum { HZT_NONE, HZT_SAFE, HZT_FALSE, HZT_WAVE } SvHazardTag;   // IARA: a zona segura de verdade e a falsa (Resposta Confiante); a gota da Onda (desenhada como faixa contínua)
typedef enum { EFF_NONE, EFF_SLOW, EFF_ROOT, EFF_INVERT } SvEffect;

typedef struct
{
    int kind;
    int sprite;            // SvSpriteId, ou -1 para desenhar um cartão
    Vector2 pos, vel;
    float radius;          // Raio (círculo e projétil) ou meia largura (feixe)
    float length;          // Feixe
    float angle;           // Graus
    float warn, warn_total;
    float life, max_life;
    float damage;
    float tick, tick_timer; // Dano repetido (0 = dano único)
    float effect_time;
    int effect;
    bool homing;
    bool applied;
    bool teleport_boss;    // Diego sai por esta porta
    int tag;               // SvHazardTag (só a Resposta Confiante da IARA usa)
    bool alive;
} SvHazard;

typedef struct
{
    Vector2 pos;
    float value;
    int kind;              // 0 XP, 1 Banco de Horas, 2 Marmita, 3 Baú
    bool pulled;
    bool alive;
} SvGem;

typedef enum { FX_DEATH, FX_EXPLOSION, FX_LINK, FX_FLASH, FX_WAVE, FX_BAND } SvFxKind;   // FX_BAND: o elástico esticado de um inimigo ao próximo

typedef struct
{
    int kind;
    Vector2 pos, pos2;
    float t, life;
    float scale;
    bool alive;
} SvFx;

// Número de dano que sobe do alvo e some. Golpes seguidos no mesmo alvo, do mesmo jogador, somam no
// mesmo número (assim o dano contínuo das áreas não vira uma chuva de números)
typedef struct
{
    Vector2 pos;
    float value;           // Dano que de fato saiu da vida do alvo
    float t;               // Tempo de vida, de 0 a SV_DAMAGE_TEXT_LIFE
    int target;            // Índice do inimigo, ou -1 para o chefe
    int owner;             // Dupla: índice de quem acertou (0 no solo)
    bool crit;             // Algum dos golpes somados foi crítico
    int tone;              // Chefe com janela de dano (IARA): -1 número fraco (fora da janela), 0 comum, 1 forte (dentro da janela)
    bool alive;
} SvDamageText;

typedef struct
{
    int id;
    int level;
    float cooldown;
    float angle;
    Vector2 mark;          // Tabela-Verdade: a primeira casa do tabuleiro
    float swap;            // Tabela-Verdade: segundos até o V e o F trocarem de lugar
    int board_cells;       // Tabela-Verdade: casas do lado do tabuleiro (0 = ainda não abriu)
    int pulse;             // Tabela-Verdade: quantas trocas já houve (a 1a abre com o xadrez de fase 0, a 2a com o de fase 1...)
} SvWeapon;
typedef struct { int id; int level; } SvPassive;

// Renê, "A Prova" (passo 19): casa colorida no chão. O jogador fica parado em cima da casa da vez para acendê-la.
typedef enum { PLATE_OFF, PLATE_LIT, PLATE_WRONG } SvPlateState;

typedef struct
{
    Vector2 pos;
    int color;             // Cor e símbolo da casa (0 a SV_PROVA_COLORS - 1)
    int state;             // SvPlateState
    float flash;           // Acesa ou errada: quanto falta para a casa voltar a apagada
    float cooldown;        // Casa recém-nascida ou recém-acesa: não conta ninguém em cima por este tempo
    float hold;            // Segundos parado em cima (de 0 a SV_PROVA_HOLD_SECONDS)
    bool twin;             // Dupla: esta é a gêmea da primeira cor (os dois jogadores ficam nas duas casas ao mesmo tempo)
    bool alive;
} SvPlate;

// IARA, "Desligar a IARA" (passos 8b e 21): terminal que o jogador desconecta resolvendo o puzzle dos cabos. Ao entrar nele saem
// cabos emaranhados até as tomadas em volta; um cabo pisca e o jogador fica na tomada onde ele termina para puxá-lo.
typedef struct
{
    Vector2 pos;
    bool on;               // Ligado (falso = desconectado, esperando voltar; o falso desligado some)
    bool fake;             // Terminal falso: desligar cura a IARA (passo 21)
    float progress;        // Fração do puzzle resolvida, de 0 a 1 (cabos puxados mais o que a tomada certa já encheu)
    float back;            // Desconectado: segundos até voltar
    float down_at;         // Segundo da luta em que foi desconectado (para o par, com até 1 s de diferença)
    float interrupted;     // Aceso por um instante quando um golpe zera o que a tomada tinha enchido
    bool engaged;          // O puzzle está aberto (alguém entrou no terminal)
    float disengage;       // Segundos sem ninguém por perto: passado o limite, o puzzle fecha e recomeça
    int cables_left;       // Cabos que faltam puxar
    int perm[SV_IARA_CABLES_MAX];       // perm[cabo] = tomada onde o cabo termina (o emaranhado)
    int blink;             // O cabo que pisca na ponta do terminal: o jogador segue o fio até a tomada dele
    float wobble[SV_IARA_CABLES_MAX];   // Curvatura de cada cabo (só o desenho)
    float sock_hold[SV_IARA_CABLES_MAX];   // Segundos que alguém está em cada tomada
    float base;            // Ângulo da primeira tomada
    float spark;           // Aceso por um instante quando alguém puxou a tomada errada
    float pulled;          // Aceso por um instante quando um cabo saiu
    bool alive;
} SvTerminal;

// IARA na fúria ("Alucinação Total"): cópia que repete os golpes com dano reduzido; só a verdadeira toma dano
typedef struct
{
    Vector2 pos;
    float phase;           // Ângulo de órbita em volta da IARA, em radianos
    bool alive;
} SvIaraClone;

typedef struct
{
    bool active;
    int id;
    Vector2 pos;
    float hp, max_hp;
    float radius;
    float timer;
    float cooldown[4];
    float attack_anim;     // Tempo restante da animação de ataque
    float scheduled;       // Ação marcada para daqui a alguns segundos
    int scheduled_id;
    Vector2 sched_pos;     // Dados da ação marcada
    Vector2 sched_dir;
    int shields;
    float invulnerable;
    float hurt_flash;
    int facing;
    bool flip;
    bool announced_final; // IARA: a trilha final já começou
    // Passo 5: resistência, janela de vulnerabilidade, fúria e golpes combinados (só Impressora, Modelo e Diego)
    float fight;           // Segundos de luta desde que o chefe surgiu (a fúria vem aos SV_BOSS_RAGE_SECONDS)
    int cycle;             // Ciclo do ato em que ele surgiu (1 = primeiro; define janela mais curta e golpes extras)
    float window;          // Segundos que faltam da janela aberta (0 = fechada); dentro dela o chefe toma 100% (dano normal)
    float window_total;    // Duração da última janela aberta (a interface usa para encher a barra)
    float window_rearm;    // Passo 31: segundos até o chefe poder abrir outra janela (começa quando a janela fecha); enquanto > 0 a mecânica que abre a janela fica travada
    bool rage;             // Fúria: acontece uma vez por chefe
    int rage_count;        // Sem uso desde o passo 12 (a Impressora na fúria não atola mais)
    int combo_left;        // Golpes combinados que ainda faltam sair (Hora Extra)
    float combo_timer;     // Tempo até o próximo golpe combinado
    int combo_from;        // O golpe que originou o combo
    bool prediction_chain; // Modelo: este Sobreajuste é o segundo seguido da fúria
    Vector2 pred_pos;      // Modelo: onde o Sobreajuste previu que o jogador estaria
    int pred_target;       // Modelo: quem ela mirou (dupla)
    Vector2 last_pos[2];   // Última posição de cada jogador (para estimar a velocidade)
    Vector2 pvel[2];       // Velocidade estimada de cada jogador em px/s
    bool tracking;         // last_pos já foi preenchida
    // Passo 19: a prova do Renê (sequência de cores e casas coloridas)
    SvPlate plates[SV_PROVA_MAX_PLATES];
    int plate_count;       // Casas em cena (0 enquanto a prova se refaz)
    int chain_len;         // Cores da sequência (3, 4 ou 5)
    int chain_next;        // Posição da próxima cor a pisar
    int seq[SV_PROVA_MAX_CHAIN]; // A sequência de cores que o quadro mostra
    float prova_pause;     // Prova pausada: casas apagadas até este tempo acabar (depois do Q.E.D.), e então nascem de novo
    float qed_flash;       // Q.E.D. aceso no quadro
    float swap_timer;      // Fúria: tempo até as casas trocarem de lugar
    float swap_warn;       // Fúria: aviso de que a troca vem aí
    float wrong_flash;     // A sequência acabou de ser zerada (o quadro pisca)
    // Passo 8b: "Desligar a IARA"
    int iara_phase;        // 1 Assistente, 2 Treinamento, 3 Maré (0 até a primeira conta)
    SvTerminal terminals[SV_IARA_TERMINAL_SLOTS];
    int terminal_count;
    SvAreaRect arena;      // A arena da luta: a maré avança dela para dentro
    SvAreaRect min_dry;    // O mínimo seco: sempre contém os terminais e cabe o jogador
    float tide;            // Nível da maré (0 = seca, 1 = só o mínimo seco)
    float water_tick[2];   // Cada jogador: tempo até o próximo dano leve da água
    bool water_in[2];      // Cada jogador: estava na água no último quadro (a interface mostra o aviso)
    float copy_cd;         // Fase 2: segundos até o próximo golpe imitado
    int copy_weapon;       // Fase 2: o poder imitado agora (-1 = padrão, sem dados)
    float wave2_timer;     // Fase 3: segundos até a segunda onda do par (0 = não há)
    Vector2 wave2_pos, wave2_dir;
    SvIaraClone clones[SV_IARA_COPIES];
    float copy_cast_flash; // As cópias acabaram de repetir um golpe (o desenho pisca)
    Vector2 answer_safe, answer_fake;   // Resposta Confiante: o centro da zona verdadeira e o da falsa
    float answer_warn;     // Resposta Confiante: segundos que faltam do aviso (0 = não há)
    float answer_flash;    // O pulso acabou de sair (o desenho clareia a tela)
    float window_cap;      // IARA: dano que ela ainda pode levar nesta janela antes de fechar (vida absoluta); 0 = sem teto
    float window_taken;    // IARA: dano já tomado nesta janela
} SvBoss;

// Números de um jogador na partida, para a tabela do fim da partida em dupla (veja sv_duo.h)
typedef struct
{
    int kills;             // Inimigos derrotados por tiros, áreas e golpes deste jogador
    int falls;             // Vezes que caiu
    int revived;           // Vezes que o parceiro o levantou
    int revives_given;     // Vezes que levantou o parceiro
    float damage_dealt;    // Dano em inimigos e chefes (só o que de fato saiu da vida deles)
    int coins;             // Banco de Horas que este jogador pegou (o total da partida segue em sv_run.coins)
    float weapon_damage[W_COUNT];  // Parte de damage_dealt que veio de cada poder (a IARA da fase 2 imita o de maior valor)
    float other_damage;            // O resto: Espinhos e o que não vem de um poder
    float weapon_since[W_COUNT];   // Segundo da partida em que o poder entrou (para o DPS do relatório)
    int killed_by_kind;            // Quem derrubou da última vez: SV_HIT_* (SV_HIT_NONE = ninguém)
    int killed_by_id;              // Tipo do inimigo ou id do chefe
} SvPlayerStats;

// Origem de um golpe no jogador, para o "Demitido por" do relatório. Quando a medição do
// rebalanceamento (sv_medicao_causa) entrar na develop, ela passa a ser a única origem.
enum { SV_HIT_NONE, SV_HIT_ENEMY, SV_HIT_BOSS };

typedef struct
{
    Vector2 pos;
    Vector2 facing_vector;
    int direction;         // Índice de direção do personagem (EAST, SOUTH...)
    float walk_time;
    float hp, max_hp;
    unsigned adj_signature;   // Ajustes remotos: os valores que já estão nos atributos (sv_ajustes_assinatura)
    int start_weapon;         // Poder com que a partida começou: o do personagem, ou o que o ajuste pediu
    float hp_adj;          // Ajustes remotos (sv_ajustes.h): o fator de vida que já está dentro de max_hp (0 = ainda sem, vale 1)
    float invulnerable;
    float hurt_flash;
    float slow, root, invert;
    int level;
    float xp;
    int xp_needed;
    int pending_levels;
    bool revive_ready;
    float dmg_mult, cooldown_mult, area_mult, speed_mult, xp_mult, magnet_range, armor, duration_mult;
    float step_timer;
    float regen;           // Vida recuperada por segundo (antes do teto de cura)
    float heal_bucket;     // Balde da cura contínua: regeneração, enfermeira e abates tiram dele (veja sv_heal_bucket_*)
    float vision_mult;     // Multiplica o raio da luz do jogador (passivo Lanterna)
    int character;         // SvCharacterId em uso nesta partida
    float crit_chance;     // Chance de golpe crítico (dobro do dano)
    float coin_mult;       // Multiplica o Banco de Horas ganho ao fim
    int coin_luck;         // Pontos percentuais extras na chance de soltar Banco de Horas
    float negate_flash;    // Aviso na tela logo depois que a Vera Fischer anula um golpe
    float move_recharge;   // Bônus de recarga enquanto anda (Julio)
    float kill_heal;       // Vida recuperada a cada kill_heal_every abates (Nicollas)
    int kill_heal_every;
    int kills_since_heal;
    int extra_colleagues;  // Vasco: colegas a mais quando ele tem o Colega de Plantão
    float pure_every;      // Função Pura (Danilo): segundos entre um golpe anulado e o próximo (0 = não tem)
    float pure_timer;      // Tempo até a Função Pura voltar; 0 = pronta para anular o próximo golpe
    float pure_flash;      // Aviso na tela logo depois que a Função Pura anula um golpe
    float feedback_every;  // Feedback Imediato (Baudel): segundos entre um disparo geral e o próximo (0 = não tem)
    float feedback_timer;  // Tempo até o Feedback Imediato voltar; 0 = pronto para disparar no próximo golpe
    float feedback_flash;  // Anel e texto logo depois que o Feedback Imediato dispara
    bool moving;           // Andando neste quadro
    float down_time;       // Dupla: segundos que quem caiu ainda pode esperar o parceiro (veja SV_DUO_DOWN_TIME)
    bool out;              // Dupla: o tempo de quem caiu acabou; continua caído e não pode mais ser levantado
    bool down;             // Dupla: caiu e espera o parceiro levantar (nunca acontece no solo)
    float revive;          // Dupla: segundos que o parceiro já passou ao lado para levantar este jogador
    SvPlayerStats stats;   // Números da partida, zerados no começo junto com o resto de sv_run
    SvWeapon weapons[SV_MAX_WEAPONS];
    int weapon_count;
    SvPassive passives[SV_PASSIVE_SLOTS];
    int passive_count;     // Quantas passivas tem, contando a Lanterna (veja sv_passive_slots_used para as vagas)
    int level_ups;         // Subidas de nível já oferecidas a este jogador (as 5 primeiras garantem uma carta de poder: passo 23)
} SvPlayer;

// Dupla: o que é de cada jogador e fica guardado enquanto o outro está "em cena" (veja sv_duo.c)
typedef struct
{
    SvPlayer player;
    Vector2 trail[SV_TRAIL];
    float trail_timer;
    Vector2 colega_pos[SV_MAX_COLEGAS];
    Vector2 colega_dir[SV_MAX_COLEGAS];
    float colega_cd[SV_MAX_COLEGAS];
    float colega_attack[SV_MAX_COLEGAS];
    float colega_walk[SV_MAX_COLEGAS];
    bool colega_moving[SV_MAX_COLEGAS];
    Vector2 colega_vel[SV_MAX_COLEGAS];
    Vector2 colega_leader;
    float colega_heal;
    float colega_heal_flash;
} SvSeat;

#define SV_DUO_PLAYERS 2

// Evento do ato em andamento (veja sv_rules.h): avisa por SV_EVENT_WARNING e então solta a formação em passos
#define SV_MAX_EVENTS 2             // Na Hora Extra (ciclo 2 em diante) dois eventos ao mesmo tempo
typedef struct
{
    int id;                // SvEventId
    float warn;            // Segundos de aviso que faltam (o evento só solta inimigos depois)
    float elapsed;         // Segundos do evento já passados, depois do aviso
    int step;              // Próximo passo da formação
    float angle;           // De onde o evento vem, em radianos ao redor do foco (a interface marca a borda da tela)
    int truth_start;       // Tabela-Verdade: qual xadrez vale V no começo (0 ou 1)
    float truth_tick[2];   // Tabela-Verdade: cada jogador, tempo até poder tomar outro dano do chão
    bool alive;
} SvEventState;

typedef struct { int kind; int id; } SvChoice; // kind: 0 arma nova, 1 evolui arma, 2 passivo novo, 3 evolui passivo, 4 marmita (só com vida < 50%), 5 banco de horas, 6 chip de XP (pontos de ranking), 7 socorro (dupla: levanta o parceiro caído; id = índice dele)

typedef struct
{
    SvPhase phase;
    float time;
    int act;               // Posição do ato dentro do ciclo, de 0 a 4 (tabela de nascimentos, música e luz)
    int act_number;        // O ato da partida, de 0: ato I = 0, a Hora Extra continua (VI = 5, VII = 6...)
    float act_start;       // Segundo da partida em que o ato atual começou
    bool boss_pending;     // O chefe do ato ainda vai surgir (aos 2:30 do ato)
    bool calm_warned;      // O aviso "A IARA ESTÁ CHEGANDO" deste ato já saiu (calmaria dos últimos 30 s)
    int kills;
    int coins;             // Banco de Horas coletado na partida
    int bosses_defeated;
    float spawn_accumulator;
    float refill_accumulator;   // Ato I (passo 18): reposição dos inimigos até o mínimo em tela
    SvEventState events[SV_MAX_EVENTS];   // Eventos avisando ou em andamento
    int event_launched;                   // Quantos eventos do ato já foram disparados (0 a SV_EVENTS_PER_ACT)
    float event_time[SV_EVENTS_PER_ACT];  // Segundo do ato em que cada evento dispara
    int event_last;                       // O último evento sorteado no ato (para não repetir em seguida), -1 nenhum
    float special_timer[SV_SPECIAL_COUNT]; // Segundos até o próximo especial poder nascer
    float special_scan;                   // Tempo até a próxima contagem dos especiais vivos
    int special_alive[SV_SPECIAL_COUNT];  // Especiais vivos na última contagem
    float eco_cooldown;                   // Espera comum a todos os Ecos para o próximo puxão
    unsigned next_enemy_id;
    unsigned rng;
    SvPlayer player;
    SvBoss boss;
    SvEnemy enemies[SV_MAX_ENEMIES];
    SvShot shots[SV_MAX_SHOTS];
    SvZone zones[SV_MAX_ZONES];
    SvHazard hazards[SV_MAX_HAZARDS];
    SvGem gems[SV_MAX_GEMS];
    SvFx fx[SV_MAX_FX];
    SvDamageText damage_text[SV_MAX_DAMAGE_TEXT];
    Vector2 trail[SV_TRAIL];
    Vector2 colega_pos[SV_MAX_COLEGAS];   // Colegas de Plantão
    Vector2 colega_dir[SV_MAX_COLEGAS];   // Para onde cada um olha
    float colega_cd[SV_MAX_COLEGAS];      // Recarga de cada um
    float colega_attack[SV_MAX_COLEGAS];  // Tempo que falta da animação do golpe
    float colega_walk[SV_MAX_COLEGAS];    // Quadro da caminhada, avança com a distância andada
    bool colega_moving[SV_MAX_COLEGAS];
    Vector2 colega_vel[SV_MAX_COLEGAS];   // Velocidade atual de cada um, suavizada
    Vector2 colega_leader;                // Onde o jogador estava no quadro anterior
    float colega_heal;                    // Enfermeira: tempo até a próxima cura
    float colega_heal_flash;              // Brilho da cura, para o desenho
    float trail_timer;
    SvChoice choices[3];
    int choice_count;
    int area;              // Área do mapa sob o jogador
    int enemy_count;
    float banner;          // Aviso grande na tela (novo ato, chefe)
    const char *banner_text;
    float banner_age;      // Há quanto tempo o aviso atual está na tela (segundos reais)
    const char *banner_next;   // O aviso que espera a vez: entra quando o atual já pôde ser lido
    float banner_next_seconds;
    float shake;
    int bonus_points;            // Pontos de ranking das cartas do nível máximo (somam na pontuação)
    int score_kills[SV_SCORE_LEVELS];        // Abates fora da Hora Extra, por nível de força (índice 0 = nível 1); sem os clones falsos
    int score_extra_kills[SV_SCORE_LEVELS];  // Abates na Hora Extra (ato VI em diante), por nível
    float extra_time;            // Segundos vividos na Hora Extra (já contados em time)
    bool iara_defeated;          // A IARA caiu: a partida já é uma vitória, mesmo que continue
    bool endless;                // O jogador escolheu continuar depois da IARA (Hora Extra: ato VI em diante)
    bool cheated;                // Alguma trapaça foi usada: a partida não conta para o progresso do save
    bool cheats[CHEAT_COUNT];    // Trapaças ligadas agora
    bool bancada;                // A partida foi montada na bancada do debug (sv_cheat_bancada); sempre é trapaceada também
    int bancada_act;             // Ato em que a bancada começou (0 a 4)
    int bancada_build;           // Build da bancada (0 fraca, 1 média, 2 forte; veja sv_rules.h)

    // Modo dupla (sv_duo.c). No solo duo fica false, active fica 0 e seats não é usado.
    bool duo;                    // A partida é em dupla
    int active;                  // Jogador que está em player e nos campos colega_* e trail agora
    int chooser;                 // Quem está escolhendo a carta do nível (SV_LEVELUP)
    SvSeat seats[SV_DUO_PLAYERS]; // Guarda o jogador que não está ativo
} SvRun;

extern SvRun sv_run;

// Velocidade do tempo escolhida pelo jogador (1, 2 ou 3), em qualquer momento da partida.
extern int sv_time_scale;

// -----------------------------------------------------------------------------
// Modo debug: trapaças para testar o jogo à mão. Qualquer uma marca a partida como trapaceada.
// -----------------------------------------------------------------------------

extern bool sv_debug_mode;   // Ligado por Shift+F1 e senha (sv_debug.c). Libera as trapaças e todos os personagens.

/** @brief Personagem que vale de verdade: o pedido, se estiver liberado (ou com o debug ligado), senão o Estagiário.
 *  A aparência carregada, a habilidade da partida e o save usam todos este mesmo valor. */
int sv_playable_character(int character);

// O progresso do save somado ao da partida em andamento (partida com trapaça não soma).
SvProgress sv_progress_now(void);

// Se o poder pode sair nas cartas: com o debug ligado todos podem.
bool sv_weapon_available(int weapon);

// Passo 23: vagas de passiva em uso (a Lanterna é espaço extra e não conta) e se uma passiva ainda cabe
int sv_passive_slots_used(const SvPlayer *p);
bool sv_passive_has_room(const SvPlayer *p, int passive);

// O progresso já gravado no save, sem a partida em andamento.
SvProgress sv_progress_saved(void);

// A partida é uma vitória (a IARA caiu, continuando ou não).
bool sv_run_won(void);

// Continua a partida vencida, na Hora Extra (ato VI). Só vale logo depois de derrotar a IARA.
bool sv_game_continue(void);

// Passa para o ato seguinte (chamado quando o chefe do ato morre): zera o relógio do ato e deixa o próximo chefe pendente.
void sv_act_advance(void);

// Ciclo da partida agora: 1 nos atos I a V, 2 na Hora Extra (VI a X), 3 depois... (para a interface mostrar)
int sv_run_cycle(void);

// Segundos que o ato atual já durou.
float sv_act_elapsed(void);

// Abates feitos na Hora Extra (do ato VI em diante).
int sv_overtime_kills(void);

// Tudo que a pontuação precisa, acumulado durante a partida (abates por nível, segundos, atos e cartas).
SvScoreInput sv_run_score_input(void);

// A pontuação da partida agora. O relatório e o ranking leem daqui: ninguém refaz a conta (veja sv_score_total).
int sv_run_score(void);

// Nível de força do inimigo, de 1 a 5.
int sv_enemy_level(int type);

// Eventos do ato, para a interface ler (nome, tempo e de onde vêm); index de 0 a sv_event_active_count() - 1.
int sv_event_active_count(void);                // Eventos avisando ou em andamento agora (0 a 2)
const char *sv_event_name_at(int index);        // Nome em maiúsculas ("MARÉ")
float sv_event_warning_left(int index);         // Segundos de aviso que faltam (0 quando já começou)
float sv_event_time_left(int index);            // Segundos que faltam do evento; durante o aviso é a duração toda
Vector2 sv_event_origin(int index);             // Ponto do mundo de onde o evento vem (no anel em volta de quem está em cena, dentro da tela)

// Marca no chão de um grupo do evento (passo 13): onde ele vai nascer, segundo a posição de quem está em cena agora.
// kind 0 é uma mancha circular; kind 1 é a faixa da parede de Dados (de lado a lado, de comprimento 2 * half_length, andando para heading);
// kind 2 é a fila de Crachás (de comprimento 2 * half_length ao longo de heading).
// seconds é o tempo que falta para o grupo nascer (durante o aviso, conta o aviso); strong é verdadeiro para o próximo grupo a nascer.
typedef struct
{
    Vector2 pos;
    float radius;          // Raio da mancha (kind 0)
    float heading;         // Direção em que a formação anda, em radianos (kind 1)
    float half_length;     // Metade do comprimento da faixa (kind 1)
    float seconds;
    int kind;
    int step;              // Passo da formação a que a marca pertence
    bool strong;
} SvEventMark;

// Marcas do evento de índice index (as de grupos que já nasceram saem). Preenche até max marcas e devolve quantas são.
int sv_event_marks(int index, SvEventMark *out, int max);
bool sv_event_truth_info(int *phase, float *warn, float *flip_in, bool *grace);   // Tabela-Verdade em cena? (fase do xadrez, aviso que falta, tempo até virar, folga). Falso se não há

// Eco: tempo até o próximo puxão poder começar (comum a todos os Ecos).
float sv_eco_cooldown(void);

// Quantos inimigos do tipo estão vivos agora.
int sv_enemy_alive_count(int type);

// Peso do tipo no fluxo base do ato (0 se não nasce no fluxo, só em evento ou como especial), no segundo do ato.
int sv_spawn_weight(int act, int type, float seconds_in_act);

// Modo dupla: ligado antes de sv_game_start para a próxima partida ser em dupla (veja sv_duo.h).
extern bool sv_duo_mode;

bool sv_cheat_active(int cheat);
void sv_cheat_toggle(int cheat);
void sv_cheat_clear_toggles(void);

/** @brief Dá o poder no nível indicado (1 a SV_WEAPON_MAX_LEVEL), muda o nível se já tem, ou tira (nível 0). Falso se não couber. */
bool sv_cheat_set_weapon(int weapon, int level);
bool sv_cheat_set_passive(int passive, int level);
int sv_cheat_weapon_level(int weapon);    // 0 se o jogador não tem
int sv_cheat_passive_level(int passive);

/**
 * @brief Bancada de testes: leva a partida para o começo de um ato com uma build pronta, para testar cada
 * chefe sem jogar a partida inteira. Limpa inimigos, perigos e o chefe da tela, troca os poderes e passivas
 * pela build (a mesma nos dois jogadores da dupla), sobe o nível junto, cura, avança o relógio para o começo
 * do ato e deixa o chefe do ato pendente (surge 2:30 depois), com os anteriores já derrotados. Marca a partida como bancada e trapaceada.
 * @param act   ato de 0 (I) a 4 (V)
 * @param build 0 fraca, 1 média, 2 forte (sv_bancada_build)
 */
void sv_cheat_bancada(int act, int build);

void sv_cheat_spawn_boss(int boss);
void sv_cheat_kill_boss(void);
/** Adianta o relógio da luta até a fúria, que entra pelo caminho normal no próximo quadro.
 *  @return 0 sem chefe na tela, 1 fúria pedida, 2 o chefe já está em fúria */
int sv_cheat_boss_rage(void);
void sv_cheat_spawn_enemies(int type, int count);
void sv_cheat_event(int event);                   // Dispara o evento agora, com o aviso (0 a EV_COUNT - 1)
void sv_cheat_level_up(void);
void sv_cheat_heal(void);
void sv_cheat_revive(void);                // Ctrl+Z de volta
void sv_cheat_jump_time(float seconds);
void sv_cheat_jump_to_boss(float lead_seconds);   // Avança o relógio até faltarem lead_seconds para o chefe do ato surgir
void sv_cheat_clear_enemies(void);
void sv_cheat_clear_hazards(void);

const char *sv_enemy_name(int type);
float sv_enemy_radius(int type);   // Raio de colisão do inimigo, para o desenho do debug

/** @brief Quantos colegas de plantão estão em campo agora (0 se o jogador não tem o poder). */
int sv_colega_count(void);

/**
 * @brief Valores efetivos da build do jogador, para a ficha e o HUD lerem (nunca refazer a conta na tela).
 * Todos aceitam o jogador em cena ou o guardado da dupla (sv_duo_player).
 */
float sv_player_armor(const SvPlayer *p);              // Armadura somada em fração (0,2 = 20%), sem o teto
float sv_player_damage_reduction(const SvPlayer *p);   // Redução de dano de fato, já com o teto de 50% (0 a 0,5)
float sv_player_heal_cap(const SvPlayer *p);           // Teto de cura contínua por segundo (2% da vida máxima)
float sv_player_heal_per_second(const SvPlayer *p);    // Cura contínua média por segundo (regeneração + enfermeira), já com o teto

/** @brief Pontos de ranking acumulados pelas cartas do nível máximo na partida (o passo 7 soma na pontuação). */
int sv_run_bonus_points(void);

/** @brief Começa uma partida nova com os upgrades permanentes aplicados. */
void sv_game_start(unsigned seed);

/** @brief Avança a partida. move é o movimento desejado, de -1 a 1 em cada eixo. */
void sv_game_update(float dt, Vector2 move);

/** @brief O mesmo, em dupla: move é o do jogador 1 e move2 o do jogador 2. No solo move2 é ignorado. */
void sv_game_update_duo(float dt, Vector2 move, Vector2 move2);

/** @brief Aplica a escolha do nível (0 a 2) e retoma a partida. */
void sv_game_choose(int index);

/** @brief Coloca no Banco de Horas o que a partida rendeu e atualiza os recordes. Chamar uma vez ao fim. */
int sv_game_finish(void);

// Atributos dos poderes por nível (valores base, sem os bônus do jogador).
typedef enum { WSTAT_DAMAGE, WSTAT_COOLDOWN, WSTAT_COUNT, WSTAT_AREA, WSTAT_EXTRA } SvWeaponStat;
float sv_weapon_stat(int weapon, int stat, int level);

// Dados para os menus e o desenho.
const char *sv_weapon_name(int weapon);
SvSpriteId sv_weapon_icon(int weapon);
const char *sv_passive_name(int passive);
SvSpriteId sv_passive_icon(int passive);
const char *sv_choice_title(const SvChoice *choice);
const char *sv_choice_text(const SvChoice *choice);

// Linhas "Atributo: de -> para" do que a escolha muda (até 6 linhas). Devolve quantas.
#define SV_CHOICE_LINES 6
int sv_choice_lines(const SvChoice *choice, char lines[SV_CHOICE_LINES][96]);
SvSpriteId sv_choice_icon(const SvChoice *choice);
int sv_choice_level(const SvChoice *choice);

// -----------------------------------------------------------------------------
// Ficha do funcionário (tela de novo nível): os atributos do jogador em cena (sv_run.player),
// com o valor que vale de verdade no jogo, lido das mesmas contas que o jogo usa.
// -----------------------------------------------------------------------------

typedef enum
{
    SV_STAT_VIDA, SV_STAT_REGEN, SV_STAT_ARMADURA, SV_STAT_VELOCIDADE,              // Sobrevivência
    SV_STAT_DANO, SV_STAT_RECARGA, SV_STAT_AREA, SV_STAT_DURACAO, SV_STAT_CRITICO,  // Ataque
    SV_STAT_COLETA, SV_STAT_XP, SV_STAT_SORTE, SV_STAT_VISAO,                       // Coleta
    SV_STAT_COUNT
} SvStat;

#define SV_STAT_GROUPS 3
const char *sv_stat_group_name(int group);
int sv_stat_group(SvStat stat);
const char *sv_stat_label(SvStat stat);

/** @brief Valor do atributo como a ficha mostra ("120 / 150", "-12%"...).
 *  @return false quando o atributo não está em uso (zero), para a ficha mostrar apagado. */
bool sv_stat_value(SvStat stat, char *out, size_t size);

/** @brief Linha da ficha que a carta muda, ou -1. A Marmita muda a Vida; Banco de Horas e Chip de XP, nenhuma. */
int sv_choice_stat(const SvChoice *choice);

/** @brief Valor do atributo depois da escolha, calculado aplicando a carta numa cópia do jogador.
 *  @return false se a carta não muda esse atributo. */
bool sv_stat_preview(const SvChoice *choice, SvStat stat, char *out, size_t size);

/** @brief Chance, em %, de um inimigo soltar Banco de Horas agora (a mesma conta do abate). */
int sv_coin_drop_chance(void);
const char *sv_boss_name(int boss);
int sv_area_ambient(int area);

// Relatório: de onde vem o próximo golpe no jogador e de qual poder vem o próximo dano causado.
// O poder -1 é "Outros". sv_credit_damage soma o dano no jogador em cena e no poder atual.
void sv_hit_cause(int kind, int id);
void sv_credit_damage(float amount);
const char *sv_killer_name(const SvPlayerStats *stats);
const char *sv_act_name(int act);   // act contado de 0, sem limite: "ATO I", "ATO VI"...
int sv_start_ambient(void);   // Ambiente da área onde a partida começa (para deixá-lo pronto no carregamento)
int sv_area_room(int row, int col);

// Auxiliares de simulação, usados também por sv_boss.c.
float sv_rand(void);                       // 0 a 1
float sv_rand_range(float lo, float hi);
Vector2 sv_player_pos(void);
void sv_hurt_player(float amount, int effect, float effect_time);
void sv_apply_status(int effect, float effect_time);

// Jogadores que os perigos dos chefes podem acertar: 1 no solo, 2 na dupla.
int sv_target_count(void);
bool sv_target_alive(int index);          // Está de pé (no solo, sempre)
Vector2 sv_target_pos(int index);
float sv_target_max_hp(int index);   // Vida máxima de quem está na posição index (os golpes de chefe tiram % dela)
void sv_hurt_target(int index, float amount, int effect, float effect_time);
void sv_apply_status_to(int index, int effect, float effect_time);
SvSpriteId sv_enemy_sprite(int type);
void sv_spawn_enemy_at(int type, Vector2 pos, bool fake);
/** @brief Mostra o dano amount subindo de pos (target: índice do inimigo, ou -1 para o chefe). Golpes seguidos no mesmo alvo somam. */
void sv_spawn_damage_text(Vector2 pos, float amount, int target, bool crit);
void sv_spawn_fx(int kind, Vector2 pos, float life, float scale);
bool sv_add_gem(Vector2 pos, int kind, float value);   // Falso se o chão está cheio e a gema não coube
void sv_banner(const char *text, float seconds);       // Aviso grande; se outro acabou de entrar, este espera a vez (NULL limpa tudo)
void sv_banner_now(const char *text, float seconds);   // O mesmo, trocando na hora o que estiver na tela
void sv_boss_spawn(int id);
void sv_boss_update(float dt);
void sv_hazards_update(float dt);
bool sv_damage_boss(float amount);   // O dano já passa pela resistência/janela do chefe; damage_dealt conta o que sobra depois dela
// Estado do chefe para a interface (barra do chefe). Valem 0/false se não há chefe ou se ele não usa janela (Renê e IARA, por enquanto)
bool sv_boss_window_open(void);       // A janela de vulnerabilidade está aberta?
float sv_boss_window_left(void);      // Segundos que faltam da janela (0 = fechada)
float sv_boss_window_total(void);     // Duração da janela atual (para a fração restante: left / total)
float sv_boss_window_rearm_left(void); // Passo 31: segundos que faltam para o chefe poder ficar vulnerável de novo (0 = livre, com janela aberta ou sem recarga)
bool sv_boss_in_rage(void);           // O chefe está em fúria?
float sv_boss_rage_left(void);        // Segundos até a fúria (0 se já está nela ou se o chefe não tem fúria)
float sv_boss_damage_mult_now(void);  // O multiplicador de dano que o chefe aplica agora (1,5 na janela; 0,5 ou 0,25 fora)
void sv_boss_clear_hazards(void);

// O jogador está parado agora? (o terminal da IARA só desconecta com quem está parado em cima)
bool sv_target_still(int index);
// Dupla: o jogador está preso (Mãos d'Água)? e o parceiro o solta encostando nele
float sv_target_root(int index);
void sv_target_release(int index);
// Um golpe acertou de fato o jogador index (a IARA interrompe o terminal em que ele estava)
void sv_boss_player_hit(int index);

// Dano causado ao chefe ou a um inimigo: soma no jogador em cena e no poder que está disparando (-1 = Outros)
void sv_credit_damage(float amount);

// Para onde a mira automática dos poderes aponta a partir de from (inimigo ou chefe); falso se não há alvo no alcance.
bool sv_aim_point(Vector2 from, float max_distance, Vector2 *pos);
float sv_boss_swap_warn(void);         // Prova Final: > 0 nos SV_PROVA_SWAP_WARN segundos antes de as casas trocarem de lugar
float sv_boss_rage_seconds(void);      // Segundos de luta até a fúria do chefe em cena (ajuste remoto por chefe)

// Renê, "A Prova" (passo 19): consultas para a interface (a barra do chefe e o desenho das casas e do quadro)
bool sv_boss_plates_active(void);      // O chefe é o Renê, está em cena e as casas contam quem pisa agora?
int sv_boss_plate_count(void);
bool sv_boss_plate_info(int index, Vector2 *pos, int *color, float *hold, int *state, bool *twin);   // hold de 0 a 1; falso se não existe
int sv_boss_chain_length(void);        // Cores da sequência (0 fora da luta com o Renê)
int sv_boss_chain_progress(void);      // Quantas cores já foram acesas
int sv_boss_chain_color(int slot, bool *done);   // Cor mostrada no lugar slot do quadro (-1 se não há)
float sv_boss_qed_flash(void);         // > 0 enquanto o "Q.E.D." está aceso
float sv_boss_wrong_flash(void);       // > 0 logo depois de pisar numa casa errada (o quadro pisca e sorteia outra ordem)
int sv_boss_shields(void);             // Escudos que o Renê ainda tem (0 se o chefe é outro)
float sv_boss_hp_floor_fraction(void); // O mesmo piso como fração da vida máxima (para o traço na barra)
bool sv_boss_immune(void);             // Renê: a vida está no piso dos escudos e bater agora não adianta (o dano se perde)
float sv_boss_hp_floor(void);          // Renê: piso da vida enquanto há escudo (escudos x 25% da vida máxima); 0 sem escudo ou se o chefe é outro

// A única linha de instrução da luta, embaixo da barra do chefe: o que fazer agora. seconds: a contagem da linha (0 = sem contagem)
typedef enum
{
    TIP_NONE,
    TIP_ATTACK,     // Vulnerável: atacar
    TIP_WAIT,       // Recarga: quanto falta para poder ficar vulnerável de novo
    TIP_PLATES,     // Renê: pisar nas cores do quadro
    TIP_TERMINAL,   // IARA: entrar num terminal verde
    TIP_CABLE,      // IARA: seguir o cabo aceso até a tomada
    TIP_FAKE,       // IARA: está no terminal falso
    TIP_BACK,       // IARA: todos desligados, esperando voltarem
    TIP_ANSWER      // IARA: Resposta Confiante, entrar no círculo inteiro
} SvBossTip;
SvBossTip sv_boss_tip(float *seconds);
const char *sv_boss_tip_text(SvBossTip tip, float seconds);   // "" se não há o que dizer
int sv_boss_guide_terminal(Vector2 from);   // O terminal verdadeiro e ligado mais perto de from (-1 se não há ou na recarga)

// IARA, "Desligar a IARA" (passo 8b). Consultas para a barra do chefe e o desenho (valem 0/falso se o chefe em cena não é a IARA).
int sv_boss_phase(void);               // 1 Assistente, 2 Treinamento, 3 Maré
const char *sv_boss_phase_name(void);  // Nome da fase em maiúsculas
int sv_boss_terminal_count(void);
bool sv_boss_terminal_info(int index, Vector2 *pos, float *progress, bool *connected, float *back_in);   // progress de 0 a 1; falso se não existe
bool sv_boss_terminal_fake(int index);        // O terminal é falso (a interface desenha o rosto da IARA e os cabos azuis)
bool sv_boss_terminal_engaged(int index);     // O puzzle dos cabos está aberto neste terminal
int sv_boss_cable_count(int index);           // Cabos (e tomadas) à vista neste terminal
int sv_boss_cables_left(int index);           // Cabos que faltam puxar
bool sv_boss_cable_info(int index, int slot, Vector2 *start, Vector2 *end, bool *blink, float *wobble);   // O cabo slot, da ponta do terminal até a tomada
bool sv_boss_socket_info(int index, int socket, Vector2 *pos, float *hold);   // A tomada: posição e fração do 0,5 s já cumprido
float sv_boss_terminal_spark(int index);      // > 0 por um instante depois de uma tomada errada
float sv_boss_terminal_pulled(int index);     // > 0 por um instante depois de um cabo puxado
float sv_boss_window_damage_left(void);       // IARA: % da vida máxima que ela ainda pode perder nesta janela (0 sem janela)
int sv_boss_terminals_needed(void);    // Quantos precisam estar desconectados ao mesmo tempo para abrir a janela (Hora Extra: 2, 3)
int sv_boss_terminals_down(void);      // Quantos estão desconectados agora
float sv_boss_terminal_flash(int index);   // > 0 por um instante depois que um golpe interrompe o terminal
float sv_boss_tide_level(void);        // 0 (seca) a 1 (só o mínimo seco)
float sv_boss_answer_warn(void);       // Resposta Confiante: segundos que faltam do aviso do pulso (0 = não há)
float sv_boss_answer_flash(void);      // De 1 a 0 logo depois do pulso
bool sv_boss_tide_rects(SvAreaRect *arena, SvAreaRect *dry);   // Falso se a maré não está subindo (fora da fase 3)
bool sv_boss_in_water(Vector2 pos);    // O ponto está na água da maré?
int sv_boss_copy_count(void);          // Cópias da fúria em cena
bool sv_boss_copy_info(int index, Vector2 *pos);
int sv_boss_copy_weapon(void);         // Fase 2: o poder cujo padrão a IARA imita (-1 = padrão de reserva)
int sv_iara_copy_for_weapon(int weapon);   // O padrão de disparo (SvIaraCopy) que cada poder vira; -1 ou inválido = ICOPY_VOLLEY
int sv_iara_best_weapon(void);         // O poder que mais causou dano na partida (somando a dupla); -1 se nenhum causou

#endif // SV_GAME_H
