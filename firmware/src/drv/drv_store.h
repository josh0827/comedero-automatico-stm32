/**
 * @file    drv_store.h
 * @brief   Guarda un bloque de configuracion en la ultima pagina de la flash.
 *
 * @details
 * Usa la ultima pagina del banco 2 (0x080FF800, 2 KB). El programa corre
 * desde el banco 1, y la L476 puede leer un banco mientras borra el otro, asi
 * que el borrado (unos 22 ms) y la escritura van por interrupcion sin frenar
 * el superloop. El bloque lleva firma, tamano y CRC-32: si algo no cuadra al
 * leerlo, DRV_Store_Load() devuelve false y la aplicacion usa sus valores
 * por defecto.
 *
 * Formato en flash: cabecera de 16 bytes (firma "COM1", tamano, CRC-32 y una
 * palabra reservada) seguida de los datos, en dobles palabras de 64 bits.
 *
 * @defgroup DRV_STORE Persistencia en flash
 * @ingroup  DRV
 * @{
 */
#ifndef DRV_STORE_H
#define DRV_STORE_H

#include <stdbool.h>
#include <stdint.h>

#define DRV_STORE_MAX_SIZE   240u     /**< bytes de datos utiles por bloque */

/** @brief Estado de la ultima escritura. */
typedef enum
{
    DRV_STORE_IDLE = 0,    /**< sin escritura pendiente desde el arranque */
    DRV_STORE_BUSY,        /**< borrando o programando */
    DRV_STORE_OK,          /**< la ultima escritura se verifico */
    DRV_STORE_FAILED       /**< la ultima escritura fallo; los datos siguen en RAM */
} DRV_Store_Result_t;

/**
 * @brief  Comprueba el tamano de la flash y habilita su interrupcion.
 * @note   En una variante sin 1 MB de flash el modulo se desactiva solo:
 *         Load y Save devuelven false y los ajustes viven en RAM.
 */
void               DRV_Store_Init(void);

/**
 * @brief  Copia el bloque guardado en @p dst si firma, tamano y CRC coinciden.
 * @param[out] dst   Destino (no puede ser NULL).
 * @param[in]  size  Bytes esperados; debe ser el mismo tamano que se guardo.
 * @retval true   Bloque valido copiado.
 * @retval false  Pagina borrada, de otro tamano o corrupta; @p dst no se toca.
 */
bool               DRV_Store_Load(void *dst, uint32_t size);

/**
 * @brief  Prepara la imagen del bloque y arranca el borrado. Vuelve enseguida.
 * @param[in] src   Datos a guardar; se copian, el llamador puede cambiarlos despues.
 * @param[in] size  Bytes, hasta DRV_STORE_MAX_SIZE.
 * @retval true   Escritura en marcha: seguirla con DRV_Store_Result().
 * @retval false  Ocupado, flash no disponible o parametros invalidos.
 */
bool               DRV_Store_Save(const void *src, uint32_t size);

/**
 * @brief  FSM de borrado, programacion y verificacion: una operacion por llamada.
 * @param[in] now  Tick actual en ms (vigila un tiempo maximo de 100 ms por operacion).
 * @note   Contexto: superloop. Las callbacks de la HAL solo levantan banderas.
 */
void               DRV_Store_Update(uint32_t now);

/**
 * @brief  Resultado de la ultima escritura.
 * @return Estado actual (ver DRV_Store_Result_t).
 */
DRV_Store_Result_t DRV_Store_Result(void);

/**
 * @brief  CRC-32 (polinomio reflejado 0xEDB88320, el de Ethernet y ZIP).
 * @param[in] data  Datos.
 * @param[in] size  Bytes.
 * @return CRC final (complementado), igual que zlib crc32().
 * @note   Funcion pura: se prueba en el PC.
 */
uint32_t           DRV_Store_Crc32(const void *data, uint32_t size);

/** @} */

#endif /* DRV_STORE_H */
