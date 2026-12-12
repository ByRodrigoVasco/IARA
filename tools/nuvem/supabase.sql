-- IARA: saves e rankings compartilhados entre os notebooks (Supabase).
--
-- Como montar o banco: tools/nuvem/LEIA-ME.md. O arquivo e idempotente (pode rodar de novo).
--
-- Seguranca: as tabelas tem RLS sem nenhuma policy e o anon nao tem privilegio nelas. O jogo so
-- chama as funcoes abaixo (security definer). A senha de apagar saves fica em iara_config, so
-- como hash SHA-256, e NAO esta neste arquivo.
--
-- Ajustes de dificuldade (modo admin): a pagina /admin do site grava em iara_ajustes (uma linha) e o jogo le a cada ~60 s
-- com iara_ler_ajustes. A senha do admin fica em iara_config (chave senha_admin), so como hash SHA-256 e NAO esta neste
-- arquivo (tools/nuvem/LEIA-ME.md). Depois de 5 senhas erradas em 10 minutos, novas tentativas ficam bloqueadas por 10 minutos.
-- O ranking publico (iara_ler_ranking) NAO mostra a dificuldade da partida; so iara_admin_ranking, com a senha.
--
-- A pontuacao de iara_pontos e a mesma de code/src/survival/sv_rules.h (sv_score_total): 2 pontos por segundo vivo,
-- abate = 5 x o nivel do inimigo, ato concluido = numero do ato x 1.000, mais os pontos das cartas do nivel maximo;
-- na hora extra (ato VI em diante) o abate vale o dobro e o segundo vale 5. O servidor refaz a conta dos campos enviados.
--
-- Versao das regras (coluna regras): as partidas da formula antiga ficam guardadas com regras = 1 e nao entram mais nas
-- consultas do jogo (so as regras atuais, iara_regras_atual). A coluna entra na chave primaria, entao o mesmo jogador
-- pode ter um registro de cada versao. Para trocar a formula de novo: suba iara_regras_atual e iara_pontos.

-- ---------------------------------------------------------------------------
-- Tabelas
-- ---------------------------------------------------------------------------

create table if not exists public.iara_saves (
    modo          text        not null,
    nome          text        not null,
    nome_chave    text        not null generated always as (lower(nome)) stored,
    conteudo      text        not null default '',
    versao        integer     not null default 0,
    criado_em     timestamptz not null default now(),
    atualizado_em timestamptz not null default now(),
    em_uso_por    text,
    em_uso_ate    timestamptz,
    constraint iara_saves_pkey primary key (modo, nome_chave),
    constraint iara_saves_modo_check check (modo in ('normal', 'sobrevivencia', 'dupla')),
    constraint iara_saves_nome_check check (nome ~ '^[A-Za-z0-9 _-]{1,20}$'),
    constraint iara_saves_conteudo_check check (length(conteudo) <= 65536)
);

create table if not exists public.iara_ranking (
    tipo          text        not null,
    nome          text        not null,
    nome_chave    text        not null generated always as (lower(nome)) stored,
    segundos      integer     not null,
    abates        integer     not null,
    nivel         integer     not null,
    chefes        integer     not null,
    personagem    integer     not null,
    venceu        boolean     not null,
    pontos        integer     not null,
    registrado_em timestamptz not null default now(),
    abates_extra  integer     not null default 0,
    regras        integer     not null default 1,
    segundos_extra integer    not null default 0,
    bonus         integer     not null default 0,
    abates_nivel       integer[] not null default '{0,0,0,0,0}',
    abates_extra_nivel integer[] not null default '{0,0,0,0,0}',
    constraint iara_ranking_pkey primary key (tipo, nome_chave, regras),
    constraint iara_ranking_tipo_check check (tipo in ('solo', 'dupla'))
);

-- Banco montado antes: ganha as colunas novas. As linhas que ja existem ficam com regras = 1 (formula antiga, arquivadas).
alter table public.iara_ranking add column if not exists abates_extra integer not null default 0;
alter table public.iara_ranking add column if not exists regras integer not null default 1;
alter table public.iara_ranking add column if not exists segundos_extra integer not null default 0;
alter table public.iara_ranking add column if not exists bonus integer not null default 0;
alter table public.iara_ranking add column if not exists abates_nivel integer[] not null default '{0,0,0,0,0}';
alter table public.iara_ranking add column if not exists abates_extra_nivel integer[] not null default '{0,0,0,0,0}';
-- Dificuldade em que a partida foi jogada: facil, normal, dificil, personalizado, misto (mudou no meio) ou local (ajuste de acessibilidade)
alter table public.iara_ranking add column if not exists dificuldade text not null default 'normal';

-- A chave primaria passa a incluir as regras (so se ainda for a antiga, de duas colunas)
do $migracao$
begin
    if exists (select 1 from pg_constraint
               where conname = 'iara_ranking_pkey' and conrelid = 'public.iara_ranking'::regclass
                 and array_length(conkey, 1) = 2) then
        alter table public.iara_ranking drop constraint iara_ranking_pkey;
        alter table public.iara_ranking add constraint iara_ranking_pkey primary key (tipo, nome_chave, regras);
    end if;
end
$migracao$;

-- As funcoes do ranking mudaram de assinatura: as antigas saem para nao haver duas com o mesmo nome
drop function if exists public.iara_pontos(integer, integer, integer, boolean);
drop function if exists public.iara_pontos(integer, integer, integer, boolean, integer);
drop function if exists public.iara_registrar_partida(text, text, integer, integer, integer, integer, integer, boolean);
drop function if exists public.iara_registrar_partida(text, text, integer, integer, integer, integer, integer, boolean, integer);
drop function if exists public.iara_ler_ranking(text, integer);
-- iara_registrar_partida ganhou p_dificuldade (ultimo parametro, com padrao): a de 12 parametros sai
drop function if exists public.iara_registrar_partida(text, text, integer, integer, integer, integer, integer, integer, boolean, integer[], integer[], integer);

create table if not exists public.iara_config (
    chave text not null,
    valor text not null,
    constraint iara_config_pkey primary key (chave)
);

-- Uma linha so (id = 1): a versao sobe a cada mudanca e o jogo usa para saber que a partida mudou no meio
create table if not exists public.iara_ajustes (
    id         integer     not null default 1,
    versao     integer     not null default 0,
    dados      jsonb       not null default '{}',
    atualizado timestamptz not null default now(),
    constraint iara_ajustes_pkey primary key (id),
    constraint iara_ajustes_id_check check (id = 1)
);
insert into public.iara_ajustes (id) values (1) on conflict (id) do nothing;

