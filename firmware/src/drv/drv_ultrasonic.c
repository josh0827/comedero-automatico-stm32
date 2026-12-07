/**
 * @file    drv_ultrasonic.c
 * @brief   HC-SR04 sobre TIM3: CH2 = TRIG (PWM), CH1 = ECHO (captura en ambos flancos).
 * @ingroup DRV_ULTRA
 *
 * Linea de tiempo de un periodo de 60 ms:
 *   CNT 0..10 us   TRIG en alto (PWM modo 1, CCR2 = 10)
 *   ~0,5 ms        sube ECHO  -> captura, el pin lee 1: es el flanco de subida
 *   hasta 38 ms    baja ECHO  -> captura, el pin lee 0: es el de bajada
 *   60 ms          desbordamiento -> se publica (bajada - subida) y se reinicia
 * El eco mas largo del HC-SR04 (38 ms sin obstaculo) cabe en el periodo, asi
 * que los dos flancos caen siempre dentro del mismo ciclo del contador.
 */
#include "drv_ultrasonic.h"
#include "bsp_pins.h"
#include "bsp_irq.h"

#define ULTRA_TIMER_HZ     1000000u                         /* 1 cuenta = 1 us */
#define ULTRA_PERIOD_US    (DRV_ULTRA_PERIOD_MS * 1000u)    /* 60000 cuentas: cabe en 16 bits */
#define ULTRA_TRIG_US      10u                              /* pulso minimo de disparo */
#define ULTRA_ECHO_FILTER  3u                               /* filtro digital de 8 muestras a 80 MHz */
#define SOUND_MM_PER_MS    343u                             /* 343 m/s a 20 C */

static TIM_HandleTypeDef htim_ultra;

static volatile uint16_t s_rise;            /* captura del flanco de subida */
static volatile bool     s_has_rise;
static volatile bool     s_has_fall;
static volatile uint16_t s_fall;
static volatile uint32_t s_echo_us;         /* ultima medida publicada */
static volatile DRV_Ultra_Status_t s_status = DRV_ULTRA_NONE;
static volatile uint32_t s_seq;             /* cuenta de periodos publicados */
static uint32_t s_seq_read;                 /* ultimo periodo entregado a la aplicacion */

/* Configura pines y TIM3, y arranca la medida continua. */
void DRV_Ultra_Init(void)
{
    GPIO_InitTypeDef   gpio = {0};
    TIM_OC_InitTypeDef oc   = {0};
    TIM_IC_InitTypeDef ic   = {0};

    gpio.Pin       = BSP_TRIG_PIN;
    gpio.Mode      = GPIO_MODE_AF_PP;
    gpio.Pull      = GPIO_NOPULL;
    gpio.Speed     = GPIO_SPEED_FREQ_LOW;
    gpio.Alternate = BSP_TRIG_AF;
    HAL_GPIO_Init(BSP_TRIG_PORT, &gpio);

    gpio.Pin       = BSP_ECHO_PIN;
    gpio.Mode      = GPIO_MODE_AF_PP;                       /* entrada de captura */
    gpio.Pull      = GPIO_PULLDOWN;                         /* sin sensor, ECHO queda en 0 */
    gpio.Alternate = BSP_ECHO_AF;
    HAL_GPIO_Init(BSP_ECHO_PORT, &gpio);

    BSP_ULTRA_TIM_CLK_ENABLE();
    htim_ultra.Instance               = BSP_ULTRA_TIM;
    htim_ultra.Init.Prescaler         = (HAL_RCC_GetPCLK1Freq() / ULTRA_TIMER_HZ) - 1u;
    htim_ultra.Init.CounterMode       = TIM_COUNTERMODE_UP;
    htim_ultra.Init.Period            = ULTRA_PERIOD_US - 1u;
    htim_ultra.Init.ClockDivision     = TIM_CLOCKDIVISION_DIV1;
    htim_ultra.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE;
    (void)HAL_TIM_PWM_Init(&htim_ultra);
    (void)HAL_TIM_IC_Init(&htim_ultra);

    oc.OCMode     = TIM_OCMODE_PWM1;                        /* alto mientras CNT < CCR2 */
    oc.Pulse      = ULTRA_TRIG_US;
    oc.OCPolarity = TIM_OCPOLARITY_HIGH;
    oc.OCFastMode = TIM_OCFAST_DISABLE;
    (void)HAL_TIM_PWM_ConfigChannel(&htim_ultra, &oc, TIM_CHANNEL_2);

    ic.ICPolarity  = TIM_INPUTCHANNELPOLARITY_BOTHEDGE;
    ic.ICSelection = TIM_ICSELECTION_DIRECTTI;
    ic.ICPrescaler = TIM_ICPSC_DIV1;
    ic.ICFilter    = ULTRA_ECHO_FILTER;
    (void)HAL_TIM_IC_ConfigChannel(&htim_ultra, &ic, TIM_CHANNEL_1);

    BSP_ULTRA_TIM->CR1  |= TIM_CR1_URS;
    BSP_ULTRA_TIM->CCER |= TIM_CCER_CC1E | TIM_CCER_CC2E;   /* captura y salida de disparo */
    BSP_ULTRA_TIM->SR    = 0u;
    BSP_ULTRA_TIM->DIER |= TIM_DIER_CC1IE | TIM_DIER_UIE;
    HAL_NVIC_SetPriority(BSP_ULTRA_TIM_IRQn, BSP_IRQ_PRIO_ULTRA, 0);
    HAL_NVIC_EnableIRQ(BSP_ULTRA_TIM_IRQn);
    BSP_ULTRA_TIM->CR1  |= TIM_CR1_CEN;
}

