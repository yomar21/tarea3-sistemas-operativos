/*
 * INDEXADA.C - Algunas casillas son el "indice" del archivo.
 * El indice sirve para encontrar los bloques de datos, aunque esten
 * separados. Reservamos espacio real del disco tambien para el indice.
 */

#include "indexada.h"

#include <stddef.h>

#define BYTES_POR_KB UINT64_C(1024)

/* Division entera redondeada hacia arriba, evitando sumas desbordadas. */
/* Redondear hacia arriba: si sobra un poquito, hace falta otro bloque. */
static uint64_t techo_division(uint64_t numerador, uint64_t divisor) {
    return numerador / divisor + (numerador % divisor != 0);
}

/* Una direccion por indice queda reservada para el enlace de la cadena. */
uint64_t indexada_capacidad_datos(const Disco *disco) {
    if (disco == NULL || disco->tamano_bloque_kb == 0 ||
        disco->tamano_bloque_kb > UINT64_MAX / BYTES_POR_KB) {
        return 0;
    }
    uint64_t direcciones = disco->tamano_bloque_kb * BYTES_POR_KB /
                          INDEXADA_BYTES_PUNTERO;
    return direcciones > 1 ? direcciones - 1 : 0;
}

/* Calcular cuantos bloques seran datos y cuantos seran indices. */
static bool calcular_cantidades(const Disco *disco, uint64_t tamano_kb,
                               size_t *datos, size_t *indices) {
    if (disco == NULL || disco->ocupados == NULL || datos == NULL ||
        indices == NULL || disco->tamano_bloque_kb == 0 || tamano_kb == 0 ||
        disco->tamano_bloque_kb > UINT64_MAX / BYTES_POR_KB) {
        return false;
    }

    /* 4 KB: 1024 direcciones, 1023 para datos y una para el enlace. */
    uint64_t punteros_por_indice = indexada_capacidad_datos(disco);
    if (punteros_por_indice == 0) {
        return false;
    }

    uint64_t cant_datos = techo_division(tamano_kb, disco->tamano_bloque_kb);
    uint64_t cant_indices = techo_division(cant_datos, punteros_por_indice);

    /* La suma se comprueba mediante resta para no desbordar. */
    if (cant_datos == 0 || cant_datos > disco->bloques_libres ||
        cant_datos > disco->cantidad_bloques ||
        cant_indices > disco->bloques_libres - cant_datos ||
        cant_datos > SIZE_MAX / sizeof(size_t) ||
        cant_indices > SIZE_MAX / sizeof(size_t)) {
        return false;
    }
    *datos = (size_t)cant_datos;
    *indices = (size_t)cant_indices;
    return true;
}

/* Guardar primero los bloques indice y luego los de datos, siempre en
 * orden fisico creciente (invariante que utiliza indexada_eliminar). */
bool indexada_crear(Disco *disco, Archivo *archivo, uint64_t id,
                    uint64_t tamano_kb) {
    if (archivo == NULL || id == 0) {
        return false;
    }
    size_t datos = 0;
    size_t indices = 0;
    if (!calcular_cantidades(disco, tamano_kb, &datos, &indices) ||
        !archivo_preparar(archivo, id, tamano_kb, datos, indices)) {
        return false;
    }

    /* Estos contadores permiten deshacer una asignacion si algo falla. */
    size_t reservados_indices = 0;
    size_t reservados_datos = 0;
    for (size_t fisico = 0; fisico < disco->cantidad_bloques; ++fisico) {
        if (!disco_bloque_libre(disco, fisico)) {
            continue;
        }
        if (!disco_ocupar_bloque(disco, fisico)) {
            break;
        }
        if (reservados_indices < indices) {
            archivo->bloques_indice[reservados_indices++] = fisico;
        } else {
            archivo->bloques_datos[reservados_datos++] = fisico;
        }
        if (reservados_indices == indices && reservados_datos == datos) {
            return true;
        }
    }

    /* Revertir reservas parciales si aparece un fallo inesperado. */
    for (size_t i = 0; i < reservados_indices; ++i) {
        disco_liberar_bloque(disco, archivo->bloques_indice[i]);
    }
    for (size_t i = 0; i < reservados_datos; ++i) {
        disco_liberar_bloque(disco, archivo->bloques_datos[i]);
    }
    archivo_destruir(archivo);
    return false;
}

