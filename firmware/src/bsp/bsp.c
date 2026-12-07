/**
 * @file    bsp.c
 * @brief   Capa BSP: reloj, SysTick y E/S simples del Multi Function Shield.
 * @ingroup BSP_CORE
 */
#include "bsp.h"
#include "bsp_pins.h"
#include "bsp_irq.h"

/* Puerto y pin de cada LED y boton, en el orden de los enum de bsp.h. */
static GPIO_TypeDef *const led_port[BSP_LED_COUNT] = { BSP_LED1_PORT, BSP_LED2_PORT, BSP_LED3_PORT, BSP_LED4_PORT };
static const uint16_t      led_pin[BSP_LED_COUNT]  = { BSP_LED1_PIN,  BSP_LED2_PIN,  BSP_LED3_PIN,  BSP_LED4_PIN  };
static GPIO_TypeDef *const btn_port[BSP_BTN_COUNT] = { BSP_BTN1_PORT, BSP_BTN2_PORT, BSP_BTN3_PORT };
static const uint16_t      btn_pin[BSP_BTN_COUNT]  = { BSP_BTN1_PIN,  BSP_BTN2_PIN,  BSP_BTN3_PIN  };

#define BSP_IWDG_TICKS_PER_MS   1u          /* LSI 32 kHz / prescaler 32 = 1 kHz */
#define BSP_IWDG_RELOAD_MAX     0x0FFFu     /* recarga de 12 bits */

static uint32_t           s_reset_flags;    /* copia de RCC_CSR tomada al arrancar */
static IWDG_HandleTypeDef s_iwdg;
static bool               s_iwdg_running;

static void BSP_Clock_Init(void);
static void BSP_Gpio_Init(void);
static void BSP_Gpio_Output(GPIO_TypeDef *port, uint16_t pin, GPIO_PinState idle, uint32_t speed);

/* Arranca la HAL, sube el reloj a 80 MHz y deja el shield en reposo. */
void BSP_Init(void)
{
    s_reset_flags = RCC->CSR;   /* causa del reinicio, antes de borrar las banderas */
    __HAL_RCC_CLEAR_RESET_FLAGS();

    HAL_Init();                 /* SysTick a 1 ms con el MSI de 4 MHz */
    BSP_Gpio_Init();            /* primero el zumbador callado y los LED apagados */
    BSP_Clock_Init();           /* MSI 4 MHz -> PLL -> 80 MHz; HAL rehace el SysTick */
}

/* Decide la causa con mas prioridad: un encendido tambien marca PINRSTF, por eso BOR va antes. */
BSP_ResetCause_t BSP_GetResetCause(void)
{
    if ((s_reset_flags & RCC_CSR_IWDGRSTF) != 0u) { return BSP_RESET_IWDG; }
    if ((s_reset_flags & RCC_CSR_WWDGRSTF) != 0u) { return BSP_RESET_WWDG; }
    if ((s_reset_flags & RCC_CSR_SFTRSTF)  != 0u) { return BSP_RESET_SOFTWARE; }
    if ((s_reset_flags & RCC_CSR_LPWRRSTF) != 0u) { return BSP_RESET_LOW_POWER; }
    if ((s_reset_flags & RCC_CSR_BORRSTF)  != 0u) { return BSP_RESET_POWER; }
    if ((s_reset_flags & RCC_CSR_PINRSTF)  != 0u) { return BSP_RESET_PIN; }
    return BSP_RESET_OTHER;
}

/* Texto de cada causa, en el orden del enum. */
const char *BSP_ResetCauseText(BSP_ResetCause_t cause)
{
    static const char *const text[] =
    {
        "encendido", "pin NRST", "software", "WATCHDOG", "watchdog de ventana", "bajo consumo", "otra"
    };

    return ((uint32_t)cause < (sizeof text / sizeof text[0])) ? text[cause] : "otra";
}

