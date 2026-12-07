#!/usr/bin/env python3
"""
Comedero automatico de gatos, version rapida de imprimir.

Sin torre ni carcasa: el dosificador se apoya en la base sobre sus patas y la
tolva encaja encima. Sin balanza: el plato descansa en la base, centrado por un
anillo. La electronica va en una bandeja atornillada detras del dosificador, y
un sensor de ultrasonido HC-SR04 en la tapa de la tolva mide cuanta comida queda.

Genera un STL por pieza, ya orientado para imprimir sin soportes, comprueba
colisiones, voladizos y estabilidad, y escribe informe.json y la geometria
que usa el visor.

Uso:        python generar_modelo.py
Requiere:   pip install manifold3d numpy
Unidades:   milimetros.
Ejes:       X a la derecha, Y hacia atras, Z arriba. El frente del comedero es -Y.
Rotor:      seccion en (u, v), con u = y - Y_R y v = z - Z_R, extruida a lo largo de X.
"""
import json
import math
import sys
from pathlib import Path

import numpy as np
from manifold3d import CrossSection, JoinType, Manifold, OpType, set_circular_segments

set_circular_segments(96)
AQUI = Path(__file__).resolve().parent

# ---------------------------------------------------------------------------
# PARAMETROS. Cambia estos valores y vuelve a ejecutar el script.
# ---------------------------------------------------------------------------
CAMA = (220.0, 220.0, 250.0)

# Compra: mide tu pieza real antes de imprimir y ajusta aqui.
NEMA_LARGO = 40.0                # el 17HS4401, muy comun, mide 40
NEMA_LADO = 42.3
NEMA_AGUJEROS = 31.0
NEMA_PILOTO = 22.0
REBAJE_PILOTO = 2.6              # el piloto mide 2; el resto absorbe la comba del puente
NEMA_EJE_D = 5.0
NEMA_EJE_LARGO = 24.0            # el mas largo que se acepta; las tiendas dan 20, 22 o 24
EJE_SALIDA_MIN = 20.0            # el mas corto que se acepta
PLANO_MIN = 12.0                 # largo minimo de la parte plana del eje, desde la punta
NEMA_EJE_PLANO = 2.0             # distancia del centro al plano de la D
HOLGURA_D = 0.2                  # holgura radial del eje; subela si entra forzado

# Sensor de ultrasonido HC-SR04. Medidas habituales: compruebalas en el tuyo.
US_PCB_X, US_PCB_Y, US_PCB_Z = 45.2, 20.4, 1.6   # cotas de la foto de la tienda
US_CAPSULA_D = 16.0
US_CAPSULA_ALTO = 12.0           # desde la placa hasta la cara de la capsula
US_CAPSULA_SEP = 26.0            # entre centros
US_HOLGURA = 0.8                 # alrededor de cada capsula
US_HOLGURA_PCB = 0.7             # por lado: segun la tienda la placa mide de 43 a 45 mm
US_PARED = 1.6
US_TORN_X = 30.0                 # tornillos del soporte, a cada lado del centro
US_AGUJEROS = (42.5, 17.5)       # entre centros de los agujeros de las esquinas (foto del vendedor
                                 # y una medida con calibrador de 42 x 17; PiBorg da 40 x 15)
US_AGUJERO_PILOTO = 1.6          # para tornillo M2 autorroscante
US_AGUJERO_PROF = 6.0
US_CRISTAL = (9.2, 4.2, 3.8)     # cristal en la cara de las capsulas, junto al borde delantero
US_RANGO_MIN = 20.0              # mas cerca de 2 cm el HC-SR04 no mide bien

# Nucleo-64 MB1136 (UM1724, figura 5). dx a lo ancho y dy a lo largo, desde la
# esquina inferior izquierda con el USB arriba. Son tres agujeros, patron Arduino.
NUCLEO_X, NUCLEO_Y = 70.0, 82.5
NUCLEO_AGUJEROS = [(10.87, 55.11), (59.13, 53.84), (43.89, 3.04)]
NUCLEO_USB_X = 46.0              # medido sobre la figura, aproximado
SHIELD_X0, SHIELD_X1 = 8.33, 61.67
SHIELD_Y1 = 69.0
ALTURA_SHIELD = 20.1             # desde la cara superior de la Nucleo: estimado

# Rotor y camara
R_ROTOR = 27.0
R_CAMARA = 28.0
R_EXT = 30.5
SEMI_ANCHO = 22.0                # camara de 44 de ancho
LARGO_ROTOR = 42.6
N_ALABES = 6
GROSOR_ALABE = 3.2
R_CUBO = 9.0
GIRO_HELICE = 24.0               # el alabe entra poco a poco, reduce atascos
PLACA = 5.0                      # placa del motor
TAPA_D = 3.5                     # tapa del dosificador
PARED_RAMPA = 2.0
ZOCALO = 10.0                    # alto del encaje de la tolva

# Angulos medidos desde arriba y hacia el frente, en el sentido de giro.
PHI_CIERRE = 45.0                # borde de la boca de entrada
PHI_SALIDA_INI = 130.0
PHI_SALIDA_FIN = 200.0
PENDIENTE_RAMPA = 45.0
ALTURA_BOCA = 36.0
U_M = -36.0                      # donde termina la rampa respecto al eje

# Base y plato. Sin balanza, el plato se apoya directamente en la base.
SEMI_BASE = 60.0                 # radio de la zona del plato
SEMI_COLA = 60.0                 # medio ancho de la zona trasera, del lado de la tapa
Y_COLA = 150.0                   # la cola llega bajo la electronica: con 116 volcaba hacia atras con 1 N
X_DER = 72.0                     # la base se ensancha bajo el motor, el otro lado debil
PISO_BASE = 2.0
BANDA_BASE = 6.0                 # ancho del marco: el resto de la base va calado
ANILLO_ALTO = 3.0                # anillo que centra el plato
ANILLO_PARED = 1.6
ANILLO_HOLGURA = 0.4
Y_PLATO = 0.0
PLATO_R_PIE = 47.5
PLATO_R_BOCA = 52.0
PLATO_ALTO = 28.0
PLATO_PARED = 1.6

# Patas del dosificador
PARED_PATA = 2.0
ALTO_PIE = 5.0
LARGO_PIE = 16.0
U_PATA_T = 28.0                  # cara trasera de la pata trasera

# Tolva
TOLVA_PARED = 1.6
TOLVA_ALTO_CONO = 50.0
TOLVA_ALTO_RECTO = 30.0          # 20 mas que sin sensor: los 2 cm que no mide no restan comida
TOLVA_X = 50.0
TOLVA_SEMI_Y = 42.0
TOLVA_R = 12.0
PUNTA_HOLGURA = 0.25
PUNTA_PARED = 1.2
TAPA_TOLVA = 1.6

# Bandeja de la electronica, atornillada a dos costillas detras del dosificador.
# La Nucleo va de pie, mirando hacia atras, con el USB hacia el lado del motor.
U_MONTAJE = 32.0                 # cara trasera de las costillas, desde el eje del rotor
COSTILLA_FONDO = 11.0
COSTILLA_ALTO = 9.0
Z_COSTILLAS = (25.0, 59.0)       # entre los postes de la Nucleo, para que las cabezas no choquen
TORN_BANDEJA_X = (-16.0, 16.0)
PROF_TORN_BANDEJA = 9.0
BANDEJA_GROSOR = 2.5
BANDEJA_Z0 = 3.0                 # borde inferior: deja 1 mm sobre la base
ALTO_POSTE = 12.0
NUCLEO_X0 = -40.5                # x del borde de la placa opuesto al USB
NUCLEO_Z0 = 7.0                  # z del borde inferior de la placa
ZONA_DRIVER = (85.0, 56.0)       # protoboard de 400 puntos (suele medir 83 x 55): mide la tuya
PROTO_ALTO = 8.5

# Estimaciones para el informe
RHO_PLA = 1.24                   # g/cm3
RHO_COMIDA = 0.45                # g/cm3, densidad aparente tipica de pienso seco
INFILL = 0.15
CASCARA = 1.2                    # mm de perimetros y capas macizas
G_POR_HORA = 15.0
MASA_MOTOR = 280.0               # g
MASA_NUCLEO_SHIELD = 60.0        # g, las dos placas juntas
MASA_DRIVER = 40.0               # g, protoboard de 400 puntos con el A4988 y los cables
MASA_ULTRASONIDO = 9.0           # g

