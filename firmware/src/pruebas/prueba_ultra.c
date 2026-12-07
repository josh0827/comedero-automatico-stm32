/**
 * @file    prueba_ultra.c
 * @brief   Prueba del HC-SR04 con el driver real (TIM3): estadistica por segundo.
 * @ingroup PRUEBAS
 *
 * @details
   Se graba con:
       pio run -e prueba_ultra -t upload
   y se ve con el monitor serie a 115200.

   Cada segundo (unas 16 medidas, una cada 60 ms) escribe:
     n        medidas con eco en ese segundo, y cuantas sin eco
     media    promedio de las medidas
     mediana  la del centro al ordenarlas (lo que usa el comedero, con 5)
     min/max  la mas corta y la mas larga
     desv     desviacion estandar: cuanto se dispersan alrededor de la media
   Para medir la precision: un objeto plano (libro, caja) a una distancia
   medida con regla desde el frente de los cilindros del sensor. */
#include "stm32l4xx_hal.h"
#include "bsp.h"
#include "drv_log.h"
#include "drv_ultrasonic.h"
#include "app_config.h"

#define WIN_MS     1000u
#define WIN_MAX    32u

/** @brief Raiz cuadrada entera, bit a bit. */
static uint32_t isqrt(uint32_t x)
{
    uint32_t r = 0u, bit = 1uL << 30;

    while (bit > x) { bit >>= 2; }
    while (bit != 0u)
    {
        if (x >= r + bit) { x -= r + bit; r = (r >> 1) + bit; }
        else              { r >>= 1; }
        bit >>= 2;
    }
    return r;
}

int main(void)
{
    uint16_t win[WIN_MAX];
    uint32_t n = 0u, none = 0u, t_log = 0u;
    uint16_t mm = 0u;

    BSP_Init();
    DRV_Log_Init(CFG_LOG_BAUD);
    DRV_Ultra_Init();
    DRV_Log_Printf("\r\nPrueba HC-SR04: estadistica cada segundo\r\n");

    while (1)
    {
        uint32_t now = BSP_GetTick();
        DRV_Ultra_Status_t st = DRV_Ultra_GetSample(&mm);

        if ((st == DRV_ULTRA_OK) && (n < WIN_MAX)) { win[n++] = mm; }
        else if (st == DRV_ULTRA_NO_ECHO)          { none++; }

        if ((now - t_log) >= WIN_MS)
        {
            t_log = now;
            if (n == 0u)
            {
                DRV_Log_Printf("t=%lu ms  sin ninguna medida (%lu sin eco)\r\n", (unsigned long)now, (unsigned long)none);
            }
            else
            {
                uint32_t i, j, sum = 0u, sum2 = 0u, mean10, sd10;

                for (i = 1u; i < n; i++)                 /* insercion: n <= 32 */
                {
                    uint16_t v = win[i];
                    for (j = i; (j > 0u) && (win[j - 1u] > v); j--) { win[j] = win[j - 1u]; }
                    win[j] = v;
                }
                for (i = 0u; i < n; i++) { sum += win[i]; }
                mean10 = (sum * 10u + n / 2u) / n;        /* media en decimas de mm */
                for (i = 0u; i < n; i++)
                {
                    int32_t d = (int32_t)(win[i] * 10u) - (int32_t)mean10;
                    sum2 += (uint32_t)(d * d);
                }
                sd10 = isqrt(sum2 / n);                   /* desviacion en decimas de mm */

                DRV_Log_Printf("t=%lu ms  n=%lu sin eco=%lu | media %lu.%lu  mediana %u  min %u  max %u  desv %lu.%lu mm\r\n",
                               (unsigned long)now, (unsigned long)n, (unsigned long)none,
                               (unsigned long)(mean10 / 10u), (unsigned long)(mean10 % 10u),
                               win[n / 2u], win[0], win[n - 1u],
                               (unsigned long)(sd10 / 10u), (unsigned long)(sd10 % 10u));
            }
            n = 0u;
            none = 0u;
        }
        DRV_Log_Update();
    }
}
