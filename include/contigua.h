/*
 * CONTIGUA.H - Funciones para crear, consultar o borrar archivos
 * cuando sus bloques deben quedar uno al lado del otro.
 */

#ifndef CONTIGUA_H
#define CONTIGUA_H

#include "archivo.h"
#include "disco.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * Busca el primer tramo libre consecutivo capaz de guardar el archivo.
 * Devuelve false si no cabe, hay fragmentacion o fallan los parametros.
 * No modifica el disco ni archivo si la asignacion no se realiza.
 * El Archivo debe comenzar en cero.
 */
bool contigua_crear(Disco *disco, Archivo *archivo, uint64_t id,
                   uint64_t tamano_kb);

/* Libera los bloques del Disco y destruye los metadatos del Archivo. */
bool contigua_eliminar(Disco *disco, Archivo *archivo);

/*
 * Traduce una posicion logica expresada en KB (comienza en cero).
 * Una asignacion contigua necesita un acceso para encontrar su bloque.
 */
bool contigua_acceder(const Disco *disco, const Archivo *archivo,
                     uint64_t posicion_kb, size_t *bloque_fisico,
                     size_t *cantidad_accesos);

/*
 * Fragmentacion externa en bloques: libres - tramo libre mas largo.
 * Esta metrica indica el espacio libre que no puede unirse en un
 * unico tramo contiguo sin mover archivos.
 */
size_t contigua_fragmentacion_externa_bloques(const Disco *disco);

#endif
