/**
 * @file    drv_log.c
 * @brief   Envio: cola circular + HAL_UART_Transmit_IT por tramos contiguos.
 *          Recepcion: HAL_UART_Receive_IT de 1 byte + cola circular.
 * @ingroup DRV_LOG
 *
 * Las dos colas tienen un solo productor y un solo consumidor, asi que no
 * hace falta bloquear:
 * - envio: el superloop escribe s_head; la callback de fin de envio avanza s_tail;
 * - recepcion: la callback de byte recibido escribe s_rx_head; el superloop
 *   (DRV_Log_ReadLine) avanza s_rx_tail.
 * La HAL de la L4 lleva el estado de envio (gState) y el de recepcion
 * (RxState) por separado y sus funciones _IT no toman el cerrojo del handle:
 * enviar y recibir a la vez es seguro.
 */
#include "drv_log.h"
#include "bsp_pins.h"
#include "bsp_irq.h"
#include <stdarg.h>
#include <stdio.h>

#define LOG_QUEUE_SIZE   1024u
#define LOG_LINE_MAX     128u
#define LOG_RX_SIZE      64u          /* a 115200 baudios son 5,5 ms de margen al superloop */

static UART_HandleTypeDef huart_log;
static uint8_t s_queue[LOG_QUEUE_SIZE];
static volatile uint16_t s_head;      /* donde escribe Printf */
static volatile uint16_t s_tail;      /* lo ya enviado */
static volatile uint16_t s_chunk;     /* tamano del tramo en envio */
static volatile uint8_t  s_busy;
static uint32_t s_dropped;

static uint8_t           s_rx_byte;              /* donde deja la HAL cada byte */
static uint8_t           s_rx_queue[LOG_RX_SIZE];
static volatile uint16_t s_rx_head;              /* lo escribe la interrupcion */
static volatile uint16_t s_rx_tail;              /* lo lee el superloop */
static char              s_cmd[DRV_LOG_IN_MAX];  /* linea que se esta tecleando */
static uint16_t          s_cmd_len;

/* USART2 en PA2/PA3, 8N1, con su interrupcion. */
void DRV_Log_Init(uint32_t baud)
{
    GPIO_InitTypeDef gpio = {0};

    gpio.Pin       = BSP_LOG_TX_PIN | BSP_LOG_RX_PIN;
    gpio.Mode      = GPIO_MODE_AF_PP;
    gpio.Pull      = GPIO_PULLUP;
    gpio.Speed     = GPIO_SPEED_FREQ_HIGH;
    gpio.Alternate = BSP_LOG_AF;
    HAL_GPIO_Init(BSP_LOG_TX_PORT, &gpio);

    BSP_LOG_UART_CLK_ENABLE();
    huart_log.Instance          = BSP_LOG_UART;
    huart_log.Init.BaudRate     = baud;
    huart_log.Init.WordLength   = UART_WORDLENGTH_8B;
    huart_log.Init.StopBits     = UART_STOPBITS_1;
    huart_log.Init.Parity       = UART_PARITY_NONE;
    huart_log.Init.Mode         = UART_MODE_TX_RX;
    huart_log.Init.HwFlowCtl    = UART_HWCONTROL_NONE;
    huart_log.Init.OverSampling = UART_OVERSAMPLING_16;
    (void)HAL_UART_Init(&huart_log);

    HAL_NVIC_SetPriority(BSP_LOG_UART_IRQn, BSP_IRQ_PRIO_UART, 0);
    HAL_NVIC_EnableIRQ(BSP_LOG_UART_IRQn);

    (void)HAL_UART_Receive_IT(&huart_log, &s_rx_byte, 1u);    /* la consola escucha desde el arranque */
}

