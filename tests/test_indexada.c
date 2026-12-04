/*
 * TEST_INDEXADA.C - Comprueba que los indices ocupen bloques propios
 * y permitan encontrar bloques de datos que no son consecutivos.
 */

#include "archivo.h"
#include "contigua.h"
#include "disco.h"
#include "indexada.h"

/* Las pruebas ejecutan operaciones dentro de assert; no desactivarlas. */
#ifdef NDEBUG
#undef NDEBUG
#endif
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
    /* 256 direcciones: 255 de datos y una de enlace. */
    assert(indexada_crear(&disco, &archivo, 7, 300));
    assert(archivo.cantidad_bloques_datos == 300);
    assert(archivo.cantidad_bloques_indice == 2);
    assert(disco.bloques_libres == 1024 - 302);
    assert(archivo.bloques_indice[0] == 0);
    assert(archivo.bloques_indice[1] == 1);
    assert(indexada_acceder(&disco, &archivo, 299, &fisico, &accesos));
    assert(fisico == 301 && accesos == 3);
    assert(indexada_eliminar(&disco, &archivo));
    assert(disco.bloques_libres == 1024);
    disco_destruir(&disco);
}

/* Verificar fronteras de los indices, costo y espacio reservado por enlaces. */
static void probar_indices_encadenados(void) {
    Disco disco = {0};
    Archivo archivo = {0};
    size_t fisico, accesos, indice;
    assert(disco_inicializar(&disco, 1, 1));
    assert(indexada_capacidad_datos(&disco) == 255);
    assert(indexada_crear(&disco, &archivo, 1, 255));
    assert(archivo.cantidad_bloques_indice == 1);
    assert(indexada_eliminar(&disco, &archivo));
    assert(indexada_crear(&disco, &archivo, 2, 256));
    assert(archivo.cantidad_bloques_indice == 2);
    assert(indexada_eliminar(&disco, &archivo));
    /* Separar fisicamente los tres indices. */
    assert(disco_ocupar_bloque(&disco, 1));
    assert(disco_ocupar_bloque(&disco, 3));
    assert(indexada_crear(&disco, &archivo, 3, 513));
    assert(archivo.cantidad_bloques_indice == 3);
    assert(disco.bloques_libres == 1024 - 516 - 2);
    const uint64_t posiciones[] = {0, 254, 255, 509, 510, 512};
    const size_t costos[] = {2, 2, 3, 3, 4, 4};
    const size_t indices[] = {0, 0, 2, 2, 4, 4};
    for (size_t i = 0; i < sizeof posiciones / sizeof posiciones[0]; ++i) {
        assert(indexada_acceder_detalle(&disco, &archivo, posiciones[i],
                                        &fisico, &accesos, &indice));
        assert(indice == indices[i] && accesos == costos[i]);
        assert(fisico == archivo.bloques_datos[posiciones[i]]);
    }
    /* Un indice anterior libre rompe la cadena aunque el destino exista. */
    assert(disco_liberar_bloque(&disco, 2));
    assert(!indexada_acceder(&disco, &archivo, 512, &fisico, &accesos));
    assert(disco_ocupar_bloque(&disco, 2));
    assert(indexada_eliminar(&disco, &archivo));
    assert(disco_liberar_bloque(&disco, 1));
    assert(disco_liberar_bloque(&disco, 3));
    assert(disco.bloques_libres == 1024);
    /* 257 libres: 256 datos caben pero faltan dos indices. */
    for (size_t i = 0; i < 767; ++i) {
        assert(disco_ocupar_bloque(&disco, i));
    }
    assert(!indexada_crear(&disco, &archivo, 4, 256));
    assert(archivo.id == 0 && disco.bloques_libres == 257);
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

/* Una ficha alterada debe rechazarse sin liberar ningun bloque. */
static void probar_eliminacion_invalida(void) {
    Disco disco = {0};
    Archivo archivo = {0};
    assert(disco_inicializar(&disco, 1, 1));
    assert(indexada_crear(&disco, &archivo, 1, 300));
    size_t libres = disco.bloques_libres;
    size_t primero = archivo.bloques_datos[0];
    size_t segundo = archivo.bloques_datos[1];
    size_t indice = archivo.bloques_indice[1];

    /* Repetido entre datos, entre indices y entre ambos grupos. */
    archivo.bloques_datos[1] = primero;
    assert(!indexada_eliminar(&disco, &archivo));
    archivo.bloques_datos[1] = segundo;
    archivo.bloques_indice[1] = archivo.bloques_indice[0];
    assert(!indexada_eliminar(&disco, &archivo));
    archivo.bloques_indice[1] = indice;
    archivo.bloques_datos[0] = indice;
    assert(!indexada_eliminar(&disco, &archivo));

    /* Fuera del disco, libre y desordenado. */
    archivo.bloques_datos[0] = disco.cantidad_bloques;
    assert(!indexada_eliminar(&disco, &archivo));
    archivo.bloques_datos[0] = disco.cantidad_bloques - 1;
    assert(!indexada_eliminar(&disco, &archivo));
    archivo.bloques_datos[0] = segundo;
    archivo.bloques_datos[1] = primero;
    assert(!indexada_eliminar(&disco, &archivo));
    archivo.bloques_datos[0] = primero;
    archivo.bloques_datos[1] = segundo;

    assert(archivo.id == 1 && disco.bloques_libres == libres);
    for (size_t i = 0; i < disco.cantidad_bloques; ++i) {
        assert(disco.ocupados[i] == (i < 302));
    }
    assert(indexada_eliminar(&disco, &archivo));
    assert(disco.bloques_libres == disco.cantidad_bloques);
    disco_destruir(&disco);
}

/* Comprobar una eliminacion con muchos bloques de datos e indice. */
static void probar_archivo_grande(void) {
    Disco disco = {0};
    Archivo archivo = {0};
    assert(disco_inicializar(&disco, 128, 1));
    assert(indexada_crear(&disco, &archivo, 1, 100000));
    assert(archivo.cantidad_bloques_datos == 100000);
    assert(archivo.cantidad_bloques_indice == 393);
    assert(indexada_eliminar(&disco, &archivo));
    assert(disco.bloques_libres == disco.cantidad_bloques);
    disco_destruir(&disco);
}

/* Ejecutar todas las comprobaciones del modulo. */
int main(void) {
    probar_bloque_indice_y_accesos();
    probar_varios_bloques_indice();
    probar_indices_encadenados();
    probar_fragmentacion_y_reutilizacion();
    probar_errores_y_estado_inmutable();
    probar_eliminacion_invalida();
    probar_archivo_grande();
    puts("Pruebas de asignacion indexada superadas.");
    return 0;
}