# ---------------------------------------------------------------------------
# Valores derivados
# ---------------------------------------------------------------------------
def polar(phi, r):
    a = math.radians(phi)
    return (-r * math.sin(a), r * math.cos(a))

Z_PLATO = PISO_BASE
Z_BORDE = Z_PLATO + PLATO_ALTO
Z_LABIO = Z_BORDE + 8.0
Y_LABIO = Y_PLATO + PLATO_R_BOCA - 8.0
Y_R = Y_LABIO - U_M
B = polar(PHI_SALIDA_FIN, R_CAMARA)
F = polar(PHI_SALIDA_INI, R_CAMARA)
_TAN = math.tan(math.radians(PENDIENTE_RAMPA))
V_L = B[1] - (B[0] - U_M) * _TAN
V_C = V_L + ALTURA_BOCA
Z_R = Z_LABIO - V_L
U_T = R_CAMARA * math.sin(math.radians(PHI_CIERRE))
Z_PAD = Z_R + R_EXT
Z_ASIENTO = Z_PAD + ZOCALO
Z_CONO = Z_ASIENTO + TOLVA_ALTO_CONO
Z_TOLVA = Z_CONO + TOLVA_ALTO_RECTO
V_SUELO = PISO_BASE - Z_R
U_PATA_F = (Y_PLATO + PLATO_R_BOCA + 2.0) - Y_R
R_ANILLO = PLATO_R_PIE + (PLATO_R_BOCA - PLATO_R_PIE) * ANILLO_ALTO / PLATO_ALTO + ANILLO_HOLGURA
# Sensor: la cara de las capsulas queda a ras de la cara inferior de la tapa.
Z_US_CARA = Z_TOLVA
Z_US_ASIENTO = Z_US_CARA + US_CAPSULA_ALTO
Z_LLENADO = Z_US_CARA - US_RANGO_MIN
# Bandeja
Y_BANDEJA = Y_R + U_MONTAJE
Y_CARA = Y_BANDEJA + BANDEJA_GROSOR
Z_DRIVER0 = NUCLEO_Z0 + NUCLEO_X + 7.0
BANDEJA_X0 = NUCLEO_X0 - 4.0
BANDEJA_X1 = NUCLEO_X0 + NUCLEO_Y + 3.5
X_ZONA = (BANDEJA_X0 + BANDEJA_X1) / 2
# Eje del motor: punta del eje mas largo y del mas corto, y fin de la D del rotor
X_CARA_MOTOR = SEMI_ANCHO + PLACA
X_PUNTA_LARGO = X_CARA_MOTOR - NEMA_EJE_LARGO
X_PUNTA_CORTO = X_CARA_MOTOR - EJE_SALIDA_MIN
X_FIN_D = X_PUNTA_LARGO + PLANO_MIN
X_PRISIONERO = LARGO_ROTOR / 2 - 10.0

# ---------------------------------------------------------------------------
# Utilidades de geometria
# ---------------------------------------------------------------------------
def rect(x0, y0, x1, y1):
    return CrossSection.square((x1 - x0, y1 - y0)).translate((x0, y0))

def rrect(x0, y0, x1, y1, r):
    if r <= 0:
        return rect(x0, y0, x1, y1)
    return rect(x0 + r, y0 + r, x1 - r, y1 - r).offset(r, JoinType.Round)

def poli(puntos):
    area = 0.0
    for (a, b), (c, d) in zip(puntos, puntos[1:] + puntos[:1]):
        area += a * d - c * b
    if area < 0:
        puntos = list(reversed(puntos))
    return CrossSection([[list(p) for p in puntos]])

def circulo(r, cx=0.0, cy=0.0):
    return CrossSection.circle(r).translate((cx, cy))

def prisma_z(s, z0, z1):
    return s.extrude(z1 - z0).translate((0, 0, z0))

def prisma_y(s, y0, y1):
    """Extruye a lo largo de Y una seccion dibujada en (x, z)."""
    return s.extrude(y1 - y0).rotate((90, 0, 0)).translate((0, y1, 0))

def prisma_x(s, c0, c1, giro=0.0, div=0):
    """Extruye una seccion (u, v) a lo largo de X en el marco del rotor."""
    m = s.extrude(c1 - c0, div, giro)
    return m.transform([[0, 0, 1, c0], [1, 0, 0, Y_R], [0, 1, 0, Z_R]])

def cil_z(r, z0, z1, x=0.0, y=0.0):
    return prisma_z(circulo(r, x, y), z0, z1)

def cil_y(r, y0, y1, x=0.0, z=0.0):
    return prisma_y(circulo(r, x, z), y0, y1)

def caja(x0, y0, z0, x1, y1, z1):
    return Manifold.cube((x1 - x0, y1 - y0, z1 - z0)).translate((x0, y0, z0))

def union(*ms):
    return Manifold.batch_boolean(list(ms), OpType.Add)

def rotar_x_rotor(m, grados):
    return (m.translate((0, -Y_R, -Z_R)).rotate((grados, 0, 0))
            .translate((0, Y_R, Z_R)))

def v_rampa(u):
    """Altura del piso interior de la rampa en la posicion u."""
    return B[1] - (B[0] - u) * _TAN

def punto_rampa(t, salida):
    """Punto a lo largo del piso (t de 0 a 1), desplazado hacia fuera de la rampa."""
    u = B[0] + (U_M - B[0]) * t
    n = math.hypot(1.0, _TAN)
    return (u + salida * _TAN / n, v_rampa(u) - salida / n)

def punto_techo(t, salida):
    """Punto a lo largo del techo de la rampa, desplazado hacia fuera."""
    du, dv = U_M - F[0], V_C - F[1]
    n = math.hypot(du, dv)
    return (F[0] + du * t + dv / n * salida, F[1] + dv * t - du / n * salida)

# ---------------------------------------------------------------------------
# Dosificador: todo es un prisma en X, asi se imprime tumbado sin soportes.
# ---------------------------------------------------------------------------
TORN_TAPA = [
    (-(R_EXT - 4.0), R_EXT - 7.0),      # coronacion, delante
    (R_EXT - 4.0, R_EXT - 7.0),         # coronacion, detras
    polar(235.0, R_CAMARA + 4.7),       # camara, detras abajo
    punto_rampa(0.40, 4.5),             # rampa, tramo medio
    punto_rampa(0.75, 4.5),             # rampa, tramo bajo
    punto_techo(0.20, 3.4),             # techo de la rampa
    (U_PATA_F + PARED_PATA + 3.1, V_SUELO + ALTO_PIE + 3.1),   # pata delantera
    (U_PATA_T - PARED_PATA - 3.1, V_SUELO + ALTO_PIE + 3.1),   # pata trasera
]
TORN_PIE = [(u, c) for u in (U_PATA_F + LARGO_PIE / 2 + 1, U_PATA_T - LARGO_PIE / 2 - 1)
            for c in (-13.0, 13.0)]
TORN_BANDEJA = [(x, z) for z in Z_COSTILLAS for x in TORN_BANDEJA_X]

def cavidad():
    rampa = poli([B, (U_M, V_L), (U_M, V_C), F, (0.0, 0.0)])
    return circulo(R_CAMARA) + rect(-U_T, 0, U_T, R_EXT + ZOCALO + 6) + rampa

def costillas():
    """Dos costillas de lado a lado detras de la pata trasera: ahi se atornilla la bandeja."""
    s = None
    for z in Z_COSTILLAS:
        v = z - Z_R
        c = rrect(U_MONTAJE - COSTILLA_FONDO, v - COSTILLA_ALTO / 2, U_MONTAJE, v + COSTILLA_ALTO / 2, 1.0)
        s = c if s is None else s + c
    return s

