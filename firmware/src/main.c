/**
 * @file    main.c
 * @brief   Comedero automatico de gatos: inicializacion y superloop.
 * @ingroup APP
 *
 * @details
 * Patron de la materia: BSP / DRV / APP + un solo tick (SysTick, 1 ms) + FSM.
 * main no tiene logica propia: arranca las capas de abajo hacia arriba y en
 * cada vuelta llama a la funcion Update de cada tarea con el mismo 'now'.
 * Ninguna Update espera: si no le toca, vuelve enseguida.
 *
 * Lo que trabaja por su cuenta, sin el superloop:
 * | Periferico | Trabajo                                        |
 * |------------|------------------------------------------------|
 * | TIM2       | pulsos de STEP y rampa del motor (IRQ por paso) |
 * | TIM3       | disparo y medida del HC-SR04 cada 60 ms         |
 * | I2C1       | envio de paginas a la OLED                      |
 * | USART2     | envio del registro y recepcion de la consola    |
 * | FLASH      | borrado y escritura de los ajustes              |
 * | IWDG       | reinicia el micro si el superloop se cuelga     |
 */
#include "stm32l4xx_hal.h"
#include "bsp.h"
#include "drv_buttons.h"
#include "drv_buzzer.h"
#include "drv_display7.h"
#include "drv_log.h"
#include "drv_oled.h"
#include "drv_rtc.h"
#include "drv_stepper.h"
#include "drv_store.h"
#include "drv_ultrasonic.h"
#include "app_config.h"
#include "app_version.h"
#include "app_cli.h"
#include "app_clock.h"
#include "app_feeder.h"
#include "app_level.h"
#include "app_schedule.h"
#include "app_settings.h"
#include "app_status.h"
#include "app_ui.h"

/**
 * @brief  Punto de entrada: inicializa las tres capas y entra en el superloop.
 * @return Nunca vuelve.
 */
int main(void)
{
    BSP_ResetCause_t cause;
    char cli_line[DRV_LOG_IN_MAX];         /* linea de la consola */

    /* Placa */
    BSP_Init();

    /* Drivers */
    DRV_Log_Init(CFG_LOG_BAUD);
    DRV_Buzzer_Init();
    DRV_Disp7_Init();
    DRV_Buttons_Init();
    DRV_Stepper_Init();
    DRV_Ultra_Init();
    DRV_RTC_Init();
    DRV_OLED_Init();
    DRV_Store_Init();

    /* Aplicacion */
    APP_Settings_Init();
    APP_Clock_Init();
    APP_Level_Init();
    APP_Feeder_Init();
    APP_Schedule_Init();
    APP_Status_Init();
    APP_UI_Init();

    cause = BSP_GetResetCause();
    DRV_Log_Printf("\r\nComedero v%s (compilado %s %s)\r\n", FW_VERSION_STRING, __DATE__, __TIME__);
    DRV_Log_Printf("Ultimo reinicio: %s\r\n", BSP_ResetCauseText(cause));
    if (cause == BSP_RESET_IWDG)
    {
        DRV_Log_Printf("AVISO: el watchdog reinicio el micro; el superloop estuvo colgado\r\n");
    }
    DRV_Log_Printf("Comedero listo. Ajustes %s.\r\n",
                   APP_Settings_LoadedFromFlash() ? "leidos de la flash" : "de fabrica");
    /* La HAL calcula estas frecuencias leyendo los registros del RCC. */
    DRV_Log_Printf("Reloj: SYSCLK %lu Hz, PCLK1 %lu Hz, PCLK2 %lu Hz\r\n",
                   (unsigned long)HAL_RCC_GetSysClockFreq(),
                   (unsigned long)HAL_RCC_GetPCLK1Freq(),
                   (unsigned long)HAL_RCC_GetPCLK2Freq());
    DRV_Log_Printf("Consola: escribe 'ayuda' y Enter\r\n");

    /* El watchdog arranca al final: la inicializacion no cuenta como vuelta. */
    BSP_Watchdog_Start(CFG_WATCHDOG_TIMEOUT_MS);

    while (1)
    {
        uint32_t now = BSP_GetTick();       /* un solo instante para toda la vuelta */

        BSP_Instr_High();                   /* vuelta del superloop en el analizador */

        /* Drivers: avanzan sus FSM */
        DRV_RTC_Update(now);
        DRV_Buttons_Update(now);
        DRV_Buzzer_Update(now);
        DRV_Disp7_Update(now);
        DRV_OLED_Update(now);
        DRV_Store_Update(now);
        DRV_Log_Update();

        /* Aplicacion */
        if (DRV_Log_ReadLine(cli_line, sizeof cli_line))
        {
            APP_Cli_Execute(cli_line);      /* una orden completa de la consola */
        }
        APP_Clock_Update(now);
        APP_Level_Update(now);
        APP_Schedule_Update(now);
        APP_Feeder_Update(now);
        APP_UI_Update(now);
        APP_Status_Update(now);
        APP_Settings_Update(now);

#if defined(PRUEBA_WATCHDOG) && (PRUEBA_WATCHDOG == 1)
        /* Inyeccion de fallo, solo en el entorno prueba_watchdog: a los 10 s el
           superloop se cuelga a proposito. El IWDG debe reiniciar el micro en
           ~1 s y el siguiente arranque debe decir "Ultimo reinicio: WATCHDOG". */
        if (now >= 10000u)
        {
            DRV_Log_Printf("PRUEBA: superloop colgado a proposito; el watchdog debe reiniciar\r\n");
            for (;;)
            {
                DRV_Log_Update();           /* deja salir el mensaje, sin refrescar el watchdog */
            }
        }
#endif

        BSP_Watchdog_Kick();                /* la vuelta termino: el superloop sigue vivo */
        BSP_Instr_Low();
    }
}