-- Configuracoes do admin guardadas com nome
create table if not exists public.iara_ajustes_perfis (
    nome       text        not null,
    nome_chave text        not null generated always as (lower(nome)) stored,
    dados      jsonb       not null default '{}',
    atualizado timestamptz not null default now(),
    constraint iara_ajustes_perfis_pkey primary key (nome_chave)
);

-- Senhas erradas do admin (so a hora): protege contra chute
create table if not exists public.iara_admin_tentativas (
    quando timestamptz not null default now()
);

-- Rankings (um por evento). Cada um guarda o seu ranking e os seus saves; o marcado como atual é o que o
-- telão mostra e o único cujos saves o jogo enxerga. Voltar a um ranking antigo traz os saves dele de volta.
create table if not exists public.iara_eventos (
    id         integer     generated by default as identity,
    nome       text        not null,
    nome_chave text        not null generated always as (lower(nome)) stored,
    criado_em  timestamptz not null default now(),
    atual      boolean     not null default false,
    constraint iara_eventos_pkey primary key (id),
    constraint iara_eventos_nome_check check (nome = btrim(nome) and length(nome) between 1 and 40 and nome !~ '[<>]'),
    constraint iara_eventos_nome_unico unique (nome_chave)
);
create unique index if not exists iara_eventos_um_atual on public.iara_eventos (atual) where atual;
-- O que já existia no banco vira o primeiro ranking (o da Tech Night), que começa como o atual
insert into public.iara_eventos (id, nome, atual) values (1, 'Tech Night', true) on conflict (id) do nothing;
select setval(pg_get_serial_sequence('public.iara_eventos', 'id'), (select max(id) from public.iara_eventos));

alter table public.iara_saves add column if not exists evento integer not null default 1 references public.iara_eventos (id);
alter table public.iara_ranking add column if not exists evento integer not null default 1 references public.iara_eventos (id);

-- O mesmo nome pode existir em rankings diferentes: as chaves passam a incluir o ranking
do $migracao_evento$
begin
    if exists (select 1 from pg_constraint
               where conname = 'iara_saves_pkey' and conrelid = 'public.iara_saves'::regclass
                 and array_length(conkey, 1) = 2) then
        alter table public.iara_saves drop constraint iara_saves_pkey;
        alter table public.iara_saves add constraint iara_saves_pkey primary key (evento, modo, nome_chave);
    end if;
    if exists (select 1 from pg_constraint
               where conname = 'iara_ranking_pkey' and conrelid = 'public.iara_ranking'::regclass
                 and array_length(conkey, 1) = 3) then
        alter table public.iara_ranking drop constraint iara_ranking_pkey;
        alter table public.iara_ranking add constraint iara_ranking_pkey primary key (evento, tipo, nome_chave, regras);
    end if;
end
$migracao_evento$;

alter table public.iara_eventos enable row level security;
alter table public.iara_saves   enable row level security;
alter table public.iara_ranking enable row level security;
alter table public.iara_config  enable row level security;
alter table public.iara_ajustes enable row level security;
alter table public.iara_ajustes_perfis enable row level security;
alter table public.iara_admin_tentativas enable row level security;

revoke all on table public.iara_saves, public.iara_ranking, public.iara_config, public.iara_ajustes, public.iara_ajustes_perfis, public.iara_admin_tentativas,
    public.iara_eventos
    from public, anon, authenticated;

-- ---------------------------------------------------------------------------
-- Funcoes
-- ---------------------------------------------------------------------------

-- O ranking atual (o primeiro, se nenhum estiver marcado)
CREATE OR REPLACE FUNCTION public.iara_evento_atual()
 RETURNS integer
 LANGUAGE sql
 STABLE SECURITY DEFINER
 SET search_path TO 'public'
AS $function$ select coalesce((select id from iara_eventos where atual), 1) $function$;

-- Nome do ranking atual, para o site mostrar
CREATE OR REPLACE FUNCTION public.iara_ranking_atual()
 RETURNS jsonb
 LANGUAGE sql
 STABLE SECURITY DEFINER
 SET search_path TO 'public'
AS $function$
    select jsonb_build_object('id', e.id, 'nome', e.nome) from iara_eventos e where e.id = iara_evento_atual()
$function$;

CREATE OR REPLACE FUNCTION public.iara_trava_validade()
 RETURNS interval
 LANGUAGE sql
 IMMUTABLE
AS $function$ select interval '2 minutes' $function$;

CREATE OR REPLACE FUNCTION public.iara_listar_saves(p_modo text, p_maquina text)
 RETURNS TABLE(nome text, atualizado_em timestamp with time zone, tem_progresso boolean, em_uso boolean)
 LANGUAGE sql
 STABLE SECURITY DEFINER
 SET search_path TO 'public'
AS $function$
    select s.nome, s.atualizado_em, s.versao > 0,
           s.em_uso_por is not null and s.em_uso_por <> p_maquina and s.em_uso_ate > now()
    from iara_saves s
    where s.modo = p_modo and s.evento = iara_evento_atual()
    order by s.atualizado_em desc
$function$;

CREATE OR REPLACE FUNCTION public.iara_criar_save(p_modo text, p_nome text)
 RETURNS text
 LANGUAGE plpgsql
 SECURITY DEFINER
 SET search_path TO 'public'
AS $function$
begin
    insert into iara_saves (evento, modo, nome) values (iara_evento_atual(), p_modo, p_nome);
    return 'ok';
exception
    when unique_violation then return 'existe';
    when check_violation then return 'invalido';
end $function$;

CREATE OR REPLACE FUNCTION public.iara_abrir_save(p_modo text, p_nome text, p_maquina text)
 RETURNS TABLE(status text, conteudo text, versao integer)
 LANGUAGE plpgsql
 SECURITY DEFINER
 SET search_path TO 'public'
AS $function$
#variable_conflict use_column
declare
    s iara_saves%rowtype;
begin
    select * into s from iara_saves
    where evento = iara_evento_atual() and modo = p_modo and nome_chave = lower(p_nome)
    for update;

    if not found then
        return query select 'nao_existe'::text, ''::text, 0;
        return;
    end if;

    if s.em_uso_por is not null and s.em_uso_por <> p_maquina and s.em_uso_ate > now() then
        return query select 'em_uso'::text, ''::text, s.versao;
        return;
    end if;

    update iara_saves
    set em_uso_por = p_maquina, em_uso_ate = now() + iara_trava_validade()
    where evento = iara_evento_atual() and modo = p_modo and nome_chave = lower(p_nome);

    return query select 'ok'::text, s.conteudo, s.versao;