def silueta(con_costillas=True):
    """Contorno de paredes: lo que se extruye entre las dos placas, antes de vaciarlo."""
    s = cavidad().offset(PARED_RAMPA, JoinType.Round)
    s += circulo(R_EXT)
    s += rect(-R_EXT, R_EXT - 10, R_EXT, R_EXT)
    s += rect(-U_T - 2, R_EXT - 1, U_T + 2, R_EXT + ZOCALO)
    for (u, v) in TORN_TAPA:
        s += circulo(3.4, u, v)
    # Patas y pies
    s += rect(U_PATA_F, V_SUELO, U_PATA_F + PARED_PATA, v_rampa(U_PATA_F) - 0.5)
    s += rect(U_PATA_T - PARED_PATA, V_SUELO, U_PATA_T, -14.0)
    s += rect(U_PATA_F, V_SUELO, U_PATA_F + LARGO_PIE, V_SUELO + ALTO_PIE)
    s += rect(U_PATA_T - LARGO_PIE, V_SUELO, U_PATA_T, V_SUELO + ALTO_PIE)
    if con_costillas:
        s += costillas()
    # Redondea los rincones y recorta la boca y el encaje.
    s = s.offset(1.5, JoinType.Round).offset(-1.5, JoinType.Round)
    return s ^ rect(U_M, -300, 300, R_EXT + ZOCALO)

def silueta_placa(con_costillas=True):
    """Contorno de las placas laterales: rellena las patas y deja una ventana para ahorrar plastico."""
    s = silueta(con_costillas) + rect(U_PATA_F, V_SUELO, U_PATA_T, -14.0)
    ventana = rect(U_PATA_F + PARED_PATA, V_SUELO + ALTO_PIE, U_PATA_T - PARED_PATA, 0.0)
    ventana -= cavidad().offset(PARED_RAMPA + 4.0, JoinType.Round)
    ventana -= circulo(R_EXT + 4.0)
    for (u, v) in TORN_TAPA:
        ventana -= circulo(3.4 + 3.0, u, v)
    if con_costillas:
        # La placa del motor va sobre la cama: debajo de cada costilla tiene que haber plastico.
        ventana -= costillas().offset(2.0, JoinType.Round)
    ventana = ventana.offset(-2.5, JoinType.Round).offset(2.5, JoinType.Round)
    return (s - ventana) ^ rect(U_M, -300, 300, R_EXT + ZOCALO)

def hueco_salida():
    return cavidad() + rect(U_M - 20, V_L, U_M + 0.01, V_C)

def ranura_faldilla():
    """Ranura para una tira flexible, en el borde donde se cierra la entrada."""
    a = (-U_T + 0.3, U_T + 2.0)
    b = (-U_T - 4.0, U_T + 6.0)
    dx, dy = b[0] - a[0], b[1] - a[1]
    n = math.hypot(dx, dy)
    nx, ny = -dy / n * 0.8, dx / n * 0.8
    return poli([(a[0] + nx, a[1] + ny), (b[0] + nx, b[1] + ny),
                 (b[0] - nx, b[1] - ny), (a[0] - nx, a[1] - ny)])

def agujero_bandeja(x, z):
    return cil_y(1.35, Y_BANDEJA - PROF_TORN_BANDEJA, Y_BANDEJA + 0.1, x, z)

def dosificador():
    paredes = silueta() - hueco_salida() - ranura_faldilla()
    cuerpo = prisma_x(paredes, -SEMI_ANCHO, SEMI_ANCHO)
    placa = prisma_x(silueta_placa(), SEMI_ANCHO, SEMI_ANCHO + PLACA)
    x_ext = SEMI_ANCHO + PLACA
    # Motor: rebaje del piloto por fuera, agujero del eje y cabezas por dentro.
    quitar = [
        prisma_x(circulo(NEMA_PILOTO / 2 + 0.3), x_ext - REBAJE_PILOTO, x_ext + 0.1),
        prisma_x(circulo(4.6), SEMI_ANCHO - 0.1, x_ext + 0.1),
    ]
    p = NEMA_AGUJEROS / 2
    for du in (-p, p):
        for dv in (-p, p):
            quitar.append(prisma_x(circulo(1.7, du, dv), SEMI_ANCHO - 0.1, x_ext + 0.1))
            quitar.append(prisma_x(circulo(3.1, du, dv), SEMI_ANCHO - 0.1, SEMI_ANCHO + 3.0))
    cuerpo = cuerpo + placa
    for q in quitar:
        cuerpo -= q
    # Anillo de roce con el rotor
    cuerpo += prisma_x(circulo(R_CUBO - 0.5) - circulo(4.6), SEMI_ANCHO - 0.5, SEMI_ANCHO + 0.01)
    # Agujeros para tornillos autorroscantes M3
    for (u, v) in TORN_TAPA:
        cuerpo -= prisma_x(circulo(1.35, u, v), -SEMI_ANCHO - 0.1, -SEMI_ANCHO + 10.0)
    for (u, c) in TORN_PIE:
        cuerpo -= cil_z(1.35, PISO_BASE - 0.1, PISO_BASE + ALTO_PIE + 0.1, c, Y_R + u)
    for (x, z) in TORN_BANDEJA:
        cuerpo -= agujero_bandeja(x, z)
    return cuerpo

def tapa_dosificador():
    # Sin costillas: la tapa no toca la bandeja y sale por el lado sin desmontarla.
    x0, x1 = -SEMI_ANCHO - TAPA_D, -SEMI_ANCHO
    t = prisma_x(silueta_placa(False), x0, x1)
    for (u, v) in TORN_TAPA:
        t -= prisma_x(circulo(1.7, u, v), x0 - 0.1, x1 + 0.1)
    t -= prisma_x(circulo(4.3), x1 - 2.4, x1 + 0.1)
    t += prisma_x(circulo(R_CUBO - 0.5) - circulo(4.3), x1 - 0.01, x1 + 0.5)
    return t

def seccion_rotor():
    s = circulo(R_CUBO)
    for k in range(N_ALABES):
        s += (rect(-GROSOR_ALABE / 2, R_CUBO - 2, GROSOR_ALABE / 2, R_ROTOR + 2)
              .rotate(360.0 * k / N_ALABES))
    s = s.offset(1.6, JoinType.Round).offset(-1.6, JoinType.Round)
    s = s.offset(-1.0, JoinType.Round).offset(1.0, JoinType.Round)
    return s ^ circulo(R_ROTOR)

def cil_x_radial(theta, c):
    """Cilindro radial de M3 en el marco del rotor, en el angulo theta."""
    m = Manifold.cylinder(14.0, 1.35, 1.35, 32)
    a = math.radians(theta)
    e3 = np.array([0.0, math.cos(a), math.sin(a)])
    e1 = np.array([1.0, 0.0, 0.0])
    e2 = np.cross(e3, e1)
    return m.transform([[e1[0], e2[0], e3[0], c],
                        [e1[1], e2[1], e3[1], Y_R],
                        [e1[2], e2[2], e3[2], Z_R]])

def rotor():
    c0, c1 = -LARGO_ROTOR / 2, LARGO_ROTOR / 2
    r = prisma_x(seccion_rotor(), c0, c1, GIRO_HELICE, 40)
    # Busca el centro de un bolsillo a la altura del prisionero.
    c_p = X_PRISIONERO
    libres = []
    for t in range(0, 60):
        a = math.radians(t)
        prueba = prisma_x(circulo(1.35, math.cos(a) * 15, math.sin(a) * 15), c_p - 1.35, c_p + 1.35)
        if (r ^ prueba).volume() < 1e-6:
            libres.append(t)
    theta = sum(libres) / len(libres) if libres else 0.0
    # Eje en D con el plano mirando al prisionero. La D solo va al fondo, donde cae la
    # parte plana de cualquier eje aceptado; la entrada es redonda por si el plano es corto.
    redondo = circulo(NEMA_EJE_D / 2 + HOLGURA_D)
    en_d = redondo ^ rect(-10, -10, NEMA_EJE_PLANO + HOLGURA_D, 10).rotate(theta)
    r -= prisma_x(en_d, c1 - 20.3, X_FIN_D)
    r -= prisma_x(redondo, X_FIN_D - 0.01, c1 + 0.1)
    # Mun de apoyo en la tapa
    r += prisma_x(circulo(4.0), c0 - 2.2, c0 + 0.01)
    # Prisionero M3 radial, autorroscante
    r -= cil_x_radial(theta, c_p)
    return r, theta

