"""Genera los anexos del documento de diseno a partir del codigo.

Lee los comentarios Doxygen de las cabeceras de src/ y escribe:
  api.tex      referencia de todas las funciones y tipos publicos (anexo A)
  config.tex   tabla de parametros de app_config.h (seccion de configuracion)

Asi la referencia del PDF no se desincroniza del codigo: se regenera con
    python generar_anexos.py
antes de compilar diseno-firmware.tex. Sin dependencias fuera de la
biblioteca estandar.
"""
import re
from pathlib import Path

AQUI = Path(__file__).resolve().parent
SRC = AQUI.parent.parent / "src"

# Orden de los modulos en el anexo: de abajo arriba, como las capas.
MODULOS = [
    ("BSP", "bsp/bsp.h"),
    ("DRV", "drv/drv_stepper.h"), ("DRV", "drv/drv_ultrasonic.h"), ("DRV", "drv/drv_oled.h"),
    ("DRV", "drv/drv_rtc.h"), ("DRV", "drv/drv_store.h"), ("DRV", "drv/drv_buttons.h"),
    ("DRV", "drv/drv_buzzer.h"), ("DRV", "drv/drv_display7.h"), ("DRV", "drv/drv_log.h"),
    ("APP", "app/app_feeder.h"), ("APP", "app/app_schedule.h"), ("APP", "app/app_level.h"),
    ("APP", "app/app_settings.h"), ("APP", "app/app_clock.h"), ("APP", "app/app_status.h"),
    ("APP", "app/app_ui.h"),
]
TITULO_CAPA = {"BSP": "Capa BSP", "DRV": "Capa DRV", "APP": "Capa APP"}
ETIQUETA = {"pre": "Requisito", "post": "Despu\\'es", "note": "Nota", "warning": "Atenci\\'on", "see": "Ver"}

LATEX_ESCAPE = {"\\": r"\textbackslash{}", "&": r"\&", "%": r"\%", "$": r"\$", "#": r"\#",
                "_": r"\_", "{": r"\{", "}": r"\}", "~": r"\textasciitilde{}", "^": r"\textasciicircum{}",
                "<": r"\textless{}", ">": r"\textgreater{}", "|": r"\textbar{}"}


def esc(texto):
    """Escapa texto plano para LaTeX."""
    return "".join(LATEX_ESCAPE.get(c, c) for c in texto)


def enriquecer(texto):
    """Escapa y convierte @p nombre y `codigo` en monoespaciado; '->' en flecha."""
    partes = re.split(r"(`[^`]+`|@p\s+[\w\[\]]+)", texto)
    salida = []
    for p in partes:
        if p.startswith("`") and p.endswith("`"):
            salida.append(r"\texttt{" + esc(p[1:-1]) + "}")
        elif p.startswith("@p"):
            salida.append(r"\texttt{" + esc(p[2:].strip()) + "}")
        else:
            trozos = [esc(t) for t in p.split("->")]
            salida.append(r" $\rightarrow$ ".join(trozos).replace("  ", " "))
    return "".join(salida)


def limpiar_bloque(bloque):
    """Quita los asteriscos iniciales de un comentario /** ... */."""
    lineas = []
    for l in bloque.split("\n"):
        l = re.sub(r"^\s*\*\s?", "", l.strip())
        lineas.append(l.rstrip())
    return "\n".join(lineas).strip()


def partir_etiquetas(texto):
    """Devuelve (descripcion, [(etiqueta, argumento, texto)])."""
    texto = re.sub(r"@\{|@\}", "", texto)
    trozos = re.split(r"(?m)(@(?:brief|details|param|return|retval|pre|post|note|warning|see)\b(?:\[[a-z,]+\])?)", texto)
    desc = trozos[0].strip()
    etiquetas = []
    for i in range(1, len(trozos), 2):
        etiqueta = trozos[i][1:]
        cuerpo = " ".join(trozos[i + 1].split())
        etiquetas.append((etiqueta, cuerpo))
    return desc, etiquetas


