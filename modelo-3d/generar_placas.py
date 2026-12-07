#!/usr/bin/env python3
"""
Plan de impresion por secciones del comedero, version rapida.

Coloca las piezas en placas de 220 x 220 mm, comprueba que no se toquen, escribe
un STL y un proyecto 3MF por seccion, y lamina cada seccion con PrusaSlicer para
medir horas y filamento reales con dos perfiles: el de fabrica y el de la seccion.

Uso:        python generar_placas.py [carpeta_temporal_para_gcode] [visor_para_publicar.html]
Requiere:   generar_modelo.py al lado, manifold3d, numpy y PrusaSlicer instalado.

El G-code se usa solo para medir y no se deja en la carpeta: el perfil de partida
es el de una Ender-3 V2 y hay que elegir el de tu impresora antes de imprimir.
"""
import base64
import json
import re
import subprocess
import sys
import tempfile
import zipfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import numpy as np
from manifold3d import Manifold

import generar_modelo as g

AQUI = Path(__file__).resolve().parent
PRUSA = Path(r"C:\Program Files\Prusa3D\PrusaSlicer")
CONSOLA = PRUSA / "prusa-slicer-console.exe"
VENDOR = PRUSA / "resources" / "profiles" / "Creality.ini"
PERFIL_IMPRESORA = "printer:Creality Ender-3 V2 (0.4 mm nozzle)"
PERFIL_IMPRESION = "print:0.20 mm NORMAL (0.4 mm nozzle) @CREALITY"
PERFIL_FILAMENTO = "filament:Generic PLA @CREALITY"

MARGEN_CAMA = 3.0                # distancia minima al borde de la cama
SEPARACION = 5.0                 # distancia minima entre piezas de una misma placa

# ---------------------------------------------------------------------------
# Perfiles. Solo se escribe lo que cambia respecto al perfil de fabrica.
# ---------------------------------------------------------------------------
COMUN = {
    "bed_shape": "0x0,220x0,220x220,0x220",
    "max_print_height": "250",
    "thumbnails": "",
}
# Piezas grandes de forma: capa gruesa, menos paredes y relleno bajo.
RAPIDO = {
    "layer_height": "0.28", "first_layer_height": "0.24",
    "perimeters": "2", "top_solid_layers": "4", "bottom_solid_layers": "3",
    "fill_density": "10%", "fill_pattern": "cubic",
    "extrusion_width": "0.46", "perimeter_extrusion_width": "0.46",
    "external_perimeter_extrusion_width": "0.46", "infill_extrusion_width": "0.5",
    "solid_infill_extrusion_width": "0.5", "top_infill_extrusion_width": "0.42",
    "first_layer_extrusion_width": "0.46",
    "perimeter_speed": "55", "external_perimeter_speed": "35", "small_perimeter_speed": "30",
    "infill_speed": "80", "solid_infill_speed": "60", "top_solid_infill_speed": "35",
    "gap_fill_speed": "35", "bridge_speed": "25", "first_layer_speed": "20",
}
# Mecanismo: misma capa, porque sus piezas son prismas verticales y la precision
# depende del plano XY, pero con mas pared para que aguante el esfuerzo del motor.
RESISTENTE = {**RAPIDO, "perimeters": "3", "top_solid_layers": "4", "bottom_solid_layers": "4", "fill_density": "15%"}
PERFILES = {"resistente": RESISTENTE, "rapido": RAPIDO}
# Solo para informar: las mismas secciones en una maquina rapida tipo CoreXY.
MAQUINA_RAPIDA = {
    "machine_max_acceleration_x": "5000,5000", "machine_max_acceleration_y": "5000,5000",
    "machine_max_acceleration_extruding": "5000,5000", "default_acceleration": "5000",
    "perimeter_speed": "120", "external_perimeter_speed": "80", "small_perimeter_speed": "60",
    "infill_speed": "200", "solid_infill_speed": "150", "top_solid_infill_speed": "80",
    "gap_fill_speed": "60", "bridge_speed": "40", "first_layer_speed": "40", "travel_speed": "300",
    "filament_max_volumetric_speed": "15", "slowdown_below_layer_time": "5", "min_print_speed": "20",
}

