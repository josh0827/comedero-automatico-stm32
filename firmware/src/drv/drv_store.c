/**
 * @file    drv_store.c
 * @brief   Persistencia en flash por interrupcion (HAL_FLASHEx_Erase_IT / HAL_FLASH_Program_IT).
 * @ingroup DRV_STORE
 *
 *   IDLE --Save()--> ERASE -> WAIT_ERASE --ok--> PROGRAM -> WAIT_PROGRAM --+--> VERIFY -> IDLE
 *                                                   ^                      | quedan palabras
 *                                                   +----------------------+
 *   Cualquier error o 100 ms sin respuesta: bloquea la flash y deja FAILED.
 *
 * Las callbacks de la HAL corren en la interrupcion y solo levantan banderas;
 * la siguiente operacion se lanza desde el superloop, porque dentro de la
 * callback la HAL todavia tiene la flash bloqueada.
 */
#include "drv_store.h"
#include "bsp_pins.h"
#include "bsp_irq.h"
#include <string.h>

#define STORE_ADDR          0x080FF800u                 /* ultima pagina del banco 2 */
#define STORE_BANK          FLASH_BANK_2
#define STORE_PAGE          255u
#define STORE_FLASH_KB      1024u                       /* solo vale en la version de 1 MB */
#define STORE_MAGIC         0x434F4D31u                 /* "COM1" */
#define STORE_HEADER_SIZE   16u
#define STORE_TIMEOUT_MS    100u
#define STORE_DWORDS        ((STORE_HEADER_SIZE + DRV_STORE_MAX_SIZE + 7u) / 8u)

typedef struct
{
    uint32_t magic;
    uint32_t size;
    uint32_t crc;
    uint32_t reserved;
} StoreHeader_t;

typedef enum
{
    ST_IDLE = 0,
    ST_ERASE,
    ST_WAIT_ERASE,
    ST_PROGRAM,
    ST_WAIT_PROGRAM,
    ST_VERIFY
} StoreState_t;

static uint64_t s_buf[STORE_DWORDS];          /* imagen de lo que se va a escribir */
static uint32_t s_dwords;                     /* palabras de 64 bits a programar */
static uint32_t s_index;
static StoreState_t s_state;
static DRV_Store_Result_t s_result;
static uint32_t s_t0;
static bool s_available;                      /* la flash tiene el tamano esperado */
static volatile bool s_op_done;
static volatile bool s_op_error;

static void DRV_Store_Finish(DRV_Store_Result_t result);

/* Comprueba el tamano de la flash y habilita su interrupcion. */
void DRV_Store_Init(void)
{
    s_available = (*(const uint16_t *)FLASHSIZE_BASE == STORE_FLASH_KB);
    s_state     = ST_IDLE;
    s_result    = DRV_STORE_IDLE;
    HAL_NVIC_SetPriority(FLASH_IRQn, BSP_IRQ_PRIO_FLASH, 0);
    HAL_NVIC_EnableIRQ(FLASH_IRQn);
}

/* Copia el bloque guardado en 'dst' si la firma, el tamano y el CRC coinciden. */
bool DRV_Store_Load(void *dst, uint32_t size)
{
    const StoreHeader_t *hdr = (const StoreHeader_t *)STORE_ADDR;
    const uint8_t *payload   = (const uint8_t *)(STORE_ADDR + STORE_HEADER_SIZE);

    if (!s_available || (dst == 0) || (size > DRV_STORE_MAX_SIZE))
    {
        return false;
    }
    if ((hdr->magic != STORE_MAGIC) || (hdr->size != size) || (hdr->crc != DRV_Store_Crc32(payload, size)))
    {
        return false;                                  /* pagina borrada (0xFF) o de otra version */
    }
    memcpy(dst, payload, size);
    return true;
}

/* Prepara la imagen y arranca el borrado. Vuelve enseguida. */
bool DRV_Store_Save(const void *src, uint32_t size)
{
    StoreHeader_t hdr;

    if (!s_available || (s_state != ST_IDLE) || (src == 0) || (size > DRV_STORE_MAX_SIZE))
    {
        return false;
    }
    hdr.magic    = STORE_MAGIC;
    hdr.size     = size;
    hdr.crc      = DRV_Store_Crc32(src, size);
    hdr.reserved = 0xFFFFFFFFu;

    memset(s_buf, 0xFF, sizeof s_buf);
    memcpy(s_buf, &hdr, STORE_HEADER_SIZE);
    memcpy((uint8_t *)s_buf + STORE_HEADER_SIZE, src, size);
    s_dwords = (STORE_HEADER_SIZE + size + 7u) / 8u;
    s_index  = 0u;
    s_result = DRV_STORE_BUSY;
    s_state  = ST_ERASE;
    return true;
}

