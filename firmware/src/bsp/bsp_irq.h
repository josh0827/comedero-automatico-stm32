/**
 * @file    bsp_irq.h
 * @brief   Manejadores de interrupcion que implementa el firmware.
 *
 * @details
 * La tabla de vectores esta en el archivo de arranque de ST (startup), que
 * declara cada manejador como simbolo debil. Estos prototipos documentan en
 * un solo sitio que interrupciones usa el comedero y donde se atienden.
 *
 * | Manejador            | Prioridad | Archivo           | Trabajo                                   |
 * |----------------------|-----------|-------------------|-------------------------------------------|
 * | TIM2_IRQHandler      | 1         | drv_stepper.c     | cuenta pasos y carga el periodo siguiente  |
 * | TIM3_IRQHandler      | 2         | drv_ultrasonic.c  | captura flancos de ECHO y publica muestra  |
 * | I2C1_EV_IRQHandler   | 3         | drv_oled.c        | transferencia de una pagina a la OLED      |
 * | I2C1_ER_IRQHandler   | 3         | drv_oled.c        | errores del bus I2C                        |
 * | USART2_IRQHandler    | 4         | drv_log.c         | envio del registro y bytes de la consola   |
 * | FLASH_IRQHandler     | 5         | drv_store.c       | fin de borrado y de programacion           |
 * | SysTick_Handler      | 15        | bsp.c             | tick de 1 ms (HAL_IncTick)                 |
 *
 * Regla: un manejador es corto, no llama a funciones que esperen y solo
 * comparte con el superloop variables volatile de un solo escritor.
 *
 * @ingroup BSP_CORE
 */
#ifndef BSP_IRQ_H
#define BSP_IRQ_H

void SysTick_Handler(void);       /**< tick de 1 ms */
void TIM2_IRQHandler(void);       /**< fin de cada paso del motor */
void TIM3_IRQHandler(void);       /**< capturas de ECHO y fin del periodo de 60 ms */
void I2C1_EV_IRQHandler(void);    /**< eventos de I2C1 (OLED) */
void I2C1_ER_IRQHandler(void);    /**< errores de I2C1 (OLED) */
void USART2_IRQHandler(void);     /**< USART2 (registro y consola) */
void FLASH_IRQHandler(void);      /**< controlador de la flash */

#endif /* BSP_IRQ_H */
