"""Construye la documentacion completa del comedero en un paso.

1. Regenera desde el codigo los anexos del documento (API, configuracion,
   dependencias, recorrido por el codigo y mapa del repositorio).
2. Compila el caso de proyecto (docs/caso/caso-proyecto-comedero.pdf), que
   tambien sirve suelto para entrevistas.
3. Compila el documento unico (docs/diseno/documentacion-comedero.pdf), que
   incluye el caso como parte I. Tres pasadas para el indice y las referencias.

Uso:  python docs/construir_docs.py      (necesita pdflatex en el PATH)
"""
import subprocess
import sys
from pathlib import Path

DOCS = Path(__file__).resolve().parent


def ejecutar(cmd, carpeta):
    r = subprocess.run(cmd, cwd=carpeta, capture_output=True, text=True, errors="replace")
    if r.returncode != 0:
        print(r.stdout[-3000:])
        sys.exit(f"fallo: {' '.join(cmd)} en {carpeta}")


def pdflatex(carpeta, nombre, pasadas):
    for _ in range(pasadas):
        ejecutar(["pdflatex", "-interaction=nonstopmode", "-halt-on-error", nombre], carpeta)


if __name__ == "__main__":
    ejecutar([sys.executable, "generar_anexos.py"], DOCS / "diseno")
    pdflatex(DOCS / "caso", "caso-proyecto-comedero.tex", 1)
    pdflatex(DOCS / "diseno", "documentacion-comedero.tex", 3)   # 3: el indice cambia el numero de paginas
    print("listo:", DOCS / "caso" / "caso-proyecto-comedero.pdf")
    print("listo:", DOCS / "diseno" / "documentacion-comedero.pdf")