end $function$;

CREATE OR REPLACE FUNCTION public.iara_gravar_save(p_modo text, p_nome text, p_maquina text, p_conteudo text, p_versao_base integer)
 RETURNS TABLE(status text, versao integer)
 LANGUAGE plpgsql
 SECURITY DEFINER
 SET search_path TO 'public'
AS $function$
#variable_conflict use_column
declare
    s iara_saves%rowtype;
begin
    select * into s from iara_saves
    where evento = iara_evento_atual() and modo = p_modo and nome_chave = lower(p_nome)
    for update;

    if not found then
        insert into iara_saves (evento, modo, nome, conteudo, versao, em_uso_por, em_uso_ate)
        values (iara_evento_atual(), p_modo, p_nome, p_conteudo, 1, p_maquina, now() + iara_trava_validade());
        return query select 'ok'::text, 1;
        return;
    end if;

    if s.em_uso_por is not null and s.em_uso_por <> p_maquina and s.em_uso_ate > now() then
        return query select 'em_uso'::text, s.versao;
        return;
    end if;

    if s.versao <> p_versao_base then
        return query select 'conflito'::text, s.versao;
        return;
    end if;

    update iara_saves
    set conteudo = p_conteudo, versao = s.versao + 1, atualizado_em = now(),
        em_uso_por = p_maquina, em_uso_ate = now() + iara_trava_validade()
    where evento = iara_evento_atual() and modo = p_modo and nome_chave = lower(p_nome);

    return query select 'ok'::text, s.versao + 1;
end $function$;

CREATE OR REPLACE FUNCTION public.iara_renovar_save(p_modo text, p_nome text, p_maquina text)
 RETURNS text
 LANGUAGE plpgsql
 SECURITY DEFINER
 SET search_path TO 'public'
AS $function$
begin
    update iara_saves
    set em_uso_por = p_maquina, em_uso_ate = now() + iara_trava_validade()
    where evento = iara_evento_atual() and modo = p_modo and nome_chave = lower(p_nome)
      and (em_uso_por is null or em_uso_por = p_maquina or em_uso_ate <= now());
    return case when found then 'ok' else 'perdido' end;
end $function$;

CREATE OR REPLACE FUNCTION public.iara_liberar_save(p_modo text, p_nome text, p_maquina text)
 RETURNS text
 LANGUAGE sql
 SECURITY DEFINER
 SET search_path TO 'public'
AS $function$
    update iara_saves set em_uso_por = null, em_uso_ate = null
    where evento = iara_evento_atual() and modo = p_modo and nome_chave = lower(p_nome) and em_uso_por = p_maquina;
    select 'ok'::text;
$function$;

CREATE OR REPLACE FUNCTION public.iara_apagar_save(p_modo text, p_nome text, p_maquina text, p_senha text)
 RETURNS text
 LANGUAGE plpgsql
 SECURITY DEFINER
 SET search_path TO 'public'
AS $function$
declare
    s iara_saves%rowtype;
    hash text;
begin
    select valor into hash from iara_config where chave = 'senha_apagar';
    if hash is null or hash <> encode(sha256(convert_to(p_senha, 'UTF8')), 'hex') then
        perform pg_sleep(1);   -- Atrasa quem tenta adivinhar a senha
        return 'senha';
    end if;

    select * into s from iara_saves where evento = iara_evento_atual() and modo = p_modo and nome_chave = lower(p_nome) for update;
    if not found then return 'nao_existe'; end if;
    if s.em_uso_por is not null and s.em_uso_por <> p_maquina and s.em_uso_ate > now() then
        return 'em_uso';
    end if;

    delete from iara_saves where evento = iara_evento_atual() and modo = p_modo and nome_chave = lower(p_nome);
    if p_modo in ('sobrevivencia', 'dupla') then
        -- So o registro das regras atuais: o evento arquivado (regras antigas) fica como estava
        delete from iara_ranking
        where evento = iara_evento_atual()
          and tipo = case p_modo when 'dupla' then 'dupla' else 'solo' end
          and nome_chave = lower(p_nome)
          and regras = iara_regras_atual();
    end if;
    return 'ok';
end $function$;

CREATE OR REPLACE FUNCTION public.iara_regras_atual()
 RETURNS integer
 LANGUAGE sql
 IMMUTABLE
AS $function$ select 2 $function$;   -- SV_RANK_RULES em code/src/survival/sv_rules.h

CREATE OR REPLACE FUNCTION public.iara_pontos(p_segundos integer, p_segundos_extra integer, p_abates_nivel integer[], p_abates_extra_nivel integer[], p_chefes integer, p_bonus integer)
 RETURNS integer
 LANGUAGE sql
 IMMUTABLE
AS $function$
    -- Segundos vivos: 2 por segundo, 5 na hora extra. Abate: 5 x nivel (10 x nivel na hora extra), nivel = posicao no vetor (1 a 5).
    -- Atos concluidos: 1.000 + 2.000 + ... + (chefes x 1.000). Mais os pontos das cartas do nivel maximo.
    select ((p_segundos - p_segundos_extra) * 2 + p_segundos_extra * 5
            + (select coalesce(sum(v * 5 * i), 0) from unnest(p_abates_nivel) with ordinality as t(v, i))
            + (select coalesce(sum(v * 10 * i), 0) from unnest(p_abates_extra_nivel) with ordinality as t(v, i))
            + 1000 * (p_chefes * (p_chefes + 1) / 2)
            + p_bonus)::integer
$function$;

CREATE OR REPLACE FUNCTION public.iara_registrar_partida(p_tipo text, p_nome text, p_regras integer, p_segundos integer, p_segundos_extra integer, p_nivel integer, p_chefes integer, p_personagem integer, p_venceu boolean, p_abates_nivel integer[], p_abates_extra_nivel integer[], p_bonus integer, p_dificuldade text DEFAULT 'normal')
 RETURNS integer
 LANGUAGE plpgsql
 SECURITY DEFINER
 SET search_path TO 'public'
AS $function$
declare
    novo_pontos integer;
    novo_abates integer;
    novo_abates_extra integer;
    cartas integer;
    atual iara_ranking%rowtype;
    meus_pontos integer;
    meus_chefes integer;
    meus_segundos integer;
    meu_registro timestamptz;
    dificuldade_certa text;