# ---------------------------------------------------------------------------
# Tolva, su tapa y el soporte del sensor
# ---------------------------------------------------------------------------
def s_tolva_arriba(extra=0.0):
    return rrect(-TOLVA_X + extra, Y_R - TOLVA_SEMI_Y + extra,
                 TOLVA_X - extra, Y_R + TOLVA_SEMI_Y - extra, TOLVA_R - extra)

def loft(a, z0, b, z1):
    return Manifold.batch_hull([prisma_z(a, z0, z0 + 0.01), prisma_z(b, z1 - 0.01, z1)])

def interior_tolva(extra=0.0):
    """Hueco de la tolva. Con extra > 0 queda separado de la pared (lo usa el visor)."""
    h, k = PUNTA_HOLGURA, PUNTA_PARED + extra
    punta_int = rrect(-SEMI_ANCHO + h + k, Y_R - U_T + h + k, SEMI_ANCHO - h - k, Y_R + U_T - h - k, 1.0)
    return union(prisma_z(punta_int, Z_PAD, Z_ASIENTO + 0.01),
                 loft(punta_int, Z_ASIENTO, s_tolva_arriba(TOLVA_PARED + extra), Z_CONO),
                 prisma_z(s_tolva_arriba(TOLVA_PARED + extra), Z_CONO - 0.01, Z_TOLVA + 1))

def tolva():
    h = PUNTA_HOLGURA
    punta_ext = rrect(-SEMI_ANCHO + h, Y_R - U_T + h, SEMI_ANCHO - h, Y_R + U_T - h, 2.0)
    ext = union(prisma_z(punta_ext, Z_PAD + 0.5, Z_ASIENTO + 0.01),
                loft(punta_ext, Z_ASIENTO, s_tolva_arriba(0), Z_CONO),
                prisma_z(s_tolva_arriba(0), Z_CONO - 0.01, Z_TOLVA))
    inte = interior_tolva()
    return ext - inte, inte ^ caja(-200, -200, Z_PAD + 0.5, 200, 300, Z_TOLVA)

def ranura_sensor():
    """Hueco de las dos capsulas, de una pieza: no depende de la separacion exacta."""
    r = US_CAPSULA_D / 2 + US_HOLGURA
    m = US_CAPSULA_SEP / 2
    return rrect(-m - r, Y_R - r, m + r, Y_R + r, r - 0.001)

def tapa_tolva():
    t = prisma_z(s_tolva_arriba(0), Z_TOLVA, Z_TOLVA + TAPA_TOLVA)
    faldon = s_tolva_arriba(TOLVA_PARED + 0.4) - s_tolva_arriba(TOLVA_PARED + 1.8)
    t += prisma_z(faldon, Z_TOLVA - 6.0, Z_TOLVA + 0.01)
    y0 = Y_R - TOLVA_SEMI_Y
    t += prisma_z(rrect(-14, y0 - 7, 14, y0 + 6, 3), Z_TOLVA, Z_TOLVA + TAPA_TOLVA)
    t -= prisma_z(ranura_sensor(), Z_TOLVA - 1, Z_TOLVA + TAPA_TOLVA + 1)
    for x in (-US_TORN_X, US_TORN_X):
        t -= cil_z(1.7, Z_TOLVA - 1, Z_TOLVA + TAPA_TOLVA + 1, x, Y_R)
    return t

def soporte_ultrasonido():
    """Levanta la placa del HC-SR04 lo justo para que las capsulas queden a ras de la tapa."""
    z0, z1 = Z_TOLVA + TAPA_TOLVA, Z_US_ASIENTO
    hx, hy, p = US_PCB_X / 2 + US_HOLGURA_PCB, US_PCB_Y / 2 + US_HOLGURA_PCB, US_PARED
    contorno = rrect(-hx - p, Y_R - hy - p, hx + p, Y_R + hy + p, 2.0)
    orejas = rrect(-US_TORN_X - 4, Y_R - 4, US_TORN_X + 4, Y_R + 4, 4.0)
    s = (contorno + orejas).offset(2.0, JoinType.Round).offset(-2.0, JoinType.Round)
    m = prisma_z(s - ranura_sensor(), z0, z1)
    # Bolsillo de la placa: paredes delante y a los lados; detras queda abierto para el conector.
    marco = contorno - rect(-hx, Y_R - hy, hx, Y_R + hy + p + 1)
    m += prisma_z(marco, z1 - 0.01, z1 + US_PCB_Z + 1.4)
    # Muesca trasera para las soldaduras del conector, que asoman por la cara de las capsulas
    m -= caja(-7, Y_R + US_CAPSULA_D / 2, z1 - 3, 7, Y_R + hy + p + 1, z1 + 5)
    # Hueco delantero para el cristal: va entre las capsulas y se sale de la ranura
    m -= caja(-7, Y_R - hy, z1 - US_CRISTAL[2] - 1.2, 7, Y_R - US_CAPSULA_D / 2 + 0.01, z1 + 5)
    for x in (-US_TORN_X, US_TORN_X):
        m -= cil_z(1.35, z0 - 1, z0 + 8, x, Y_R)
    # Agujeros guia para fijar la placa con 4 M2 por sus agujeros de las esquinas
    for (x, y) in agujeros_sensor():
        m -= cil_z(US_AGUJERO_PILOTO / 2, z1 - US_AGUJERO_PROF, z1 + 5, x, y)
    return m

def agujeros_sensor():
    ax, ay = US_AGUJEROS[0] / 2, US_AGUJEROS[1] / 2
    return [(sx * ax, Y_R + sy * ay) for sx in (-1, 1) for sy in (-1, 1)]

# ---------------------------------------------------------------------------
# Base y plato
# ---------------------------------------------------------------------------
def s_base():
    return CrossSection.batch_hull([
        circulo(SEMI_BASE, 0, Y_PLATO),
        circulo(4.0, -SEMI_COLA + 4, Y_COLA - 4), circulo(4.0, X_DER - 4, Y_COLA - 4),
        circulo(4.0, X_DER - 4, 20.0)])

AGUJEROS_TABLA = [(-48.0, Y_COLA - 12.0), (48.0, Y_COLA - 12.0),
                  (-38.9, Y_PLATO - 38.9), (38.9, Y_PLATO - 38.9)]

def base():
    s = s_base()
    # Solo hay plastico en el marco, bajo el plato, bajo los pies y alrededor de los tornillos.
    macizo = circulo(SEMI_BASE, 0, Y_PLATO) - circulo(PLATO_R_PIE - 7.0, 0, Y_PLATO)
    macizo += rect(-5, Y_PLATO - SEMI_BASE, 5, Y_COLA)
    macizo += rect(-SEMI_BASE, Y_PLATO - 5, SEMI_BASE, Y_PLATO + 5)
    macizo += rect(-SEMI_COLA, Y_R - 4, X_DER, Y_R + 4)    # travesano que ata los bordes al centro
    for u0 in (U_PATA_F, U_PATA_T - LARGO_PIE):
        macizo += rrect(-SEMI_ANCHO - TAPA_D - 2.5, Y_R + u0 - 3, SEMI_ANCHO + PLACA + 2.5,
                        Y_R + u0 + LARGO_PIE + 3, 2.0)
    for (x, y) in AGUJEROS_TABLA:
        macizo += circulo(7.0, x, y)
    ventanas = (s.offset(-BANDA_BASE, JoinType.Round) - macizo)
    ventanas = ventanas.offset(-3.0, JoinType.Round).offset(3.0, JoinType.Round)
    b = prisma_z(s - ventanas, 0, PISO_BASE)
    # Anillo que centra el plato
    anillo = circulo(R_ANILLO + ANILLO_PARED, 0, Y_PLATO) - circulo(R_ANILLO, 0, Y_PLATO)
    b += prisma_z(anillo, PISO_BASE - 0.01, PISO_BASE + ANILLO_ALTO)
    # Tornillos de los pies del dosificador.
    # Avellanados: la cabeza queda a ras y la base asienta plana en la tabla.
    for (u, c_) in TORN_PIE:
        b -= cil_z(1.7, -1, PISO_BASE + 1, c_, Y_R + u)
        b -= Manifold.cylinder(1.5, 3.2, 1.7, 48).translate((c_, Y_R + u, 0))
    # Para atornillarla a una tabla
    for (x, y) in AGUJEROS_TABLA:
        b -= cil_z(2.2, -1, PISO_BASE + 1, x, y)
    return b

