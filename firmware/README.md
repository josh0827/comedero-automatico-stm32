# Comedero automático para gatos: firmware

Firmware en C para la **NUCLEO-L476RG** (STM32L476RG, Cortex-M4 a 80 MHz) con el Multi Function Shield. Sirve comida a las horas programadas, vigila el nivel de la tolva y se configura desde una pantalla OLED. Proyecto final de Estructuras Computacionales (Universidad Nacional de Colombia, sede Manizales).

**Versión 1.2.0** (2026-12-03). Historial en [CHANGELOG.md](CHANGELOG.md).

| | |
|---|---|
| Plataforma | STM32L476RG, HAL de ST sobre PlatformIO |
| Arquitectura | capas BSP / DRV / APP, superloop de máquinas de estado, sin esperas bloqueantes |
| Memoria | 35 KB de flash (de 1 MB) y 4,8 KB de RAM estática (de 96 KB) |
| Calidad | 0 avisos con el juego estricto de `-W`; 32 pruebas en el PC, también con ASan + UBSan; `gcc -fanalyzer` sin hallazgos |
| Robustez | watchdog independiente, ajustes en flash con CRC-32 y versión, causa del último reinicio en el registro |

## Qué hace

- Sirve hasta **6 comidas al día**, de 1 a 20 porciones de ~5 g. Una porción es un bolsillo del rotor.
- Mide el nivel de la tolva con el **HC-SR04** y avisa cuando queda poca.
- Se programa con los **3 botones** del shield y una **OLED SSD1306 de 0,96"**.
- Muestra la hora en el display de 7 segmentos y guarda los ajustes en la **flash**.
- Deja un **registro** por el puerto serie del ST-LINK (115200 8N1) y acepta **órdenes por consola** en el mismo puerto: servir, mover el motor, parar y ver el estado.

## Documentación

| Documento | Para qué |
|---|---|
| [docs/diseno/documentacion-comedero.pdf](docs/diseno/documentacion-comedero.pdf) | **documento único**. Parte I: el caso de proyecto. Parte II: requisitos, hardware pin a pin, protocolos, diagramas de bloques y de flujo, máquinas de estado, recorrido por el código con ruta y líneas, matrices de verificación, pruebas manuales y automáticas, y referencia de la API |
| [docs/caso/caso-proyecto-comedero.pdf](docs/caso/caso-proyecto-comedero.pdf) | el caso de proyecto suelto, 3 páginas, para llevar a una entrevista |
| `python docs/construir_docs.py` | regenera desde el código las tablas y fragmentos y compila los dos PDF |
| `doxygen Doxyfile` | referencia navegable de todo el código en `docs/api/html/index.html` |
| [docs/ESTANDAR_CODIGO.md](docs/ESTANDAR_CODIGO.md) | reglas con las que está escrito el código |
| [DEFENSA.md](DEFENSA.md) | reloj, periféricos y timers con sus valores, para la sustentación |
| [CHANGELOG.md](CHANGELOG.md) | cambios de cada versión |

Todas las funciones públicas están documentadas en su cabecera con Doxygen: qué hacen, parámetros, retorno, precondiciones y desde qué contexto se llaman.

## Estructura

```
firmware/
├── platformio.ini      entornos de compilación y avisos
├── Doxyfile            configuración de la documentación de la API
├── src/
│   ├── main.c          inicialización y superloop
│   ├── bsp/            placa: reloj, tick, pines, interrupciones, watchdog
│   ├── drv/            un driver por periférico (motor, ultrasonido, OLED, RTC, flash...)
│   ├── app/            lógica del comedero y app_config.h con todos los parámetros
│   └── pruebas/        programas de puesta en marcha (ultrasonido y OLED por separado)
├── tests/              pruebas de la capa APP en el PC con drivers simulados
└── docs/               documento de diseño, estándar de código y grupos de Doxygen
```

## Arquitectura

