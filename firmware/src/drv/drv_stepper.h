/**
 * @file    drv_stepper.h
 * @brief   Driver del A4988: pasos por hardware con TIM2 y rampa trapezoidal.
 *
 * @details
 * DRV_Stepper_Move() solo arranca el movimiento y vuelve enseguida. TIM2 saca
 * un pulso de STEP por periodo y su interrupcion cuenta los pasos, ajusta la
 * velocidad de la rampa y para el temporizador al llegar. La aplicacion
 * pregunta DRV_Stepper_IsBusy() en cada vuelta del superloop.
 *
 * Recursos: TIM2 (32 bits, 1 MHz, PWM modo 2 en CH3), PB10 = STEP,
 * PC0 = DIR, PC8 = EN. Prioridad de interrupcion: BSP_IRQ_PRIO_STEPPER.
 *
 * @defgroup DRV_STEPPER Motor paso a paso (A4988 + TIM2)
 * @ingroup  DRV
 * @{
 */
#ifndef DRV_STEPPER_H
#define DRV_STEPPER_H

#include <stdbool.h>
#include <stdint.h>

/**
 * @brief  Configura TIM2, STEP, DIR y EN, con el driver apagado (EN alto).
 * @pre    BSP_Init() ya subio el reloj: el prescaler se calcula con PCLK1.
 * @post   Timer parado, salida STEP en bajo, interrupcion de TIM2 habilitada.
 */
void     DRV_Stepper_Init(void);

/**
 * @brief  Cambia el perfil de velocidad; se aplica en el siguiente movimiento.
 * @param[in] start_sps  Velocidad inicial y final, en pasos/s (minimo 20).
 * @param[in] max_sps    Velocidad de crucero, en pasos/s (maximo 20000).
 * @param[in] accel_sps  Cuanto sube la velocidad en cada paso, en pasos/s.
 * @note   Los valores se recortan a los limites del driver y max_sps nunca
 *         queda por debajo de start_sps.
 */
void     DRV_Stepper_SetProfile(uint32_t start_sps,
                                uint32_t max_sps,
                                uint32_t accel_sps);

/**
 * @brief  Activa o libera las bobinas del motor (pin EN del A4988).
 * @param[in] on  true = EN bajo, bobinas con corriente y par de retencion.
 * @note   Con el motor quieto conviene apagarlo: no se calienta ni zumba.
 */
void     DRV_Stepper_Enable(bool on);

/**
 * @brief  Arranca un movimiento de @p steps pasos y vuelve sin esperar.
 *
 * Fija DIR, carga el periodo de los dos primeros pasos y pone en marcha
 * TIM2. El resto lo hace la interrupcion de TIM2, que para el timer al dar
 * el ultimo paso.
 *
 * @param[in] steps  Pasos a dar: positivo = DIR alto, negativo = DIR bajo.
 * @retval true   Movimiento aceptado (o @p steps igual a 0: no hay nada que hacer).
 * @retval false  Ya hay un movimiento en curso; no se cambia nada.
 * @pre    DRV_Stepper_Init(); el driver habilitado con DRV_Stepper_Enable(true).
 * @note   No bloquea. Contexto: superloop.
 */
bool     DRV_Stepper_Move(int32_t steps);

/**
 * @brief  Indica si queda movimiento en curso.
 * @return true mientras quedan pasos por dar.
 * @note   Lo actualiza la interrupcion de TIM2 (variable volatile).
 */
bool     DRV_Stepper_IsBusy(void);

/**
 * @brief  Para el motor en seco.
 * @note   Con el contador en 0 la salida STEP queda baja. No desactiva EN.
 * @warning A velocidad alta un paro brusco puede hacer perder pasos.
 */
void     DRV_Stepper_Stop(void);

/**
 * @brief  Pasos completados en el ultimo movimiento.
 * @return Numero de pasos que ya genero TIM2 (sirve para diagnostico por SWD).
 */
uint32_t DRV_Stepper_StepsDone(void);

/**
 * @brief  Velocidad que toca en el paso @p done de un movimiento de @p total pasos.
 *
 * Rampa trapezoidal simetrica: sube @p accel_sps por cada paso desde el
 * inicio y baja igual al acercarse al final, sin pasar de @p max_sps.
 *
 * @param[in] done       Pasos ya dados.
 * @param[in] total      Pasos del movimiento completo.
 * @param[in] start_sps  Velocidad en los extremos, pasos/s.
 * @param[in] max_sps    Velocidad maxima, pasos/s.
 * @param[in] accel_sps  Incremento por paso, pasos/s.
 * @return Velocidad en pasos/s.
 * @note   Funcion pura (drv_stepper_ramp.c): se prueba en el PC.
 */
uint32_t DRV_Stepper_RateFor(uint32_t done, uint32_t total,
                             uint32_t start_sps, uint32_t max_sps, uint32_t accel_sps);

/** @} */

#endif /* DRV_STEPPER_H */
