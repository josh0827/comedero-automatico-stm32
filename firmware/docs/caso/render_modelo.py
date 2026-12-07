"""Render del comedero para el caso de proyecto.

Lee la geometria ensamblada que generar_modelo.py incrusta en visor.html y la
dibuja con un rasterizador propio (z-buffer en numpy, sin OpenGL). La tolva va
translucida para que se vea la comida.

Salida en figuras/:
  render-comedero-<vista>.png     fondo transparente
  render-comedero-<vista>.json    posicion de cada etiqueta, en fraccion de la imagen

Uso:  python render_modelo.py [frente|detras]
"""
import base64
import json
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter
from scipy.ndimage import binary_dilation
from scipy.spatial import ConvexHull, cKDTree

VISOR = Path(__file__).resolve().parents[3] / "modelo-3d" / "visor.html"
SALIDA = Path(__file__).resolve().parent / "figuras"

W, H, SS = 1100, 1300, 2                  # tamano final y supermuestreo por lado

# Paleta del caso de proyecto (la del CV v2, azul sereno) y colores reales de la electronica
COLORES = {
    "base": "#2b3f55", "plato": "#f3f5f7", "dosificador": "#c9d4e0",
    "tapa_dosificador": "#b3c2d2", "rotor": "#5b84b1", "tapa_tolva": "#2f5e8e",
    "soporte_ultrasonido": "#1f3b5c", "ultrasonido": "#3a70b4", "soporte_control": "#8e9bab",
    "motor": "#3f444b", "nucleo": "#e8eae6", "shield": "#2a64a8", "driver": "#f1f1ee",
    "comida": "#a0703f",
}
METAL = {"motor"}
OCULTAS = {"eje", "tornillos"}
TOLVA_TINTE = np.array([0.86, 0.91, 0.96])
LINEA = np.array([31, 59, 92]) / 255.0     # cvnavy

VISTAS = {                                  # azimut desde el frente (-y), elevacion
    "frente": (38.0, 19.0),
    "detras": (142.0, 21.0),
}

ETIQUETAS = {                               # puntos del modelo a los que apunta cada rotulo
    "sensor": (0.0, 82.0, 246.0),
    "tolva": (38.0, 60.0, 196.0),
    "motor": (67.0, 80.0, 112.0),
    "dosificador": (14.0, 44.0, 95.0),
    "plato": (30.0, -28.0, 26.0),
    "electronica": (30.0, 133.0, 60.0),
}


def hex_rgb(h):
    return np.array([int(h[i:i + 2], 16) for i in (1, 3, 5)]) / 255.0


def unit(v):
    n = np.linalg.norm(v, axis=-1, keepdims=True)
    return v / np.where(n == 0, 1, n)


def cargar():
    txt = VISOR.read_text(encoding="utf-8")
    i = txt.index("const D = ") + len("const D = ")
    datos, _ = json.JSONDecoder().raw_decode(txt, i)
    geo = datos["geo"]
    piezas = {}
    for nombre, p in list(datos["piezas"].items()) + [("comida", datos["comida"])]:
        if nombre in OCULTAS:
            continue
        v = np.frombuffer(base64.b64decode(p["v"]), "<f4").reshape(-1, 3).astype(np.float64)
        t = np.frombuffer(base64.b64decode(p["i"]), "<u4").reshape(-1, 3).astype(np.int64)
        if nombre == "rotor":               # el visor lo deja girado 14 grados sobre su eje
            c = np.array([0.0, geo["Y_R"], geo["Z_R"]])
            a = np.radians(-14.0)
            r = np.array([[1, 0, 0], [0, np.cos(a), -np.sin(a)], [0, np.sin(a), np.cos(a)]])
            v = (v - c) @ r.T + c
        piezas[nombre] = (v, t)
    return piezas