/* Formatea una linea y la mete en la cola entera o no la mete. */
void DRV_Log_Printf(const char *fmt, ...)
{
    char line[LOG_LINE_MAX];
    va_list args;
    int n;
    uint16_t i, used, free_bytes;

    va_start(args, fmt);
    n = vsnprintf(line, sizeof line, fmt, args);
    va_end(args);
    if (n <= 0)
    {
        return;
    }
    if (n >= (int)sizeof line)
    {
        n = (int)sizeof line - 1;                         /* recortada */
    }

    used       = (uint16_t)((s_head - s_tail + LOG_QUEUE_SIZE) % LOG_QUEUE_SIZE);
    free_bytes = (uint16_t)(LOG_QUEUE_SIZE - 1u - used);
    if ((uint16_t)n > free_bytes)
    {
        s_dropped++;
        return;
    }
    for (i = 0; i < (uint16_t)n; i++)
    {
        s_queue[s_head] = (uint8_t)line[i];
        s_head = (uint16_t)((s_head + 1u) % LOG_QUEUE_SIZE);
    }
}

/* Si la UART esta libre, manda el tramo contiguo mas largo que haya pendiente. */
void DRV_Log_Update(void)
{
    uint16_t head = s_head;
    uint16_t tail = s_tail;
    uint16_t len;

    if (s_busy || (head == tail))
    {
        return;
    }
    len = (head > tail) ? (uint16_t)(head - tail) : (uint16_t)(LOG_QUEUE_SIZE - tail);  /* hasta el final del arreglo */
    s_chunk = len;
    s_busy  = 1u;
    if (HAL_UART_Transmit_IT(&huart_log, &s_queue[tail], len) != HAL_OK)
    {
        s_busy = 0u;                                      /* se reintenta en la siguiente vuelta */
    }
}

uint32_t DRV_Log_Dropped(void)
{
    return s_dropped;
}

/* Saca los bytes recibidos de uno en uno hasta completar una linea. */
bool DRV_Log_ReadLine(char *line, uint16_t size)
{
    while (s_rx_tail != s_rx_head)
    {
        char c = (char)s_rx_queue[s_rx_tail];

        s_rx_tail = (uint16_t)((s_rx_tail + 1u) % LOG_RX_SIZE);

        if ((c == '\r') || (c == '\n'))
        {
            if (s_cmd_len > 0u)                           /* el LF de un CR+LF llega con la linea vacia */
            {
                uint16_t i;
                uint16_t n = (s_cmd_len < size) ? s_cmd_len : (uint16_t)(size - 1u);

                for (i = 0u; i < n; i++)
                {
                    line[i] = s_cmd[i];
                }
                line[n]   = '\0';
                s_cmd_len = 0u;
                DRV_Log_Printf("\r\n");
                return true;                              /* el resto sigue en la cola para la proxima */
            }
        }
        else if ((c == '\b') || (c == (char)0x7F))
        {
            if (s_cmd_len > 0u)
            {
                s_cmd_len--;
                DRV_Log_Printf("\b \b");                  /* borra el caracter en la terminal */
            }
        }
        else if ((c >= ' ') && (c <= '~') && (s_cmd_len < (DRV_LOG_IN_MAX - 1u)))
        {
            s_cmd[s_cmd_len++] = c;
            DRV_Log_Printf("%c", c);                      /* eco */
        }
    }
    return false;
}

void USART2_IRQHandler(void)
{
    HAL_UART_IRQHandler(&huart_log);
}

/** @brief Fin del tramo: lo libera de la cola. */
void HAL_UART_TxCpltCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == BSP_LOG_UART)
    {
        s_tail = (uint16_t)((s_tail + s_chunk) % LOG_QUEUE_SIZE);
        s_busy = 0u;
    }
}

/** @brief Byte recibido: a la cola (si cabe) y se vuelve a escuchar. */
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == BSP_LOG_UART)
    {
        uint16_t next = (uint16_t)((s_rx_head + 1u) % LOG_RX_SIZE);

        if (next != s_rx_tail)                            /* llena: se pierde el byte, no se pisa la cola */
        {
            s_rx_queue[s_rx_head] = s_rx_byte;
            s_rx_head = next;
        }
        (void)HAL_UART_Receive_IT(&huart_log, &s_rx_byte, 1u);
    }
}

/** @brief Ruido o desborde: la HAL corta la recepcion; se rearma para no quedar sorda. */
void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == BSP_LOG_UART)
    {
        (void)HAL_UART_Receive_IT(&huart_log, &s_rx_byte, 1u);
    }
}
