# Comedero de gatos: modelo 3D

Versión de pocas horas de impresión para el proyecto de Estructuras Computacionales, sobre la NUCLEO-L476RG con el Multi Function Shield. La mecánica viene de una primera versión más grande (no incluida aquí): tolva, rotor movido por un NEMA 17 y rampa. Esta versión no lleva balanza: el plato se apoya directamente en la base y un sensor de ultrasonido HC-SR04 mide cuánta comida queda en la tolva. La electrónica va atornillada detrás del mecanismo.

**Impreso el 2026-11-22 y funcionando:** mira el [video](../media/funcionamiento-comedero.mp4). El dosificador tiene una ranura (`ranura_faldilla()` en `generar_modelo.py`) para una tira flexible en el borde donde se cierra la entrada del rotor; en el montaje real es un trozo de cámara de bicicleta de 43 × 12 × 1 mm. Ponla: sin ella, con la tolva llena, el rotor llegó a trabarse.

## Qué cambió el 2026-11-09

| | Grande | Rápida con balanza | **Rápida actual** |
|---|---:|---:|---:|
| Impresión | 48,7 h | 17,5 h | **17,8 h** |
| Filamento | 867 g | 298 g | **284 g** |
| Alto | 347 mm | 237 mm | 247 mm |
| Base | 170 × 214 mm | 120 × 172 mm | 132 × 210 mm, y nada sobresale de ella |
| Vuelco, con la tolva llena | | | 26° o 1,8 N en lo alto |
| Piezas impresas | 13 | 10 | 9 |
| Comida útil | ~617 g | ~136 g | ~136 g |
| Dosis por bolsillo | ~9 g | ~5 g | ~5 g |
| Qué mide | peso en el plato | peso en el plato | nivel de la tolva |

- **Sin balanza.** Fuera la celda de carga, el HX711, la plataforma y el separador. El plato se apoya en la base, centrado por un anillo de 3 mm, y se saca para lavarlo. Todo el mecanismo baja 25 mm.
- **Base calada y más larga.** Solo lleva plástico en el marco, bajo el plato, bajo los pies del dosificador, en un travesaño a la altura del motor y alrededor de los tornillos. La cola llega hasta debajo de la electrónica y se ensancha bajo el motor, para que se sostenga sola (ver Estabilidad). 2,1 h frente a 2,8 h de la base con balanza.
- **Electrónica detrás.** La pata trasera del dosificador lleva dos costillas de lado a lado con 4 agujeros. La bandeja se atornilla ahí con la Nucleo de pie, mirando hacia atrás, y encima va la protoboard de 400 puntos con el A4988.
- **Sensor de nivel.** Un soporte en la tapa de la tolva deja las cápsulas del HC-SR04 a ras de la cara inferior de la tapa y el conector mirando hacia atrás, hacia la electrónica.
- **Tolva 20 mm más alta.** El HC-SR04 no mide a menos de 2 cm, así que la línea de llenado queda 2 cm por debajo de la tapa. Con la tolva de antes quedarían 70 g útiles; con estos 20 mm vuelven a ser ~136 g.

El tiempo queda casi igual, 17,8 h frente a 17,5 h, porque lo que se ahorra con la balanza se va en la tolva más alta (+0,6 h), las costillas del dosificador, el soporte del sensor, la bandeja alta de la protoboard y la base más larga. Si prefieres menos horas a cambio de comida, en `generar_modelo.py` pon `TOLVA_ALTO_RECTO = 20` (101 g útiles) o `10` (70 g).

## Archivos

