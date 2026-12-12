# Nuvem do IARA (saves e rankings compartilhados)

Em um evento com vários dispositivos, os saves (campanha, Sobrevivência e dupla) e os rankings (solo e
dupla) ficam em um projeto do Supabase. O `iara.ini` e o `iara-desempenho.log` continuam só locais.

O banco do projeto "IARA" (plano gratuito, South America - São Paulo) **já está montado**. Os passos
abaixo servem para montar outro do zero.

## 1. Criar o projeto

Em <https://supabase.com>, crie um projeto no plano gratuito, na região **South America (São Paulo)**.

## 2. Criar as tabelas e funções

No **SQL Editor**, cole o conteúdo inteiro de [supabase.sql](supabase.sql) e clique em **Run**. O
arquivo é idempotente: pode ser rodado de novo depois de uma mudança.

## 3. Definir a senha de apagar saves

Apagar um save pede a senha da organização, conferida no servidor. Só o hash SHA-256 é guardado.
Rode no SQL Editor, trocando `SUA-SENHA`, e **não salve** essa query nem a coloque no repositório:

```sql
insert into iara_config (chave, valor)
values ('senha_apagar', encode(sha256(convert_to('SUA-SENHA', 'UTF8')), 'hex'))
on conflict (chave) do update set valor = excluded.valor;
```

Rodar de novo troca a senha. Sem a senha definida, nenhum save pode ser apagado.

### Senha do admin (ajustes de dificuldade)

A página `/admin` do site muda a dificuldade do Sobrevivência ao vivo (tabela `iara_ajustes`). Ela pede uma
senha própria, também conferida no servidor e guardada só como hash SHA-256 na chave `senha_admin`. Rode no
SQL Editor, trocando `SUA-SENHA-ADMIN`, e **não salve** a query nem a coloque no repositório:

```sql
insert into iara_config (chave, valor)
values ('senha_admin', encode(sha256(convert_to('SUA-SENHA-ADMIN', 'UTF8')), 'hex'))
on conflict (chave) do update set valor = excluded.valor;
```

Sem a senha definida, ninguém entra no admin. Depois de 5 senhas erradas em 10 minutos as tentativas ficam
bloqueadas por 10 minutos. O jogo lê os ajustes sozinho (`iara_ler_ajustes`, a cada ~60 s); sem a função no banco ou
sem internet ele segue com os valores padrão. Veja `docs/fds/ajustes-remotos.md`.

## 4. Configurar o build

Crie o arquivo `tools/nuvem/nuvem.local` (ignorado pelo git) com duas linhas:

```
NUVEM_URL=https://<id-do-projeto>.supabase.co
NUVEM_CHAVE=<chave publishable>
```

- A URL está em **Project Settings > Data API** (Project URL).
- A chave está em **Project Settings > API Keys**: use a **publishable key** (`sb_publishable_...`).
  Ela não é um JWT, e o jogo a envia só no cabeçalho `apikey`. **Nunca** use a chave secreta
  (`sb_secret_...` ou `service_role`).

O arquivo é local: cada cópia do repositório (ou worktree) que for gerar o executável precisa do seu.

O `tools/release/build_release.ps1` lê esse arquivo e embute os dois valores no `iara.exe`. Sem o
arquivo, o executável funciona só local. Não coloque os valores em commits, logs ou testes.

## 5. Testar o banco

Rode esta query no SQL Editor. Ela cria dados de teste; todas as colunas devem dar `true`:

```sql
select
  iara_criar_save('sobrevivencia', 'zz teste')                                   = 'ok'       as criar,
  iara_criar_save('sobrevivencia', 'ZZ TESTE')                                   = 'existe'   as repetido,
  (select status from iara_abrir_save('sobrevivencia', 'zz teste', 'pc-a'))      = 'ok'       as abrir,
  (select status from iara_abrir_save('sobrevivencia', 'zz teste', 'pc-b'))      = 'em_uso'   as trava,
  (select status from iara_gravar_save('sobrevivencia', 'zz teste', 'pc-a', 'x', 0)) = 'ok'   as gravar,
  (select status from iara_gravar_save('sobrevivencia', 'zz teste', 'pc-a', 'y', 0)) = 'conflito' as conflito,
  iara_liberar_save('sobrevivencia', 'zz teste', 'pc-a')                         = 'ok'       as liberar,
  (select status from iara_abrir_save('sobrevivencia', 'zz teste', 'pc-b'))      = 'ok'       as abrir_em_outro,
  iara_registrar_partida('solo', 'zz teste', 2, 900, 0, 10, 2, 0, false, '{300,0,0,0,0}', '{0,0,0,0,0}', 0) > 0 as partida_valida,
  iara_registrar_partida('solo', 'zz teste', 2, 100, 0, 10, 5, 0, false, '{300,0,0,0,0}', '{0,0,0,0,0}', 0) = 0 as partida_impossivel,
  iara_registrar_partida('solo', 'zz teste', 1, 900, 0, 10, 2, 0, false, '{300,0,0,0,0}', '{0,0,0,0,0}', 0) = 0 as regras_antigas,
  iara_apagar_save('sobrevivencia', 'zz teste', 'pc-b', 'senha errada')          = 'senha'    as senha_errada;
```

O ranking é conferido em uma **query separada**: `iara_ler_ranking` é `stable` e não enxerga o que
foi escrito na mesma query (daria `NULL`). Deve dar `true`:

```sql
select (select pontos from iara_ler_ranking('solo', 10) where nome = 'zz teste') = 900 * 2 + 300 * 5 + 3 * 1000;
```

Depois apague os dados de teste:

