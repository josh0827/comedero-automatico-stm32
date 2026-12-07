/**
 * @file    drv_rtc.c
 * @brief   RTC del STM32L476 con arranque no bloqueante del LSE.
 * @ingroup DRV_RTC
 *
 *   Init: RTC ya en marcha (reset en caliente) --------------------> READY
 *         si no: enciende LSE ------------------------------------> WAIT_LSE
 *   WAIT_LSE: LSERDY ------------------> CONFIGURA (LSE) ---------> READY
 *             3 s sin LSERDY -> enciende LSI ---------------------> WAIT_LSI
 *   WAIT_LSI: LSIRDY ------------------> CONFIGURA (LSI) ---------> READY
 *
 * El registro de respaldo DR0 guarda una firma cuando el usuario ajusta la
 * hora; sobrevive al reset pero no a un corte de alimentacion.
 */
#include "drv_rtc.h"
#include "bsp_pins.h"

#define RTC_LSE_TIMEOUT_MS   3000u
#define RTC_TIME_MAGIC       0xCA7Fu        /* firma en DR0: "la hora es valida" */
#define RTC_LSE_ASYNC_PREDIV 127u           /* 32768 / (127+1) / (255+1) = 1 Hz */
#define RTC_LSE_SYNC_PREDIV  255u
#define RTC_LSI_ASYNC_PREDIV 127u           /* 32000 / (127+1) / (249+1) = 1 Hz */
#define RTC_LSI_SYNC_PREDIV  249u

typedef enum
{
    RTC_ST_WAIT_LSE = 0,
    RTC_ST_WAIT_LSI,
    RTC_ST_READY
} RtcState_t;

static RTC_HandleTypeDef hrtc;
static RtcState_t s_state;
static uint32_t   s_t0;
static bool       s_precise;
static bool       s_time_valid;

static void DRV_RTC_Configure(uint32_t source);
static void DRV_RTC_FillHandle(uint32_t async_prediv, uint32_t sync_prediv);

/* Si el RTC ya cuenta (reset con la placa alimentada) lo reutiliza; si no, enciende el LSE. */
void DRV_RTC_Init(void)
{
    __HAL_RCC_PWR_CLK_ENABLE();
    HAL_PWR_EnableBkUpAccess();                         /* el dominio de respaldo viene protegido */

    if (((RCC->BDCR & RCC_BDCR_RTCEN) != 0u) && ((RTC->ISR & RTC_ISR_INITS) != 0u))
    {
        s_precise = (__HAL_RCC_GET_RTC_SOURCE() == RCC_RTCCLKSOURCE_LSE);
        if (s_precise)
        {
            DRV_RTC_FillHandle(RTC_LSE_ASYNC_PREDIV, RTC_LSE_SYNC_PREDIV);
        }
        else
        {
            DRV_RTC_FillHandle(RTC_LSI_ASYNC_PREDIV, RTC_LSI_SYNC_PREDIV);
        }
        hrtc.State   = HAL_RTC_STATE_READY;
        s_time_valid = (HAL_RTCEx_BKUPRead(&hrtc, RTC_BKP_DR0) == RTC_TIME_MAGIC);
        s_state      = RTC_ST_READY;
        return;
    }

    __HAL_RCC_LSEDRIVE_CONFIG(RCC_LSEDRIVE_MEDIUMHIGH); /* arranque mas seguro del cristal */
    __HAL_RCC_LSE_CONFIG(RCC_LSE_ON);                   /* solo lo enciende; no espera */
    s_time_valid = false;
    s_state      = RTC_ST_WAIT_LSE;
    s_t0         = HAL_GetTick();
}

/* Avanza el arranque del oscilador; en READY no hace nada. */
void DRV_RTC_Update(uint32_t now)
{
    switch (s_state)
    {
        case RTC_ST_WAIT_LSE:
            if (__HAL_RCC_GET_FLAG(RCC_FLAG_LSERDY) != 0u)
            {
                s_precise = true;
                DRV_RTC_Configure(RCC_RTCCLKSOURCE_LSE);
                s_state = RTC_ST_READY;
            }
            else if ((uint32_t)(now - s_t0) >= RTC_LSE_TIMEOUT_MS)
            {
                __HAL_RCC_LSE_CONFIG(RCC_LSE_OFF);
                __HAL_RCC_LSI_ENABLE();
                s_state = RTC_ST_WAIT_LSI;
            }
            break;

        case RTC_ST_WAIT_LSI:
            if (__HAL_RCC_GET_FLAG(RCC_FLAG_LSIRDY) != 0u)
            {
                s_precise = false;
                DRV_RTC_Configure(RCC_RTCCLKSOURCE_LSI);
                s_state = RTC_ST_READY;
            }
            break;

        case RTC_ST_READY:
        default:
            break;
    }
}

bool DRV_RTC_IsReady(void)     { return s_state == RTC_ST_READY; }
bool DRV_RTC_IsTimeValid(void) { return s_time_valid; }
bool DRV_RTC_IsPrecise(void)   { return s_precise; }