/* Devuelve la ultima muestra si llego una nueva desde la llamada anterior. */
DRV_Ultra_Status_t DRV_Ultra_GetSample(uint16_t *mm)
{
    uint32_t primask = __get_PRIMASK();                     /* seccion critica corta: 3 lecturas */
    uint32_t seq, echo_us;
    DRV_Ultra_Status_t status;

    __disable_irq();
    seq     = s_seq;
    echo_us = s_echo_us;
    status  = s_status;
    __set_PRIMASK(primask);

    if (seq == s_seq_read)
    {
        return DRV_ULTRA_NONE;
    }
    s_seq_read = seq;
    if ((status == DRV_ULTRA_OK) && (mm != 0))
    {
        *mm = DRV_Ultra_UsToMm(echo_us);
    }
    return status;
}

/* Ida y vuelta del sonido: d = t * v / 2. */
uint16_t DRV_Ultra_UsToMm(uint32_t echo_us)
{
    return (uint16_t)((echo_us * SOUND_MM_PER_MS) / 2000u);
}

/** @brief Capturas de ECHO y fin de periodo. */
void TIM3_IRQHandler(void)
{
    uint32_t sr = BSP_ULTRA_TIM->SR;

    if ((sr & TIM_SR_CC1IF) != 0u)
    {
        uint16_t capture = (uint16_t)BSP_ULTRA_TIM->CCR1;   /* leer CCR1 borra CC1IF */

        if ((BSP_ECHO_PORT->IDR & BSP_ECHO_PIN) != 0u)      /* el pin ya esta alto: fue la subida */
        {
            s_rise     = capture;
            s_has_rise = true;
            s_has_fall = false;
        }
        else if (s_has_rise)                                /* bajada despues de una subida */
        {
            s_fall     = capture;
            s_has_fall = true;
        }
        BSP_ULTRA_TIM->SR = ~TIM_SR_CC1OF;                  /* sobrecaptura: se ignora */
    }

    if ((sr & TIM_SR_UIF) != 0u)
    {
        BSP_ULTRA_TIM->SR = ~TIM_SR_UIF;
        if (s_has_rise && s_has_fall && (s_fall > s_rise))
        {
            s_echo_us = (uint32_t)(s_fall - s_rise);
            s_status  = DRV_ULTRA_OK;
        }
        else
        {
            s_status = DRV_ULTRA_NO_ECHO;
        }
        s_has_rise = false;
        s_has_fall = false;
        s_seq++;
    }
}