```sql
delete from iara_saves where nome_chave = 'zz teste';
delete from iara_ranking where nome_chave = 'zz teste';
```

## Como o jogo se comporta

| Situação | O que acontece |
|---|---|
| Nos menus | No canto de cima, bolinha verde "online" ou vermelha "offline"; o motivo da queda vai para o `iara-desempenho.log` |
| Escolher o save | A lista junta os saves da nuvem (atualizada a cada 10 s) e os que só existem no dispositivo; um save aberto em outro aparece como "Em uso em outro dispositivo" |
| Sem conexão na escolha do save | Valem os saves do dispositivo: dá para abrir, criar e apagar normalmente |
| A rede cai durante a partida | O jogo segue; a gravação fica na fila e sobe quando a rede voltar |
| Fechar o jogo sem rede | A fila fica no disco e sobe na próxima abertura |
| Só um lado mudou desde a última sincronização | O jogo usa o mais novo, sem perguntar |
| Os dois lados mudaram (ou o nome já existia na nuvem) | Ao abrir o save, o jogador escolhe **online** ou **local**; o outro fica em `nuvem\conflito-*.txt` |
| Save apagado na nuvem que ainda está no dispositivo | Ao abrir, o jogo pergunta se envia o local de novo |
| Apagar um save | Com a senha da organização sai da nuvem e do dispositivo; sem ela, só do dispositivo |
| Modo normal (campanha) | Sobe quando o jogo grava: ao voltar ao menu e ao fechar |
| Partida sem conexão | Vai para a fila do ranking; a tabela mostra o ranking deste computador, marcada como OFFLINE |
| Partida com cheat | Não vai para o ranking |
| Saves que já existiam no computador | Aparecem na lista como "(neste dispositivo)" e sobem ao serem abertos |

A pasta `Documentos\IARA\nuvem` guarda o código deste dispositivo (`notebook.id`) e a fila. **Não copie
essa pasta de um dispositivo para outro**: dois dispositivos com o mesmo código conseguem abrir o mesmo save
ao mesmo tempo.

## Regras do servidor

| Regra | Valor |
|---|---|
| Nome do save | `[A-Za-z0-9 _-]{1,20}`, único por modo dentro do ranking atual, sem diferenciar maiúsculas |
| Trava de um save aberto | vence em 2 min; o jogo renova a cada 30 s |
| Gravação mais velha que a do servidor | recusada (`conflito`) |
| Conteúdo de um save | até 65536 caracteres |
| Partida impossível (segundos e atos incoerentes, abates demais, pontos de carta acima do teto, regras que não são as atuais) | recusada (posição 0) |
| Versão das regras do ranking | coluna `regras` (atual = 2). Partidas da fórmula antiga ficam guardadas com `regras = 1` e não aparecem no jogo |
| Apagar save | exige a senha e também tira o jogador do ranking |
| Personagem no ranking | solo: o número do personagem; dupla: J1 + 16 × (J2 + 1) |

A pontuação (`iara_pontos`) é a de `code/src/survival/sv_rules.h` (`sv_score_total`): 2 pontos por segundo vivo,
abate = 5 × o nível do inimigo, ato concluído = número do ato × 1.000 e os pontos das cartas do nível máximo;
na Hora Extra (ato VI em diante) o abate vale o dobro e o segundo vale 5. O servidor refaz a conta dos campos que
o jogo manda (abates por nível, segundos, segundos da Hora Extra, atos e pontos de carta). Desempate: mais atos
concluídos, depois menos tempo. Ao mudar a fórmula, mude as duas pontas, suba `SV_RANK_RULES` e `iara_regras_atual`
e rode o `supabase.sql` de novo.

**Atualizando um banco que já existe (passo 7 do rebalanceamento):** rode o `supabase.sql` inteiro no SQL Editor
antes de abrir o jogo novo. Ele é idempotente: acrescenta as colunas, troca a chave do ranking para incluir as
regras e recria as funções. Os registros antigos ficam no banco com `regras = 1` (evento arquivado) e saem do
ranking do jogo. Enquanto o SQL novo não rodar, as partidas do jogo novo esperam na fila (HTTP 404) e sobem depois.
Um jogo antigo (v1.1.0) contra o banco já atualizado não consegue mais registrar partida.

O anon não lê as tabelas direto (`permission denied`): ele só executa as funções.

## Um ranking por evento

Cada save e cada partida do ranking pertencem a um ranking com nome (tabela `iara_eventos`). O primeiro é o
**Tech Night**, e tudo o que existia antes ficou nele. Só um ranking é o atual por vez, e ele decide duas coisas:

- o que aparece no telão, no site e na tabela do jogo;
- quais saves o jogo lista e abre. Saves de outro ranking somem da lista, e um nome usado em outro ranking pode
  ser criado de novo no atual.

Os admins criam um ranking novo, escolhem o atual e renomeiam pela aba **Rankings** do painel do site
(`iara_admin_rankings`). Voltar para um ranking antigo traz de volta os saves e as partidas dele. Nada é apagado
ao trocar.

Troque de ranking com ninguém jogando: um save aberto durante a troca passa a gravar no ranking novo. O jogo não
precisa de versão nova, porque o filtro é feito no servidor. O ranking offline e os saves locais de cada
computador não sabem de ranking: antes de um evento novo, apague nos notebooks as pastas `saves` e `nuvem` e os
arquivos `iara.ranking` e `iara_duplas.ranking` em `Documentos\IARA`.

## Antes do evento

O plano gratuito **pausa o projeto após cerca de 7 dias sem atividade**. Nos dias anteriores, abra o
ranking no jogo (ou use o jogo) para mantê-lo ativo, e confira no painel que ele não está pausado.
