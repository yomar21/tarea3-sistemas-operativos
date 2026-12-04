/*
 * SIMULADOR.H - Estado de toda la simulacion.
 * Aqui guardamos los archivos vivos, el segundo actual y los contadores
 * que luego aparecen en las estadisticas finales.
 */

#ifndef SIMULADOR_H
#define SIMULADOR_H

#include "archivo.h"
#include "configuracion.h"
#include "disco.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

/* Motivo por el que se detuvo el programa. */
typedef enum {
    SIMULACION_EN_CURSO = 0,
    SIMULACION_SIN_ESPACIO,
    SIMULACION_FRAGMENTACION,
    SIMULACION_ERROR
} MotivoFin;

typedef struct {
    Disco *disco;                   /* No es propietario del disco. */
    Configuracion configuracion;
    Archivo *archivos;              /* Solo archivos activos. */
    size_t cantidad_activos;
    size_t capacidad_archivos;
    uint64_t siguiente_id;           /* Proximo numero de archivo al crear. */
    uint64_t estado_aleatorio;
    uint64_t ultimo_segundo;         /* Ultimo segundo que ya se proceso. */
    uint64_t creados;                /* Total historico, incluidos los borrados. */
    uint64_t eliminados;             /* Cantidad borrada desde el inicio. */
    uint64_t accesos_realizados;
    uint64_t suma_accesos;           /* Suma para calcular el promedio. */
    size_t fragmentacion_actual;    /* Bloques libres fuera del mayor tramo. */
    MotivoFin motivo_fin;
    FILE *salida;                   /* NULL silencia la salida (pruebas). */
} Simulador;

/* Requiere *simulador inicializado con {0} y un Disco ya inicializado.
 * Una semilla distinta de cero produce secuencias reproducibles de prueba.
 * La configuracion y el disco deben corresponder entre si.
 */
bool simulador_inicializar(Simulador *simulador, Disco *disco,
                          const Configuracion *configuracion,
                          uint64_t semilla, FILE *salida);

/* Procesa eventos de un segundo virtual, sin esperar tiempo real.
 * - Creacion cada 2 segundos (desde el segundo 2).
 * - Acceso y eliminacion cada 5 segundos desde el segundo 30.
 * Devuelve false cuando se alcanza una condicion de finalizacion.
 * Los segundos deben llamarse en orden estricto, uno a uno.
 */
bool simulador_procesar_segundo(Simulador *simulador, uint64_t segundo);

/* Ejecuta con CLOCK_MONOTONIC y vencimientos absolutos cada segundo.
 * Evita acumular el procesamiento en las pausas; no garantiza tiempo real duro.
 * Devuelve false ante errores de reloj o internos.
 */
bool simulador_ejecutar(Simulador *simulador);

/* Presenta el estado final y sus estadisticas. */
void simulador_mostrar_estadisticas(const Simulador *simulador);

/* Libera los metadatos y los bloques de todos los archivos activos. */
void simulador_destruir(Simulador *simulador);

#endif