def normales_esquina(v, t, umbral_grados=28.0):
    """Normal por esquina: suave en curvas, viva en aristas (como el visor)."""
    a, b, c = v[t[:, 0]], v[t[:, 1]], v[t[:, 2]]
    fn = np.cross(b - a, c - a)
    vn = np.zeros_like(v)
    for k in range(3):
        np.add.at(vn, t[:, k], fn)
    fn, vn = unit(fn), unit(vn)
    esq = vn[t]                                                   # (T,3,3)
    viva = np.einsum("tkc,tc->tk", esq, fn) < np.cos(np.radians(umbral_grados))
    esq[viva] = np.repeat(fn[:, None, :], 3, axis=1)[viva]
    return fn, esq


class Camara:
    def __init__(self, az, el, objetivo, dist):
        az, el = np.radians(az), np.radians(el)
        d = np.array([np.sin(az) * np.cos(el), -np.cos(az) * np.cos(el), np.sin(el)])
        self.ojo = objetivo + d * dist
        self.fwd = unit(objetivo - self.ojo)
        self.der = unit(np.cross(self.fwd, [0.0, 0.0, 1.0]))
        self.arr = np.cross(self.der, self.fwd)

    def a_camara(self, p):
        q = p - self.ojo
        return q @ self.der, q @ self.arr, q @ self.fwd

    def ajustar(self, todos, ancho, alto, margen):
        x, y, z = self.a_camara(todos)
        u, w = x / z, y / z
        self.esc = min((ancho - 2 * margen) / (u.max() - u.min()), (alto - 2 * margen) / (w.max() - w.min()))
        self.ox = (ancho - self.esc * (u.max() - u.min())) / 2 - self.esc * u.min()
        self.oy = (alto - self.esc * (w.max() - w.min())) / 2 + self.esc * w.max()

    def a_pantalla(self, p):
        x, y, z = self.a_camara(p)
        return np.stack([self.ox + self.esc * x / z, self.oy - self.esc * y / z], -1), z


