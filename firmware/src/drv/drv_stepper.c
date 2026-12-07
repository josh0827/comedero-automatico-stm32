/**
 * @file    drv_stepper.c
 * @brief   Driver del A4988 con TIM2 en PWM modo 2.
 * @ingroup DRV_STEPPER
 *
 * Temporizador a 1 MHz (1 cuenta = 1 us). En cada periodo la salida STEP esta
 * baja hasta CCR3 y alta los ultimos STEP_PULSE_US: el pulso termina justo en
 * el desbordamiento. Asi, cuando la interrupcion de actualizacion para el
 * temporizador tras el ultimo paso, el siguiente pulso aun no ha empezado.
 *
 * ARR y CCR3 van con precarga: lo que se escribe en la interrupcion del paso
 * n se aplica en el periodo n + 1, sin cortar el pulso en curso.
 */
#include "drv_stepper.h"
#include "bsp_pins.h"
#include "bsp_irq.h"

#define STEP_TIMER_HZ      1000000u   /* 1 cuenta = 1 us */
#define STEP_PULSE_US      4u         /* A4988: minimo 1 us en alto */
#define STEP_MIN_SPS       20u        /* 50 ms por paso: mas lento no tiene uso aqui */
#define STEP_MAX_SPS       20000u     /* 50 us de periodo, de sobra para el A4988 */

static TIM_HandleTypeDef htim_step;

static volatile uint32_t s_total;     /* pasos del movimiento en curso */
static volatile uint32_t s_done;      /* pasos ya completados */
static volatile bool     s_busy;      /* hay un movimiento en marcha */
static uint32_t s_start_sps = 400u;   /* perfil por defecto, lo cambia la aplicacion */
static uint32_t s_max_sps   = 1600u;
static uint32_t s_accel_sps = 8u;

static void DRV_Stepper_LoadPeriod(uint32_t sps);

/* Configura STEP como salida de TIM2_CH3 y DIR/EN como GPIO, con el driver apagado. */
void DRV_Stepper_Init(void)
{
    GPIO_InitTypeDef   gpio = {0};
    TIM_OC_InitTypeDef oc   = {0};

    HAL_GPIO_WritePin(BSP_EN_PORT, BSP_EN_PIN, GPIO_PIN_SET);        /* EN alto = bobinas sin corriente */
    gpio.Pin   = BSP_EN_PIN;
    gpio.Mode  = GPIO_MODE_OUTPUT_PP;
    gpio.Pull  = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(BSP_EN_PORT, &gpio);

    HAL_GPIO_WritePin(BSP_DIR_PORT, BSP_DIR_PIN, GPIO_PIN_RESET);
    gpio.Pin = BSP_DIR_PIN;
    HAL_GPIO_Init(BSP_DIR_PORT, &gpio);

    gpio.Pin       = BSP_STEP_PIN;
    gpio.Mode      = GPIO_MODE_AF_PP;
    gpio.Speed     = GPIO_SPEED_FREQ_MEDIUM;
    gpio.Alternate = BSP_STEP_AF;
    HAL_GPIO_Init(BSP_STEP_PORT, &gpio);

    BSP_STEP_TIM_CLK_ENABLE();
    htim_step.Instance               = BSP_STEP_TIM;
    htim_step.Init.Prescaler         = (HAL_RCC_GetPCLK1Freq() / STEP_TIMER_HZ) - 1u;   /* 80 MHz / 80 */
    htim_step.Init.CounterMode       = TIM_COUNTERMODE_UP;
    htim_step.Init.Period            = 999u;
    htim_step.Init.ClockDivision     = TIM_CLOCKDIVISION_DIV1;
    htim_step.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE;
    (void)HAL_TIM_PWM_Init(&htim_step);

    oc.OCMode     = TIM_OCMODE_PWM2;               /* bajo mientras CNT < CCR3, alto despues */
    oc.Pulse      = 1000u;                         /* con CCR > ARR la salida queda baja */
    oc.OCPolarity = TIM_OCPOLARITY_HIGH;
    oc.OCFastMode = TIM_OCFAST_DISABLE;
    (void)HAL_TIM_PWM_ConfigChannel(&htim_step, &oc, BSP_STEP_TIM_CHANNEL);

    BSP_STEP_TIM->CR1  |= TIM_CR1_URS;             /* solo el desbordamiento genera interrupcion, no UG */
    BSP_STEP_TIM->CCER |= TIM_CCER_CC3E;           /* conecta OC3 al pin; el contador sigue parado */
    BSP_STEP_TIM->DIER |= TIM_DIER_UIE;
    HAL_NVIC_SetPriority(BSP_STEP_TIM_IRQn, BSP_IRQ_PRIO_STEPPER, 0);
    HAL_NVIC_EnableIRQ(BSP_STEP_TIM_IRQn);
}

