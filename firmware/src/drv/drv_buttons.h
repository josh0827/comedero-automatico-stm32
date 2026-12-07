/**
 * @file    drv_buttons.h
 * @brief   Antirrebote y eventos de los botones del shield.
 *
 * @details
 * Cada boton es una FSM que muestrea su pin cada 5 ms. Dos modos:
 *  - TAP_LONG: PRESS al soltar si fue corto, LONG una vez al mantenerlo.
 *    Sirve para "OK" (corto) y "atras" (largo) en el mismo boton.
 *  - REPEAT:   PRESS al pulsar y REPEAT cada cierto tiempo mientras se
 *    mantiene. Sirve para +/- al ajustar horas.
 * Los eventos van a una cola que la aplicacion vacia con DRV_Buttons_GetEvent().
 *
 * @defgroup DRV_BUTTONS Botones con antirrebote
 * @ingroup  DRV
 * @{
 */
#ifndef DRV_BUTTONS_H
#define DRV_BUTTONS_H

#include <stdbool.h>
#include <stdint.h>
#include "bsp.h"

/** @brief Comportamiento de un boton. */
typedef enum
{
    DRV_BTN_MODE_TAP_LONG = 0,   /**< PRESS al soltar si fue corto; LONG al mantener */
    DRV_BTN_MODE_REPEAT          /**< PRESS al pulsar; REPEAT mientras se mantiene */
} DRV_BtnMode_t;

/** @brief Tipo de evento de un boton. */
typedef enum
{
    DRV_BTN_EVT_PRESS = 0,       /**< pulsacion corta aceptada */
    DRV_BTN_EVT_LONG,            /**< mantenido DRV_BTN_LONG_MS (modo TAP_LONG) */
    DRV_BTN_EVT_REPEAT           /**< repeticion mientras se mantiene (modo REPEAT) */
} DRV_BtnEvtType_t;

/** @brief Evento que entrega la cola. */
typedef struct
{
    BSP_Button_t     button;     /**< boton que lo genero */
    DRV_BtnEvtType_t type;       /**< que paso */
} DRV_BtnEvent_t;

#define DRV_BTN_SAMPLE_MS       5u      /**< periodo de muestreo de los pines */
#define DRV_BTN_DEBOUNCE_MS     20u     /**< estable este tiempo para aceptar el cambio */
#define DRV_BTN_LONG_MS         800u    /**< mantenido este tiempo: evento LONG */
#define DRV_BTN_REPEAT_DELAY_MS 500u    /**< espera antes de la primera repeticion */
#define DRV_BTN_REPEAT_MS       120u    /**< periodo de repeticion */

/** @brief Todos los botones sueltos, en modo TAP_LONG y con la cola vacia. */
void DRV_Buttons_Init(void);

/**
 * @brief  Elige el modo de un boton.
 * @param[in] btn   Boton; fuera de rango se ignora.
 * @param[in] mode  TAP_LONG o REPEAT.
 */
void DRV_Buttons_SetMode(BSP_Button_t btn, DRV_BtnMode_t mode);

/**
 * @brief  Muestrea los botones cada DRV_BTN_SAMPLE_MS y genera eventos.
 * @param[in] now  Tick actual en ms (BSP_GetTick()).
 * @note   No bloquea; si no toca muestrear, vuelve enseguida. Contexto: superloop.
 */
void DRV_Buttons_Update(uint32_t now);

/**
 * @brief  Saca el evento mas antiguo de la cola.
 * @param[out] evt  Evento extraido (no puede ser NULL).
 * @retval true   Habia un evento y se copio en @p evt.
 * @retval false  Cola vacia.
 */
bool DRV_Buttons_GetEvent(DRV_BtnEvent_t *evt);

/** @brief Descarta los eventos pendientes (por ejemplo, al cambiar de pantalla). */
void DRV_Buttons_Flush(void);

/** @} */

#endif /* DRV_BUTTONS_H */