```
main.c        inicializa y en cada vuelta llama a todas las Update con el mismo 'now'
  |
  +-- APP  app_ui        FSM de pantallas y dibujo
  |        app_schedule  dispara cada comida una vez en su minuto
  |        app_feeder    FSM del dosificador: porciones -> bolsillos del rotor
  |        app_level     mediana de 5 lecturas, % con calibración, alarma con histéresis
  |        app_clock     copia de la hora del RTC cada 200 ms
  |        app_status    LED, sonidos y display de 7 segmentos
  |        app_settings  ajustes en RAM con guardado diferido en flash
  |        app_config.h  todos los parámetros, con comprobaciones en compilación
  |        app_version.h versión del firmware
  |
  +-- DRV  drv_stepper    TIM2 en PWM: un pulso por periodo, rampa en la interrupción
  |        drv_ultrasonic TIM3: TRIG de 10 us cada 60 ms y captura de los dos flancos de ECHO
  |        drv_oled       SSD1306 por I2C con interrupciones; solo manda las páginas que cambian
  |        drv_rtc        RTC con LSE; arranque del cristal sin esperas, LSI si no arranca
  |        drv_store      última página de la flash (banco 2) con firma y CRC-32
  |        drv_buttons    antirrebote, pulsación larga y repetición
  |        drv_buzzer     patrones sonido/silencio
  |        drv_display7   multiplexado de los 74HC595
  |        drv_log        registro y consola por USART2, una cola circular por sentido
  |
  +-- BSP  bsp_pins.h     único archivo con puertos y pines
           bsp_irq.h      tabla de las interrupciones que usa el firmware
           bsp.c          reloj a 80 MHz, SysTick, watchdog, causa de reinicio, LED, botones, zumbador
```

La capa APP no incluye la HAL ni toca registros: por eso se compila y se prueba en el PC. Lo lento lo hace el hardware:

| Periférico | Trabajo | Lo que le toca al superloop |
|---|---|---|
| TIM2 | pulsos de STEP de 4 µs y rampa de 400 a 1600 pasos/s | `DRV_Stepper_Move()` y luego preguntar `IsBusy()` |
| TIM3 | disparo cada 60 ms y medida del eco | recoger la muestra si hay una nueva |
| I2C1 | envío de una página (128 bytes) a la OLED | lanzar la siguiente cuando acaba |
| USART2 | envío del registro y recepción de la consola, byte a byte | lanzar el siguiente tramo; sacar lo recibido y, con Enter, ejecutar la orden |
| FLASH | borrado (~22 ms) y escritura | lanzar la siguiente palabra |
| IWDG | reinicia el micro si el superloop deja de dar vueltas 1 s | refrescarlo al final de cada vuelta |

## Conexiones

| Señal | Pin | Dónde se pincha | Nota |
|---|---|---|---|
| A4988 STEP | PB10 | D6 o CN10-25 | TIM2_CH3 |
| A4988 DIR | PC0 | A5 o CN7-38 | |
| A4988 EN | PC8 | CN10-2 | activo en bajo |
| HC-SR04 TRIG | PC7 | D9 o CN10-19 | TIM3_CH2, 3,3 V basta |
| HC-SR04 ECHO | PB4 | D5 o CN10-27 | TIM3_CH1, **por un divisor** (montado: 1 kΩ / 1 kΩ, 2,5 V) |
| OLED SCL | PB8 | CN10-3 | I2C1 a 400 kHz |
| OLED SDA | PB9 | CN10-5 | |
| OLED VCC / GND | 3V3 / GND | CN7-16 / CN10-9 | a 3,3 V, no a 5 V |
| HC-SR04 VCC / GND | 5V / GND | CN7-18 / CN7-20 | |

En la protoboard, junto al A4988:
- **MS1, MS2 y MS3 a 3,3 V** (1/16 de paso; el firmware cuenta con 3200 micropasos por vuelta).
- **RESET y SLEEP unidos y llevados al carril de 3,3 V.** A medio voltaje el traductor se reinicia y el motor zumba sin girar.
- **VDD a 3,3 V** antes de mandar pulsos; sin él, el chip se alimenta por STEP, DIR y EN.
- Condensador en VMOT (montado: 3300 µF / 25 V) y VMOT a los 12 V del laboratorio, con **tierra común**.

**Vref:** ajústala antes de conectar el motor (límite = Vref / (8 × Rs)). El diagrama completo está en el anexo B del documento de diseño.

## Compilar, grabar y ver el registro

