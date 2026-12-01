/*
 * ENLAZADA.H - Funciones para guardar archivos en bloques separados.
 * El orden se conserva en la lista de bloques del Archivo.
 */

#ifndef ENLAZADA_H
#define ENLAZADA_H

#include "archivo.h"
#include "disco.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * Simulacion de asignacion enlazada con punteros de 4 bytes por bloque.
 * Cada bloque de datos puede almacenar (tamano_bloque_kb * 1024 - 4) bytes
 * del archivo; los 4 restantes se reservan para el puntero al siguiente.
 *
 * La cadena se representa mediante archivo->bloques_datos en orden logico:
 * el sucesor de bloques_datos[i] es bloques_datos[i + 1], y el ultimo
 * apunta al final de la cadena. No se escriben datos reales en disco.
 */
#define ENLAZADA_BYTES_PUNTERO UINT64_C(4)

/*
 * Ocupa los primeros bloques libres disponibles (no tienen que ser vecinos).
 * Archivo debe comenzar en cero: Archivo archivo = {0};
 * No deja reservas parciales cuando falla.
 */
bool enlazada_crear(Disco *disco, Archivo *archivo, uint64_t id,
                    uint64_t tamano_kb);

/* Devuelve todos los bloques al disco y destruye los metadatos del archivo. */
bool enlazada_eliminar(Disco *disco, Archivo *archivo);

/*
 * Localiza el bloque fisico para una posicion logica en KB (base cero).
 * Cuenta un acceso por bloque de la cadena visitado, incluido el destino.
 */
bool enlazada_acceder(const Disco *disco, const Archivo *archivo,
                      uint64_t posicion_kb, size_t *bloque_fisico,
                      size_t *cantidad_accesos);

#endif
