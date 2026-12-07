# Comedero automático para gatos (STM32L476)

<p align="center">
  <img src="media/funcionamiento-comedero.gif" width="260" alt="El comedero sirviendo: el rotor gira y la comida cae al plato">
  &nbsp;&nbsp;
  <img src="media/comedero-sirviendo.jpg" width="260" alt="El comedero impreso en 3D con la comida servida en el plato">
</p>

<p align="center"><a href="media/funcionamiento-comedero.mp4">Video con sonido (17 s)</a> · <a href="https://josh0827.github.io/comedero-automatico-stm32/modelo-3d/visor.html">Visor 3D en el navegador</a></p>

Comedero que sirve comida a horas programadas, vigila cuánta queda en la tolva y se maneja con botones, una pantalla OLED o una consola por UART. Corre sobre una **NUCLEO-L476RG** (Cortex-M4 a 80 MHz) con el Multi Function Shield, mueve un rotor de 6 bolsillos con un NEMA 17 y está impreso en 3D.

Proyecto final de **Estructuras Computacionales**, Ingeniería Electrónica, Universidad Nacional de Colombia, sede Manizales (2026). Autor: Joshua Marín Castrillón.

## Qué hace

- Sirve hasta **6 comidas al día**, de 1 a 20 porciones de ~5 g. Una porción es un bolsillo del rotor (60°).
- Mide el nivel de la tolva con un **HC-SR04** y avisa en pantalla cuando queda el 20 % o menos.
- Se programa con los **3 botones** del shield y una **OLED SSD1306**; la hora sale en el display de 7 segmentos.
- Guarda los horarios en la **flash** con CRC-32, así sobreviven a un corte de luz.
- Acepta **órdenes por consola** (115200 8N1, el COM del ST-LINK): `servir <n>`, `mover <pasos>`, `parar`, `estado`.
- Un **watchdog** reinicia el micro si el programa se cuelga, y el siguiente arranque dice por qué se reinició.

## El firmware en números (v1.2.0)

| | |
|---|---|
| Código | 44 archivos, 3 826 líneas de código y ~1 490 de comentarios, 176 funciones |
| Arquitectura | capas BSP / DRV / APP, superloop de **8 máquinas de estado** (45 estados), sin esperas bloqueantes |
| Tiempo | una vuelta del superloop dura **22 µs** (2,72 ms en el peor caso, al redibujar la OLED) |
| Memoria | 35 KB de flash (de 1 MB) y 4,8 KB de RAM (de 96 KB) |
| Calidad | **32 pruebas** en el PC, también con AddressSanitizer y UBSan; 16 `_Static_assert`; 0 avisos con 9 opciones `-W` |
| Robustez | watchdog independiente de 1 s (medido: reinicia a los 1,01 s), ajustes con CRC-32 y versión |

## Cómo sirve una comida

1. **Llega el pedido**: del RTC a su hora, del menú ("Dar comida ahora") o de `servir` por UART. Los tres llaman a la misma función, `APP_Feeder_Request()`, que suma porciones a una cola; el dosificador es el único dueño del motor, así que nunca se pisan.
2. **Arranca el motor**: la FSM del dosificador enciende el A4988 y pide un bolsillo, 533 o 534 micropasos alternados para que 6 bolsillos sumen exactamente una vuelta (3200).
3. **El hardware hace lo lento**: TIM2 genera los pulsos de STEP con rampa de 400 a 1600 pasos/s; el superloop solo pregunta "¿terminó?" y sigue con lo demás.
4. **Cae la porción**, pausa de 300 ms y repite. Si el motor tarda más de 5 s, apaga el driver y cuenta un fallo.

Mientras tanto, TIM3 dispara el HC-SR04 cada 60 ms, la OLED se refresca por I2C con interrupciones y la flash se escribe sin parar nada.

## Hardware

| Parte | Detalle |
|---|---|
| Placa | NUCLEO-L476RG + Multi Function Shield (botones, LED, display de 7 segmentos) |
| Motor | NEMA 17 (17HS4401) con driver A4988 a 1/16 de paso, 12 V |
| Nivel | HC-SR04 en la tapa de la tolva (ECHO por un divisor de tensión) |
| Pantalla | OLED SSD1306 de 0,96" por I2C |
| Mecánica | tolva de ~136 g útiles, rotor de 6 bolsillos, 9 piezas impresas en 3D (~18 h) |

Pines, protoboard y ajuste de Vref en [firmware/README.md](firmware/README.md#conexiones). En el shield de este montaje el pin del zumbador está cortado (sonaba mientras se programaba la placa): el firmware lo sigue manejando, pero no suena.

## Repositorio

```
firmware/     código en C sobre la HAL de ST (PlatformIO), pruebas en el PC y documentación
modelo-3d/    modelo paramétrico en Python, STL listos para imprimir y visor 3D
media/        video y foto del comedero funcionando
```

| Para | Mira |
|---|---|
| Entender el diseño completo | [documento de diseño (PDF)](firmware/docs/diseno/documentacion-comedero.pdf): requisitos, hardware pin a pin, máquinas de estado, recorrido por el código y pruebas |
| Un resumen de 3 páginas | [caso de proyecto (PDF)](firmware/docs/caso/caso-proyecto-comedero.pdf) |
| Compilar, grabar y usar la consola | [firmware/README.md](firmware/README.md) |
| Reloj, timers y periféricos con sus valores | [firmware/DEFENSA.md](firmware/DEFENSA.md) |
| Imprimir y montar | [modelo-3d/README.md](modelo-3d/README.md) |

## Probarlo

```
cd firmware
pio run -t upload          # compila y graba por el ST-LINK
pio device monitor         # registro y consola a 115200

sh tests/run_tests.sh all  # pruebas en el PC (Linux o WSL con gcc)
```

## Límites y siguientes pasos

- **Lazo abierto**: no hay sensor de giro. Si el rotor se traba, el firmware lo nota por tiempo (5 s) pero no sabe si giró. La mejora natural es un encoder.
- Con la tolva llena el rotor llegó a trabarse; por eso lleva la tira flexible del modelo 3D. Un vaivén anti-atasco en el firmware está propuesto, sin hacer.
- La consola está verificada en la placa (eco, `ayuda`, `estado`, órdenes inválidas); falta probar `servir` y `mover` con el motor montado.

## In English

Automatic cat feeder built on an STM32L476 (NUCLEO-L476RG). Bare-metal C firmware on the ST HAL with a layered BSP/DRV/APP design and a non-blocking superloop of 8 state machines (22 µs per loop). It serves scheduled meals with a NEMA 17 stepper (hardware-timed pulses with acceleration ramp), monitors the hopper with an HC-SR04, and is configured through an SSD1306 OLED menu or a UART command line. Includes an independent watchdog, CRC-protected settings in flash, 32 host-side unit tests with fake drivers (ASan/UBSan clean), and a parametric 3D-printable enclosure generated in Python.

## Licencia

[MIT](LICENSE).
