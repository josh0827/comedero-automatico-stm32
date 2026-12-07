# Cambios

Formato basado en [Keep a Changelog](https://keepachangelog.com/es-ES/1.1.0/) y versiones según [versionado semántico](https://semver.org/lang/es/). La versión vive en `src/app/app_version.h`.

Las versiones anteriores a la 1.1.0 se reconstruyeron a partir del historial del proyecto: entonces no había control de versiones.

## [1.2.0] - 2026-12-03

### Añadido
- Consola de órdenes por USART2 (el mismo COM del registro): `ayuda`, `estado`, `servir <n>`, `mover <pasos>` y `parar`. Módulo `app_cli` en la capa APP.
- Recepción en `drv_log`: `HAL_UART_Receive_IT` de 1 byte que se rearma en cada byte (y tras un error), cola circular de 64 bytes y `DRV_Log_ReadLine()` con eco, retroceso y CR/LF/CR+LF.
- Movimiento manual en el dosificador (`APP_Feeder_Jog`, estados JOG_WAKE y JOG_MOVE): solo con el dosificador quieto, `parar` lo corta en seco y tiene tiempo límite. El motor sigue teniendo un único dueño. Hasta `CFG_JOG_MAX_STEPS` (10 vueltas).
- La OLED muestra "Motor por consola" mientras dura `mover`.
- Pruebas T29 a T32 de la consola; el registro simulado (`g_log`) guarda lo escrito para comprobar las respuestas.

### Verificado en placa
- Arranque `Comedero v1.2.0` y `Consola: escribe 'ayuda' y Enter`; eco de lo tecleado; `ayuda`, `estado`, uso de `mover` y `servir` con argumentos inválidos y orden desconocida, enviados por COM9. `mover` y `servir` con el motor quedan para probarlos en el comedero.

## [1.1.1] - 2026-12-03

### Cambiado
- Sentido de giro de vuelta al original (`CFG_ROTOR_FORWARD_SIGN = +1`). Con la tolva llena y la tira flexible puesta, en el sentido de la 1.0.2 la comida trababa el rotor; en este no.

### Notas
- Smart App Control de Windows bloquea `pio.exe` (PIO Home no arranca). `.vscode/tasks.json` llama a PlatformIO con `python -m platformio`: Ctrl+Shift+B graba.

## [1.1.0] - 2026-11-26

### Añadido
- Watchdog independiente (IWDG, 1 s con el LSI) que se refresca al final de cada vuelta del superloop. Se congela mientras el depurador detiene el núcleo.
- Causa del último reinicio en el registro de arranque (encendido, pin NRST, software, watchdog...), leída de `RCC_CSR`.
- Versión del firmware (`app_version.h`) y fecha de compilación en el registro de arranque.
- Entorno `prueba_watchdog`: inyección de fallo que cuelga el superloop a los 10 s para comprobar el watchdog en la placa.
- Comprobaciones de la configuración en compilación (`_Static_assert` en `app_config.h` y del tamaño de los ajustes en `app_settings.c`).
- `bsp_irq.h`: prototipos y tabla de las interrupciones que usa el firmware.
- Documentación Doxygen de toda la API, `Doxyfile`, documento de diseño (`docs/diseno/documentacion-comedero.pdf`) y estándar de código.
- Modos `sanitize` (ASan + UBSan) y `analyze` (`gcc -fanalyzer`) en `tests/run_tests.sh`.

### Cambiado
- Avisos del compilador ampliados: `-Wshadow -Wdouble-promotion -Wformat=2 -Wstrict-prototypes -Wmissing-prototypes -Wpointer-arith -Wcast-align`. Se compila con 0 avisos.
- Las pruebas T10 y T13 siguen el signo de `CFG_ROTOR_FORWARD_SIGN` (fallaban desde la 1.0.2 porque esperaban el giro original).
- Documentación del divisor de ECHO corregida al montado (1 kΩ / 1 kΩ).
- Cabeceras Doxygen también en los programas de `src/pruebas/`.
- Documentación en un solo PDF (`docs/diseno/documentacion-comedero.pdf`): caso de proyecto, conexiones pin a pin y recorrido por el código con ruta y líneas. Se construye con `python docs/construir_docs.py`.

### Verificado en placa (2026-11-26)
- Registro de arranque: `Comedero v1.1.0`, `Ultimo reinicio: pin NRST`, SYSCLK de 80 MHz y OLED en 0x3C.
- Watchdog con `prueba_watchdog`: el superloop se cuelga a los 10 s y el micro se reinicia solo 1013, 1012 y 1015 ms después, con `Ultimo reinicio: WATCHDOG`.
- La primera vez que arranca la 1.1.0 la causa sale como "encendido": el firmware anterior no borraba las banderas de `RCC_CSR` y se ven las acumuladas desde que se conectó la placa.

## [1.0.2] - 2026-11-25

### Cambiado
- Sentido de giro invertido para el motor montado (`CFG_ROTOR_FORWARD_SIGN = -1`).

### Verificado en placa
- OLED en 0x3C a 400 kHz, HC-SR04 y motor: tres vueltas de 6 porciones y el rotor vuelve a su sitio.
- Los fallos de la puesta en marcha fueron de montaje, no de firmware: VDD del A4988 sin conectar, RESET a medio voltaje y cables Dupont flojos.

## [1.0.1] - 2026-11-23

### Añadido
- Entornos `prueba_ultra` y `prueba_oled` para poner en marcha el sensor y la pantalla por separado.
- Frecuencias reales del reloj (SYSCLK, PCLK1, PCLK2) en el registro de arranque.
- Diagnóstico de la OLED por el registro: pull-ups del bus, direcciones y velocidades probadas.

### Cambiado
- Histéresis de tolva baja al 10 % (entra al 20 %, sale al 30 %): el salto de 4,3 mm del HC-SR04 ya no la hace parpadear.

### Verificado en placa
- HC-SR04: 300 ecos sin pérdidas, desviación de 2 mm.

## [1.0.0] - 2026-11-22

### Añadido
- Primera versión completa: dosificador con rampa por TIM2, HC-SR04 por TIM3, OLED SSD1306 por I2C con interrupciones, RTC con LSE y paso a LSI, 6 comidas programables, ajustes en flash con firma y CRC-32, registro por USART2 y 28 pruebas de la capa APP en el PC.
