# Defensa del comedero: reloj, periféricos y timers

Respuestas a lo que pregunta el profesor, con el archivo donde está cada valor.

## 1. Reloj del sistema

### A qué frecuencia trabaja

**80 MHz**, el máximo del STM32L476.

### Cómo se configuró (`bsp/bsp.c`, `BSP_Clock_Init`)

```
MSI 4 MHz ──► PLL: /M=1 ──► 4 MHz ──► xN=40 ──► VCO 160 MHz ──► /R=2 ──► SYSCLK 80 MHz
                                                                          │
                              AHB /1 ──► HCLK 80 MHz (CPU, SysTick) ◄─────┘
                              APB1 /1 ──► PCLK1 80 MHz (TIM2, TIM3, I2C1, USART2)
                              APB2 /1 ──► PCLK2 80 MHz
```

Paso a paso:
1. Al reset el micro arranca con el **MSI a 4 MHz** (oscilador interno). `HAL_Init()` pone el SysTick a 1 ms con esos 4 MHz.
2. Se activa el reloj del bloque **PWR** y se pide el **rango de tensión 1**. Sin él, el núcleo no puede pasar de 26 MHz.
3. Se configura el **PLL** con el MSI como fuente: M = 1, N = 40, R = 2. La salida R es la que alimenta el sistema: 4 × 40 / 2 = **80 MHz**. P y Q no se usan, pero se rellenan, porque con PLLQ = 0 la HAL pisa PLLR y el reloj queda en 20 MHz.
4. `HAL_RCC_ClockConfig` cambia SYSCLK al PLL, deja los divisores AHB, APB1 y APB2 en 1 y pone **4 ciclos de espera en la flash**, que es lo que exige 80 MHz en rango 1.
5. Esa misma función actualiza `SystemCoreClock` y rehace el SysTick para la nueva frecuencia.

### Cómo se sabe que da 80 MHz

- **Por cálculo:** 4 MHz × 40 / 2 = 80 MHz.
- **Por el registro de arranque:** al encender, el firmware escribe por el puerto serie `Reloj: SYSCLK 80000000 Hz, PCLK1 80000000 Hz, PCLK2 80000000 Hz`. `HAL_RCC_GetSysClockFreq()` no repite un número fijo: lee los registros del RCC (fuente activa del sistema, M, N y R del PLL) y calcula la frecuencia.
- **Midiendo:** con el analizador lógico en el TRIG (PC7) se ve un pulso de 10 µs cada 60 ms, justo lo que da TIM3 contando a 1 MHz.

### Regla de los timers

Si el divisor del APB es 1, los timers reciben la misma frecuencia del bus. Si es mayor que 1, reciben el doble. Aquí APB1 va a /1, así que **TIM2 y TIM3 cuentan con 80 MHz**.

## 2. Periféricos y su inicialización

Orden en `main.c`: primero el reloj (`BSP_Init`), después los drivers y al final la aplicación. El reloj va primero porque cada driver calcula sus divisores con `HAL_RCC_GetPCLK1Freq()`. Si se inicializaran antes, los calcularían con 4 MHz.

| Periférico | Para qué | Pines | Configuración clave | Cómo trabaja |
|---|---|---|---|---|
| RCC + PWR | reloj del sistema | | MSI → PLL 80 MHz, rango 1 | |
| GPIO A, B, C | LED, botones, zumbador, 74HC595, DIR/EN, pin de instrumentación | varios | salidas push-pull con el nivel de reposo escrito antes; botones como entrada con pull-up | consulta |
| SysTick | base de tiempo de 1 ms para todas las FSM | | ver tabla de timers | interrupción |
| TIM2 | pulsos STEP del A4988 | PB10 (AF1) | PWM modo 2, 1 MHz | interrupción por paso |
| TIM3 | disparo y medida del HC-SR04 | PC7 TRIG (AF2), PB4 ECHO (AF2) | PWM modo 1 + captura en ambos flancos | interrupción |
| I2C1 | pantalla OLED SSD1306 | PB8 SCL, PB9 SDA (AF4) | 400 kHz (TIMINGR = 0x00702991), direcciones de 7 bits | interrupción (`HAL_I2C_Mem_Write_IT`) |
| USART2 | registro y consola de órdenes por el COM virtual del ST-LINK | PA2 TX, PA3 RX (AF7) | 115200 8N1, sobremuestreo ×16 | interrupción: envío con `HAL_UART_Transmit_IT` por tramos y recepción con `HAL_UART_Receive_IT` de 1 byte que se rearma en cada byte; una cola circular por sentido |
| RTC | hora del día para las comidas | | LSE 32,768 kHz (si no arranca en 3 s, LSI 32 kHz) | consulta |
| FLASH | guardar los ajustes | dirección 0x080FF800 (banco 2, página 255) | borrado y escritura de dobles palabras | interrupción (`Erase_IT`, `Program_IT`) |
| IWDG | reiniciar el micro si el superloop se cuelga | | LSI 32 kHz, prescaler 32, recarga 999 → 1 s | se refresca al final de cada vuelta (`BSP_Watchdog_Kick`) |
| RCC_CSR | saber por qué se reinició la placa | | banderas de reset, se leen y se borran en `BSP_Init` | consulta, una vez al arrancar |

