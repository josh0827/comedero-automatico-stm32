/**
 * @file    drv_oled.c
 * @brief   SSD1306 128 x 64 por I2C1 con transferencias por interrupcion.
 * @ingroup DRV_OLED
 *
 * La pantalla se escribe en modo de direccionamiento por paginas: para cada
 * pagina se mandan 3 bytes de comando (pagina y columna) y luego sus 128
 * bytes de datos. Ese modo existe igual en la SH1106 de las pantallas de
 * 1,3", asi que basta cambiar OLED_COL_OFFSET a 2 para usar una de esas.
 *
 * Maquina de estados (una transicion por llamada a DRV_OLED_Update):
 *
 *   POWER_WAIT --100 ms--> INIT_SEND -> INIT_WAIT --ok--> IDLE
 *        ^                                  |               | Present() y
 *        |                                error             v paginas distintas
 *      ERROR <--error o 50 ms sin respuesta-- PAGE_CMD -> PAGE_CMD_WAIT
 *        (1 s y reinicia I2C)                 PAGE_DATA -> PAGE_DATA_WAIT --> siguiente pagina o IDLE
 */
#include "drv_oled.h"
#include "bsp_pins.h"
#include "bsp_irq.h"
#include "font5x7.h"
#include "drv_log.h"
#include <string.h>

/* ---------------- Configuracion del modulo ---------------- */
#define OLED_LOG_FAILS      8u           /* fallos seguidos que se avisan por el log */
#define OLED_COL_OFFSET     0u           /* 0 = SSD1306 (0,96"); 2 = SH1106 (1,3") */
#define OLED_ROTATE_180     0            /* 1 si la pantalla queda montada al reves */
#define OLED_TIMING_400K    0x00702991u  /* 400 kHz con PCLK1 = 80 MHz */
#define OLED_TIMING_100K    0x10909CECu  /* 100 kHz: por si los cables son largos */
#define OLED_POWER_UP_MS    100u         /* la SSD1306 pide tiempo tras alimentarse */
#define OLED_XFER_TIMEOUT_MS 50u         /* una pagina tarda ~3,5 ms a 400 kHz */
#define OLED_RETRY_MS       1000u
#define OLED_PAGES          (DRV_OLED_HEIGHT / 8u)
#define OLED_CTRL_CMD       0x00u        /* byte de control: siguen comandos */
#define OLED_CTRL_DATA      0x40u        /* byte de control: siguen datos de pantalla */

typedef enum
{
    OLED_POWER_WAIT = 0,
    OLED_INIT_SEND,
    OLED_INIT_WAIT,
    OLED_IDLE,
    OLED_PAGE_CMD,
    OLED_PAGE_CMD_WAIT,
    OLED_PAGE_DATA,
    OLED_PAGE_DATA_WAIT,
    OLED_ERROR
} OledState_t;

typedef enum
{
    XFER_IDLE = 0,
    XFER_BUSY,
    XFER_DONE,
    XFER_ERROR
} XferState_t;

static const uint8_t oled_init_cmds[] =
{
    0xAE,                       /* pantalla apagada mientras se configura */
    0xD5, 0x80,                 /* divisor del reloj interno */
    0xA8, 0x3F,                 /* 64 filas */
    0xD3, 0x00,                 /* sin desplazamiento vertical */
    0x40,                       /* primera fila = 0 */
    0x8D, 0x14,                 /* bomba de carga encendida (alimentacion de 3,3 V) */
    0x20, 0x02,                 /* direccionamiento por paginas */
#if OLED_ROTATE_180
    0xA0, 0xC0,                 /* columnas y filas en orden directo */
#else
    0xA1, 0xC8,                 /* columnas y filas invertidas: orientacion habitual */
#endif
    0xDA, 0x12,                 /* conexion de filas para 128 x 64 */
    0x81, 0xCF,                 /* contraste */
    0xD9, 0xF1,                 /* precarga */
    0xDB, 0x40,                 /* nivel VCOMH */
    0xA4,                       /* muestra la RAM */
    0xA6,                       /* sin invertir colores */
    0x2E,                       /* sin desplazamiento automatico */
    0xAF                        /* pantalla encendida */
};

static I2C_HandleTypeDef hi2c_oled;
static uint8_t s_fb[OLED_PAGES][DRV_OLED_WIDTH];     /* donde dibuja la aplicacion */
static uint8_t s_sent[OLED_PAGES][DRV_OLED_WIDTH];   /* lo que ya tiene la pantalla */
static uint8_t s_page_cmd[3];

