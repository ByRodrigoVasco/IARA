#ifndef SV_AJUSTES_H
#define SV_AJUSTES_H

#include <stdbool.h>
#include <stdio.h>

/*
 * Ajustes de dificuldade do Sobrevivência (modo admin). Sem Raylib e sem rede: a leitura do servidor fica em
 * sv_ajustes_cloud.c e os testes usam só este arquivo.
 *
 * Os valores vêm do site (tools/nuvem/supabase.sql, iara_ler_ajustes) e mudam ao vivo, mas sem ninguém sentir:
 *   - nada na interface indica um ajuste (sem aviso, som, texto ou ícone);
 *   - o valor em vigor de cada ajuste caminha até o alvo em SV_AJUSTE_SMOOTH_SECONDS, em linha reta, nunca em degrau;
 *   - vida de inimigo e de chefe já vivos não muda (só os que nascem depois); a janela de vulnerabilidade nova só vale
 *     na próxima janela, nunca corta a que está aberta;
 *   - sem nuvem, sem internet ou com o servidor sem a função: tudo no padrão, idêntico ao jogo sem ajustes.
 *
 * Ajuste local (menu de cheats, F2): os mesmos campos, guardados no iara.ini. Com "Usar os valores desta página" ligado
 * o jogo ignora o site e usa só os locais. Isso é ajuste de acessibilidade: NÃO marca a partida como cheat
 * (sv_run.cheated), e o ranking recebe o rótulo "local".
 */

