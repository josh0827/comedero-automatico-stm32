/**
 * @file    font5x7.h
 * @brief   Fuente de 5 x 7 pixeles para ASCII 0x20..0x7E.
 *
 * @details
 * Cada caracter son 5 columnas; en cada byte el bit 0 es la fila de arriba.
 * Es el mismo formato que usa la memoria de la SSD1306, asi que una columna
 * de la fuente se copia tal cual a un byte del framebuffer.
 *
 * @ingroup DRV_OLED
 */
#ifndef FONT5X7_H
#define FONT5X7_H

#include <stdint.h>

#define FONT_FIRST_CHAR   0x20u    /**< primer caracter (espacio) */
#define FONT_LAST_CHAR    0x7Eu    /**< ultimo caracter (~) */
#define FONT_WIDTH        5u       /**< columnas por caracter */
#define FONT_HEIGHT       7u       /**< filas por caracter */
#define FONT_SPACING      1u       /**< columna vacia entre letras */

/** @brief Columnas de cada caracter, en orden ASCII desde FONT_FIRST_CHAR. */
extern const uint8_t font5x7[(FONT_LAST_CHAR - FONT_FIRST_CHAR + 1u) * FONT_WIDTH];

#endif /* FONT5X7_H */