Prioridades en el NVIC (menor número = más prioridad): TIM2 = 1, TIM3 = 2, I2C1 = 3, USART2 = 4, FLASH = 5, SysTick = 15. El motor va primero porque un paso retrasado se oye.

Dos valores que pueden preguntar:
- **USART2:** BRR = 80 000 000 / 115 200 = 694,4 → 694. Da 115 274 baudios, un 0,06 % de error.
- **I2C1:** 0x00702991 es el valor que da la herramienta de ST (CubeMX) para modo rápido, 400 kHz, con 80 MHz de entrada.

## 3. Timers

### Fórmula

```
f_cuenta = f_timer / (PSC + 1)
f_desborde = f_timer / ((PSC + 1) × (ARR + 1))
```

En los dos timers el prescaler sale del código así:

```c
Prescaler = (HAL_RCC_GetPCLK1Freq() / 1000000u) - 1u;   // 80 000 000 / 1 000 000 - 1 = 79
```

PSC = 79 divide 80 MHz entre 80: **1 MHz, una cuenta por microsegundo**. Se calcula en lugar de escribir 79 a mano para que, si cambia el reloj, el timer siga contando microsegundos.

### Tabla

| | SysTick | TIM2 (motor) | TIM3 (ultrasonido) |
|---|---|---|---|
| Tipo | timer del núcleo Cortex-M4 | propósito general, **32 bits** | propósito general, **16 bits** |
| Conteo | **descendente** (de LOAD a 0) | **ascendente** (`TIM_COUNTERMODE_UP`) | **ascendente** (`TIM_COUNTERMODE_UP`) |
| Reloj de entrada | HCLK 80 MHz | 80 MHz | 80 MHz |
| Divisor | LOAD = 79 999 | PSC = 79 → 1 MHz | PSC = 79 → 1 MHz |
| Periodo | 80 000 cuentas = **1 ms** | ARR variable: 1 000 000 / pasos_por_s − 1 | ARR = 59 999 → **60 ms** |
| Frecuencia | **1 kHz** | de **400 Hz** (ARR = 2499) a **1600 Hz** (ARR = 624) | **16,67 Hz** |
| Modo | interrupción periódica | **PWM modo 2** en CH3 | **PWM modo 1** en CH2 + **captura de entrada** en CH1 |
| Compare / captura | | CCR3 = ARR + 1 − 4 → STEP en alto los últimos 4 µs | CCR2 = 10 → TRIG en alto 10 µs; CH1 captura los dos flancos de ECHO, filtro de 8 muestras |
| Interrupción | `SysTick_Handler` → `HAL_IncTick()` | actualización: cuenta el paso y carga el periodo del siguiente (rampa) | captura (CC1) en cada flanco + actualización al final del periodo |
| Funciones HAL | `HAL_Init`, `HAL_InitTick` | `HAL_TIM_PWM_Init`, `HAL_TIM_PWM_ConfigChannel` | `HAL_TIM_PWM_Init`, `HAL_TIM_IC_Init`, `HAL_TIM_PWM_ConfigChannel`, `HAL_TIM_IC_ConfigChannel` |
| Archivo | `bsp/bsp.c` + HAL | `drv/drv_stepper.c` | `drv/drv_ultrasonic.c` |

### Cuentas que conviene saber de memoria

**SysTick:** 80 000 000 / 1000 = 80 000 cuentas por milisegundo. El registro LOAD lleva 80 000 − 1 = 79 999. Cuenta hacia abajo y al llegar a 0 interrumpe y se recarga. Antes de subir el reloj valía 3999 (4 MHz).

**TIM3 (ultrasonido):**
- 80 MHz / (79 + 1) / (59 999 + 1) = 16,67 Hz, un disparo cada 60 ms. El datasheet del HC-SR04 pide al menos 60 ms entre disparos.
- El eco más largo (38 ms sin obstáculo) cabe en un periodo, y 60 000 cuentas caben en 16 bits (máximo 65 535).
- En PWM modo 1 la salida está en alto mientras CNT < CCR2. Con CCR2 = 10, el TRIG dura 10 µs al principio de cada periodo, sin que la CPU haga nada.
- La captura guarda CNT en el flanco de subida y en el de bajada de ECHO. Ancho en µs = bajada − subida.
- Distancia: d = t × v / 2 = t[µs] × 343 / 2000 mm. Cada cuenta (1 µs) equivale a 0,17 mm.