static OledState_t s_state;
static volatile XferState_t s_xfer;
static uint32_t s_t0;              /* inicio del estado actual */
static uint8_t  s_dirty;           /* paginas pendientes de enviar, un bit por pagina */
static uint8_t  s_page;            /* pagina en envio */
static bool     s_present;         /* la aplicacion pidio mostrar el framebuffer */
static bool     s_force_full;      /* tras iniciar hay que mandar todas las paginas */
static bool     s_online;
/* Direccion (7 bits) y velocidad que se prueban, por turnos, hasta que la
   pantalla conteste. La primera que funcione se queda. */
typedef struct
{
    uint8_t  addr;
    uint16_t khz;
    uint32_t timing;
} OledTry_t;

static const OledTry_t oled_tries[] =
{
    { 0x3Cu, 400u, OLED_TIMING_400K },
    { 0x3Du, 400u, OLED_TIMING_400K },
    { 0x3Cu, 100u, OLED_TIMING_100K },
    { 0x3Du, 100u, OLED_TIMING_100K },
};
#define OLED_TRIES          (sizeof oled_tries / sizeof oled_tries[0])

static uint8_t  s_try;             /* combinacion en uso */
static bool     s_addr_found;      /* ya contesto alguna vez: no se cambia */
static uint8_t  s_fails;           /* fallos seguidos, para no llenar el log */
static uint32_t s_last_err;        /* ErrorCode de la HAL en el ultimo fallo */

static void DRV_OLED_I2C_Init(void);
static bool DRV_OLED_Start(uint8_t control, const uint8_t *data, uint16_t len);
static void DRV_OLED_Goto(OledState_t next, uint32_t now);
static uint8_t DRV_OLED_DirtyPages(void);
static uint8_t DRV_OLED_NextPage(uint8_t mask, uint8_t from);
static void DRV_OLED_LogFail(void);

/* Deja SCL y SDA como entradas con pull-down mientras la pantalla se alimenta:
   al final de la espera solo leen 1 si hay un modulo alimentado con sus
   resistencias de pull-up en esas lineas. Luego se configura I2C1. */
void DRV_OLED_Init(void)
{
    GPIO_InitTypeDef gpio = {0};

    gpio.Pin  = BSP_OLED_SCL_PIN | BSP_OLED_SDA_PIN;
    gpio.Mode = GPIO_MODE_INPUT;
    gpio.Pull = GPIO_PULLDOWN;
    HAL_GPIO_Init(BSP_OLED_SCL_PORT, &gpio);

    memset(s_fb, 0, sizeof s_fb);
    s_xfer       = XFER_IDLE;
    s_try        = 0u;
    s_addr_found = false;
    s_fails      = 0u;
    s_state      = OLED_POWER_WAIT;
    s_t0         = HAL_GetTick();
}

