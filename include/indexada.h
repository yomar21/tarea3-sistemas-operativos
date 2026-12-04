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
 * Cada bloque indice reserva una direccion de 4 bytes para el siguiente
 * indice (o el marcador de fin). Las demas direcciones apuntan a datos.
 * Los indices forman una cadena; solo el primero es de acceso directo
 * desde los metadatos. Cada bloque de datos utiliza toda su capacidad.
 * Los punteros y los bloques indice se simulan, no se escriben al disco.
 */
#define INDEXADA_BYTES_PUNTERO UINT64_C(4)

/* Direcciones de datos disponibles por indice; cero si el bloque es invalido. */
uint64_t indexada_capacidad_datos(const Disco *disco);

/*
 * Reserva primero los bloques indice y luego los bloques de datos,
 * en los primeros bloques libres, en orden fisico creciente.
 * Archivo debe comenzar en cero.
 * No deja reservas parciales cuando falla.
 */
bool indexada_crear(Disco *disco, Archivo *archivo, uint64_t id,
                    uint64_t tamano_kb);

/* Libera bloques indice y de datos de un archivo creado por indexada_crear.
 * Valida el orden creciente antes de liberar y destruye los metadatos. */
bool indexada_eliminar(Disco *disco, Archivo *archivo);

/*
 * Resuelve una posicion logica en KB, comenzando en cero.
 * Cuenta un acceso por cada indice recorrido desde el primero, mas
 * uno por el bloque de datos.
 */
bool indexada_acceder(const Disco *disco, const Archivo *archivo,
                      uint64_t posicion_kb, size_t *bloque_fisico,
                      size_t *cantidad_accesos);

/* Igual que indexada_acceder, pero informa el ultimo indice leido. */
bool indexada_acceder_detalle(const Disco *disco, const Archivo *archivo,
                              uint64_t posicion_kb, size_t *bloque_fisico,
                              size_t *cantidad_accesos, size_t *bloque_indice);

#endif