/* Cambia el perfil de velocidad; se aplica en el siguiente movimiento. */
void DRV_Stepper_SetProfile(uint32_t start_sps, uint32_t max_sps, uint32_t accel_sps)
{
    if (start_sps < STEP_MIN_SPS) { start_sps = STEP_MIN_SPS; }
    if (max_sps > STEP_MAX_SPS)   { max_sps = STEP_MAX_SPS; }
    if (max_sps < start_sps)      { max_sps = start_sps; }
    s_start_sps = start_sps;
    s_max_sps   = max_sps;
    s_accel_sps = accel_sps;
}

/* Activa (EN bajo) o libera (EN alto) las bobinas del motor. */
void DRV_Stepper_Enable(bool on)
{
    HAL_GPIO_WritePin(BSP_EN_PORT, BSP_EN_PIN, on ? GPIO_PIN_RESET : GPIO_PIN_SET);
}

/* Arranca un movimiento de 'steps' pasos y vuelve sin esperar. */
bool DRV_Stepper_Move(int32_t steps)
{
    uint32_t total;

    if (s_busy)
    {
        return false;                                  /* uno a la vez */
    }
    if (steps == 0)
    {
        return true;
    }

    total = (steps > 0) ? (uint32_t)steps : (uint32_t)(-steps);
    HAL_GPIO_WritePin(BSP_DIR_PORT, BSP_DIR_PIN, (steps > 0) ? GPIO_PIN_SET : GPIO_PIN_RESET);

    s_total = total;
    s_done  = 0u;

    DRV_Stepper_LoadPeriod(DRV_Stepper_RateFor(0u, total, s_start_sps, s_max_sps, s_accel_sps));
    BSP_STEP_TIM->CNT = 0u;
    BSP_STEP_TIM->EGR = TIM_EGR_UG;                    /* pasa ARR/CCR3 de la precarga al registro activo */
    DRV_Stepper_LoadPeriod(DRV_Stepper_RateFor(1u, total, s_start_sps, s_max_sps, s_accel_sps));
    BSP_STEP_TIM->SR  = ~TIM_SR_UIF;                   /* por si UG dejo la bandera */
    s_busy = true;
    BSP_STEP_TIM->CR1 |= TIM_CR1_CEN;                  /* DIR lleva cientos de us estable antes del 1er pulso */
    return true;
}

/* true mientras el movimiento no ha terminado. */
bool DRV_Stepper_IsBusy(void)
{
    return s_busy;
}

/* Para el motor en seco. Con el contador en 0 la salida STEP queda baja. */
void DRV_Stepper_Stop(void)
{
    BSP_STEP_TIM->CR1 &= ~TIM_CR1_CEN;
    BSP_STEP_TIM->CNT  = 0u;
    s_busy = false;
}

/* Pasos completados en el ultimo movimiento. */
uint32_t DRV_Stepper_StepsDone(void)
{
    return s_done;
}

/** @brief Escribe en la precarga el periodo de un paso a 'sps' pasos/s. */
static void DRV_Stepper_LoadPeriod(uint32_t sps)
{
    uint32_t arr = (STEP_TIMER_HZ / sps) - 1u;

    BSP_STEP_TIM->ARR  = arr;
    BSP_STEP_TIM->CCR3 = arr + 1u - STEP_PULSE_US;     /* alto durante los ultimos STEP_PULSE_US */
}

/** @brief Fin de cada periodo = fin de un pulso de STEP. */
void TIM2_IRQHandler(void)
{
    if ((BSP_STEP_TIM->SR & TIM_SR_UIF) == 0u)
    {
        return;
    }
    BSP_STEP_TIM->SR = ~TIM_SR_UIF;                    /* rc_w0: solo borra UIF */

    s_done++;
    if (s_done >= s_total)
    {
        BSP_STEP_TIM->CR1 &= ~TIM_CR1_CEN;             /* CNT acaba de volver a 0: STEP esta bajo */
        s_busy = false;
    }
    else
    {
        DRV_Stepper_LoadPeriod(DRV_Stepper_RateFor(s_done + 1u, s_total, s_start_sps, s_max_sps, s_accel_sps));
    }
}