begin
    -- Dificuldade desconhecida (ou ausente) vale como normal: o rotulo e so informativo, nunca recusa a partida
    dificuldade_certa := case when p_dificuldade in ('facil', 'normal', 'dificil', 'personalizado', 'misto', 'local') then p_dificuldade else 'normal' end;

    -- Recusa (devolve 0) partida de regras que nao sejam as atuais e dados impossiveis.
    if p_regras is distinct from iara_regras_atual()
       or p_tipo not in ('solo', 'dupla')
       or p_nome !~ '^[A-Za-z0-9 _-]{1,20}$'
       or p_segundos is null or p_segundos not between 0 and 14400
       or p_segundos_extra is null or p_segundos_extra not between 0 and p_segundos
       or p_chefes is null or p_chefes not between 0 and 120
       or p_segundos < p_chefes * 110                       -- cada ato dura pelo menos 2:00 de ondas (ato I 2:30); folga para arredondamento
       or p_nivel is null or p_nivel not between 0 and 1000
       or p_personagem is null or p_personagem not between 0 and 255
       or p_venceu is null or p_bonus is null or p_bonus < 0
       or p_abates_nivel is null or array_length(p_abates_nivel, 1) is distinct from 5
       or p_abates_extra_nivel is null or array_length(p_abates_extra_nivel, 1) is distinct from 5
       or exists (select 1 from unnest(p_abates_nivel || p_abates_extra_nivel) v where v is null or v < 0) then
        return 0;
    end if;

    select coalesce(sum(v), 0) into novo_abates from unnest(p_abates_nivel) v;
    select coalesce(sum(v), 0) into novo_abates_extra from unnest(p_abates_extra_nivel) v;

    -- Limites do jogo (code/src/survival/sv_rules.h). Os abates tem folga larga: o ritmo normal e de 2 a 5 por segundo
    -- (a hora extra, mais ondas), entao 60 por segundo ja e impossivel. A hora extra so existe depois do ato V (5 chefes,
    -- no minimo 150 s do ato I + 4 x 120 s dos outros = 630 s de ondas, mais as lutas) e so ela tem segundos e abates proprios.
    if novo_abates > (p_segundos - p_segundos_extra + 1) * 60
       or novo_abates_extra > (p_segundos_extra + 1) * 60
       or ((p_segundos_extra > 0 or novo_abates_extra > 0) and (p_chefes < 5 or p_segundos - p_segundos_extra < 600)) then
        return 0;
    end if;

    -- Pontos das cartas do nivel maximo: 100 x ciclo do ato alcancado, uma carta por nivel ganho (no solo) e nunca mais
    -- de uma a cada 2 segundos. Na dupla o nivel enviado e de um jogador so, entao vale o limite do tempo.
    cartas := case when p_tipo = 'solo' then least(greatest(p_nivel - 1, 0), p_segundos / 2) else p_segundos / 2 end;
    if p_bonus % 100 <> 0 or p_bonus > 100 * (p_chefes / 5 + 1) * cartas then
        return 0;
    end if;

    novo_pontos := iara_pontos(p_segundos, p_segundos_extra, p_abates_nivel, p_abates_extra_nivel, p_chefes, p_bonus);

    select * into atual from iara_ranking
    where evento = iara_evento_atual() and tipo = p_tipo and nome_chave = lower(p_nome) and regras = p_regras
    for update;

    -- Mesmo criterio de sv_score_better: pontos, depois mais atos concluidos, depois menos tempo
    if not found then
        insert into iara_ranking (evento, tipo, nome, regras, segundos, segundos_extra, abates, abates_extra, abates_nivel, abates_extra_nivel,
                                  nivel, chefes, personagem, venceu, pontos, bonus, dificuldade)
        values (iara_evento_atual(), p_tipo, p_nome, p_regras, p_segundos, p_segundos_extra, novo_abates + novo_abates_extra, novo_abates_extra,
                p_abates_nivel, p_abates_extra_nivel, p_nivel, p_chefes, p_personagem, p_venceu, novo_pontos, p_bonus, dificuldade_certa);
    elsif novo_pontos > atual.pontos
          or (novo_pontos = atual.pontos and (p_chefes > atual.chefes
              or (p_chefes = atual.chefes and p_segundos < atual.segundos))) then
        update iara_ranking
        set nome = p_nome, segundos = p_segundos, segundos_extra = p_segundos_extra,
            abates = novo_abates + novo_abates_extra, abates_extra = novo_abates_extra,
            abates_nivel = p_abates_nivel, abates_extra_nivel = p_abates_extra_nivel,
            nivel = p_nivel, chefes = p_chefes, personagem = p_personagem, venceu = p_venceu,
            pontos = novo_pontos, bonus = p_bonus, dificuldade = dificuldade_certa, registrado_em = now()
        where evento = iara_evento_atual() and tipo = p_tipo and nome_chave = lower(p_nome) and regras = p_regras;
    end if;

    select r.pontos, r.chefes, r.segundos, r.registrado_em
    into meus_pontos, meus_chefes, meus_segundos, meu_registro
    from iara_ranking r where r.evento = iara_evento_atual() and r.tipo = p_tipo and r.nome_chave = lower(p_nome) and r.regras = p_regras;

    return 1 + (select count(*) from iara_ranking r
                where r.evento = iara_evento_atual() and r.tipo = p_tipo and r.regras = p_regras
                  and (r.pontos > meus_pontos
                       or (r.pontos = meus_pontos and (r.chefes > meus_chefes
                           or (r.chefes = meus_chefes and (r.segundos < meus_segundos
                               or (r.segundos = meus_segundos and r.registrado_em < meu_registro)))))));
end $function$;

CREATE OR REPLACE FUNCTION public.iara_ler_ranking(p_tipo text, p_limite integer DEFAULT 200)
 RETURNS TABLE(nome text, segundos integer, abates integer, nivel integer, chefes integer, personagem integer, venceu boolean, pontos integer, abates_extra integer, regras integer, segundos_extra integer)
 LANGUAGE sql
 STABLE SECURITY DEFINER
 SET search_path TO 'public'
AS $function$
    -- So as regras atuais: o que ficou da formula antiga nao aparece (evento arquivado)
    select r.nome, r.segundos, r.abates, r.nivel, r.chefes, r.personagem, r.venceu, r.pontos, r.abates_extra, r.regras, r.segundos_extra
    from iara_ranking r
    where r.evento = iara_evento_atual() and r.tipo = p_tipo and r.regras = iara_regras_atual()
    order by r.pontos desc, r.chefes desc, r.segundos asc, r.registrado_em asc
    limit least(greatest(p_limite, 1), 200)
$function$;

