#include "archivo.h"

#include <stdlib.h>

bool archivo_preparar(Archivo *archivo, uint64_t id, uint64_t tamano_kb,
                     size_t cantidad_datos, size_t cantidad_indices) {
    if (archivo == NULL || archivo->id != 0 || archivo->tamano_kb != 0 ||
        archivo->bloques_datos != NULL || archivo->bloques_indice != NULL ||
        archivo->cantidad_bloques_datos != 0 ||
        archivo->cantidad_bloques_indice != 0 ||
        id == 0 || tamano_kb == 0 || cantidad_datos == 0 ||
        cantidad_datos > SIZE_MAX / sizeof(size_t) ||
        cantidad_indices > SIZE_MAX / sizeof(size_t)) {
        return false;
    }

    size_t *datos = malloc(cantidad_datos * sizeof *datos);
    if (datos == NULL) {
        return false;
    }

    size_t *indices = NULL;
    if (cantidad_indices > 0) {
        indices = malloc(cantidad_indices * sizeof *indices);
        if (indices == NULL) {
            free(datos);
            return false;
        }
    }

    for (size_t i = 0; i < cantidad_datos; ++i) {
        datos[i] = SIZE_MAX;
    }
    for (size_t i = 0; i < cantidad_indices; ++i) {
        indices[i] = SIZE_MAX;
    }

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

void archivo_destruir(Archivo *archivo) {
    if (archivo != NULL) {
        free(archivo->bloques_datos);
        free(archivo->bloques_indice);
        *archivo = (Archivo){0};
    }
}
