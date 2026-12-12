#ifndef CONTROLE_H
#define CONTROLE_H

#include <stdbool.h>

// Controle de videogame (DualSense do PS5, por Bluetooth ou cabo).
//
// O jogo nasceu só com teclado e mouse, e as telas perguntavam direto por tecla
// (IsKeyPressed(KEY_DOWN), por exemplo). Para o controle funcionar em toda parte sem
// reescrever cada tela, este módulo oferece as mesmas perguntas em termos de AÇÃO:
// "o jogador mandou descer?" em vez de "a seta para baixo foi apertada?".
//
// Cada função de ação já responde pelas duas entradas, então uma tela que use
// acao_pressionada(ACAO_BAIXO) continua funcionando no teclado e passa a funcionar
// no controle, sem saber qual dos dois o jogador está usando.
//
// O mouse também é coberto: o analógico direito move o cursor do sistema, e o X do
// controle vale como clique. Assim as telas que dependem de clicar em botão (o menu,
// a mesa de triagem) funcionam no controle sem virarem navegação por foco.

/**
 * @brief O que o jogador quis fazer, sem dizer por qual botão.
 */
typedef enum {
    ACAO_CIMA,       // W, seta para cima, direcional para cima, analógico esquerdo para cima
    ACAO_BAIXO,      // S, seta para baixo, direcional para baixo, analógico esquerdo para baixo
    ACAO_ESQUERDA,   // A, seta para a esquerda, direcional e analógico para a esquerda
    ACAO_DIREITA,    // D, seta para a direita, direcional e analógico para a direita
    ACAO_CONFIRMAR,  // ENTER, ESPAÇO, X do controle
    ACAO_VOLTAR,     // ESC, círculo do controle
    ACAO_PAUSAR,     // P, botão Options do controle
    ACAO_INTERAGIR,  // ESPAÇO, triângulo do controle
    ACAO_TOTAL
} AcaoDoJogo;

/**
 * @brief Lê o controle e atualiza o cursor virtual. Chamar uma vez por quadro, antes das telas.
 */
void controle_atualizar(void);

/**
 * @brief Informa se há um controle conectado.
 */
bool controle_conectado(void);

/**
 * @brief Índice do controle ativo (0 a 3), ou -1 se não houver nenhum.
 */
int controle_indice(void);

/**
 * @brief Nome do controle como o sistema o reconheceu, ou "" se não houver nenhum.
 *
 * Serve para a tela de configurações mostrar o que foi detectado, e para o jogador
 * conferir que o DualSense entrou como controle, e não como outro dispositivo.
 */
const char *controle_nome(void);

// -----------------------------------------------------------------------------
// Jogadores: qual controle é de quem
// -----------------------------------------------------------------------------
//
// Os menus aceitam qualquer controle, mas na partida cada boneco precisa do seu. O
// primeiro controle conectado vira o do Jogador 1 e o segundo, o do Jogador 2. O slot
// do sistema não decide nada: com Bluetooth ou Steam Input o mesmo controle pode
// aparecer em dois slots, e um controle que cai e volta pode voltar em outro slot.
//
// Quando um controle cai, o jogador continua dono da vaga: o próximo controle que
// aparecer volta para ele. Um segundo controle que já estava ligado quando o jogo abriu
// entra como Jogador 2 assim que alguém apertar um botão nele (dois slots que surgem
// juntos podem ser o mesmo controle repetido, e um repetido nunca aperta sozinho).

#define CONTROLE_JOGADORES 2   // Jogador 1 e Jogador 2 (dupla)

/**
 * @brief Slot do controle do jogador (0 é o Jogador 1, 1 é o Jogador 2), ou -1 se ele não tem controle.
 */
int controle_do_jogador(int jogador);

/**
 * @brief Informa se o jogador tem um controle conectado agora.
 */
bool controle_jogador_conectado(int jogador);

/**
 * @brief Informa se o controle do jogador caiu e ainda não voltou.
 *
 * Fica verdadeiro até o controle (ou outro no lugar dele) se conectar de novo, para a
 * pausa explicar por que o jogo parou.
 */
bool controle_jogador_sem_conexao(int jogador);

/**
 * @brief Informa se o controle do jogador caiu exatamente neste quadro.
 *
 * É o sinal para a partida pausar. Vale só no quadro da queda, para uma queda
 * no menu não pausar a partida que começar depois.
 */
bool controle_jogador_caiu_agora(int jogador);

/**
 * @brief A ação foi acionada por este jogador neste quadro?
 *
 * Vale o teclado e o controle dele. Quem não tem controle próprio aceita qualquer um.
 */
