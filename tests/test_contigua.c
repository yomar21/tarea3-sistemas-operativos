/*
 * TEST_CONTIGUA.C - Comprueba que un archivo use bloques seguidos,
 * que se pueda consultar y que al borrarlo libere todo su espacio.
 */

#include "archivo.h"
#include "contigua.h"
#include "disco.h"

/* Las pruebas ejecutan operaciones dentro de assert; no desactivarlas. */
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>

/* Busca espacio seguido, consulta datos y libera al borrar. */
static void probar_creacion_acceso_y_eliminacion(void) {
    Disco disco = {0};
    Archivo a = {0};
    Archivo b = {0};
    size_t bloque = SIZE_MAX;
    size_t accesos = 0;

    assert(disco_inicializar(&disco, 1, 4));
    assert(contigua_crear(&disco, &a, 1, 10));
    assert(a.id == 1 && a.tamano_kb == 10);
    assert(a.cantidad_bloques_datos == 3);
    assert(a.cantidad_bloques_indice == 0);
    assert(a.bloques_datos[0] == 0);
    assert(a.bloques_datos[1] == 1);
    assert(a.bloques_datos[2] == 2);
    assert(disco.bloques_libres == 253);
    assert(contigua_crear(&disco, &b, 2, 5));
    assert(b.cantidad_bloques_datos == 2);
    assert(b.bloques_datos[0] == 3 && b.bloques_datos[1] == 4);

    assert(contigua_acceder(&disco, &a, 0, &bloque, &accesos));
    assert(bloque == 0 && accesos == 1);
    assert(contigua_acceder(&disco, &a, 9, &bloque, &accesos));
    assert(bloque == 2 && accesos == 1);
    for (uint64_t posicion = 0; posicion < 10; ++posicion) {
        assert(contigua_acceder(&disco, &a, posicion, &bloque, &accesos));
        assert(bloque == posicion / 4 && accesos == 1);
    }
    assert(!contigua_acceder(&disco, &a, 10, &bloque, &accesos));
    assert(!contigua_crear(&disco, &a, 3, 4));

    assert(contigua_eliminar(&disco, &a));
    assert(a.bloques_datos == NULL && a.id == 0);
    assert(disco.bloques_libres == 254);
    assert(contigua_crear(&disco, &a, 3, 12));
    assert(a.bloques_datos[0] == 0 && a.bloques_datos[2] == 2);

    assert(contigua_eliminar(&disco, &a));
    assert(contigua_eliminar(&disco, &b));
    assert(disco.bloques_libres == 256);
    assert(!contigua_eliminar(&disco, &a));
    disco_destruir(&disco);
}

/* Comprueba que los huecos separados impidan la asignacion contigua. */
static void probar_fragmentacion(void) {
    Disco disco = {0};
    Archivo archivos[4] = {{0}};
    Archivo grande = {0};
    assert(disco_inicializar(&disco, 1, 256));

    for (size_t i = 0; i < 4; ++i) {
        assert(contigua_crear(&disco, &archivos[i], i + 1, 256));
    }
    assert(disco.bloques_libres == 0);
    assert(contigua_eliminar(&disco, &archivos[1]));
    assert(contigua_eliminar(&disco, &archivos[3]));
    assert(disco.bloques_libres == 2);
    assert(contigua_fragmentacion_externa_bloques(&disco) == 1);
    /* Hay dos bloques libres, pero no estan juntos. */
    assert(!contigua_crear(&disco, &grande, 5, 512));
    assert(grande.id == 0 && grande.bloques_datos == NULL);
    assert(disco.bloques_libres == 2);

    assert(contigua_eliminar(&disco, &archivos[0]));
    assert(contigua_fragmentacion_externa_bloques(&disco) == 1);
    assert(contigua_crear(&disco, &grande, 5, 512));
    assert(grande.bloques_datos[0] == 0 && grande.bloques_datos[1] == 1);
    assert(contigua_eliminar(&disco, &grande));
    assert(contigua_eliminar(&disco, &archivos[2]));
    assert(contigua_fragmentacion_externa_bloques(&disco) == 0);
    disco_destruir(&disco);
}

/* Comprueba entradas incorrectas y que un fallo no ocupe bloques. */
static void probar_parametros_invalidos(void) {
    Disco disco = {0};
    Archivo archivo = {0};
    assert(!contigua_crear(&disco, &archivo, 1, 1));
    assert(disco_inicializar(&disco, 1, 4));
    assert(!contigua_crear(NULL, &archivo, 1, 4));
    assert(!contigua_crear(&disco, NULL, 1, 4));
    assert(!contigua_crear(&disco, &archivo, 0, 4));
    assert(!contigua_crear(&disco, &archivo, 1, 0));
    assert(!contigua_crear(&disco, &archivo, 1, 1025));
    assert(!contigua_acceder(&disco, &archivo, 0, NULL, NULL));
    assert(!contigua_eliminar(&disco, &archivo));
    assert(contigua_fragmentacion_externa_bloques(NULL) == 0);
    assert(disco.bloques_libres == 256);
    disco_destruir(&disco);
    archivo_destruir(&archivo);
}