Con la extensión de PlatformIO, abre la carpeta `firmware`, compila y graba. Por consola:

```
pio run                  # compila el comedero
pio run -t upload        # graba por el ST-LINK
pio device monitor       # registro a 115200
```

Al arrancar, el registro dice la versión, por qué se reinició la placa y el reloj real (ejemplo):

```
Comedero v1.2.0 (compilado Dec  3 2026 13:03:13)
Ultimo reinicio: software
Comedero listo. Ajustes leidos de la flash.
Reloj: SYSCLK 80000000 Hz, PCLK1 80000000 Hz, PCLK2 80000000 Hz
Consola: escribe 'ayuda' y Enter
```

> **Windows con Smart App Control:** bloquea `pio.exe` (PIO Home no arranca y los botones de PlatformIO fallan). `.vscode/tasks.json` llama a PlatformIO con `python -m platformio`: **Ctrl+Shift+B** graba; Ctrl+Shift+P → Run Task → "PIO: Monitor serie" abre la consola.

## Consola

En el monitor serie (115200 8N1) escribe una orden y pulsa Enter. El firmware hace el eco de lo que tecleas y el retroceso borra.

| Orden | Qué hace |
|---|---|
| `ayuda` | lista de órdenes |
| `estado` | versión, hora, tolva y dosificador (pendientes, servidas, fallos) |
| `servir <n>` | sirve n porciones (1 a 40), como "Dar comida ahora": aviso sonoro y bolsillos enteros |
| `mover <pasos>` | gira el rotor sin servir porciones: 3200 = 1 vuelta, 533 = 1 bolsillo, negativo = hacia atrás; hasta ±32 000 |
| `parar` | corta `mover` en seco; una tanda de `servir` termina el bolsillo en curso |

`mover` solo se acepta con el dosificador quieto, y durante el movimiento la OLED dice "Motor por consola". El motor tiene un único dueño, la FSM del dosificador, así que una orden de la consola y una comida programada nunca se pisan: si llega la hora de comer mientras se mueve a mano, la comida espera a que acabe. Una orden mal escrita responde con su uso y no mueve nada.

| Entorno | Qué graba |
|---|---|
| `nucleo_l476rg` | el comedero (por defecto) |
| `prueba_ultra` | solo el HC-SR04: distancia y estadística por el registro |
| `prueba_oled` | solo la OLED: escanea el bus y prueba direcciones, velocidades e inicializaciones |
| `prueba_watchdog` | el comedero, pero a los 10 s se cuelga a propósito: el watchdog debe reiniciarlo y el registro debe decir `Ultimo reinicio: WATCHDOG` |

`pio run -e prueba_ultra -t upload` graba otro entorno. Después de una prueba, vuelve a grabar el comedero con `pio run -t upload`.

## Pruebas en el PC

La capa APP y el antirrebote se compilan con gcc contra drivers simulados (`tests/fakes.c`): el motor tarda lo que tardaría a 1600 pasos/s, el HC-SR04 entrega una lectura cada 60 ms, el RTC cuenta con el tick, la flash vive en RAM y la OLED apunta el texto y **aborta si alguno se sale de los 128 × 64**. Cada prueba arranca el sistema como `main()` y lo hace correr milisegundo a milisegundo, pulsando los botones como lo haría una persona.

```
sh tests/run_tests.sh all      # en Linux o WSL, desde firmware/
```

| Modo | Qué hace | Resultado (2026-12-03) |
|---|---|---|
| `normal` | 32 pruebas con `-Werror` | 32 de 32 |
| `sanitize` | las 32 con AddressSanitizer y UndefinedBehaviorSanitizer | 32 de 32, sin errores de memoria ni comportamiento indefinido |
| `analyze` | análisis estático `gcc -fanalyzer` | sin hallazgos |
| `all` | los tres seguidos | |

