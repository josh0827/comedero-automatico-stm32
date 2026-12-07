/**
 * @file    prueba_oled.c
 * @brief   Prueba de la OLED con varias configuraciones (puesta en marcha).
 * @ingroup PRUEBAS
 *
 * @details
   Se graba con:
       pio run -e prueba_oled -t upload
   y se ve con el monitor serie a 115200.

   1) Lineas: con pull-down, SCL y SDA solo leen 1 si el modulo esta
      alimentado y sus resistencias de pull-up llegan a PB8/PB9.
   2) Escaneo de todo el bus (0x08 a 0x77) por I2C de software a 10 kHz.
      Si contestan muchas direcciones, las respuestas son falsas (SDA en 0).
   3) Ciclo de configuraciones: 4 buses x 2 direcciones x 6 inicializaciones.
      Cada inicializacion termina con 0xA5 (todos los pixeles encendidos sin
      mirar la RAM): si una funciona, la pantalla queda BLANCA entera 3 s.
      El display de 7 segmentos muestra cual va: bus, direccion, -, variante
      (ejemplo "1C-3" = bus 1, 0x3C, variante 3).

   Buses:  1 software 10 kHz   2 software 50 kHz
           3 I2C1 100 kHz      4 I2C1 400 kHz
   Variantes: 1 minima (bomba de carga, encender)
              2 SSD1306 128x64 (la del comedero)
              3 SSD1306 128x32 (pantallas de 0,91")
              4 SH1106 (pantallas de 1,3")
              5 SSD1306 128x64 un comando por transferencia
              6 igual que 5 con 500 ms antes y 20 ms entre comandos

   Es un programa de diagnostico: las esperas de microsegundos del I2C por
   software bloquean a proposito. No forma parte del comedero. */
#include "stm32l4xx_hal.h"
#include "bsp.h"
#include "bsp_pins.h"
#include "drv_log.h"
#include "drv_display7.h"
#include "app_config.h"
#include <stdio.h>
#include <string.h>

#define HOLD_MS        3000u      /* tiempo con la pantalla en blanco */
#define GAP_MS         400u       /* pausa entre pruebas */
#define BOOT_WAIT_MS   500u
#define SEG_C          0xC6u
#define SEG_D          0xA1u

/* ---------------- Variantes de inicializacion ---------------- */
typedef struct
{
    const char    *name;
    const uint8_t *cmds;
    uint8_t        len;
    bool           one_by_one;    /* una transferencia por comando */
    uint16_t       pre_ms;        /* espera antes del primer comando */
    uint16_t       gap_ms;        /* espera entre comandos (solo one_by_one) */
} Variant_t;

static const uint8_t v_min[]    = { 0x8D, 0x14, 0xAF, 0xA5 };
static const uint8_t v_128x64[] = { 0xAE, 0xD5, 0x80, 0xA8, 0x3F, 0xD3, 0x00, 0x40, 0x8D, 0x14,
                                    0x20, 0x02, 0xA1, 0xC8, 0xDA, 0x12, 0x81, 0xCF, 0xD9, 0xF1,
                                    0xDB, 0x40, 0xA6, 0x2E, 0xAF, 0xA5 };
static const uint8_t v_128x32[] = { 0xAE, 0xD5, 0x80, 0xA8, 0x1F, 0xD3, 0x00, 0x40, 0x8D, 0x14,
                                    0x20, 0x02, 0xA1, 0xC8, 0xDA, 0x02, 0x81, 0x8F, 0xD9, 0xF1,
                                    0xDB, 0x40, 0xA6, 0x2E, 0xAF, 0xA5 };
static const uint8_t v_sh1106[] = { 0xAE, 0xD5, 0x80, 0xA8, 0x3F, 0xD3, 0x00, 0x40, 0xAD, 0x8B,
                                    0xA1, 0xC8, 0xDA, 0x12, 0x81, 0x80, 0xD9, 0x22, 0xDB, 0x35,
                                    0xA6, 0xAF, 0xA5 };

static const Variant_t variants[] =
{
    { "minima",                   v_min,    sizeof v_min,    false,   0u,  0u },
    { "SSD1306 128x64",           v_128x64, sizeof v_128x64, false,   0u,  0u },
    { "SSD1306 128x32",           v_128x32, sizeof v_128x32, false,   0u,  0u },
    { "SH1106",                   v_sh1106, sizeof v_sh1106, false,   0u,  0u },
    { "128x64 uno a uno",         v_128x64, sizeof v_128x64, true,    0u,  0u },
    { "128x64 uno a uno lento",   v_128x64, sizeof v_128x64, true,  500u, 20u },
};
#define N_VARIANTS   (sizeof variants / sizeof variants[0])