def leer_modulo(ruta):
    texto = ruta.read_text(encoding="utf-8")
    elementos = []
    titulo, resumen = ruta.name, ""
    for m in re.finditer(r"/\*\*(.*?)\*/", texto, re.S):
        if m.group(1).startswith("<"):
            continue                                   # documentacion de un miembro (/**< ... */)
        bloque = limpiar_bloque(m.group(1))
        resto = texto[m.end():]
        if "@file" in bloque:
            g = re.search(r"@defgroup\s+\w+\s+(.+)", bloque)
            titulo = g.group(1).strip() if g else ruta.name
            b = re.search(r"@brief\s+(.+?)(?:\n\s*\n|\n@|$)", bloque, re.S)
            resumen = " ".join(b.group(1).split()) if b else ""
            continue
        siguiente = resto.lstrip()
        if siguiente.startswith("typedef"):
            fin = re.search(r"}\s*(\w+)\s*;", siguiente)
            if fin:
                _, etqs = partir_etiquetas(bloque)
                brief = next((c for e, c in etqs if e == "brief"), bloque)
                elementos.append(("tipo", fin.group(1), " ".join(brief.split()), []))
            continue
        if siguiente.startswith("#") or not siguiente:
            continue
        decl = siguiente.split(";", 1)[0]
        if "(" not in decl or "{" in decl:
            continue
        firma = " ".join(decl.split()) + ";"
        firma = re.sub(r"\s*__attribute__\(\(.*\)\)", "", firma)
        desc, etqs = partir_etiquetas(bloque)
        elementos.append(("funcion", firma, desc, etqs))
    return titulo, resumen, elementos


def funcion_tex(firma, desc, etqs):
    out = [r"\apifirma{" + esc(firma) + "}"]
    brief = " ".join(c for e, c in etqs if e == "brief")
    detalles = " ".join(c for e, c in etqs if e == "details")
    texto = " ".join(x for x in (brief, " ".join(desc.split()), detalles) if x)
    out.append(r"\apitexto{" + enriquecer(texto) + "}")
    for e, c in etqs:
        if e.startswith("param"):
            direccion = re.search(r"\[(.+)\]", e)
            nombre, _, resto = c.partition(" ")
            d = {"in": "entrada", "out": "salida", "in,out": "entrada y salida"}.get(direccion.group(1), "") if direccion else ""
            out.append(r"\apiparam{" + esc(nombre) + "}{" + d + "}{" + enriquecer(resto) + "}")
        elif e == "return":
            out.append(r"\apiitem{Devuelve}{" + enriquecer(c) + "}")
        elif e == "retval":
            valor, _, resto = c.partition(" ")
            out.append(r"\apiitem{\texttt{" + esc(valor) + "}}{" + enriquecer(resto) + "}")
        elif e in ETIQUETA:
            out.append(r"\apiitem{" + ETIQUETA[e] + "}{" + enriquecer(c) + "}")
    return "\n".join(out)


def generar_api():
    lineas = ["% Generado por generar_anexos.py a partir de las cabeceras de src/. No editar a mano.", ""]
    capa_actual = None
    total = 0
    for capa, rel in MODULOS:
        titulo, resumen, elementos = leer_modulo(SRC / rel)
        if capa != capa_actual:
            lineas.append(r"\apicapa{" + TITULO_CAPA[capa] + "}")
            capa_actual = capa
        lineas.append(r"\apimodulo{" + esc(titulo) + "}{" + esc(rel) + "}{" + enriquecer(resumen) + "}")
        tipos = [e for e in elementos if e[0] == "tipo"]
        if tipos:
            lineas.append(r"\apitipos{" + "; ".join(r"\texttt{" + esc(n) + "}: " + enriquecer(b.rstrip(".")) for _, n, b, _ in tipos) + ".}")
        for tipo, firma, desc, etqs in elementos:
            if tipo == "funcion":
                lineas.append(funcion_tex(firma, desc, etqs))
                total += 1
        lineas.append("")
    (AQUI / "api.tex").write_text("\n".join(lineas) + "\n", encoding="utf-8")
    return total


def generar_config():
    texto = (SRC / "app" / "app_config.h").read_text(encoding="utf-8")
    filas = ["% Generado por generar_anexos.py a partir de app_config.h. No editar a mano.",
             r"\begin{longtable}{@{}L{5.4cm}L{3.9cm}L{6.7cm}@{}}",
             r"\cabtabla \thd{Par\'ametro} & \thd{Valor} & \thd{Significado} \\",
             r"\endhead"]
    n = 0
    for linea in texto.split("\n"):
        g = re.match(r"/\*\* @name (.+?)(?:\s*\*/)?$", linea.strip())
        if g:
            filas.append(r"\multicolumn{3}{@{}l}{\rule{0pt}{11pt}\bfseries\color{cvnavy}" + esc(g.group(1).strip()) + r"}\\")
            continue
        m = re.match(r"#define\s+(CFG_\w+)\s+(.+?)\s*/\*\*<\s*(.*?)\s*\*/", linea)
        if m:
            filas.append(r"\texttt{" + esc(m.group(1)) + "} & \\texttt{" + esc(m.group(2)) + "} & " + enriquecer(m.group(3)) + r" \\")
            n += 1
    filas.append(r"\end{longtable}")
    (AQUI / "config.tex").write_text("\n".join(filas) + "\n", encoding="utf-8")
    return n