| Prueba | Qué comprueba |
|---|---|
| T01 | bolsillos de 533 y 534 micropasos; 6 suman una vuelta |
| T02 | la rampa sube, se mantiene y baja de forma simétrica |
| T03 | una comida se sirve una vez por día |
| T04 | una comida apagada no sale; dos en el mismo minuto se suman |
| T05 | próxima comida, incluida la vuelta de medianoche |
| T06 | la mediana descarta un eco suelto |
| T07 | distancia a porcentaje, recortado a 0 y 100 |
| T08 | alarma de tolva baja con histéresis (entra al 20 %, sale al 30 %) |
| T09 | sin eco o fuera de rango, la lectura caduca en 1,5 s |
| T10 | 3 porciones = 3 bolsillos, y el driver se apaga al final |
| T11 | cola de porciones y su límite |
| T12 | movimiento que no termina: fallo contado y driver apagado |
| T13 | desborde del tick a mitad de un servicio |
| T14 | comida programada con el sistema completo, sin repetir en el mismo minuto |
| T15 | sin hora ajustada no se sirve nada programado |
| T16 | un reset en caliente no repite la comida en curso |
| T17 | si ajustas la hora justo a la de una comida, esa sí se sirve |
| T18 | editar una comida con los botones (incluye mantener para repetir) y guardado en flash |
| T19 | la inactividad vuelve al inicio sin guardar |
| T20 | atrás descarta la edición |
| T21 | dar comida ahora y cancelar a mitad (termina bolsillos enteros) |
| T22 | calibrar la tolva y rechazar una calibración imposible |
| T23 | ajustes corruptos o de otra versión se rechazan |
| T24 | los ajustes sobreviven a un reset |
| T25 | antirrebote, pulsación larga sin pulsación corta, repetición |
| T26 | con el sonido apagado las teclas no pitan |
| T27 | ningún texto de ninguna pantalla se sale de la OLED |
| T28 | comidas que no caben en la cola se recortan, no se pierden |
| T29 | consola: `servir 2` y `mover` adelante y atrás, con el signo de `app_config.h`; `mover` no cuenta porciones |
| T30 | consola: 13 órdenes mal escritas o fuera de rango no mueven el motor y responden con su uso; líneas vacías no responden |
| T31 | consola: `mover` se rechaza durante una tanda; `parar` lo corta en seco sin dejar corriente; tiempo límite si el motor no termina |
| T32 | consola: la OLED dice "Motor por consola" y un `servir` pedido durante `mover` sale al terminar |

Lo que no cubren: los drivers reales (timers, I2C, RTC, flash, la recepción de la UART), los tiempos reales de la placa y el flujo de comida. Eso se verifica en la puesta en marcha.

## Uso

| Botón | Corto | Mantener |
|---|---|---|
| S1 | OK, siguiente campo | atrás (en el inicio: cancela el servicio) |
| S2 | bajar, restar | repite |
| S3 | subir, sumar | repite |

```
INICIO   Tolva [#####   ] 62%
           07:45            (los dos puntos laten con los segundos)
         Prox 19:00 x4 (20g)
         OK = menu          (o el aviso más urgente: AJUSTA LA HORA, TOLVA BAJA...)

MENU     Horarios ........ lista de las 6 comidas -> hora, minuto, porciones, activa
         Dar comida ahora  1 a 20 porciones, al momento
         Ajustar hora
         Calibrar tolva .. lectura con la tolva vacía y luego llena
         Sonido: si/no
         Volver
```

- **Sin tocar nada 30 s:** vuelve al inicio y descarta lo que se estaba editando.
- **Tras un corte de luz se pierde la hora:** en la Nucleo VBAT va unido a VDD. Hasta ajustarla no se sirve nada programado. En el inicio, OK lleva directo a ponerla.
- **Tras un reset con la placa alimentada:** la hora se conserva y la comida del minuto en curso no se repite.
- **Ajustes:** las comidas y la calibración se guardan en la flash 2 s después del último cambio.

LED: D1 latido, D2 instrumentación (brilla tenue), D3 sirviendo, D4 tolva baja (fijo) o sensor sin lectura (parpadea).

## Puesta en marcha

Por partes, para que un fallo apunte a una sola cosa:

