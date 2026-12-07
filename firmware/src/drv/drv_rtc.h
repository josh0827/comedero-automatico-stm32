/**
 * @file    drv_rtc.h
 * @brief   Reloj de tiempo real interno con el cristal de 32,768 kHz (LSE).
 *
 * @details
 * El LSE tarda hasta 2 s en arrancar. En lugar de esperarlo, DRV_RTC_Update()
 * mira en cada vuelta si ya esta listo; si en 3 s no arranca, usa el LSI
 * interno (menos preciso) y lo avisa con DRV_RTC_IsPrecise().
 *
 * Tras un reset con la placa alimentada el RTC sigue en hora. Tras un corte
 * de alimentacion se pierde (en la Nucleo VBAT va unido a VDD), y
 * DRV_RTC_IsTimeValid() devuelve false hasta que se ajuste la hora.
 *
 * @defgroup DRV_RTC Reloj de tiempo real
 * @ingroup  DRV
 * @{
 */
#ifndef DRV_RTC_H
#define DRV_RTC_H

#include <stdbool.h>
#include <stdint.h>

/** @brief Hora leida del RTC. */
typedef struct
{
    uint8_t  hour;      /**< 0..23 */
    uint8_t  minute;    /**< 0..59 */
    uint8_t  second;    /**< 0..59 */
    uint16_t day_key;   /**< cambia una vez al dia; sirve para no repetir una comida */
} DRV_RTC_Time_t;

/**
 * @brief  Reutiliza el RTC si ya cuenta (reset en caliente); si no, enciende el LSE.
 * @note   No espera al cristal: el arranque lo sigue DRV_RTC_Update().
 */
void DRV_RTC_Init(void);

/**
 * @brief  Avanza la FSM de arranque del oscilador (LSE, o LSI tras 3 s).
 * @param[in] now  Tick actual en ms.
 * @note   En estado READY no hace nada. Contexto: superloop.
 */
void DRV_RTC_Update(uint32_t now);

/**
 * @brief  Indica si el RTC ya esta contando.
 * @return true en estado READY.
 */
bool DRV_RTC_IsReady(void);

/**
 * @brief  Indica si la hora se ajusto desde el ultimo corte de alimentacion.
 * @return true si el registro de respaldo DR0 tiene la firma de hora valida.
 */
bool DRV_RTC_IsTimeValid(void);

/**
 * @brief  Indica la fuente del RTC.
 * @return true con el cristal LSE; false con el LSI (unos +-3 %, puede
 *         desviarse decenas de minutos al dia).
 */
bool DRV_RTC_IsPrecise(void);

/**
 * @brief  Lee la hora actual.
 * @param[out] t  Hora leida (no puede ser NULL).
 * @retval true   Lectura correcta.
 * @retval false  El RTC aun no esta listo o la HAL fallo.
 */
bool DRV_RTC_Get(DRV_RTC_Time_t *t);

/**
 * @brief  Pone la hora (segundos a 0) y la marca como valida.
 * @param[in] hour    0..23.
 * @param[in] minute  0..59.
 * @retval true   Hora ajustada.
 * @retval false  RTC no listo o valores fuera de rango.
 */
bool DRV_RTC_SetTime(uint8_t hour, uint8_t minute);

/** @} */

#endif /* DRV_RTC_H */