def plato():
    e = PLATO_PARED
    rp, rb, h = PLATO_R_PIE, PLATO_R_BOCA, PLATO_ALTO
    r_rincon = 8.0
    perfil = [(0, 0), (rp, 0), (rb, h), (rb - e, h)]
    ri = rb - e - (rb - rp) * (h - e - r_rincon) / h
    n = 12
    for i in range(n + 1):
        a = math.pi / 2 * i / n
        perfil.append((ri - r_rincon + r_rincon * math.cos(a), e + r_rincon - r_rincon * math.sin(a)))
    perfil.append((0, e))
    m = Manifold.revolve(CrossSection([[list(p) for p in perfil]]), 192)
    return m.translate((0, Y_PLATO, Z_PLATO))

# ---------------------------------------------------------------------------
# Bandeja de la electronica. La Nucleo va de pie y mirando hacia atras. Vista
# desde atras, el USB queda a la izquierda, que es como se lee derecho el display.
# Marco de la placa: dx a lo ancho (sube en Z), dy hacia el USB (+X) y h hacia
# atras desde la cara de la bandeja.
# ---------------------------------------------------------------------------
def punto_placa(dx, dy):
    return NUCLEO_X0 + dy, NUCLEO_Z0 + dx

def en_placa(dx0, dy0, h0, dx1, dy1, h1):
    return caja(NUCLEO_X0 + dy0, Y_CARA + h0, NUCLEO_Z0 + dx0,
                NUCLEO_X0 + dy1, Y_CARA + h1, NUCLEO_Z0 + dx1)

def s_bandeja():
    """Contorno en (x, z): la Nucleo abajo y la protoboard encima."""
    w, h = ZONA_DRIVER
    z_top = NUCLEO_Z0 + NUCLEO_X + 4.0
    baja = rrect(BANDEJA_X0, BANDEJA_Z0, BANDEJA_X1, z_top, 5.0)
    alta = rrect(X_ZONA - w / 2 - 3, z_top - 5, X_ZONA + w / 2 + 3, Z_DRIVER0 + h + 3, 5.0)
    s = (baja + alta).offset(4.0, JoinType.Round).offset(-4.0, JoinType.Round)
    s -= rrect(-30, 32, 30, 52, 4.0)                       # ventana entre los tornillos
    # Ventana detras de la protoboard: su adhesivo pega en el marco de 10 mm que queda
    s -= rrect(X_ZONA - w / 2 + 10, Z_DRIVER0 + 10, X_ZONA + w / 2 - 10, Z_DRIVER0 + h - 10, 4.0)
    for (x, z) in TORN_BANDEJA:
        s -= circulo(1.7, x, z)
    return s

def soporte_control():
    m = prisma_y(s_bandeja(), Y_BANDEJA, Y_CARA)
    for (dx, dy) in NUCLEO_AGUJEROS:
        x, z = punto_placa(dx, dy)
        m += cil_y(3.2, Y_CARA - 0.01, Y_CARA + ALTO_POSTE, x, z)
    for (dx, dy) in NUCLEO_AGUJEROS:
        x, z = punto_placa(dx, dy)
        m -= cil_y(1.35, Y_BANDEJA + 1.0, Y_CARA + ALTO_POSTE + 1, x, z)
    return m

def nucleo():
    h0, h1 = ALTO_POSTE, ALTO_POSTE + 1.6
    pcb = en_placa(0, 0, h0, NUCLEO_X, NUCLEO_Y, h1)
    pines = union(en_placa(1, 3, h0 - 8, 7, 60, h0 + 0.01),
                  en_placa(NUCLEO_X - 7, 3, h0 - 8, NUCLEO_X - 1, 60, h0 + 0.01))
    usb = en_placa(NUCLEO_USB_X - 4, NUCLEO_Y - 6, h1 - 0.01, NUCLEO_USB_X + 4, NUCLEO_Y + 1.5, h1 + 4)
    return union(pcb, pines, usb)

def shield():
    h0 = ALTO_POSTE + 1.6
    p0, p1 = h0 + 9.5, h0 + 11.1
    conector = union(en_placa(SHIELD_X0 + 1, 8, h0, SHIELD_X0 + 4, 56, p0 + 0.01),
                     en_placa(SHIELD_X1 - 4, 8, h0, SHIELD_X1 - 1, 56, p0 + 0.01))
    pcb = en_placa(SHIELD_X0, 0, p0, SHIELD_X1, SHIELD_Y1, p1)
    alto = en_placa(22, 28, p1 - 0.01, 52, 66, h0 + ALTURA_SHIELD)
    return union(conector, pcb, alto)

def driver():
    """Protoboard de 400 puntos pegada con su adhesivo, con el A4988 cruzando el canal central."""
    w, h = ZONA_DRIVER
    pb = caja(X_ZONA - w / 2, Y_CARA, Z_DRIVER0, X_ZONA + w / 2, Y_CARA + PROTO_ALTO, Z_DRIVER0 + h)
    zc = Z_DRIVER0 + h / 2
    a4 = caja(X_ZONA - 10.2, Y_CARA + PROTO_ALTO - 0.01, zc - 7.6, X_ZONA + 10.2, Y_CARA + PROTO_ALTO + 13, zc + 7.6)
    return union(pb, a4)

def tornillos_bandeja():
    return union(*[cil_y(2.75, Y_CARA, Y_CARA + 3.0, x, z) for (x, z) in TORN_BANDEJA])

def ultrasonido():
    za = Z_US_ASIENTO
    pcb = caja(-US_PCB_X / 2, Y_R - US_PCB_Y / 2, za, US_PCB_X / 2, Y_R + US_PCB_Y / 2, za + US_PCB_Z)
    capsulas = union(*[cil_z(US_CAPSULA_D / 2, Z_US_CARA, za + 0.01, x, Y_R)
                       for x in (-US_CAPSULA_SEP / 2, US_CAPSULA_SEP / 2)])
    chips = caja(-10, Y_R - 7, za + US_PCB_Z - 0.01, 10, Y_R + 5, za + US_PCB_Z + 3)
    conector = caja(-5.1, Y_R + US_PCB_Y / 2 - 2.5, za + US_PCB_Z - 0.01,
                    5.1, Y_R + US_PCB_Y / 2 + 6, za + US_PCB_Z + 2.5)
    # Lo que asoma por la cara de las capsulas: el cristal y las soldaduras del conector
    cx, cy, cz = US_CRISTAL
    y_cristal = Y_R - US_PCB_Y / 2 + 0.4
    cristal = caja(-cx / 2, y_cristal, za - cz, cx / 2, y_cristal + cy, za + 0.01)
    soldaduras = caja(-4.5, Y_R + US_PCB_Y / 2 - 2.0, za - 1.5, 4.5, Y_R + US_PCB_Y / 2 - 0.5, za + 0.01)
    return union(pcb, capsulas, chips, conector, cristal, soldaduras)

def motor():
    x = SEMI_ANCHO + PLACA
    l = NEMA_LADO / 2
    return prisma_x(rrect(-l, -l, l, l, 3), x, x + NEMA_LARGO) + prisma_x(circulo(NEMA_PILOTO / 2), x - 2, x)

def eje_motor(theta):
    x = SEMI_ANCHO + PLACA
    s = circulo(NEMA_EJE_D / 2) ^ rect(-10, -10, NEMA_EJE_PLANO, 10).rotate(theta)
    return prisma_x(s, x - NEMA_EJE_LARGO, x)

def piezas():
    r, theta = rotor()
    tol, inte = tolva()
    return {
        "base": base(),
        "plato": plato(),
        "dosificador": dosificador(),
        "tapa_dosificador": tapa_dosificador(),
        "rotor": r,
        "tolva": tol,
        "tapa_tolva": tapa_tolva(),
        "soporte_ultrasonido": soporte_ultrasonido(),
        "soporte_control": soporte_control(),
    }, {
        "motor": motor(),
        "eje": eje_motor(theta),
        "ultrasonido": ultrasonido(),
        "nucleo": nucleo(),
        "shield": shield(),
        "driver": driver(),
        "tornillos": tornillos_bandeja(),
    }, inte, theta