-- ---------------------------------------------------------------------------
-- Ajustes de dificuldade e area admin (pagina /admin do site)
-- ---------------------------------------------------------------------------

-- Ate quando as tentativas estao bloqueadas (null = livres): 5 senhas erradas em 10 minutos bloqueiam por 10 minutos
CREATE OR REPLACE FUNCTION public.iara_admin_bloqueio()
 RETURNS timestamp with time zone
 LANGUAGE sql
 SECURITY DEFINER
 SET search_path TO 'public'
AS $function$
    select case when count(*) >= 5 then max(quando) + interval '10 minutes' end
    from iara_admin_tentativas
    where quando > now() - interval '10 minutes'
$function$;

-- Confere a senha do admin: 'ok', 'senha' (errada, registra a tentativa) ou 'bloqueado'
CREATE OR REPLACE FUNCTION public.iara_admin_verificar(p_senha text)
 RETURNS text
 LANGUAGE plpgsql
 SECURITY DEFINER
 SET search_path TO 'public'
AS $function$
declare
    hash text;
begin
    if iara_admin_bloqueio() is not null then return 'bloqueado'; end if;

    select valor into hash from iara_config where chave = 'senha_admin';
    if p_senha is null or hash is null or hash <> encode(sha256(convert_to(p_senha, 'UTF8')), 'hex') then
        insert into iara_admin_tentativas default values;
        delete from iara_admin_tentativas where quando < now() - interval '1 hour';
        perform pg_sleep(1);   -- Atrasa quem tenta adivinhar a senha
        return 'senha';
    end if;
    return 'ok';
end $function$;

CREATE OR REPLACE FUNCTION public.iara_ler_ajustes()
 RETURNS jsonb
 LANGUAGE sql
 STABLE SECURITY DEFINER
 SET search_path TO 'public'
AS $function$
    select coalesce(
        (select jsonb_build_object('versao', a.versao, 'dados', a.dados, 'atualizado', a.atualizado) from iara_ajustes a where a.id = 1),
        jsonb_build_object('versao', 0, 'dados', '{}'::jsonb, 'atualizado', null))
$function$;

CREATE OR REPLACE FUNCTION public.iara_admin_entrar(p_senha text)
 RETURNS jsonb
 LANGUAGE plpgsql
 SECURITY DEFINER
 SET search_path TO 'public'
AS $function$
declare
    resultado text := iara_admin_verificar(p_senha);
begin
    if resultado = 'ok' then
        return jsonb_build_object('ok', true, 'bloqueado_ate', null);
    end if;
    return jsonb_build_object('ok', false, 'erro', resultado, 'bloqueado_ate', iara_admin_bloqueio());
end $function$;

-- Valida e limita cada campo a faixa do contrato (campo desconhecido e descartado; ausente = padrao do jogo)
-- Todos os campos que o admin ajusta, com a faixa de cada um (a mesma tabela de code/src/survival/sv_ajustes.c): os gerais,
-- e um bloco por inimigo (en_), chefe (ch_), poder (hab_), passiva (pas_) e personagem (pe_)
CREATE OR REPLACE FUNCTION public.iara_ajustes_faixas()
 RETURNS TABLE(chave text, minimo numeric, maximo numeric)
 LANGUAGE sql
 IMMUTABLE