class Buffer:
    def __init__(self, ancho, alto):
        self.w, self.h = ancho, alto
        n = ancho * alto
        self.iz = np.zeros(n, np.float32)      # 1/z del fragmento mas cercano (0 = vacio)
        self.tri = np.full(n, -1, np.int32)
        self.b0 = np.zeros(n, np.float32)
        self.b1 = np.zeros(n, np.float32)

    def rasterizar(self, xy, z, ids):
        x0, y0, x1, y1, x2, y2 = (xy[:, i, j] for i in range(3) for j in range(2))
        z0, z1, z2 = z[:, 0], z[:, 1], z[:, 2]
        area = (x1 - x0) * (y2 - y0) - (x2 - x0) * (y1 - y0)
        xmin = np.maximum(np.floor(np.minimum(np.minimum(x0, x1), x2)).astype(np.int64), 0)
        ymin = np.maximum(np.floor(np.minimum(np.minimum(y0, y1), y2)).astype(np.int64), 0)
        xmax = np.minimum(np.ceil(np.maximum(np.maximum(x0, x1), x2)).astype(np.int64), self.w - 1)
        ymax = np.minimum(np.ceil(np.maximum(np.maximum(y0, y1), y2)).astype(np.int64), self.h - 1)
        lado = np.maximum(xmax - xmin + 1, ymax - ymin + 1)
        pendiente = (np.abs(area) > 1e-9) & (xmax >= xmin) & (ymax >= ymin)

        def fragmentos(k, s_x, s_y):
            oy, ox = np.divmod(np.arange(s_x * s_y), s_x)
            px = xmin[k, None] + ox[None, :]
            py = ymin[k, None] + oy[None, :]
            m = (px <= xmax[k, None]) & (py <= ymax[k, None])
            cx, cy = px + 0.5, py + 0.5
            a = area[k, None]
            b0 = ((x1[k, None] - cx) * (y2[k, None] - cy) - (x2[k, None] - cx) * (y1[k, None] - cy)) / a
            b1 = ((x2[k, None] - cx) * (y0[k, None] - cy) - (x0[k, None] - cx) * (y2[k, None] - cy)) / a
            b2 = 1.0 - b0 - b1
            m &= (b0 >= -1e-7) & (b1 >= -1e-7) & (b2 >= -1e-7)
            iz = b0 / z0[k, None] + b1 / z1[k, None] + b2 / z2[k, None]
            tt = np.broadcast_to(k[:, None], px.shape)
            idx, iz, tt, b0, b1 = (py * self.w + px)[m], iz[m], tt[m], b0[m], b1[m]
            if idx.size == 0:
                return
            o = np.lexsort((-iz, idx))
            idx, iz, tt, b0, b1 = idx[o], iz[o], tt[o], b0[o], b1[o]
            primero = np.r_[True, idx[1:] != idx[:-1]]
            idx, iz, tt, b0, b1 = idx[primero], iz[primero], tt[primero], b0[primero], b1[primero]
            mejor = iz > self.iz[idx]
            idx = idx[mejor]
            self.iz[idx] = iz[mejor]
            self.tri[idx] = ids[tt[mejor]]
            self.b0[idx] = b0[mejor]
            self.b1[idx] = b1[mejor]

        for s in (2, 4, 8, 16, 32, 64):
            k = np.where(pendiente & (lado <= s))[0]
            pendiente[k] = False
            paso = max(1, 3_000_000 // (s * s))
            for i in range(0, k.size, paso):
                fragmentos(k[i:i + paso], s, s)
        for k in np.where(pendiente)[0]:
            fragmentos(np.array([k]), int(xmax[k] - xmin[k] + 1), int(ymax[k] - ymin[k] + 1))


def preparar(piezas, nombres, cam, ancho, alto):
    """Junta las piezas, quita las caras traseras y rasteriza."""
    tri_w, esq_n, parte = [], [], []
    for i, n in enumerate(nombres):
        v, t = piezas[n]
        fn, esq = normales_esquina(v, t)
        centro = v[t].mean(1)
        frente = np.einsum("tc,tc->t", fn, centro - cam.ojo) < 0
        tri_w.append(v[t][frente])
        esq_n.append(esq[frente])
        parte.append(np.full(frente.sum(), i))
    tri_w, esq_n, parte = np.concatenate(tri_w), np.concatenate(esq_n), np.concatenate(parte)
    xy, z = cam.a_pantalla(tri_w.reshape(-1, 3))
    xy, z = xy.reshape(-1, 3, 2), z.reshape(-1, 3)
    buf = Buffer(ancho, alto)
    buf.rasterizar(xy, z, np.arange(len(tri_w)))
    return buf, z, esq_n, parte


def normales_pixel(buf, z, esq_n):
    cub = buf.tri >= 0
    t = buf.tri[cub]
    b = np.stack([buf.b0[cub], buf.b1[cub], 1.0 - buf.b0[cub] - buf.b1[cub]], -1) / z[t]
    b /= b.sum(1, keepdims=True)                                      # correccion de perspectiva
    n = unit(np.einsum("pk,pkc->pc", b, esq_n[t]))
    return cub, t, n


def sombrear(n, base, vista, metal):
    l1 = unit(np.array([-0.45, -0.70, 0.80]))
    l2 = unit(np.array([0.90, -0.05, 0.30]))
    v = -vista
    dif = 0.60 * np.clip(n @ l1, 0, None) + 0.22 * np.clip(n @ l2, 0, None)
    amb = 0.36 + 0.10 * n[:, 2]
    h = unit(l1 + v)
    brillo = np.clip(n @ h, 0, None) ** np.where(metal, 28, 60) * np.where(metal, 0.35, 0.07)
    return np.clip(base * (amb + dif)[:, None] + brillo[:, None], 0, 1)


def bordes(parte_img, iz_img, n_img, umbral_prof=0.006, umbral_ang=38.0):
    """Contorno (cambio de pieza o salto de profundidad) y aristas (cambio de normal)."""
    contorno = np.zeros(parte_img.shape, bool)
    arista = np.zeros(parte_img.shape, bool)
    for eje in (0, 1):
        a = [slice(None), slice(None)]
        b = [slice(None), slice(None)]
        a[eje], b[eje] = slice(1, None), slice(None, -1)
        a, b = tuple(a), tuple(b)
        pa, pb = parte_img[a], parte_img[b]
        za, zb = iz_img[a], iz_img[b]
        salto = (pa != pb) | (np.abs(za - zb) > umbral_prof * np.maximum(za, zb))
        llenos = (pa >= 0) & (pb >= 0)
        giro = llenos & ~salto & (np.einsum("ijc,ijc->ij", n_img[a], n_img[b]) < np.cos(np.radians(umbral_ang)))
        contorno[a] |= salto
        contorno[b] |= salto
        arista[a] |= giro
        arista[b] |= giro
    return contorno, arista


def main(vista="frente"):
    piezas = cargar()
    opacas = [n for n in piezas if n != "tolva"]
    todos = np.concatenate([v for v, _ in piezas.values()])
    centro = (todos.min(0) + todos.max(0)) / 2
    az, el = VISTAS[vista]
    cam = Camara(az, el, centro, 1100.0)
    ancho, alto = W * SS, H * SS
    cam.ajustar(todos, ancho, alto, margen=70 * SS)

    # Pasada opaca
    buf, z, esq_n, parte = preparar(piezas, opacas, cam, ancho, alto)
    cub, t, n = normales_pixel(buf, z, esq_n)
    nombres_px = parte[t]
    base = np.stack([hex_rgb(COLORES[opacas[i]]) for i in range(len(opacas))])[nombres_px]
    metal = np.isin(nombres_px, [opacas.index(m) for m in METAL if m in opacas])
    col = sombrear(n, base, cam.fwd, metal)

    es_comida = nombres_px == opacas.index("comida")                # croquetas: cupulas en pantalla
    if es_comida.any():
        py, px = np.divmod(np.flatnonzero(cub)[es_comida], ancho)
        paso = 30 * SS                                              # ~6 mm entre croquetas
        rng = np.random.default_rng(7)
        gx, gy = np.meshgrid(np.arange(px.min() - paso, px.max() + paso, paso),
                             np.arange(py.min() - paso, py.max() + paso, paso))
        centros = np.c_[gx.ravel(), gy.ravel()] + rng.uniform(-0.42, 0.42, (gx.size, 2)) * paso
        tono = rng.uniform(0.80, 1.12, len(centros))
        d, k = cKDTree(centros).query(np.c_[px, py])
        r = 0.66 * paso
        ux, uy = (px - centros[k, 0]) / r, (py - centros[k, 1]) / r
        uz = np.sqrt(np.clip(1 - ux * ux - uy * uy, 0, 1))
        luz = np.clip(-0.50 * ux - 0.60 * uy + 0.62 * uz, 0, 1)
        f = np.where(d < r, 0.50 + 0.72 * luz, 0.40) * tono[k]
        col[es_comida] *= np.clip(f, 0.3, 1.35)[:, None]

    rgb = np.zeros((alto * ancho, 3), np.float32)
    alfa = np.zeros(alto * ancho, np.float32)
    parte_img = np.full(alto * ancho, -1, np.int16)
    n_img = np.zeros((alto * ancho, 3), np.float32)
    rgb[cub], alfa[cub], parte_img[cub], n_img[cub] = col, 1.0, nombres_px, n
    del col, n, base, metal

    contorno, arista = bordes(parte_img.reshape(alto, ancho), buf.iz.reshape(alto, ancho), n_img.reshape(alto, ancho, 3))
    del n_img, parte_img
    grosor = max(1, SS // 2)
    contorno = binary_dilation(contorno, iterations=grosor) & (alfa.reshape(alto, ancho) > 0)
    arista = binary_dilation(arista, iterations=max(1, grosor - 1)) & ~contorno
    rgb = rgb.reshape(alto, ancho, 3)
    alfa = alfa.reshape(alto, ancho)
    for m, a in ((contorno, 0.88), (arista, 0.42)):
        rgb[m] = rgb[m] * (1 - a) + LINEA * a

    # Sombra de contacto bajo la base
    v_base = piezas["base"][0]
    suelo = v_base[v_base[:, 2] < 1.0]
    xy_s, _ = cam.a_pantalla(suelo)
    casco = xy_s[ConvexHull(xy_s).vertices]
    img = Image.new("L", (ancho, alto), 0)
    ImageDraw.Draw(img).polygon([tuple(p) for p in casco], fill=255)
    sombra = np.asarray(img.filter(ImageFilter.GaussianBlur(26 * SS)), float) / 255.0
    sombra = np.roll(sombra, 10 * SS, axis=0) * 0.30
    fondo = alfa == 0
    rgb[fondo] = LINEA * 0.6
    alfa[fondo] = sombra[fondo]

    # Tolva translucida encima
    bt, zt, esq_t, _ = preparar(piezas, ["tolva"], cam, ancho, alto)
    cub_t, tt, nt = normales_pixel(bt, zt, esq_t)
    delante = bt.iz[cub_t] > buf.iz[cub_t]
    idx = np.where(cub_t)[0][delante]
    nt = nt[delante]
    fres = 1.0 - np.abs(nt @ cam.fwd)
    a_t = 0.16 + 0.55 * fres ** 3
    col_t = sombrear(nt, np.tile(TOLVA_TINTE, (len(nt), 1)), cam.fwd, np.zeros(len(nt), bool))
    plano_rgb, plano_a = rgb.reshape(-1, 3), alfa.reshape(-1)
    a_dest = plano_a[idx]
    a_out = a_t + a_dest * (1 - a_t)
    plano_rgb[idx] = (col_t * a_t[:, None] + plano_rgb[idx] * (a_dest * (1 - a_t))[:, None]) / a_out[:, None]
    plano_a[idx] = a_out
    p_t = np.full(alto * ancho, -1, np.int16)
    p_t[idx] = 0
    n_t = np.zeros((alto * ancho, 3), np.float32)
    n_t[idx] = nt
    c_t, ar_t = bordes(p_t.reshape(alto, ancho), bt.iz.reshape(alto, ancho), n_t.reshape(alto, ancho, 3))
    c_t = binary_dilation(c_t, iterations=grosor) & (p_t.reshape(alto, ancho) >= 0)
    ar_t = binary_dilation(ar_t, iterations=max(1, grosor - 1)) & ~c_t
    for m, a in ((c_t, 0.62), (ar_t, 0.28)):
        rgb[m] = rgb[m] * (1 - a) + LINEA * a
        alfa[m] = np.maximum(alfa[m], a)

    # Reduccion por bloques en alfa premultiplicado (sin halos en los bordes)
    pre = rgb * alfa[..., None]
    pre = pre.reshape(H, SS, W, SS, 3).mean((1, 3))
    a = alfa.reshape(H, SS, W, SS).mean((1, 3))
    salida_rgb = np.where(a[..., None] > 0, pre / np.maximum(a[..., None], 1e-6), 0)
    rgba = np.dstack([np.clip(salida_rgb, 0, 1), a])
    imagen = Image.fromarray((rgba * 255 + 0.5).astype(np.uint8), "RGBA")
    caja = imagen.getchannel("A").point(lambda x: 255 if x > 6 else 0).getbbox()
    imagen = imagen.crop(caja)

    SALIDA.mkdir(exist_ok=True)
    ruta = SALIDA / f"render-comedero-{vista}.png"
    imagen.save(ruta, optimize=True)

    puntos = {}
    for nombre, p in ETIQUETAS.items():
        xy, _ = cam.a_pantalla(np.array([p]))
        x, y = xy[0] / SS
        puntos[nombre] = [round((x - caja[0]) / imagen.width, 4), round(1 - (y - caja[1]) / imagen.height, 4)]
    (SALIDA / f"render-comedero-{vista}.json").write_text(json.dumps(puntos, indent=1), encoding="utf-8")
    print(f"{ruta.name}: {imagen.width} x {imagen.height} px")


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else "frente")
