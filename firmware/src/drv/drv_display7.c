/**
 * @file    drv_display7.c
 * @brief   Multiplexado del display del shield: 16 bits por digito y latch.
 * @ingroup DRV_DISP7
 *
 * Primero sale el byte de segmentos (acaba en el 595 n.2) y luego el de
 * seleccion de digito (595 n.1), MSB primero, y un pulso de latch los pasa
 * a las salidas. A 80 MHz un BSRR seguido dura ~25 ns, menos de lo que pide
 * el 74HC595 a 5 V con entradas de 3,3 V, por eso cada flanco lleva unos NOP
 * (unos 100 ns): no es una espera, son 16 bits en ~5 us.
 */
#include "drv_display7.h"
#include "bsp_pins.h"
#include <string.h>

#define DISP_EDGE_DELAY()   do { __NOP(); __NOP(); __NOP(); __NOP(); __NOP(); __NOP(); __NOP(); __NOP(); } while (0)

#define PIN_HIGH(port, pin) ((port)->BSRR = (pin))
#define PIN_LOW(port, pin)  ((port)->BSRR = ((uint32_t)(pin) << 16))

/* Digitos 0..9 en formato dp g f e d c b a, activo en bajo. */
static const uint8_t digit_seg[10] = { 0xC0, 0xF9, 0xA4, 0xB0, 0x99, 0x92, 0x82, 0xF8, 0x80, 0x90 };

/* Seleccion de cada digito, de izquierda a derecha (la de las librerias del shield). */
static const uint8_t digit_select[DRV_DISP7_DIGITS] = { 0xF1, 0xF2, 0xF4, 0xF8 };

static uint8_t  s_seg[DRV_DISP7_DIGITS];
static uint8_t  s_current;
static uint32_t s_last;

static void DRV_Disp7_ShiftByte(uint8_t value);
static void DRV_Disp7_Write(uint8_t seg, uint8_t select);

/* Display en blanco. Los pines ya los dejo BSP_Init como salidas. */
void DRV_Disp7_Init(void)
{
    memset(s_seg, DRV_DISP7_BLANK, sizeof s_seg);
    DRV_Disp7_Write(DRV_DISP7_BLANK, 0x00);
}

void DRV_Disp7_Set(const uint8_t seg[DRV_DISP7_DIGITS])
{
    memcpy(s_seg, seg, DRV_DISP7_DIGITS);
}

uint8_t DRV_Disp7_Digit(uint8_t value)
{
    return (value < 10u) ? digit_seg[value] : DRV_DISP7_DASH;
}

/* Cada DRV_DISP7_DIGIT_MS pasa al siguiente digito. */
void DRV_Disp7_Update(uint32_t now)
{
    if ((uint32_t)(now - s_last) < DRV_DISP7_DIGIT_MS)
    {
        return;
    }
    s_last = now;
    DRV_Disp7_Write(s_seg[s_current], digit_select[s_current]);
    s_current = (uint8_t)((s_current + 1u) % DRV_DISP7_DIGITS);
}

/* ---------------- Internas ---------------- */

/** @brief Saca un byte, bit mas significativo primero. */
static void DRV_Disp7_ShiftByte(uint8_t value)
{
    uint8_t i;

    for (i = 0; i < 8u; i++)
    {
        if ((value & 0x80u) != 0u)
        {
            PIN_HIGH(BSP_DISP_DATA_PORT, BSP_DISP_DATA_PIN);
        }
        else
        {
            PIN_LOW(BSP_DISP_DATA_PORT, BSP_DISP_DATA_PIN);
        }
        DISP_EDGE_DELAY();
        PIN_HIGH(BSP_DISP_CLK_PORT, BSP_DISP_CLK_PIN);   /* el 595 lee el dato en el flanco de subida */
        DISP_EDGE_DELAY();
        PIN_LOW(BSP_DISP_CLK_PORT, BSP_DISP_CLK_PIN);
        value = (uint8_t)(value << 1);
    }
}

/** @brief Segmentos + seleccion y pulso de latch. */
static void DRV_Disp7_Write(uint8_t seg, uint8_t select)
{
    PIN_LOW(BSP_DISP_LATCH_PORT, BSP_DISP_LATCH_PIN);
    DRV_Disp7_ShiftByte(seg);
    DRV_Disp7_ShiftByte(select);
    PIN_HIGH(BSP_DISP_LATCH_PORT, BSP_DISP_LATCH_PIN);   /* flanco de subida: pasa a las salidas */
    DISP_EDGE_DELAY();
    PIN_LOW(BSP_DISP_LATCH_PORT, BSP_DISP_LATCH_PIN);
}
