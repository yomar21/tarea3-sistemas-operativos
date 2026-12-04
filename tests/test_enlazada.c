/*
 * TEST_ENLAZADA.C - Comprueba los punteros simulados, los accesos
 * por recorrido de cadena y la reutilizacion de huecos del disco.
 */

#include "archivo.h"
#include "contigua.h"
#include "disco.h"
#include "enlazada.h"

/* Las pruebas ejecutan operaciones dentro de assert; no desactivarlas. */
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>

/* Cuenta el espacio perdido en punteros y los saltos al consultar. */
static void probar_punteros_y_accesos(void) {
    Disco disco = {0};
    Archivo archivo = {0};
    size_t fisico = SIZE_MAX;
    size_t accesos = 0;

    assert(disco_inicializar(&disco, 1, 4));
    /* Un bloque de 4 KB solo contiene 4092 bytes de datos. */
    assert(enlazada_crear(&disco, &archivo, 1, 9));
    assert(archivo.cantidad_bloques_datos == 3);
    assert(archivo.cantidad_bloques_indice == 0);
    assert(disco.bloques_libres == 253);
    assert(enlazada_acceder(&disco, &archivo, 0, &fisico, &accesos));
    assert(fisico == 0 && accesos == 1);
    assert(enlazada_acceder(&disco, &archivo, 4, &fisico, &accesos));
    assert(fisico == 1 && accesos == 2);
    assert(enlazada_acceder(&disco, &archivo, 8, &fisico, &accesos));
    assert(fisico == 2 && accesos == 3);
    assert(!enlazada_acceder(&disco, &archivo, 9, &fisico, &accesos));
    assert(enlazada_eliminar(&disco, &archivo));
    assert(archivo.id == 0 && archivo.bloques_datos == NULL);
    assert(disco.bloques_libres == 256);
    disco_destruir(&disco);
}

/* Usa huecos separados y revisa que puedan reutilizarse. */
static void probar_bloques_no_consecutivos_y_reutilizacion(void) {
    Disco disco = {0};
    Archivo ocupados[4] = {{0}};
    Archivo disperso = {0};
    size_t fisico = SIZE_MAX;
    size_t accesos = 0;

    assert(disco_inicializar(&disco, 1, 256));
    for (size_t i = 0; i < 4; ++i) {
        assert(contigua_crear(&disco, &ocupados[i], i + 1, 256));
    }
    assert(contigua_eliminar(&disco, &ocupados[1]));
    assert(contigua_eliminar(&disco, &ocupados[3]));

    /* No existe una pareja contigua, pero dos libres bastan para enlazada. */
    assert(enlazada_crear(&disco, &disperso, 5, 300));
    assert(disperso.cantidad_bloques_datos == 2);
    assert(disperso.bloques_datos[0] == 1);
    assert(disperso.bloques_datos[1] == 3);
    assert(enlazada_acceder(&disco, &disperso, 299, &fisico, &accesos));
    assert(fisico == 3 && accesos == 2);
    assert(enlazada_eliminar(&disco, &disperso));
    assert(disco.bloques_libres == 2);
    assert(enlazada_crear(&disco, &disperso, 6, 300));
    assert(disperso.bloques_datos[0] == 1 && disperso.bloques_datos[1] == 3);

    assert(enlazada_eliminar(&disco, &disperso));
    assert(contigua_eliminar(&disco, &ocupados[0]));
    assert(contigua_eliminar(&disco, &ocupados[2]));
    assert(disco.bloques_libres == disco.cantidad_bloques);
    disco_destruir(&disco);
}

/* Comprueba limites, errores y falta de capacidad. */
static void probar_limites_y_fallos(void) {
    Disco disco = {0};
    Archivo archivo = {0};
    Archivo segundo = {0};
    assert(!enlazada_crear(&disco, &archivo, 1, 1));
    assert(disco_inicializar(&disco, 1, 1));
    assert(!enlazada_crear(&disco, &archivo, 0, 1));
    assert(!enlazada_crear(&disco, &archivo, 1, 0));
    assert(!enlazada_crear(&disco, &archivo, 1, UINT64_MAX));
    assert(!enlazada_crear(&disco, &archivo, 1, 1024));
    assert(disco.bloques_libres == 1024);
    assert(enlazada_crear(&disco, &archivo, 1, 1));
    assert(archivo.cantidad_bloques_datos == 2);
    assert(!enlazada_crear(&disco, &archivo, 3, 1));
    assert(!enlazada_eliminar(NULL, &archivo));
    assert(!enlazada_acceder(&disco, &archivo, 1, NULL, NULL));
    assert(enlazada_crear(&disco, &segundo, 2, 1018));
    assert(disco.bloques_libres == 0);
    assert(!enlazada_crear(&disco, &segundo, 3, 1));
    assert(enlazada_eliminar(&disco, &archivo));
    assert(enlazada_eliminar(&disco, &segundo));
    assert(!enlazada_eliminar(&disco, &archivo));
    assert(disco.bloques_libres == 1024);
    disco_destruir(&disco);
}