/* First fit debe saltar huecos pequenos y elegir el primer tramo suficiente. */
static void probar_first_fit_y_limites(void) {
    Disco disco = {0};
    Archivo archivo = {0};
    size_t bloque = SIZE_MAX;
    size_t accesos = 0;
    assert(disco_inicializar(&disco, 1, 128));
    assert(disco.cantidad_bloques == 8);
    assert(disco_ocupar_bloque(&disco, 1));
    assert(disco_ocupar_bloque(&disco, 4));
    assert(contigua_fragmentacion_externa_bloques(&disco) == 3);

    assert(contigua_crear(&disco, &archivo, 1, 256));
    assert(archivo.cantidad_bloques_datos == 2);
    assert(archivo.bloques_datos[0] == 2);
    assert(archivo.bloques_datos[1] == 3);
    assert(disco.bloques_libres == 4);
    assert(contigua_fragmentacion_externa_bloques(&disco) == 1);

    /* Revisar todas las posiciones, incluidos ambos lados de cada limite. */
    for (uint64_t posicion = 0; posicion < 256; ++posicion) {
        assert(contigua_acceder(&disco, &archivo, posicion, &bloque, &accesos));
        assert(bloque == 2 + posicion / 128 && accesos == 1);
    }
    assert(!contigua_acceder(&disco, &archivo, 256, &bloque, &accesos));
    assert(!contigua_acceder(&disco, &archivo, 0, NULL, &accesos));
    assert(!contigua_acceder(&disco, &archivo, 0, &bloque, NULL));

    assert(contigua_eliminar(&disco, &archivo));
    assert(disco_liberar_bloque(&disco, 1));
    assert(disco_liberar_bloque(&disco, 4));
    assert(disco.bloques_libres == disco.cantidad_bloques);
    assert(contigua_fragmentacion_externa_bloques(&disco) == 0);
    disco_destruir(&disco);
}

/* Un fallo al validar el ultimo bloque no debe liberar los anteriores. */
static void comprobar_eliminacion_rechazada(Disco *disco, Archivo *archivo) {
    bool estados[8];
    assert(disco->cantidad_bloques == 8);
    size_t libres = disco->bloques_libres;
    size_t *datos = archivo->bloques_datos;
    uint64_t id = archivo->id;
    size_t cantidad = archivo->cantidad_bloques_datos;
    for (size_t i = 0; i < 8; ++i) {
        estados[i] = disco->ocupados[i];
    }
    assert(!contigua_eliminar(disco, archivo));
    assert(disco->bloques_libres == libres);
    assert(archivo->bloques_datos == datos && archivo->id == id);
    assert(archivo->cantidad_bloques_datos == cantidad);
    for (size_t i = 0; i < 8; ++i) {
        assert(disco->ocupados[i] == estados[i]);
    }
}

/* Alterar temporalmente los metadatos y restaurarlos despues de cada prueba. */
static void probar_eliminacion_segura(void) {
    Disco disco = {0};
    Archivo archivo = {0};
    assert(disco_inicializar(&disco, 1, 128));
    assert(contigua_crear(&disco, &archivo, 1, 384));
    assert(disco_ocupar_bloque(&disco, 4));

    archivo.bloques_datos[2] = 1; /* Duplicado. */
    comprobar_eliminacion_rechazada(&disco, &archivo);
    archivo.bloques_datos[2] = disco.cantidad_bloques; /* Fuera del disco. */
    comprobar_eliminacion_rechazada(&disco, &archivo);
    archivo.bloques_datos[2] = 4; /* Ocupado, pero no consecutivo. */
    comprobar_eliminacion_rechazada(&disco, &archivo);
    archivo.bloques_datos[2] = 2;
    assert(disco_liberar_bloque(&disco, 2)); /* Consecutivo, pero libre. */
    comprobar_eliminacion_rechazada(&disco, &archivo);
    assert(disco_ocupar_bloque(&disco, 2));

    assert(contigua_eliminar(&disco, &archivo));
    assert(disco_liberar_bloque(&disco, 4));
    assert(disco.bloques_libres == disco.cantidad_bloques);
    disco_destruir(&disco);
}

/* Ejecutar todas las comprobaciones del modulo. */
int main(void) {
    probar_creacion_acceso_y_eliminacion();
    probar_fragmentacion();
    probar_parametros_invalidos();
    probar_first_fit_y_limites();
    probar_eliminacion_segura();
    puts("Pruebas de asignacion contigua superadas.");
    return 0;
}