/* Una operacion de flash por llamada. */
void DRV_Store_Update(uint32_t now)
{
    bool timeout = (uint32_t)(now - s_t0) >= STORE_TIMEOUT_MS;

    switch (s_state)
    {
        case ST_ERASE:
        {
            FLASH_EraseInitTypeDef erase = {0};

            erase.TypeErase = FLASH_TYPEERASE_PAGES;
            erase.Banks     = STORE_BANK;
            erase.Page      = STORE_PAGE;
            erase.NbPages   = 1u;
            (void)HAL_FLASH_Unlock();
            __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_ALL_ERRORS);   /* tras el reset puede quedar PGSERR u OPTVERR */
            s_op_done  = false;
            s_op_error = false;
            s_t0       = now;
            if (HAL_FLASHEx_Erase_IT(&erase) != HAL_OK)
            {
                DRV_Store_Finish(DRV_STORE_FAILED);
            }
            else
            {
                s_state = ST_WAIT_ERASE;
            }
            break;
        }

        case ST_WAIT_ERASE:
            if (s_op_error || timeout)
            {
                DRV_Store_Finish(DRV_STORE_FAILED);
            }
            else if (s_op_done)
            {
                s_state = ST_PROGRAM;
            }
            break;

        case ST_PROGRAM:
            s_op_done  = false;
            s_op_error = false;
            s_t0       = now;
            if (HAL_FLASH_Program_IT(FLASH_TYPEPROGRAM_DOUBLEWORD, STORE_ADDR + 8u * s_index, s_buf[s_index]) != HAL_OK)
            {
                DRV_Store_Finish(DRV_STORE_FAILED);
            }
            else
            {
                s_state = ST_WAIT_PROGRAM;
            }
            break;

        case ST_WAIT_PROGRAM:
            if (s_op_error || timeout)
            {
                DRV_Store_Finish(DRV_STORE_FAILED);
            }
            else if (s_op_done)
            {
                s_index++;
                s_state = (s_index < s_dwords) ? ST_PROGRAM : ST_VERIFY;
            }
            break;

        case ST_VERIFY:
            DRV_Store_Finish((memcmp((const void *)STORE_ADDR, s_buf, s_dwords * 8u) == 0)
                             ? DRV_STORE_OK : DRV_STORE_FAILED);
            break;

        case ST_IDLE:
        default:
            break;
    }
}

DRV_Store_Result_t DRV_Store_Result(void)
{
    return s_result;
}

/* CRC-32 (polinomio 0xEDB88320, el de Ethernet y ZIP), bit a bit: son pocos bytes. */
uint32_t DRV_Store_Crc32(const void *data, uint32_t size)
{
    const uint8_t *p = (const uint8_t *)data;
    uint32_t crc = 0xFFFFFFFFu;
    uint32_t i;
    uint8_t bit;

    for (i = 0; i < size; i++)
    {
        crc ^= p[i];
        for (bit = 0; bit < 8u; bit++)
        {
            crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
        }
    }
    return ~crc;
}

/** @brief Bloquea la flash y deja el resultado. */
static void DRV_Store_Finish(DRV_Store_Result_t result)
{
    (void)HAL_FLASH_Lock();
    s_result = result;
    s_state  = ST_IDLE;
}

/* ---------------- Interrupcion y callbacks de la HAL ---------------- */

void FLASH_IRQHandler(void)
{
    HAL_FLASH_IRQHandler();
}

/* Al borrar, la HAL llama con el numero de pagina mientras quedan paginas y con
   0xFFFFFFFF al terminar; al programar, con la direccion escrita. */
void HAL_FLASH_EndOfOperationCallback(uint32_t ReturnValue)
{
    if ((s_state != ST_WAIT_ERASE) || (ReturnValue == 0xFFFFFFFFu))
    {
        s_op_done = true;
    }
}

void HAL_FLASH_OperationErrorCallback(uint32_t ReturnValue)
{
    (void)ReturnValue;
    s_op_error = true;
}