def generar_dependencias():
    """Matriz de dependencias de la capa APP, leida de los #include de cada .c y .h."""
    filas_app = ["clock", "feeder", "level", "schedule", "settings", "status", "ui"]
    columnas = [("APP", "clock"), ("APP", "feeder"), ("APP", "level"), ("APP", "schedule"),
                ("APP", "settings"), ("APP", "status"), ("APP", "config"),
                ("DRV", "stepper"), ("DRV", "ultrasonic"), ("DRV", "oled"), ("DRV", "rtc"),
                ("DRV", "store"), ("DRV", "buttons"), ("DRV", "buzzer"), ("DRV", "display7"),
                ("DRV", "log"), ("BSP", "bsp")]
    nombre_inc = {("APP", m): f"app_{m}.h" for m in filas_app + ["config"]}
    nombre_inc.update({("DRV", m): f"drv_{m}.h" for _, m in columnas if _ == "DRV"})
    nombre_inc[("BSP", "bsp")] = "bsp.h"
    especificacion = "@{}l" + "c" * len(columnas) + "@{}"
    out = ["% Generado por generar_anexos.py a partir de los #include. No editar a mano.",
           r"\begin{tabular}{" + especificacion + "}",
           r" & \multicolumn{7}{c}{\bfseries\color{cvnavy}APP} & \multicolumn{9}{c}{\bfseries\color{cvnavy}DRV} & \multicolumn{1}{c}{\bfseries\color{cvnavy}BSP}\\",
           r"\cmidrule(lr){2-8}\cmidrule(lr){9-17}\cmidrule(l){18-18}",
           " & ".join([""] + [r"\rotatebox{90}{\mono{" + esc(m) + "}}" for _, m in columnas]) + r" \\ \midrule"]
    usos = 0
    for m in filas_app:
        texto = ""
        for ext in (".c", ".h"):
            ruta = SRC / "app" / f"app_{m}{ext}"
            if ruta.exists():
                texto += ruta.read_text(encoding="utf-8")
        incluidos = set(re.findall(r'#include\s+"([\w.]+)"', texto))
        celdas = []
        for col in columnas:
            if col == ("APP", m):
                celdas.append(r"\cellcolor{stripbg}")
            elif nombre_inc[col] in incluidos:
                celdas.append(r"$\bullet$")
                usos += 1
            else:
                celdas.append("")
        out.append(r"\mono{app\_" + esc(m) + "} & " + " & ".join(celdas) + r" \\")
    out += [r"\bottomrule", r"\end{tabular}"]
    (AQUI / "deps.tex").write_text("\n".join(out) + "\n", encoding="utf-8")
    return usos


# ---------------------------------------------------------------------------
# Recorrido por el codigo: fragmentos reales con su ruta y sus lineas
# ---------------------------------------------------------------------------
RAIZ = SRC.parent

