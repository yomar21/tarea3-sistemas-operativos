/*
 * TEST_ARCHIVO.C - Comprueba la reserva y liberacion de metadatos.
 * No necesita un disco: este modulo solo administra memoria.
 */

#include "archivo.h"

/* Las pruebas ejecutan operaciones dentro de assert; no desactivarlas. */
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>

/* Una ficha destruida debe poder reutilizarse sin conservar datos viejos. */
static void comprobar_vacio(const Archivo *archivo) {
    assert(archivo->id == 0 && archivo->tamano_kb == 0);
    assert(archivo->cantidad_bloques_datos == 0);
    assert(archivo->cantidad_bloques_indice == 0);
    assert(archivo->bloques_datos == NULL && archivo->bloques_indice == NULL);
}

static void probar_reserva_y_reutilizacion(void) {
    Archivo archivo = {0};
    assert(archivo_preparar(&archivo, 1, 10, 3, 0));
    assert(archivo.id == 1 && archivo.tamano_kb == 10);
    assert(archivo.cantidad_bloques_datos == 3);
    assert(archivo.bloques_datos != NULL);
    assert(archivo.cantidad_bloques_indice == 0 && archivo.bloques_indice == NULL);
    for (size_t i = 0; i < 3; ++i) {
        assert(archivo.bloques_datos[i] == SIZE_MAX);
    }
    archivo.bloques_datos[0] = 7;
    size_t *datos = archivo.bloques_datos;
    assert(!archivo_preparar(&archivo, 2, 20, 5, 1));
    assert(archivo.id == 1 && archivo.tamano_kb == 10);
    assert(archivo.cantidad_bloques_datos == 3);
    assert(archivo.bloques_datos == datos && datos[0] == 7);
    assert(archivo.cantidad_bloques_indice == 0 && archivo.bloques_indice == NULL);
    archivo_destruir(&archivo);
    comprobar_vacio(&archivo);
    archivo_destruir(&archivo);
    comprobar_vacio(&archivo);

    /* La misma ficha ahora se usa para un archivo con varios indices. */
    assert(archivo_preparar(&archivo, 2, 300, 300, 2));
    assert(archivo.id == 2 && archivo.tamano_kb == 300);
    assert(archivo.cantidad_bloques_datos == 300);
    assert(archivo.cantidad_bloques_indice == 2);
    assert(archivo.bloques_datos != NULL && archivo.bloques_indice != NULL);
    for (size_t i = 0; i < 300; ++i) {
        assert(archivo.bloques_datos[i] == SIZE_MAX);
    }
    for (size_t i = 0; i < 2; ++i) {
        assert(archivo.bloques_indice[i] == SIZE_MAX);
    }
    archivo_destruir(&archivo);
    comprobar_vacio(&archivo);
}

static void probar_parametros_invalidos(void) {
    Archivo archivo = {0};
    assert(!archivo_preparar(NULL, 1, 4, 1, 0));
    assert(!archivo_preparar(&archivo, 0, 4, 1, 0));
    assert(!archivo_preparar(&archivo, 1, 0, 1, 0));
    assert(!archivo_preparar(&archivo, 1, 4, 0, 1));
    comprobar_vacio(&archivo);

    /* Verificar el limite sin intentar reservar cantidades enormes. */
    if (sizeof(size_t) > 1) {
        size_t exceso = SIZE_MAX / sizeof(size_t) + 1;
        assert(!archivo_preparar(&archivo, 1, 4, exceso, 0));
        comprobar_vacio(&archivo);
        assert(!archivo_preparar(&archivo, 1, 4, 1, exceso));
        comprobar_vacio(&archivo);
    }
    /* Incluso una ficha parcialmente inicializada debe rechazarse. */
    archivo.tamano_kb = 4;
    assert(!archivo_preparar(&archivo, 1, 4, 1, 0));
    assert(archivo.tamano_kb == 4 && archivo.id == 0);
    assert(archivo.bloques_datos == NULL && archivo.bloques_indice == NULL);
    archivo_destruir(&archivo);
    comprobar_vacio(&archivo);
    archivo_destruir(NULL);
}

int main(void) {
    probar_reserva_y_reutilizacion();
    probar_parametros_invalidos();
    puts("Pruebas de metadatos de archivo superadas.");
    return 0;
}