# ---------------------------------------------------------------------------
# Secciones, en el orden en que conviene imprimirlas.
# Cada pieza: (nombre, centro x, centro y, giro en grados sobre la cama)
# ---------------------------------------------------------------------------
SECCIONES = [
    {
        "id": "01-mecanismo", "nombre": "Mecanismo", "perfil": "resistente",
        "por_que": "Es lo que más riesgo tiene y lo primero que hay que probar.",
        "despues": "Móntalo con el motor y prueba con comida real. Si se atasca, corrige antes de seguir.",
        "piezas": [("dosificador", 43.75, 110.0, 0), ("tapa_dosificador", 116.25, 110.0, 0),
                   ("rotor", 182.5, 110.0, 0)],
    },
    {
        "id": "02-plato-y-electronica", "nombre": "Plato y electrónica", "perfil": "rapido",
        "ajustes": {"skirts": "0"},
        "por_que": "Tres piezas en una sola tanda, para no arrancar la máquina tres veces.",
        "despues": "Atornilla la bandeja a las costillas del dosificador y comprueba que la Nucleo asienta en los postes y que el HC-SR04 entra en su soporte.",
        "piezas": [("plato", 57.0, 57.0, 0), ("soporte_control", 161.0, 78.0, 0),
                   ("soporte_ultrasonido", 57.0, 150.0, 0)],
    },
    {
        "id": "03-base", "nombre": "Base", "perfil": "rapido",
        "por_que": "Es un marco fino: solo lleva plástico bajo el plato, bajo los pies del dosificador y alrededor de los tornillos.",
        "despues": "Atornilla el dosificador desde abajo y comprueba que el plato entra en su anillo.",
        "piezas": [("base", 110.0, 110.0, 0)],
    },
    {
        "id": "04-tolva", "nombre": "Tolva y tapa", "perfil": "rapido",
        "ajustes": {"brim_width": "4", "brim_type": "outer_only"},
        "por_que": "Pared fina y apoyo estrecho: lleva un borde de adherencia para que no se despegue.",
        "despues": "Comprueba que encaja en el dosificador, que la comida baja sola y que el sensor lee la distancia al fondo.",
        "piezas": [("tolva", 110.0, 57.0, 0), ("tapa_tolva", 110.0, 158.0, 0)],
    },
]

# ---------------------------------------------------------------------------
# Perfil de fabrica aplanado desde el archivo del programa
# ---------------------------------------------------------------------------
QUITAR = {"inherits", "compatible_printers", "compatible_printers_condition", "printer_model",
          "printer_variant", "default_print_profile", "default_filament_profile", "renamed_from",
          "compatible_prints", "compatible_prints_condition", "printer_vendor", "print_settings_id",
          "filament_settings_id", "printer_settings_id"}

def perfil_fabrica():
    secciones, actual = {}, None
    for linea in VENDOR.read_text(encoding="utf-8").splitlines():
        m = re.match(r"^\[(.+)\]$", linea)
        if m:
            actual = secciones.setdefault(m.group(1), {})
        elif actual is not None and "=" in linea and not linea.startswith("#"):
            clave, valor = linea.split("=", 1)
            actual[clave.strip()] = valor.strip()

    def aplanar(nombre):
        datos = secciones[nombre]
        salida = {}
        tipo = nombre.split(":")[0]
        for padre in [p.strip() for p in datos.get("inherits", "").split(";") if p.strip()]:
            salida.update(aplanar(f"{tipo}:{padre}"))
        salida.update(datos)
        return salida

    plano = {}
    for nombre in (PERFIL_IMPRESION, PERFIL_FILAMENTO, PERFIL_IMPRESORA):
        plano.update(aplanar(nombre))
    return {k: v for k, v in plano.items() if k not in QUITAR}

def escribir_ini(ruta, valores):
    ruta.write_text("".join(f"{k} = {v}\n" for k, v in sorted(valores.items())), encoding="utf-8")

# ---------------------------------------------------------------------------
# Colocacion
# ---------------------------------------------------------------------------
def colocar(m, cx, cy, giro):
    girada = m.rotate((0, 0, float(giro)))
    x0, y0, _, x1, y1, _ = girada.bounding_box()
    return girada.translate((cx - (x0 + x1) / 2, cy - (y0 + y1) / 2, 0))

def armar_placa(seccion, en_cama):
    colocadas = {n: colocar(en_cama[n], cx, cy, giro) for n, cx, cy, giro in seccion["piezas"]}
    fallos = []
    nombres = list(colocadas)
    for n, m in colocadas.items():
        x0, y0, _, x1, y1, z1 = m.bounding_box()
        if min(x0, y0) < MARGEN_CAMA - 1e-6 or max(x1, y1) > g.CAMA[0] - MARGEN_CAMA + 1e-6:
            fallos.append(f"{seccion['id']}/{n}: se sale de la zona util ({x0:.1f}, {y0:.1f}, {x1:.1f}, {y1:.1f})")
        if z1 > g.CAMA[2]:
            fallos.append(f"{seccion['id']}/{n}: demasiado alta ({z1:.1f})")
    separacion = None
    for i, a in enumerate(nombres):
        for b in nombres[i + 1:]:
            d = float(colocadas[a].min_gap(colocadas[b], 40.0))
            separacion = d if separacion is None else min(separacion, d)
            if d < SEPARACION - 1e-6:
                fallos.append(f"{seccion['id']}: {a} y {b} a {d:.1f} mm")
    return colocadas, separacion, fallos