# Cada fragmento: archivo, como encontrarlo, por que importa, palabras a resaltar y
# notas "que mirar" (patron de la linea -> explicacion). Los numeros de linea se
# calculan aqui, asi que el PDF sigue al codigo aunque este cambie.
FRAGMENTOS = [
    dict(titulo="El superloop: todas las tareas, una vuelta tras otra", archivo="src/main.c",
         desde=r"El watchdog arranca al final", hasta=r"^}",
         porque="Es el coraz\\'on del sistema. No hay sistema operativo: cada vuelta toma un \\'unico instante y llama a la \\texttt{Update} de cada m\\'odulo, que avanza su m\\'aquina de estados sin esperar.",
         resaltar=["BSP_Watchdog_Start", "BSP_GetTick", "BSP_Instr_High", "BSP_Watchdog_Kick", "PRUEBA_WATCHDOG"],
         notas=[(r"BSP_Watchdog_Start", "el watchdog arranca despu\\'es de inicializar: la inicializaci\\'on no cuenta como vuelta."),
                (r"uint32_t now = BSP_GetTick", "un solo \\texttt{now} para toda la vuelta: todas las tareas ven el mismo instante."),
                (r"BSP_Instr_High", "el pin D12 sube durante la vuelta: con el analizador se mide cu\\'anto dura."),
                (r"DRV_RTC_Update\(now\)", "primero los drivers avanzan sus m\\'aquinas de estado; despu\\'es, la aplicaci\\'on."),
                (r"PRUEBA_WATCHDOG\)", "inyecci\\'on de fallo: solo existe en el entorno \\texttt{prueba\\_watchdog}."),
                (r"BSP_Watchdog_Kick", "si la vuelta termin\\'o, el superloop est\\'a vivo: se refresca el watchdog.")]),
    dict(titulo="Reloj a 80 MHz con el PLL", archivo="src/bsp/bsp.c", funcion=r"^static void BSP_Clock_Init\(void\)",
         porque="Todos los tiempos del sistema salen de aqu\\'i. El micro arranca a 4 MHz y esta funci\\'on lo lleva a 80 MHz sin cristal externo.",
         resaltar=["PWR_REGULATOR_VOLTAGE_SCALE1", "RCC_PLLQ_DIV2", "FLASH_LATENCY_4"],
         notas=[(r"PWR_REGULATOR_VOLTAGE_SCALE1", "rango de tensi\\'on 1: sin \\'el, el n\\'ucleo no pasa de 26 MHz."),
                (r"PLLN", "4 MHz $\\times$ 40 = 160 MHz en el VCO."),
                (r"RCC_PLLQ_DIV2", "Q no se usa, pero con 0 la HAL pisa R y el reloj queda en 20 MHz."),
                (r"RCC_PLLR_DIV2", "160 / 2 = 80 MHz para todo el sistema."),
                (r"FLASH_LATENCY_4", "a 80 MHz la flash necesita 4 ciclos de espera.")]),
    dict(titulo="Causa del reinicio y watchdog", archivo="src/bsp/bsp.c",
         funcion=r"^void BSP_Init\(void\)", hasta_funcion=r"^void BSP_Watchdog_Kick\(void\)",
         porque="Robustez: si el programa se cuelga, el IWDG reinicia el micro en 1 s, y el siguiente arranque sabe por qu\\'e se reinici\\'o.",
         resaltar=["RCC_CSR_IWDGRSTF", "RCC_CSR_BORRSTF", "__HAL_DBGMCU_FREEZE_IWDG", "IWDG_PRESCALER_32"],
         notas=[(r"s_reset_flags = RCC->CSR", "copia las banderas de reset antes de borrarlas."),
                (r"RCC_CSR_IWDGRSTF", "el watchdog tiene la m\\'axima prioridad al decidir la causa."),
                (r"RCC_CSR_BORRSTF", "encendido antes que pin: un arranque en fr\\'io tambi\\'en marca PINRSTF."),
                (r"__HAL_DBGMCU_FREEZE_IWDG", "congelado mientras el depurador detiene el n\\'ucleo."),
                (r"IWDG_PRESCALER_32", "32 kHz / 32 = 1 kHz: una cuenta por milisegundo."),
                (r"s_iwdg_running = true", "se refresca aunque la espera de la HAL venza: el IWDG ya est\\'a contando.")]),
    dict(titulo="TIM2 configurado para generar los pasos", archivo="src/drv/drv_stepper.c",
         desde=r"BSP_STEP_TIM_CLK_ENABLE\(\);", hasta=r"HAL_NVIC_EnableIRQ\(BSP_STEP_TIM_IRQn\)",
         porque="El hardware genera los pulsos de STEP: la CPU no hace nada por cada pulso salvo una interrupci\\'on corta.",
         resaltar=["TIM_OCMODE_PWM2", "TIM_AUTORELOAD_PRELOAD_ENABLE", "TIM_CR1_URS"],
         notas=[(r"Init\.Prescaler", "PSC = 80 MHz / 1 MHz $-$ 1 = 79: una cuenta por microsegundo, calculado con la frecuencia real."),
                (r"TIM_AUTORELOAD_PRELOAD_ENABLE", "precarga de ARR: el periodo nuevo entra en el paso siguiente sin cortar el actual."),
                (r"TIM_OCMODE_PWM2", "PWM modo 2: la salida sube al final del periodo; el pulso acaba en el desborde."),
                (r"TIM_CR1_URS", "solo el desborde genera interrupci\\'on, no la recarga manual."),
                (r"BSP_IRQ_PRIO_STEPPER", "prioridad 1, la m\\'as alta: un paso tarde se oye.")]),
    dict(titulo="La interrupci\\'on de cada paso y la rampa", archivo="src/drv/drv_stepper.c",
         funcion=r"^static void DRV_Stepper_LoadPeriod\(uint32_t sps\)", hasta_funcion=r"^void TIM2_IRQHandler\(void\)",
         porque="Diez l\\'ineas que mueven el motor: cuentan el paso, deciden si es el \\'ultimo y cargan el periodo del siguiente.",
         resaltar=["STEP_PULSE_US", "TIM_SR_UIF", "DRV_Stepper_RateFor"],
         notas=[(r"arr \+ 1u - STEP_PULSE_US", "CCR3 = ARR + 1 $-$ 4: STEP en alto los \\'ultimos 4 \\textmu s del periodo."),
                (r"SR = ~TIM_SR_UIF", "se borra escribiendo 0 solo en UIF (registro rc\\_w0)."),
                (r"s_done >= s_total", "\\'ultimo paso: se para el timer con STEP ya en bajo."),
                (r"DRV_Stepper_RateFor\(s_done", "si no, se carga el periodo del paso siguiente seg\\'un la rampa.")]),
    dict(titulo="La rampa trapezoidal", archivo="src/drv/drv_stepper_ramp.c", funcion=r"^uint32_t DRV_Stepper_RateFor\(",
         porque="Funci\\'on pura, sin hardware: por eso se prueba en el PC (T02).",
         resaltar=["accel_sps", "max_sps"],
         notas=[(r"k    = \(done < left\)", "distancia al extremo m\\'as cercano: la rampa sube y baja igual."),
                (r"sps > max_sps", "techo en la velocidad de crucero.")]),
    dict(titulo="Captura del eco del HC-SR04", archivo="src/drv/drv_ultrasonic.c", funcion=r"^void TIM3_IRQHandler\(void\)",
         porque="TIM3 dispara el sensor y mide el eco por hardware; la interrupci\\'on solo guarda los dos instantes y publica la medida.",
         resaltar=["TIM_SR_CC1IF", "TIM_SR_UIF", "s_seq"],
         notas=[(r"TIM_SR_CC1IF\) != 0u", "un flanco de ECHO qued\\'o capturado en CCR1."),
                (r"BSP_ECHO_PORT->IDR", "si el pin ya est\\'a alto, fue la subida; si no, la bajada."),
                (r"TIM_SR_UIF\) != 0u", "fin del periodo de 60 ms: se publica la muestra."),
                (r"s_fall > s_rise", "solo un eco completo es una medida."),
                (r"s_seq\+\+", "contador de secuencia: el superloop sabe si hay una muestra nueva.")]),
    dict(titulo="Lectura segura de lo que dej\\'o la interrupci\\'on", archivo="src/drv/drv_ultrasonic.c",
         funcion=r"^DRV_Ultra_Status_t DRV_Ultra_GetSample\(",
         porque="Tres variables que escribe la ISR se leen juntas: una secci\\'on cr\\'itica corta evita mezclar dos medidas.",
         resaltar=["__get_PRIMASK", "__disable_irq", "__set_PRIMASK"],
         notas=[(r"__get_PRIMASK", "guarda el estado de las interrupciones."),
                (r"__disable_irq", "secci\\'on cr\\'itica de tres lecturas."),
                (r"__set_PRIMASK\(primask\)", "restaura el estado anterior en vez de habilitar a ciegas."),
                (r"seq == s_seq_read", "si no hay periodo nuevo, no hay muestra.")]),
    dict(titulo="La m\\'aquina de estados del dosificador", archivo="src/app/app_feeder.c", funcion=r"^void APP_Feeder_Update\(uint32_t now\)",
         porque="Toda la l\\'ogica de servir comida: cada estado mira el tiempo y vuelve; nunca espera al motor.",
         resaltar=["CFG_FEED_CALL_MS", "CFG_ROTOR_FORWARD_SIGN", "DRV_Stepper_IsBusy", "CFG_MOVE_TIMEOUT_MS"],
         notas=[(r"case FEED_IDLE", "espera pedidos en la cola de porciones."),
                (r"CFG_FEED_CALL_MS", "comparaci\\'on sin signo: sigue funcionando cuando el tick desborda."),
                (r"CFG_ROTOR_FORWARD_SIGN \*", "un bolsillo, con el signo de giro de la configuraci\\'on."),
                (r"!DRV_Stepper_IsBusy\(\)", "pregunta si el motor termin\\'o; no se queda esperando."),
                (r"CFG_MOVE_TIMEOUT_MS", "5 s sin terminar: fallo contado y tanda cancelada."),
                (r"DRV_Stepper_Enable\(false\)", "al terminar, bobinas sin corriente: no se calienta ni zumba.")]),
    dict(titulo="533 + 533 + 534: una vuelta exacta", archivo="src/app/app_feeder.c", funcion=r"^uint32_t APP_Feeder_StepsForPocket\(",
         porque="3200 micropasos entre 6 bolsillos no es entero; la aritm\\'etica entera reparte el resto sin acumular error.",
         resaltar=["CFG_STEPS_PER_REV", "CFG_ROTOR_POCKETS"],
         notas=[(r"\(\(p \+ 1u\) \* CFG_STEPS_PER_REV\)", "$\\lfloor (p+1) \\cdot 3200/6 \\rfloor - \\lfloor p \\cdot 3200/6 \\rfloor$: 533, 533, 534...; seis bolsillos suman 3200.")]),
    dict(titulo="Cada comida, una sola vez en su minuto", archivo="src/app/app_schedule.c", funcion=r"^uint8_t APP_Schedule_Due\(",
         porque="Funci\\'on pura que decide qu\\'e comidas tocan. Se prueba en el PC (T03, T04, T14).",
         resaltar=["stamp", "fired"],
         notas=[(r"uint32_t stamp = ", "sello \\'unico del d\\'ia y el minuto actuales."),
                (r"mem->fired\[i\] != stamp", "si ya se sirvi\\'o con este sello, no se repite."),
                (r"mask  \|=", "m\\'ascara de las comidas disparadas, para el registro."),
                (r"total > 255u", "satura en vez de desbordar el contador de porciones.")]),
    dict(titulo="Ajustes en la flash: validaci\\'on y CRC-32", archivo="src/drv/drv_store.c", funcion=r"^bool DRV_Store_Load\(",
         porque="Un bloque solo se acepta si la firma, el tama\\~no y el CRC coinciden: datos corruptos nunca llegan a la aplicaci\\'on.",
         resaltar=["STORE_MAGIC", "DRV_Store_Crc32"],
         notas=[(r"hdr->magic != STORE_MAGIC", "firma, tama\\~no y CRC-32 deben coincidir."),
                (r"memcpy\(dst", "solo entonces se copian los datos.")]),
    dict(titulo="CRC-32 sin tablas", archivo="src/drv/drv_store.c", funcion=r"^uint32_t DRV_Store_Crc32\(",
         porque="El mismo CRC que Ethernet y ZIP, bit a bit: son pocos bytes y no merece 1 KB de tabla.",
         resaltar=["0xEDB88320u"],
         notas=[(r"0u - \(crc & 1u\)", "m\\'ascara sin salto: si el bit bajo es 1 se aplica el polinomio.")]),
    dict(titulo="La configuraci\\'on se comprueba al compilar", archivo="src/app/app_config.h",
         desde=r"Comprobaciones en compilacion", hasta=r"^#endif",
         porque="Un par\\'ametro incoherente detiene la compilaci\\'on con un mensaje claro, en vez de fallar en la placa.",
         resaltar=["_Static_assert"],
         notas=[(r"CFG_PORTIONS_MAX <= CFG_PENDING_MAX", "una comida tiene que caber entera en la cola."),
                (r"CFG_MEAL_COUNT <= 8u", "la m\\'ascara de comidas es de 8 bits."),
                (r"CFG_WATCHDOG_TIMEOUT_MS >= 100u", "el watchdog solo admite de 100 ms a 4 s con prescaler 32.")]),
    dict(titulo="El arn\\'es de pruebas: el sistema corre en el PC", archivo="tests/test_app.c",
         funcion=r"^static void boot\(uint32_t start_tick, bool wipe_store\)", hasta_funcion=r"^static void run_ms\(uint32_t ms\)",
         porque="Las pruebas arrancan el sistema como \\texttt{main()} y lo hacen correr milisegundo a milisegundo contra drivers simulados.",
         resaltar=["fake_reset", "fake_tick_1ms"],
         notas=[(r"fake_reset\(start_tick", "tick inicial a elecci\\'on: por ejemplo, justo antes del desborde."),
                (r"fake_tick_1ms", "avanza el tiempo simulado 1 ms."),
                (r"APP_Feeder_Update\(now\)", "las mismas \\texttt{Update} y en el mismo orden que \\texttt{main()}.")]),
    dict(titulo="Una prueba: el tick desborda a mitad de una comida", archivo="tests/test_app.c",
         funcion=r"^static void t13_tick_overflow\(void\)",
         porque="El tick de 32 bits desborda a los 49,7 d\\'ias. Esta prueba lo hace pasar a mitad de un servicio.",
         resaltar=["0xFFFFF000u", "CHECK"],
         notas=[(r"0xFFFFF000u", "el sistema arranca 4 s antes del desborde."),
                (r"CFG_ROTOR_FORWARD_SIGN \* 3200", "aun cruzando el desborde, 6 bolsillos son una vuelta exacta.")]),
]


