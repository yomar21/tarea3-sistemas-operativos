/*
 * ARCHIVO.H - Define la "ficha" que describe un archivo virtual.
 * Los .h dicen que datos y funciones existen; el codigo va en los .c.
 */

#ifndef ARCHIVO_H
#define ARCHIVO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * Un archivo es virtual: solo guarda su tamano y las direcciones fisicas
 * de los bloques que le corresponden, en orden logico.
 *
 * Los bloques_indice se usarán en la asignacion indexada; en la contigua
 * y la enlazada su cantidad sera cero.
 *
 * El contenido de los archivos NO se almacena en memoria ni en el disco.
 */
typedef struct {
    uint64_t id;                       /* Numero unico del archivo: 1, 2, 3... */
    uint64_t tamano_kb;                /* Lo que pesa el archivo en KB. */
    size_t cantidad_bloques_datos;
    size_t *bloques_datos;             /* Lista de casillas donde estan sus datos. */
    size_t cantidad_bloques_indice;
    size_t *bloques_indice;            /* Casillas indice (solo si es indexado). */
} Archivo;

/*
 * Reserva la memoria para las listas de bloques, sin ocupar el Disco.
 * Requiere *archivo inicializado en cero: Archivo archivo = {0};
 * Los indices parten en SIZE_MAX, que significa "sin asignar".
 * En caso de error no cambia *archivo.
 */
bool archivo_preparar(Archivo *archivo, uint64_t id, uint64_t tamano_kb,
                     size_t cantidad_datos, size_t cantidad_indices);

/*
 * Libera SOLO las listas de metadatos y reinicia la estructura.
 * NO libera los bloques del Disco. Antes debe usarse el metodo de
 * eliminacion propio de cada mecanismo de asignacion.
 */
void archivo_destruir(Archivo *archivo);

#endif