# ---------------------------------------------------------------------------
# Orientacion de impresion: siempre una rotacion, nunca un espejo.
# ---------------------------------------------------------------------------
ORIENTACION = {
    "base": ([1, 0, 0], [0, 1, 0], [0, 0, 1], "tal cual, piso sobre la cama"),
    "plato": ([1, 0, 0], [0, 1, 0], [0, 0, 1], "pie sobre la cama"),
    "dosificador": ([0, -1, 0], [0, 0, 1], [-1, 0, 0], "tumbado, placa del motor sobre la cama"),
    "tapa_dosificador": ([0, 1, 0], [0, 0, 1], [1, 0, 0], "cara exterior sobre la cama"),
    "rotor": ([0, -1, 0], [0, 0, 1], [-1, 0, 0], "de pie, con la entrada del eje sobre la cama"),
    "tolva": ([1, 0, 0], [0, -1, 0], [0, 0, -1], "boca ancha sobre la cama"),
    "tapa_tolva": ([1, 0, 0], [0, -1, 0], [0, 0, -1], "cara superior sobre la cama"),
    "soporte_ultrasonido": ([1, 0, 0], [0, 1, 0], [0, 0, 1], "tal cual, la cara que va contra la tapa sobre la cama"),
    "soporte_control": ([1, 0, 0], [0, 0, -1], [0, 1, 0], "tumbada, postes hacia arriba"),
}

def a_cama(m, nombre):
    fx, fy, fz, _ = ORIENTACION[nombre]
    r = np.array([fx, fy, fz], dtype=float)
    if abs(np.linalg.det(r) - 1.0) > 1e-9:
        raise ValueError(f"{nombre}: la orientacion no es una rotacion")
    girada = m.transform([[*fx, 0], [*fy, 0], [*fz, 0]])
    x0, y0, z0, x1, y1, z1 = girada.bounding_box()
    return girada.translate((CAMA[0] / 2 - (x0 + x1) / 2, CAMA[1] / 2 - (y0 + y1) / 2, -z0))

# ---------------------------------------------------------------------------
# Mallas
# ---------------------------------------------------------------------------
def malla(m):
    mesh = m.to_mesh()
    v = np.asarray(mesh.vert_properties, dtype=np.float64)[:, :3]
    t = np.asarray(mesh.tri_verts, dtype=np.int64)
    return v, t

def escribir_stl(m, ruta, titulo):
    v, t = malla(m)
    a, b, c = v[t[:, 0]], v[t[:, 1]], v[t[:, 2]]
    n = np.cross(b - a, c - a)
    largo = np.linalg.norm(n, axis=1, keepdims=True)
    n = np.divide(n, largo, out=np.zeros_like(n), where=largo > 0)
    registro = np.zeros(len(t), dtype=[("n", "<f4", 3), ("a", "<f4", 3), ("b", "<f4", 3),
                                       ("c", "<f4", 3), ("attr", "<u2")])
    registro["n"], registro["a"], registro["b"], registro["c"] = n, a, b, c
    with open(ruta, "wb") as f:
        f.write(titulo.encode("ascii", "replace")[:80].ljust(80, b" "))
        f.write(np.uint32(len(t)).tobytes())
        f.write(registro.tobytes())

def centro_masa(m):
    v, t = malla(m)
    a, b, c = v[t[:, 0]], v[t[:, 1]], v[t[:, 2]]
    vol = np.einsum("ij,ij->i", a, np.cross(b, c)) / 6.0
    return ((a + b + c) / 4.0 * vol[:, None]).sum(axis=0) / vol.sum()

def voladizos(m, limite=45.0):
    """Triangulos que miran hacia abajo mas alla del limite, fuera de la cama."""
    v, t = malla(m)
    a, b, c = v[t[:, 0]], v[t[:, 1]], v[t[:, 2]]
    n = np.cross(b - a, c - a)
    area = np.linalg.norm(n, axis=1) / 2.0
    nz = np.divide(n[:, 2], 2 * area, out=np.zeros_like(area), where=area > 0)
    zc = (a[:, 2] + b[:, 2] + c[:, 2]) / 3.0
    mal = (nz < -math.cos(math.radians(limite))) & (zc > 0.3)
    resumen = {"area_mm2": float(area[mal].sum()), "techos": []}
    planos = mal & (nz < -0.999)
    for z in np.unique(np.round(zc[planos], 1)):
        sel = planos & (np.abs(zc - z) < 0.06)
        pts = np.vstack([a[sel], b[sel], c[sel]])
        resumen["techos"].append({
            "z": float(z),
            "area_mm2": float(area[sel].sum()),
            "ancho_x": float(pts[:, 0].max() - pts[:, 0].min()),
            "ancho_y": float(pts[:, 1].max() - pts[:, 1].min()),
        })
    return resumen

def estimar_masa(m, infill=INFILL):
    v = m.volume() / 1000.0
    a = m.surface_area() / 100.0
    cascara = min(v, a * CASCARA / 10.0)
    relleno = max(0.0, v - cascara)
    return (cascara + relleno * infill) * RHO_PLA

def comida_hasta(inte, z):
    return inte ^ caja(-200, -200, -10, 200, 300, z)

