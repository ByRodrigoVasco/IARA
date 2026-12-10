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
 * @brief Nome do controle como o sistema o reconheceu, ou "" se não houver nenhum.
 *
 * Serve para a tela de configurações mostrar o que foi detectado, e para o jogador
 * conferir que o DualSense entrou como controle, e não como outro dispositivo.
 */
const char *controle_nome(void);

/**
 * @brief Informa se a ação foi acionada neste quadro.
 *
 * No teclado, vale uma vez por toque, como antes. No controle, as quatro direções
 * repetem enquanto seguradas, do mesmo jeito que uma tecla repete ao ficar presa:
 * sem isso, navegar um menu longo pelo analógico seria um toque por item.
 */
bool acao_pressionada(AcaoDoJogo acao);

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
 * @brief Desenha o diagnostico do controle por cima do jogo (tecla F2).
 *
 * Mostra o nome como o sistema reconheceu o controle, os eixos ao vivo e quais
 * botoes estao pressionados, com o numero de cada um. Serve para conferir o
 * mapeamento num controle que o SDL ainda nao conheca: basta apertar cada botao
 * e ver qual numero acende.
 */
void controle_desenhar_diagnostico(void);

#endif // CONTROLE_H
