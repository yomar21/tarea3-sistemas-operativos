/*
 * CONFIGURACION.H - Guarda las opciones que escribe la persona.
 * El numero de mecanismo decide cual de los tres algoritmos se usa.
 */

#ifndef CONFIGURACION_H
#define CONFIGURACION_H

#include <stdbool.h>
#include <stdint.h>

/* Estos numeros son las opciones que la persona elige en pantalla. */
typedef enum {
    ASIGNACION_CONTIGUA = 1,
    ASIGNACION_ENLAZADA = 2,
    ASIGNACION_INDEXADA = 3
} MecanismoAsignacion;

/* Todas las opciones de entrada, reunidas en un solo objeto. */
typedef struct {
    uint64_t tamano_disco_mb;
    uint64_t tamano_bloque_kb;
    MecanismoAsignacion mecanismo;
    uint64_t tamano_min_archivo_kb;
    uint64_t tamano_max_archivo_kb;
} Configuracion;

/*
 * Solicita la configuracion por stdin y repite cada campo hasta validarlo.
 * Los tamanos son enteros positivos y se usa 1 MB = 1024 KB.
 * El bloque y los archivos deben caber en el disco; minimo <= maximo.
 * Respeta los limites de capacidad y direccionamiento definidos en disco.h.
 * No se exige que los tamanos sean multiplos del bloque.
 * Devuelve false si recibe NULL, se termina la entrada o falla su lectura.
 * Solo modifica *configuracion cuando todos los campos son validos.
 */
bool configuracion_leer(Configuracion *configuracion);

#endif
