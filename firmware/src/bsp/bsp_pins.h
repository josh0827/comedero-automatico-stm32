/**
 * @file    bsp_pins.h
 * @brief   Mapa de pines del comedero sobre la NUCLEO-L476RG.
 *
 * @details
 * Unico archivo con nombres de puerto y pin. Para portar a otra placa
 * (por ejemplo la L432) se cambian solo estos defines.
 *
 * | Conector     | Pin  | Funcion                     | Nota                               |
 * |--------------|------|-----------------------------|------------------------------------|
 * | D13          | PA5  | LED D1 del shield (latido)  | activo en bajo (LD2 va al reves)   |
 * | D12          | PA6  | pin de instrumentacion      | tambien enciende LED D2            |
 * | D11          | PA7  | LED D3 (dispensando)        | activo en bajo                     |
 * | D10          | PB6  | LED D4 (tolva baja)         | activo en bajo                     |
 * | A1           | PA1  | boton S1                    | activo en bajo                     |
 * | A2           | PA4  | boton S2                    | activo en bajo                     |
 * | A3           | PB0  | boton S3                    | activo en bajo                     |
 * | D3           | PB3  | zumbador                    | activo en bajo                     |
 * | D4           | PB5  | 74HC595 latch               | display de 7 segmentos             |
 * | D7           | PA8  | 74HC595 reloj               |                                    |
 * | D8           | PA9  | 74HC595 dato                |                                    |
 * | D6, CN10-25  | PB10 | A4988 STEP                  | TIM2_CH3 (AF1)                     |
 * | A5, CN7-38   | PC0  | A4988 DIR                   |                                    |
 * | CN10-2       | PC8  | A4988 EN                    | activo en bajo                     |
 * | D9, CN10-19  | PC7  | HC-SR04 TRIG                | TIM3_CH2 (AF2)                     |
 * | D5, CN10-27  | PB4  | HC-SR04 ECHO                | TIM3_CH1 (AF2), por divisor        |
 * | CN10-3       | PB8  | OLED SCL                    | I2C1 (AF4)                         |
 * | CN10-5       | PB9  | OLED SDA                    | I2C1 (AF4)                         |
 * | (ST-LINK)    | PA2  | USART2 TX                   | registro por el COM virtual        |
 * | (ST-LINK)    | PA3  | USART2 RX                   | ordenes de la consola              |
 *
 * ECHO sale del HC-SR04 a 5 V: llega a PB4 por un divisor. En el montaje es
 * de 1 kOhm / 1 kOhm (2,5 V, se lee como 1); 1,8 kOhm / 3,3 kOhm (3,2 V)
 * tambien vale.
 *
 * D5, D6, D9 y A5 salen por la tira de 4 pines del shield; los mismos pines
 * estan en los conectores morpho (CN7 y CN10), que asoman tambien por debajo
 * de la placa. PC8, PB8 y PB9 solo se toman del morpho CN10.
 *
 * @defgroup BSP_PINS Mapa de pines
 * @ingroup  BSP
 * @{
 */
#ifndef BSP_PINS_H
#define BSP_PINS_H

#include "stm32l4xx_hal.h"

/** @name LED del shield (activos en bajo) */
/** @{ */
#define BSP_LED1_PORT          GPIOA            /**< LED D1 */
#define BSP_LED1_PIN           GPIO_PIN_5
#define BSP_LED2_PORT          GPIOA            /**< LED D2 */
#define BSP_LED2_PIN           GPIO_PIN_6
#define BSP_LED3_PORT          GPIOA            /**< LED D3 */
#define BSP_LED3_PIN           GPIO_PIN_7
#define BSP_LED4_PORT          GPIOB            /**< LED D4 */
#define BSP_LED4_PIN           GPIO_PIN_6
/** @} */

/** @name Botones del shield (activos en bajo) */
/** @{ */
#define BSP_BTN1_PORT          GPIOA            /**< S1 */
#define BSP_BTN1_PIN           GPIO_PIN_1
#define BSP_BTN2_PORT          GPIOA            /**< S2 */
#define BSP_BTN2_PIN           GPIO_PIN_4
#define BSP_BTN3_PORT          GPIOB            /**< S3 */
#define BSP_BTN3_PIN           GPIO_PIN_0
/** @} */

/** @name Zumbador del shield (activo en bajo) */
/** @{ */
#define BSP_BUZZER_PORT        GPIOB            /**< PB3: tras el reset es JTDO, se reconfigura en BSP_Init() */
#define BSP_BUZZER_PIN         GPIO_PIN_3
/** @} */

/** @name Display de 7 segmentos (2 x 74HC595) */
/** @{ */
#define BSP_DISP_LATCH_PORT    GPIOB            /**< latch (RCLK) */
#define BSP_DISP_LATCH_PIN     GPIO_PIN_5
#define BSP_DISP_CLK_PORT      GPIOA            /**< reloj de desplazamiento (SRCLK) */
#define BSP_DISP_CLK_PIN       GPIO_PIN_8
#define BSP_DISP_DATA_PORT     GPIOA            /**< dato serie (SER) */
#define BSP_DISP_DATA_PIN      GPIO_PIN_9
/** @} */

