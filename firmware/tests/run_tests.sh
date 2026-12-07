#!/bin/sh
# Compila la capa APP con los drivers simulados y corre las pruebas en el PC.
#
# En Linux o WSL (necesita gcc), desde cualquier carpeta:
#   sh firmware/tests/run_tests.sh [modo]
#
# Modos:
#   (sin modo)   compilacion normal con -Werror y todas las pruebas
#   sanitize     las mismas pruebas con AddressSanitizer y UndefinedBehaviorSanitizer:
#                cualquier acceso fuera de un arreglo, desborde con signo o
#                desplazamiento invalido aborta la prueba
#   analyze      analisis estatico de GCC (-fanalyzer) sobre la capa APP y los
#                drivers puros; no ejecuta nada
#   all          los tres seguidos
#
# Con VERBOSE=1 delante se ve el registro de cada prueba.
set -e
cd "$(dirname "$0")/.."
mkdir -p tests/build

FUENTES="src/app/*.c src/drv/drv_buttons.c src/drv/drv_stepper_ramp.c tests/fakes.c tests/test_app.c"
INCLUDES="-I src/bsp -I src/drv -I src/app -I tests"
AVISOS="-std=c11 -Wall -Wextra -Wshadow -Wdouble-promotion -Wformat=2 -Wstrict-prototypes -Werror"

normal() {
    echo "== pruebas =="
    # shellcheck disable=SC2086
    gcc $AVISOS -O1 -g $INCLUDES $FUENTES -o tests/build/test_app
    ./tests/build/test_app
}

sanitize() {
    echo "== pruebas con ASan + UBSan =="
    # shellcheck disable=SC2086
    gcc $AVISOS -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all \
        $INCLUDES $FUENTES -o tests/build/test_app_san
    ./tests/build/test_app_san
}

analyze() {
    echo "== analisis estatico (gcc -fanalyzer) =="
    # shellcheck disable=SC2086
    gcc $AVISOS -O1 -fanalyzer -fsyntax-only $INCLUDES src/app/*.c src/drv/drv_buttons.c src/drv/drv_stepper_ramp.c tests/fakes.c
    echo "sin hallazgos"
}

case "${1:-normal}" in
    normal)   normal ;;
    sanitize) sanitize ;;
    analyze)  analyze ;;
    all)      normal; sanitize; analyze ;;
    *)        echo "modo desconocido: $1 (normal | sanitize | analyze | all)"; exit 2 ;;
esac
