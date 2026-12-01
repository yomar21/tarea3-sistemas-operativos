/*
 * ARCHIVO.C - La ficha de cada archivo virtual.
 * Aqui solo reservamos memoria para recordar QUE bloques usa un archivo.
 * Los bloques reales se ocupan en contigua.c, enlazada.c o indexada.c.
 * Si se agrega un dato nuevo a Archivo, revisar tambien archivo.h.
 */

#include "archivo.h"

#include <stdlib.h>

bool archivo_preparar(Archivo *archivo, uint64_t id, uint64_t tamano_kb,
                     size_t cantidad_datos, size_t cantidad_indices) {
    /* No sobrescribir un archivo que ya tiene memoria asignada. */
    if (archivo == NULL || archivo->id != 0 || archivo->tamano_kb != 0 ||
        archivo->bloques_datos != NULL || archivo->bloques_indice != NULL ||
        archivo->cantidad_bloques_datos != 0 ||
        archivo->cantidad_bloques_indice != 0 ||
        id == 0 || tamano_kb == 0 || cantidad_datos == 0 ||
        cantidad_datos > SIZE_MAX / sizeof(size_t) ||
        cantidad_indices > SIZE_MAX / sizeof(size_t)) {
        return false;
    }

    /* Crear la lista donde guardaremos los numeros de bloques de datos. */
    size_t *datos = malloc(cantidad_datos * sizeof *datos);
    if (datos == NULL) {
        return false;
    }

    /* Solo la estrategia indexada necesitara otra lista. */
    size_t *indices = NULL;
    if (cantidad_indices > 0) {
        indices = malloc(cantidad_indices * sizeof *indices);
        if (indices == NULL) {
            free(datos);
            return false;
        }
    }

    /* SIZE_MAX indica: esta posicion todavia no tiene bloque. */
    for (size_t i = 0; i < cantidad_datos; ++i) {
        datos[i] = SIZE_MAX;
    }
    for (size_t i = 0; i < cantidad_indices; ++i) {
        indices[i] = SIZE_MAX;
    }

    /* La ficha queda lista, pero el disco todavia no se ha ocupado. */
    *archivo = (Archivo){
        .id = id,
        .tamano_kb = tamano_kb,
        .cantidad_bloques_datos = cantidad_datos,
        .bloques_datos = datos,
        .cantidad_bloques_indice = cantidad_indices,
        .bloques_indice = indices
    };
    return true;
}

/* Borrar la ficha NO libera por si solo los bloques del disco. */
void archivo_destruir(Archivo *archivo) {
    if (archivo != NULL) {
        free(archivo->bloques_datos);
        free(archivo->bloques_indice);
        *archivo = (Archivo){0};
    }
}