static const uint8_t addrs[] = { 0x3C, 0x3D };
#define N_ADDRS      (sizeof addrs / sizeof addrs[0])

static const char *bus_name[] = { "software 10 kHz", "software 50 kHz", "I2C1 100 kHz", "I2C1 400 kHz" };
#define N_BUSES      4u

/* ---------------- I2C por software en PB8/PB9 ---------------- */
static uint32_t s_half_us = 50u;

static void delay_us(uint32_t us)
{
    uint32_t t0 = DWT->CYCCNT, n = us * (SystemCoreClock / 1000000u);
    while ((DWT->CYCCNT - t0) < n) { }
}

static void scl(bool high) { HAL_GPIO_WritePin(BSP_OLED_SCL_PORT, BSP_OLED_SCL_PIN, high ? GPIO_PIN_SET : GPIO_PIN_RESET); }
static void sda(bool high) { HAL_GPIO_WritePin(BSP_OLED_SDA_PORT, BSP_OLED_SDA_PIN, high ? GPIO_PIN_SET : GPIO_PIN_RESET); }
static bool sda_in(void)   { return HAL_GPIO_ReadPin(BSP_OLED_SDA_PORT, BSP_OLED_SDA_PIN) == GPIO_PIN_SET; }
static bool scl_in(void)   { return HAL_GPIO_ReadPin(BSP_OLED_SCL_PORT, BSP_OLED_SCL_PIN) == GPIO_PIN_SET; }

/** @brief Suelta SCL y espera a que suba (estiramiento de reloj o linea pegada a 0). */
static bool scl_release(void)
{
    uint32_t i;
    scl(true);
    for (i = 0u; i < 1000u; i++)
    {
        if (scl_in()) { return true; }
        delay_us(1u);
    }
    return false;
}

static void sw_pins(void)
{
    GPIO_InitTypeDef g = {0};
    HAL_GPIO_WritePin(BSP_OLED_SCL_PORT, BSP_OLED_SCL_PIN | BSP_OLED_SDA_PIN, GPIO_PIN_SET);
    g.Pin   = BSP_OLED_SCL_PIN | BSP_OLED_SDA_PIN;
    g.Mode  = GPIO_MODE_OUTPUT_OD;
    g.Pull  = GPIO_PULLUP;
    g.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(BSP_OLED_SCL_PORT, &g);
}

static void sw_start(void) { sda(true); (void)scl_release(); delay_us(s_half_us); sda(false); delay_us(s_half_us); scl(false); }
static void sw_stop(void)  { sda(false); delay_us(s_half_us); (void)scl_release(); delay_us(s_half_us); sda(true); delay_us(s_half_us); }

/** @brief Manda un byte y devuelve true si hubo ACK. */
static bool sw_byte(uint8_t b)
{
    uint8_t i;
    bool ack;
    for (i = 0u; i < 8u; i++)
    {
        sda((b & 0x80u) != 0u);
        b <<= 1;
        delay_us(s_half_us);
        (void)scl_release();
        delay_us(s_half_us);
        scl(false);
    }
    sda(true);
    delay_us(s_half_us);
    (void)scl_release();
    delay_us(s_half_us);
    ack = !sda_in();
    scl(false);
    return ack;
}

/** @brief Si un esclavo dejo SDA en 0, 9 pulsos de reloj lo liberan. */
static void sw_recover(void)
{
    uint8_t i;
    sda(true);
    for (i = 0u; (i < 9u) && !sda_in(); i++)
    {
        scl(false); delay_us(s_half_us);
        (void)scl_release(); delay_us(s_half_us);
    }
    sw_stop();
}

/* Veces que el esclavo dejo SDA en 0 despues del STOP (se le libera con
   9 pulsos antes de la siguiente transferencia). Si pasa a menudo, el
   esclavo no esta viendo bien los flancos de SCL. */
static uint16_t s_stuck;

static void sw_check_after_stop(void)
{
    delay_us(s_half_us);
    if (!sda_in())
    {
        s_stuck++;
        sw_recover();
    }
}

/* ---------------- I2C1 por hardware (bloqueante, solo diagnostico) ---------------- */
static I2C_HandleTypeDef hi2c;

static void hw_init(uint32_t timing)
{
    GPIO_InitTypeDef g = {0};
    g.Pin       = BSP_OLED_SCL_PIN | BSP_OLED_SDA_PIN;
    g.Mode      = GPIO_MODE_AF_OD;
    g.Pull      = GPIO_PULLUP;
    g.Speed     = GPIO_SPEED_FREQ_VERY_HIGH;
    g.Alternate = BSP_OLED_AF;
    HAL_GPIO_Init(BSP_OLED_SCL_PORT, &g);

    BSP_OLED_I2C_CLK_ENABLE();
    if (hi2c.Instance != NULL) { (void)HAL_I2C_DeInit(&hi2c); }
    hi2c.Instance             = BSP_OLED_I2C;
    hi2c.Init.Timing          = timing;
    hi2c.Init.AddressingMode  = I2C_ADDRESSINGMODE_7BIT;
    hi2c.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE;
    hi2c.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
    hi2c.Init.NoStretchMode   = I2C_NOSTRETCH_DISABLE;
    (void)HAL_I2C_Init(&hi2c);
}