# ---------------------------------------------------------------------------
# Comprobaciones
# ---------------------------------------------------------------------------
def comprobar(pz, compradas, inte, theta):
    todo = dict(pz)
    todo.update(compradas)
    cajas = np.array([m.bounding_box() for m in todo.values()])
    alto = float(cajas[:, 5].max())
    inf = {"parametros": {
        "Y_R": Y_R, "Z_R": Z_R, "alto_total": alto,
        "z_borde_plato": Z_BORDE, "z_labio": Z_LABIO, "z_tolva": Z_TOLVA,
        "z_llenado": Z_LLENADO, "theta_prisionero": theta,
        "medidas_totales_mm": [round(float(cajas[:, 3].max() - cajas[:, 0].min()), 0),
                               round(float(cajas[:, 4].max() - cajas[:, 1].min()), 0), round(alto, 0)],
    }}
    fallos = []

    # 1. Mallas cerradas, un solo cuerpo y tamano de cama
    inf["piezas"] = {}
    masa_total = 0.0
    for nombre, m in pz.items():
        if m.status().name != "NoError" or m.is_empty():
            fallos.append(f"{nombre}: malla con error {m.status()}")
        c = a_cama(m, nombre)
        x0, y0, z0, x1, y1, z1 = c.bounding_box()
        tam = (x1 - x0, y1 - y0, z1 - z0)
        girable = (tam[1], tam[0], tam[2])
        if not (all(t <= l for t, l in zip(tam, CAMA)) or all(t <= l for t, l in zip(girable, CAMA))):
            fallos.append(f"{nombre}: no cabe en la cama {tam}")
        trozos = len(m.decompose())
        if trozos != 1:
            fallos.append(f"{nombre}: {trozos} cuerpos separados")
        masa = estimar_masa(m)
        masa_total += masa
        vol = voladizos(c)
        inf["piezas"][nombre] = {
            "tamano_mm": [round(t, 1) for t in tam],
            "volumen_cm3": round(m.volume() / 1000.0, 1),
            "masa_g": round(masa, 0),
            "horas": round(masa / G_POR_HORA, 1),
            "genero": m.genus(),
            "cuerpos": trozos,
            "triangulos": m.num_tri(),
            "orientacion": ORIENTACION[nombre][3],
            "voladizo_area_mm2": round(vol["area_mm2"], 0),
            "techos_planos": vol["techos"],
        }
    inf["totales"] = {"masa_g": round(masa_total), "horas": round(masa_total / G_POR_HORA, 0)}

    # 1b. Cada tornillo de la tapa tiene al menos 1 mm de pared alrededor
    sil = silueta()
    vacio = hueco_salida() + ranura_faldilla()
    inf["tornillos_tapa_ok"] = True
    for (u, v) in TORN_TAPA:
        zona = circulo(1.35 + 1.0, u, v)
        if (zona ^ vacio).area() > 1e-6 or (zona - sil).area() > 1e-6:
            inf["tornillos_tapa_ok"] = False
            fallos.append(f"tornillo de tapa en ({u:.1f}, {v:.1f}) con pared insuficiente")

    # 1c. Lo mismo para la bandeja y el soporte del sensor, en 3D
    paredes = {}
    for (x, z) in TORN_BANDEJA:
        aro = cil_y(1.35 + 1.0, Y_BANDEJA - PROF_TORN_BANDEJA - 1.0, Y_BANDEJA - 0.05, x, z) - agujero_bandeja(x, z)
        paredes[f"bandeja ({x:.0f}, {z:.0f})"] = round((aro - pz["dosificador"]).volume(), 3)
    z0 = Z_TOLVA + TAPA_TOLVA
    for x in (-US_TORN_X, US_TORN_X):
        aro = cil_z(1.35 + 1.0, z0 + 0.05, z0 + 9.0, x, Y_R) - cil_z(1.35, z0 - 1, z0 + 8, x, Y_R)
        paredes[f"sensor ({x:.0f})"] = round((aro - pz["soporte_ultrasonido"]).volume(), 3)
    for (x, y) in agujeros_sensor():
        zs = Z_US_ASIENTO
        aro = (cil_z(US_AGUJERO_PILOTO / 2 + 1.0, zs - US_AGUJERO_PROF - 0.5, zs - 0.05, x, y)
               - cil_z(US_AGUJERO_PILOTO / 2, zs - US_AGUJERO_PROF, zs + 1, x, y))
        paredes[f"M2 placa ({x:.0f}, {y - Y_R:.0f})"] = round((aro - pz["soporte_ultrasonido"]).volume(), 3)
    inf["tornillos_pared_fuera_mm3"] = paredes
    for k, vol in paredes.items():
        if vol > 0.05:
            fallos.append(f"tornillo {k} con pared insuficiente ({vol} mm3 fuera)")

    # 2. Colisiones entre todas las piezas en su posicion final
    nombres = list(todo)
    colisiones = []
    for i, a in enumerate(nombres):
        for b in nombres[i + 1:]:
            if {a, b} == {"eje", "motor"}:
                continue
            vol = (todo[a] ^ todo[b]).volume()
            if vol > 1.0:
                colisiones.append({"a": a, "b": b, "mm3": round(vol, 1)})
    inf["colisiones"] = colisiones
    if colisiones:
        fallos.append(f"{len(colisiones)} colisiones")

    # 3. El rotor gira sin tocar nada
    roces = 0.0
    for g in np.arange(0.0, 60.0, 3.0):
        r = rotar_x_rotor(pz["rotor"], float(g))
        roces = max(roces, (r ^ pz["dosificador"]).volume(), (r ^ pz["tapa_dosificador"]).volume())
    inf["rotor_roce_mm3"] = round(roces, 3)
    if roces > 0.01:
        fallos.append(f"el rotor roza: {roces:.2f} mm3")

    # 3a. Con cualquier eje aceptado (de EJE_SALIDA_MIN a NEMA_EJE_LARGO, con al menos
    #     PLANO_MIN de plano), el prisionero aprieta sobre el plano y la D no pisa lo redondo.
    inf["eje"] = {"salida_mm": [EJE_SALIDA_MIN, NEMA_EJE_LARGO], "plano_min_mm": PLANO_MIN,
                  "d_entre_x": [round(LARGO_ROTOR / 2 - 20.3, 2), X_FIN_D], "prisionero_x": X_PRISIONERO,
                  "d_util_eje_corto_mm": round(X_FIN_D - X_PUNTA_CORTO, 1)}
    if not (X_PUNTA_CORTO + 1.85 <= X_PRISIONERO <= X_FIN_D - 1.85):
        fallos.append("el prisionero no cae sobre el plano de todos los ejes aceptados")

    # 3b. Montaje: la tolva sale hacia arriba; sin la tapa, el rotor sale por el lado;
    #     la tapa sale por el lado sin quitar la bandeja; la bandeja sale hacia atras.
    def barrido(piezas_mueven, contra, direccion, hasta):
        peor = 0.0
        for d in np.arange(0.0, hasta + 0.1, 2.0):
            for p in piezas_mueven:
                m = todo[p].translate(tuple(float(d) * x for x in direccion))
                for c in contra:
                    peor = max(peor, (m ^ todo[c]).volume())
        return round(peor, 1)
    electronica = ["soporte_control", "nucleo", "shield", "driver", "tornillos"]
    inf["montaje"] = {
        "tolva_hacia_arriba": barrido(["tolva"], ["dosificador", "tapa_dosificador"], (0, 0, 1), 40.0),
        "rotor_por_el_lado": barrido(["rotor"], ["dosificador"], (-1, 0, 0), 60.0),
        "tapa_por_el_lado": barrido(["tapa_dosificador"], electronica + ["base"], (-1, 0, 0), 40.0),
        "bandeja_hacia_atras": barrido(electronica, ["dosificador", "base", "tolva"], (0, 1, 0), 30.0),
        "tapa_tolva_hacia_arriba": barrido(["tapa_tolva", "soporte_ultrasonido", "ultrasonido"],
                                           ["tolva", "dosificador"], (0, 0, 1), 30.0),
    }
    for clave, vol in inf["montaje"].items():
        if vol > 1.0:
            fallos.append(f"montaje {clave}: choca ({vol} mm3)")

    # 4. Holguras del plato: entra en su anillo y no toca el dosificador
    anillo = prisma_z(circulo(R_ANILLO + ANILLO_PARED, 0, Y_PLATO) - circulo(R_ANILLO, 0, Y_PLATO),
                      PISO_BASE + 0.01, PISO_BASE + ANILLO_ALTO)
    holguras = {
        "plato/anillo": round(float(pz["plato"].min_gap(anillo, 10.0)), 2),
        "plato/dosificador": round(float(pz["plato"].min_gap(pz["dosificador"], 30.0)), 2),
        "bandeja/base": round(float(pz["soporte_control"].min_gap(pz["base"], 30.0)), 2),
        "bandeja/camara": round(float(pz["soporte_control"].min_gap(
            pz["dosificador"] ^ caja(-200, -200, Z_R - 20, 200, 400, 400), 30.0)), 2),
    }
    inf["holguras_mm"] = holguras
    if min(holguras.values()) < 0.3:
        fallos.append(f"holgura insuficiente: {holguras}")

    # 5. Dosis por bolsillo, capacidad y lectura del sensor
    cil = prisma_x(circulo(R_ROTOR), -LARGO_ROTOR / 2, LARGO_ROTOR / 2)
    bolsillo = (cil.volume() - (pz["rotor"] ^ cil).volume()) / N_ALABES / 1000.0
    cap_borde = inte.volume() / 1000.0
    cap = comida_hasta(inte, Z_LLENADO).volume() / 1000.0
    z_fondo = Z_PAD + 0.5
    niveles = [z_fondo + (Z_LLENADO - z_fondo) * i / 40 for i in range(41)]
    inf["funcion"] = {
        "bolsillo_cm3": round(bolsillo, 1),
        "dosis_por_bolsillo_g": round(bolsillo * RHO_COMIDA, 1),
        "capacidad_l": round(cap / 1000.0, 2),
        "capacidad_comida_g": round(cap * RHO_COMIDA),
        "capacidad_hasta_el_borde_g": round(cap_borde * RHO_COMIDA),
        "porciones": int(cap / bolsillo),
        "pendiente_rampa_grados": PENDIENTE_RAMPA,
        "altura_boca_perp_mm": round(ALTURA_BOCA * math.cos(math.radians(PENDIENTE_RAMPA)), 1),
        "boca_entrada_mm": [round(2 * (SEMI_ANCHO - PUNTA_HOLGURA - PUNTA_PARED), 1),
                            round(2 * (U_T - PUNTA_HOLGURA - PUNTA_PARED), 1)],
        "sensor_lleno_mm": round(Z_US_CARA - Z_LLENADO, 1),
        "sensor_cuello_mm": round(Z_US_CARA - Z_ASIENTO, 1),
        "sensor_rotor_mm": round(Z_US_CARA - (Z_R + R_ROTOR), 1),
    }
    inf["nivel"] = {
        "z": [round(z, 2) for z in niveles],
        "cm3": [round(comida_hasta(inte, z).volume() / 1000.0, 2) for z in niveles],
    }

    # 6. Inclinacion de las paredes de la tolva
    ix = SEMI_ANCHO - PUNTA_HOLGURA - PUNTA_PARED
    iy = U_T - PUNTA_HOLGURA - PUNTA_PARED
    e = TOLVA_PARED
    ang = {
        "lateral": math.degrees(math.atan2(TOLVA_ALTO_CONO, (TOLVA_X - e) - ix)),
        "frente_atras": math.degrees(math.atan2(TOLVA_ALTO_CONO, (TOLVA_SEMI_Y - e) - iy)),
    }
    inf["tolva_grados"] = {k: round(v, 1) for k, v in ang.items()}
    if min(ang.values()) < 45.0:
        fallos.append("una pared de la tolva queda por debajo de 45 grados")

    # 7. Estabilidad con la tolva vacia y llena, con la electronica colgada detras
    masas = [(estimar_masa(m), centro_masa(m)) for m in pz.values()]
    masas.append((MASA_MOTOR, centro_masa(compradas["motor"])))
    masas.append((MASA_NUCLEO_SHIELD, centro_masa(compradas["nucleo"])))
    masas.append((MASA_DRIVER, centro_masa(compradas["driver"])))
    masas.append((MASA_ULTRASONIDO, centro_masa(compradas["ultrasonido"])))
    # El apoyo es la envolvente convexa de la base. Para cada direccion se toma el borde
    # mas cercano al centro de masas: es por donde vuelca.
    apoyo = np.array(s_base().hull().to_polygons()[0], dtype=float)
    def vuelco(lista):
        total = sum(g for g, _ in lista)
        com = sum(g * c for g, c in lista) / total
        lados = []
        for i in range(len(apoyo)):
            a, b = apoyo[i], apoyo[(i + 1) % len(apoyo)]
            e = b - a
            n = np.array([e[1], -e[0]]) / np.linalg.norm(e)
            if np.dot(n, a - apoyo.mean(axis=0)) < 0:
                n = -n
            lados.append((float(np.dot(a - com[:2], n)), n))
        bordes = {}
        for nombre, v in (("izquierda", (-1, 0)), ("derecha", (1, 0)), ("frente", (0, -1)), ("atras", (0, 1))):
            bordes[nombre] = min(d for d, n in lados if np.dot(n, v) > 0.7)
        return {
            "masa_g": round(total), "cdm_mm": [round(float(x), 1) for x in com],
            "angulo_vuelco_grados": {k: round(math.degrees(math.atan2(d, com[2])), 1) for k, d in bordes.items()},
            "empuje_vuelco_arriba_N": round(min(bordes.values()) / alto * total * 9.81 / 1000.0, 1),
        }
    inf["estabilidad"] = {
        "vacio": vuelco(masas),
        "lleno": vuelco(masas + [(cap * RHO_COMIDA, centro_masa(comida_hasta(inte, Z_LLENADO)))]),
    }
    inf["fallos"] = fallos
    return inf

