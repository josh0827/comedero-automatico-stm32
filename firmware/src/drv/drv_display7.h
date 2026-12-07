/**
 * @file    drv_display7.h
 * @brief   Display de 4 digitos del shield (dos 74HC595), multiplexado sin bloquear.
 *
 * @details
 * Cada DRV_DISP7_DIGIT_MS se enciende un digito distinto: 4 digitos x 2 ms
 * = 125 refrescos por segundo, sin parpadeo visible. La aplicacion solo
 * escribe los 4 patrones con DRV_Disp7_Set().
 *
 * Patron de segmentos en el orden del cable, dp g f e d c b a, activo en bajo.
 *
 * @defgroup DRV_DISP7 Display de 7 segmentos
 * @ingroup  DRV
 * @{
 */
#ifndef DRV_DISPLAY7_H
#define DRV_DISPLAY7_H

#include <stdbool.h>
#include <stdint.h>

#define DRV_DISP7_DIGITS     4u         /**< digitos del display */
#define DRV_DISP7_DIGIT_MS   2u         /**< tiempo encendido de cada digito */
#define DRV_DISP7_BLANK      0xFFu      /**< todos los segmentos apagados */
#define DRV_DISP7_DASH       0xBFu      /**< solo el segmento g */
#define DRV_DISP7_DP_MASK    0x80u      /**< bit del punto: ponerlo a 0 lo enciende */

/**
 * @brief  Deja el display en blanco.
 * @pre    BSP_Init() ya configuro los pines del 74HC595 como salidas.
 */
void    DRV_Disp7_Init(void);

/**
 * @brief  Copia los 4 patrones que se van a mostrar.
 * @param[in] seg  Patron de cada digito, de izquierda a derecha (activo en bajo).
 */
void    DRV_Disp7_Set(const uint8_t seg[DRV_DISP7_DIGITS]);

/**
 * @brief  Patron de segmentos de una cifra.
 * @param[in] value  Cifra 0..9.
 * @return Patron activo en bajo; un guion para valores fuera de rango.
 */
uint8_t DRV_Disp7_Digit(uint8_t value);

/**
 * @brief  Refresca el siguiente digito cada DRV_DISP7_DIGIT_MS.
 * @param[in] now  Tick actual en ms.
 * @note   Desplaza 16 bits por GPIO en unos 5 us; no es una espera. Contexto: superloop.
 */
void    DRV_Disp7_Update(uint32_t now);

/** @} */

#endif /* DRV_DISPLAY7_H */
