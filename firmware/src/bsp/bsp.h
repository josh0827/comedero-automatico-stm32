/**
 * @file    bsp.h
 * @brief   Capa BSP: reloj del sistema, base de tiempo y E/S simples del shield.
 *
 * @details
 * Las capas de arriba nunca tocan un pin directamente: piden "LED 3" o
 * "boton 2" y esta capa sabe en que puerto esta y si es activo en bajo.
 * Los puertos y pines viven en bsp_pins.h, el unico archivo que cambia al
 * portar el firmware a otra placa.
 *
 * @defgroup BSP_CORE Reloj, tick y E/S del shield
 * @ingroup  BSP
 * @{
 */
#ifndef BSP_H
#define BSP_H

#include <stdbool.h>
#include <stdint.h>

/** @brief LED del Multi Function Shield (todos activos en bajo). */
typedef enum
{
    BSP_LED_1 = 0,   /**< D1, PA5: latido del superloop */
    BSP_LED_2,       /**< D2, PA6 (compartido con el pin de instrumentacion) */
    BSP_LED_3,       /**< D3, PA7: dosificador trabajando */
    BSP_LED_4,       /**< D4, PB6: tolva baja o sensor sin lectura */
    BSP_LED_COUNT    /**< numero de LED; no es un LED */
} BSP_Led_t;

/** @brief Botones del Multi Function Shield (activos en bajo, con pull-up). */
typedef enum
{
    BSP_BTN_S1 = 0,  /**< PA1: OK (corto) y atras (largo) */
    BSP_BTN_S2,      /**< PA4: bajar / restar */
    BSP_BTN_S3,      /**< PB0: subir / sumar */
    BSP_BTN_COUNT    /**< numero de botones; no es un boton */
} BSP_Button_t;

/** @brief Causa del ultimo reinicio, leida de RCC_CSR en BSP_Init(). */
typedef enum
{
    BSP_RESET_POWER = 0,   /**< encendido o caida de tension (BOR) */
    BSP_RESET_PIN,         /**< pin NRST: boton de reset o el ST-LINK al grabar */
    BSP_RESET_SOFTWARE,    /**< NVIC_SystemReset(), tambien el que pide el depurador */
    BSP_RESET_IWDG,        /**< vencio el watchdog independiente: el superloop se colgo */
    BSP_RESET_WWDG,        /**< watchdog de ventana (este firmware no lo usa) */
    BSP_RESET_LOW_POWER,   /**< entrada ilegal en modo de bajo consumo */
    BSP_RESET_OTHER        /**< carga de option bytes, firewall o sin bandera */
} BSP_ResetCause_t;

/**
 * @brief  Arranca la HAL, sube el reloj a 80 MHz y deja el shield en reposo.
 *
 * Orden: HAL_Init() (SysTick a 1 ms con el MSI de 4 MHz), GPIO del shield
 * (zumbador callado y LED apagados antes que nada) y reloj MSI 4 MHz -> PLL
 * -> 80 MHz. La HAL rehace el SysTick para la nueva frecuencia.
 *
 * @note   Debe ser lo primero en main(): los drivers calculan sus divisores
 *         con HAL_RCC_GetPCLK1Freq() y necesitan el reloj definitivo.
 * @note   Si el PLL no arranca, el sistema sigue a 4 MHz (los drivers se
 *         adaptan porque leen la frecuencia real del RCC).
 */
void     BSP_Init(void);

/**
 * @brief  Milisegundos desde el arranque (SysTick).
 * @return Contador de 32 bits sin signo; desborda a los ~49,7 dias.
 * @note   Comparar siempre restando sin signo: `(uint32_t)(now - t0) >= T`.
 *         Asi la comparacion sigue siendo correcta tras el desborde.
 */
uint32_t BSP_GetTick(void);

/**
 * @brief  Enciende o apaga un LED del shield.
 * @param[in] led  LED a cambiar; los valores fuera de rango se ignoran.
 * @param[in] on   true = encendido (el pin baja), false = apagado.
 * @note   Escritura atomica por BSRR; se puede llamar desde cualquier contexto.
 */
void     BSP_Led_Set(BSP_Led_t led, bool on);

/**
 * @brief  Hace sonar o calla el zumbador activo del shield (PB3, activo en bajo).
 * @param[in] on  true = suena.
 */
void     BSP_Buzzer_Set(bool on);

/**
 * @brief  Lectura cruda de un boton, sin antirrebote.
 * @param[in] btn  Boton a leer.
 * @return true mientras el boton esta pulsado (el pin lee 0); false si
 *         @p btn esta fuera de rango.
 * @see    DRV_Buttons_Update() para el antirrebote y los eventos.
 */
bool     BSP_Button_IsPressed(BSP_Button_t btn);

/**
 * @brief  Pone en alto el pin de instrumentacion (PA6, D12).
 * @note   main() lo sube al empezar cada vuelta del superloop y lo baja al
 *         terminarla: en el analizador logico se ve la duracion de una vuelta.
 */
void     BSP_Instr_High(void);

/** @brief Pone en bajo el pin de instrumentacion (PA6, D12). @see BSP_Instr_High() */
void     BSP_Instr_Low(void);

/**
 * @brief  Causa del ultimo reinicio.
 * @return La causa con mas prioridad entre las banderas de RCC_CSR que
 *         BSP_Init() guardo antes de borrarlas (watchdog > software > encendido > pin).
 */
BSP_ResetCause_t BSP_GetResetCause(void);

/**
 * @brief  Texto corto de una causa de reinicio, para el registro.
 * @param[in] cause  Causa devuelta por BSP_GetResetCause().
 * @return Cadena constante en espanol, sin tildes.
 */
const char *BSP_ResetCauseText(BSP_ResetCause_t cause);

/**
 * @brief  Arranca el watchdog independiente (IWDG) con el LSI de 32 kHz.
 *
 * Prescaler 32: una cuenta por milisegundo. Si nadie llama a
 * BSP_Watchdog_Kick() en @p timeout_ms, el micro se reinicia y en el
 * siguiente arranque BSP_GetResetCause() devuelve BSP_RESET_IWDG.
 *
 * @param[in] timeout_ms  Tiempo maximo sin refresco, 1..4096 ms. El LSI
 *                        varia entre 29,5 y 34 kHz: el tiempo real puede
 *                        desviarse hasta un 8 %.
 * @warning Una vez arrancado no se puede parar hasta el siguiente reset.
 * @note   Se congela mientras el depurador detiene el nucleo (DBGMCU), asi
 *         que un punto de ruptura no provoca un reinicio.
 * @note   La HAL espera a que el IWDG acepte el prescaler y la recarga
 *         (unos pocos ciclos del LSI, menos de 1 ms). Se llama una vez, antes
 *         del superloop.
 */
void BSP_Watchdog_Start(uint32_t timeout_ms);

/**
 * @brief  Refresca el watchdog. main() lo llama al final de cada vuelta del superloop.
 * @note   Sin efecto si el watchdog no se arranco.
 */
void BSP_Watchdog_Kick(void);

/** @} */

#endif /* BSP_H */
