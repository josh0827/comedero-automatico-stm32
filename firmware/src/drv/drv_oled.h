/**
 * @file    drv_oled.h
 * @brief   Driver de la OLED SSD1306 de 128 x 64 por I2C, sin bloquear.
 *
 * @details
 * La aplicacion dibuja en un framebuffer en RAM (1 KB) y llama a
 * DRV_OLED_Present(). DRV_OLED_Update(), en cada vuelta del superloop,
 * compara cada pagina (franja de 8 filas) con la ultima enviada y manda solo
 * las que cambiaron, una transferencia I2C por interrupcion cada vez.
 * Si la pantalla no responde, reintenta cada segundo sin frenar el resto.
 *
 * Recursos: I2C1 a 400 kHz (PB8 = SCL, PB9 = SDA), direccion 0x3C o 0x3D.
 * Prioridad de interrupcion: BSP_IRQ_PRIO_I2C.
 *
 * Coordenadas: x de 0 a 127 (izquierda a derecha), y de 0 a 63 (arriba a
 * abajo). Todo lo que cae fuera de la pantalla se recorta sin error.
 *
 * @defgroup DRV_OLED Pantalla OLED (SSD1306 + I2C1)
 * @ingroup  DRV
 * @{
 */
#ifndef DRV_OLED_H
#define DRV_OLED_H

#include <stdbool.h>
#include <stdint.h>

#define DRV_OLED_WIDTH    128u    /**< ancho en pixeles */
#define DRV_OLED_HEIGHT   64u     /**< alto en pixeles */

/**
 * @brief  Comprueba las lineas del bus, configura I2C1 y arranca la FSM.
 * @note   No espera a la pantalla: la inicializacion la hace DRV_OLED_Update()
 *         100 ms despues. El resultado de la prueba de lineas sale por el log.
 */
void    DRV_OLED_Init(void);

/**
 * @brief  Avanza la FSM: inicializacion de la pantalla y envio de paginas.
 * @param[in] now  Tick actual en ms.
 * @note   Una transicion por llamada; nunca espera al bus. Contexto: superloop.
 */
void    DRV_OLED_Update(uint32_t now);

/**
 * @brief  Indica si la pantalla respondio a la inicializacion.
 * @return true si la OLED esta en linea.
 */
bool    DRV_OLED_IsOnline(void);

/** @brief Pone a negro todo el framebuffer (no envia nada). */
void    DRV_OLED_Clear(void);

/**
 * @brief  Enciende o apaga un pixel del framebuffer.
 * @param[in] x   Columna.
 * @param[in] y   Fila.
 * @param[in] on  true = encendido.
 */
void    DRV_OLED_Pixel(int16_t x, int16_t y, bool on);

/**
 * @brief  Rellena un rectangulo.
 * @param[in] x,y  Esquina superior izquierda.
 * @param[in] w,h  Ancho y alto en pixeles.
 * @param[in] on   true = encendido.
 */
void    DRV_OLED_FillRect(int16_t x, int16_t y, int16_t w, int16_t h, bool on);

/**
 * @brief  Dibuja el contorno de un rectangulo de 1 px.
 * @param[in] x,y  Esquina superior izquierda.
 * @param[in] w,h  Ancho y alto en pixeles.
 */
void    DRV_OLED_Rect(int16_t x, int16_t y, int16_t w, int16_t h);

/**
 * @brief  Invierte los pixeles de un rectangulo (resaltado de menus).
 * @param[in] x,y  Esquina superior izquierda.
 * @param[in] w,h  Ancho y alto en pixeles.
 */
void    DRV_OLED_InvertRect(int16_t x, int16_t y, int16_t w, int16_t h);

/**
 * @brief  Escribe texto con la fuente de 5 x 7.
 * @param[in] x,y    Esquina superior izquierda del primer caracter.
 * @param[in] s      Cadena terminada en '\\0' (ASCII 0x20..0x7E).
 * @param[in] scale  Escala entera (1 = 6 x 8 px por caracter).
 * @return Ancho dibujado en pixeles.
 */
int16_t DRV_OLED_Text(int16_t x, int16_t y, const char *s, uint8_t scale);

/**
 * @brief  Ancho que ocuparia un texto, sin dibujarlo.
 * @param[in] s      Cadena terminada en '\\0'.
 * @param[in] scale  Escala entera.
 * @return Ancho en pixeles.
 */
int16_t DRV_OLED_TextWidth(const char *s, uint8_t scale);

/**
 * @brief  Marca el framebuffer como listo para enviarse.
 * @note   El envio lo hace DRV_OLED_Update(), solo de las paginas que cambiaron.
 */
void    DRV_OLED_Present(void);

/** @} */

#endif /* DRV_OLED_H */