| Archivo | Qué es |
|---|---|
| `placas/*.stl` | **Un STL por sección**, con las piezas ya colocadas en la cama de 220 × 220 mm. Son los que hay que imprimir |
| `placas/*.3mf` | Lo mismo como proyecto de PrusaSlicer, con los ajustes de la sección dentro |
| `stl/` | Un STL por pieza, para reimprimir solo una o colocarlas a mano |
| `perfiles/*.ini` | Ajustes completos de cada sección, para importarlos en PrusaSlicer |
| `visor.html` | Visor 3D, con la vista desde atrás y la tolva vaciándose al dispensar. Necesita internet |
| `generar_modelo.py`, `generar_placas.py` | Fuente del modelo y del plan de impresión. Las medidas están al principio de `generar_modelo.py` |

Para cambiar una medida, edita el parámetro y ejecuta:

```
pip install manifold3d numpy
python generar_modelo.py
python generar_placas.py
```

## Imprimir por secciones

Imprime en este orden. Horas y gramos medidos con PrusaSlicer 2.9.7 sobre el perfil de una Ender-3 V2, boquilla de 0,4 mm y PLA. Ninguna pieza necesita soportes.

| # | Archivo en `placas/` | Piezas | Capa | Perímetros | Relleno | Otros | Horas | Filamento |
|---|---|---|---|---|---|---|---:|---:|
| 1 | `01-mecanismo.stl` | dosificador, su tapa, rotor | 0,28 | 3 | 15 % | | 8,6 | 124 g |
| 2 | `02-plato-y-electronica.stl` | plato, bandeja, soporte del sensor | 0,28 | 2 | 10 % | sin falda | 3,6 | 61 g |
| 3 | `03-base.stl` | base | 0,28 | 2 | 10 % | | 2,1 | 36 g |
| 4 | `04-tolva.stl` | tolva y su tapa | 0,28 | 2 | 10 % | borde de 4 mm | 3,5 | 63 g |
| | **Total** | | | | | | **17,8** | **284 g** |

Con el perfil de fábrica serían 29,3 h. En una máquina rápida tipo CoreXY, unas 8,7 h.

**El STL no guarda ajustes.** Si abres un STL, pon a mano los valores de la tabla. Los `.3mf` y los `perfiles/*.ini` ya llevan todo, velocidades incluidas.

**Imprime la sección 1 y pruébala antes de seguir.** Es la mitad del tiempo y la que decide si el resto vale la pena.

PrusaSlicer avisa de puentes en el dosificador y sugiere soportes. Son puentes cortos, como el rebaje del motor y los agujeros de la bandeja, que quedan horizontales. Déjalos sin soportes.

## En PrusaSlicer

1. Al abrirlo por primera vez, el asistente pide la impresora: elige tu modelo y PLA.
2. Arrastra el `.stl` o el `.3mf` de la sección. Con el `.3mf` entran sus ajustes, pero también el perfil de máquina de la Ender-3 V2: si la tuya es otra, vuelve a elegirla en el desplegable de impresora.
3. Pulsa Laminar, revisa la vista previa y exporta el G-code a la tarjeta.

## Antes de imprimir o comprar

1. **HC-SR04.** No hay plano oficial: el datasheet de ElecFreaks solo da 45 × 20 × 15 mm. La tienda donde lo compras acota la placa en 45,2 × 20,4 mm. Medido por proporciones sobre sus fotos: cápsulas a unos 25 mm entre centros y agujeros de las esquinas a unos 42,5 × 17,5 mm, que coincide con una medida con calibrador de 42 × 17 y 2,2 mm (para M2). El bolsillo admite placas de hasta 46,6 × 21,8 mm y la ranura, cápsulas separadas de 22 a 27 mm. En la cara de las cápsulas asoman el cristal, junto al borde delantero, y las soldaduras del conector, junto al trasero: el soporte tiene un hueco para cada uno. Mide tu módulo al recibirlo, sobre todo los agujeros: si no cuadran con los del soporte, ajusta `US_AGUJEROS`.
2. **Motor.** Sirve cualquier NEMA 17 de 34 a 48 mm de largo (comprobado sin colisiones con el de 48). El eje tiene que medir 5 mm y salir entre 20 y 24 mm, con al menos 12 mm de plano desde la punta. Las tiendas no coinciden en esas dos medidas, así que mídelas al recibirlo. El rotor lleva la D solo al fondo y la entrada redonda, para no depender de lo largo del plano.
3. **Protoboard.** La bandeja reserva 85 × 56 mm para la de 400 puntos, que suele medir unos 83 × 55. Si la tuya es más grande, cambia `ZONA_DRIVER` y regenera.
4. **Display.** La bandeja asume que se lee derecho con el USB a tu izquierda, mirando el comedero desde atrás: compruébalo en tu placa.

