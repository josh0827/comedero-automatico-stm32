# Estándar de código del firmware

Reglas con las que está escrito el comedero. Salen de las normas de Estructuras Computacionales (nada bloqueante, capas, tick sin signo, pin de instrumentación) y de prácticas habituales en firmware. Todo código nuevo las cumple; la compilación y las pruebas comprueban las que se pueden comprobar.

## 1. Capas y dependencias

```
APP  ->  DRV  ->  BSP  ->  HAL de ST / registros
```

- Cada capa solo incluye las de abajo. Ningún driver incluye un `app_*.h` y la BSP no incluye drivers.
- **La capa APP no incluye la HAL ni toca registros.** Solo usa las API de DRV y la de `bsp.h`. Por eso se compila y se prueba en el PC.
- Puertos y pines solo en `bsp_pins.h`; prioridades de interrupción también allí.
- Un módulo por responsabilidad: un periférico por driver y una función del comedero por módulo de aplicación.

## 2. Nombres

| Elemento | Forma | Ejemplo |
|---|---|---|
| Función pública | `CAPA_Modulo_Accion()` | `DRV_Stepper_Move()`, `APP_Feeder_Request()` |
| Tipo | `CAPA_Nombre_t` | `DRV_Ultra_Status_t`, `APP_Meal_t` |
| Constante de enum | mayúsculas con prefijo | `DRV_STORE_OK`, `UI_MEAL_EDIT` |
| Parámetro de configuración | `CFG_` + unidad en el nombre | `CFG_POCKET_PAUSE_MS`, `CFG_LEVEL_LOW_PCT` |
| Pin o periférico de la placa | `BSP_` | `BSP_STEP_PIN`, `BSP_ULTRA_TIM` |
| Constante interna de un módulo | prefijo del módulo | `STEP_PULSE_US`, `STORE_MAGIC` |
| Variable estática de módulo | `s_` | `s_pending`, `s_state` |
| Función interna | `static`, mismo esquema | `static void APP_Feeder_Goto()` |

Sin números mágicos: todo valor con significado lleva nombre y unidad.

## 3. Tipos

- Enteros de `<stdint.h>` y `<stdbool.h>`; nada de `int` desnudo en las interfaces.
- Literales sin signo con `u` (`1000u`).
- Conversiones explícitas cuando se estrecha un tipo: `(uint8_t)(a + b)`.
- Estructuras que se guardan en la flash con tamaño fijo y relleno explícito (`reserved[]`); su tamaño se comprueba con `_Static_assert`.

## 4. Tiempo y máquinas de estado

- Un solo reloj: `BSP_GetTick()`, 1 ms, 32 bits sin signo.
- Toda espera se escribe como `(uint32_t)(now - t0) >= T`. Nunca `now >= t0 + T`: falla al desbordar el tick a los 49 días.
- Cada tarea es una máquina de estados con `enum`, variable de estado y su `t0`. Su `Update(now)` hace una iteración y vuelve; si no le toca, vuelve enseguida.
- **Prohibido bloquear en el superloop:** nada de `HAL_Delay()`, bucles vacíos ni `while` esperando un bit. Lo que necesita tiempo exacto lo hace el hardware (timers, I2C, UART y flash por interrupción).
- Solo se admiten esperas acotadas de la HAL durante la inicialización, antes del superloop (arranque del PLL y del watchdog, menos de 1 ms).
- `main()` pasa el mismo `now` a todas las `Update` de una vuelta.

## 5. Interrupciones

- Prototipos en `bsp_irq.h`; prioridades en `bsp_pins.h` (el motor la más alta).
- Un manejador es corto: lee el registro, guarda lo mínimo, levanta una bandera y vuelve. Nada de `printf`, esperas ni lógica de aplicación.
- Variables compartidas con el superloop: `volatile`, con un solo escritor cada una.
- Cuando el superloop lee varias variables que la ISR actualiza juntas, lo hace en una sección crítica corta que guarda y restaura `PRIMASK` (ver `DRV_Ultra_GetSample()`).
- Colas entre contextos: circulares, de un productor y un consumidor, sin cerrojos (ver `drv_log.c`).

## 6. Memoria

- Sin memoria dinámica (`malloc`) ni recursión: el uso de RAM se conoce al compilar.
- Búferes estáticos con su tamaño en una macro; los índices se comprueban antes de escribir.
- Datos constantes como `static const` para que vivan en la flash.

## 7. Errores

- Lo que puede fallar devuelve `bool` o un `enum` de estado; nunca se ignora un retorno sin `(void)` explícito.
- Los parámetros se validan en la frontera de cada módulo (punteros nulos, rangos, índices).
- Un fallo de un periférico no detiene el resto: la OLED se reintenta cada segundo, el sensor caduca, la flash se reintenta.
- Si el superloop se cuelga, el watchdog reinicia el micro y el siguiente arranque lo registra.

## 8. Configuración

- Todos los parámetros de la aplicación en `app_config.h`, con su unidad y un comentario Doxygen.
- Las relaciones entre parámetros se comprueban con `_Static_assert`: una combinación imposible no compila.
- Si cambia una estructura que se guarda en la flash, se sube `SETTINGS_VERSION`.

## 9. Documentación

- Cada archivo empieza con un bloque Doxygen: `@file`, `@brief`, `@details` y su grupo (`@defgroup` o `@ingroup`).
- Cada función pública se documenta en su cabecera con `@brief`, `@param[in]` / `@param[out]`, `@return` o `@retval`, y `@pre` / `@note` cuando importa el contexto (si bloquea, desde dónde se llama, si es pura).
- Las funciones internas llevan un `@brief` de una línea; los comentarios dentro del código explican el porqué, no el qué.
- Los diagramas de las máquinas de estado van en el bloque de cabecera del `.c`.
- Código y comentarios en ASCII, sin tildes, para que ningún compilador ni terminal los rompa.

## 10. Formato

- 4 espacios, sin tabuladores; llaves en línea propia (estilo Allman).
- Una instrucción por línea; `if` siempre con llaves.
- Guardas de inclusión `NOMBRE_H`.
- Líneas de hasta unas 120 columnas.

## 11. Verificación antes de grabar

1. `pio run`: **0 avisos** con el juego de `-W` de `platformio.ini`.
2. `tests/run_tests.sh all`: 28 de 28, también con ASan y UBSan, y `-fanalyzer` sin hallazgos.
3. Toda función pura nueva entra con su prueba en `tests/test_app.c`.
4. Cambio de comportamiento: subir la versión en `app_version.h` y anotarlo en `CHANGELOG.md`.