/** @name Pin de instrumentacion
 *  Sube al entrar en el superloop y baja al salir: en el analizador se ve
 *  cuanto dura una vuelta y cada cuanto se repite. */
/** @{ */
#define INSTR_FSM_PORT         GPIOA            /**< PA6 = D12 */
#define INSTR_FSM_PIN          GPIO_PIN_6
#define INSTR_FSM_CLK_ENABLE() __HAL_RCC_GPIOA_CLK_ENABLE()
/** @} */

/** @name Driver A4988 del NEMA 17 */
/** @{ */
#define BSP_STEP_PORT          GPIOB            /**< STEP: salida OC3 de TIM2 */
#define BSP_STEP_PIN           GPIO_PIN_10
#define BSP_STEP_AF            GPIO_AF1_TIM2
#define BSP_STEP_TIM           TIM2             /**< timer de 32 bits que genera los pasos */
#define BSP_STEP_TIM_CHANNEL   TIM_CHANNEL_3
#define BSP_STEP_TIM_IRQn      TIM2_IRQn
#define BSP_STEP_TIM_CLK_ENABLE() __HAL_RCC_TIM2_CLK_ENABLE()

#define BSP_DIR_PORT           GPIOC            /**< DIR: sentido de giro */
#define BSP_DIR_PIN            GPIO_PIN_0
#define BSP_EN_PORT            GPIOC            /**< ENABLE del A4988, activo en bajo */
#define BSP_EN_PIN             GPIO_PIN_8
/** @} */

/** @name Ultrasonido HC-SR04 */
/** @{ */
#define BSP_TRIG_PORT          GPIOC            /**< TRIG: salida OC2 de TIM3 */
#define BSP_TRIG_PIN           GPIO_PIN_7
#define BSP_TRIG_AF            GPIO_AF2_TIM3
#define BSP_ECHO_PORT          GPIOB            /**< ECHO: entrada de captura IC1 de TIM3 */
#define BSP_ECHO_PIN           GPIO_PIN_4
#define BSP_ECHO_AF            GPIO_AF2_TIM3
#define BSP_ULTRA_TIM          TIM3             /**< timer de 16 bits que dispara y mide */
#define BSP_ULTRA_TIM_IRQn     TIM3_IRQn
#define BSP_ULTRA_TIM_CLK_ENABLE() __HAL_RCC_TIM3_CLK_ENABLE()
/** @} */

/** @name Pantalla OLED por I2C1 */
/** @{ */
#define BSP_OLED_SCL_PORT      GPIOB            /**< SCL */
#define BSP_OLED_SCL_PIN       GPIO_PIN_8
#define BSP_OLED_SDA_PORT      GPIOB            /**< SDA */
#define BSP_OLED_SDA_PIN       GPIO_PIN_9
#define BSP_OLED_AF            GPIO_AF4_I2C1
#define BSP_OLED_I2C           I2C1
#define BSP_OLED_I2C_EV_IRQn   I2C1_EV_IRQn
#define BSP_OLED_I2C_ER_IRQn   I2C1_ER_IRQn
#define BSP_OLED_I2C_CLK_ENABLE() __HAL_RCC_I2C1_CLK_ENABLE()
/** @} */

/** @name Puerto COM virtual del ST-LINK */
/** @{ */
#define BSP_LOG_TX_PORT        GPIOA            /**< USART2 TX */
#define BSP_LOG_TX_PIN         GPIO_PIN_2
#define BSP_LOG_RX_PORT        GPIOA            /**< USART2 RX */
#define BSP_LOG_RX_PIN         GPIO_PIN_3
#define BSP_LOG_AF             GPIO_AF7_USART2
#define BSP_LOG_UART           USART2
#define BSP_LOG_UART_IRQn      USART2_IRQn
#define BSP_LOG_UART_CLK_ENABLE() __HAL_RCC_USART2_CLK_ENABLE()
/** @} */

/** @name Prioridades de interrupcion
 *  Menor numero = mas prioridad. Los pasos del motor van primero porque
 *  un retraso ahi se oye; el resto tolera algunos microsegundos.
 *  SysTick queda en la prioridad mas baja (15) que le da la HAL. */
/** @{ */
#define BSP_IRQ_PRIO_STEPPER   1u               /**< TIM2: un paso tarde se oye */
#define BSP_IRQ_PRIO_ULTRA     2u               /**< TIM3: capturas del eco */
#define BSP_IRQ_PRIO_I2C       3u               /**< I2C1: paginas de la OLED */
#define BSP_IRQ_PRIO_UART      4u               /**< USART2: registro */
#define BSP_IRQ_PRIO_FLASH     5u               /**< FLASH: fin de borrado y programacion */
/** @} */

/** @} */

#endif /* BSP_PINS_H */
