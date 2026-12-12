#ifndef SV_AJUSTES_CLOUD_H
#define SV_AJUSTES_CLOUD_H

/*
 * Leitura periódica dos ajustes de dificuldade no servidor (sv_ajustes.h). Em segundo plano, pelo mesmo mecanismo de
 * tíquetes do cloud.h: nunca espera a rede, e qualquer falha é silenciosa (ficam os últimos valores).
 */

/** @brief Um quadro, com o tempo real em segundos: anda os valores em vigor e, de ~60 em ~60 s, pede os ajustes ao servidor. */
void sv_ajustes_cloud_update(float dt);

#endif // SV_AJUSTES_CLOUD_H
