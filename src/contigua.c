#include "contigua.h"

#include <stddef.h>

bool contigua_crear(Disco *disco, Archivo *archivo, uint64_t id,
                   uint64_t tamano_kb) {
    if (disco == NULL || disco->ocupados == NULL ||
        disco->tamano_bloque_kb == 0 || archivo == NULL ||
        id == 0 || tamano_kb == 0) {
        return false;
    }

    /* Division con redondeo hacia arriba sin sumar y desbordar. */
    uint64_t bloques = tamano_kb / disco->tamano_bloque_kb;
    if (tamano_kb % disco->tamano_bloque_kb != 0) {
        ++bloques;
    }
    if (bloques == 0 || bloques > disco->bloques_libres ||
        bloques > disco->cantidad_bloques) {
        return false;
    }

    /* First fit: elegir el primer tramo de longitud suficiente. */
    size_t consecutivos = 0;
    size_t inicio = 0;
    bool encontrado = false;
    for (size_t i = 0; i < disco->cantidad_bloques; ++i) {
        if (disco_bloque_libre(disco, i)) {
            if (consecutivos == 0) {
                inicio = i;
            }
            ++consecutivos;
            if (consecutivos == (size_t)bloques) {
                encontrado = true;
                break;
            }
        } else {
            consecutivos = 0;
        }
    }
    if (!encontrado) {
        return false;
    }

    /* Reservar primero los metadatos, antes de modificar el disco. */
    if (!archivo_preparar(archivo, id, tamano_kb, (size_t)bloques, 0)) {
        return false;
    }

    for (size_t i = 0; i < (size_t)bloques; ++i) {
        size_t fisico = inicio + i;
        if (!disco_ocupar_bloque(disco, fisico)) {
            /* Revertir cualquier reserva parcial inesperada. */
            for (size_t j = 0; j < i; ++j) {
                disco_liberar_bloque(disco, inicio + j);
            }
            archivo_destruir(archivo);
            return false;
        }
        archivo->bloques_datos[i] = fisico;
    }
    return true;
}

bool contigua_eliminar(Disco *disco, Archivo *archivo) {
    if (disco == NULL || disco->ocupados == NULL || archivo == NULL ||
        archivo->bloques_datos == NULL || archivo->cantidad_bloques_datos == 0 ||
        archivo->cantidad_bloques_indice != 0) {
        return false;
    }

    /* Validar todo antes de liberar para no dejar eliminaciones a medias. */
    for (size_t i = 0; i < archivo->cantidad_bloques_datos; ++i) {
        size_t fisico = archivo->bloques_datos[i];
        if (fisico >= disco->cantidad_bloques || !disco->ocupados[fisico] ||
            (i > 0 && fisico != archivo->bloques_datos[i - 1] + 1)) {
            return false;
        }
    }

    for (size_t i = 0; i < archivo->cantidad_bloques_datos; ++i) {
        disco_liberar_bloque(disco, archivo->bloques_datos[i]);
    }
    archivo_destruir(archivo);
    return true;
}

bool contigua_acceder(const Disco *disco, const Archivo *archivo,
                     uint64_t posicion_kb, size_t *bloque_fisico,
                     size_t *cantidad_accesos) {
    if (disco == NULL || disco->ocupados == NULL ||
        disco->tamano_bloque_kb == 0 || archivo == NULL ||
        archivo->bloques_datos == NULL || bloque_fisico == NULL ||
        cantidad_accesos == NULL || posicion_kb >= archivo->tamano_kb) {
        return false;
    }

    uint64_t posicion_bloque = posicion_kb / disco->tamano_bloque_kb;
    if (posicion_bloque >= archivo->cantidad_bloques_datos) {
        return false;
    }
    size_t fisico = archivo->bloques_datos[(size_t)posicion_bloque];
    if (fisico >= disco->cantidad_bloques || !disco->ocupados[fisico]) {
        return false;
    }

    *bloque_fisico = fisico;
    *cantidad_accesos = 1;
    return true;
}

size_t contigua_fragmentacion_externa_bloques(const Disco *disco) {
    if (disco == NULL || disco->ocupados == NULL) {
        return 0;
    }

    size_t actual = 0;
    size_t maximo = 0;
    for (size_t i = 0; i < disco->cantidad_bloques; ++i) {
        if (disco_bloque_libre(disco, i)) {
            ++actual;
            if (actual > maximo) {
                maximo = actual;
            }
        } else {
            actual = 0;
        }
    }
    return disco->bloques_libres - maximo;
}