def _cierre(lineas, i):
    """Indice de la llave de cierre de la funcion que empieza en i."""
    for k in range(i, len(lineas)):
        if lineas[k].rstrip() == "}":
            return k
    raise ValueError("funcion sin cierre")


def _definicion(lineas, patron):
    for i, l in enumerate(lineas):
        if re.match(patron, l) and not l.rstrip().endswith(";"):
            return i
    raise ValueError("no encuentro " + patron)


def _con_comentario(lineas, i):
    """Incluye el comentario pegado encima de la funcion, si lo hay."""
    j = i - 1
    if j >= 0 and lineas[j].rstrip().endswith("*/"):
        while j >= 0 and "/*" not in lineas[j]:
            j -= 1
        return j
    return i


def generar_codigo():
    out = ["% Generado por generar_anexos.py: fragmentos reales del codigo. No editar a mano."]
    usados = set()
    total = 0
    for f in FRAGMENTOS:
        lineas = (RAIZ / f["archivo"]).read_text(encoding="utf-8").split("\n")
        if "funcion" in f:
            i = _definicion(lineas, f["funcion"])
            ini = _con_comentario(lineas, i)
            fin = _cierre(lineas, _definicion(lineas, f["hasta_funcion"]) if "hasta_funcion" in f else i)
        else:
            ini = next(k for k, l in enumerate(lineas) if re.search(f["desde"], l))
            fin = next(k for k in range(ini + 1, len(lineas)) if re.search(f["hasta"], lineas[k]))
        notas = []
        for patron, texto in f["notas"]:
            k = next(k for k in range(ini, fin + 1) if re.search(patron, lineas[k]))
            notas.append((k + 1, texto))
        usados.add(f["archivo"])
        total += fin - ini + 1
        out.append(r"\fragmento{" + f["titulo"] + "}{" + esc(f["archivo"]) + "}{" + str(ini + 1) + "}{" + str(fin + 1) + "}{" + f["porque"] + "}")
        out.append(r"\lstinputlisting[firstline=" + str(ini + 1) + ",lastline=" + str(fin + 1)
                   + ",firstnumber=" + str(ini + 1)              # numeros de linea reales del archivo
                   + ",emph={" + ",".join(f["resaltar"]) + "}]{../../" + f["archivo"] + "}")
        out.append(r"\begin{quemirar}")
        out += [r"\item[\linea{" + str(n) + "}] " + t for n, t in notas]
        out.append(r"\end{quemirar}")
        out.append("")
    (AQUI / "codigo.tex").write_text("\n".join(out) + "\n", encoding="utf-8")
    return len(FRAGMENTOS), total, usados