/* Una transicion de la FSM por llamada. */
void DRV_OLED_Update(uint32_t now)
{
    XferState_t xfer = s_xfer;
    bool timeout = (uint32_t)(now - s_t0) >= OLED_XFER_TIMEOUT_MS;

    switch (s_state)
    {
        case OLED_POWER_WAIT:
            if ((uint32_t)(now - s_t0) >= OLED_POWER_UP_MS)
            {
                DRV_Log_Printf("OLED: con pull-down SCL=%u SDA=%u (1 = hay pull-up del modulo)\r\n",
                               (unsigned)HAL_GPIO_ReadPin(BSP_OLED_SCL_PORT, BSP_OLED_SCL_PIN),
                               (unsigned)HAL_GPIO_ReadPin(BSP_OLED_SDA_PORT, BSP_OLED_SDA_PIN));
                DRV_OLED_I2C_Init();
                DRV_OLED_Goto(OLED_INIT_SEND, now);
            }
            break;

        case OLED_INIT_SEND:
            DRV_OLED_Goto(DRV_OLED_Start(OLED_CTRL_CMD, oled_init_cmds, sizeof oled_init_cmds)
                          ? OLED_INIT_WAIT : OLED_ERROR, now);
            break;

        case OLED_INIT_WAIT:
            if (xfer == XFER_DONE)
            {
                DRV_Log_Printf("OLED: contesta en 0x%02X a %u kHz\r\n",
                               oled_tries[s_try].addr, oled_tries[s_try].khz);
                s_addr_found = true;
                s_fails      = 0u;
                s_online     = true;
                s_force_full = true;
                s_present    = true;                  /* manda lo que haya en el framebuffer */
                DRV_OLED_Goto(OLED_IDLE, now);
            }
            else if ((xfer == XFER_ERROR) || timeout)
            {
                DRV_OLED_Goto(OLED_ERROR, now);
            }
            break;

        case OLED_IDLE:
            if (s_present)
            {
                s_present = false;
                s_dirty   = DRV_OLED_DirtyPages();
                if (s_dirty != 0u)
                {
                    s_page = DRV_OLED_NextPage(s_dirty, 0u);
                    DRV_OLED_Goto(OLED_PAGE_CMD, now);
                }
            }
            break;

        case OLED_PAGE_CMD:
            s_page_cmd[0] = (uint8_t)(0xB0u | s_page);                    /* pagina */
            s_page_cmd[1] = (uint8_t)(0x00u | (OLED_COL_OFFSET & 0x0Fu)); /* columna, nibble bajo */
            s_page_cmd[2] = (uint8_t)(0x10u | (OLED_COL_OFFSET >> 4));    /* columna, nibble alto */
            DRV_OLED_Goto(DRV_OLED_Start(OLED_CTRL_CMD, s_page_cmd, sizeof s_page_cmd)
                          ? OLED_PAGE_CMD_WAIT : OLED_ERROR, now);
            break;

        case OLED_PAGE_CMD_WAIT:
            if (xfer == XFER_DONE)
            {
                memcpy(s_sent[s_page], s_fb[s_page], DRV_OLED_WIDTH);  /* se envia la copia: */
                DRV_OLED_Goto(OLED_PAGE_DATA, now);                    /* la app puede seguir dibujando */
            }
            else if ((xfer == XFER_ERROR) || timeout)
            {
                DRV_OLED_Goto(OLED_ERROR, now);
            }
            break;

        case OLED_PAGE_DATA:
            DRV_OLED_Goto(DRV_OLED_Start(OLED_CTRL_DATA, s_sent[s_page], DRV_OLED_WIDTH)
                          ? OLED_PAGE_DATA_WAIT : OLED_ERROR, now);
            break;

        case OLED_PAGE_DATA_WAIT:
            if (xfer == XFER_DONE)
            {
                s_dirty &= (uint8_t)~(1u << s_page);
                if (s_dirty != 0u)
                {
                    s_page = DRV_OLED_NextPage(s_dirty, (uint8_t)(s_page + 1u));
                    DRV_OLED_Goto(OLED_PAGE_CMD, now);
                }
                else
                {
                    DRV_OLED_Goto(OLED_IDLE, now);
                }
            }
            else if ((xfer == XFER_ERROR) || timeout)
            {
                DRV_OLED_Goto(OLED_ERROR, now);
            }
            break;

        case OLED_ERROR:
        default:
            s_online = false;
            if ((uint32_t)(now - s_t0) >= OLED_RETRY_MS)
            {
                if (!s_addr_found)
                {
                    s_try = (uint8_t)((s_try + 1u) % OLED_TRIES);
                }
                (void)HAL_I2C_DeInit(&hi2c_oled);     /* reinicia el periferico por si quedo colgado */
                DRV_OLED_I2C_Init();
                DRV_OLED_Goto(OLED_INIT_SEND, now);
            }
            break;
    }
}

/* true si la ultima inicializacion fue respondida. */
bool DRV_OLED_IsOnline(void)
{
    return s_online;
}

/* ---------------- Dibujo en el framebuffer ---------------- */

/* Borra el framebuffer (no envia nada hasta Present). */
void DRV_OLED_Clear(void)
{
    memset(s_fb, 0, sizeof s_fb);
}

/* Enciende o apaga un pixel; fuera de la pantalla no hace nada. */
void DRV_OLED_Pixel(int16_t x, int16_t y, bool on)
{
    uint8_t bit;

    if ((x < 0) || (y < 0) || (x >= (int16_t)DRV_OLED_WIDTH) || (y >= (int16_t)DRV_OLED_HEIGHT))
    {
        return;
    }
    bit = (uint8_t)(1u << ((uint16_t)y & 7u));
    if (on)
    {
        s_fb[(uint16_t)y >> 3][x] |= bit;
    }
    else
    {
        s_fb[(uint16_t)y >> 3][x] &= (uint8_t)~bit;
    }
}

/* Rectangulo relleno. */
void DRV_OLED_FillRect(int16_t x, int16_t y, int16_t w, int16_t h, bool on)
{
    int16_t i, j;

    for (j = y; j < (y + h); j++)
    {
        for (i = x; i < (x + w); i++)
        {
            DRV_OLED_Pixel(i, j, on);
        }
    }
}

/* Contorno de un rectangulo. */
void DRV_OLED_Rect(int16_t x, int16_t y, int16_t w, int16_t h)
{
    DRV_OLED_FillRect(x, y, w, 1, true);
    DRV_OLED_FillRect(x, (int16_t)(y + h - 1), w, 1, true);
    DRV_OLED_FillRect(x, y, 1, h, true);
    DRV_OLED_FillRect((int16_t)(x + w - 1), y, 1, h, true);
}