## Compras

Precios consultados el 2026-11-09 en tiendas colombianas, IVA incluido. En Didácticas Electrónicas hay que confirmar precio y existencias con un asesor.

| Qué | Especificación | Dónde y cuánto |
|---|---|---|
| Motor | NEMA 17 bipolar, 4 cables, 1,2 a 1,7 A por fase, 40 N·cm o más, eje de 5 mm con plano. Referencia típica: 17HS4401 (40 mm, 40 N·cm) | Mercado Libre, entre 50.000 y 72.000. Electronilab tiene el 17HS8401B (48 mm, 52 N·cm, 1,5 A) a 62.900 |
| Driver | A4988 genérico con disipador | Didácticas 5.445, Vistronica 4.641, Electronilab 9.300. El Pololu original (67.300) no hace falta |
| Sensor | HC-SR04 clásico de 5 V. Compra dos: son baratos | Didácticas 4.522. En Electronilab (6.900) estaba agotado |
| Fuente | 12 V; la del motor con 1,5 A basta | **Del laboratorio.** Si es de banco, pon el límite de corriente en 1,5 A y lleva los cables a la protoboard. Si es un adaptador, compra un jack a bornera del mismo tamaño que su plug (5,5 × 2,5 y 5,5 × 2,1 no encajan entre sí) |
| Condensador | electrolítico de 100 µF y 25 V o más, entre VMOT y GND del driver | cualquier tienda |
| Resistencias | 1,8 kΩ y 3,3 kΩ, divisor para la salida Echo | cualquier tienda |
| Cables | Dupont de 20 a 30 cm, hembra-hembra y macho-hembra | cualquier tienda |

Lo que no es electrónica:

- Tornillos M3: 4 de 6 mm, 6 de 8 mm, 4 de 8 mm avellanados y 12 de 10 mm.
- 4 tornillos M2 de 6 mm autorroscantes, para el sensor.
- Tabla de unos 20 × 25 cm con 4 tornillos de madera de hasta 4 mm.
- Cinta de doble cara y una tira de goma de 1 mm (sirve la cámara de una bicicleta).

La Nucleo se alimenta por USB, del PC o de un cargador de celular. Con el HC-SR04 basta su pin de 5 V.

Los agujeros de 2,7 mm son para que el M3 rosque directamente en el plástico.

**Por qué estos y no otros:**

- **NEMA 17 y no el 28BYJ-48.** El motorreductor de 5 V cuesta de 9.000 a 14.500 con su driver, pero da unos 0,03 N·m: en el borde del rotor, a 27 mm, son algo más de 1 N, poco para arrastrar una croqueta contra la tira de goma. Un NEMA 17 a 1 A da del orden de 0,2 N·m, unas seis veces más fuerza. En un comedero de gatos parecido, el 28BYJ-48 giraba bien en vacío y apenas movía el disco con comida. Para usarlo habría que rediseñar el soporte del motor y meter un engranaje impreso, y aun con 1:3 se quedaría en la mitad de fuerza.
- **Un NEMA 17 más corto no ahorra.** En Mercado Libre el 17HS3401 (34 mm) va de 51.000 a 62.000 y el 17HS2408 (28 mm) ronda los 70.000: cuestan lo mismo o más que el 17HS4401. Lo que abarata es pedirlo prestado o comprarlo usado; todos los NEMA 17 comparten agujeros y piloto, así que cualquiera encaja.
- **HC-SR04 clásico y no el de 3,3 V.** El RCWL-1601 y el HC-SR04P funcionan a 3,3 V, pero no los encontré en tiendas colombianas, y el divisor de dos resistencias resuelve lo mismo.
- **Plan B si el ultrasonido no lee bien.** El datasheet pide un blanco liso de al menos 0,5 m², y las croquetas son lo contrario. Si las lecturas bailan aunque promedies, la alternativa es un sensor láser VL53L0X (I2C, 3,3 V, desde 3 cm), que necesitaría otro soporte.

