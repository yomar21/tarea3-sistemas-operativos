/*
 * INDEXADA.H - Funciones para guardar datos y bloques indice.
 * Un bloque indice tiene direcciones que llevan a bloques de datos.
 */

#ifndef INDEXADA_H
#define INDEXADA_H

#include "archivo.h"
#include "disco.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * Asignacion indexada con direcciones de 4 bytes.
 * Un bloque indice puede almacenar (tamano_bloque_kb * 1024 / 4)
 * direcciones a bloques de datos. Para archivos grandes se permiten
 * varios bloques indice independientes, referenciados desde los
 * metadatos del archivo. Cada bloque de datos utiliza toda su capacidad.
 * Los punteros y los bloques indice se simulan, no se escriben al disco.
 */
#define INDEXADA_BYTES_PUNTERO UINT64_C(4)

/*
 * Reserva primero los bloques indice y luego los bloques de datos,
 * en cualquier posicion libre. Archivo debe comenzar en cero.
 * No deja reservas parciales cuando falla.
 */
bool indexada_crear(Disco *disco, Archivo *archivo, uint64_t id,
                    uint64_t tamano_kb);

/* Libera bloques indice y de datos, y destruye metadatos del archivo. */
bool indexada_eliminar(Disco *disco, Archivo *archivo);

/*
 * Resuelve una posicion logica en KB, comenzando en cero.
 * Cuenta dos accesos: lectura del bloque indice pertinente y lectura
 * del bloque de datos. Los metadatos ubican directamente el indice.
 */
bool indexada_acceder(const Disco *disco, const Archivo *archivo,
                      uint64_t posicion_kb, size_t *bloque_fisico,
                      size_t *cantidad_accesos);

#endif
