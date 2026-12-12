-- IARA: saves e rankings compartilhados entre os notebooks (Supabase).
--
-- Como montar o banco: tools/nuvem/LEIA-ME.md. O arquivo e idempotente (pode rodar de novo).
--
-- Seguranca: as tabelas tem RLS sem nenhuma policy e o anon nao tem privilegio nelas. O jogo so
-- chama as funcoes abaixo (security definer). A senha de apagar saves fica em iara_config, so
-- como hash SHA-256, e NAO esta neste arquivo.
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

create table if not exists public.iara_config (
    chave text not null,
    valor text not null,
    constraint iara_config_pkey primary key (chave)
);

alter table public.iara_saves   enable row level security;
alter table public.iara_ranking enable row level security;
alter table public.iara_config  enable row level security;

revoke all on table public.iara_saves, public.iara_ranking, public.iara_config
    from public, anon, authenticated;

-- ---------------------------------------------------------------------------
-- Funcoes
-- ---------------------------------------------------------------------------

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
    where s.modo = p_modo
    order by s.atualizado_em desc
$function$;

CREATE OR REPLACE FUNCTION public.iara_criar_save(p_modo text, p_nome text)
 RETURNS text
 LANGUAGE plpgsql
 SECURITY DEFINER
 SET search_path TO 'public'
AS $function$
begin
    insert into iara_saves (modo, nome) values (p_modo, p_nome);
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
    where modo = p_modo and nome_chave = lower(p_nome)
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
    where modo = p_modo and nome_chave = lower(p_nome);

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
    where modo = p_modo and nome_chave = lower(p_nome)
    for update;

    if not found then
        insert into iara_saves (modo, nome, conteudo, versao, em_uso_por, em_uso_ate)
        values (p_modo, p_nome, p_conteudo, 1, p_maquina, now() + iara_trava_validade());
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
    where modo = p_modo and nome_chave = lower(p_nome);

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
    where modo = p_modo and nome_chave = lower(p_nome)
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
    where modo = p_modo and nome_chave = lower(p_nome) and em_uso_por = p_maquina;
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

    select * into s from iara_saves where modo = p_modo and nome_chave = lower(p_nome) for update;
    if not found then return 'nao_existe'; end if;
    if s.em_uso_por is not null and s.em_uso_por <> p_maquina and s.em_uso_ate > now() then
        return 'em_uso';
    end if;

    delete from iara_saves where modo = p_modo and nome_chave = lower(p_nome);
    if p_modo in ('sobrevivencia', 'dupla') then
        -- So o registro das regras atuais: o evento arquivado (regras antigas) fica como estava
        delete from iara_ranking
        where tipo = case p_modo when 'dupla' then 'dupla' else 'solo' end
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

CREATE OR REPLACE FUNCTION public.iara_registrar_partida(p_tipo text, p_nome text, p_regras integer, p_segundos integer, p_segundos_extra integer, p_nivel integer, p_chefes integer, p_personagem integer, p_venceu boolean, p_abates_nivel integer[], p_abates_extra_nivel integer[], p_bonus integer)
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
begin
    -- Recusa (devolve 0) partida de regras que nao sejam as atuais e dados impossiveis.
    if p_regras is distinct from iara_regras_atual()
       or p_tipo not in ('solo', 'dupla')
       or p_nome !~ '^[A-Za-z0-9 _-]{1,20}$'
       or p_segundos is null or p_segundos not between 0 and 14400
       or p_segundos_extra is null or p_segundos_extra not between 0 and p_segundos
       or p_chefes is null or p_chefes not between 0 and 120
       or p_segundos < p_chefes * 140                       -- cada ato dura pelo menos 2:30 de ondas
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
    -- no minimo 5 x 150 s de ato) e so ela tem segundos e abates proprios.
    if novo_abates > (p_segundos - p_segundos_extra + 1) * 60
       or novo_abates_extra > (p_segundos_extra + 1) * 60
       or ((p_segundos_extra > 0 or novo_abates_extra > 0) and (p_chefes < 5 or p_segundos - p_segundos_extra < 700)) then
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
    where tipo = p_tipo and nome_chave = lower(p_nome) and regras = p_regras
    for update;

    -- Mesmo criterio de sv_score_better: pontos, depois mais atos concluidos, depois menos tempo
    if not found then
        insert into iara_ranking (tipo, nome, regras, segundos, segundos_extra, abates, abates_extra, abates_nivel, abates_extra_nivel,
                                  nivel, chefes, personagem, venceu, pontos, bonus)
        values (p_tipo, p_nome, p_regras, p_segundos, p_segundos_extra, novo_abates + novo_abates_extra, novo_abates_extra,
                p_abates_nivel, p_abates_extra_nivel, p_nivel, p_chefes, p_personagem, p_venceu, novo_pontos, p_bonus);
    elsif novo_pontos > atual.pontos
          or (novo_pontos = atual.pontos and (p_chefes > atual.chefes
              or (p_chefes = atual.chefes and p_segundos < atual.segundos))) then
        update iara_ranking
        set nome = p_nome, segundos = p_segundos, segundos_extra = p_segundos_extra,
            abates = novo_abates + novo_abates_extra, abates_extra = novo_abates_extra,
            abates_nivel = p_abates_nivel, abates_extra_nivel = p_abates_extra_nivel,
            nivel = p_nivel, chefes = p_chefes, personagem = p_personagem, venceu = p_venceu,
            pontos = novo_pontos, bonus = p_bonus, registrado_em = now()
        where tipo = p_tipo and nome_chave = lower(p_nome) and regras = p_regras;
    end if;

    select r.pontos, r.chefes, r.segundos, r.registrado_em
    into meus_pontos, meus_chefes, meus_segundos, meu_registro
    from iara_ranking r where r.tipo = p_tipo and r.nome_chave = lower(p_nome) and r.regras = p_regras;

    return 1 + (select count(*) from iara_ranking r
                where r.tipo = p_tipo and r.regras = p_regras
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
    where r.tipo = p_tipo and r.regras = iara_regras_atual()
    order by r.pontos desc, r.chefes desc, r.segundos asc, r.registrado_em asc
    limit least(greatest(p_limite, 1), 200)
$function$;

-- ---------------------------------------------------------------------------
-- Permissoes: o jogo (anon) so executa as funcoes publicas; as auxiliares, ninguem
-- ---------------------------------------------------------------------------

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
revoke all on function public.iara_registrar_partida(text, text, integer, integer, integer, integer, integer, integer, boolean, integer[], integer[], integer) from public, anon, authenticated, service_role;
grant execute on function public.iara_registrar_partida(text, text, integer, integer, integer, integer, integer, integer, boolean, integer[], integer[], integer) to anon;
revoke all on function public.iara_ler_ranking(text, integer) from public, anon, authenticated, service_role;
grant execute on function public.iara_ler_ranking(text, integer) to anon;

-- Faz a API enxergar as funcoes novas na hora
notify pgrst, 'reload schema';