/* Invierte una zona: sirve para resaltar la opcion o el campo elegido. */
void DRV_OLED_InvertRect(int16_t x, int16_t y, int16_t w, int16_t h)
{
    int16_t i, j;

    for (j = y; j < (y + h); j++)
    {
        for (i = x; i < (x + w); i++)
        {
            if ((i >= 0) && (j >= 0) && (i < (int16_t)DRV_OLED_WIDTH) && (j < (int16_t)DRV_OLED_HEIGHT))
            {
                s_fb[(uint16_t)j >> 3][i] ^= (uint8_t)(1u << ((uint16_t)j & 7u));
            }
        }
    }
}

/* Escribe texto con la fuente 5 x 7 ampliada 'scale' veces. Devuelve el ancho en pixeles. */
int16_t DRV_OLED_Text(int16_t x, int16_t y, const char *s, uint8_t scale)
{
    int16_t start = x;
    uint8_t col, row;

    if (scale == 0u)
    {
        scale = 1u;
    }
    for (; *s != '\0'; s++)
    {
        uint8_t c = (uint8_t)*s;
        const uint8_t *glyph;

        if ((c < FONT_FIRST_CHAR) || (c > FONT_LAST_CHAR))
        {
            c = (uint8_t)'?';
        }
        glyph = &font5x7[(c - FONT_FIRST_CHAR) * FONT_WIDTH];
        for (col = 0; col < FONT_WIDTH; col++)
        {
            for (row = 0; row < FONT_HEIGHT; row++)
            {
                if ((glyph[col] & (1u << row)) != 0u)
                {
                    DRV_OLED_FillRect((int16_t)(x + col * scale), (int16_t)(y + row * scale), scale, scale, true);
                }
            }
        }
        x = (int16_t)(x + (FONT_WIDTH + FONT_SPACING) * scale);
    }
    return (x > start) ? (int16_t)(x - start - scale) : 0;
}

/* Ancho que ocuparia un texto, para centrarlo. */
int16_t DRV_OLED_TextWidth(const char *s, uint8_t scale)
{
    int16_t n = (int16_t)strlen(s);

    if (scale == 0u)
    {
        scale = 1u;
    }
    return (n > 0) ? (int16_t)(n * (int16_t)(FONT_WIDTH + FONT_SPACING) * scale - scale) : 0;
}

/* El framebuffer esta completo: la FSM enviara las paginas que cambiaron. */
void DRV_OLED_Present(void)
{
    s_present = true;
}

/* ---------------- Internas ---------------- */

/** @brief Pines PB8/PB9 en open drain y I2C1 a 400 kHz con sus interrupciones. */
static void DRV_OLED_I2C_Init(void)
{
    GPIO_InitTypeDef gpio = {0};

    gpio.Pin       = BSP_OLED_SCL_PIN | BSP_OLED_SDA_PIN;
    gpio.Mode      = GPIO_MODE_AF_OD;
    gpio.Pull      = GPIO_PULLUP;          /* debil; el modulo trae sus resistencias */
    gpio.Speed     = GPIO_SPEED_FREQ_VERY_HIGH;
    gpio.Alternate = BSP_OLED_AF;
    HAL_GPIO_Init(BSP_OLED_SCL_PORT, &gpio);

    BSP_OLED_I2C_CLK_ENABLE();
    hi2c_oled.Instance              = BSP_OLED_I2C;
    hi2c_oled.Init.Timing           = oled_tries[s_try].timing;
    hi2c_oled.Init.OwnAddress1      = 0u;
    hi2c_oled.Init.AddressingMode   = I2C_ADDRESSINGMODE_7BIT;
    hi2c_oled.Init.DualAddressMode  = I2C_DUALADDRESS_DISABLE;
    hi2c_oled.Init.OwnAddress2      = 0u;
    hi2c_oled.Init.OwnAddress2Masks = I2C_OA2_NOMASK;
    hi2c_oled.Init.GeneralCallMode  = I2C_GENERALCALL_DISABLE;
    hi2c_oled.Init.NoStretchMode    = I2C_NOSTRETCH_DISABLE;
    (void)HAL_I2C_Init(&hi2c_oled);
    (void)HAL_I2CEx_ConfigAnalogFilter(&hi2c_oled, I2C_ANALOGFILTER_ENABLE);

    HAL_NVIC_SetPriority(BSP_OLED_I2C_EV_IRQn, BSP_IRQ_PRIO_I2C, 0);
    HAL_NVIC_SetPriority(BSP_OLED_I2C_ER_IRQn, BSP_IRQ_PRIO_I2C, 0);
    HAL_NVIC_EnableIRQ(BSP_OLED_I2C_EV_IRQn);
    HAL_NVIC_EnableIRQ(BSP_OLED_I2C_ER_IRQn);
}