/* Liberamos tanto los bloques de datos como los que se usaron de indice. */
bool indexada_eliminar(Disco *disco, Archivo *archivo) {
    if (disco == NULL || disco->ocupados == NULL || archivo == NULL ||
        archivo->bloques_datos == NULL || archivo->bloques_indice == NULL ||
        archivo->cantidad_bloques_datos == 0 ||
        archivo->cantidad_bloques_indice == 0) {
        return false;
    }

    /* La cantidad total de bloques no puede superar los ocupados. */
    if (disco->bloques_libres > disco->cantidad_bloques) {
        return false;
    }
    size_t ocupados = disco->cantidad_bloques - disco->bloques_libres;
    if (archivo->cantidad_bloques_indice > ocupados ||
        archivo->cantidad_bloques_datos > ocupados - archivo->cantidad_bloques_indice) {
        return false;
    }

    /* La creacion recorre el disco en orden creciente, primero indices y
     * luego datos. Validar ese orden detecta repetidos en ambos grupos
     * sin ciclos anidados ni memoria adicional. No liberar hasta validar todo. */
    size_t anterior = 0;
    bool hay_anterior = false;
    for (size_t grupo = 0; grupo < 2; ++grupo) {
        const size_t *bloques = grupo == 0 ? archivo->bloques_indice : archivo->bloques_datos;
        size_t cantidad = grupo == 0 ? archivo->cantidad_bloques_indice :
                                        archivo->cantidad_bloques_datos;
        for (size_t i = 0; i < cantidad; ++i) {
            size_t fisico = bloques[i];
            if (fisico >= disco->cantidad_bloques || !disco->ocupados[fisico] ||
                (hay_anterior && fisico <= anterior)) {
                return false;
            }
            anterior = fisico;
            hay_anterior = true;
        }
    }

    for (size_t i = 0; i < archivo->cantidad_bloques_indice; ++i) {
        disco_liberar_bloque(disco, archivo->bloques_indice[i]);
    }
    for (size_t i = 0; i < archivo->cantidad_bloques_datos; ++i) {
        disco_liberar_bloque(disco, archivo->bloques_datos[i]);
    }
    archivo_destruir(archivo);
    return true;
}

/* Recorrer la cadena de indices y consultar el bloque de datos. */
bool indexada_acceder_detalle(const Disco *disco, const Archivo *archivo,
                              uint64_t posicion_kb, size_t *bloque_fisico,
                              size_t *cantidad_accesos, size_t *bloque_indice) {
    if (disco == NULL || disco->ocupados == NULL ||
        disco->tamano_bloque_kb == 0 ||
        disco->tamano_bloque_kb > UINT64_MAX / BYTES_POR_KB ||
        archivo == NULL || archivo->bloques_indice == NULL ||
        archivo->bloques_datos == NULL || archivo->cantidad_bloques_indice == 0 ||
        archivo->cantidad_bloques_datos == 0 ||
        bloque_fisico == NULL || cantidad_accesos == NULL ||
        posicion_kb >= archivo->tamano_kb) {
        return false;
    }
    uint64_t capacidad_indice = indexada_capacidad_datos(disco);
    if (capacidad_indice == 0) {
        return false;
    }
    /* Pasar de KB del archivo a numero de bloque de datos. */
    uint64_t dato = posicion_kb / disco->tamano_bloque_kb;
    uint64_t indice = dato / capacidad_indice;
    if (dato >= archivo->cantidad_bloques_datos ||
        indice >= archivo->cantidad_bloques_indice) {
        return false;
    }
    /* La lista representa los enlaces simulados, no un atajo en disco. */
    if (indice > SIZE_MAX - 2) {
        return false;
    }
    size_t ultimo_indice = 0;
    for (size_t i = 0; i <= (size_t)indice; ++i) {
        size_t fisico = archivo->bloques_indice[i];
        if (fisico >= disco->cantidad_bloques || !disco->ocupados[fisico] ||
            (i > 0 && fisico <= ultimo_indice)) {
            return false;
        }
        ultimo_indice = fisico;
    }
    size_t bloque_dato = archivo->bloques_datos[(size_t)dato];
    if (bloque_dato >= disco->cantidad_bloques ||
        !disco->ocupados[bloque_dato] || bloque_dato <= ultimo_indice) {
        return false;
    }
    *bloque_fisico = bloque_dato;
    *cantidad_accesos = (size_t)indice + 2;
    if (bloque_indice != NULL) {
        *bloque_indice = ultimo_indice;
    }
    return true;
}

/* Mantener la interfaz original para consultas que no necesitan el detalle. */
bool indexada_acceder(const Disco *disco, const Archivo *archivo,
                      uint64_t posicion_kb, size_t *bloque_fisico,
                      size_t *cantidad_accesos) {
    return indexada_acceder_detalle(disco, archivo, posicion_kb, bloque_fisico,
                                  cantidad_accesos, NULL);
}