typedef enum
{
    AJ_INIMIGO_VIDA,
    AJ_INIMIGO_DANO,
    AJ_INIMIGO_QUANTIDADE,
    AJ_INIMIGO_VELOCIDADE,
    AJ_JOGADOR_DANO,
    AJ_JOGADOR_VELOCIDADE,
    AJ_JOGADOR_VIDA,
    AJ_XP,
    AJ_CHANCE_CURA,
    AJ_CHANCE_MOEDA,
    AJ_CHEFE_VIDA,
    AJ_JANELA_DANO,
    AJ_JANELA_SEGUNDOS,
    AJ_JANELA_RECARGA,
    AJ_GERAIS,                      // Até aqui: os campos gerais, os únicos da página AJUSTES do menu local

    // Ondas (só pelo site, como tudo daqui para baixo)
    AJ_MAX_TOTAL = AJ_GERAIS,       // Teto absoluto de inimigos vivos, contando eventos, especiais e Minis
    AJ_MAX_ATO1,                    // Teto do ato I, e dos outros atos a seguir. Na Hora Extra o ato VI (posição I) usa o do ato II
    AJ_MAX_ATO2, AJ_MAX_ATO3, AJ_MAX_ATO4, AJ_MAX_ATO5,
    AJ_DURACAO_ATO1,                // Segundos de ondas até o chefe (a Hora Extra segue a mesma regra do teto)
    AJ_DURACAO_ATO2, AJ_DURACAO_ATO3, AJ_DURACAO_ATO4, AJ_DURACAO_ATO5,
    AJ_ONDA_RITMO,                  // Nascimentos por segundo
    AJ_ONDA_CHEFE,                  // Fração dos nascimentos que continua na luta com o chefe
    AJ_EXTRA_FORCA,                 // Quanto as ondas somam a cada ciclo da Hora Extra
    AJ_EVENTO_PRIMEIRO,             // Liga (1) ou desliga (0) cada evento, na ordem de SvEventId
    AJ_EVENTO_ULTIMO = AJ_EVENTO_PRIMEIRO + 6,

    // Jogador e recompensas
    AJ_JOGADOR_REGEN,               // Vida por segundo somada à do personagem (o teto de cura contínua continua valendo)
    AJ_JOGADOR_COLETA,
    AJ_MARMITA_CURA,
    AJ_MOEDAS_CHEFE,

    // Só do Renê e da IARA
    AJ_RENE_TROCA,                  // Segundos entre uma troca de lugar das casas e outra, na Prova Final
    AJ_IARA_TERMINAL,               // Segundos até um terminal desconectado voltar (na fúria, metade)
    AJ_IARA_MARE,                   // Velocidade da maré

    // Regras da partida, da dupla, da fúria e de cada inimigo especial (o rótulo de cada um está na tabela de sv_ajustes.c)
    AJ_JOGO_RITMO,
    AJ_JOGADOR_RECARGA,
    AJ_JOGADOR_AREA,
    AJ_JOGADOR_DURACAO,
    AJ_JOGADOR_CRITICO,
    AJ_CRITICO_DANO,
    AJ_JOGADOR_ARMADURA,
    AJ_ARMADURA_TETO,
    AJ_CURA_TETO,
    AJ_INVULNERAVEL,
    AJ_HAB_QUANTIDADE,
    AJ_CTRLZ_TODOS,
    AJ_CTRLZ_VIDA,
    AJ_NIVEL_XP,
    AJ_NIVEL_INICIAL,
    AJ_NIVEL_CARTAS,
    AJ_NIVEL_GARANTIA,
    AJ_VAGAS_PODERES,
    AJ_VAGAS_PASSIVAS,
    AJ_MAX_PODER,
    AJ_MAX_PASSIVA,
    AJ_XP_CHIP,
    AJ_MOEDAS_VITORIA,
    AJ_MOEDAS_CARTA,
    AJ_MOEDAS_TOTAL,
    AJ_MARMITA_VIDA,
    AJ_MARMITA_CARTA,
    AJ_EVENTOS_ATO,
    AJ_EVENTO_FLUXO,
    AJ_CALMARIA,
    AJ_VERDADE_DANO,
    AJ_VERDADE_TROCA,
    AJ_DUPLA_INIMIGOS,
    AJ_DUPLA_INIMIGO_VIDA,
    AJ_DUPLA_CHEFE_VIDA,
    AJ_DUPLA_XP,
    AJ_DUPLA_ESPERA,
    AJ_DUPLA_LEVANTAR,
    AJ_DUPLA_VIDA,
    AJ_CHEFE_TETO,
    AJ_CHEFE_COMBO,
    AJ_FURIA_RECARGA,
    AJ_FURIA_AREA,
    AJ_FURIA_VELOCIDADE,
    AJ_RENE_SEGURAR,
    AJ_RENE_DECISAO,
    AJ_IARA_FASE2,
    AJ_IARA_FASE3,
    AJ_IARA_JANELA,
    AJ_IARA_JANELA_DUPLA,
    AJ_IARA_FALSO_CURA,
    AJ_IARA_AGUA,
    AJ_IARA_COPIAS,
    AJ_IARA_MARE_QUEDA,
    AJ_CHAMADO_FORTE,
    AJ_AFOGADO_INTERVALO,
    AJ_AFOGADO_TIRO,
    AJ_AFOGADO_TIRO_DANO,
    AJ_AFOGADO_ALCANCE,
    AJ_ECO_AVISO,
    AJ_ECO_PUXAO,
    AJ_ECO_RECARGA,
    AJ_ECO_ALCANCE,
    AJ_AUDITOR_BONUS,

    AJ_INIMIGO_PRIMEIRO,            // Um bloco de AJ_EN_CAMPOS por inimigo, na ordem de EN_* (sv_ajuste_inimigo)
    AJ_CHEFE_PRIMEIRO = AJ_INIMIGO_PRIMEIRO + 11 * 7,   // Um bloco de AJ_CH_CAMPOS por chefe, na ordem de SvBossId (sv_ajuste_chefe)
    AJ_HABILIDADE_PRIMEIRO = AJ_CHEFE_PRIMEIRO + 5 * 9,       // Um bloco de AJ_HB_CAMPOS por poder, na ordem de W_* (sv_ajuste_habilidade)
    AJ_PASSIVA_PRIMEIRO = AJ_HABILIDADE_PRIMEIRO + 18 * 7,    // Um bloco de AJ_PS_CAMPOS por passiva, na ordem de P_* (sv_ajuste_passiva)
    AJ_PERSONAGEM_PRIMEIRO = AJ_PASSIVA_PRIMEIRO + 13 * 2,    // Um bloco de AJ_PE_CAMPOS por personagem, na ordem de CH_* (sv_ajuste_personagem)
    AJ_COUNT = AJ_PERSONAGEM_PRIMEIRO + 12 * 21
} SvAjusteId;

#define SV_AJUSTE_INIMIGOS 11   // EN_COUNT (este arquivo não inclui o jogo)
#define SV_AJUSTE_CHEFES 5      // BOSS_COUNT
#define SV_AJUSTE_HABILIDADES 18   // W_COUNT
#define SV_AJUSTE_PASSIVAS 13      // P_COUNT
#define SV_AJUSTE_PERSONAGENS 12   // CH_COUNT