## Montaje

1. **Motor:** atorníllalo a la placa del dosificador con los M3×6, desde dentro de la cámara.
2. **Rotor:** enróscale el prisionero M3×8, encájalo en el eje con el plano mirando al tornillo y apriétalo.
3. **Tira flexible:** pégala en la ranura del borde de la entrada, para que asome unos 6 mm hacia el rotor.
4. **Tapa:** ciérrala con 8 M3×10.
5. **Dosificador:** fíjalo a la base con los 4 M3×8 avellanados, desde abajo.
6. **Tabla:** atornilla la base por sus 4 agujeros y encaja el plato en su anillo.
7. **Bandeja:** atorníllala a las dos costillas de detrás del dosificador con 4 M3×10, desde la cara de los postes. Hazlo antes de poner la Nucleo, porque las cabezas quedan debajo de ella.
8. **Nucleo:** atorníllala a los postes con 3 M3×8, con el USB hacia el lado del motor, y enchufa después el shield, porque tapa los agujeros.
9. **Protoboard de 400 puntos:** pégala con su adhesivo en la zona de encima de la Nucleo, con los rieles de alimentación arriba y abajo. Ahí van el A4988 cruzando el canal central, su condensador y el divisor del sensor. Pon los 12 V en un riel y los 3,3 V en otro, y marca el de 12 V: si se cruzan, queman la Nucleo.
10. **Sensor:** atornilla su soporte a la tapa de la tolva con 2 M3×8 desde dentro. Mete el HC-SR04 con las cápsulas hacia abajo y el conector hacia atrás, y fíjalo con los 4 M2×6 por los agujeros de sus esquinas. Si algún agujero no cuadra, una gota de silicona caliente en esa esquina basta: la ranura ya lo centra. Encaja la tolva y su tapa.
11. **Cables:** deja al sensor unos 30 cm para poder apartar la tapa al rellenar sin desconectarlo.

Para limpiar: quita los 8 tornillos de la tapa y saca el rotor por el lado. La bandeja no estorba.

## Lo que condiciona el firmware

El firmware lo escribes tú. Esto es lo que impone el hardware:

- **Dosis sin balanza.** La porción es un número de bolsillos, 60° de rotor cada uno. 200 pasos por vuelta no se dividen entre 6 (33,3 pasos, o 533,3 con micropasos de 1/16): acumula el resto para que no se desfase. Calibra pesando 10 porciones en una báscula de cocina.
- **Lectura de la tolva.** Llena debería marcar unos 20 mm y vacía, entre 80 mm (el cuello) y 94 mm (el rotor). Guarda las dos lecturas de calibración con comida real y pásalo a porcentaje. Las paredes inclinadas pueden devolver ecos raros: promedia varias lecturas.
- **Echo a 5 V.** Pásalo por el divisor: 1,8 kΩ en serie y 3,3 kΩ a tierra lo dejan en 3,2 V. Trig suele funcionar con los 3,3 V de la Nucleo. Mide el pulso con un temporizador en captura de entrada, sin esperas activas, y deja al menos 60 ms entre disparos, como pide el datasheet.
- **Corriente del A4988.** Se fija con el potenciómetro: límite = Vref / (8 × Rs). Mira la resistencia de medida junto al chip, porque en los genéricos varía: con R100 (0,1 Ω), 0,8 V dan 1 A; con R050, 0,4 V; con R200, 1,6 V. Empieza en 1 A y sube a 1,2 A solo si se atasca. Ajústalo antes de conectar el motor.
- **Ruido.** A paso completo el NEMA 17 vibra y suena, y eso asusta a un gato. Con micropasos de 1/16 (MS1, MS2 y MS3 a 3,3 V) va mucho más suave: son 3.200 pasos por vuelta y 533,3 por bolsillo.
- **Atascos.** Si una croqueta frena el rotor, el motor pierde pasos sin avisar. Un truco habitual es retroceder un poco y volver a intentarlo.