1. **Solo la Nucleo con el shield.** El display muestra `--.--` parpadeando, D1 late y D4 parpadea (aún no hay sensor). El registro muestra la versión y `Comedero listo. Ajustes de fabrica.`
2. **OLED.** Debe salir la pantalla de inicio. Si no, el registro dice si las líneas tienen las pull-up del módulo (si leen 0, la pantalla no está alimentada o no llega a PB8/PB9). Si sale desplazada 2 píxeles es una SH1106: `OLED_COL_OFFSET 2`. Si sale al revés: `OLED_ROTATE_180 1`.
3. **Hora.** OK en el inicio, pon la hora y comprueba que el display de 7 segmentos la muestra.
4. **HC-SR04.** Con la mano a 5 cm, Calibrar tolva debe marcar unos 50 mm. Luego calibra de verdad con la tolva vacía y llena.
5. **Motor sin comida.** Ajusta antes la Vref y comprueba MS1 a MS3 en alto. Dar comida ahora x6 debe dar una vuelta exacta (marca el rotor con un rotulador). Si gira al revés, cambia el signo de `CFG_ROTOR_FORWARD_SIGN`.
6. **Con comida.** Pesa 10 porciones y ajusta `CFG_GRAMS_PER_PORTION`. Si el motor salta pasos, baja `CFG_STEP_MAX_SPS` o sube un poco la Vref.
7. **Watchdog.** Graba `prueba_watchdog`: a los 10 s se cuelga y debe reiniciarse solo, con `Ultimo reinicio: WATCHDOG` en el registro. Vuelve a grabar el comedero.
8. **Analizador.** Un canal en D12 (PA6) muestra cuánto dura cada vuelta del superloop y otro en D6 (STEP), la rampa.

### Estado en placa

| Qué | Estado |
|---|---|
| OLED en 0x3C a 400 kHz | verificado (2026-11-25) |
| HC-SR04: 300 ecos sin pérdidas, desviación de 2 mm | verificado (2026-11-23) |
| Motor: 3 vueltas de 6 porciones, el rotor vuelve a su sitio | verificado (2026-11-25), sin comida |
| Registro de arranque de la v1.1.0 (versión, causa de reinicio, 80 MHz) | verificado (2026-11-26) |
| Watchdog con `prueba_watchdog`: reinicio solo a los 1,01 s del cuelgue, 3 ciclos seguidos | verificado (2026-11-26) |
| Flujo con croquetas y gramos por porción | pendiente (paso 6) |
| Duración de una vuelta del superloop con el analizador | pendiente (paso 8) |

## Cómo ampliarlo

- **Más comidas al día.** Sube `CFG_MEAL_COUNT` (máximo 8, lo comprueba la compilación) y los valores por defecto de `app_settings.c`, y cambia `SETTINGS_VERSION`: los ajustes viejos se descartan en lugar de leerse mal.
- **Otra pantalla del menú.** Un valor nuevo en `APP_UiScreen_t`, su `case` en `UI_HandleKey` y su función de dibujo.
- **Otro sensor por I2C** (por ejemplo el VL53L0X, plan B si el ultrasonido lee mal sobre las croquetas). Comparte I2C1 con la OLED; las callbacks `HAL_I2C_*Callback` están en `drv_oled.c` y hay que repartirlas según el `hi2c`.
- **Anti-atascos.** Un estado más en `app_feeder.c` entre `WAIT_MOVE` y `PAUSE` que retroceda unos pasos y vuelva.
- **Otra placa.** Solo cambia `bsp_pins.h`. Los timers tienen que tener los mismos canales en los pines nuevos.

## Limitaciones conocidas

- **Lazo abierto.** El firmware sabe cuántos pasos mandó, no si el rotor giró: un atasco mecánico no se detecta. Haría falta un encoder.
- **La hora se pierde con un corte de luz** (VBAT unido a VDD en la Nucleo): sin pila no hay hora tras el corte.
- **Sin el cristal LSE** el RTC usa el LSI interno (±3 %), que puede desviarse decenas de minutos al día; el inicio lo avisa.
- **El guardado usa la última página del banco 2:** en una variante sin 1 MB de flash se desactiva solo y los ajustes viven en RAM.

## Créditos

Proyecto de Joshua Marín Castrillón para Estructuras Computacionales (UNAL Manizales, 2026). El código y esta documentación se desarrollaron con un asistente de IA a partir de sus requisitos y de las reglas de la materia; la integración con el hardware, la puesta en marcha y la validación en placa son suyas.