// Campos de cada inimigo: multiplicam o geral (inimigo_*) e o número do próprio inimigo
typedef enum { AJ_EN_VIDA, AJ_EN_DANO, AJ_EN_VELOCIDADE, AJ_EN_XP, AJ_EN_QUANTIDADE, AJ_EN_MAXIMO, AJ_EN_ATO, AJ_EN_CAMPOS } SvAjusteInimigo;

// Campos de cada chefe. AJ_CH_FURIA é em segundos; os outros multiplicam
typedef enum { AJ_CH_VIDA, AJ_CH_DANO, AJ_CH_VELOCIDADE, AJ_CH_RECARGA, AJ_CH_FURIA, AJ_CH_JANELA_DANO, AJ_CH_JANELA_DURACAO, AJ_CH_JANELA_RECARGA, AJ_CH_FORA, AJ_CH_CAMPOS } SvAjusteChefe;

// Campos de cada poder. Quantidade soma; o Extra soma (perfuração do Grampeador, profundidade da Recursão) ou multiplica;
// Chefe é a distância, em px, em que o poder mira primeiro no chefe (0 = nunca); os outros multiplicam todos os níveis. Um campo que o poder não usa fica preso no padrão (sv_ajuste_existe)
typedef enum { AJ_HB_DANO, AJ_HB_RECARGA, AJ_HB_QUANTIDADE, AJ_HB_AREA, AJ_HB_EXTRA, AJ_HB_CHANCE, AJ_HB_CHEFE, AJ_HB_CAMPOS } SvAjusteHabilidade;

// Campos de cada passiva: quanto vale cada nível e a chance de a carta nova aparecer
typedef enum { AJ_PS_EFEITO, AJ_PS_CHANCE, AJ_PS_CAMPOS } SvAjustePassiva;

// Campos de cada personagem: o próprio valor do atributo (o padrão é o da ficha em sv_rules.c)
typedef enum
{
    AJ_PE_VIDA, AJ_PE_ARMADURA, AJ_PE_REGEN, AJ_PE_VELOCIDADE, AJ_PE_DANO, AJ_PE_CRITICO, AJ_PE_RECARGA, AJ_PE_ANDANDO,
    AJ_PE_AREA, AJ_PE_DURACAO, AJ_PE_COLETA, AJ_PE_XP, AJ_PE_MOEDAS, AJ_PE_SORTE, AJ_PE_CURA, AJ_PE_CURA_CADA,
    AJ_PE_COLEGAS, AJ_PE_ANULA, AJ_PE_DISPARA, AJ_PE_CTRLZ, AJ_PE_PODER, AJ_PE_CAMPOS
} SvAjustePersonagem;

#define SV_AJUSTE_SMOOTH_SECONDS 20.0f   // O valor em vigor leva isto para chegar ao novo alvo
#define SV_AJUSTE_PRESET_BYTES 16

/** @brief Chave do campo no JSON do servidor (inimigo_vida, janela_segundos, ...). */
const char *sv_ajuste_key(SvAjusteId id);

/** @brief Nome curto para o menu de cheats. */
const char *sv_ajuste_label(SvAjusteId id);

/** @brief Padrão do campo (1,0; janela 5 s e recarga 20 s). Com todos no padrão o jogo é o de sempre. */
float sv_ajuste_default(SvAjusteId id);
float sv_ajuste_min(SvAjusteId id);
float sv_ajuste_max(SvAjusteId id);

/** @brief Passo do menu local (0,05 para multiplicadores, 1 s para a janela). */
float sv_ajuste_step(SvAjusteId id);

/** @brief Limita o valor à faixa do campo (NaN vira o padrão). */
float sv_ajuste_clamp(SvAjusteId id, float value);

/** @brief Id do campo de um inimigo (type = EN_*) ou de um chefe (boss = SvBossId). AJ_COUNT se não existe. */
SvAjusteId sv_ajuste_id_inimigo(int type, SvAjusteInimigo campo);
SvAjusteId sv_ajuste_id_chefe(int boss, SvAjusteChefe campo);
SvAjusteId sv_ajuste_id_habilidade(int weapon, SvAjusteHabilidade campo);
SvAjusteId sv_ajuste_id_passiva(int passive, SvAjustePassiva campo);
SvAjusteId sv_ajuste_id_personagem(int character, SvAjustePersonagem campo);