/* Lee hora y fecha. La fecha hay que leerla despues de la hora: desbloquea los registros sombra. */
bool DRV_RTC_Get(DRV_RTC_Time_t *t)
{
    RTC_TimeTypeDef time;
    RTC_DateTypeDef date;

    if ((s_state != RTC_ST_READY) || (t == 0))
    {
        return false;
    }
    if ((HAL_RTC_GetTime(&hrtc, &time, RTC_FORMAT_BIN) != HAL_OK) ||
        (HAL_RTC_GetDate(&hrtc, &date, RTC_FORMAT_BIN) != HAL_OK))
    {
        return false;
    }
    t->hour    = time.Hours;
    t->minute  = time.Minutes;
    t->second  = time.Seconds;
    t->day_key = (uint16_t)((uint16_t)date.Year * 372u + (uint16_t)(date.Month - 1u) * 31u + (uint16_t)(date.Date - 1u));
    return true;
}

/* Pone la hora y marca en DR0 que es valida. La fecha no se toca. */
bool DRV_RTC_SetTime(uint8_t hour, uint8_t minute)
{
    RTC_TimeTypeDef time = {0};

    if ((s_state != RTC_ST_READY) || (hour > 23u) || (minute > 59u))
    {
        return false;
    }
    time.Hours          = hour;
    time.Minutes        = minute;
    time.Seconds        = 0u;
    time.DayLightSaving = RTC_DAYLIGHTSAVING_NONE;
    time.StoreOperation = RTC_STOREOPERATION_RESET;
    if (HAL_RTC_SetTime(&hrtc, &time, RTC_FORMAT_BIN) != HAL_OK)
    {
        return false;
    }
    HAL_RTCEx_BKUPWrite(&hrtc, RTC_BKP_DR0, RTC_TIME_MAGIC);
    s_time_valid = true;
    return true;
}

/* ---------------- Internas ---------------- */

/** @brief Elige la fuente del RTC, lo habilita y lo pone a 00:00:00 del 1 de enero. */
static void DRV_RTC_Configure(uint32_t source)
{
    RTC_TimeTypeDef time = {0};
    RTC_DateTypeDef date = {0};
    uint32_t current = __HAL_RCC_GET_RTC_SOURCE();

    if ((current != 0u) && (current != source))
    {
        /* Cambiar de fuente exige reiniciar el dominio de respaldo (borra DR0).
           Solo pasa si antes se uso la otra fuente. */
        __HAL_RCC_BACKUPRESET_FORCE();
        __HAL_RCC_BACKUPRESET_RELEASE();
        if (source == RCC_RTCCLKSOURCE_LSE)
        {
            __HAL_RCC_LSE_CONFIG(RCC_LSE_ON);           /* el reinicio apago el LSE */
        }
    }
    __HAL_RCC_RTC_CONFIG(source);
    __HAL_RCC_RTC_ENABLE();

    if (source == RCC_RTCCLKSOURCE_LSE)
    {
        DRV_RTC_FillHandle(RTC_LSE_ASYNC_PREDIV, RTC_LSE_SYNC_PREDIV);
    }
    else
    {
        DRV_RTC_FillHandle(RTC_LSI_ASYNC_PREDIV, RTC_LSI_SYNC_PREDIV);
    }
    (void)HAL_RTC_Init(&hrtc);

    time.DayLightSaving = RTC_DAYLIGHTSAVING_NONE;
    time.StoreOperation = RTC_STOREOPERATION_RESET;
    (void)HAL_RTC_SetTime(&hrtc, &time, RTC_FORMAT_BIN);
    date.WeekDay = RTC_WEEKDAY_FRIDAY;                  /* 2027-01-01; la fecha solo sirve para day_key */
    date.Month   = RTC_MONTH_JANUARY;
    date.Date    = 1u;
    date.Year    = 27u;
    (void)HAL_RTC_SetDate(&hrtc, &date, RTC_FORMAT_BIN);
    s_time_valid = false;
}

/** @brief Rellena el manejador de la HAL con formato de 24 h y los divisores de la fuente. */
static void DRV_RTC_FillHandle(uint32_t async_prediv, uint32_t sync_prediv)
{
    hrtc.Instance            = RTC;
    hrtc.Init.HourFormat     = RTC_HOURFORMAT_24;
    hrtc.Init.AsynchPrediv   = async_prediv;
    hrtc.Init.SynchPrediv    = sync_prediv;
    hrtc.Init.OutPut         = RTC_OUTPUT_DISABLE;
    hrtc.Init.OutPutRemap    = RTC_OUTPUT_REMAP_NONE;
    hrtc.Init.OutPutPolarity = RTC_OUTPUT_POLARITY_HIGH;
    hrtc.Init.OutPutType     = RTC_OUTPUT_TYPE_OPENDRAIN;
}