AS $function$
    values ('inimigo_vida', 0.25, 3.0), ('inimigo_dano', 0.25, 3.0), ('inimigo_quantidade', 0.25, 3.0),
           ('inimigo_velocidade', 0.5, 2.0), ('jogador_dano', 0.25, 3.0), ('jogador_velocidade', 0.5, 2.0),
           ('jogador_vida', 0.5, 3.0), ('xp', 0.25, 3.0), ('chance_cura', 0.0, 5.0), ('chance_moeda', 0.0, 5.0),
           ('chefe_vida', 0.25, 3.0), ('janela_dano', 0.5, 3.0), ('janela_segundos', 2.0, 15.0), ('janela_recarga', 0.0, 60.0),
           ('max_total', 10, 660), ('max_ato1', 5, 640), ('max_ato2', 5, 640), ('max_ato3', 5, 640), ('max_ato4', 5, 640), ('max_ato5', 5, 640),
           ('duracao_ato1', 30, 600), ('duracao_ato2', 30, 600), ('duracao_ato3', 30, 600), ('duracao_ato4', 30, 600), ('duracao_ato5', 30, 600),
           ('onda_ritmo', 0.25, 3.0), ('onda_chefe', 0.0, 2.0), ('extra_forca', 0.0, 2.0),
           ('evento_caixa', 0, 1), ('evento_parede', 0, 1), ('evento_alucinacoes', 0, 1), ('evento_crachas', 0, 1),
           ('evento_resposta', 0, 1), ('evento_mare', 0, 1), ('evento_tabela', 0, 1),
           ('jogador_regen', 0.0, 5.0), ('jogador_coleta', 0.5, 5.0), ('marmita_cura', 0.25, 4.0), ('moedas_chefe', 0.0, 5.0),
           ('rene_troca', 3, 60), ('iara_terminal', 4, 90), ('iara_mare', 0.0, 3.0),
           ('jogo_ritmo', 0.5, 2), ('jogador_recarga', 0.2, 3), ('jogador_area', 0.25, 4), ('jogador_duracao', 0.25, 4), ('jogador_critico', 0, 100),
           ('critico_dano', 1, 10), ('jogador_armadura', 0, 90), ('armadura_teto', 0, 90), ('cura_teto', 0, 20), ('invulneravel', 0.05, 3),
           ('hab_quantidade', -2, 5), ('ctrlz_todos', 0, 1), ('ctrlz_vida', 10, 100), ('nivel_xp', 0.1, 5), ('nivel_inicial', 1, 30),
           ('nivel_cartas', 1, 3), ('nivel_garantia', 0, 30), ('vagas_poderes', 1, 5), ('vagas_passivas', 0, 5), ('max_poder', 1, 10),
           ('max_passiva', 1, 10), ('xp_chip', 0, 100), ('moedas_vitoria', 0, 5000), ('moedas_carta', 0, 500), ('moedas_total', 0, 10),
           ('marmita_vida', 0, 100), ('marmita_carta', 0, 100), ('eventos_ato', 0, 2), ('evento_fluxo', 0, 1), ('calmaria', 0, 90),
           ('verdade_dano', 0, 30), ('verdade_troca', 1, 10), ('dupla_inimigos', 0.5, 3), ('dupla_inimigo_vida', 0.5, 5),
           ('dupla_chefe_vida', 0.5, 5), ('dupla_xp', 0.1, 3), ('dupla_espera', 5, 120), ('dupla_levantar', 0.5, 15), ('dupla_vida', 5, 100),
           ('chefe_teto', 5, 100), ('chefe_combo', 0, 5), ('furia_recarga', 0.2, 1), ('furia_area', 1, 3), ('furia_velocidade', 1, 3),
           ('rene_segurar', 0.2, 5), ('rene_decisao', 0, 60), ('iara_fase2', 1, 99), ('iara_fase3', 1, 99), ('iara_janela', 5, 100),
           ('iara_janela_dupla', 5, 100), ('iara_falso_cura', 0, 50), ('iara_agua', 0, 20), ('iara_copias', 0, 2), ('iara_mare_queda', 0, 100),
           ('chamado_forte', 0, 100), ('afogado_intervalo', 1, 20), ('afogado_tiro', 30, 400), ('afogado_tiro_dano', 0, 50),
           ('afogado_alcance', 50, 700), ('eco_aviso', 0.2, 5), ('eco_puxao', 0, 400), ('eco_recarga', 0, 60), ('eco_alcance', 50, 700),
           ('auditor_bonus', 0, 300)
    union all
    select 'en_' || quem || '_' || campo, menor, maior
    from unnest(array['chamado', 'notificacao', 'esvaziado', 'dado', 'alucinacao', 'autoresposta', 'cracha', 'afogado', 'auditor', 'eco', 'mini']) quem
    cross join (values ('vida', 0.1, 10.0), ('dano', 0.0, 10.0), ('velocidade', 0.25, 3.0), ('xp', 0.0, 10.0),
                       ('quantidade', 0.0, 5.0), ('maximo', 0, 660), ('ato', 1, 5)) c(campo, menor, maior)
    union all
    select 'ch_' || quem || '_' || campo, menor, maior
    from unnest(array['impressora', 'modelo', 'diego', 'rene', 'iara']) quem
    cross join (values ('vida', 0.1, 10.0), ('dano', 0.0, 5.0), ('velocidade', 0.0, 3.0), ('recarga', 0.25, 5.0), ('furia', 10, 600),
                       ('janela_dano', 0.25, 5.0), ('janela_duracao', 0.25, 5.0), ('janela_recarga', 0.0, 5.0), ('fora', 0.0, 4.0)) c(campo, menor, maior)
    union all
    -- Poderes: quantidade, area, extra e chefe so existem em quem usa
    select 'hab_' || quem || '_' || campo, menor, maior
    from (values ('dano', 0, 10, array['grampeador', 'aviso', 'caneca', 'postits', 'naoperturbe', 'deploy', 'nota', 'modus', 'tabela', 'colega', 'novaconversa', 'prompt', 'vera', 'fibra', 'calor', 'negacao', 'recursao', 'elastico']),
                 ('recarga', 0.2, 5, array['grampeador', 'aviso', 'caneca', 'postits', 'naoperturbe', 'deploy', 'nota', 'modus', 'tabela', 'colega', 'novaconversa', 'prompt', 'vera', 'fibra', 'calor', 'negacao', 'recursao', 'elastico']),
                 ('quantidade', -2, 5, array['grampeador', 'aviso', 'caneca', 'deploy', 'nota', 'modus', 'colega', 'prompt', 'vera', 'calor', 'negacao', 'recursao', 'elastico']),
                 ('extra', -2, 5, array['grampeador', 'recursao']),
                 ('extra', 0, 5, array['aviso', 'colega', 'vera', 'fibra', 'calor', 'negacao']),
                 ('chance', 0, 10, array['grampeador', 'aviso', 'caneca', 'postits', 'naoperturbe', 'deploy', 'nota', 'modus', 'tabela', 'colega', 'novaconversa', 'prompt', 'vera', 'fibra', 'calor', 'negacao', 'recursao', 'elastico']),
                 ('chefe', 0, 600, array['grampeador', 'aviso', 'caneca', 'deploy', 'nota', 'modus', 'fibra', 'calor', 'negacao', 'recursao', 'elastico']),
                 ('area', 0.25, 4, array['aviso', 'caneca', 'postits', 'naoperturbe', 'deploy', 'nota', 'modus', 'tabela', 'colega', 'novaconversa', 'prompt', 'vera', 'fibra', 'calor', 'negacao', 'recursao', 'elastico'])) c(campo, menor, maior, poderes)
    cross join unnest(c.poderes) quem
    union all
    -- Passivas (o tamanho da luz da Lanterna nao se ajusta)
    select 'pas_' || quem || '_' || campo, menor, maior
    from unnest(array['cafe', 'manual', 'colinha', 'ergonomia', 'cracha', 'saude', 'network', 'horaextra', 'regen', 'sorte', 'espinhos', 'foco', 'lanterna']) quem
    cross join (values ('efeito', 0.0, 10.0), ('chance', 0.0, 10.0)) c(campo, menor, maior)
    where not (quem = 'lanterna' and campo = 'efeito')
    union all
    -- Personagens: o proprio valor do atributo
    select 'pe_' || quem || '_' || campo, menor, maior
    from unnest(array['estagiario', 'laura', 'anderson', 'julio', 'nicollas', 'vasco', 'zito', 'jv', 'lucas', 'baudel', 'guilherme', 'danilo']) quem
    cross join (values ('vida', 10, 1000), ('armadura', 0, 90), ('regen', 0, 10), ('velocidade', 0.25, 3), ('dano', 0.1, 10), ('critico', 0, 100),
                       ('recarga', 0.2, 3), ('andando', 0, 200), ('area', 0.25, 4), ('duracao', 0.25, 4), ('coleta', 0.25, 5), ('xp', 0.1, 10),
                       ('moedas', 0.1, 10), ('sorte', 0, 100), ('cura', 0, 50), ('cura_cada', 0, 200), ('colegas', 0, 3), ('anula', 0, 120),
                       ('dispara', 0, 120), ('ctrlz', 0, 1), ('poder', 0, 17)) c(campo, menor, maior)
$function$;

-- Deixa so os campos conhecidos, cada um dentro da faixa, e o rotulo da dificuldade. Devolve null se os dados nao servem
CREATE OR REPLACE FUNCTION public.iara_ajustes_normalizar(p_dados jsonb)
 RETURNS jsonb
 LANGUAGE plpgsql
 IMMUTABLE
 SET search_path TO 'public'
AS $function$
declare
    normalizado jsonb;
    rotulo text;