/** @brief Lanza una escritura I2C por interrupcion: byte de control + datos. */
static bool DRV_OLED_Start(uint8_t control, const uint8_t *data, uint16_t len)
{
    s_xfer = XFER_BUSY;
    if (HAL_I2C_Mem_Write_IT(&hi2c_oled, (uint16_t)(oled_tries[s_try].addr << 1), control,
                             I2C_MEMADD_SIZE_8BIT, (uint8_t *)data, len) != HAL_OK)
    {
        s_xfer = XFER_ERROR;
        return false;
    }
    return true;
}

/** @brief Cambia de estado y apunta cuando empezo. */
static void DRV_OLED_Goto(OledState_t next, uint32_t now)
{
    if ((next == OLED_ERROR) && (s_state != OLED_ERROR))
    {
        s_online   = false;
        s_last_err = hi2c_oled.ErrorCode;
        DRV_OLED_LogFail();
    }
    s_state = next;
    s_t0    = now;
}

/* Avisa por el log de por que fallo, con el nivel de las lineas (en reposo
   las dos deben leer 1). Solo los primeros fallos seguidos, para no llenarlo. */
static void DRV_OLED_LogFail(void)
{
    const char *why;

    if (s_fails >= OLED_LOG_FAILS)
    {
        return;
    }
    s_fails++;
    if ((s_last_err & HAL_I2C_ERROR_AF) != 0u)
    {
        why = "nadie contesta (NACK)";
    }
    else if ((s_last_err & (HAL_I2C_ERROR_BERR | HAL_I2C_ERROR_ARLO)) != 0u)
    {
        why = "error de bus";
    }
    else if (s_xfer == XFER_BUSY)
    {
        why = "la transferencia no termina";
    }
    else
    {
        why = "bus ocupado (linea en 0)";
    }
    DRV_Log_Printf("OLED: fallo en 0x%02X a %u kHz: %s, err 0x%02lX, SCL=%u SDA=%u\r\n",
                   oled_tries[s_try].addr, oled_tries[s_try].khz, why, (unsigned long)s_last_err,
                   (unsigned)HAL_GPIO_ReadPin(BSP_OLED_SCL_PORT, BSP_OLED_SCL_PIN),
                   (unsigned)HAL_GPIO_ReadPin(BSP_OLED_SDA_PORT, BSP_OLED_SDA_PIN));
}

/** @brief Mascara de paginas cuyo contenido difiere de lo ya enviado. */
static uint8_t DRV_OLED_DirtyPages(void)
{
    uint8_t mask = 0u;
    uint8_t p;

    for (p = 0; p < OLED_PAGES; p++)
    {
        if (s_force_full || (memcmp(s_fb[p], s_sent[p], DRV_OLED_WIDTH) != 0))
        {
            mask |= (uint8_t)(1u << p);
        }
    }
    s_force_full = false;
    return mask;
}

/** @brief Primera pagina marcada a partir de 'from' (vuelve a 0 si hace falta). */
static uint8_t DRV_OLED_NextPage(uint8_t mask, uint8_t from)
{
    uint8_t i;

    for (i = 0; i < OLED_PAGES; i++)
    {
        uint8_t p = (uint8_t)((from + i) % OLED_PAGES);
        if ((mask & (1u << p)) != 0u)
        {
            return p;
        }
    }
    return 0u;
}

/* ---------------- Interrupciones y callbacks de la HAL ---------------- */

void I2C1_EV_IRQHandler(void)
{
    HAL_I2C_EV_IRQHandler(&hi2c_oled);
}

void I2C1_ER_IRQHandler(void)
{
    HAL_I2C_ER_IRQHandler(&hi2c_oled);
}

/* La HAL llama a estas funciones desde la interrupcion. Si otro modulo usa
   I2C, hay que repartir aqui segun hi2c->Instance. */
void HAL_I2C_MemTxCpltCallback(I2C_HandleTypeDef *hi2c)
{
    if (hi2c->Instance == BSP_OLED_I2C)
    {
        s_xfer = XFER_DONE;
    }
}

void HAL_I2C_ErrorCallback(I2C_HandleTypeDef *hi2c)
{
    if (hi2c->Instance == BSP_OLED_I2C)
    {
        s_xfer = XFER_ERROR;           /* sin pantalla: NACK de la direccion */
    }
}
