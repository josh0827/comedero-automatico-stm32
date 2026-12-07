/**
 * @file    drv_ultrasonic.h
 * @brief   Driver del HC-SR04 con TIM3: disparo y medida por hardware.
 *
 * @details
 * TIM3 cuenta a 1 MHz con un periodo de 60 ms (lo minimo entre disparos que
 * pide el datasheet). El canal 2 saca el pulso de TRIG de 10 us al inicio de
 * cada periodo y el canal 1 captura los dos flancos de ECHO. Al final de cada
 * periodo la interrupcion publica la muestra. Nunca se espera al eco.
 *
 * Recursos: TIM3 (16 bits), PC7 = TRIG (CH2), PB4 = ECHO (CH1, por divisor
 * de tension). Prioridad de interrupcion: BSP_IRQ_PRIO_ULTRA.
 *
 * @defgroup DRV_ULTRA Ultrasonido (HC-SR04 + TIM3)
 * @ingroup  DRV
 * @{
 */
#ifndef DRV_ULTRASONIC_H
#define DRV_ULTRASONIC_H

#include <stdbool.h>
#include <stdint.h>

/** @brief Resultado de DRV_Ultra_GetSample(). */
typedef enum
{
    DRV_ULTRA_NONE = 0,   /**< no hay muestra nueva desde la ultima lectura */
    DRV_ULTRA_OK,         /**< muestra valida en *mm */
    DRV_ULTRA_NO_ECHO     /**< el periodo termino sin eco completo */
} DRV_Ultra_Status_t;

#define DRV_ULTRA_PERIOD_MS   60u   /**< periodo de disparo, en ms (una muestra por periodo) */

/**
 * @brief  Configura pines y TIM3 y arranca la medida continua.
 * @pre    BSP_Init(): el prescaler se calcula con PCLK1.
 * @post   El sensor se dispara solo cada DRV_ULTRA_PERIOD_MS.
 */
void               DRV_Ultra_Init(void);

/**
 * @brief  Entrega la ultima muestra, si llego una nueva desde la llamada anterior.
 * @param[out] mm  Distancia en mm; solo se escribe si el resultado es
 *                 DRV_ULTRA_OK. Puede ser NULL.
 * @return DRV_ULTRA_NONE si no hay periodo nuevo, DRV_ULTRA_OK con medida o
 *         DRV_ULTRA_NO_ECHO si el periodo termino sin eco.
 * @note   Copia los datos de la ISR en una seccion critica de tres lecturas.
 *         Contexto: superloop.
 */
DRV_Ultra_Status_t DRV_Ultra_GetSample(uint16_t *mm);

/**
 * @brief  Convierte el ancho del eco en distancia: d = t * v / 2.
 * @param[in] echo_us  Ancho del pulso ECHO en microsegundos.
 * @return Distancia en mm, con v = 343 m/s (aire a 20 grados C).
 * @note   Funcion pura: se prueba en el PC.
 */
uint16_t           DRV_Ultra_UsToMm(uint32_t echo_us);

/** @} */

#endif /* DRV_ULTRASONIC_H */
