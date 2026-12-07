/**
 * @file    drv_log.h
 * @brief   Registro de eventos y entrada de la consola por USART2 (COM virtual del ST-LINK).
 *
 * @details
 * Envio: DRV_Log_Printf() formatea en una cola circular y vuelve;
 * DRV_Log_Update() manda lo pendiente por interrupcion. Si la cola se llena,
 * se descarta el mensaje nuevo y se cuenta: el registro nunca frena el comedero.
 *
 * Recepcion: la interrupcion mete cada byte en otra cola circular;
 * DRV_Log_ReadLine() los saca desde el superloop, hace el eco (el monitor no
 * muestra lo que se teclea) y entrega la linea al pulsar Enter.
 *
 * Se usa con "pio device monitor" (o YAT sin eco local) a 115200 8N1.
 *
 * @defgroup DRV_LOG Registro y consola por puerto serie
 * @ingroup  DRV
 * @{
 */
#ifndef DRV_LOG_H
#define DRV_LOG_H

#include <stdbool.h>
#include <stdint.h>

#define DRV_LOG_IN_MAX   32u    /**< bytes de una linea de la consola, con el '\0' */

/**
 * @brief  Configura USART2 (PA2/PA3, 8N1), su interrupcion y arranca la recepcion.
 * @param[in] baud  Velocidad en baudios (CFG_LOG_BAUD).
 * @pre    BSP_Init(): la HAL calcula BRR con la frecuencia real de PCLK1.
 */
void     DRV_Log_Init(uint32_t baud);

/**
 * @brief  Formatea un mensaje al estilo printf y lo encola entero o no lo encola.
 * @param[in] fmt  Cadena de formato; lineas de hasta 127 caracteres.
 * @note   No bloquea. Solo desde el superloop: la cola tiene un unico productor.
 */
void     DRV_Log_Printf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

/**
 * @brief  Si la UART esta libre, envia el tramo contiguo pendiente mas largo.
 * @note   Contexto: superloop. El fin de envio lo atiende la interrupcion.
 */
void     DRV_Log_Update(void);

/**
 * @brief  Mensajes descartados por cola llena desde el arranque.
 * @return Contador de mensajes perdidos.
 */
uint32_t DRV_Log_Dropped(void);

/**
 * @brief  Saca lo recibido, hace el eco y entrega una linea cuando llega Enter.
 * @param[out] line  Destino de la linea, sin el fin de linea y con '\0'.
 * @param[in]  size  Tamano de @p line; se recorta a size - 1 caracteres.
 * @retval true   @p line tiene una linea nueva (nunca vacia).
 * @retval false  Aun no hay linea completa.
 * @note   No bloquea. Contexto: superloop (escribe el eco en la cola de envio).
 *         Acepta CR, LF o CR+LF; retroceso borra; se ignoran los caracteres
 *         no imprimibles y los que no caben en DRV_LOG_IN_MAX.
 */
bool     DRV_Log_ReadLine(char *line, uint16_t size);

/** @} */

#endif /* DRV_LOG_H */