bool acao_do_jogador_pressionada(int jogador, AcaoDoJogo acao);

/**
 * @brief O texto de uma dica de teclas, com os botões do controle quando é ele que está em uso.
 *
 * "SETAS: escolher    ENTER: confirmar" vira "DIRECIONAL: escolher    X: confirmar". O
 * resultado vale até algumas chamadas depois; não guarde o ponteiro.
 */
const char *controle_dica(const char *texto);

/**
 * @brief Esquece os controles dos jogadores e começa a contagem do zero (usado pelos testes).
 */
void controle_reiniciar_jogadores(void);

/**
 * @brief Informa se a ação foi acionada neste quadro (teclado ou controle).
 *
 * No teclado, vale uma vez por toque, como antes. No controle, as quatro direções
 * repetem enquanto seguradas, do mesmo jeito que uma tecla repete ao ficar presa:
 * sem isso, navegar um menu longo pelo analógico seria um toque por item.
 */
bool acao_pressionada(AcaoDoJogo acao);

/**
 * @brief Informa se a ação foi acionada neste quadro somente pelo controle.
 *
 * Serve para telas em que as letras e o espaço do teclado pertencem a um campo de
 * texto (como a busca de jogador ou a digitação de nome/senha), mas os direcionais e
 * o botão X do controle continuam navegando e confirmando normalmente.
 */
bool controle_acao_pressionada(AcaoDoJogo acao);

/**
 * @brief Reinicia a espera de repetição das direções que já estão seguradas no controle.
 *
 * Quando um menu abre de repente no meio da movimentação (como ao subir de nível ou
 * pausar na Sobrevivência), o jogador ainda está segurando o analógico de andar;
 * reiniciar a espera evita que o cursor do menu pule sozinho no primeiro quadro.
 */
void controle_pausar_repeticao(void);

/**
 * @brief Informa se a ação está sendo mantida agora, para movimento contínuo.
 */
bool acao_segurada(AcaoDoJogo acao);

/**
 * @brief Direção horizontal do analógico esquerdo, de -1 (esquerda) a 1 (direita).
 *
 * Já com zona morta aplicada: devolve 0 quando o analógico está perto do centro,
 * senão o personagem andaria sozinho com o controle parado na mesa.
 */
float controle_eixo_horizontal(void);

/**
 * @brief Direção vertical do analógico esquerdo, de -1 (cima) a 1 (baixo).
 */
float controle_eixo_vertical(void);

/**
 * @brief Informa se houve um clique, tanto do mouse quanto do X do controle.
 */
bool controle_clique_pressionado(void);

/**
 * @brief Informa se o clique está sendo mantido.
 */
bool controle_clique_segurado(void);

/**
 * @brief Informa se o clique acabou de ser solto (mouse ou X do controle).
 */
bool controle_clique_solto(void);

/**
 * @brief Informa se o cursor virtual foi movido pelo analógico direito neste quadro.
 */
bool controle_cursor_mexeu(void);

/**
 * @brief Informa se o jogador está apontando com o cursor virtual do analógico direito.
 *
 * Liga ao mover o analógico direito e desliga ao navegar por foco (direcionais,
 * analógico esquerdo ou teclado) ou ao mexer no mouse físico, evitando que um cursor
 * parado sobre outra opção desvie a confirmação pelo botão X.
 */
bool controle_cursor_ativo(void);

/**
 * @brief Informa se L1 ou R1 foi pressionado neste quadro, para alternar abas no controle.
 */
bool controle_trocar_aba_pressionado(void);

/**
 * @brief Informa se o jogador está usando o controle agora.
 *
 * Vira verdadeiro ao mexer no controle e falso ao mexer no mouse ou no teclado, para
 * a tela mostrar a dica de botão certa para quem está jogando.
 */
bool controle_em_uso(void);

/**
 * @brief Faz o controle vibrar, se houver um conectado.
 *
 * @param forca De 0 a 1.
 * @param segundos Duração.
 */
void controle_vibrar(float forca, float segundos);

/**
 * @brief Desenha o diagnostico do controle por cima do jogo (tecla F3).
 *
 * Mostra o nome como o sistema reconheceu o controle, os eixos ao vivo e quais
 * botoes estao pressionados, com o numero de cada um. Serve para conferir o
 * mapeamento num controle que o SDL ainda nao conheca: basta apertar cada botao
 * e ver qual numero acende.
 */
void controle_desenhar_diagnostico(void);

#endif // CONTROLE_H