/* Una validacion fallida no debe liberar bloques ni destruir el archivo. */
static void comprobar_eliminacion_rechazada(Disco *disco, Archivo *archivo) {
    size_t libres = disco->bloques_libres;
    size_t *datos = archivo->bloques_datos;
    assert(!enlazada_eliminar(disco, archivo));
    assert(disco->bloques_libres == libres);
    assert(archivo->id == 1 && archivo->bloques_datos == datos);
    assert(disco->ocupados[0] && disco->ocupados[1] && disco->ocupados[2]);
}

/* Probar duplicados, posiciones invalidas y cadenas en otro orden fisico. */
static void probar_validacion_de_cadena(void) {
    Disco disco = {0};
    Archivo archivo = {0};
    size_t fisico = SIZE_MAX;
    size_t accesos = 0;
    assert(disco_inicializar(&disco, 1, 4));
    assert(enlazada_crear(&disco, &archivo, 1, 9));
    assert(archivo.cantidad_bloques_datos == 3);

    archivo.bloques_datos[1] = 0; /* Duplicado vecino. */
    comprobar_eliminacion_rechazada(&disco, &archivo);
    archivo.bloques_datos[1] = 1;
    archivo.bloques_datos[2] = 0; /* Duplicado no vecino. */
    comprobar_eliminacion_rechazada(&disco, &archivo);
    archivo.bloques_datos[2] = disco.cantidad_bloques;
    comprobar_eliminacion_rechazada(&disco, &archivo);
    archivo.bloques_datos[2] = 3; /* Bloque libre. */
    comprobar_eliminacion_rechazada(&disco, &archivo);
    assert(disco_bloque_libre(&disco, 3));
    archivo.bloques_datos[2] = 2;
    archivo.cantidad_bloques_datos = 4; /* Cantidad mayor a los ocupados. */
    comprobar_eliminacion_rechazada(&disco, &archivo);
    archivo.cantidad_bloques_datos = 3;

    /* La cadena [2, 0, 1] es valida aunque no este ordenada fisicamente. */
    archivo.bloques_datos[0] = 2;
    archivo.bloques_datos[1] = 0;
    archivo.bloques_datos[2] = 1;
    assert(enlazada_acceder(&disco, &archivo, 4, &fisico, &accesos));
    assert(fisico == 0 && accesos == 2);
    assert(enlazada_acceder(&disco, &archivo, 8, &fisico, &accesos));
    assert(fisico == 1 && accesos == 3);
    assert(enlazada_eliminar(&disco, &archivo));
    assert(disco.bloques_libres == disco.cantidad_bloques);
    assert(archivo.id == 0 && archivo.bloques_datos == NULL);
    disco_destruir(&disco);
}

/* Un archivo grande permite comprobar el recorrido lineal habitual. */
static void probar_archivo_grande(void) {
    Disco disco = {0};
    Archivo archivo = {0};
    size_t fisico = SIZE_MAX;
    size_t accesos = 0;
    assert(disco_inicializar(&disco, 128, 1));
    assert(enlazada_crear(&disco, &archivo, 1, 100000));
    /* ceil(100000 * 1024 / 1020) = 100393 bloques. */
    assert(archivo.cantidad_bloques_datos == 100393);
    assert(enlazada_acceder(&disco, &archivo, 99999, &fisico, &accesos));
    assert(accesos == 100392 && fisico == 100391);
    assert(enlazada_eliminar(&disco, &archivo));
    assert(disco.bloques_libres == disco.cantidad_bloques);
    disco_destruir(&disco);
}

/* Ejecutar todas las comprobaciones del modulo. */
int main(void) {
    probar_punteros_y_accesos();
    probar_bloques_no_consecutivos_y_reutilizacion();
    probar_limites_y_fallos();
    probar_validacion_de_cadena();
    probar_archivo_grande();
    puts("Pruebas de asignacion enlazada superadas.");
    return 0;
}