/* IWDG con LSI / 32: 'timeout_ms' cuentas de 1 ms. Congelado mientras el depurador detiene el nucleo. */
void BSP_Watchdog_Start(uint32_t timeout_ms)
{
    uint32_t reload = timeout_ms * BSP_IWDG_TICKS_PER_MS;

    if (reload == 0u)
    {
        reload = 1u;
    }
    if (reload > (BSP_IWDG_RELOAD_MAX + 1u))
    {
        reload = BSP_IWDG_RELOAD_MAX + 1u;
    }
    __HAL_DBGMCU_FREEZE_IWDG();
    s_iwdg.Instance       = IWDG;
    s_iwdg.Init.Prescaler = IWDG_PRESCALER_32;
    s_iwdg.Init.Reload    = reload - 1u;                    /* cuenta de RLR a 0: RLR + 1 periodos */
    s_iwdg.Init.Window    = IWDG_WINDOW_DISABLE;
    (void)HAL_IWDG_Init(&s_iwdg);   /* la HAL lo arranca (KR = 0xCCCC) antes de esperar a SR */
    s_iwdg_running = true;          /* aunque la espera venza, el IWDG ya cuenta: hay que refrescarlo */
}

/* Refresco del IWDG (escribe 0xAAAA en KR). */
void BSP_Watchdog_Kick(void)
{
    if (s_iwdg_running)
    {
        (void)HAL_IWDG_Refresh(&s_iwdg);
    }
}

/* Milisegundos desde el arranque. Se compara siempre restando sin signo. */
uint32_t BSP_GetTick(void)
{
    return HAL_GetTick();
}

/* Enciende o apaga un LED del shield (activo en bajo). */
void BSP_Led_Set(BSP_Led_t led, bool on)
{
    if (led >= BSP_LED_COUNT)
    {
        return;
    }
    led_port[led]->BSRR = on ? ((uint32_t)led_pin[led] << 16) : led_pin[led];  /* bajo = encendido */
}

/* Suena o calla el zumbador del shield (activo en bajo). */
void BSP_Buzzer_Set(bool on)
{
    BSP_BUZZER_PORT->BSRR = on ? ((uint32_t)BSP_BUZZER_PIN << 16) : BSP_BUZZER_PIN;
}

/* Lectura cruda de un boton: true mientras esta pulsado (el pin lee 0). */
bool BSP_Button_IsPressed(BSP_Button_t btn)
{
    if (btn >= BSP_BTN_COUNT)
    {
        return false;
    }
    return (btn_port[btn]->IDR & btn_pin[btn]) == 0u;
}

/* Pin de instrumentacion en alto. */
void BSP_Instr_High(void)
{
    INSTR_FSM_PORT->BSRR = INSTR_FSM_PIN;
}

/* Pin de instrumentacion en bajo. */
void BSP_Instr_Low(void)
{
    INSTR_FSM_PORT->BSRR = (uint32_t)INSTR_FSM_PIN << 16;
}

/* Base de tiempo de 1 ms: HAL_IncTick() incrementa la variable global uwTick. */
void SysTick_Handler(void)
{
    HAL_IncTick();
}

/* ------------------------------------------------------------------ */

/* MSI 4 MHz -> PLL (M=1, N=40, R=2) -> SYSCLK 80 MHz; APB1 y APB2 a 80 MHz.
   PLLP y PLLQ se rellenan aunque no se usen: con PLLQ = 0 la macro de la HAL
   pisa PLLR y el reloj queda en 20 MHz. Si el PLL no arranca, se sigue a 4 MHz. */
