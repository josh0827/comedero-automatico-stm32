/**
 * @file    drv_buzzer.h
 * @brief   Patrones de pitido sin bloquear para el zumbador activo del shield.
 *
 * @details
 * Un patron es una lista de duraciones en ms: sonido, silencio, sonido...,
 * terminada en 0. DRV_Buzzer_Play() lo arranca y DRV_Buzzer_Update() lo
 * recorre comparando con el tick.
 *
 * @defgroup DRV_BUZZER Zumbador
 * @ingroup  DRV
 * @{
 */
#ifndef DRV_BUZZER_H
#define DRV_BUZZER_H

#include <stdbool.h>
#include <stdint.h>

/** @brief Zumbador callado y sin patron. */
void DRV_Buzzer_Init(void);

/**
 * @brief  Arranca un patron desde el principio; sustituye al que suene.
 * @param[in] pattern  Duraciones en ms (posiciones pares suenan, impares
 *                     callan), terminadas en 0. Debe seguir existiendo
 *                     mientras suena: se usan arreglos const. NULL o vacio
 *                     equivale a DRV_Buzzer_Stop().
 * @param[in] now      Tick actual en ms.
 */
void DRV_Buzzer_Play(const uint16_t *pattern, uint32_t now);

/** @brief Calla el zumbador y olvida el patron. */
void DRV_Buzzer_Stop(void);

/**
 * @brief  Pasa al siguiente tramo del patron cuando vence el actual.
 * @param[in] now  Tick actual en ms.
 * @note   No bloquea. Contexto: superloop.
 */
void DRV_Buzzer_Update(uint32_t now);

/**
 * @brief  Indica si hay un patron sonando.
 * @return true hasta que el patron termina o se para.
 */
bool DRV_Buzzer_IsPlaying(void);

/** @} */

#endif /* DRV_BUZZER_H */
