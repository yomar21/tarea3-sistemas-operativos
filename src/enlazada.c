/*
 * ENLAZADA.C - Un archivo puede ocupar casillas separadas.
 * La lista de bloques recuerda el orden de la cadena: [2, 9, 5]
 * significa que despues del bloque 2 viene el 9 y luego el 5.
 * Cada bloque reserva 4 bytes para el puntero al siguiente.
 */

#include "enlazada.h"

#include <stddef.h>

#define BYTES_POR_KB UINT64_C(1024)

/* Evita desbordamientos al convertir KB a bytes. */
/* Calcular espacio util: a cada bloque le quitamos 4 bytes del puntero. */
static bool calcular_bloques(const Disco *disco, uint64_t tamano_kb,
                             size_t *necesarios, uint64_t *bytes_utiles) {
    if (disco == NULL || disco->ocupados == NULL || necesarios == NULL ||
        bytes_utiles == NULL || disco->tamano_bloque_kb == 0 ||
        disco->tamano_bloque_kb > UINT64_MAX / BYTES_POR_KB ||
        tamano_kb == 0 || tamano_kb > UINT64_MAX / BYTES_POR_KB) {
        return false;
    }

    uint64_t capacidad = disco->tamano_bloque_kb * BYTES_POR_KB;
    if (capacidad <= ENLAZADA_BYTES_PUNTERO) {
        return false;
    }
    uint64_t utiles = capacidad - ENLAZADA_BYTES_PUNTERO;
    /* Un bloque de 4096 bytes guarda 4092 bytes de datos y 4 de puntero. */
    uint64_t bytes_archivo = tamano_kb * BYTES_POR_KB;
    uint64_t bloques = bytes_archivo / utiles;
    if (bytes_archivo % utiles != 0) {
        ++bloques;
    }
    if (bloques == 0 || bloques > disco->cantidad_bloques ||
        bloques > disco->bloques_libres) {
        return false;
    }
    *necesarios = (size_t)bloques;
    *bytes_utiles = utiles;
    return true;
}

/* Elegimos los primeros bloques libres, aunque esten lejos entre si. */
bool enlazada_crear(Disco *disco, Archivo *archivo, uint64_t id,
                    uint64_t tamano_kb) {
    if (archivo == NULL || id == 0) {
        return false;
    }

    size_t cantidad = 0;
    uint64_t bytes_utiles = 0;
    if (!calcular_bloques(disco, tamano_kb, &cantidad, &bytes_utiles)) {
        return false;
    }
    (void)bytes_utiles;

    /* Antes de ocupar el disco se reservan todos los metadatos. */
    if (!archivo_preparar(archivo, id, tamano_kb, cantidad, 0)) {
        return false;
    }

    /* La lista del archivo guarda el orden de la cadena que estamos armando. */
    size_t asignados = 0;
    for (size_t fisico = 0; fisico < disco->cantidad_bloques &&
                             asignados < cantidad; ++fisico) {
        if (!disco_bloque_libre(disco, fisico)) {
            continue;
        }
        if (!disco_ocupar_bloque(disco, fisico)) {
            break;
        }
        archivo->bloques_datos[asignados++] = fisico;
    }

    if (asignados != cantidad) {
        /* Revertir la reserva ante cualquier fallo inesperado. */
        for (size_t i = 0; i < asignados; ++i) {
            disco_liberar_bloque(disco, archivo->bloques_datos[i]);
        }
        archivo_destruir(archivo);
        return false;
    }
    return true;
}

/* Revisamos toda la cadena para no liberar dos veces un mismo bloque. */
bool enlazada_eliminar(Disco *disco, Archivo *archivo) {
    if (disco == NULL || disco->ocupados == NULL || archivo == NULL ||
        archivo->bloques_datos == NULL || archivo->cantidad_bloques_datos == 0 ||
        archivo->cantidad_bloques_indice != 0) {
        return false;
    }

    /* La cantidad de bloques no puede superar los que estan ocupados. */
    if (disco->bloques_libres > disco->cantidad_bloques ||
        archivo->cantidad_bloques_datos >
            disco->cantidad_bloques - disco->bloques_libres) {
        return false;
    }

    /* La creacion recorre el disco en orden creciente. En ese caso basta
     * revisar las posiciones vecinas para detectar bloques repetidos. */
    bool ordenada = true;
    for (size_t i = 0; i < archivo->cantidad_bloques_datos; ++i) {
        size_t fisico = archivo->bloques_datos[i];
        if (fisico >= disco->cantidad_bloques || !disco->ocupados[fisico]) {
            return false;
        }
        if (i > 0) {
            if (fisico == archivo->bloques_datos[i - 1]) {
                return false;
            }
            if (fisico < archivo->bloques_datos[i - 1]) {
                ordenada = false;
            }
        }
    }

    /* Una cadena enlazada tambien puede tener posiciones desordenadas.
     * En ese caso revisar todos los pares, sin cambiar su orden logico. */
    if (!ordenada) {
        for (size_t i = 1; i < archivo->cantidad_bloques_datos; ++i) {
            for (size_t j = 0; j < i; ++j) {
                if (archivo->bloques_datos[j] == archivo->bloques_datos[i]) {
                    return false;
                }
            }
        }
    }

    /* Solo despues de validar toda la cadena se liberan los bloques. */
    for (size_t i = 0; i < archivo->cantidad_bloques_datos; ++i) {
        disco_liberar_bloque(disco, archivo->bloques_datos[i]);
    }
    archivo_destruir(archivo);
    return true;
}

/* Para llegar al bloque 4 de la cadena, hay que visitar 1, 2, 3 y 4. */
bool enlazada_acceder(const Disco *disco, const Archivo *archivo,
                      uint64_t posicion_kb, size_t *bloque_fisico,
                      size_t *cantidad_accesos) {
    if (disco == NULL || disco->ocupados == NULL || archivo == NULL ||
        archivo->bloques_datos == NULL || archivo->cantidad_bloques_datos == 0 ||
        archivo->cantidad_bloques_indice != 0 || bloque_fisico == NULL ||
        cantidad_accesos == NULL || posicion_kb >= archivo->tamano_kb ||
        posicion_kb > UINT64_MAX / BYTES_POR_KB ||
        disco->tamano_bloque_kb == 0 ||
        disco->tamano_bloque_kb > UINT64_MAX / BYTES_POR_KB) {
        return false;
    }

    uint64_t capacidad = disco->tamano_bloque_kb * BYTES_POR_KB;
    if (capacidad <= ENLAZADA_BYTES_PUNTERO) {
        return false;
    }
    uint64_t utiles = capacidad - ENLAZADA_BYTES_PUNTERO;
    uint64_t objetivo = (posicion_kb * BYTES_POR_KB) / utiles;
    if (objetivo >= archivo->cantidad_bloques_datos) {
        return false;
    }

    /* Seguimiento secuencial: la lista representa los punteros de la cadena. */
    for (size_t i = 0; i <= (size_t)objetivo; ++i) {
        size_t fisico = archivo->bloques_datos[i];
        if (fisico >= disco->cantidad_bloques || !disco->ocupados[fisico]) {
            return false;
        }
    }
    *bloque_fisico = archivo->bloques_datos[(size_t)objetivo];
    *cantidad_accesos = (size_t)objetivo + 1;
    return true;
}