/* ---------------- Capa comun: elige bus ---------------- */
static uint8_t s_bus;      /* 0..3 */

static void bus_select(uint8_t bus)
{
    s_bus = bus;
    if (bus < 2u)
    {
        if (hi2c.Instance != NULL) { (void)HAL_I2C_DeInit(&hi2c); }
        s_half_us = (bus == 0u) ? 50u : 10u;
        sw_pins();
        sw_recover();
    }
    else
    {
        hw_init((bus == 2u) ? 0x10909CECu : 0x00702991u);
    }
}

/* Escribe [control, datos...] y devuelve cuantos bytes recibieron ACK
   (contando la direccion): todo bien = len + 2. */
static uint16_t bus_write(uint8_t addr, uint8_t control, const uint8_t *data, uint16_t len)
{
    if (s_bus < 2u)
    {
        uint16_t acks = 0u, i;
        sw_start();
        if (sw_byte((uint8_t)(addr << 1)))
        {
            acks++;
            if (sw_byte(control))
            {
                acks++;
                for (i = 0u; i < len; i++)
                {
                    if (!sw_byte(data[i])) { break; }
                    acks++;
                }
            }
        }
        sw_stop();
        sw_check_after_stop();
        return acks;
    }
    if (HAL_I2C_Mem_Write(&hi2c, (uint16_t)(addr << 1), control, I2C_MEMADD_SIZE_8BIT,
                          (uint8_t *)data, len, 50u) == HAL_OK)
    {
        return (uint16_t)(len + 2u);
    }
    return 0u;
}

static bool bus_probe(uint8_t addr)
{
    if (s_bus < 2u)
    {
        bool ack;
        sw_start();
        ack = sw_byte((uint8_t)(addr << 1));
        sw_stop();
        sw_check_after_stop();
        return ack;
    }
    return HAL_I2C_IsDeviceReady(&hi2c, (uint16_t)(addr << 1), 2u, 10u) == HAL_OK;
}

/* ---------------- Secuencia de la prueba ---------------- */
typedef enum { ST_BOOT, ST_SCAN, ST_PROBE, ST_PRE, ST_SEND, ST_HOLD, ST_GAP } State_t;

static void show(uint8_t bus, uint8_t addr_i, uint8_t var)
{
    uint8_t seg[4];
    seg[0] = DRV_Disp7_Digit((uint8_t)(bus + 1u));
    seg[1] = (addr_i == 0u) ? SEG_C : SEG_D;
    seg[2] = DRV_DISP7_DASH;
    seg[3] = (var < N_VARIANTS) ? DRV_Disp7_Digit((uint8_t)(var + 1u)) : DRV_DISP7_DASH;
    DRV_Disp7_Set(seg);
}