## Comprobado en el modelo

- Los STL releídos del disco: mallas cerradas y dentro de la cama. Lo laminado tampoco se sale.
- Ninguna colisión entre piezas, compradas incluidas: motor, Nucleo, shield, A4988, HC-SR04 y las cabezas de los tornillos de la bandeja.
- El rotor gira sin rozar, comprobado cada 3°, y sale por el lado al quitar la tapa.
- La tapa del dosificador sale por el lado sin quitar la bandeja, y la bandeja sale hacia atrás sin tocar nada.
- La tolva se levanta sin chocar, y la tapa sale hacia arriba con el sensor puesto.
- El plato entra en su anillo con 0,4 mm de holgura y queda a 2 mm del dosificador.
- Cada tornillo de la tapa, de la bandeja y del soporte del sensor con al menos 1 mm de pared.
- Paredes de la tolva a 60° o más, rampa a 45°.
- Agujeros de la Nucleo tomados de la figura 5 del manual UM1724 de ST.

## Límites conocidos

- **Vuelco.** Se sostiene sola, pero con margen justo; ver Estabilidad. Para dejarla con un gato, **atorníllala a una tabla**.

## Estabilidad

Calculada con el centro de masas del modelo y el contorno real de la base: lo que hay que inclinarla, o empujarla en lo alto, para que caiga hacia cada lado. Tolva llena (unos 820 g) y motor de 280 g; vacía, los ángulos suben de 2 a 5° y los empujes bajan un 20 %.

| | Atrás | Lado del motor | Lado de la tapa | Frente |
|---|---:|---:|---:|---:|
| Base de 120 × 176 (la de antes) | 17°, 1,1 N | 21°, 1,4 N | 34°, 2,5 N | 44°, 3,5 N |
| **Base de 132 × 210 (la actual)** | 31°, 2,2 N | 26°, 1,8 N | 34°, 2,5 N | 44°, 3,5 N |
| Atornillada a una tabla de 20 × 25 cm | 54°, 4,8 N | 49°, 4,0 N | 55°, 5,0 N | 62°, 6,4 N |

- **Por qué se iba hacia atrás.** La tolva, el dosificador y el motor están en la mitad trasera, y la electrónica cuelga detrás: el centro de masas quedaba a 81 mm del frente de la base y a solo 35 mm del borde trasero. Con 1 N, lo que pesan 100 g, se caía.
- **Qué se hizo.** Alargar la cola hasta debajo de la electrónica y ensancharla bajo el motor. Duplica el empuje necesario hacia atrás, sube un 30 % el del lado del motor y cuesta 0,3 h y 5 g. Ahora nada sobresale de la base.
- **Qué significa.** Sobre una mesa, para la demostración, se sostiene sola y aguanta que la manipules. Un gato empuja bastante más de 2 N, así que para uso real va atornillada a la tabla: con ella el margen se duplica.
- **Patas curiosas.** La boca de la rampa está al alcance. Limita la corriente del A4988 al mínimo que mueva el rotor.
- **Capacidad y dosis.** Los ~136 g y los ~5 g por bolsillo suponen 0,45 g/cm³ de densidad. Calibra con tu comida.