/** @brief O campo tem efeito? Falso para o atributo que o poder não tem (ele fica sempre no padrão). */
bool sv_ajuste_existe(SvAjusteId id);

// -----------------------------------------------------------------------------
// Leitura do servidor
// -----------------------------------------------------------------------------

typedef struct
{
    float value[AJ_COUNT];
    char preset[SV_AJUSTE_PRESET_BYTES];   // facil, normal, dificil ou personalizado
    int version;
} SvAjustesData;

/** @brief Todos os campos no padrão, versão 0, preset "normal". */
void sv_ajustes_data_default(SvAjustesData *out);

/**
 * @brief Lê {"versao": n, "dados": {...}} (a resposta de iara_ler_ajustes). Campo ausente = padrão, campo desconhecido é
 * ignorado e cada valor é limitado à faixa. Devolve false (e deixa out no padrão) se o texto não for esse JSON.
 */
bool sv_ajustes_parse(const char *json, SvAjustesData *out);

/** @brief Chegou uma leitura do servidor: ela vira o alvo (se o site não estiver sendo ignorado). */
void sv_ajustes_set_site(const SvAjustesData *data);

// -----------------------------------------------------------------------------
// Valores em vigor
// -----------------------------------------------------------------------------

/** @brief O valor em vigor agora (é o que o jogo usa). */
float sv_ajuste(SvAjusteId id);

/** @brief O valor em vigor de um campo do inimigo ou do chefe. */
float sv_ajuste_inimigo(int type, SvAjusteInimigo campo);
float sv_ajuste_chefe(int boss, SvAjusteChefe campo);
float sv_ajuste_habilidade(int weapon, SvAjusteHabilidade campo);
float sv_ajuste_passiva(int passive, SvAjustePassiva campo);
float sv_ajuste_personagem(int character, SvAjustePersonagem campo);

/** @brief Campo de número inteiro (vagas, cartas, quantidade): o alvo arredondado, sem caminhar. */
int sv_ajuste_inteiro(SvAjusteId id);

/** @brief Resumo dos valores em vigor que entram nos atributos do personagem: muda quando algum deles muda. */
unsigned sv_ajustes_assinatura(int character);

/** @brief O evento (SvEventId) está ligado? */
bool sv_ajuste_evento_ligado(int event);

/** @brief O alvo para onde o valor em vigor caminha. */
float sv_ajuste_target(SvAjusteId id);

/** @brief Passa dt segundos de tempo real: o valor em vigor anda em linha reta até o alvo. */
void sv_ajustes_tick(float dt);

/** @brief Os valores em vigor vão direto para o alvo (ao ler o iara.ini na abertura do jogo, sem os 20 s de caminhada). */
void sv_ajustes_snap(void);

/** @brief Tudo no padrão, sem site e sem ajuste local (os testes e o início do programa). */
void sv_ajustes_reset(void);

/** @brief Todos os valores em vigor estão no padrão? */
bool sv_ajustes_all_default(void);

// -----------------------------------------------------------------------------
// Ajuste local (menu de cheats) e persistência
// -----------------------------------------------------------------------------

bool sv_ajustes_ignore_site(void);
void sv_ajustes_set_ignore_site(bool ignore);

float sv_ajuste_local(SvAjusteId id);
void sv_ajuste_set_local(SvAjusteId id, float value);

/** @brief Preenche os valores locais com um preset: "facil", "normal" ou "dificil". Devolve false se o nome não existe. */
bool sv_ajustes_local_preset(const char *preset);

/** @brief Preenche out com os números do preset do contrato (o mesmo que o site aplica). */
bool sv_ajustes_preset_values(const char *preset, float out[AJ_COUNT]);

/** @brief Grava as linhas ajuste_local=..., ajuste_<campo>=... no iara.ini. */
void sv_ajustes_local_write(FILE *file);

/** @brief Lê uma linha do iara.ini; true se era de ajuste local. */
bool sv_ajustes_local_read_line(const char *line);

// -----------------------------------------------------------------------------
// Rótulo da dificuldade da partida (ranking, só o admin vê)
// -----------------------------------------------------------------------------

/** @brief Começa a contar a partida: guarda o preset que vale agora. */
void sv_ajustes_run_begin(void);

/** @brief "local" se o ajuste local foi usado na partida; "misto" se a versão do site mudou no meio; senão o preset. */
const char *sv_ajustes_run_label(void);

#endif // SV_AJUSTES_H