begin
    if p_dados is null or jsonb_typeof(p_dados) <> 'object' then return null; end if;
    -- Um campo conhecido que nao e numero recusa tudo
    if exists (select 1 from jsonb_each(p_dados) d join iara_ajustes_faixas() f on f.chave = d.key where jsonb_typeof(d.value) <> 'number') then
        return null;
    end if;

    select coalesce(jsonb_object_agg(f.chave, to_jsonb(round(least(greatest((d.value #>> '{}')::numeric, f.minimo), f.maximo), 3))), '{}'::jsonb)
    into normalizado
    from jsonb_each(p_dados) d
    join iara_ajustes_faixas() f on f.chave = d.key
    where jsonb_typeof(d.value) = 'number';

    rotulo := p_dados ->> 'preset';
    if rotulo is null or rotulo not in ('facil', 'normal', 'dificil', 'personalizado') then
        rotulo := case when normalizado = '{}'::jsonb then 'normal' else 'personalizado' end;
    end if;
    return normalizado || jsonb_build_object('preset', rotulo);
end $function$;

CREATE OR REPLACE FUNCTION public.iara_salvar_ajustes(p_senha text, p_dados jsonb)
 RETURNS jsonb
 LANGUAGE plpgsql
 SECURITY DEFINER
 SET search_path TO 'public'
AS $function$
declare
    resultado text := iara_admin_verificar(p_senha);
    normalizado jsonb;
    novo iara_ajustes%rowtype;
begin
    if resultado <> 'ok' then
        return jsonb_build_object('ok', false, 'erro', resultado, 'bloqueado_ate', iara_admin_bloqueio());
    end if;
    normalizado := iara_ajustes_normalizar(p_dados);
    if normalizado is null then return jsonb_build_object('ok', false, 'erro', 'dados'); end if;

    insert into iara_ajustes (id, versao, dados, atualizado) values (1, 1, normalizado, now())
    on conflict (id) do update set versao = iara_ajustes.versao + 1, dados = excluded.dados, atualizado = now()
    returning * into novo;

    return jsonb_build_object('ok', true, 'versao', novo.versao, 'dados', novo.dados, 'atualizado', novo.atualizado);
end $function$;

-- Configuracoes do admin guardadas com nome ("Evento", "Banca"...). p_acao: listar, salvar ou apagar; devolve sempre a lista
CREATE OR REPLACE FUNCTION public.iara_admin_perfis(p_senha text, p_acao text default 'listar', p_nome text default null, p_dados jsonb default null)
 RETURNS jsonb
 LANGUAGE plpgsql
 SECURITY DEFINER
 SET search_path TO 'public'
AS $function$
declare
    resultado text := iara_admin_verificar(p_senha);
    normalizado jsonb;
    limpo text := btrim(coalesce(p_nome, ''));
begin
    if resultado <> 'ok' then
        return jsonb_build_object('ok', false, 'erro', resultado, 'bloqueado_ate', iara_admin_bloqueio());
    end if;
    if p_acao = 'salvar' then
        normalizado := iara_ajustes_normalizar(p_dados);
        if normalizado is null then return jsonb_build_object('ok', false, 'erro', 'dados'); end if;
        if length(limpo) not between 1 and 30 then return jsonb_build_object('ok', false, 'erro', 'nome'); end if;
        if (select count(*) from iara_ajustes_perfis where nome_chave <> lower(limpo)) >= 30 then
            return jsonb_build_object('ok', false, 'erro', 'cheio');
        end if;
        insert into iara_ajustes_perfis (nome, dados) values (limpo, normalizado)
        on conflict (nome_chave) do update set nome = excluded.nome, dados = excluded.dados, atualizado = now();
    elsif p_acao = 'apagar' then
        delete from iara_ajustes_perfis where nome_chave = lower(limpo);
    elsif p_acao is distinct from 'listar' then
        return jsonb_build_object('ok', false, 'erro', 'dados');
    end if;
    return jsonb_build_object('ok', true, 'perfis', coalesce(
        (select jsonb_agg(jsonb_build_object('nome', nome, 'dados', dados, 'atualizado', atualizado) order by nome_chave) from iara_ajustes_perfis), '[]'::jsonb));
end $function$;

-- O ranking com a dificuldade de cada partida: so o admin ve (iara_ler_ranking, o publico, nao devolve)
CREATE OR REPLACE FUNCTION public.iara_admin_ranking(p_senha text, p_tipo text, p_limite integer DEFAULT 200)
 RETURNS jsonb
 LANGUAGE plpgsql
 SECURITY DEFINER
 SET search_path TO 'public'
AS $function$
declare
    resultado text := iara_admin_verificar(p_senha);
    linhas jsonb;
begin
    if resultado <> 'ok' then
        return jsonb_build_object('ok', false, 'erro', resultado, 'bloqueado_ate', iara_admin_bloqueio());
    end if;
    if p_tipo is null or p_tipo not in ('solo', 'dupla') then
        return jsonb_build_object('ok', false, 'erro', 'dados');
    end if;

    select coalesce(jsonb_agg(jsonb_build_object(
               'nome', t.nome, 'segundos', t.segundos, 'abates', t.abates, 'nivel', t.nivel, 'chefes', t.chefes,
               'personagem', t.personagem, 'venceu', t.venceu, 'pontos', t.pontos, 'abates_extra', t.abates_extra,
               'regras', t.regras, 'segundos_extra', t.segundos_extra, 'dificuldade', t.dificuldade)
               order by t.pontos desc, t.chefes desc, t.segundos asc, t.registrado_em asc), '[]'::jsonb)
    into linhas
    from (select r.* from iara_ranking r
          where r.evento = iara_evento_atual() and r.tipo = p_tipo and r.regras = iara_regras_atual()
          order by r.pontos desc, r.chefes desc, r.segundos asc, r.registrado_em asc
          limit least(greatest(coalesce(p_limite, 200), 1), 200)) t;

    return jsonb_build_object('ok', true, 'linhas', linhas);
end $function$;

-- Rankings do admin. p_acao: listar, criar (e já usar, se p_usar), usar ou renomear; devolve sempre a lista.
-- Nada é apagado: um ranking antigo continua com o ranking e os saves dele, e volta a valer se for escolhido de novo.
CREATE OR REPLACE FUNCTION public.iara_admin_rankings(p_senha text, p_acao text default 'listar', p_nome text default null,
                                                      p_id integer default null, p_usar boolean default true)
 RETURNS jsonb
 LANGUAGE plpgsql
 SECURITY DEFINER
 SET search_path TO 'public'
AS $function$
declare
    resultado text := iara_admin_verificar(p_senha);
    limpo text := btrim(coalesce(p_nome, ''));
    novo integer;
begin
    if resultado <> 'ok' then
        return jsonb_build_object('ok', false, 'erro', resultado, 'bloqueado_ate', iara_admin_bloqueio());
    end if;

    if p_acao in ('criar', 'renomear') and (length(limpo) not between 1 and 40 or limpo ~ '[<>]') then
        return jsonb_build_object('ok', false, 'erro', 'nome');
    end if;
    if p_acao in ('criar', 'renomear')
       and exists (select 1 from iara_eventos where nome_chave = lower(limpo) and id is distinct from case when p_acao = 'renomear' then p_id end) then
        return jsonb_build_object('ok', false, 'erro', 'existe');
    end if;
    if p_acao in ('usar', 'renomear') and not exists (select 1 from iara_eventos where id = p_id) then
        return jsonb_build_object('ok', false, 'erro', 'dados');
    end if;

    if p_acao = 'criar' then
        insert into iara_eventos (nome) values (limpo) returning id into novo;
        if coalesce(p_usar, true) then
            update iara_eventos set atual = false where atual;
            update iara_eventos set atual = true where id = novo;
        end if;
    elsif p_acao = 'usar' then
        update iara_eventos set atual = false where atual and id <> p_id;
        update iara_eventos set atual = true where id = p_id;
    elsif p_acao = 'renomear' then
        update iara_eventos set nome = limpo where id = p_id;
    elsif p_acao is distinct from 'listar' then
        return jsonb_build_object('ok', false, 'erro', 'dados');
    end if;

    return jsonb_build_object('ok', true, 'rankings', coalesce((
        select jsonb_agg(jsonb_build_object(
                   'id', e.id, 'nome', e.nome, 'criado_em', e.criado_em, 'atual', e.id = iara_evento_atual(),
                   'solo', (select count(*) from iara_ranking r where r.evento = e.id and r.tipo = 'solo' and r.regras = iara_regras_atual()),
                   'duplas', (select count(*) from iara_ranking r where r.evento = e.id and r.tipo = 'dupla' and r.regras = iara_regras_atual()),
                   'saves', (select count(*) from iara_saves s where s.evento = e.id))
               order by e.criado_em desc, e.id desc)
        from iara_eventos e), '[]'::jsonb));
end $function$;

-- ---------------------------------------------------------------------------
-- Permissoes: o jogo (anon) so executa as funcoes publicas; as auxiliares, ninguem
-- ---------------------------------------------------------------------------

revoke all on function public.iara_evento_atual() from public, anon, authenticated, service_role;
revoke all on function public.iara_ranking_atual() from public, anon, authenticated, service_role;
grant execute on function public.iara_ranking_atual() to anon;
revoke all on function public.iara_trava_validade() from public, anon, authenticated, service_role;
revoke all on function public.iara_listar_saves(text, text) from public, anon, authenticated, service_role;
grant execute on function public.iara_listar_saves(text, text) to anon;
revoke all on function public.iara_criar_save(text, text) from public, anon, authenticated, service_role;
grant execute on function public.iara_criar_save(text, text) to anon;
revoke all on function public.iara_abrir_save(text, text, text) from public, anon, authenticated, service_role;
grant execute on function public.iara_abrir_save(text, text, text) to anon;
revoke all on function public.iara_gravar_save(text, text, text, text, integer) from public, anon, authenticated, service_role;
grant execute on function public.iara_gravar_save(text, text, text, text, integer) to anon;
revoke all on function public.iara_renovar_save(text, text, text) from public, anon, authenticated, service_role;
grant execute on function public.iara_renovar_save(text, text, text) to anon;
revoke all on function public.iara_liberar_save(text, text, text) from public, anon, authenticated, service_role;
grant execute on function public.iara_liberar_save(text, text, text) to anon;
revoke all on function public.iara_apagar_save(text, text, text, text) from public, anon, authenticated, service_role;
grant execute on function public.iara_apagar_save(text, text, text, text) to anon;
revoke all on function public.iara_regras_atual() from public, anon, authenticated, service_role;
revoke all on function public.iara_pontos(integer, integer, integer[], integer[], integer, integer) from public, anon, authenticated, service_role;
revoke all on function public.iara_registrar_partida(text, text, integer, integer, integer, integer, integer, integer, boolean, integer[], integer[], integer, text) from public, anon, authenticated, service_role;
grant execute on function public.iara_registrar_partida(text, text, integer, integer, integer, integer, integer, integer, boolean, integer[], integer[], integer, text) to anon;
revoke all on function public.iara_ler_ranking(text, integer) from public, anon, authenticated, service_role;
grant execute on function public.iara_ler_ranking(text, integer) to anon;

revoke all on function public.iara_admin_bloqueio() from public, anon, authenticated, service_role;
revoke all on function public.iara_admin_verificar(text) from public, anon, authenticated, service_role;
revoke all on function public.iara_ler_ajustes() from public, anon, authenticated, service_role;
grant execute on function public.iara_ler_ajustes() to anon;
revoke all on function public.iara_admin_entrar(text) from public, anon, authenticated, service_role;
grant execute on function public.iara_admin_entrar(text) to anon;
revoke all on function public.iara_salvar_ajustes(text, jsonb) from public, anon, authenticated, service_role;
grant execute on function public.iara_salvar_ajustes(text, jsonb) to anon;
revoke all on function public.iara_ajustes_faixas() from public, anon, authenticated, service_role;
revoke all on function public.iara_ajustes_normalizar(jsonb) from public, anon, authenticated, service_role;
revoke all on function public.iara_admin_perfis(text, text, text, jsonb) from public, anon, authenticated, service_role;
grant execute on function public.iara_admin_perfis(text, text, text, jsonb) to anon;
revoke all on function public.iara_admin_ranking(text, text, integer) from public, anon, authenticated, service_role;
grant execute on function public.iara_admin_ranking(text, text, integer) to anon;
revoke all on function public.iara_admin_rankings(text, text, text, integer, boolean) from public, anon, authenticated, service_role;
grant execute on function public.iara_admin_rankings(text, text, text, integer, boolean) to anon;

-- Linha nova sem ranking dito vai para o atual (as funcoes ja dizem; isto cobre insercoes feitas a mao)
alter table public.iara_saves alter column evento set default public.iara_evento_atual();
alter table public.iara_ranking alter column evento set default public.iara_evento_atual();

-- Faz a API enxergar as funcoes novas na hora
notify pgrst, 'reload schema';