DESCRIPCIONES = {
    "platformio.ini": "entornos de compilaci\\'on (comedero y tres pruebas en placa) y avisos del compilador",
    "Doxyfile": "configuraci\\'on de la referencia HTML de la API",
    "README.md": "presentaci\\'on, conexiones, compilar y grabar, pruebas, uso y puesta en marcha",
    "CHANGELOG.md": "cambios de cada versi\\'on",
    "DEFENSA.md": "reloj, perif\\'ericos y timers con sus valores, para la sustentaci\\'on",
    "tests/run_tests.sh": "compila y corre las pruebas: normal, con sanitizadores y an\\'alisis est\\'atico",
    "docs/ESTANDAR_CODIGO.md": "reglas con las que est\\'a escrito el c\\'odigo",
    "docs/grupos.dox": "grupos de Doxygen por capa",
    "docs/caso/caso-proyecto-comedero.tex": "caso de proyecto (parte I de este documento)",
    "docs/caso/render_modelo.py": "render del modelo 3D a partir del visor",
    "docs/diseno/documentacion-comedero.tex": "este documento",
    "docs/diseno/generar_anexos.py": "genera la referencia de la API, la configuraci\\'on, las dependencias y este recorrido",
    "docs/construir_docs.py": "construye el caso y este documento en un paso",
}