int main(void)
{
    State_t st = ST_BOOT;
    uint32_t t0 = 0u, cycle = 0u;
    uint8_t bus = 0u, ai = 0u, var = 0u, cmd = 0u;
    uint16_t bad = 0u;
    GPIO_InitTypeDef g = {0};

    BSP_Init();
    DRV_Log_Init(CFG_LOG_BAUD);
    DRV_Disp7_Init();
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0u;
    DWT->CTRL  |= DWT_CTRL_CYCCNTENA_Msk;

    g.Pin  = BSP_OLED_SCL_PIN | BSP_OLED_SDA_PIN;      /* lineas con pull-down para la prueba 1 */
    g.Mode = GPIO_MODE_INPUT;
    g.Pull = GPIO_PULLDOWN;
    HAL_GPIO_Init(BSP_OLED_SCL_PORT, &g);
    DRV_Log_Printf("\r\n=== Prueba OLED ===\r\n");

    while (1)
    {
        uint32_t now = BSP_GetTick();

        DRV_Disp7_Update(now);
        DRV_Log_Update();

        switch (st)
        {
            case ST_BOOT:
                if (now >= BOOT_WAIT_MS)
                {
                    DRV_Log_Printf("t=%lu 1) lineas con pull-down: SCL=%u SDA=%u (1 = pull-up del modulo presente)\r\n",
                                   (unsigned long)now,
                                   (unsigned)HAL_GPIO_ReadPin(BSP_OLED_SCL_PORT, BSP_OLED_SCL_PIN),
                                   (unsigned)HAL_GPIO_ReadPin(BSP_OLED_SDA_PORT, BSP_OLED_SDA_PIN));
                    st = ST_SCAN;
                }
                break;

            case ST_SCAN:
            {
                char list[40];
                uint16_t n = 0u, len = 0u;
                uint8_t a;

                bus_select(0u);
                DRV_Log_Printf("t=%lu 2) en reposo con pull-up: SCL=%u SDA=%u\r\n",
                               (unsigned long)now, (unsigned)scl_in(), (unsigned)sda_in());
                list[0] = '\0';
                s_stuck = 0u;
                for (a = 0x08u; a <= 0x77u; a++)
                {
                    if (bus_probe(a))
                    {
                        n++;
                        if (len < sizeof list - 6u) { len += (uint16_t)snprintf(&list[len], sizeof list - len, " %02X", a); }
                    }
                }
                DRV_Log_Printf("t=%lu    escaneo 10 kHz: %u contestan:%s%s; SDA pegado tras STOP %u veces\r\n",
                               (unsigned long)BSP_GetTick(), n, (n == 0u) ? " ninguna" : list,
                               (n > 4u) ? " <-FALSAS" : "", s_stuck);
                bus = 0u; ai = 0u; var = 0u;
                st = ST_PROBE;
                t0 = BSP_GetTick();
                break;
            }

            case ST_PROBE:
                bus_select(bus);
                show(bus, ai, 0xFFu);
                if (bus_probe(addrs[ai]))
                {
                    DRV_Log_Printf("t=%lu 3) %s, 0x%02X: ACK\r\n", (unsigned long)now, bus_name[bus], addrs[ai]);
                    var = 0u;
                    st = ST_PRE;
                }
                else
                {
                    DRV_Log_Printf("t=%lu 3) %s, 0x%02X: NACK (nadie contesta)\r\n", (unsigned long)now, bus_name[bus], addrs[ai]);
                    st = ST_GAP;
                    var = (uint8_t)N_VARIANTS;               /* salta las variantes */
                }
                t0 = now;
                break;

            case ST_PRE:
                show(bus, ai, var);
                (void)bus_write(addrs[ai], 0x00u, (const uint8_t[]){ 0xAE, 0xA4 }, 2u);   /* apaga la anterior */
                cmd = 0u; bad = 0u; s_stuck = 0u;
                t0 = now;
                st = ST_SEND;
                break;

            case ST_SEND:
            {
                const Variant_t *v = &variants[var];

                if (!v->one_by_one)
                {
                    uint16_t acks = bus_write(addrs[ai], 0x00u, v->cmds, v->len);
                    DRV_Log_Printf("t=%lu    [%u%c-%u] %-24s %u/%u bytes con ACK, SDA pegado %u\r\n",
                                   (unsigned long)now, bus + 1u, (ai == 0u) ? 'C' : 'd', var + 1u, v->name,
                                   acks, v->len + 2u, s_stuck);
                    t0 = now;
                    st = ST_HOLD;
                }
                else if ((uint32_t)(now - t0) >= ((cmd == 0u) ? v->pre_ms : v->gap_ms))
                {
                    if (bus_write(addrs[ai], 0x00u, &v->cmds[cmd], 1u) != 3u) { bad++; }
                    cmd++;
                    t0 = now;
                    if (cmd >= v->len)
                    {
                        DRV_Log_Printf("t=%lu    [%u%c-%u] %-24s %u de %u comandos fallaron, SDA pegado %u\r\n",
                                       (unsigned long)now, bus + 1u, (ai == 0u) ? 'C' : 'd', var + 1u, v->name,
                                       bad, v->len, s_stuck);
                        st = ST_HOLD;
                    }
                }
                break;
            }

            case ST_HOLD:
                if ((uint32_t)(now - t0) >= HOLD_MS)
                {
                    var++;
                    t0 = now;
                    st = ST_GAP;
                }
                break;

            case ST_GAP:
                if ((uint32_t)(now - t0) >= GAP_MS)
                {
                    if (var < N_VARIANTS)
                    {
                        st = ST_PRE;
                    }
                    else
                    {
                        ai++;
                        if (ai >= N_ADDRS) { ai = 0u; bus++; }
                        if (bus >= N_BUSES)
                        {
                            cycle++;
                            DRV_Log_Printf("t=%lu --- fin del ciclo %lu, vuelve a empezar ---\r\n",
                                           (unsigned long)now, (unsigned long)cycle);
                            bus = 0u;
                            st = ST_SCAN;
                        }
                        else
                        {
                            st = ST_PROBE;
                        }
                    }
                }
                break;
        }
    }
}