static void BSP_Clock_Init(void)
{
    RCC_OscInitTypeDef osc = {0};
    RCC_ClkInitTypeDef clk = {0};

    __HAL_RCC_PWR_CLK_ENABLE();                                     /* PWR: escalado de tension */
    if (HAL_PWREx_ControlVoltageScaling(PWR_REGULATOR_VOLTAGE_SCALE1) != HAL_OK)
    {
        return;                                                     /* sin rango 1 no se puede pasar de 26 MHz */
    }

    osc.OscillatorType      = RCC_OSCILLATORTYPE_MSI;
    osc.MSIState            = RCC_MSI_ON;
    osc.MSICalibrationValue = RCC_MSICALIBRATION_DEFAULT;
    osc.MSIClockRange       = RCC_MSIRANGE_6;                       /* 4 MHz */
    osc.PLL.PLLState        = RCC_PLL_ON;
    osc.PLL.PLLSource       = RCC_PLLSOURCE_MSI;
    osc.PLL.PLLM            = 1;
    osc.PLL.PLLN            = 40;                                   /* VCO = 160 MHz */
    osc.PLL.PLLP            = RCC_PLLP_DIV7;
    osc.PLL.PLLQ            = RCC_PLLQ_DIV2;
    osc.PLL.PLLR            = RCC_PLLR_DIV2;                        /* SYSCLK = 80 MHz */
    if (HAL_RCC_OscConfig(&osc) != HAL_OK)
    {
        return;
    }

    clk.ClockType      = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
    clk.SYSCLKSource   = RCC_SYSCLKSOURCE_PLLCLK;
    clk.AHBCLKDivider  = RCC_SYSCLK_DIV1;
    clk.APB1CLKDivider = RCC_HCLK_DIV1;                             /* TIM2, TIM3, I2C1, USART2 a 80 MHz */
    clk.APB2CLKDivider = RCC_HCLK_DIV1;
    (void)HAL_RCC_ClockConfig(&clk, FLASH_LATENCY_4);               /* 4 esperas a 80 MHz en rango 1 */
}

/** @brief LED apagados, zumbador callado, botones con pull-up, display e instrumento en reposo. */
static void BSP_Gpio_Init(void)
{
    GPIO_InitTypeDef gpio = {0};
    uint32_t i;

    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();
    INSTR_FSM_CLK_ENABLE();

    /* PB3 sale del reset como JTDO: hay que hacerlo salida en alto para que no suene. */
    BSP_Gpio_Output(BSP_BUZZER_PORT, BSP_BUZZER_PIN, GPIO_PIN_SET, GPIO_SPEED_FREQ_LOW);

    for (i = 0; i < BSP_LED_COUNT; i++)
    {
        BSP_Gpio_Output(led_port[i], led_pin[i], GPIO_PIN_SET, GPIO_SPEED_FREQ_LOW);   /* alto = apagado */
    }

    for (i = 0; i < BSP_BTN_COUNT; i++)
    {
        gpio.Pin   = btn_pin[i];
        gpio.Mode  = GPIO_MODE_INPUT;
        gpio.Pull  = GPIO_PULLUP;                                   /* el shield ya trae 10k; no estorba */
        gpio.Speed = GPIO_SPEED_FREQ_LOW;
        HAL_GPIO_Init(btn_port[i], &gpio);
    }

    BSP_Gpio_Output(BSP_DISP_LATCH_PORT, BSP_DISP_LATCH_PIN, GPIO_PIN_RESET, GPIO_SPEED_FREQ_MEDIUM);
    BSP_Gpio_Output(BSP_DISP_CLK_PORT,   BSP_DISP_CLK_PIN,   GPIO_PIN_RESET, GPIO_SPEED_FREQ_MEDIUM);
    BSP_Gpio_Output(BSP_DISP_DATA_PORT,  BSP_DISP_DATA_PIN,  GPIO_PIN_RESET, GPIO_SPEED_FREQ_MEDIUM);

    /* Flancos rapidos: el pulso del instrumento puede durar pocos microsegundos. */
    BSP_Gpio_Output(INSTR_FSM_PORT, INSTR_FSM_PIN, GPIO_PIN_RESET, GPIO_SPEED_FREQ_HIGH);
}

/** @brief Configura un pin como salida push-pull dejando antes el nivel de reposo. */
static void BSP_Gpio_Output(GPIO_TypeDef *port, uint16_t pin, GPIO_PinState idle, uint32_t speed)
{
    GPIO_InitTypeDef gpio = {0};

    HAL_GPIO_WritePin(port, pin, idle);     /* nivel de reposo antes de ser salida: sin pulso espurio */
    gpio.Pin   = pin;
    gpio.Mode  = GPIO_MODE_OUTPUT_PP;
    gpio.Pull  = GPIO_NOPULL;
    gpio.Speed = speed;
    HAL_GPIO_Init(port, &gpio);
}