def generar_repo(usados):
    grupos = [("Ra\\'iz del proyecto", ["platformio.ini", "Doxyfile", "README.md", "CHANGELOG.md", "DEFENSA.md"]),
              ("src/", ["src/main.c"]),
              ("src/bsp/ (placa)", sorted(str(p.relative_to(RAIZ)).replace("\\", "/") for p in (SRC / "bsp").glob("*.[ch]"))),
              ("src/drv/ (drivers)", sorted(str(p.relative_to(RAIZ)).replace("\\", "/") for p in (SRC / "drv").glob("*.[ch]"))),
              ("src/app/ (aplicaci\\'on)", sorted(str(p.relative_to(RAIZ)).replace("\\", "/") for p in (SRC / "app").glob("*.[ch]"))),
              ("src/pruebas/ (programas de puesta en marcha)", sorted(str(p.relative_to(RAIZ)).replace("\\", "/") for p in (SRC / "pruebas").glob("*.c"))),
              ("tests/ (pruebas en el PC)", ["tests/run_tests.sh"] + sorted(str(p.relative_to(RAIZ)).replace("\\", "/") for p in (RAIZ / "tests").glob("*.[ch]"))),
              ("docs/", ["docs/ESTANDAR_CODIGO.md", "docs/grupos.dox", "docs/construir_docs.py", "docs/caso/caso-proyecto-comedero.tex",
                         "docs/caso/render_modelo.py", "docs/diseno/documentacion-comedero.tex", "docs/diseno/generar_anexos.py"])]
    out = ["% Generado por generar_anexos.py a partir del arbol del repositorio. No editar a mano.",
           r"\begin{longtable}{@{}L{6.2cm}r@{\hspace{8pt}}L{8.8cm}@{}}",
           r"\cabtabla \thd{Ruta} & \thd{L\'ineas} & \thd{Qu\'e contiene} \\", r"\endhead"]
    total_c = 0
    for titulo, rutas in grupos:
        out.append(r"\multicolumn{3}{@{}l}{\rule{0pt}{12pt}\bfseries\color{cvnavy}" + titulo + r"}\\")
        for rel in rutas:
            ruta = RAIZ / rel
            if not ruta.exists():
                continue
            texto = ruta.read_text(encoding="utf-8", errors="replace")
            n = texto.count("\n") + (0 if texto.endswith("\n") else 1)
            if rel.endswith((".c", ".h")):
                total_c += n
                cabecera = re.search(r"/\*\*(.*?)\*/", texto, re.S)          # bloque @file del archivo
                b = re.search(r"@brief\s+(.+)", cabecera.group(1)) if cabecera and "@file" in cabecera.group(1) else None
                desc = enriquecer(b.group(1).strip()) if b else ""
            else:
                desc = DESCRIPCIONES.get(rel, "")
            marca = r"\textcolor{v33}{$\bigstar$}\," if rel in usados else ""
            out.append(marca + r"\mono{" + esc(rel) + "} & " + str(n) + " & " + desc + r" \\")
    out.append(r"\end{longtable}")
    (AQUI / "repo.tex").write_text("\n".join(out) + "\n", encoding="utf-8")
    return total_c


if __name__ == "__main__":
    print("funciones en api.tex:", generar_api())
    print("parametros en config.tex:", generar_config())
    print("dependencias en deps.tex:", generar_dependencias())
    n, lineas, usados = generar_codigo()
    print("fragmentos en codigo.tex:", n, "con", lineas, "lineas de", len(usados), "archivos")
    print("lineas de C y cabeceras en repo.tex:", generar_repo(usados))