# ---------------------------------------------------------------------------
# Laminado
# ---------------------------------------------------------------------------
def a_horas(texto):
    total = 0.0
    for valor, unidad in re.findall(r"(\d+)\s*([dhms])", texto):
        total += int(valor) * {"d": 24.0, "h": 1.0, "m": 1 / 60, "s": 1 / 3600}[unidad]
    return total

def laminar(ini, stl, gcode):
    orden = [str(CONSOLA), "--load", str(ini), "--dont-arrange", "--export-gcode",
             "--output", str(gcode), str(stl)]
    r = subprocess.run(orden, capture_output=True, text=True, encoding="utf-8", errors="replace")
    if r.returncode != 0 or not gcode.exists():
        raise RuntimeError(f"Fallo al laminar {stl.name}: {r.stdout[-400:]} {r.stderr[-400:]}")
    cola = gcode.read_bytes()[-60000:].decode("utf-8", "replace")
    cabeza = gcode.read_bytes()[:60000].decode("utf-8", "replace")
    tiempo = re.search(r"estimated printing time \(normal mode\)\s*=\s*(.+)", cola + cabeza)
    gramos = re.search(r"filament used \[g\]\s*=\s*([\d.]+)", cola + cabeza)
    resultado = {"horas": round(a_horas(tiempo.group(1)), 2), "gramos": round(float(gramos.group(1)), 1)}
    aviso = re.search(r"stability issues:\s*\S+\.stl\s*(.+?)\s*Consider", r.stdout + r.stderr, re.S)
    if aviso:
        resultado["aviso"] = " ".join(aviso.group(1).split())
    gcode.unlink()
    return resultado

def exportar_3mf(ini, stl, destino):
    orden = [str(CONSOLA), "--load", str(ini), "--dont-arrange", "--export-3mf",
             "--output", str(destino), str(stl)]
    r = subprocess.run(orden, capture_output=True, text=True, encoding="utf-8", errors="replace")
    if r.returncode != 0 or not destino.exists():
        raise RuntimeError(f"Fallo al crear {destino.name}: {r.stdout[-400:]} {r.stderr[-400:]}")
    # El programa no guarda el perfil al exportar desde la linea de comandos: se inserta aqui.
    valores = dict(l.split(" = ", 1) for l in ini.read_text(encoding="utf-8").splitlines() if " = " in l)
    texto = "; generated by PrusaSlicer 2.9.7\n\n" + "".join(f"; {k} = {v}\n" for k, v in sorted(valores.items()))
    with zipfile.ZipFile(destino, "a", zipfile.ZIP_DEFLATED) as z:
        z.writestr("Metadata/Slic3r_PE.config", texto)

def comprobar_3mf(destino, gcode):
    """Lamina el proyecto sin pasarle ningun perfil: debe conservar el suyo."""
    orden = [str(CONSOLA), "--dont-arrange", "--export-gcode", "--output", str(gcode), str(destino)]
    subprocess.run(orden, capture_output=True, text=True, encoding="utf-8", errors="replace")
    texto = gcode.read_bytes().decode("utf-8", "replace")
    gcode.unlink()
    return a_horas(re.search(r"estimated printing time \(normal mode\)\s*=\s*(.+)", texto).group(1))

