/*
 * TEST_INDEXADA.C - Comprueba que los indices ocupen bloques propios
 * y permitan encontrar bloques de datos que no son consecutivos.
 */

#include "archivo.h"
#include "contigua.h"
#include "disco.h"
#include "indexada.h"

#include <assert.h>
#include <stdio.h>

/* Revisa que se reserve un bloque indice ademas de los datos. */
static void probar_bloque_indice_y_accesos(void) {
    Disco disco = {0};
    Archivo archivo = {0};
    size_t fisico = SIZE_MAX;
    size_t accesos = 0;

    assert(disco_inicializar(&disco, 1, 4));
    assert(indexada_crear(&disco, &archivo, 1, 9));
    assert(archivo.cantidad_bloques_indice == 1);
    assert(archivo.cantidad_bloques_datos == 3);
    assert(archivo.bloques_indice[0] == 0);
    assert(archivo.bloques_datos[0] == 1);
    assert(disco.bloques_libres == 252);
    assert(indexada_acceder(&disco, &archivo, 0, &fisico, &accesos));
    assert(fisico == 1 && accesos == 2);
    assert(indexada_acceder(&disco, &archivo, 8, &fisico, &accesos));
    assert(fisico == 3 && accesos == 2);
    assert(!indexada_acceder(&disco, &archivo, 9, &fisico, &accesos));
    assert(indexada_eliminar(&disco, &archivo));
    assert(disco.bloques_libres == 256);
    assert(archivo.id == 0);
    disco_destruir(&disco);
}

/* Un archivo grande puede necesitar mas de un bloque indice. */
static void probar_varios_bloques_indice(void) {
    Disco disco = {0};
    Archivo archivo = {0};
    size_t fisico = SIZE_MAX;
    size_t accesos = 0;

    assert(disco_inicializar(&disco, 1, 1));
    /* 1024 bytes / 4 bytes por direccion = 256 direcciones por indice. */
    assert(indexada_crear(&disco, &archivo, 7, 300));
    assert(archivo.cantidad_bloques_datos == 300);
    assert(archivo.cantidad_bloques_indice == 2);
    assert(disco.bloques_libres == 1024 - 302);
    assert(archivo.bloques_indice[0] == 0);
    assert(archivo.bloques_indice[1] == 1);
    assert(indexada_acceder(&disco, &archivo, 299, &fisico, &accesos));
    assert(fisico == 301 && accesos == 2);
    assert(indexada_eliminar(&disco, &archivo));
    assert(disco.bloques_libres == 1024);
    disco_destruir(&disco);
}

/* Reutiliza espacios separados para guardar indices y datos. */
static void probar_fragmentacion_y_reutilizacion(void) {
    Disco disco = {0};
    Archivo ocupados[8] = {{0}};
    Archivo disperso = {0};

    assert(disco_inicializar(&disco, 1, 128));
    for (size_t i = 0; i < 8; ++i) {
        assert(contigua_crear(&disco, &ocupados[i], i + 1, 128));
    }
    assert(contigua_eliminar(&disco, &ocupados[1]));
    assert(contigua_eliminar(&disco, &ocupados[3]));
    assert(contigua_eliminar(&disco, &ocupados[5]));
    assert(indexada_crear(&disco, &disperso, 9, 150));
    assert(disperso.bloques_indice[0] == 1);
    assert(disperso.bloques_datos[0] == 3);
    assert(disperso.bloques_datos[1] == 5);
    assert(disco.bloques_libres == 0);
    assert(indexada_eliminar(&disco, &disperso));
    assert(indexada_crear(&disco, &disperso, 10, 150));
    assert(disperso.bloques_indice[0] == 1);
    assert(indexada_eliminar(&disco, &disperso));
    for (size_t i = 0; i < 8; ++i) {
        if (ocupados[i].id != 0) {
            assert(contigua_eliminar(&disco, &ocupados[i]));
        }
    }
    assert(disco.bloques_libres == 8);
    disco_destruir(&disco);
}

/* Los errores deben dejar el disco exactamente como estaba. */
static void probar_errores_y_estado_inmutable(void) {
    Disco disco = {0};
    Archivo archivo = {0};
    Archivo otro = {0};
    size_t fisico = SIZE_MAX;
    size_t accesos = 0;
    assert(!indexada_crear(&disco, &archivo, 1, 1));
    assert(disco_inicializar(&disco, 1, 256));
    assert(!indexada_crear(&disco, &archivo, 0, 1));
    assert(!indexada_crear(&disco, &archivo, 1, 0));
    assert(!indexada_crear(&disco, &archivo, 1, UINT64_MAX));
    assert(disco.bloques_libres == 4);
    assert(indexada_crear(&disco, &archivo, 1, 1));
    assert(disco.bloques_libres == 2);
    assert(!indexada_crear(&disco, &archivo, 2, 1));
    assert(indexada_crear(&disco, &otro, 2, 1));
    assert(disco.bloques_libres == 0);
    assert(!indexada_crear(&disco, &otro, 3, 1));
    assert(!indexada_acceder(&disco, &otro, 1, &fisico, &accesos));
    assert(!indexada_acceder(&disco, &otro, 0, NULL, &accesos));
    assert(!indexada_eliminar(NULL, &otro));
    assert(indexada_eliminar(&disco, &otro));
    assert(indexada_eliminar(&disco, &archivo));
    assert(!indexada_eliminar(&disco, &archivo));
    assert(disco.bloques_libres == 4);
    disco_destruir(&disco);
}

/* Ejecutar todas las comprobaciones del modulo. */
int main(void) {
    probar_bloque_indice_y_accesos();
    probar_varios_bloques_indice();
    probar_fragmentacion_y_reutilizacion();
    probar_errores_y_estado_inmutable();
    puts("Pruebas de asignacion indexada superadas.");
    return 0;
}