**TIM2 (motor):**
- Un periodo = un paso. ARR = 1 000 000 / pasos_por_s − 1.
- Arranca a 400 pasos/s (ARR = 2499, 2,5 ms por paso) y sube 8 pasos/s en cada paso hasta 1600 pasos/s (ARR = 624). La rampa dura 150 pasos.
- Con 1/16 de micropaso son 3200 pasos por vuelta: 1600 / 3200 = 0,5 vueltas por segundo, **30 rpm**.
- En PWM modo 2 la salida está en baja mientras CNT < CCR3 y en alta después. El pulso de STEP queda al final del periodo y termina justo en el desbordamiento, así el timer se puede parar sin cortar un pulso.
- ARR y CCR3 tienen precarga: lo que se escribe en la interrupción del paso n se aplica en el paso n + 1.
- Es de 32 bits, así que incluso a 20 pasos/s (ARR = 49 999) sobra espacio.

**RTC (no es un timer, pero cuenta el tiempo):**
- Con LSE: 32 768 / (127 + 1) / (255 + 1) = **1 Hz**.
- Con LSI: 32 000 / (127 + 1) / (249 + 1) = **1 Hz**.

**IWDG (watchdog independiente, `bsp/bsp.c`):**
- Tipo: temporizador de 12 bits con su propio reloj, el **LSI de 32 kHz**; no depende del PLL ni del bus APB, así que sigue contando aunque el reloj principal falle.
- Conteo **descendente**: de RLR hasta 0. Al llegar a 0 reinicia el micro (no genera interrupción).
- Prescaler 32: 32 000 / 32 = **1 kHz**, una cuenta por milisegundo. RLR = 999: **(999 + 1) × 1 ms = 1 s**.
- Función: `main()` escribe 0xAAAA en `IWDG_KR` (`BSP_Watchdog_Kick()`) al final de cada vuelta del superloop. Una vuelta dura del orden de 1 ms; si pasa 1 s sin vuelta, el programa está colgado y el IWDG lo reinicia.
- El LSI varía entre 29,5 y 34 kHz: el tiempo real queda entre unos 0,94 y 1,08 s.
- Se congela mientras el depurador detiene el núcleo (`DBGMCU_APB1FZR1.DBG_IWDG_STOP`), para que un punto de ruptura no reinicie la placa.
- Al arrancar, `BSP_Init()` lee `RCC_CSR`: si está `IWDGRSTF`, el registro dice `Ultimo reinicio: WATCHDOG`. Se comprueba con el entorno `prueba_watchdog`, que cuelga el superloop a propósito a los 10 s. Medido en la placa el 2026-11-26: el micro se reinicia 1013, 1012 y 1015 ms después del cuelgue (3 ciclos), es decir, los 1000 ms del IWDG más el arranque.

**Lo que usa el SysTick y no un timer propio:**
- Display de 7 segmentos: un dígito cada 2 ms, 4 dígitos → refresco de 125 Hz.
- Botones: muestreo cada 5 ms, antirrebote de 20 ms.

## 4. Preguntas rápidas

- **¿Por qué 80 MHz?** Es el máximo del L476 y deja margen para la OLED, el log y el multiplexado sin que nada espere.
- **¿Por qué el MSI y no el HSE?** La Nucleo no trae montado el cristal HSE (X3). El MSI con el PLL da 80 MHz sin piezas externas.
- **¿Por qué TIM2 para el motor?** Tiene un canal en PB10 (D6 del shield) y es de 32 bits.
- **¿Por qué TIM3 para el ultrasonido?** Sus canales 1 y 2 salen en PB4 y PC7, así el disparo y la medida van en el mismo contador.
- **¿Hay retardos bloqueantes?** No. Ninguna función espera: cada tarea es una FSM que mira el tick y vuelve. Lo que necesita tiempo exacto lo hace el hardware (TIM2, TIM3, I2C, UART y flash por interrupción).
- **¿Cómo se mide cuánto tarda una vuelta del superloop?** PA6 (D12) se pone en alto al empezar la vuelta y en bajo al terminarla. Se ve en el analizador lógico.
- **¿Y si el programa se cuelga?** El watchdog independiente (IWDG) lo reinicia en 1 s, y el siguiente arranque escribe `Ultimo reinicio: WATCHDOG` en el registro. Se demuestra grabando `pio run -e prueba_watchdog -t upload`.
- **¿Cómo sabe el firmware por qué se reinició?** Por las banderas de `RCC_CSR` (IWDGRSTF, SFTRSTF, BORRSTF, PINRSTF...), que `BSP_Init()` copia y borra al arrancar.
- **¿Qué versión hay grabada?** La primera línea del registro: `Comedero v1.2.0 (compilado ...)`, o la orden `estado` en la consola.
- **¿Cómo funciona la consola sin bloquear?** La interrupción de USART2 mete cada byte en una cola circular y vuelve a escuchar. En cada vuelta el superloop saca lo recibido (`DRV_Log_ReadLine`), hace el eco y, al llegar Enter, pasa la línea a `APP_Cli_Execute`. La consola no toca el motor: le pide el movimiento al dosificador (`APP_Feeder_Jog`), que es su único dueño. Así una orden y una comida programada no se pisan.
- **¿Por qué no se cruzan el envío y la recepción en la misma UART?** La HAL de la L4 lleva el estado de envío (`gState`) y el de recepción (`RxState`) por separado, y sus funciones `_IT` no toman el cerrojo del handle.