# ---------------------------------------------------------------------------
# Geometria para el visor
# ---------------------------------------------------------------------------
def exportar_visor(pz, compradas, inte, inf):
    import base64
    def b64(a, tipo):
        return base64.b64encode(np.asarray(a, dtype=tipo).tobytes()).decode("ascii")
    salida = {}
    for grupo, dic in (("impresa", pz), ("comprada", compradas)):
        for nombre, m in dic.items():
            v, t = malla(m.simplify(0.015))
            salida[nombre] = {"grupo": grupo, "v": b64(v, "<f4"), "i": b64(t, "<u4")}
    # Separada 0,6 mm de la pared: si coincidiera con ella, el visor la pintaria a rayas.
    comida = interior_tolva(0.6) ^ caja(-200, -200, Z_PAD + 1.0, 200, 300, Z_LLENADO)
    v, t = malla(comida.simplify(0.05))
    placas = AQUI / "placas" / "visor_placas.json"
    p = inf["parametros"]
    return {
        "piezas": salida,
        "comida": {"v": b64(v, "<f4"), "i": b64(t, "<u4")},
        "informe": inf,
        "placas": json.loads(placas.read_text(encoding="utf-8")) if placas.exists() else None,
        "geo": {
            "Y_R": Y_R, "Z_R": Z_R, "R_ROTOR": R_ROTOR, "Y_LABIO": Y_LABIO, "Z_LABIO": Z_LABIO,
            "Y_B": Y_R + B[0], "Z_B": Z_R + B[1], "Y_PLATO": Y_PLATO,
            "Z_FONDO": Z_PLATO + PLATO_PARED, "R_FONDO": PLATO_R_PIE - 10.0,
            "SEMI_ANCHO": SEMI_ANCHO, "ALTO": p["alto_total"],
            "GIRO_HELICE": GIRO_HELICE, "N_ALABES": N_ALABES,
            "Z_US_CARA": Z_US_CARA, "Z_LLENADO": Z_LLENADO, "US_CAPSULA_D": US_CAPSULA_D,
            "HUELLA": f"{SEMI_COLA + X_DER:.0f} × {Y_COLA + SEMI_BASE:.0f} mm",
            "TOTAL": "{:.0f} × {:.0f} mm".format(*p["medidas_totales_mm"][:2]),
        },
    }

def escribir_visor(pz, compradas, inte, inf, destino=None):
    plantilla = AQUI / "visor_plantilla.html"
    if not plantilla.exists():
        return
    datos = json.dumps(exportar_visor(pz, compradas, inte, inf), ensure_ascii=False, separators=(",", ":"))
    pagina = plantilla.read_text(encoding="utf-8").replace("/*__DATOS__*/null", datos)
    (AQUI / "visor.html").write_text(
        '<!doctype html><html lang="es"><head><meta charset="utf-8">'
        '<meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover">'
        '</head><body>' + pagina + '</body></html>', encoding="utf-8")
    if destino:                          # version sin envoltura, para publicar
        Path(destino).write_text(pagina, encoding="utf-8")
    print(f"Visor: {(AQUI / 'visor.html').stat().st_size / 1e6:.1f} MB")

# ---------------------------------------------------------------------------
# Salida
# ---------------------------------------------------------------------------
def main():
    pz, compradas, inte, theta = piezas()
    inf = comprobar(pz, compradas, inte, theta)

    carpeta = AQUI / "stl"
    carpeta.mkdir(exist_ok=True)
    for viejo in carpeta.glob("*.stl"):
        if viejo.stem not in pz:
            viejo.unlink()
    for nombre, m in pz.items():
        escribir_stl(a_cama(m, nombre), carpeta / f"{nombre}.stl", f"comedero-gatos {nombre}")

    (AQUI / "informe.json").write_text(json.dumps(inf, indent=2, ensure_ascii=False), encoding="utf-8")

    escribir_visor(pz, compradas, inte, inf, sys.argv[1] if len(sys.argv) > 1 else None)

    p = inf["parametros"]
    print(f"Alto total {p['alto_total']:.1f} mm, medidas {p['medidas_totales_mm']}, eje del rotor en y={Y_R:.1f} z={Z_R:.1f}")
    for n, d in inf["piezas"].items():
        print(f"  {n:20s} {str(d['tamano_mm']):24s} {d['volumen_cm3']:6.1f} cm3 {d['masa_g']:5.0f} g  voladizo {d['voladizo_area_mm2']:6.0f} mm2")
    print("Funcion:", inf["funcion"])
    print("Tolva:", inf["tolva_grados"])
    print("Rotor roce mm3:", inf["rotor_roce_mm3"], "| Montaje:", inf["montaje"])
    print("Holguras:", inf["holguras_mm"])
    print("Pared de tornillos (mm3 fuera):", inf["tornillos_pared_fuera_mm3"])
    print("Estabilidad:", json.dumps(inf["estabilidad"], ensure_ascii=False))
    print("Colisiones:", inf["colisiones"])
    if inf["fallos"]:
        print("FALLOS:", inf["fallos"])
        return 1
    print("Sin fallos.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