# ---------------------------------------------------------------------------
def main():
    temporal = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(tempfile.mkdtemp(prefix="placas-"))
    temporal.mkdir(parents=True, exist_ok=True)
    (AQUI / "placas").mkdir(exist_ok=True)
    (AQUI / "perfiles").mkdir(exist_ok=True)

    pz, compradas, inte, _ = g.piezas()
    en_cama = {n: g.a_cama(m, n) for n, m in pz.items()}

    # Toda pieza debe aparecer exactamente una vez
    usadas = [p[0] for s in SECCIONES for p in s["piezas"]]
    if sorted(usadas) != sorted(pz):
        raise SystemExit(f"Las secciones no cubren las piezas: {sorted(set(pz) ^ set(usadas))}")

    fabrica = dict(perfil_fabrica())
    fabrica.update(COMUN)
    ini_fabrica = AQUI / "perfiles" / "fabrica.ini"
    escribir_ini(ini_fabrica, fabrica)

    fallos = []
    tareas = []
    for s in SECCIONES:
        colocadas, separacion, f = armar_placa(s, en_cama)
        fallos += f
        s["separacion"] = separacion
        s["_colocadas"] = colocadas
        stl = AQUI / "placas" / f"{s['id']}.stl"
        g.escribir_stl(Manifold.compose(list(colocadas.values())), stl, f"comedero {s['id']}")
        valores = dict(fabrica)
        valores.update(PERFILES[s["perfil"]])
        valores.update(s.get("ajustes", {}))
        ini = AQUI / "perfiles" / f"{s['id']}.ini"
        escribir_ini(ini, valores)
        s["_ini"], s["_stl"] = ini, stl
        tareas.append((s, ini_fabrica, stl, temporal / f"{s['id']}-fabrica.gcode", "fabrica"))
        tareas.append((s, ini, stl, temporal / f"{s['id']}-seccion.gcode", "seccion"))
        rapida = dict(valores)
        rapida.update(MAQUINA_RAPIDA)
        ini_r = temporal / f"{s['id']}-rapida.ini"
        escribir_ini(ini_r, rapida)
        tareas.append((s, ini_r, stl, temporal / f"{s['id']}-rapida.gcode", "rapida"))
        s["_valores"] = valores
    if fallos:
        print("FALLOS DE COLOCACION:", *fallos, sep="\n  ")
        return 1

    with ThreadPoolExecutor(max_workers=4) as hilos:
        resultados = list(hilos.map(lambda t: (t[0], t[4], laminar(t[1], t[2], t[3])), tareas))
    for s, clase, r in resultados:
        s[clase] = r
    for s in SECCIONES:
        destino = AQUI / "placas" / f"{s['id']}.3mf"
        exportar_3mf(s["_ini"], s["_stl"], destino)
        horas_3mf = comprobar_3mf(destino, temporal / f"{s['id']}-3mf.gcode")
        if abs(horas_3mf - s["seccion"]["horas"]) > 0.05:
            print(f"FALLO: {destino.name} no conserva su perfil ({horas_3mf:.2f} h, debia dar {s['seccion']['horas']:.2f} h)")
            return 1

    def b64(a, tipo):
        return base64.b64encode(np.asarray(a, dtype=tipo).tobytes()).decode("ascii")

    plan = []
    print(f"{'seccion':22s} {'perfil':10s} {'fabrica':>16s} {'seccion':>16s} {'rapida':>8s}  aviso")
    for s in SECCIONES:
        a, b, c = s["fabrica"], s["seccion"], s["rapida"]
        print(f"{s['id']:22s} {s['perfil']:10s} {a['horas']:7.1f} h {a['gramos']:5.0f} g {b['horas']:7.1f} h {b['gramos']:5.0f} g {c['horas']:6.1f} h  {b.get('aviso', '')}")
        v = s["_valores"]
        plan.append({k: s[k] for k in ("id", "nombre", "perfil", "por_que", "despues", "fabrica", "seccion", "rapida", "separacion")} | {
            "piezas": [q[0] for q in s["piezas"]],
            "capa": v["layer_height"], "perimetros": v["perimeters"], "relleno": v["fill_density"],
        })
    tot = {c: {k: round(sum(s[c][k] for s in SECCIONES), 1) for k in ("horas", "gramos")} for c in ("fabrica", "seccion", "rapida")}
    print("TOTAL", tot)
    resumen = {"secciones": plan, "total": tot}
    (AQUI / "placas" / "plan.json").write_text(json.dumps(resumen, indent=2, ensure_ascii=False), encoding="utf-8")

    # Geometria simplificada para la vista de impresion del visor
    visor = json.loads(json.dumps(resumen))
    for dato, s in zip(visor["secciones"], SECCIONES):
        dato["mallas"] = {}
        for nombre, m in s["_colocadas"].items():
            v, t = g.malla(m.simplify(0.03))
            dato["mallas"][nombre] = {"v": b64(v, "<f4"), "i": b64(t, "<u4")}
    (AQUI / "placas" / "visor_placas.json").write_text(json.dumps(visor, ensure_ascii=False, separators=(",", ":")), encoding="utf-8")
    inf = json.loads((AQUI / "informe.json").read_text(encoding="utf-8"))
    g.escribir_visor(pz, compradas, inte, inf, sys.argv[2] if len(sys.argv) > 2 else None)
    return 0


if __name__ == "__main__":
    sys.exit(main())
